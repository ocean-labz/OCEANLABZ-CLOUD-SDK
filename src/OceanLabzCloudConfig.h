/*
 * OceanLabz-Cloud-SDK - compile-time configuration
 *
 * Every option can be overridden from a sketch by defining the macro BEFORE
 * including <OceanLabzCloud.h>.
 */
#pragma once

// Maximum number of widgets that can be registered with one OceanCloud instance.
#ifndef OCEANLABZ_MAX_WIDGETS
#define OCEANLABZ_MAX_WIDGETS 16
#endif

// MQTT receive buffer. Must hold the largest inbound frame (commands are small).
#ifndef OCEANLABZ_MQTT_RX_BUFFER
#define OCEANLABZ_MQTT_RX_BUFFER 1024
#endif

// MQTT transmit buffer. Must hold topic + payload of the largest outbound frame.
#ifndef OCEANLABZ_MQTT_TX_BUFFER
#define OCEANLABZ_MQTT_TX_BUFFER 768
#endif

// Cloud serial-monitor ring buffer (entries x max length).
#ifndef OCEANLABZ_SERIAL_QUEUE_SIZE
#define OCEANLABZ_SERIAL_QUEUE_SIZE 16
#endif
#ifndef OCEANLABZ_SERIAL_MAX_LEN
#define OCEANLABZ_SERIAL_MAX_LEN 240
#endif

// Wi-Fi transmit power. The ESP32 core default (19.5 dBm) draws the largest
// current spike and browns out boards on weak USB supplies ("E BOD: Brownout
// detector was triggered" reboot loops). 8.5 dBm is enough for a normal access
// point; a sketch may raise it with WiFi.setTxPower() after begin().
#ifndef OCEANLABZ_WIFI_TX_POWER
#define OCEANLABZ_WIFI_TX_POWER WIFI_POWER_8_5dBm
#endif

// Default firmware version reported in status/heartbeat frames.
#ifndef OCEANLABZ_FIRMWARE_VERSION
#define OCEANLABZ_FIRMWARE_VERSION "1.0.0"
#endif

// Set to 0 to silence the library's own USB serial diagnostics.
// The device token is never printed, even when this is 1.
#ifndef OCEANLABZ_ENABLE_DEBUG_LOG
#define OCEANLABZ_ENABLE_DEBUG_LOG 1
#endif

#if OCEANLABZ_ENABLE_DEBUG_LOG
#define OCEANLABZ_DEBUGF(...) Serial.printf(__VA_ARGS__)
#else
#define OCEANLABZ_DEBUGF(...) do {} while (0)
#endif
