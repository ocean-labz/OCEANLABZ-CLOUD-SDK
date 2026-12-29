/*
 * 07_SerialMonitor - stream device logs to the dashboard Serial Monitor.
 *
 * The widget only queues messages; they are flushed from Oceanlabz.run() one at
 * a time, so logging never blocks your sketch. The device token is redacted
 * automatically before anything is transmitted.
 *
 * Dashboard -> device text commands are delivered to onCommand(), so you can
 * drive diagnostics from the browser.
 *
 * DASHBOARD: add a Serial Monitor widget on channel V6.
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

#define SERIAL_CHANNEL "V6"

OceanCloud Oceanlabz;  // cloud object (same name as the SDK)
SerialMonitorWidget serialMonitor;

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
  Serial.printf("Firmware: %s | Channel %s: Serial Monitor\n", OCEANLABZ_FIRMWARE_VERSION,
                SERIAL_CHANNEL);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  // Starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  if (!serialMonitor.begin(SERIAL_CHANNEL)) {
    Serial.println("Serial channel is invalid");
  }

  // Optional tuning
  serialMonitor.setMinLevel(OCEAN_LOG_INFO);   // drop DEBUG locally
  serialMonitor.setFlushInterval(80);          // ms between frames

  serialMonitor.onCommand([](const char* command) {
    Serial.printf("Dashboard command: %s\n", command);

    if (strcmp(command, "status") == 0) {
      serialMonitor.info("status: running normally");
    }
  });

  Oceanlabz.addWidget(serialMonitor);
  Serial.printf("Channel %s -> Serial Monitor (telemetry/serial)\n", SERIAL_CHANNEL);

  serialMonitor.info("Serial monitor example booted");
  serialMonitor.printf(OCEAN_LOG_INFO, "Firmware %s on %s", OCEANLABZ_FIRMWARE_VERSION,
                       DEVICE_ID);
  Serial.println("Serial monitor example ready");
}

void loop() {
  // Heartbeat, reconnect and the V6 command dispatch all run here.
  Oceanlabz.run();

  // Report free heap every 15 s. Queued, never blocking.
  static unsigned long lastReport = 0;
  if (millis() - lastReport >= 15000) {
    lastReport = millis();
    serialMonitor.printf(OCEAN_LOG_INFO, "uptime=%lus free_heap=%uB", millis() / 1000UL,
                         ESP.getFreeHeap());
  }

  // A warning every minute, to show the level filter.
  static unsigned long lastWarning = 0;
  if (millis() - lastWarning >= 60000) {
    lastWarning = millis();
    serialMonitor.warn("minute elapsed - simulated warning");
  }
}
