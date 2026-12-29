#include "CloudData.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace ocloud {

const char* findValue(const char* json, const char* key) {
  if (json == nullptr || key == nullptr) return nullptr;
  const size_t klen = strlen(key);
  if (klen == 0) return nullptr;

  // Walk every quoted token; the first one that equals `key` and is followed
  // by ':' is our key. Scanning forward from p+1 keeps this linear.
  for (const char* p = json; (p = strchr(p, '"')) != nullptr; ++p) {
    const char* k = p + 1;
    if (strncmp(k, key, klen) != 0) continue;
    if (k[klen] != '"') continue;

    const char* q = k + klen + 1;
    while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') ++q;
    if (*q != ':') continue;

    ++q;
    while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') ++q;
    return q;
  }
  return nullptr;
}

bool getString(const char* json, const char* key, char* out, size_t outSize) {
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';

  const char* v = findValue(json, key);
  if (v == nullptr) return false;

  size_t n = 0;
  if (*v == '"') {
    ++v;
    while (*v != '\0' && *v != '"') {
      char c = *v;
      if (c == '\\' && v[1] != '\0') {
        ++v;
        switch (*v) {
          case 'n': c = '\n'; break;
          case 'r': c = '\r'; break;
          case 't': c = '\t'; break;
          case 'u': c = '?'; break;
          default: c = *v; break;
        }
      }
      if (n + 1 < outSize) out[n++] = c;
      ++v;
    }
  } else {
    while (*v != '\0' && *v != ',' && *v != '}' && *v != ']') {
      if (n + 1 < outSize) out[n++] = *v;
      ++v;
    }
    // Trim trailing whitespace from unquoted tokens.
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\r' || out[n - 1] == '\n')) --n;
  }

  out[n] = '\0';
  return n > 0;
}

bool getFloat(const char* json, const char* key, float* out) {
  const char* v = findValue(json, key);
  if (v == nullptr) return false;
  if (*v != '-' && *v != '+' && *v != '.' && (*v < '0' || *v > '9')) return false;

  char* end = nullptr;
  const double parsed = strtod(v, &end);
  if (end == v) return false;
  if (out != nullptr) *out = (float)parsed;
  return true;
}

bool getInt(const char* json, const char* key, long* out) {
  const char* v = findValue(json, key);
  if (v == nullptr) return false;

  // Accept booleans too: {"state":true} is equivalent to {"state":1}.
  if (strncmp(v, "true", 4) == 0) {
    if (out != nullptr) *out = 1;
    return true;
  }
  if (strncmp(v, "false", 5) == 0) {
    if (out != nullptr) *out = 0;
    return true;
  }
  if (*v != '-' && *v != '+' && (*v < '0' || *v > '9')) return false;

  char* end = nullptr;
  const long parsed = strtol(v, &end, 10);
  if (end == v) return false;
  if (out != nullptr) *out = parsed;
  return true;
}

bool getBool(const char* json, const char* key, bool* out) {
  const char* v = findValue(json, key);
  if (v == nullptr) return false;

  bool value;
  if (strncmp(v, "true", 4) == 0) {
    value = true;
  } else if (strncmp(v, "false", 5) == 0) {
    value = false;
  } else if (*v == '"') {
    // Accept the string forms the dashboard may emit: "ON" / "OFF" / "1" / "0".
    char buf[8];
    if (!getString(json, key, buf, sizeof(buf))) return false;
    if (equalsIgnoreCase(buf, "on") || equalsIgnoreCase(buf, "true") || strcmp(buf, "1") == 0) {
      value = true;
    } else if (equalsIgnoreCase(buf, "off") || equalsIgnoreCase(buf, "false") || strcmp(buf, "0") == 0) {
      value = false;
    } else {
      return false;
    }
  } else {
    char* end = nullptr;
    const long parsed = strtol(v, &end, 10);
    if (end == v) return false;
    value = parsed != 0;
  }

  if (out != nullptr) *out = value;
  return true;
}

size_t escapeJson(const char* in, char* out, size_t outSize) {
  if (out == nullptr || outSize == 0) return 0;
  if (in == nullptr) {
    out[0] = '\0';
    return 0;
  }

  size_t n = 0;
  for (const char* p = in; *p != '\0'; ++p) {
    char c = *p;
    const char* replacement = nullptr;
    char single[2] = {0, 0};

    switch (c) {
      case '"': replacement = "\\\""; break;
      case '\\': replacement = "\\\\"; break;
      case '\n': replacement = "\\n"; break;
      case '\r': replacement = ""; break;
      case '\t': replacement = "\\t"; break;
      default:
        if ((unsigned char)c < 0x20) {
          single[0] = ' ';
          replacement = single;
        } else {
          single[0] = c;
          replacement = single;
        }
        break;
    }

    const size_t len = strlen(replacement);
    // Keep room for the terminating NUL and a possible ellipsis.
    if (n + len + 1 >= outSize) break;
    memcpy(out + n, replacement, len);
    n += len;
  }

  out[n] = '\0';
  return n;
}

bool equalsIgnoreCase(const char* a, const char* b) {
  if (a == nullptr || b == nullptr) return false;
  while (*a != '\0' && *b != '\0') {
    char ca = *a;
    char cb = *b;
    if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
    if (ca != cb) return false;
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

void toUpperInPlace(char* s) {
  if (s == nullptr) return;
  for (; *s != '\0'; ++s) {
    if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 'a' + 'A');
  }
}

float clampFloat(float value, float lo, float hi) {
  if (value < lo) return lo;
  if (value > hi) return hi;
  return value;
}

long clampLong(long value, long lo, long hi) {
  if (value < lo) return lo;
  if (value > hi) return hi;
  return value;
}

size_t formatFloat(char* out, size_t outSize, double value, uint8_t decimals) {
  if (out == nullptr || outSize == 0) return 0;
  if (decimals > 6) decimals = 6;

  bool negative = value < 0.0;
  double magnitude = negative ? -value : value;
  if (isnan(magnitude)) {
    snprintf(out, outSize, "0");
    return strlen(out);
  }

  unsigned long long scale = 1;
  for (uint8_t i = 0; i < decimals; ++i) scale *= 10ULL;

  // Round half up before splitting integer and fractional parts.
  if (magnitude > 1e15) magnitude = 1e15;
  const unsigned long long scaled = (unsigned long long)(magnitude * (double)scale + 0.5);
  const unsigned long long whole = scaled / scale;
  const unsigned long long fraction = scaled % scale;

  char buffer[32];
  size_t n = 0;
  if (negative && (whole > 0 || fraction > 0)) buffer[n++] = '-';

  char digits[24];
  size_t digitCount = 0;
  unsigned long long copy = whole;
  do {
    digits[digitCount++] = (char)('0' + (copy % 10ULL));
    copy /= 10ULL;
  } while (copy > 0 && digitCount < sizeof(digits));
  while (digitCount > 0) buffer[n++] = digits[--digitCount];

  if (decimals > 0) {
    buffer[n++] = '.';
    // Right-align the fraction with leading zeros.
    unsigned long long div = scale / 10ULL;
    for (uint8_t i = 0; i < decimals; ++i) {
      buffer[n++] = (char)('0' + ((fraction / div) % 10ULL));
      if (div > 1) div /= 10ULL;
    }
  }
  buffer[n] = '\0';

  const size_t copyLen = n < outSize - 1 ? n : outSize - 1;
  memcpy(out, buffer, copyLen);
  out[copyLen] = '\0';
  return copyLen;
}

bool isValidChannel(const char* channel) {
  if (channel == nullptr) return false;
  const size_t len = strlen(channel);
  if (len == 0 || len > 15) return false;

  for (size_t i = 0; i < len; ++i) {
    const char c = channel[i];
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) return false;
  }
  return true;
}

}  // namespace ocloud
