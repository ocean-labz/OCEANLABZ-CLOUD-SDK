#include "GaugeWidget.h"

#include <stdio.h>
#include <string.h>

#include "../CloudData.h"

GaugeWidget::GaugeWidget() : WidgetBase(WIDGET_TYPE_GAUGE, "gauge") {}

bool GaugeWidget::begin(const char* channel, float minValue, float maxValue, uint8_t decimals,
                        const char* units) {
  if (!WidgetBase::begin(channel)) return false;

  if (maxValue < minValue) {
    const float tmp = minValue;
    minValue = maxValue;
    maxValue = tmp;
  }

  m_min = minValue;
  m_max = maxValue;
  m_decimals = decimals > 6 ? 6 : decimals;
  setUnits(units);
  m_value = m_min;
  m_ready = true;
  return true;
}

void GaugeWidget::setRange(float minValue, float maxValue) {
  if (maxValue < minValue) {
    const float tmp = minValue;
    minValue = maxValue;
    maxValue = tmp;
  }
  m_min = minValue;
  m_max = maxValue;
  m_value = ocloud::clampFloat(m_value, m_min, m_max);
}

void GaugeWidget::setDecimals(uint8_t decimals) { m_decimals = decimals > 6 ? 6 : decimals; }

void GaugeWidget::setUnits(const char* units) {
  m_units[0] = '\0';
  if (units == nullptr) return;
  strncpy(m_units, units, sizeof(m_units) - 1);
  m_units[sizeof(m_units) - 1] = '\0';
}

bool GaugeWidget::setValue(float value) {
  if (!m_ready) return false;

  const float clamped = ocloud::clampFloat(value, m_min, m_max);
  const bool changed = clamped != m_value;
  m_value = clamped;

  const bool published = publishState();
  if (changed && m_onChange) m_onChange(m_value);
  return published;
}

bool GaugeWidget::publishState() {
  if (!isBegun()) return false;

  char value[24];
  ocloud::formatFloat(value, sizeof(value), m_value, m_decimals);

  char json[64];
  snprintf(json, sizeof(json), "{\"channel\":\"%s\",\"value\":%s}", channel(), value);
  return publishTelemetry("gauge", json);
}

bool GaugeWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;
  if (!m_ready) return false;

  float requested = 0.0f;
  if (!ocloud::getFloat(payload, "value", &requested)) {
    ackRejected(cmdId, ",\"error\":\"MISSING_VALUE\"");
    return false;
  }

  setValue(requested);

  char extra[40];
  char formatted[24];
  ocloud::formatFloat(formatted, sizeof(formatted), m_value, m_decimals);
  snprintf(extra, sizeof(extra), ",\"actual_value\":%s", formatted);
  ackApplied(cmdId, extra);
  return true;
}
