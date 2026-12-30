/*
 * 05_WaterLevel - tank level on the dashboard from an analog level sensor.
 *
 * The sensor output is an analog voltage that changes with the water depth.
 * Many resistive modules (for example the common "Water Level Sensor" with
 * S / + / - pins) output a HIGHER voltage when more water touches the sensor.
 * These sensors are NOT linear: a small dip already gives a large voltage.
 * This sketch uses a calibration table (mV -> percent) measured on the sensor:
 *
 *   0 cm (dry)   142 mV -> 0 %
 *   1 cm        1397 mV -> 25 %
 *   2 cm        1473 mV -> 50 %
 *   3 cm        1606 mV -> 75 %
 *   4 cm (full) 1730 mV -> 100 %
 *
 * Between two points the sketch interpolates in a straight line.
 *
 * WIRING: signal (S) -> GPIO 34 (ADC1 input), + -> 3V3, - -> GND.
 *         On an ESP32-S3 use any ADC1 pin, for example GPIO 4.
 *
 * CALIBRATION: set CALIBRATE_ONLY to 1 and upload to print raw mV values.
 *              Change CAL_POINTS below if you measure new values.
 *
 * DASHBOARD: add a Water Level widget on channel V1.
 */

#define OCEANLABZ_FIRMWARE_VERSION "1.0.0"

#include <WiFi.h>
#include <esp_system.h>
#include <OceanLabzCloud.h>

// ------------------------- EDIT THESE FOUR VALUES --------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* DEVICE_ID     = "YOUR_DEVICE_ID";  // label only: begin() resolves the real
                                             // dev_... id from the token on the cloud
const char* DEVICE_TOKEN  = "YOUR_DEVICE_TOKEN";
// ---------------------------------------------------------------------------

#define WATER_CHANNEL "V1"
#define TANK_HEIGHT_CM 4.0f          // sensor height (and tank height) in cm
#define SENSOR_PIN 34                // ADC1 pin (ESP32); ESP32-S3: e.g. 4
#define CALIBRATE_ONLY 0             // 1 = only print sensor mV, no Wi-Fi

// Calibration table for this sensor: measured mV at each height.
struct CalPoint {
  float mv;
  float percent;
};

const CalPoint CAL_POINTS[] = {
  {142.0f, 0.0f},     // 0 cm - dry
  {1397.0f, 25.0f},   // 1 cm
  {1473.0f, 50.0f},   // 2 cm
  {1606.0f, 75.0f},   // 3 cm
  {1730.0f, 100.0f},  // 4 cm - full
};
const size_t CAL_COUNT = sizeof(CAL_POINTS) / sizeof(CAL_POINTS[0]);

OceanCloud cloud;
WaterLevelWidget waterTank;

// Average several samples to smooth out ADC noise.
float readSensorMilliVolts() {
  const int samples = 16;
  uint32_t total = 0;
  for (int i = 0; i < samples; i++) {
    total += analogReadMilliVolts(SENSOR_PIN);
    delay(5);
  }
  return (float)total / (float)samples;
}

// Convert a sensor voltage to percent with linear interpolation between the
// calibration points.
float mvToPercent(float mv) {
  if (CAL_COUNT < 2) return 0.0f;
  if (mv <= CAL_POINTS[0].mv) return 0.0f;
  if (mv >= CAL_POINTS[CAL_COUNT - 1].mv) return 100.0f;

  for (size_t i = 1; i < CAL_COUNT; i++) {
    if (mv <= CAL_POINTS[i].mv) {
      const float mv0 = CAL_POINTS[i - 1].mv;
      const float mv1 = CAL_POINTS[i].mv;
      const float pct0 = CAL_POINTS[i - 1].percent;
      const float pct1 = CAL_POINTS[i].percent;
      if (mv1 == mv0) return pct1;
      return pct0 + (mv - mv0) / (mv1 - mv0) * (pct1 - pct0);
    }
  }
  return 100.0f;
}

void setup() {
  Serial.begin(115200);
  delay(500);  // let the 3.3 V rail settle before Wi-Fi starts
  pinMode(SENSOR_PIN, INPUT);

#if CALIBRATE_ONLY
  Serial.println("Calibration mode: read mV dry, 5 % dipped and full");
  return;
#endif

  cloud.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  if (!waterTank.begin(WATER_CHANNEL)) {
    Serial.println("Water level channel is invalid");
  }

  // Optional configuration
  waterTank.setTankHeightCm(TANK_HEIGHT_CM);
  waterTank.setTankCapacityLiters(500.0f);
  waterTank.setThresholds(15.0f, 95.0f);   // low / high alarms

  waterTank.onThreshold([](bool belowLow, bool aboveHigh) {
    if (belowLow) Serial.println("WARNING: tank is nearly empty");
    if (aboveHigh) Serial.println("WARNING: tank is nearly full");
  });

  cloud.addWidget(waterTank);
  Serial.println("Water level example ready");
}

void loop() {
#if CALIBRATE_ONLY
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint >= 500) {
    lastPrint = millis();
    Serial.printf("sensor %.0f mV\n", readSensorMilliVolts());
  }
  return;
#endif

  cloud.loop();

  if (!cloud.connected()) return;

  static unsigned long lastRead = 0;
  if (millis() - lastRead < 5000) return;
  lastRead = millis();

  const float sensorMv = readSensorMilliVolts();

  // Convert mV to percent through the measured calibration table.
  const float percentage = mvToPercent(sensorMv);

  const float levelCm = (percentage / 100.0f) * TANK_HEIGHT_CM;

  Serial.printf("Water level: sensor %.0f mV -> %.1f %% (%.1f cm)\n",
                sensorMv, percentage, levelCm);

  // An analog sensor has no distance value, so distanceCm is -1 and is not sent.
  waterTank.setLevel(levelCm, percentage, -1.0f, "OK");
}
