/*
 * Widget          : WaterLevelWidget
 * Purpose         : Dashboard tank level indicator.
 * Channel         : required, sent in the payload (e.g. "V4")
 * Cloud -> device : {"percentage":55} or {"level_cm":42.5} on devices/{id}/widgets/{ch}/set
 *                   (optional override)
 * Device -> cloud : {"channel":"V4","level_cm":42.50,"percentage":63.42,
 *                    "distance_cm":21.00,"sensor_status":"OK"}
 *                   on devices/{id}/telemetry/water-level (QoS 0)
 *
 * No sensor driver is bundled: compute the level yourself (analog level
 * sensor, float switch array, pressure sensor) and hand the result to this
 * widget. Set the tank height once and the percentage is derived for you.
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class WaterLevelWidget : public WidgetBase {
 public:
  WaterLevelWidget();

  bool begin(const char* channel);

  // Tank geometry (optional). With a height set, updateFromLevelCm() computes
  // the percentage; capacity is kept as sketch-side metadata.
  void setTankHeightCm(float heightCm);
  void setTankCapacityLiters(float liters);
  float tankHeightCm() const { return m_tankHeightCm; }
  float tankCapacityLiters() const { return m_capacityLiters; }

  // Alarm thresholds in percent (0 disables a side).
  void setThresholds(float lowPercent, float highPercent);

  // Primary API: report a reading. distanceCm = -1 means "not available".
  bool setLevel(float levelCm, float percentage, float distanceCm = -1.0f,
                const char* sensorStatus = "OK");

  // Convenience: percentage derived from tankHeightCm (requires it to be set).
  bool updateFromLevelCm(float levelCm, float distanceCm = -1.0f);

  // Reports a sensor failure without a fabricated reading.
  bool setUnavailable(const char* sensorStatus = "DISCONNECTED");

  float percentage() const { return m_percentage; }
  float levelCm() const { return m_levelCm; }

  // Fires when the reading crosses a configured threshold.
  void onThreshold(std::function<void(bool belowLow, bool aboveHigh)> callback) {
    m_onThreshold = callback;
  }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  bool publishReading(float levelCm, float percentage, float distanceCm, const char* status);
  static bool isValidStatus(const char* status);

  float m_tankHeightCm = 0.0f;
  float m_capacityLiters = 0.0f;
  float m_lowThreshold = 0.0f;
  float m_highThreshold = 0.0f;
  float m_levelCm = 0.0f;
  float m_percentage = 0.0f;
  float m_distanceCm = -1.0f;
  char m_status[16] = "OK";
  bool m_ready = false;
  bool m_thresholdActive = false;
  bool m_lastBelowLow = false;
  bool m_lastAboveHigh = false;

  std::function<void(bool, bool)> m_onThreshold;
};
