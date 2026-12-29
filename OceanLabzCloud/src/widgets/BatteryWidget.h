/*
 * Widget          : BatteryWidget
 * Purpose         : Dashboard battery indicator.
 * Channel         : required, identity only (the battery topic is device-scoped)
 * Cloud -> device : {"percentage":55} on devices/{id}/widgets/{ch}/set
 * Device -> cloud : {"percentage":87.5,"voltage":4.02,"charging_state":1,"status":"OK"}
 *                   on devices/{id}/telemetry/battery (QoS 0)
 *
 * No battery gauge/charger IC is bundled: read the ADC or your fuel gauge and
 * pass the numbers in. `chargingState` is forwarded verbatim; the constants
 * below are a convenience for the common convention.
 */
#pragma once

#include <functional>

#include "../CloudData.h"
#include "../WidgetBase.h"

enum BatteryChargingState : int {
  BATTERY_UNKNOWN = 0,
  BATTERY_CHARGING = 1,
  BATTERY_DISCHARGING = 2,
  BATTERY_FULL = 3
};

class BatteryWidget : public WidgetBase {
 public:
  BatteryWidget();

  bool begin(const char* channel);

  // Primary API. Voltage < 0 means "not measured".
  bool update(float percentage, float voltage = -1.0f, int chargingState = BATTERY_UNKNOWN,
              const char* status = "OK");

  bool setPercentage(float percentage);
  bool setVoltage(float voltage);
  bool setChargingState(int chargingState);
  bool setUnavailable();

  float percentage() const { return m_percentage; }
  float voltage() const { return m_voltage; }
  int chargingState() const { return m_chargingState; }

  // Low-battery callback (fires once when crossing below the threshold).
  void setLowThreshold(float percentage) { m_lowThreshold = ocloud::clampFloat(percentage, 0.0f, 100.0f); }
  void onLowBattery(std::function<void(float)> callback) { m_onLowBattery = callback; }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  bool publishReading();

  float m_percentage = 0.0f;
  float m_voltage = -1.0f;
  int m_chargingState = BATTERY_UNKNOWN;
  char m_status[16] = "OK";
  float m_lowThreshold = 0.0f;
  bool m_lowActive = false;
  bool m_ready = false;

  std::function<void(float)> m_onLowBattery;
};
