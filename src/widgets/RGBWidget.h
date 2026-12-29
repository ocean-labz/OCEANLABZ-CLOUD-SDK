/*
 * Widget          : RGBWidget
 * Purpose         : Dashboard RGB colour picker for one RGB LED (WS2812 or R/G/B).
 * Channel         : required (e.g. "V8")
 * Cloud -> device : {"r":255,"g":0,"b":0} on devices/{id}/widgets/{ch}/set
 *                   also {"color":"#ff0000"}, {"hex":"#F00"}, {"value":"255,0,0"},
 *                   {"brightness":60}
 * Device -> cloud : {"r":255,"g":0,"b":0,"hex":"#FF0000","value":16711680,
 *                    "brightness":100} on devices/{id}/widgets/{ch}/state (QoS 1)
 *
 * No LED driver is bundled: the widget tracks the colour, the sketch owns the
 * hardware. The onChange() callback receives the colour with the dashboard
 * brightness already applied, so it can be handed straight to the LED.
 */
#pragma once

#include <functional>

#include "../WidgetBase.h"

class RGBWidget : public WidgetBase {
 public:
  RGBWidget();

  // brightness: initial dashboard brightness in percent (0..100).
  bool begin(const char* channel, uint8_t brightness = 100);

  // Device -> cloud. report = false stores the colour without publishing
  // (useful at boot, before the first dashboard command).
  bool setColor(uint8_t red, uint8_t green, uint8_t blue, bool report = true);
  bool setBrightness(uint8_t percent, bool report = true);

  uint8_t red() const { return m_red; }
  uint8_t green() const { return m_green; }
  uint8_t blue() const { return m_blue; }
  uint8_t brightness() const { return m_brightness; }

  // Packed 0xRRGGBB, the same number the dashboard sends as "value".
  uint32_t packedColor() const {
    return ((uint32_t)m_red << 16) | ((uint32_t)m_green << 8) | (uint32_t)m_blue;
  }

  // Colour after brightness scaling - what the LED should show.
  uint8_t outputRed() const { return scale(m_red); }
  uint8_t outputGreen() const { return scale(m_green); }
  uint8_t outputBlue() const { return scale(m_blue); }

  // Fires on real cloud or local changes, with brightness already applied.
  void onChange(std::function<void(uint8_t, uint8_t, uint8_t)> callback) {
    m_onChange = callback;
  }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override;
  bool publishState() override;

 private:
  uint8_t scale(uint8_t value) const {
    return (uint8_t)(((uint16_t)value * m_brightness + 50) / 100);
  }

  uint8_t m_red = 0;
  uint8_t m_green = 0;
  uint8_t m_blue = 0;
  uint8_t m_brightness = 100;
  bool m_ready = false;

  std::function<void(uint8_t, uint8_t, uint8_t)> m_onChange;
};
