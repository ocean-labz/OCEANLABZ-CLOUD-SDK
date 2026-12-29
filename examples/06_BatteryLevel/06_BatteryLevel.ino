/*
 * 06_BatteryLevel - battery percentage, voltage and charge state.
 *
 * NO BATTERY IC IS BUNDLED. This example reads a resistor divider on an ADC
 * pin, which is what most boards expose. If your board has a fuel gauge or a
 * charger IC, read those values instead and call battery.update().
 *
 * WIRING: battery + -> R1 (100k) -> ADC pin -> R2 (100k) -> GND
 *         Divider ratio = (R1 + R2) / R2 = 2.0 for two equal resistors.
 *         ESP32 ADC pins: 32-39 (ADC1 is safest with Wi-Fi on).
 *
 * DASHBOARD: add a Battery widget on channel V5.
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

#define BATTERY_CHANNEL "V5"
#define BATTERY_ADC_PIN 35
#define DIVIDER_RATIO 2.0f

OceanCloud Oceanlabz;  // cloud object (same name as the SDK)
BatteryWidget battery;

// Single Li-ion cell approximation. Replace with a proper discharge curve or
// your fuel gauge's own percentage for better accuracy.
float voltageToPercent(float voltage) {
  const float empty = 3.30f;
  const float full = 4.20f;
  if (voltage <= empty) return 0.0f;
  if (voltage >= full) return 100.0f;
  return (voltage - empty) / (full - empty) * 100.0f;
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
  Serial.printf("Firmware: %s | Channel %s: Battery <- ADC on GPIO %d\n",
                OCEANLABZ_FIRMWARE_VERSION, BATTERY_CHANNEL, BATTERY_ADC_PIN);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  analogReadResolution(12);
  // 11 dB attenuation gives the full 0..3.3 V input range; the divider keeps a
  // 4.2 V cell around 2.1 V, well inside it.
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);

  // Registers the channel V5 battery and starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  if (!battery.begin(BATTERY_CHANNEL)) {
    Serial.println("Battery channel is invalid");
  }

  battery.setLowThreshold(20.0f);
  battery.onLowBattery([](float percent) {
    Serial.printf("Low battery: %.1f%%\n", percent);
  });

  Oceanlabz.addWidget(battery);
  Serial.printf("Channel %s -> battery ADC on GPIO %d (divider ratio %.2f)\n",
                BATTERY_CHANNEL, BATTERY_ADC_PIN, DIVIDER_RATIO);
  Serial.println("Battery example ready");
}

void loop() {
  // Heartbeat, reconnect and the V5 command dispatch all run here.
  Oceanlabz.run();

  if (!Oceanlabz.connected()) return;

  static unsigned long lastRead = 0;
  if (millis() - lastRead < 10000) return;
  lastRead = millis();

  // analogReadMilliVolts() is calibrated, unlike raw analogRead().
  const float pinMillivolts = (float)analogReadMilliVolts(BATTERY_ADC_PIN);
  const float voltage = (pinMillivolts / 1000.0f) * DIVIDER_RATIO;

  if (voltage < 1.0f) {
    Serial.printf("Battery: ADC %d mV -> %.2f V, no battery detected\n",
                  (int)pinMillivolts, voltage);
    battery.setUnavailable();   // nothing wired / no battery detected
    return;
  }

  const float percent = voltageToPercent(voltage);

  // Charging state is forwarded verbatim; set it from your charger's STAT pin:
  //   HIGH on a typical TP4056 STAT pin means "charging".
  const int chargingState = BATTERY_DISCHARGING;

  battery.update(percent, voltage, chargingState, "OK");

  Serial.printf("Battery: %.1f%% at %.2f V (ADC %d mV)\n", percent, voltage,
                (int)pinMillivolts);
}
