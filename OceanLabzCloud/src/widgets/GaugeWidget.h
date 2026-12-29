/*
 * Widget          : GaugeWidget
 * Purpose         : Dashboard radial gauge.
 * Channel         : required, sent in the payload (e.g. "V2")
 * Cloud -> device : {"value":23.45} on devices/{id}/widgets/{ch}/set
 * Device -> cloud : {"channel":"V2","value":23.45} on devices/{id}/telemetry/gauge (QoS 0)
 *
 * min/max and the display range are configured on the dashboard; they are
 * mirrored here so the device can clamp values before publishing. `units` is
 * kept for sketch-side use (the telemetry payload carries no unit string).
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class GaugeWidget : public WidgetBase {
 public:
  GaugeWidget();

  bool begin(const char* channel, float minValue = 0.0f, float maxValue = 100.0f,
             uint8_t decimals = 2, const char* units = "");

  bool setValue(float value);

  float value() const { return m_value; }
  float minValue() const { return m_min; }
  float maxValue() const { return m_max; }
  const char* units() const { return m_units; }

  void setRange(float minValue, float maxValue);
  void setDecimals(uint8_t decimals);
  void setUnits(const char* units);

  void onChange(std::function<void(float)> callback) { m_onChange = callback; }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  float m_min = 0.0f;
  float m_max = 100.0f;
  uint8_t m_decimals = 2;
  char m_units[12] = {0};
  float m_value = 0.0f;
  bool m_ready = false;

  std::function<void(float)> m_onChange;
};
