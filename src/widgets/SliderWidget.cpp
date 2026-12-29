#include "SliderWidget.h"

#include <math.h>
#include <stdio.h>

#include "../CloudData.h"

SliderWidget::SliderWidget() : WidgetBase(WIDGET_TYPE_SLIDER, "slider") {}

bool SliderWidget::begin(const char* channel, long minValue, long maxValue, long step) {
  if (!WidgetBase::begin(channel)) return false;

  if (maxValue < minValue) {
    const long tmp = minValue;
    minValue = maxValue;
    maxValue = tmp;
  }
  if (step < 1) step = 1;

  m_min = minValue;
  m_max = maxValue;
  m_step = step;
  m_value = quantize(minValue);
  m_ready = true;
  return true;
}

void SliderWidget::setRange(long minValue, long maxValue) {
  if (maxValue < minValue) {
    const long tmp = minValue;
    minValue = maxValue;
    maxValue = tmp;
  }
  m_min = minValue;
  m_max = maxValue;
  m_value = quantize(m_value);
}

void SliderWidget::setStep(long step) {
  if (step < 1) step = 1;
  m_step = step;
  m_value = quantize(m_value);
}

long SliderWidget::quantize(long raw) const {
  const long clamped = ocloud::clampLong(raw, m_min, m_max);
  if (m_step <= 1) return clamped;

  const long steps = (long)lroundf((float)(clamped - m_min) / (float)m_step);
  return ocloud::clampLong(m_min + steps * m_step, m_min, m_max);
}

bool SliderWidget::setValue(long value) {
  if (!m_ready) return false;

  const long next = quantize(value);
  const bool changed = next != m_value;
  m_value = next;

  const bool published = publishState();
  if (changed && m_onChange) m_onChange(m_value);
  return published;
}

bool SliderWidget::publishState() {
  if (!isBegun()) return false;

  char json[48];
  snprintf(json, sizeof(json), "{\"value\":%ld}", m_value);
  return publishStateJson(json);
}

bool SliderWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;
  if (!m_ready) return false;

  long requested = 0;
  if (!ocloud::getInt(payload, "value", &requested) &&
      !ocloud::getInt(payload, "state", &requested)) {
    ackRejected(cmdId, ",\"error\":\"MISSING_VALUE\"");
    return false;
  }

  const long applied = quantize(requested);
  const bool changed = applied != m_value;
  m_value = applied;

  const bool published = publishState();

  char extra[48];
  snprintf(extra, sizeof(extra), ",\"actual_value\":%ld", m_value);
  ackApplied(cmdId, extra);

  if (changed && m_onChange) m_onChange(m_value);
  return published || !attached();
}
