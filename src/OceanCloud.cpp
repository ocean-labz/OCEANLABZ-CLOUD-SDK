#include "OceanCloud.h"

#include <Esp.h>
#include <stdio.h>
#include <string.h>

#include "CloudData.h"
#include "OceanlabzCompat.h"

OceanCloud::OceanCloud() {
  strncpy(m_host, "cloud.oceanlabz.com", sizeof(m_host) - 1);
  strncpy(m_firmwareVersion, OCEANLABZ_FIRMWARE_VERSION, sizeof(m_firmwareVersion) - 1);
}

bool OceanCloud::setWiFi(const char* ssid, const char* password) {
  if (ssid == nullptr || ssid[0] == '\0') return false;
  strncpy(m_ssid, ssid, sizeof(m_ssid) - 1);
  m_ssid[sizeof(m_ssid) - 1] = '\0';
  m_password[0] = '\0';
  if (password != nullptr) {
    strncpy(m_password, password, sizeof(m_password) - 1);
    m_password[sizeof(m_password) - 1] = '\0';
  }
  return true;
}

void OceanCloud::setServer(const char* host, uint16_t port, bool useTls) {
  if (host == nullptr || host[0] == '\0') return;
  strncpy(m_host, host, sizeof(m_host) - 1);
  m_host[sizeof(m_host) - 1] = '\0';
  m_port = port == 0 ? 8883 : port;
  m_useTls = useTls;
}

void OceanCloud::setFirmwareVersion(const char* version) {
  if (version == nullptr || version[0] == '\0') return;
  strncpy(m_firmwareVersion, version, sizeof(m_firmwareVersion) - 1);
  m_firmwareVersion[sizeof(m_firmwareVersion) - 1] = '\0';
}

void OceanCloud::setHeartbeatInterval(uint32_t ms) { m_connection.setHeartbeatInterval(ms); }
void OceanCloud::setReconnectInterval(uint32_t ms) { m_connection.setReconnectInterval(ms); }

void OceanCloud::onConnect(std::function<void()> callback) { m_onConnect = callback; }
void OceanCloud::onDisconnect(std::function<void()> callback) { m_onDisconnect = callback; }

void OceanCloud::installCallbacks() {
  m_connection.onMessage([this](const char* topic, const char* payload, size_t len) {
    handleMessage(topic, payload, len);
  });

  m_connection.onConnectionChange([this](bool connectedNow) {
    if (connectedNow) {
      m_widgets.connectedAll();
      if (m_onConnect) m_onConnect();
    } else if (m_onDisconnect) {
      m_onDisconnect();
    }
  });
}

bool OceanCloud::begin(const char* ssid, const char* password, const char* deviceId,
                       const char* token) {
  setWiFi(ssid, password);
  return begin(deviceId, token);
}

bool OceanCloud::begin(const char* deviceId, const char* token) {
  if (deviceId == nullptr || deviceId[0] == '\0') {
    OCEANLABZ_DEBUGF("[OceanLabz] begin(): device ID is required (see the dashboard)\n");
    return false;
  }
  if (token == nullptr || token[0] == '\0') {
    OCEANLABZ_DEBUGF("[OceanLabz] begin(): device token is required (see the dashboard)\n");
    return false;
  }

  strncpy(m_deviceId, deviceId, sizeof(m_deviceId) - 1);
  m_deviceId[sizeof(m_deviceId) - 1] = '\0';
  strncpy(m_token, token, sizeof(m_token) - 1);
  m_token[sizeof(m_token) - 1] = '\0';

  installCallbacks();

  const bool ok = m_connection.begin(m_ssid, m_password, m_deviceId, m_token, m_host, m_port,
                                     m_useTls, m_firmwareVersion);

  // Widgets registered before begin() still get a live transport.
  m_widgets.attachAll(&m_connection);
  m_widgets.attachCloudAll(this);

  // OCEANLABZ_WRITE()/OCEANLABZ_SLIDER() blocks are declared at file scope,
  // before setup() can register anything by hand. Turn each of them into a
  // widget now so the channel routing in handleMessage() reaches them.
  oceanlabz_compat::bindHandlers(*this);
  return ok;
}

bool OceanCloud::addWidget(WidgetBase& widget) {
  if (!m_widgets.add(widget)) return false;

  widget.attach(&m_connection);
  widget.attachCloud(this);

  OCEANLABZ_DEBUGF("[OceanLabz] Widget registered: %s on %s\n", widget.typeName(),
                   widget.usesChannel() ? "channel" : "device commands");
  if (widget.usesChannel()) {
    OCEANLABZ_DEBUGF("[OceanLabz]   channel: %s\n", widget.channel());
  }

  // Report immediately when we are already online; otherwise the value is sent
  // by onCloudConnected() as soon as the session is up.
  if (widget.usesChannel() && m_connection.connected()) widget.publishState();
  return true;
}

void OceanCloud::loop() {
  m_connection.loop();
  m_widgets.loopAll();
}

void OceanCloud::disconnect() { m_connection.gracefulDisconnect(); }

void OceanCloud::restart() {
  OCEANLABZ_DEBUGF("[OceanLabz] Restarting device\n");
  m_connection.gracefulDisconnect();
  delay(100);
  ESP.restart();
}

void OceanCloud::handleMessage(const char* topic, const char* payload, size_t len) {
  if (topic == nullptr) return;
  const char* json = payload == nullptr ? "" : payload;

  OCEANLABZ_DEBUGF("[OceanLabz] << %s %s\n", topic, json);

  char cmdId[48];
  cmdId[0] = '\0';
  ocloud::getString(json, "cmd_id", cmdId, sizeof(cmdId));

  const char* deviceId = m_connection.deviceId();
  if (deviceId == nullptr || deviceId[0] == '\0') return;

  // devices/{deviceId}/widgets/{channel}/set
  char widgetPrefix[80];
  snprintf(widgetPrefix, sizeof(widgetPrefix), "devices/%s/widgets/", deviceId);
  const size_t prefixLen = strlen(widgetPrefix);

  if (strncmp(topic, widgetPrefix, prefixLen) == 0) {
    const char* rest = topic + prefixLen;
    const char* setSuffix = strstr(rest, "/set");
    if (setSuffix == nullptr) return;

    const size_t channelLen = (size_t)(setSuffix - rest);
    if (channelLen == 0 || channelLen >= 16) return;

    char channel[16];
    memcpy(channel, rest, channelLen);
    channel[channelLen] = '\0';

    WidgetBase* widget = m_widgets.find(channel);
    if (widget == nullptr) {
      OCEANLABZ_DEBUGF("[OceanLabz] Command for unregistered channel '%s' ignored\n", channel);
      ackUnhandled(cmdId, channel);
      return;
    }
    widget->onCloudSet(json, len, cmdId);
    return;
  }

  // devices/{deviceId}/commands
  char commandsTopic[80];
  snprintf(commandsTopic, sizeof(commandsTopic), "devices/%s/commands", deviceId);
  if (strcmp(topic, commandsTopic) == 0) dispatchCommand(json, len);
}

void OceanCloud::dispatchCommand(const char* payload, size_t len) {
  char action[20];
  if (!ocloud::getString(payload, "action", action, sizeof(action))) {
    OCEANLABZ_DEBUGF("[OceanLabz] Command without an action ignored\n");
    return;
  }

  // Device-wide commands are owned by widgets (reset, and future ones).
  for (size_t i = 0; i < m_widgets.count(); ++i) {
    WidgetBase* widget = m_widgets.at(i);
    if (widget == nullptr || !widget->handlesSystemCommand(action)) continue;
    char cmdId[48];
    cmdId[0] = '\0';
    ocloud::getString(payload, "cmd_id", cmdId, sizeof(cmdId));
    widget->onSystemCommand(action, payload, len, cmdId);
    return;
  }

  if (ocloud::equalsIgnoreCase(action, "sync")) {
    // The platform replays the stored switch/slider states. Every widget simply
    // re-reports its live value, which is what the dashboard reconciles against.
    OCEANLABZ_DEBUGF("[OceanLabz] State sync requested; re-publishing widget state\n");
    m_widgets.publishAll();
    return;
  }

  // Channel-scoped command: {"action":"switch","channel":"V0","state":1}
  char channel[16];
  if (!ocloud::getString(payload, "channel", channel, sizeof(channel))) {
    OCEANLABZ_DEBUGF("[OceanLabz] Command '%s' without a channel ignored\n", action);
    return;
  }

  char cmdId[48];
  cmdId[0] = '\0';
  ocloud::getString(payload, "cmd_id", cmdId, sizeof(cmdId));

  WidgetBase* widget = m_widgets.find(channel);
  if (widget == nullptr) {
    OCEANLABZ_DEBUGF("[OceanLabz] Command for unregistered channel '%s' ignored\n", channel);
    ackUnhandled(cmdId, channel);
    return;
  }

  widget->onCloudSet(payload, len, cmdId);
}

void OceanCloud::ackUnhandled(const char* cmdId, const char* channel) {
  if (cmdId == nullptr || cmdId[0] == '\0') return;  // fire-and-forget command

  char json[160];
  snprintf(json, sizeof(json),
           "{\"cmd_id\":\"%s\",\"channel\":\"%s\",\"applied\":false,"
           "\"error\":\"NO_HANDLER\"}",
           cmdId, channel == nullptr ? "" : channel);
  m_connection.publishDevice("command-ack", json, 1);
  OCEANLABZ_DEBUGF("[OceanLabz] command-ack sent (NO_HANDLER) for channel %s\n",
                   channel == nullptr ? "?" : channel);
}
