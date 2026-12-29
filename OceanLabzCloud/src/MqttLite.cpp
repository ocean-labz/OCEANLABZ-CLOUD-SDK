#include "MqttLite.h"

#include <string.h>

MqttLite::MqttLite() {}

void MqttLite::setServer(const char* host, uint16_t port, bool tls) {
  if (host != nullptr) {
    strncpy(m_host, host, sizeof(m_host) - 1);
    m_host[sizeof(m_host) - 1] = '\0';
  }
  m_port = port;
  m_tls = tls;
}

void MqttLite::setClientId(const char* clientId) {
  if (clientId == nullptr) return;
  strncpy(m_clientId, clientId, sizeof(m_clientId) - 1);
  m_clientId[sizeof(m_clientId) - 1] = '\0';
}

void MqttLite::setCredentials(const char* username, const char* password) {
  m_username[0] = '\0';
  m_password[0] = '\0';
  if (username != nullptr) {
    strncpy(m_username, username, sizeof(m_username) - 1);
    m_username[sizeof(m_username) - 1] = '\0';
  }
  if (password != nullptr) {
    strncpy(m_password, password, sizeof(m_password) - 1);
    m_password[sizeof(m_password) - 1] = '\0';
  }
}

void MqttLite::setWill(const char* topic, const char* payload, uint8_t qos) {
  m_willTopic[0] = '\0';
  m_willPayload[0] = '\0';
  if (topic != nullptr && payload != nullptr) {
    strncpy(m_willTopic, topic, sizeof(m_willTopic) - 1);
    m_willTopic[sizeof(m_willTopic) - 1] = '\0';
    strncpy(m_willPayload, payload, sizeof(m_willPayload) - 1);
    m_willPayload[sizeof(m_willPayload) - 1] = '\0';
    m_willQos = qos > 2 ? 1 : qos;
  }
}

void MqttLite::setKeepAlive(uint16_t seconds) {
  m_keepAlive = seconds == 0 ? 30 : seconds;
}

size_t MqttLite::encodeRemainingLength(size_t len, uint8_t* out) {
  size_t i = 0;
  do {
    uint8_t encoded = (uint8_t)(len % 128);
    len /= 128;
    if (len > 0) encoded |= 0x80;
    out[i++] = encoded;
  } while (len > 0 && i < 4);
  return i;
}

const char* MqttLite::connackToString(uint8_t code) {
  switch (code) {
    case 0: return "CONNECTION_ACCEPTED";
    case 1: return "UNACCEPTABLE_PROTOCOL_VERSION";
    case 2: return "IDENTIFIER_REJECTED";
    case 3: return "SERVER_UNAVAILABLE";
    case 4: return "BAD_USERNAME_OR_PASSWORD";
    case 5: return "NOT_AUTHORIZED";
    default: return "UNKNOWN";
  }
}

bool MqttLite::writeAll(const uint8_t* data, size_t len) {
  if (m_stream == nullptr) return false;
  const size_t written = m_stream->write(data, len);
  return written == len;
}

bool MqttLite::writeFrame(uint8_t header, const uint8_t* body, size_t bodyLen) {
  uint8_t remaining[4];
  const size_t rlLen = encodeRemainingLength(bodyLen, remaining);

  if (1 + rlLen + bodyLen > OCEANLABZ_MQTT_TX_BUFFER) return false;

  uint8_t buffer[OCEANLABZ_MQTT_TX_BUFFER];
  size_t n = 0;
  buffer[n++] = header;
  for (size_t i = 0; i < rlLen; ++i) buffer[n++] = remaining[i];
  if (bodyLen > 0) {
    memcpy(buffer + n, body, bodyLen);
    n += bodyLen;
  }

  if (!writeAll(buffer, n)) {
    m_connected = false;
    return false;
  }
  m_lastTx = millis();
  return true;
}

bool MqttLite::connect() {
  if (m_stream == nullptr) return false;
  if (m_host[0] == '\0' || m_port == 0) return false;
  if (m_clientId[0] == '\0') return false;

  // TLS certificate validation needs a sane clock; CloudConnection guarantees
  // NTP sync before calling connect().
  if (m_stream->connected()) m_stream->stop();

  m_rxLen = 0;
  m_pingOutstanding = false;

  OCEANLABZ_DEBUGF("[OceanLabz] MQTT connecting to %s:%u (TLS: %s)\n", m_host, (unsigned)m_port, m_tls ? "yes" : "no");
  if (!m_stream->connect(m_host, m_port)) {
    m_stream->stop();
    m_connected = false;
    m_failures++;
    OCEANLABZ_DEBUGF("[OceanLabz] MQTT socket connect failed (attempt %u)\n", (unsigned)m_failures);
    return false;
  }

  // ----- CONNECT packet -----
  uint8_t body[640];
  size_t n = 0;

  auto appendString = [&body, &n](const char* s) -> bool {
    const size_t len = s == nullptr ? 0 : strlen(s);
    if (n + 2 + len > sizeof(body)) return false;
    body[n++] = (uint8_t)((len >> 8) & 0xFF);
    body[n++] = (uint8_t)(len & 0xFF);
    if (len > 0) {
      memcpy(body + n, s, len);
      n += len;
    }
    return true;
  };

  // Protocol name "MQTT", level 4 (v3.1.1)
  body[n++] = 0x00;
  body[n++] = 0x04;
  body[n++] = 'M';
  body[n++] = 'Q';
  body[n++] = 'T';
  body[n++] = 'T';
  body[n++] = 0x04;

  // Flags: clean session, Will QoS1, username + password.
  uint8_t flags = 0x02;
  const bool hasWill = m_willTopic[0] != '\0';
  if (hasWill) flags |= 0x04 | (uint8_t)((m_willQos & 0x03) << 3);
  const bool hasUser = m_username[0] != '\0';
  const bool hasPass = m_password[0] != '\0';
  if (hasUser) flags |= 0x80;
  if (hasPass) flags |= 0x40;
  body[n++] = flags;

  // Keep alive (seconds, big endian)
  body[n++] = (uint8_t)((m_keepAlive >> 8) & 0xFF);
  body[n++] = (uint8_t)(m_keepAlive & 0xFF);

  bool ok = appendString(m_clientId);
  if (ok && hasWill) {
    ok = appendString(m_willTopic) && appendString(m_willPayload);
  }
  if (ok && hasUser) ok = appendString(m_username);
  if (ok && hasPass) ok = appendString(m_password);
  if (!ok) {
    OCEANLABZ_DEBUGF("[OceanLabz] MQTT CONNECT frame too large\n");
    m_stream->stop();
    return false;
  }

  if (!writeFrame(0x10, body, n)) {
    m_stream->stop();
    return false;
  }

  // ----- CONNACK -----
  uint8_t connack[4] = {0, 0, 0, 0};
  size_t got = 0;
  const unsigned long deadline = millis() + 4000;
  while (got < 4 && (long)(deadline - millis()) > 0) {
    while (got < 4 && m_stream->available() > 0) {
      const int b = m_stream->read();
      if (b < 0) break;
      connack[got++] = (uint8_t)b;
    }
    if (got < 4) delay(10);
  }

  if (got >= 4 && connack[0] == 0x20 && connack[3] == 0x00) {
    m_connected = true;
    m_lastConnack = 0;
    m_failures = 0;
    m_lastTx = millis();
    m_pingOutstanding = false;
    OCEANLABZ_DEBUGF("[OceanLabz] MQTT connected as '%s'\n", m_clientId);
    if (m_onConnect) m_onConnect();
    return true;
  }

  m_lastConnack = got >= 4 ? connack[3] : 0xFF;
  if (got >= 4) {
    OCEANLABZ_DEBUGF("[OceanLabz] CONNACK rejected: %u (%s)\n", (unsigned)connack[3],
                     connackToString(connack[3]));
  } else {
    OCEANLABZ_DEBUGF("[OceanLabz] CONNACK timeout\n");
  }

  m_stream->stop();
  m_connected = false;
  m_failures++;
  return false;
}

void MqttLite::disconnect(bool graceful) {
  if (m_stream == nullptr) return;
  if (m_connected && graceful) {
    // 0xE0 0x00 tells the broker to discard the Last Will.
    const uint8_t packet[2] = {0xE0, 0x00};
    writeAll(packet, sizeof(packet));
  }
  m_connected = false;
  m_pingOutstanding = false;
  m_rxLen = 0;
  m_stream->stop();
  if (m_onDisconnect) m_onDisconnect();
}

bool MqttLite::publish(const char* topic, const char* payload, uint8_t qos, bool retain) {
  if (!m_connected || topic == nullptr) return false;
  if (qos > 1) qos = 1;

  const size_t topicLen = strlen(topic);
  const size_t payloadLen = payload == nullptr ? 0 : strlen(payload);

  uint8_t body[OCEANLABZ_MQTT_TX_BUFFER];
  size_t n = 0;
  if (2 + topicLen + (qos ? 2 : 0) + payloadLen > sizeof(body)) {
    OCEANLABZ_DEBUGF("[OceanLabz] MQTT publish dropped: frame exceeds TX buffer (%u bytes)\n",
                     (unsigned)(2 + topicLen + payloadLen));
    return false;
  }

  body[n++] = (uint8_t)((topicLen >> 8) & 0xFF);
  body[n++] = (uint8_t)(topicLen & 0xFF);
  memcpy(body + n, topic, topicLen);
  n += topicLen;

  if (qos > 0) {
    const uint16_t pid = m_packetId++;
    if (m_packetId == 0) m_packetId = 1;
    body[n++] = (uint8_t)((pid >> 8) & 0xFF);
    body[n++] = (uint8_t)(pid & 0xFF);
  }

  if (payloadLen > 0) {
    memcpy(body + n, payload, payloadLen);
    n += payloadLen;
  }

  const uint8_t header = (uint8_t)(0x30 | ((qos & 0x03) << 1) | (retain ? 0x01 : 0x00));
  return writeFrame(header, body, n);
}

bool MqttLite::subscribe(const char* topic, uint8_t qos) {
  if (!m_connected || topic == nullptr) return false;
  if (qos > 1) qos = 1;

  const size_t topicLen = strlen(topic);
  if (2 + 2 + topicLen + 1 > OCEANLABZ_MQTT_TX_BUFFER) return false;

  uint8_t body[OCEANLABZ_MQTT_TX_BUFFER];
  size_t n = 0;
  const uint16_t pid = m_packetId++;
  if (m_packetId == 0) m_packetId = 1;

  body[n++] = (uint8_t)((pid >> 8) & 0xFF);
  body[n++] = (uint8_t)(pid & 0xFF);
  body[n++] = (uint8_t)((topicLen >> 8) & 0xFF);
  body[n++] = (uint8_t)(topicLen & 0xFF);
  memcpy(body + n, topic, topicLen);
  n += topicLen;
  body[n++] = qos;

  return writeFrame(0x82, body, n);
}

bool MqttLite::sendPuback(uint16_t packetId) {
  uint8_t body[2] = {(uint8_t)((packetId >> 8) & 0xFF), (uint8_t)(packetId & 0xFF)};
  return writeFrame(0x40, body, 2);
}

void MqttLite::poll() {
  if (!m_connected || m_stream == nullptr) return;

  // Drain whatever the socket already has. Never block waiting for more.
  int available = m_stream->available();
  while (available-- > 0) {
    if (m_rxLen >= sizeof(m_rx)) break;
    const int b = m_stream->read();
    if (b < 0) break;
    m_rx[m_rxLen++] = (uint8_t)b;
  }

  parseIncoming();

  if (!m_stream->connected()) {
    m_connected = false;
    m_rxLen = 0;
    if (m_onDisconnect) m_onDisconnect();
    return;
  }

  const unsigned long now = millis();

  // Keepalive: ping at half the negotiated interval, give up if unanswered.
  if (m_pingOutstanding) {
    if (now - m_pingSentAt > 10000UL) {
      OCEANLABZ_DEBUGF("[OceanLabz] MQTT PINGRESP timeout, closing socket\n");
      m_connected = false;
      m_rxLen = 0;
      m_stream->stop();
      if (m_onDisconnect) m_onDisconnect();
      return;
    }
  } else if (now - m_lastTx >= (unsigned long)m_keepAlive * 500UL) {
    const uint8_t pingPacket[2] = {0xC0, 0x00};
    if (writeAll(pingPacket, sizeof(pingPacket))) {
      m_pingOutstanding = true;
      m_pingSentAt = now;
      m_lastTx = now;
    }
  }
}

void MqttLite::parseIncoming() {
  while (m_rxLen >= 2) {
    // Decode the variable-length "remaining length" field.
    size_t remainingLength = 0;
    size_t multiplier = 1;
    size_t headerLen = 1;

    while (true) {
      if (headerLen >= m_rxLen) return;  // need more bytes
      if (headerLen > 4) {
        // Malformed frame: the only safe recovery is a fresh socket.
        OCEANLABZ_DEBUGF("[OceanLabz] Malformed MQTT length field, reconnecting\n");
        m_connected = false;
        if (m_stream != nullptr) m_stream->stop();
        return;
      }
      const uint8_t encoded = m_rx[headerLen++];
      remainingLength += (size_t)(encoded & 0x7F) * multiplier;
      if ((encoded & 0x80) == 0) break;
      multiplier *= 128;
    }

    const size_t frameLen = headerLen + remainingLength;
    if (frameLen > sizeof(m_rx)) {
      OCEANLABZ_DEBUGF("[OceanLabz] MQTT frame (%u bytes) exceeds RX buffer, reconnecting\n",
                       (unsigned)frameLen);
      m_connected = false;
      if (m_stream != nullptr) m_stream->stop();
      return;
    }
    if (m_rxLen < frameLen) return;  // incomplete, wait for more

    const uint8_t header = m_rx[0];
    const uint8_t type = header & 0xF0;

    switch (type) {
      case 0x30:  // PUBLISH
        handlePublish(header, m_rx + headerLen, remainingLength);
        break;

      case 0x40:  // PUBACK - we do not retransmit, nothing to do
        break;

      case 0x90: {  // SUBACK
        if (remainingLength >= 2) {
          // Body: packet id (2 bytes) then one return code per topic.
          // 0x80 means the broker refused that topic, typically because the
          // device token's ACL does not cover it. Without this check a refused
          // subscription looks identical to a working one and every command
          // silently never arrives.
          bool rejected = false;
          for (size_t i = 2; i < remainingLength; ++i) {
            if (m_rx[headerLen + i] == 0x80) rejected = true;
          }
          if (rejected) {
            OCEANLABZ_DEBUGF(
                "[OceanLabz] Subscription REJECTED by the broker (SUBACK 0x80): "
                "the token is not allowed to subscribe to that topic\n");
          } else {
            OCEANLABZ_DEBUGF("[OceanLabz] Subscription acknowledged\n");
          }
        }
        break;
      }

      case 0xD0:  // PINGRESP
        m_pingOutstanding = false;
        break;

      case 0xE0:  // DISCONNECT from broker
        m_connected = false;
        if (m_stream != nullptr) m_stream->stop();
        if (m_onDisconnect) m_onDisconnect();
        return;

      default:
        break;
    }

    // Drop the parsed frame and keep any trailing bytes.
    const size_t leftover = m_rxLen - frameLen;
    if (leftover > 0) memmove(m_rx, m_rx + frameLen, leftover);
    m_rxLen = leftover;
  }
}

void MqttLite::handlePublish(uint8_t flags, const uint8_t* body, size_t len) {
  if (len < 2) return;

  const uint8_t qos = (uint8_t)((flags >> 1) & 0x03);
  const size_t topicLen = (size_t)(((uint16_t)body[0] << 8) | body[1]);
  if (topicLen == 0 || 2 + topicLen > len) return;

  char topic[96];
  const size_t copyLen = topicLen < sizeof(topic) - 1 ? topicLen : sizeof(topic) - 1;
  memcpy(topic, body + 2, copyLen);
  topic[copyLen] = '\0';

  size_t offset = 2 + topicLen;
  if (qos > 0) {
    if (offset + 2 > len) return;
    const uint16_t packetId = (uint16_t)(((uint16_t)body[offset] << 8) | body[offset + 1]);
    offset += 2;
    if (qos == 1) sendPuback(packetId);
  }

  const size_t payloadLen = len - offset;
  if (payloadLen >= sizeof(m_payloadBuffer)) {
    OCEANLABZ_DEBUGF("[OceanLabz] Dropped oversized MQTT payload (%u bytes)\n", (unsigned)payloadLen);
    return;
  }

  if (payloadLen > 0) memcpy(m_payloadBuffer, body + offset, payloadLen);
  m_payloadBuffer[payloadLen] = '\0';

  if (m_onMessage) m_onMessage(topic, m_payloadBuffer, payloadLen);
}
