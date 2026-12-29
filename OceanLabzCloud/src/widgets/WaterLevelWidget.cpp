#include "WaterLevelWidget.h"

#include <stdio.h>
#include <string.h>

#include "../CloudData.h"

WaterLevelWidget::WaterLevelWidget() : WidgetBase(WIDGET_TYPE_WATER_LEVEL, "water_level") {}

bool WaterLevelWidget::begin(const char* channel) {
  if (!WidgetBase::begin(channel)) return false;
  m_ready = true;
  return true;
}

void WaterLevelWidget::setTankHeightCm(float heightCm) {
  m_tankHeightCm = heightCm > 0.0f ? heightCm : 0.0f;
}

void WaterLevelWidget::setTankCapacityLiters(float liters) {
  m_capacityLiters = liters > 0.0f ? liters : 0.0f;
}

void WaterLevelWidget::setThresholds(float lowPercent, float highPercent) {
  m_lowThreshold = ocloud::clampFloat(lowPercent, 0.0f, 100.0f);
  m_highThreshold = ocloud::clampFloat(highPercent, 0.0f, 100.0f);
  m_thresholdActive = m_lowThreshold > 0.0f || m_highThreshold > 0.0f;
}

bool WaterLevelWidget::isValidStatus(const char* status) {
  return ocloud::equalsIgnoreCase(status, "OK") || ocloud::equalsIgnoreCase(status, "DISCONNECTED") ||
         ocloud::equalsIgnoreCase(status, "TIMEOUT") || ocloud::equalsIgnoreCase(status, "OUT_OF_RANGE") ||
         ocloud::equalsIgnoreCase(status, "ERROR");
}

bool WaterLevelWidget::publishReading(float levelCm, float percentage, float distanceCm,
                                      const char* status) {
  char level[24];
  char percentageText[24];
  ocloud::formatFloat(level, sizeof(level), levelCm < 0.0f ? 0.0f : levelCm, 2);
  ocloud::formatFloat(percentageText, sizeof(percentageText),
                      ocloud::clampFloat(percentage, 0.0f, 100.0f), 2);

  char json[160];
  int n = snprintf(json, sizeof(json),
                   "{\"channel\":\"%s\",\"level_cm\":%s,\"percentage\":%s", channel(), level,
                   percentageText);

  if (distanceCm >= 0.0f) {
    char distance[24];
    ocloud::formatFloat(distance, sizeof(distance), distanceCm, 2);
    n += snprintf(json + n, sizeof(json) - n, ",\"distance_cm\":%s", distance);
  }

  const char* safeStatus = isValidStatus(status) ? status : "ERROR";
  n += snprintf(json + n, sizeof(json) - n, ",\"sensor_status\":\"%s\"}", safeStatus);
  if (n <= 0 || (size_t)n >= sizeof(json)) return false;

  return publishTelemetry("water-level", json);
}

bool WaterLevelWidget::setLevel(float levelCm, float percentage, float distanceCm,
                                const char* sensorStatus) {
  if (!m_ready) return false;

  if (levelCm < 0.0f) levelCm = 0.0f;
  const float clampedPercentage = ocloud::clampFloat(percentage, 0.0f, 100.0f);
  const char* status = sensorStatus == nullptr ? "OK" : sensorStatus;

  const bool published = publishReading(levelCm, clampedPercentage, distanceCm, status);

  m_levelCm = levelCm;
  m_percentage = clampedPercentage;
  m_distanceCm = distanceCm;
  strncpy(m_status, isValidStatus(status) ? status : "ERROR", sizeof(m_status) - 1);
  m_status[sizeof(m_status) - 1] = '\0';

  if (m_thresholdActive && m_onThreshold) {
    const bool belowLow = m_lowThreshold > 0.0f && clampedPercentage <= m_lowThreshold;
    const bool aboveHigh = m_highThreshold > 0.0f && clampedPercentage >= m_highThreshold;
    if (belowLow != m_lastBelowLow || aboveHigh != m_lastAboveHigh) {
      m_lastBelowLow = belowLow;
      m_lastAboveHigh = aboveHigh;
      m_onThreshold(belowLow, aboveHigh);
    }
  }

  return published;
}

bool WaterLevelWidget::updateFromLevelCm(float levelCm, float distanceCm) {
  if (m_tankHeightCm <= 0.0f) {
    OCEANLABZ_DEBUGF("[OceanLabz] WaterLevel: call setTankHeightCm() before updateFromLevelCm()\n");
    return false;
  }
  const float percentage = ocloud::clampFloat(levelCm / m_tankHeightCm * 100.0f, 0.0f, 100.0f);
  return setLevel(levelCm, percentage, distanceCm, "OK");
}

bool WaterLevelWidget::setUnavailable(const char* sensorStatus) {
  if (!m_ready) return false;

  const char* status = sensorStatus == nullptr ? "DISCONNECTED" : sensorStatus;
  const bool published = publishReading(m_levelCm, m_percentage, -1.0f, status);

  strncpy(m_status, isValidStatus(status) ? status : "ERROR", sizeof(m_status) - 1);
  m_status[sizeof(m_status) - 1] = '\0';
  return published;
}

bool WaterLevelWidget::publishState() {
  if (!isBegun()) return false;
  return publishReading(m_levelCm, m_percentage, m_distanceCm, m_status);
}

bool WaterLevelWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;
  if (!m_ready) return false;

  // A water-level widget is normally read-only from the dashboard's point of
  // view, but we accept an explicit level/percentage override when one arrives.
  float percentage = 0.0f;
  float levelCm = 0.0f;
  const bool hasPercentage = ocloud::getFloat(payload, "percentage", &percentage);
  const bool hasLevel = ocloud::getFloat(payload, "level_cm", &levelCm);

  if (!hasPercentage && !hasLevel) {
    ackRejected(cmdId, ",\"error\":\"MISSING_VALUE\"");
    return false;
  }

  if (!hasPercentage && m_tankHeightCm > 0.0f) {
    percentage = ocloud::clampFloat(levelCm / m_tankHeightCm * 100.0f, 0.0f, 100.0f);
  }

  setLevel(levelCm, percentage, -1.0f, "OK");

  char extra[40];
  char formatted[24];
  ocloud::formatFloat(formatted, sizeof(formatted), m_percentage, 2);
  snprintf(extra, sizeof(extra), ",\"actual_value\":%s", formatted);
  ackApplied(cmdId, extra);
  return true;
}
