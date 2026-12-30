#include "CloudConnection.h"

#include <HTTPClient.h>
#include <string.h>
#include <time.h>

#include "CloudData.h"

CloudConnection::CloudConnection() {}

bool CloudConnection::begin(const char* ssid, const char* password, const char* deviceId,
                            const char* token, const char* host, uint16_t port, bool useTls,
                            const char* firmwareVersion) {
  if (deviceId == nullptr || deviceId[0] == '\0') {
    OCEANLABZ_DEBUGF("[OceanLabz] begin() rejected: device ID is required\n");
    return false;
  }
  if (token == nullptr || token[0] == '\0') {
    OCEANLABZ_DEBUGF("[OceanLabz] begin() rejected: device token is required\n");
    return false;
  }

  // Credentials are copied; the caller may pass literals, String::c_str(), or
  // stack buffers without lifetime concerns.
  auto copyField = [](char* dst, size_t dstSize, const char* src) {
    if (src == nullptr) {
      dst[0] = '\0';
      return;
    }
    strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
  };

  copyField(m_ssid, sizeof(m_ssid), ssid);
  copyField(m_password, sizeof(m_password), password);
  copyField(m_deviceId, sizeof(m_deviceId), deviceId);
  copyField(m_token, sizeof(m_token), token);
  copyField(m_host, sizeof(m_host), host == nullptr ? "cloud.oceanlabz.com" : host);
  copyField(m_firmwareVersion, sizeof(m_firmwareVersion),
            firmwareVersion == nullptr ? OCEANLABZ_FIRMWARE_VERSION : firmwareVersion);

  m_port = port == 0 ? 8883 : port;
  m_useTls = useTls;

  if (m_apiBase[0] == '\0') snprintf(m_apiBase, sizeof(m_apiBase), "https://%s", m_host);
  m_bootstrapDone = !m_bootstrapEnabled;
  m_bootstrapFailures = 0;
  m_bootstrapBackoffMs = 2000;
  m_nextBootstrapAt = 0;

  snprintf(m_topicPrefix, sizeof(m_topicPrefix), "devices/%s/", m_deviceId);

  // ----- Wi-Fi -----
  if (m_ssid[0] != '\0') {
    // Let the power rail settle after boot before the radio starts. Starting
    // Wi-Fi immediately overlaps the boot inrush with the RF calibration and
    // first transmit spike, which browns out boards on weak USB supplies
    // ("E BOD: Brownout detector was triggered" reboot loops before setup()
    // can print anything).
    delay(300);

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.begin(m_ssid, m_password);
    }

    // The core defaults to 19.5 dBm, the largest current spike on a
    // USB-powered board and the usual trigger for
    // "E BOD: Brownout detector was triggered" reboot loops - which the
    // dashboard shows as a device that keeps flicking between online and
    // offline. Reduce the transmit power right after begin() so the
    // association runs at reduced power too (before, the first scan went out
    // at the 19.5 dBm default); a sketch may raise it again with
    // WiFi.setTxPower() after begin().
    WiFi.setTxPower(OCEANLABZ_WIFI_TX_POWER);

    m_wifiRetryAt = millis() + 15000UL;
  }

  // ----- MQTT session -----
  Client* stream = nullptr;
  if (m_useTls) {
    m_tls.setHandshakeTimeout(12);
    m_tls.setTimeout(5000);
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
    m_tls.useBuiltinCACertBundle();
#elif defined(ESP_IDF_VERSION_MAJOR) && (ESP_IDF_VERSION_MAJOR >= 4)
    m_tls.setCACertBundle(esp_crt_bundle_attach);
#else
    OCEANLABZ_DEBUGF("[OceanLabz] No CA bundle available; refusing insecure TLS\n");
    return false;
#endif
    stream = &m_tls;
  } else {
    m_tcp.setTimeout(5000);
    stream = &m_tcp;
  }

  m_mqtt.setStream(stream);
  applyMqttIdentity();

  m_mqtt.onMessage([this](const char* topic, const char* payload, size_t len) {
    if (m_onMessage) m_onMessage(topic, payload, len);
  });
  m_mqtt.onConnect([this]() { handleMqttConnect(); });
  m_mqtt.onDisconnect([this]() { reportConnection(false); });

  m_started = true;

  OCEANLABZ_DEBUGF("\n=======================================================\n");
  OCEANLABZ_DEBUGF("[OceanLabz] Device ID: %s\n", m_deviceId);
  OCEANLABZ_DEBUGF("[OceanLabz] Broker:    %s:%u (TLS: %s)\n", m_host, (unsigned)m_port,
                   m_useTls ? "yes" : "no");
  OCEANLABZ_DEBUGF("[OceanLabz] Firmware:  %s\n", m_firmwareVersion);
  OCEANLABZ_DEBUGF("=======================================================\n");

  return true;
}

void CloudConnection::setApiBase(const char* url) {
  if (url == nullptr || url[0] == '\0') return;
  strncpy(m_apiBase, url, sizeof(m_apiBase) - 1);
  m_apiBase[sizeof(m_apiBase) - 1] = '\0';
  // Tolerate a trailing slash in the configured base.
  const size_t len = strlen(m_apiBase);
  if (len > 0 && m_apiBase[len - 1] == '/') m_apiBase[len - 1] = '\0';
}

// Applies the current identity to MQTT: topic namespace, client id and will.
// Called from begin() and again after the HTTP bootstrap resolves the id.
void CloudConnection::applyMqttIdentity() {
  snprintf(m_topicPrefix, sizeof(m_topicPrefix), "devices/%s/", m_deviceId);

  m_mqtt.setServer(m_host, m_port, m_useTls);
  m_mqtt.setClientId(m_deviceId);
  // The platform authenticates devices with the token as both username and
  // password; there is no separate API key.
  m_mqtt.setCredentials(m_token, m_token);
  m_mqtt.setKeepAlive(30);

  // Publish the will relative to the resolved namespace.
  char willTopic[80];
  snprintf(willTopic, sizeof(willTopic), "%sstatus", m_topicPrefix);
  m_mqtt.setWill(willTopic, "{\"status\":\"OFFLINE\",\"reason\":\"lwt\"}", 1);
}

/**
 * Resolves the device record id from the token through the platform REST API.
 * The dashboard, the broker ACLs and the widget topics are all keyed on this
 * id, so a display name passed to begin() would otherwise open a session on a
 * topic namespace the console never watches: the device shows OFFLINE and its
 * widget commands never arrive.
 *
 * Blocking (one HTTPS round trip) and only called from maintainCloud(), which
 * runs from loop() while the session is not up yet.
 */
bool CloudConnection::bootstrapIdentity() {
  if (m_bootstrapDone) return true;
  if (WiFi.status() != WL_CONNECTED) return false;

  char url[160];
  snprintf(url, sizeof(url), "%s/api/v1/device/heartbeat", m_apiBase);

  WiFiClientSecure client;
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  client.useBuiltinCACertBundle();
#elif defined(ESP_IDF_VERSION_MAJOR) && (ESP_IDF_VERSION_MAJOR >= 4)
  client.setCACertBundle(esp_crt_bundle_attach);
#else
  OCEANLABZ_DEBUGF("[OceanLabz] Identity bootstrap needs a CA bundle; keeping '%s'\n",
                   m_deviceId);
  m_bootstrapDone = true;
  return true;
#endif
  client.setTimeout(5000);

  HTTPClient http;
  if (!http.begin(client, url)) {
    OCEANLABZ_DEBUGF("[OceanLabz] Identity bootstrap: cannot open %s\n", url);
    return false;
  }
  http.setTimeout(8000);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Token", m_token);

  char body[128];
  snprintf(body, sizeof(body), "{\"firmware_version\":\"%s\",\"uptime\":%lu}",
           m_firmwareVersion, (unsigned long)(millis() / 1000UL));

  const int code = http.POST(body);
  if (code != 200) {
    OCEANLABZ_DEBUGF("[OceanLabz] Identity bootstrap failed (HTTP %d); will retry\n", code);
    http.end();
    return false;
  }

  const String response = http.getString();
  http.end();

  char resolved[40];
  if (ocloud::getString(response.c_str(), "device_id", resolved, sizeof(resolved))) {
    if (strcmp(resolved, m_deviceId) != 0) {
      OCEANLABZ_DEBUGF("[OceanLabz] Device ID resolved from token: %s (configured: %s)\n",
                       resolved, m_deviceId);
      strncpy(m_deviceId, resolved, sizeof(m_deviceId) - 1);
      m_deviceId[sizeof(m_deviceId) - 1] = '\0';
      applyMqttIdentity();
    }
  } else {
    // Older gateways may omit the id; the configured one is the best we have.
    OCEANLABZ_DEBUGF("[OceanLabz] Identity bootstrap returned no device_id; keeping '%s'\n",
                     m_deviceId);
  }

  OCEANLABZ_DEBUGF("[OceanLabz] Cloud identity: %s\n", m_deviceId);
  return true;
}

bool CloudConnection::timeSynced() const {
  return time(nullptr) > 1700000000;
}

void CloudConnection::startNtp() {
  if (m_ntpStarted) return;
  m_ntpStarted = true;
  OCEANLABZ_DEBUGF("[OceanLabz] Synchronizing clock via NTP (required for TLS)\n");
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
}

void CloudConnection::maintainWiFi() {
  const wl_status_t status = WiFi.status();

  if (status == WL_CONNECTED) {
    if (!m_wifiWasUp) {
      m_wifiWasUp = true;
      m_wifiUp = true;
      m_wifiBackoffMs = 5000;
      // Re-apply the low TX power: the radio may come up at the 19.5 dBm
      // default again after an association retry.
      WiFi.setTxPower(OCEANLABZ_WIFI_TX_POWER);
      OCEANLABZ_DEBUGF("[OceanLabz] Wi-Fi connected: %s (RSSI %d dBm)\n",
                       WiFi.localIP().toString().c_str(), WiFi.RSSI());
      if (m_useTls) startNtp();
      // Give the session a fresh start after any interruption.
      m_nextConnectAt = 0;
    }
    return;
  }

  if (m_wifiWasUp) {
    m_wifiWasUp = false;
    m_wifiUp = false;
    OCEANLABZ_DEBUGF("[OceanLabz] Wi-Fi lost (status %d); reconnecting\n", (int)status);
    m_ntpStarted = false;
  }
  m_wifiUp = false;

  if (m_ssid[0] == '\0') return;
  if ((long)(millis() - m_wifiRetryAt) < 0) return;

  // Only re-issue begin() for terminal states; while the stack is still
  // associating, let it finish.
  if (status == WL_IDLE_STATUS || status == WL_DISCONNECTED || status == WL_CONNECT_FAILED ||
      status == WL_NO_SSID_AVAIL || status == WL_CONNECTION_LOST) {
    OCEANLABZ_DEBUGF("[OceanLabz] Re-associating Wi-Fi (status %d)\n", (int)status);
    WiFi.disconnect(false, false);
    WiFi.begin(m_ssid, m_password);
  }

  m_wifiRetryAt = millis() + m_wifiBackoffMs;
  m_wifiBackoffMs = m_wifiBackoffMs < 30000UL ? m_wifiBackoffMs * 2UL : 30000UL;
}

void CloudConnection::handleMqttConnect() {
  m_everConnected = true;
  m_connectBackoffMs = 1000;
  m_nextConnectAt = 0;

  OCEANLABZ_DEBUGF("[OceanLabz] Topics: devices/%s/{status,heartbeat,widgets/+/set}\n",
                   m_deviceId);

  char topic[96];
  char payload[192];

  // Presence
  snprintf(topic, sizeof(topic), "%sstatus", m_topicPrefix);
  snprintf(payload, sizeof(payload),
           "{\"status\":\"ONLINE\",\"firmware_version\":\"%s\",\"ip\":\"%s\"}", m_firmwareVersion,
           WiFi.localIP().toString().c_str());
  m_mqtt.publish(topic, payload, 1);

  // Command + widget subscriptions (the platform's fixed contract).
  snprintf(topic, sizeof(topic), "%scommands", m_topicPrefix);
  m_mqtt.subscribe(topic, 1);
  snprintf(topic, sizeof(topic), "%swidgets/+/set", m_topicPrefix);
  m_mqtt.subscribe(topic, 1);

  m_lastHeartbeat = 0;
  sendHeartbeat();
  reportConnection(true);
}

void CloudConnection::sendHeartbeat() {
  char topic[96];
  char payload[224];
  snprintf(topic, sizeof(topic), "%sheartbeat", m_topicPrefix);
  snprintf(payload, sizeof(payload),
           "{\"firmware_version\":\"%s\",\"uptime\":%lu,\"rssi\":%d,\"free_heap\":%u,\"ip\":\"%s\"}",
           m_firmwareVersion, (unsigned long)(millis() / 1000UL), WiFi.RSSI(),
           (unsigned)ESP.getFreeHeap(), WiFi.localIP().toString().c_str());
  m_mqtt.publish(topic, payload, 1);
}

void CloudConnection::reportConnection(bool connected) {
  if (m_reportedConnected == connected) return;
  m_reportedConnected = connected;
  if (connected) {
    OCEANLABZ_DEBUGF("[OceanLabz] Cloud session established\n");
  } else {
    OCEANLABZ_DEBUGF("[OceanLabz] Cloud session lost; will retry\n");
  }
  if (m_onConnectionChange) m_onConnectionChange(connected);
}

void CloudConnection::maintainCloud() {
  if (!m_wifiUp) return;

  // Resolve the device record id from the token before the first CONNECT, so
  // the session uses the namespace the console is watching. If the API cannot
  // be reached we still fall back to the configured id after a few tries, so
  // a private broker keeps working.
  if (!m_bootstrapDone) {
    if (m_useTls && !timeSynced()) return;
    if ((long)(millis() - m_nextBootstrapAt) < 0) return;

    if (!bootstrapIdentity()) {
      if (m_bootstrapFailures < 255) m_bootstrapFailures++;
      m_bootstrapBackoffMs = m_bootstrapBackoffMs < 30000UL ? m_bootstrapBackoffMs * 2UL : 30000UL;
      m_nextBootstrapAt = millis() + m_bootstrapBackoffMs;
      if (m_bootstrapFailures >= 3) {
        m_bootstrapDone = true;
        OCEANLABZ_DEBUGF(
            "[OceanLabz] Identity bootstrap unavailable; using configured ID '%s'. "
            "If the dashboard shows OFFLINE, use the device ID from the console.\n",
            m_deviceId);
      }
      return;
    }
    m_bootstrapDone = true;
    m_bootstrapBackoffMs = 2000;
  }

  if (m_mqtt.connected()) {
    if (m_useTls && !timeSynced()) return;  // clock went away; keep session, skip heartbeats
    const unsigned long now = millis();
    if (m_lastHeartbeat == 0 || now - m_lastHeartbeat >= m_heartbeatInterval) {
      m_lastHeartbeat = now;
      sendHeartbeat();
    }
    return;
  }

  // TLS needs a trustworthy clock before we may validate the certificate.
  if (m_useTls && !timeSynced()) return;
  if ((long)(millis() - m_nextConnectAt) < 0) return;

  if (m_mqtt.connect()) return;

  // Failed: back off, and refresh the TLS socket state after repeated errors.
  if (m_mqtt.consecutiveFailures() >= 3) {
    OCEANLABZ_DEBUGF("[OceanLabz] Multiple MQTT failures; resetting network state\n");
    m_mqtt.resetFailures();
    WiFi.disconnect(false, false);
    m_wifiWasUp = false;
    m_wifiUp = false;
    m_wifiRetryAt = millis() + 2000UL;
    return;
  }

  m_connectBackoffMs = m_connectBackoffMs < 30000UL ? m_connectBackoffMs * 2UL : 30000UL;
  m_nextConnectAt = millis() + m_connectBackoffMs + (uint32_t)random(0, 500);
}

void CloudConnection::loop() {
  if (!m_started) return;
  maintainWiFi();
  m_mqtt.poll();
  maintainCloud();
}

bool CloudConnection::publish(const char* topic, const char* payload, uint8_t qos, bool retain) {
  if (topic == nullptr) return false;
  if (!m_mqtt.connected()) return false;
  const bool ok = m_mqtt.publish(topic, payload == nullptr ? "" : payload, qos, retain);
  if (ok) m_lastPublishMs = millis();
  return ok;
}

bool CloudConnection::publishDevice(const char* suffix, const char* payload, uint8_t qos) {
  if (suffix == nullptr) return false;
  char topic[128];
  const int written = snprintf(topic, sizeof(topic), "%s%s", m_topicPrefix, suffix);
  if (written < 0 || (size_t)written >= sizeof(topic)) return false;
  return publish(topic, payload, qos);
}

bool CloudConnection::subscribeDevice(const char* suffix, uint8_t qos) {
  if (suffix == nullptr || !m_mqtt.connected()) return false;
  char topic[128];
  const int written = snprintf(topic, sizeof(topic), "%s%s", m_topicPrefix, suffix);
  if (written < 0 || (size_t)written >= sizeof(topic)) return false;
  return m_mqtt.subscribe(topic, qos);
}

void CloudConnection::redact(char* text, size_t size) const {
  if (text == nullptr || size == 0) return;
  const size_t tokenLen = strlen(m_token);
  if (tokenLen < 6) return;

  const char* replacement = "[REDACTED]";
  char* pos = text;
  while ((pos = strstr(pos, m_token)) != nullptr) {
    const size_t before = (size_t)(pos - text);
    const size_t after = strlen(pos + tokenLen);
    const size_t newLen = before + strlen(replacement) + after;
    if (newLen + 1 > size) {
      // Not enough room to expand: blank the token instead.
      memset(pos, '*', tokenLen);
      pos += tokenLen;
      continue;
    }
    memmove(pos + strlen(replacement), pos + tokenLen, after + 1);
    memcpy(pos, replacement, strlen(replacement));
    pos += strlen(replacement);
  }
}

void CloudConnection::gracefulDisconnect() {
  if (m_mqtt.connected()) m_mqtt.disconnect(true);
}
