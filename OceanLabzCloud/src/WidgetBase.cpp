#include "WidgetBase.h"

#include <stdio.h>
#include <string.h>

#include "CloudData.h"

uint32_t oceanWidgetIdFromChannel(const char* channel) {
  uint32_t hash = 2166136261UL;
  if (channel != nullptr) {
    for (const char* p = channel; *p != '\0'; ++p) {
      hash ^= (uint32_t)(uint8_t)*p;
      hash *= 16777619UL;
    }
  }
  return hash;
}

WidgetBase::WidgetBase(WidgetType type, const char* typeName)
    : m_type(type), m_typeName(typeName == nullptr ? "custom" : typeName) {}

bool WidgetBase::begin(const char* channel) {
  if (!ocloud::isValidChannel(channel)) {
    OCEANLABZ_DEBUGF("[OceanLabz] Invalid widget channel '%s' (use A-Z, 0-9, _ or -, max 15)\n",
                     channel == nullptr ? "" : channel);
    m_channel[0] = '\0';
    return false;
  }

  strncpy(m_channel, channel, sizeof(m_channel) - 1);
  m_channel[sizeof(m_channel) - 1] = '\0';
  ocloud::toUpperInPlace(m_channel);
  m_widgetId = oceanWidgetIdFromChannel(m_channel);
  m_begun = true;
  return true;
}

bool WidgetBase::publishStateJson(const char* json) {
  if (m_conn == nullptr || json == nullptr) return false;
  char suffix[48];
  snprintf(suffix, sizeof(suffix), "widgets/%s/state", m_channel);
  return m_conn->publishDevice(suffix, json, 1);
}

bool WidgetBase::publishTelemetry(const char* kind, const char* json) {
  if (m_conn == nullptr || kind == nullptr || json == nullptr) return false;
  char suffix[48];
  snprintf(suffix, sizeof(suffix), "telemetry/%s", kind);
  return m_conn->publishDevice(suffix, json, 0);
}

bool WidgetBase::publishCommandAck(const char* json) {
  if (m_conn == nullptr || json == nullptr) return false;
  const bool ok = m_conn->publishDevice("command-ack", json, 1);
  // One line per command: proves the dashboard's 8 s "hardware ack" wait was
  // answered on the wire, or that the publish itself failed.
  OCEANLABZ_DEBUGF("[OceanLabz] command-ack %s on channel %s\n", ok ? "sent" : "FAILED",
                   m_channel[0] == '\0' ? "(device commands)" : m_channel);
  return ok;
}

bool WidgetBase::ackApplied(const char* cmdId, const char* extraJson) {
  if (cmdId == nullptr || cmdId[0] == '\0') return false;  // fire-and-forget commands

  char json[192];
  snprintf(json, sizeof(json), "{\"cmd_id\":\"%s\",\"action\":\"%s\",\"channel\":\"%s\",\"applied\":true%s}",
           cmdId, m_typeName, m_channel, extraJson == nullptr ? "" : extraJson);
  return publishCommandAck(json);
}

bool WidgetBase::ackRejected(const char* cmdId, const char* errorJson) {
  if (cmdId == nullptr || cmdId[0] == '\0') return false;

  char json[192];
  snprintf(json, sizeof(json), "{\"cmd_id\":\"%s\",\"action\":\"%s\",\"channel\":\"%s\",\"applied\":false%s}",
           cmdId, m_typeName, m_channel, errorJson == nullptr ? ",\"error\":\"INVALID_VALUE\"" : errorJson);
  return publishCommandAck(json);
}
