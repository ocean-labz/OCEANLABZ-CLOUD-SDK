/*
 * 05_WaterLevel - tank level on the dashboard.
 *
 * NO SENSOR DRIVER IS BUNDLED. Two common paths are shown below; keep the one
 * you actually wired and delete the other.
 *
 *   A) Ultrasonic (HC-SR04): distance from the sensor tells you the water
 *      surface. level_cm = tankHeightCm - distanceCm.
 *   B) Any percentage source (float switch array, pressure sensor, sensor that
 *      already returns percent): call setLevel(levelCm, percentage).
 *
 * HARDWARE (path A): TRIG -> GPIO 5, ECHO -> GPIO 18 (use a divider on ECHO).
 *
 * DASHBOARD: add a Water Level widget on channel V4.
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

#define WATER_CHANNEL "V4"
#define TANK_HEIGHT_CM 120.0f    // distance from sensor to tank bottom
#define TRIG_PIN 5
#define ECHO_PIN 18

OceanCloud cloud;
WaterLevelWidget waterTank;

// Returns the distance to the water surface in cm, or -1 on timeout.
float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  const unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (duration == 0) return -1.0f;
  return duration * 0.0343f / 2.0f;
}

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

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
  cloud.loop();

  if (!cloud.connected()) return;

  static unsigned long lastRead = 0;
  if (millis() - lastRead < 5000) return;
  lastRead = millis();

  const float distance = readDistanceCm();

  if (distance < 0.0f) {
    // Report the failure instead of a fake reading.
    waterTank.setUnavailable("TIMEOUT");
    return;
  }

  const float levelCm = TANK_HEIGHT_CM - distance;
  if (levelCm < 0.0f) {
    waterTank.setUnavailable("OUT_OF_RANGE");
    return;
  }

  // Percent is derived from the configured tank height.
  waterTank.updateFromLevelCm(levelCm, distance);

  // Path B alternative:
  // waterTank.setLevel(levelCm, (levelCm / TANK_HEIGHT_CM) * 100.0f, distance, "OK");
}
