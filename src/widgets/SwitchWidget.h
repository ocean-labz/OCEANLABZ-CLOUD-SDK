/*
 * Widget          : SwitchWidget
 * Purpose         : Dashboard ON/OFF switch with optional GPIO output.
 * Channel         : required (e.g. "V0")
 * Cloud -> device : {"state":1} on devices/{id}/widgets/{ch}/set
 * Device -> cloud : {"actual_state":1,"state":1} on devices/{id}/widgets/{ch}/state (QoS 1)
 *
 * GPIO is optional: pass pin = -1 to use the switch purely as a cloud state
 * flag. activeHigh = false inverts the output level for active-low relays.
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class SwitchWidget : public WidgetBase {
 public:
  SwitchWidget();

  bool begin(const char* channel, int pin = -1, bool activeHigh = true);

  // Changes the local state and reports it. `report = false` only updates the
  // hardware/local value (useful for boot-time restoration).
  void setState(bool on, bool report = true);

  bool state() const { return m_state; }
  int pin() const { return m_pin; }
  bool activeHigh() const { return m_activeHigh; }

  void setPin(int pin, bool activeHigh = true);

  void onChange(std::function<void(bool)> callback) { m_onChange = callback; }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  void writePin();

  int m_pin = -1;
  bool m_activeHigh = true;
  bool m_state = false;
  bool m_ready = false;

  std::function<void(bool)> m_onChange;
};
