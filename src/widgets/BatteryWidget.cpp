#include "BatteryWidget.h"

#include <stdio.h>
#include <string.h>

#include "../CloudData.h"

BatteryWidget::BatteryWidget() : WidgetBase(WIDGET_TYPE_BATTERY, "battery") {}

bool BatteryWidget::begin(const char* channel) {
  if (!WidgetBase::begin(channel)) return false;
  m_ready = true;
  return true;
}

bool BatteryWidget::publishReading() {
  if (!isBegun()) return false;

  char percentage[24];
  ocloud::formatFloat(percentage, sizeof(percentage), ocloud::clampFloat(m_percentage, 0.0f, 100.0f), 1);

  char json[128];
  int n = snprintf(json, sizeof(json), "{\"percentage\":%s", percentage);

  if (m_voltage > 0.0f) {
    char voltage[24];
    ocloud::formatFloat(voltage, sizeof(voltage), m_voltage, 2);
    n += snprintf(json + n, sizeof(json) - n, ",\"voltage\":%s", voltage);
  }

  n += snprintf(json + n, sizeof(json) - n, ",\"charging_state\":%d,\"status\":\"%s\"}",
                m_chargingState, m_status);
  if (n <= 0 || (size_t)n >= sizeof(json)) return false;

  return publishTelemetry("battery", json);
}

bool BatteryWidget::update(float percentage, float voltage, int chargingState,
                           const char* status) {
  if (!m_ready) return false;

  m_percentage = ocloud::clampFloat(percentage, 0.0f, 100.0f);
  m_voltage = voltage;
  m_chargingState = chargingState;

  strncpy(m_status, status == nullptr ? "OK" : status, sizeof(m_status) - 1);
  m_status[sizeof(m_status) - 1] = '\0';
  ocloud::toUpperInPlace(m_status);

  if (m_lowThreshold > 0.0f && m_onLowBattery) {
    const bool below = m_percentage <= m_lowThreshold;
    if (below != m_lowActive) {
      m_lowActive = below;
      if (below) m_onLowBattery(m_percentage);
    }
  }

  return publishReading();
}

bool BatteryWidget::setPercentage(float percentage) {
  return update(percentage, m_voltage, m_chargingState, m_status);
}

bool BatteryWidget::setVoltage(float voltage) {
  return update(m_percentage, voltage, m_chargingState, m_status);
}

bool BatteryWidget::setChargingState(int chargingState) {
  return update(m_percentage, m_voltage, chargingState, m_status);
}

bool BatteryWidget::setUnavailable() {
  if (!isBegun()) return false;
  strncpy(m_status, "UNAVAILABLE", sizeof(m_status) - 1);
  m_status[sizeof(m_status) - 1] = '\0';
  return publishTelemetry("battery", "{\"status\":\"UNAVAILABLE\",\"available\":false}");
}

bool BatteryWidget::publishState() {
  if (!isBegun()) return false;
  return publishReading();
}

bool BatteryWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;
  if (!m_ready) return false;

  float percentage = 0.0f;
  if (!ocloud::getFloat(payload, "percentage", &percentage)) {
    ackRejected(cmdId, ",\"error\":\"MISSING_VALUE\"");
    return false;
  }

  update(percentage, m_voltage, m_chargingState, m_status);
  ackApplied(cmdId);
  return true;
}
