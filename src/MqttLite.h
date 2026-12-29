/*
 * OceanLabz-Cloud-SDK - MqttLite
 *
 * A small MQTT 3.1.1 client that speaks exactly the frames the OceanLabz
 * broker expects: CONNECT (clean session + QoS1 Last Will), SUBSCRIBE (QoS1),
 * PUBLISH (QoS0/QoS1), PINGREQ/PINGRESP and graceful DISCONNECT.
 *
 * It deliberately owns no network objects: the caller supplies a connected
 * Client (WiFiClientSecure for TLS), which CloudConnection manages.
 */
#pragma once

#include <Arduino.h>
#include <Client.h>

#include <functional>

#include "OceanLabzCloudConfig.h"

class MqttLite {
 public:
  typedef std::function<void(const char* topic, const char* payload, size_t len)> MessageCallback;
  typedef std::function<void()> EventCallback;

  MqttLite();

  void setStream(Client* stream) { m_stream = stream; }
  void setServer(const char* host, uint16_t port, bool tls);
  void setClientId(const char* clientId);
  void setCredentials(const char* username, const char* password);
  void setWill(const char* topic, const char* payload, uint8_t qos = 1);
  void setKeepAlive(uint16_t seconds);

  void onMessage(MessageCallback cb) { m_onMessage = cb; }
  void onConnect(EventCallback cb) { m_onConnect = cb; }
  void onDisconnect(EventCallback cb) { m_onDisconnect = cb; }

  // Blocking TCP/TLS connect + CONNACK wait. Only ever called from
  // CloudConnection's reconnect path, never from the main loop body.
  bool connect();

  // Graceful DISCONNECT (suppresses the broker's Last Will) then close.
  void disconnect(bool graceful = true);

  // Non-blocking: reads whatever bytes are available and dispatches complete
  // frames. Returns immediately when nothing is pending.
  void poll();

  bool connected() const { return m_connected; }

  bool publish(const char* topic, const char* payload, uint8_t qos = 0, bool retain = false);
  bool subscribe(const char* topic, uint8_t qos = 1);

  uint8_t lastConnackCode() const { return m_lastConnack; }
  uint32_t consecutiveFailures() const { return m_failures; }
  void resetFailures() { m_failures = 0; }
  bool pingOutstanding() const { return m_pingOutstanding; }

  static const char* connackToString(uint8_t code);

 private:
  bool writeAll(const uint8_t* data, size_t len);
  bool writeFrame(uint8_t header, const uint8_t* body, size_t bodyLen);
  void parseIncoming();
  void handlePublish(uint8_t flags, const uint8_t* body, size_t len);
  bool sendPuback(uint16_t packetId);
  static size_t encodeRemainingLength(size_t len, uint8_t* out);

  Client* m_stream = nullptr;
  char m_host[64] = {0};
  uint16_t m_port = 0;
  bool m_tls = true;

  char m_clientId[64] = {0};
  char m_username[80] = {0};
  char m_password[96] = {0};
  char m_willTopic[80] = {0};
  char m_willPayload[160] = {0};
  uint8_t m_willQos = 1;

  uint16_t m_keepAlive = 30;
  uint16_t m_packetId = 1;

  bool m_connected = false;
  uint8_t m_lastConnack = 0xFF;
  uint32_t m_failures = 0;

  unsigned long m_lastTx = 0;
  unsigned long m_pingSentAt = 0;
  bool m_pingOutstanding = false;

  uint8_t m_rx[OCEANLABZ_MQTT_RX_BUFFER];
  size_t m_rxLen = 0;
  char m_payloadBuffer[OCEANLABZ_MQTT_RX_BUFFER];

  MessageCallback m_onMessage;
  EventCallback m_onConnect;
  EventCallback m_onDisconnect;
};
