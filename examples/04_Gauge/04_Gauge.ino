/*
 * 04_Gauge - push a live numeric metric from a potentiometer to a dashboard
 *            gauge.
 *
 * WIRING (potentiometer, e.g. 10k):
 *
 *   pot outer leg 1  ->  3V3
 *   pot outer leg 2  ->  GND
 *   pot wiper (middle) -> GPIO 34
 *
 * GPIO 34 is an input-only ADC1 pin with no strapping function, so it is the
 * safest choice for an analog input on a dev board. It is 3.3 V tolerant: do
 * not feed it 5 V.
 *
 * The wiper voltage (0..3300 mV) is mapped to 0..100 %, which is what the
 * gauge below is configured for. Any other analog sensor works the same way:
 * replace readPercent() with your conversion (NTC, LDR, pressure sensor, ...).
 *
 * DASHBOARD: add a Gauge widget on channel V2 with range 0..100 and "%" as the
 *            unit (the 01_Switch sketch owns V0, the 02_Slider sketch V1).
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

#define GAUGE_CHANNEL  "V2"
#define ANALOG_PIN     34  // potentiometer wiper
#define ADC_SAMPLES    8   // averaged per reading, to calm ADC noise

OceanCloud Oceanlabz;   // cloud object (same name as the SDK)
GaugeWidget level;

// Average a few ADC readings in millivolts. analogReadMilliVolts() applies the
// core's per-chip calibration, so it is more accurate than a raw analogRead()
// and does not depend on the attenuation setting chosen for the pin.
float readPercent() {
  uint32_t total = 0;
  for (uint8_t i = 0; i < ADC_SAMPLES; ++i) {
    total += analogReadMilliVolts(ANALOG_PIN);
  }
  const float millivolts = (float)total / (float)ADC_SAMPLES;
  float percent = (millivolts / 3300.0f) * 100.0f;
  if (percent < 0.0f) percent = 0.0f;
  if (percent > 100.0f) percent = 100.0f;
  return percent;
}

// A device that keeps rebooting looks like a broken connection on the
// dashboard: it goes ONLINE after each connect and OFFLINE while the board
// boots again. Printing why the board restarted separates a network fault
// from a power fault.
static const char* resetReasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "POWERON (power was applied)";
    case ESP_RST_EXT:       return "EXTERNAL PIN";
    case ESP_RST_SW:        return "SOFTWARE (restart() or crash handler)";
    case ESP_RST_PANIC:     return "PANIC (exception/crash)";
    case ESP_RST_INT_WDT:   return "INTERRUPT WATCHDOG";
    case ESP_RST_TASK_WDT:  return "TASK WATCHDOG";
    case ESP_RST_WDT:       return "OTHER WATCHDOG";
    case ESP_RST_DEEPSLEEP: return "DEEP SLEEP WAKE";
    case ESP_RST_BROWNOUT:  return "BROWNOUT (3.3 V rail sagged)";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n=======================================================");
  Serial.println("OceanLabz ESP32 firmware initializing...");
  Serial.printf("Firmware: %s | Channel %s: Gauge <- ADC on GPIO %d\n",
                OCEANLABZ_FIRMWARE_VERSION, GAUGE_CHANNEL, ANALOG_PIN);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  // 11 dB attenuation gives the full 0..3.3 V input range.
  analogSetPinAttenuation(ANALOG_PIN, ADC_11db);

  // Registers the channel V2 gauge and starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  // begin(channel, min, max, decimals, units)
  if (!level.begin(GAUGE_CHANNEL, 0.0f, 100.0f, 1, "%")) {
    Serial.println("Gauge channel is invalid");
  }

  // Called for both dashboard changes and local setValue() changes.
  level.onChange([](float value) {
    Serial.printf("Gauge: %.1f %s\n", value, level.units());
  });

  Oceanlabz.addWidget(level);

  Serial.println("Gauge example ready");
}

void loop() {
  // Heartbeat, OTA checks, reconnect and the V2 command dispatch all run here.
  Oceanlabz.run();

  static unsigned long lastRead = 0;
  if (millis() - lastRead >= 3000) {
    lastRead = millis();
    const float percent = readPercent();
    Serial.printf("[GAUGE %s] %.1f %% (%d mV)\n", GAUGE_CHANNEL, percent,
                  analogReadMilliVolts(ANALOG_PIN));
    level.setValue(percent);   // stored locally and published when online
  }
}
