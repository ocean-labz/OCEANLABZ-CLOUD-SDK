#include "ResetWidget.h"

#include <Esp.h>
#include <stdio.h>
#include <string.h>

#include "../CloudData.h"

ResetWidget::ResetWidget() : WidgetBase(WIDGET_TYPE_RESET, "reset") {}

bool ResetWidget::begin() {
  markChannelless();
  return true;
}

bool ResetWidget::begin(const char* channel) {
  (void)channel;
  return begin();
}

bool ResetWidget::handlesSystemCommand(const char* action) const {
  return ocloud::equalsIgnoreCase(action, "reset");
}

void ResetWidget::onSystemCommand(const char* action, const char* payload, size_t len,
                                  const char* cmdId) {
  (void)action;
  (void)len;

  char resetId[48];
  resetId[0] = '\0';
  ocloud::getString(payload, "reset_id", resetId, sizeof(resetId));

  performReset(cmdId, resetId);
}

void ResetWidget::performReset(const char* cmdId, const char* resetId) {
  if ((cmdId == nullptr || cmdId[0] == '\0') && (resetId == nullptr || resetId[0] == '\0')) {
    OCEANLABZ_DEBUGF("[OceanLabz] Reset ignored: command carried no identifier\n");
    return;
  }

  // A repeated reset_id (QoS 1 retry) must not reboot twice.
  if (resetId != nullptr && resetId[0] != '\0' && strcmp(resetId, m_lastResetId) == 0) {
    OCEANLABZ_DEBUGF("[OceanLabz] Reset ignored: duplicate reset_id %s\n", resetId);
    return;
  }
  if (resetId != nullptr && resetId[0] != '\0') {
    strncpy(m_lastResetId, resetId, sizeof(m_lastResetId) - 1);
    m_lastResetId[sizeof(m_lastResetId) - 1] = '\0';
  }

  // Reset listens on the device-wide commands topic, so the ack has no channel.
  char channelField[32];
  channelField[0] = '\0';
  if (channel()[0] != '\0') {
    snprintf(channelField, sizeof(channelField), ",\"channel\":\"%s\"", channel());
  }

  if (m_onBeforeReset && !m_onBeforeReset()) {
    OCEANLABZ_DEBUGF("[OceanLabz] Reset refused by onBeforeReset() callback\n");
    const char* id = cmdId == nullptr ? "" : cmdId;
    char json[192];
    snprintf(json, sizeof(json),
             "{\"cmd_id\":\"%s\",\"action\":\"reset\"%s,\"applied\":false,"
             "\"error\":\"NOT_APPROVED\"}",
             id, channelField);
    publishCommandAck(json);
    return;
  }

  OCEANLABZ_DEBUGF("[OceanLabz] Authorized remote reset; restarting\n");

  if (cmdId != nullptr && cmdId[0] != '\0') {
    char json[224];
    if (resetId != nullptr && resetId[0] != '\0') {
      snprintf(json, sizeof(json),
               "{\"cmd_id\":\"%s\",\"action\":\"reset\"%s,\"status\":\"REBOOTING\","
               "\"reset_id\":\"%s\"}",
               cmdId, channelField, resetId);
    } else {
      snprintf(json, sizeof(json),
               "{\"cmd_id\":\"%s\",\"action\":\"reset\"%s,\"status\":\"REBOOTING\"}",
               cmdId, channelField);
    }
    publishCommandAck(json);
  }

  // Close gracefully (suppresses the Last Will) and let the ack reach the broker.
  if (m_conn != nullptr) {
    m_conn->gracefulDisconnect();
    delay(150);
  }
  ESP.restart();
}

void ResetWidget::requestReset() { performReset(nullptr, nullptr); }
