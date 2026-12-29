/*
 * Widget          : GMapWidget
 * Purpose         : Dashboard Google Map marker.
 * Channel         : required, identity only (the GPS topic is device-scoped)
 * Cloud -> device : {"latitude":..,"longitude":..} on devices/{id}/widgets/{ch}/set
 *                   (optional dashboard push; calls onLocationFromCloud())
 * Device -> cloud : {"latitude":..,"longitude":..,"has_fix":true,"fix_status":"FIX",...}
 *                   on devices/{id}/telemetry/gps (QoS 0)
 *
 * No GPS library is required: feed coordinates from any module (TinyGPS++,
 * NMEA parsing, a fixed location, or a simulator).
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class GMapWidget : public WidgetBase {
 public:
  GMapWidget();

  bool begin(const char* channel);

  // Minimum time between published positions (default 2000 ms). Set 0 to
  // publish every call. Returns false when throttled or invalid.
  void setMinInterval(uint32_t ms) { m_minInterval = ms; }
  uint32_t minInterval() const { return m_minInterval; }

  bool setLocation(double latitude, double longitude);
  bool setLocation(double latitude, double longitude, float altitude, float speed,
                   float heading, float accuracy = -1.0f, int satellites = -1);

  // Reports module status without inventing coordinates (NO_FIX, NO_DATA, ...).
  bool setNoFix(const char* fixStatus, int satellites = 0);

  bool hasFix() const { return m_hasFix; }
  double latitude() const { return m_latitude; }
  double longitude() const { return m_longitude; }

  // Fires when the dashboard pushes coordinates to this widget (optional use).
  void onLocationFromCloud(std::function<void(double, double)> callback) {
    m_onLocationFromCloud = callback;
  }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  uint32_t m_minInterval = 2000;
  unsigned long m_lastSentMs = 0;
  bool m_hasFix = false;
  double m_latitude = 0.0;
  double m_longitude = 0.0;
  float m_altitude = -999.0f;
  float m_speed = -1.0f;
  float m_heading = -1.0f;
  float m_accuracy = -1.0f;
  int m_satellites = -1;

  std::function<void(double, double)> m_onLocationFromCloud;
};
