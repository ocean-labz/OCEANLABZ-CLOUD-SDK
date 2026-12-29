#include "SwitchWidget.h"

#include <stdio.h>

#include "../CloudData.h"

SwitchWidget::SwitchWidget() : WidgetBase(WIDGET_TYPE_SWITCH, "switch") {}

bool SwitchWidget::begin(const char* channel, int pin, bool activeHigh) {
  if (!WidgetBase::begin(channel)) return false;

  m_pin = pin;
  m_activeHigh = activeHigh;
  m_state = false;
  m_ready = true;

  if (m_pin >= 0) {
    pinMode(m_pin, OUTPUT);
    writePin();
  }
  return true;
}

void SwitchWidget::setPin(int pin, bool activeHigh) {
  m_pin = pin;
  m_activeHigh = activeHigh;
  if (m_pin >= 0) {
    pinMode(m_pin, OUTPUT);
    writePin();
  }
}

void SwitchWidget::writePin() {
  if (m_pin < 0) return;
  const bool level = m_activeHigh ? m_state : !m_state;
  digitalWrite(m_pin, level ? HIGH : LOW);
}

void SwitchWidget::setState(bool on, bool report) {
  const bool changed = on != m_state;
  m_state = on;
  writePin();

  if (changed && m_onChange) m_onChange(m_state);
  if (report) publishState();
}

bool SwitchWidget::publishState() {
  if (!isBegun()) return false;

  char json[48];
  snprintf(json, sizeof(json), "{\"actual_state\":%d,\"state\":%d}", m_state ? 1 : 0,
           m_state ? 1 : 0);
  return publishStateJson(json);
}

bool SwitchWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;
  if (!m_ready) return false;

  bool requested = false;
  if (!ocloud::getBool(payload, "state", &requested) &&
      !ocloud::getBool(payload, "value", &requested)) {
    ackRejected(cmdId, ",\"error\":\"MISSING_STATE\"");
    return false;
  }

  setState(requested, false);
  const bool published = publishState();

  char extra[48];
  snprintf(extra, sizeof(extra), ",\"actual_state\":%d", m_state ? 1 : 0);
  ackApplied(cmdId, extra);
  return published || !attached();
}
