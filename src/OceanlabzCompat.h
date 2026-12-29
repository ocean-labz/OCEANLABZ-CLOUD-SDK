/*
 * OceanLabz-Cloud-SDK - OceanlabzCompat
 *
 * The Blynk-style channel blocks used by the firmware the OceanLabz console
 * generates, so that code downloaded from the dashboard compiles here with
 * nothing more than the #include changed:
 *
 *   OCEANLABZ_WRITE(V0) {                    // digital switch channel
 *     int value = param.asInt();
 *     digitalWrite(2, value ? HIGH : LOW);
 *   }
 *
 *   OCEANLABZ_SLIDER(V1) {                   // analog / PWM channel (0-255)
 *     int value = param.asInt();
 *     analogWrite(4, value);
 *   }
 *
 * A block is registered during static initialization, before setup() runs.
 * OceanCloud::begin() then creates the matching SwitchWidget / SliderWidget
 * (pin -1, so the block owns the GPIO) and registers it with the cloud
 * object, which is what finally connects channel V0 to its handler.
 */
#pragma once

#include <Arduino.h>

#include "OceanLabzCloudConfig.h"

class OceanCloud;

// Lightweight parameter container matching the generated SDK's
// param.asInt() / param.asBool() / param.asString() interface.
class OceanlabzParam {
 public:
  OceanlabzParam() : m_value(0) {}
  explicit OceanlabzParam(long value) : m_value(value) {}

  long asInt() const { return m_value; }
  bool asBool() const { return m_value != 0; }
  String asString() const { return String(m_value); }

 private:
  long m_value;
};

namespace oceanlabz_compat {

typedef void (*Handler)(OceanlabzParam& param);

struct HandlerEntry {
  const char* channel;
  Handler handler;
  bool slider;
};

// Records one OCEANLABZ_WRITE()/OCEANLABZ_SLIDER() block. Called from the
// block's static initializer; safe to call before the Arduino core is up.
bool registerHandler(const char* channel, Handler handler, bool slider);

size_t handlerCount();
const HandlerEntry* handlerAt(size_t index);

// Creates a widget for every registered block and registers it with `cloud`.
// Called by OceanCloud::begin(); does nothing on later calls.
void bindHandlers(OceanCloud& cloud);

}  // namespace oceanlabz_compat

// Skipped when the generated single-header SDK (Oceanlabz.h) is in use.
#ifndef OCEANLABZ_WRITE
#define OCEANLABZ_WRITE(channel)                                                          \
  void oceanlabz_handler_##channel(OceanlabzParam& param);                                \
  namespace {                                                                             \
  const bool oceanlabz_registered_##channel __attribute__((unused)) =                      \
      ::oceanlabz_compat::registerHandler(#channel, oceanlabz_handler_##channel, false);   \
  }                                                                                       \
  void oceanlabz_handler_##channel(OceanlabzParam& param)
#endif

#ifndef OCEANLABZ_SLIDER
#define OCEANLABZ_SLIDER(channel)                                                         \
  void oceanlabz_slider_handler_##channel(OceanlabzParam& param);                         \
  namespace {                                                                             \
  const bool oceanlabz_slider_registered_##channel __attribute__((unused)) =              \
      ::oceanlabz_compat::registerHandler(#channel, oceanlabz_slider_handler_##channel,   \
                                          true);                                          \
  }                                                                                       \
  void oceanlabz_slider_handler_##channel(OceanlabzParam& param)
#endif
