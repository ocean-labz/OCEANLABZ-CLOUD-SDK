/*
 * 02_Slider - dashboard Slider on channel V1 (0-255) PWM-dimming the ESP32
 *             on-board LED, the same GPIO the 01_Switch example toggles.
 *
 * This is the same sketch the OceanLabz console generates for a Slider widget
 * on V1, with the library include in place of the generated Oceanlabz.h:
 *
 *   OCEANLABZ_SLIDER(V1) {
 *     int value = param.asInt();
 *     analogWrite(PIN_SLIDER_V1, value);
 *   }
 *
 * The chain for channel V1:
 *
 *   dashboard  ->  devices/{id}/widgets/V1/set
 *              ->  OceanCloud::handleMessage()             (topic -> channel "V1")
 *              ->  SliderWidget created by
 *                  oceanlabz_compat::bindHandlers()        (OCEANLABZ_SLIDER(V1))
 *              ->  the block below                       (writes the PWM duty)
 *              ->  {"value":128} published back
 *
 * The OCEANLABZ_SLIDER(V1) block is registered during static initialization,
 * before setup(); OceanCloud::begin() then turns it into a SliderWidget on
 * channel V1 with the 0-255 range, so no manual begin()/onChange() wiring is
 * needed.
 *
 * WIRING: nothing to wire. GPIO 2 is the on-board LED on most ESP32 dev
 *         boards (the 01_Switch example uses the same pin), and the slider
 *         dims it: 0 = off, 255 = full brightness. For an external LED, an
 *         active-LOW LED, or a 0-3.3 V analog output, change PIN_SLIDER_V1
 *         and the mapping in the block below.
 *
 * DASHBOARD: add a Slider widget on channel V1 with range 0-255, a Switch on
 *            V0 and (optionally) a Serial Monitor widget on channel V6.
 */

// Firmware version reported to the platform and used for OTA upgrade checks.
// Must be MAJOR.MINOR.PATCH.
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

#define PIN_SLIDER_V1 2  // Slider: Slider (V1) -> on-board LED (PWM)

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
// Channel V1 Slider Handler (Slider - 0..255 PWM)
// ---------------------------------------------------------------------------
OCEANLABZ_SLIDER(V1) {
  int value = param.asInt();
  if (value < 0) value = 0;
  if (value > 255) value = 255;
  analogWrite(PIN_SLIDER_V1, value);
  Serial.printf("[SLIDER V1] Value: %d (%d%%)\n", value, (value * 100) / 255);
  serialMonitor.printf(OCEAN_LOG_INFO, "[SLIDER V1] Value: %d (%d%%)", value,
                       (value * 100) / 255);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n=======================================================");
  Serial.println("OceanLabz ESP32 firmware initializing...");
  Serial.printf("Firmware: %s | Channel V1: OCEANLABZ_SLIDER(V1) -> GPIO %d (PWM)\n",
                OCEANLABZ_FIRMWARE_VERSION, PIN_SLIDER_V1);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  // Initialize the PWM output. ESP32 Arduino core 3.x configures the LEDC
  // channel on the first analogWrite(); the explicit 8-bit resolution keeps
  // the 0-255 slider range mapped one-to-one onto the duty cycle.
  pinMode(PIN_SLIDER_V1, OUTPUT);
  analogWriteResolution(PIN_SLIDER_V1, 8);
  analogWrite(PIN_SLIDER_V1, 0);

  // Wi-Fi: the library switches to station mode, disables sleep, enables
  // auto-reconnect, keeps retrying from Oceanlabz.run() if the AP is missing,
  // and selects 8.5 dBm TX power to keep brown-outs away on USB power. For a
  // long-range link, raise it here after begin():
  //   WiFi.setTxPower(WIFI_POWER_19_5dBm);

  // Registers the OCEANLABZ_SLIDER(V1) block as the channel V1 slider (range
  // 0-255) and starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  // Cloud serial log (buffered until MQTT connects).
  if (!serialMonitor.begin("V6")) {
    Serial.println("Serial monitor channel V6 is invalid");
  }
  Oceanlabz.addWidget(serialMonitor);

  serialMonitor.info("OceanLabz ESP32 slider sketch initialized");
  serialMonitor.printf(OCEAN_LOG_INFO, "WiFi SSID: %s | Firmware: %s", WIFI_SSID,
                       OCEANLABZ_FIRMWARE_VERSION);

  Serial.println("Slider example ready");
}

void loop() {
  // Heartbeat, OTA checks, reconnect and the V1 command dispatch all run here.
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
