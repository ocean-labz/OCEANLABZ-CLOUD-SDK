#include "RGBWidget.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../CloudData.h"

namespace {

bool hexDigit(char c, uint8_t* value) {
  if (c >= '0' && c <= '9') {
    *value = (uint8_t)(c - '0');
    return true;
  }
  if (c >= 'a' && c <= 'f') {
    *value = (uint8_t)(c - 'a' + 10);
    return true;
  }
  if (c >= 'A' && c <= 'F') {
    *value = (uint8_t)(c - 'A' + 10);
    return true;
  }
  return false;
}

// Accepts "#RRGGBB", "RRGGBB", "0xRRGGBB", "#RGB" and "255,0,0".
bool parseColorString(const char* text, uint8_t* red, uint8_t* green, uint8_t* blue) {
  if (text == nullptr || text[0] == '\0') return false;

  const char* p = text;
  while (*p == ' ') ++p;

  if (strchr(p, ',') != nullptr) {
    long parts[3] = {0, 0, 0};
    const char* cursor = p;
    // Skip a CSS / JSON prefix such as "rgb(" or "[".
    while (*cursor != '\0' && *cursor != '-' && *cursor != '+' &&
           (*cursor < '0' || *cursor > '9')) {
      ++cursor;
    }
    for (uint8_t i = 0; i < 3; ++i) {
      char* end = nullptr;
      const long value = strtol(cursor, &end, 10);
      if (end == cursor) return false;
      parts[i] = ocloud::clampLong(value, 0, 255);
      if (i < 2) {
        while (*end == ' ') ++end;
        if (*end != ',') return false;
        cursor = end + 1;
      }
    }
    *red = (uint8_t)parts[0];
    *green = (uint8_t)parts[1];
    *blue = (uint8_t)parts[2];
    return true;
  }

  if (*p == '#') {
    ++p;
  } else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
    p += 2;
  }

  uint8_t nibbles[6] = {0, 0, 0, 0, 0, 0};
  size_t count = 0;
  while (count < 6 && hexDigit(p[count], &nibbles[count])) ++count;

  if (count == 6) {
    *red = (uint8_t)((nibbles[0] << 4) | nibbles[1]);
    *green = (uint8_t)((nibbles[2] << 4) | nibbles[3]);
    *blue = (uint8_t)((nibbles[4] << 4) | nibbles[5]);
  } else if (count == 3) {
    *red = (uint8_t)(nibbles[0] * 17);
    *green = (uint8_t)(nibbles[1] * 17);
    *blue = (uint8_t)(nibbles[2] * 17);
  } else {
    return false;
  }

  const char rest = p[count];
  return rest == '\0' || rest == '"' || rest == ' ';
}

}  // namespace

RGBWidget::RGBWidget() : WidgetBase(WIDGET_TYPE_RGB, "rgb") {}

bool RGBWidget::begin(const char* channel, uint8_t brightness) {
  if (!WidgetBase::begin(channel)) return false;
  m_brightness = brightness > 100 ? 100 : brightness;
  m_ready = true;
  return true;
}

bool RGBWidget::setColor(uint8_t red, uint8_t green, uint8_t blue, bool report) {
  if (!m_ready) return false;

  const bool changed = red != m_red || green != m_green || blue != m_blue;
  m_red = red;
  m_green = green;
  m_blue = blue;

  const bool published = report ? publishState() : false;
  if (changed && m_onChange) m_onChange(outputRed(), outputGreen(), outputBlue());
  return report ? published : true;
}

bool RGBWidget::setBrightness(uint8_t percent, bool report) {
  if (!m_ready) return false;

  const uint8_t next = percent > 100 ? 100 : percent;
  const bool changed = next != m_brightness;
  m_brightness = next;

  const bool published = report ? publishState() : false;
  if (changed && m_onChange) m_onChange(outputRed(), outputGreen(), outputBlue());
  return report ? published : true;
}

bool RGBWidget::publishState() {
  if (!isBegun()) return false;

  char json[128];
  snprintf(json, sizeof(json),
           "{\"r\":%u,\"g\":%u,\"b\":%u,\"hex\":\"#%02X%02X%02X\",\"value\":%lu,"
           "\"brightness\":%u}",
           (unsigned)m_red, (unsigned)m_green, (unsigned)m_blue, (unsigned)m_red,
           (unsigned)m_green, (unsigned)m_blue, (unsigned long)packedColor(),
           (unsigned)m_brightness);
  return publishStateJson(json);
}

bool RGBWidget::onCloudSet(const char* payload, size_t len, const char* cmdId) {
  (void)len;
  if (!m_ready) return false;
  if (payload == nullptr) payload = "";

  uint8_t nextRed = m_red;
  uint8_t nextGreen = m_green;
  uint8_t nextBlue = m_blue;
  bool haveColor = false;

  // Accepts a number or a quoted number, e.g. "r":255 or "r":"255".
  auto readNumber = [payload](const char* key, long* out) -> bool {
    if (ocloud::getInt(payload, key, out)) return true;
    char text[16];
    if (!ocloud::getString(payload, key, text, sizeof(text))) return false;
    char* end = nullptr;
    const long value = strtol(text, &end, 10);
    if (end == text) return false;
    *out = value;
    return true;
  };

  auto setFromPacked = [&](long packed) {
    const long clamped = ocloud::clampLong(packed, 0, 0xFFFFFF);
    nextRed = (uint8_t)(clamped >> 16);
    nextGreen = (uint8_t)((clamped >> 8) & 0xFF);
    nextBlue = (uint8_t)(clamped & 0xFF);
    haveColor = true;
  };

  long r = 0;
  long g = 0;
  long b = 0;
  if ((readNumber("r", &r) || readNumber("red", &r) || readNumber("R", &r)) &&
      (readNumber("g", &g) || readNumber("green", &g) || readNumber("G", &g)) &&
      (readNumber("b", &b) || readNumber("blue", &b) || readNumber("B", &b))) {
    nextRed = (uint8_t)ocloud::clampLong(r, 0, 255);
    nextGreen = (uint8_t)ocloud::clampLong(g, 0, 255);
    nextBlue = (uint8_t)ocloud::clampLong(b, 0, 255);
    haveColor = true;
  } else {
    // "color": "#ff0000" / 16711680 / "255,0,0", and "hex", "state", "value", "rgb".
    const char* textKeys[] = {"color", "colour", "hex", "state", "value", "rgb"};
    uint8_t rr = 0;
    uint8_t gg = 0;
    uint8_t bb = 0;
    for (size_t i = 0; i < sizeof(textKeys) / sizeof(textKeys[0]) && !haveColor; ++i) {
      char text[40];
      if (!ocloud::getString(payload, textKeys[i], text, sizeof(text))) continue;
      if (parseColorString(text, &rr, &gg, &bb)) {
        nextRed = rr;
        nextGreen = gg;
        nextBlue = bb;
        haveColor = true;
      } else {
        char* end = nullptr;
        const long packed = strtol(text, &end, 10);
        if (end != text && *end == '\0') setFromPacked(packed);
      }
    }
    if (!haveColor) {
      long packed = 0;
      if (readNumber("value", &packed) || readNumber("state", &packed) ||
          readNumber("color", &packed)) {
        setFromPacked(packed);
      }
    }
    // Raw payload without JSON keys, e.g. "#ff0000", "255,0,0" or "16711680".
    if (!haveColor && strchr(payload, '"') == nullptr && strchr(payload, '{') == nullptr &&
        strchr(payload, ':') == nullptr) {
      if (parseColorString(payload, &rr, &gg, &bb)) {
        nextRed = rr;
        nextGreen = gg;
        nextBlue = bb;
        haveColor = true;
      } else {
        char* end = nullptr;
        const long packed = strtol(payload, &end, 10);
        if (end != payload && *end == '\0' && packed > 255) setFromPacked(packed);
      }
    }
  }

  bool haveBrightness = false;
  uint8_t nextBrightness = m_brightness;
  long brightness = 0;
  if (readNumber("brightness", &brightness)) {
    nextBrightness = (uint8_t)ocloud::clampLong(brightness, 0, 100);
    haveBrightness = true;
  }

  if (!haveColor && !haveBrightness) {
    OCEANLABZ_DEBUGF("[OceanLabz] RGB set rejected (no colour or brightness): %s\n", payload);
    ackRejected(cmdId, ",\"error\":\"MISSING_COLOR\"");
    return false;
  }

  const bool changed = haveColor && (nextRed != m_red || nextGreen != m_green ||
                                     nextBlue != m_blue);
  const bool brightnessChanged = haveBrightness && nextBrightness != m_brightness;

  m_red = nextRed;
  m_green = nextGreen;
  m_blue = nextBlue;
  m_brightness = nextBrightness;

  OCEANLABZ_DEBUGF("[OceanLabz] RGB set on %s: r=%u g=%u b=%u brightness=%u (changed=%d)\n",
                   channel(), (unsigned)outputRed(), (unsigned)outputGreen(),
                   (unsigned)outputBlue(), (unsigned)m_brightness, changed ? 1 : 0);

  const bool published = publishState();

  char extra[48];
  snprintf(extra, sizeof(extra), ",\"actual_value\":%lu", (unsigned long)packedColor());
  ackApplied(cmdId, extra);

  if ((changed || brightnessChanged) && m_onChange) {
    m_onChange(outputRed(), outputGreen(), outputBlue());
  }
  return published || !attached();
}
