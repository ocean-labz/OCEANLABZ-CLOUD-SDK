/*
 * OceanLabz-Cloud-SDK - CloudData
 *
 * Bounds-checked JSON helpers used by every widget. Written against plain
 * char buffers so the hot communication path never allocates.
 */
#pragma once

#include <Arduino.h>

namespace ocloud {

// Returns a pointer to the first token of the value stored under `key`,
// or nullptr when the key is absent. Works for flat JSON objects such as
// {"cmd_id":"abc","action":"switch","state":1}.
const char* findValue(const char* json, const char* key);

// Copy a string value (quotes removed) into out. Always NUL-terminates.
// Returns false when the key is missing or the value is empty.
bool getString(const char* json, const char* key, char* out, size_t outSize);

// Numeric / boolean accessors. Return false when the key is missing or the
// value is not a number/boolean.
bool getFloat(const char* json, const char* key, float* out);
bool getInt(const char* json, const char* key, long* out);
bool getBool(const char* json, const char* key, bool* out);

// Escape a string for embedding inside a JSON string literal.
// Always NUL-terminates and never exceeds outSize bytes (truncating if needed).
size_t escapeJson(const char* in, char* out, size_t outSize);

// Case-insensitive comparison for protocol keywords ("switch", "slider", ...).
bool equalsIgnoreCase(const char* a, const char* b);

// Uppercase a buffer in place (channel names are case-insensitive on the wire).
void toUpperInPlace(char* s);

// Clamp helper shared by widget validation.
float clampFloat(float value, float lo, float hi);
long clampLong(long value, long lo, long hi);

// True when the buffer holds a plausible device/channel identifier:
// 1..15 chars of [A-Z0-9_-] after uppercasing.
bool isValidChannel(const char* channel);

// Locale-independent float formatting without relying on printf's %f support.
// Always NUL-terminates and returns the number of characters written.
size_t formatFloat(char* out, size_t outSize, double value, uint8_t decimals);

}  // namespace ocloud
