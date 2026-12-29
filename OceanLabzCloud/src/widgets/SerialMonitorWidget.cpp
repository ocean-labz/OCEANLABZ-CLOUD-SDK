#include "SerialMonitorWidget.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../CloudData.h"

SerialMonitorWidget::SerialMonitorWidget() : WidgetBase(WIDGET_TYPE_SERIAL_MONITOR, "serial") {}

bool SerialMonitorWidget::begin(const char* channel) { return WidgetBase::begin(channel); }

bool SerialMonitorWidget::log(const char* message, uint8_t level) {
  if (!isBegun()) return false;
  if (level < m_minLevel) return false;
  if (message == nullptr || message[0] == '\0') return false;
  return enqueue(message, level);
}

bool SerialMonitorWidget::printf(uint8_t level, const char* format, ...) {
  if (level < m_minLevel || format == nullptr) return false;

  char buffer[OCEANLABZ_SERIAL_MAX_LEN];
  va_list args;
  va_start(args, format);
  const int written = vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);

  if (written <= 0) return false;
  return enqueue(buffer, level);
}

bool SerialMonitorWidget::enqueue(const char* message, uint8_t level) {
  if (m_count >= OCEANLABZ_SERIAL_QUEUE_SIZE) {
    // Drop the oldest entry so the newest diagnostics survive.
    m_head = (m_head + 1) % OCEANLABZ_SERIAL_QUEUE_SIZE;
    --m_count;
    ++m_dropped;
  }

  Entry& slot = m_queue[(m_head + m_count) % OCEANLABZ_SERIAL_QUEUE_SIZE];
  strncpy(slot.message, message, sizeof(slot.message) - 1);
  slot.message[sizeof(slot.message) - 1] = '\0';
  slot.level = level;
  slot.queuedAt = millis();
  ++m_count;
  return true;
}

bool SerialMonitorWidget::flushOne() {
  if (m_count == 0 || m_conn == nullptr) return false;
  if (!m_conn->connected()) return false;

  if (m_dropped > 0 && !m_dropReported) {
    m_dropReported = true;
    char notice[96];
    snprintf(notice, sizeof(notice), "[SERIAL] Dropped %u buffered log(s) while offline",
             (unsigned)m_dropped);
    // Replace the head message context with a single warning; reset the counter.
    m_dropped = 0;
    enqueue(notice, OCEAN_LOG_WARN);
  }

  Entry& slot = m_queue[m_head];

  // Redact credentials before anything leaves the device.
  m_conn->redact(slot.message, sizeof(slot.message));

  char escaped[OCEANLABZ_SERIAL_MAX_LEN + 64];
  ocloud::escapeJson(slot.message, escaped, sizeof(escaped));

  static const char* kLevels[] = {"DEBUG", "INFO", "WARN", "ERROR"};
  const char* levelName = slot.level <= OCEAN_LOG_ERROR ? kLevels[slot.level] : "INFO";
  // The dashboard accepts INFO/WARN/ERROR; DEBUG is reported as INFO.
  if (slot.level == OCEAN_LOG_DEBUG) levelName = "INFO";

  char json[OCEANLABZ_SERIAL_MAX_LEN + 128];
  const int written = snprintf(json, sizeof(json),
                               "{\"message\":\"%s\",\"level\":\"%s\",\"uptime_ms\":%lu}", escaped,
                               levelName, slot.queuedAt);
  if (written <= 0 || (size_t)written >= sizeof(json)) return false;

  const bool published = publishTelemetry("serial", json);
  if (!published) return false;

  m_head = (m_head + 1) % OCEANLABZ_SERIAL_QUEUE_SIZE;
  --m_count;
  m_lastFlush = millis();
  return true;
}

void SerialMonitorWidget::loop() {
  if (!isBegun() || m_conn == nullptr || !m_conn->connected()) {
    if (m_conn != nullptr && !m_conn->connected()) m_dropReported = false;
    return;
  }
  if (m_count == 0) return;

  const unsigned long now = millis();
  if (m_lastFlush != 0 && now - m_lastFlush < m_flushInterval) return;
  flushOne();
}

bool SerialMonitorWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;

  char command[96];
  if (!ocloud::getString(payload, "command", command, sizeof(command)) &&
      !ocloud::getString(payload, "text", command, sizeof(command)) &&
      !ocloud::getString(payload, "message", command, sizeof(command))) {
    ackRejected(cmdId, ",\"error\":\"MISSING_COMMAND\"");
    return false;
  }

  if (m_onCommand) m_onCommand(command);
  else OCEANLABZ_DEBUGF("[OceanLabz] Serial command received: %s\n", command);

  ackApplied(cmdId);
  return true;
}
