/*
 * 08_ResetButton - let the dashboard reboot this device safely.
 *
 * Safety behaviour built into ResetWidget:
 *   - The command arrives inside an authenticated MQTT/TLS session, so only a
 *     client holding this device's token can trigger it.
 *   - A repeated reset_id (QoS 1 retry) is ignored, so a reboot cannot loop.
 *   - onBeforeReset() can veto the restart.
 *   - The acknowledgement is published before the socket closes.
 *
 * DASHBOARD: add a Reset Button widget. It needs no channel (no virtual pin).
 * The reset command arrives on the device commands topic.
 */

#define OCEANLABZ_FIRMWARE_VERSION "1.0.0"

#include <OceanLabzCloud.h>

// ------------------------- EDIT THESE FOUR VALUES --------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* DEVICE_ID     = "YOUR_DEVICE_ID";  // label only: begin() resolves the real
                                             // dev_... id from the token on the cloud
const char* DEVICE_TOKEN  = "YOUR_DEVICE_TOKEN";
// ---------------------------------------------------------------------------

OceanCloud cloud;
ResetWidget resetButton;

void setup() {
  Serial.begin(115200);

  cloud.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  resetButton.begin();

  // Veto the restart while it is unsafe. Return true to allow it.
  resetButton.onBeforeReset([]() {
    // Example: refuse to reboot while a pump is running.
    const bool pumpRunning = false;
    if (pumpRunning) {
      Serial.println("Reset refused: pump is running");
    }
    return !pumpRunning;
  });

  cloud.addWidget(resetButton);
  Serial.println("Reset example ready - press the button on the dashboard");
}

void loop() {
  cloud.loop();

  // Device-initiated restart, same safe path (no cloud acknowledgement):
  // if (someFatalCondition) resetButton.requestReset();
}
