/*
 * OceanLabz-Cloud-SDK - CloudConnection
 *
 * Owns everything network-related and is shared by every widget:
 *   - Wi-Fi association with non-blocking retry/backoff
 *   - NTP sync (TLS certificate validation needs a real clock)
 *   - Token-authenticated MQTT 3.1.1 over TLS to cloud.oceanlabz.com:8883
 *   - Topic naming  devices/{deviceId}/...
 *   - Presence (LWT + ONLINE status), 8 s heartbeat, reconnection
 *   - Bounded outbound publish helper and inbound dispatch
 *
 * Widgets never talk to the network directly; they call this class.
 */
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

#include <functional>

#include "MqttLite.h"
#include "OceanLabzCloudConfig.h"

class CloudConnection {
 public:
  typedef std::function<void(const char* topic, const char* payload, size_t len)> MessageCallback;
  typedef std::function<void(bool connected)> ConnectionCallback;

  CloudConnection();

  // Starts Wi-Fi and the cloud session. Wi-Fi association continues in the
  // background if the access point is not reachable yet.
  bool begin(const char* ssid, const char* password, const char* deviceId, const char* token,
             const char* host = "cloud.oceanlabz.com", uint16_t port = 8883, bool useTls = true,
             const char* firmwareVersion = OCEANLABZ_FIRMWARE_VERSION);

  // Non-blocking. Call from loop().
  void loop();

  // Device identity. The platform keys every topic on the device record id
  // ("dev_...") resolved from the device token, not on the display name, so
  // begin() asks the REST API for it once the Wi-Fi link and clock are ready
  // (the same HTTP bootstrap the console-generated firmware performs). Set
  // this to false to publish under exactly the id passed to begin().
  void setIdentityBootstrap(bool enabled) { m_bootstrapEnabled = enabled; }
  bool identityResolved() const { return m_bootstrapDone; }

  // REST base used for the identity bootstrap; defaults to https://<host>.
  void setApiBase(const char* url);
  const char* apiBase() const { return m_apiBase; }

  bool publish(const char* topic, const char* payload, uint8_t qos = 0, bool retain = false);

  // Publishes under devices/{deviceId}/<suffix>, e.g. "widgets/V1/state".
  bool publishDevice(const char* suffix, const char* payload, uint8_t qos = 0);

  bool subscribeDevice(const char* suffix, uint8_t qos = 1);

  bool connected() const { return m_mqtt.connected(); }
  bool wifiConnected() const { return m_wifiUp; }
  bool timeSynced() const;

  const char* deviceId() const { return m_deviceId; }
  const char* firmwareVersion() const { return m_firmwareVersion; }
  const char* host() const { return m_host; }
  uint16_t port() const { return m_port; }

  void onMessage(MessageCallback cb) { m_onMessage = cb; }
  void onConnectionChange(ConnectionCallback cb) { m_onConnectionChange = cb; }

  void setHeartbeatInterval(uint32_t ms) { m_heartbeatInterval = ms; }
  void setReconnectInterval(uint32_t ms) { m_reconnectInterval = ms; }

  // Replaces every occurrence of the device token with [REDACTED] so it can be
  // safely logged to the cloud serial monitor or USB serial.
  void redact(char* text, size_t size) const;

  // Graceful MQTT shutdown without triggering the Last Will (used by reset).
  void gracefulDisconnect();

  uint32_t lastPublishMs() const { return m_lastPublishMs; }

 private:
  void maintainWiFi();
  void startNtp();
  void maintainCloud();
  void handleMqttConnect();
  void sendHeartbeat();
  void reportConnection(bool connected);
  void applyMqttIdentity();
  bool bootstrapIdentity();

  WiFiClient m_tcp;
  WiFiClientSecure m_tls;
  MqttLite m_mqtt;

  char m_ssid[64] = {0};
  char m_password[64] = {0};
  char m_deviceId[40] = {0};
  char m_token[96] = {0};
  char m_host[64] = {0};
  char m_firmwareVersion[24] = {0};
  char m_topicPrefix[64] = {0};
  char m_apiBase[96] = {0};
  uint16_t m_port = 8883;
  bool m_useTls = true;
  bool m_started = false;

  bool m_wifiUp = false;
  bool m_wifiWasUp = false;
  unsigned long m_wifiRetryAt = 0;
  uint32_t m_wifiBackoffMs = 5000;
  bool m_ntpStarted = false;

  bool m_bootstrapEnabled = true;
  bool m_bootstrapDone = false;
  uint8_t m_bootstrapFailures = 0;
  unsigned long m_nextBootstrapAt = 0;
  uint32_t m_bootstrapBackoffMs = 2000;

  bool m_everConnected = false;
  bool m_reportedConnected = false;
  unsigned long m_nextConnectAt = 0;
  uint32_t m_connectBackoffMs = 1000;

  uint32_t m_heartbeatInterval = 8000;
  uint32_t m_reconnectInterval = 5000;
  unsigned long m_lastHeartbeat = 0;
  unsigned long m_lastPublishMs = 0;

  MessageCallback m_onMessage;
  ConnectionCallback m_onConnectionChange;
};
