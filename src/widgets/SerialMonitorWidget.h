/*
 * Widget          : SerialMonitorWidget
 * Purpose         : Stream device logs to the dashboard Serial Monitor.
 * Channel         : required, routes inbound text commands (e.g. "V6")
 * Cloud -> device : {"command":"status"} on devices/{id}/widgets/{ch}/set
 *                   (also "text" or "message")
 * Device -> cloud : {"message":"...","level":"INFO","uptime_ms":12345}
 *                   on devices/{id}/telemetry/serial (QoS 0)
 *
 * Design notes:
 *   - log() only enqueues; a ring buffer is flushed one entry at a time from
 *     cloud.loop(), so logging never blocks the sketch.
 *   - Entries are dropped (oldest first) when the buffer is full, and a warning
 *     is emitted once the link returns.
 *   - The device token is replaced with [REDACTED] automatically.
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

enum OceanLogLevel : uint8_t {
  OCEAN_LOG_DEBUG = 0,
  OCEAN_LOG_INFO = 1,
  OCEAN_LOG_WARN = 2,
  OCEAN_LOG_ERROR = 3
};

class SerialMonitorWidget : public WidgetBase {
 public:
  SerialMonitorWidget();

  bool begin(const char* channel);

  // Non-blocking: queues a message. Returns false when it could not be queued.
  bool log(const char* message, uint8_t level = OCEAN_LOG_INFO);

  bool debug(const char* message) { return log(message, OCEAN_LOG_DEBUG); }
  bool info(const char* message) { return log(message, OCEAN_LOG_INFO); }
  bool warn(const char* message) { return log(message, OCEAN_LOG_WARN); }
  bool error(const char* message) { return log(message, OCEAN_LOG_ERROR); }

  // printf-style helper, e.g. serial.printf(OCEAN_LOG_WARN, "temp=%d", t).
  bool printf(uint8_t level, const char* format, ...);

  // Messages below this level are discarded. Default: OCEAN_LOG_INFO.
  void setMinLevel(uint8_t level) { m_minLevel = level; }
  uint8_t minLevel() const { return m_minLevel; }

  // Minimum spacing between two outbound log frames (default 80 ms).
  void setFlushInterval(uint32_t ms) { m_flushInterval = ms; }

  // Text command pushed from the dashboard.
  void onCommand(std::function<void(const char*)> callback) { m_onCommand = callback; }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  void loop() override;
  bool publishState() override { return false; }  // logs are streamed, not state

  size_t pendingCount() const { return m_count; }
  uint32_t droppedCount() const { return m_dropped; }

 private:
  struct Entry {
    char message[OCEANLABZ_SERIAL_MAX_LEN];
    uint8_t level;
    unsigned long queuedAt;
  };

  bool enqueue(const char* message, uint8_t level);
  bool flushOne();

  Entry m_queue[OCEANLABZ_SERIAL_QUEUE_SIZE];
  size_t m_head = 0;
  size_t m_count = 0;
  uint32_t m_dropped = 0;
  uint8_t m_minLevel = OCEAN_LOG_INFO;
  uint32_t m_flushInterval = 80;
  unsigned long m_lastFlush = 0;
  bool m_dropReported = false;

  std::function<void(const char*)> m_onCommand;
};
