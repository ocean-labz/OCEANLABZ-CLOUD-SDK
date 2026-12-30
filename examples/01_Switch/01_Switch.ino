/*
 * 01_Switch - dashboard Switch on channel V0 driving the ESP32 on-board LED.
 *
 * This is the same sketch the OceanLabz console generates for a Switch widget
 * on V0, with the library include in place of the generated Oceanlabz.h:
 *
 *   OCEANLABZ_WRITE(V0) {
 *     int value = param.asInt();
 *     digitalWrite(PIN_SW_V0, value ? HIGH : LOW);
 *   }
 *
 * The chain for channel V0:
 *
 *   dashboard  ->  devices/{id}/widgets/V0/set
 *              ->  OceanCloud::handleMessage()             (topic -> channel "V0")
 *              ->  SwitchWidget created by
 *                  oceanlabz_compat::bindHandlers()        (OCEANLABZ_WRITE(V0))
 *              ->  the block below                       (writes the LED)
 *              ->  {"actual_state":1,"state":1} published back
 *
 * The OCEANLABZ_WRITE(V0) block is registered during static initialization,
 * before setup(); OceanCloud::begin() then turns it into a SwitchWidget on
 * channel V0, so no manual begin()/onChange() wiring is needed.
 *
 * WIRING: nothing to wire - GPIO 2 is the on-board LED on most ESP32 dev
 *         boards. For a relay module change PIN_SW_V0 and, for active-LOW
 *         boards, invert the two levels in the block below.
 *
 * DASHBOARD: add a Switch widget on channel V0, and (optionally) a Serial
 *            Monitor widget on channel V6 for the logs below (V1 belongs to
 *            the slider sketch, V2 to the gauge sketch).
 */

// Firmware version reported to the platform and used for OTA upgrade checks.
// Must be MAJOR.MINOR.PATCH.
#define OCEANLABZ_FIRMWARE_VERSION "1.0.0"

#include <WiFi.h>
#include <esp_system.h>
#include <OceanLabzCloud.h>

// ------------------------- EDIT THESE FOUR VALUES --------------------------
const char* WIFI_SSID     = "OL internet";
const char* WIFI_PASSWORD = "Online@1234";
const char* DEVICE_ID     = "ESP32-376B2B";  // label only: begin() resolves the real
                                             // dev_... id from the token on the cloud
const char* DEVICE_TOKEN  = "w40o-q7N9-pNtVBoLImMBbwblF-UkJFVFjL";
// ---------------------------------------------------------------------------

#define PIN_SW_V0 2  // Switch: Switch (V0) -> on-board LED

OceanCloud Oceanlabz;                 // cloud object (same name as the SDK)
SerialMonitorWidget serialMonitor;    // dashboard Serial Monitor on channel V6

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

// ---------------------------------------------------------------------------
// Channel V0 Switch Handler (Switch - toggle)
// ---------------------------------------------------------------------------
OCEANLABZ_WRITE(V0) {
  int value = param.asInt();
  digitalWrite(PIN_SW_V0, value ? HIGH : LOW);
  Serial.printf("[SWITCH V0] State: %s\n", value ? "ON" : "OFF");
  serialMonitor.printf(OCEAN_LOG_INFO, "[SWITCH V0] State: %s", value ? "ON" : "OFF");
}

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n=======================================================");
  Serial.println("OceanLabz ESP32 firmware initializing...");
  Serial.printf("Firmware: %s | Channel V0: OCEANLABZ_WRITE(V0) -> GPIO %d\n",
                OCEANLABZ_FIRMWARE_VERSION, PIN_SW_V0);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  // Initialize hardware output pins
  pinMode(PIN_SW_V0, OUTPUT);
  digitalWrite(PIN_SW_V0, LOW);

  // Wi-Fi: the library switches to station mode, disables sleep, enables
  // auto-reconnect, keeps retrying from Oceanlabz.run() if the AP is missing,
  // and selects 8.5 dBm TX power to keep brown-outs away on USB power. For a
  // long-range link, raise it here after begin():
  //   WiFi.setTxPower(WIFI_POWER_19_5dBm);

  // Registers the OCEANLABZ_WRITE(V0) block as the channel V0 switch and
  // starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  // Cloud serial log (buffered until MQTT connects).
  if (!serialMonitor.begin("V6")) {
    Serial.println("Serial monitor channel V6 is invalid");
  }
  Oceanlabz.addWidget(serialMonitor);

  serialMonitor.info("OceanLabz ESP32 switch sketch initialized");
  serialMonitor.printf(OCEAN_LOG_INFO, "WiFi SSID: %s | Firmware: %s", WIFI_SSID,
                       OCEANLABZ_FIRMWARE_VERSION);

  Serial.println("Switch example ready");
}

void loop() {
  // Heartbeat, OTA checks, reconnect and the V0 command dispatch all run here.
  Oceanlabz.run();

  unsigned long now = millis();

  // Periodic cloud serial heartbeat, so the dashboard Serial Monitor receives
  // live device diagnostics.
  static unsigned long lastSerialStatusTime = 0;
  if (now - lastSerialStatusTime >= 10000) {
    lastSerialStatusTime = now;
    serialMonitor.printf(OCEAN_LOG_INFO,
                         "[STATUS] Uptime: %lus | WiFi RSSI: %d dBm | Free Heap: %u B",
                         now / 1000UL, WiFi.RSSI(), ESP.getFreeHeap());
  }
}
