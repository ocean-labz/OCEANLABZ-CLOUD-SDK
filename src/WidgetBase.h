/*
 * OceanLabz-Cloud-SDK - WidgetBase
 *
 * Every dashboard widget derives from this class. It owns only identity
 * (channel + type + stable widget id) and the shared publish/ack helpers, so a
 * new widget never needs to touch Wi-Fi, MQTT, TLS or JSON plumbing.
 *
 * To add a widget:
 *   1. Derive from WidgetBase and pass a WidgetType + action name.
 *   2. Implement onCloudSet() (cloud -> device) and publishState().
 *   3. Publish data with publishTelemetry()/publishStateJson().
 *   4. Register the instance with cloud.addWidget().
 */
#pragma once

#include <Arduino.h>

#include <functional>

#include "CloudConnection.h"
#include "OceanLabzCloudConfig.h"

class OceanCloud;

enum WidgetType : uint8_t {
  WIDGET_TYPE_SLIDER = 0,
  WIDGET_TYPE_SWITCH,
  WIDGET_TYPE_GMAP,
  WIDGET_TYPE_GAUGE,
  WIDGET_TYPE_WATER_LEVEL,
  WIDGET_TYPE_BATTERY,
  WIDGET_TYPE_SERIAL_MONITOR,
  WIDGET_TYPE_RESET,
  WIDGET_TYPE_RGB,
  WIDGET_TYPE_CUSTOM
};

class WidgetBase {
 public:
  WidgetBase(WidgetType type, const char* typeName);

  virtual ~WidgetBase() {}

  // Assigns the dashboard channel (e.g. "V0"). Case-insensitive; stored upper.
  bool begin(const char* channel);

  const char* channel() const { return m_channel; }
  WidgetType type() const { return m_type; }
  const char* typeName() const { return m_typeName; }
  bool isBegun() const { return m_begun; }

  // Most widgets need a dashboard channel. A widget that listens on the
  // device-wide commands topic (ResetWidget) overrides this to false.
  virtual bool usesChannel() const { return true; }

  // Stable 32-bit identifier derived from the channel, for logging/dedup.
  uint32_t widgetId() const { return m_widgetId; }

  // ---- Framework hooks -------------------------------------------------
  // Called when the cloud pushes a value/command to this widget's channel.
  // `cmdId` may be empty. Return true when the command was applied.
  virtual bool onCloudSet(const char* payload, size_t len, const char* cmdId) {
    (void)payload;
    (void)len;
    (void)cmdId;
    return false;
  }

  // Push the current local value to the dashboard. Returns false when the
  // value could not be sent (typically because the cloud is offline).
  virtual bool publishState() { return false; }

  // Called once per cloud.loop() while connected; must never block.
  virtual void loop() {}

  // Called on every (re)connect so widgets can re-report their state.
  virtual void onCloudConnected() { publishState(); }

  // Lets a widget own a device-wide command (for example the reset widget
  // handles {"action":"reset"}). Keeps the core free of widget-specific code.
  virtual bool handlesSystemCommand(const char* action) const {
    (void)action;
    return false;
  }
  virtual void onSystemCommand(const char* action, const char* payload, size_t len,
                               const char* cmdId) {
    (void)action;
    (void)payload;
    (void)len;
    (void)cmdId;
  }

  void attach(CloudConnection* connection) { m_conn = connection; }
  void attachCloud(OceanCloud* cloud) { m_cloud = cloud; }
  bool attached() const { return m_conn != nullptr; }

 protected:
  // Marks a widget that has no dashboard channel as ready for addWidget().
  void markChannelless() { m_begun = true; }

  // Publishes devices/{id}/widgets/{channel}/state (QoS 1).
  bool publishStateJson(const char* json);

  // Publishes devices/{id}/telemetry/{kind} (QoS 0).
  bool publishTelemetry(const char* kind, const char* json);

  // Reports the command result back on devices/{id}/command-ack.
  // `extraJson` must start with ',' or be nullptr, e.g. ",\"actual_state\":1".
  bool ackApplied(const char* cmdId, const char* extraJson = nullptr);
  bool ackRejected(const char* cmdId, const char* errorJson = nullptr);

  // Convenience wrapper: publishes to command-ack verbatim.
  bool publishCommandAck(const char* json);

  CloudConnection* m_conn = nullptr;
  OceanCloud* m_cloud = nullptr;

 private:
  WidgetType m_type;
  const char* m_typeName;
  char m_channel[16] = {0};
  uint32_t m_widgetId = 0;
  bool m_begun = false;
};

// FNV-1a over the channel name; constant for the lifetime of the widget.
uint32_t oceanWidgetIdFromChannel(const char* channel);
