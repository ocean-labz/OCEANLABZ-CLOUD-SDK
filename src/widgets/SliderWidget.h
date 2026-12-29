/*
 * Widget          : SliderWidget
 * Purpose         : Dashboard slider with an integer range (e.g. 0..100 or 0..255 PWM).
 * Channel         : required (e.g. "V0")
 * Cloud -> device : {"value":128} on devices/{id}/widgets/{ch}/set
 * Device -> cloud : {"value":128} on devices/{id}/widgets/{ch}/state (QoS 1)
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class SliderWidget : public WidgetBase {
 public:
  SliderWidget();

  // step must be >= 1 (the platform slider is integer based).
  bool begin(const char* channel, long minValue = 0, long maxValue = 100, long step = 1);

  // Device -> cloud. Returns false when the cloud is offline (the value is
  // still stored locally and reported on the next connect).
  bool setValue(long value);

  long value() const { return m_value; }
  long minValue() const { return m_min; }
  long maxValue() const { return m_max; }
  long step() const { return m_step; }

  void setRange(long minValue, long maxValue);
  void setStep(long step);

  // Called for both cloud and local changes.
  void onChange(std::function<void(long)> callback) { m_onChange = callback; }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  long quantize(long raw) const;

  long m_min = 0;
  long m_max = 100;
  long m_step = 1;
  long m_value = 0;
  bool m_ready = false;

  std::function<void(long)> m_onChange;
};
