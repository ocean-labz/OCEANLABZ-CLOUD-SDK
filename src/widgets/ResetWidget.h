/*
 * Widget          : ResetWidget
 * Purpose         : Remote reboot button.
 * Channel         : not required (uses the device commands topic)
 * Cloud -> device : {"cmd_id":"...","action":"reset","reset_id":"..."}
 *                   on devices/{id}/commands (QoS 1)
 * Device -> cloud : {"cmd_id":"...","action":"reset","status":"REBOOTING"}
 *                   on devices/{id}/command-ack (QoS 1)
 *
 * Safety rules enforced here:
 *   - The command can only arrive inside an authenticated MQTT/TLS session
 *     (the broker validates the device token before delivering anything).
 *   - Duplicate reset_id values are ignored, so a QoS 1 retry cannot reboot a
 *     device that has already restarted.
 *   - An optional onBeforeReset() callback can veto the restart (for example
 *     while a motor is running or an OTA is in progress).
 *   - The acknowledgement is published before the socket is closed, then
 *     ESP.restart() is called.
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class ResetWidget : public WidgetBase {
 public:
  ResetWidget();

  // No dashboard channel is needed: the reset command arrives on
  // devices/{id}/commands, not on a widget channel.
  bool begin();
  // Old form kept for existing sketches. The channel value is ignored.
  bool begin(const char* channel);

  bool usesChannel() const override { return false; }

  // Return false to refuse the restart. Runs before the acknowledgement.
  void onBeforeReset(std::function<bool()> callback) { m_onBeforeReset = callback; }

  // Device-initiated restart (same safety path, no acknowledgement).
  void requestReset();

  bool handlesSystemCommand(const char* action) const override;
  void onSystemCommand(const char* action, const char* payload, size_t len,
                       const char* cmdId) override;
  bool publishState() override { return false; }  // a button has no state to report

 private:
  void performReset(const char* cmdId, const char* resetId);

  char m_lastResetId[48] = {0};
  std::function<bool()> m_onBeforeReset;
};
