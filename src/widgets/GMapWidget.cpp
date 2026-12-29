#include "GMapWidget.h"

#include <stdio.h>
#include <string.h>

#include "../CloudData.h"

GMapWidget::GMapWidget() : WidgetBase(WIDGET_TYPE_GMAP, "gps") {}

bool GMapWidget::begin(const char* channel) { return WidgetBase::begin(channel); }

bool GMapWidget::setLocation(double latitude, double longitude) {
  return setLocation(latitude, longitude, -999.0f, -1.0f, -1.0f, -1.0f, -1);
}

bool GMapWidget::setLocation(double latitude, double longitude, float altitude, float speed,
                             float heading, float accuracy, int satellites) {
  if (latitude < -90.0 || latitude > 90.0) return false;
  if (longitude < -180.0 || longitude > 180.0) return false;
  if (latitude == 0.0 && longitude == 0.0) return false;  // typical "no fix" sentinel

  const unsigned long now = millis();
  if (m_minInterval > 0 && m_lastSentMs != 0 && now - m_lastSentMs < m_minInterval) return false;

  char lat[20];
  char lon[20];
  if (ocloud::formatFloat(lat, sizeof(lat), latitude, 6) == 0) return false;
  if (ocloud::formatFloat(lon, sizeof(lon), longitude, 6) == 0) return false;

  char json[240];
  int n = snprintf(json, sizeof(json),
                   "{\"latitude\":%s,\"longitude\":%s,\"has_fix\":true,\"fix_status\":\"FIX\"", lat,
                   lon);

  char num[20];
  if (altitude > -900.0f) {
    ocloud::formatFloat(num, sizeof(num), altitude, 1);
    n += snprintf(json + n, sizeof(json) - n, ",\"altitude\":%s", num);
  }
  if (speed >= 0.0f) {
    ocloud::formatFloat(num, sizeof(num), speed, 1);
    n += snprintf(json + n, sizeof(json) - n, ",\"speed\":%s", num);
  }
  if (heading >= 0.0f) {
    ocloud::formatFloat(num, sizeof(num), heading, 1);
    n += snprintf(json + n, sizeof(json) - n, ",\"heading\":%s", num);
  }
  if (accuracy >= 0.0f) {
    ocloud::formatFloat(num, sizeof(num), accuracy, 1);
    n += snprintf(json + n, sizeof(json) - n, ",\"accuracy\":%s", num);
  }
  if (satellites >= 0) {
    n += snprintf(json + n, sizeof(json) - n, ",\"satellites\":%d", satellites);
  }
  if (n > 0 && (size_t)n < sizeof(json) - 1) {
    snprintf(json + n, sizeof(json) - n, "}");
  } else {
    return false;
  }

  const bool published = publishTelemetry("gps", json);
  if (!published && attached()) return false;

  m_hasFix = true;
  m_latitude = latitude;
  m_longitude = longitude;
  m_altitude = altitude;
  m_speed = speed;
  m_heading = heading;
  m_accuracy = accuracy;
  m_satellites = satellites;
  m_lastSentMs = now;
  return true;
}

bool GMapWidget::setNoFix(const char* fixStatus, int satellites) {
  char status[16];
  strncpy(status, fixStatus == nullptr ? "NO_FIX" : fixStatus, sizeof(status) - 1);
  status[sizeof(status) - 1] = '\0';
  ocloud::toUpperInPlace(status);

  char json[128];
  snprintf(json, sizeof(json), "{\"has_fix\":false,\"fix_status\":\"%s\",\"satellites\":%d}", status,
           satellites < 0 ? 0 : satellites);

  m_hasFix = false;
  return publishTelemetry("gps", json);
}

bool GMapWidget::publishState() {
  if (!isBegun() || !m_hasFix) return false;
  // Republish the last known position so the map marker survives reconnects.
  m_lastSentMs = 0;
  return setLocation(m_latitude, m_longitude, m_altitude, m_speed, m_heading, m_accuracy,
                     m_satellites);
}

bool GMapWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;

  float latitude = 0.0f;
  float longitude = 0.0f;
  if (!ocloud::getFloat(payload, "latitude", &latitude) ||
      (!ocloud::getFloat(payload, "longitude", &longitude) &&
       !ocloud::getFloat(payload, "lng", &longitude))) {
    ackRejected(cmdId, ",\"error\":\"MISSING_COORDINATES\"");
    return false;
  }

  if (latitude < -90.0f || latitude > 90.0f || longitude < -180.0f || longitude > 180.0f) {
    ackRejected(cmdId, ",\"error\":\"OUT_OF_RANGE\"");
    return false;
  }

  if (m_onLocationFromCloud) m_onLocationFromCloud((double)latitude, (double)longitude);
  ackApplied(cmdId);
  return true;
}
