# Widgets guide

Every widget uses the same steps:

```cpp
WidgetClass widget;                    // 1. declare
widget.begin("V0", ...);               // 2. set channel and options
widget.onChange([](...) { ... });      // 3. optional callback
cloud.addWidget(widget);               // 4. register
```

Call `cloud.loop()` in `loop()`. It connects, handles commands, sends logs and
republishes state after a reconnect.

Use these helpers in `setup()` if needed:

```cpp
cloud.setHeartbeatInterval(8000);      // default 8000 ms
cloud.setReconnectInterval(5000);      // default 5000 ms
cloud.onConnect([]{ ... });
cloud.onDisconnect([]{ ... });
cloud.restart();                       // graceful reboot
```

The default widget limit is `OCEANLABZ_MAX_WIDGETS` (16). Change it before the
include:

```cpp
#define OCEANLABZ_MAX_WIDGETS 24
#include <OceanLabzCloud.h>
```

---

## SliderWidget

Integer slider. `step` must be 1 or more.

```cpp
SliderWidget slider;
slider.begin("V0", 0, 255, 1);        // channel, min, max, step
slider.onChange([](long v) { analogWrite(5, (int)v); });
cloud.addWidget(slider);
```

Methods: `setValue(v)` (clamped, snapped to step), `value()`, `setRange(min,
max)`, `setStep(s)`. The callback runs only when the value changes.

---

## SwitchWidget

ON/OFF switch with an optional GPIO output.

```cpp
SwitchWidget relay;
relay.begin("V1", 2, true);            // channel, pin, activeHigh
relay.onChange([](bool on) { ... });
cloud.addWidget(relay);
```

- `pin = -1`: no GPIO.
- `activeHigh = false`: invert the output for active-LOW relay boards.
- The widget writes the pin before your callback runs.
- `setState(on, report = true)` changes the state and publishes it.
- The switch does not save its state across reboots. Use `Preferences` if you
  need that.

---

## RGBWidget

Colour picker. The sketch drives the LED, so the code works for a WS2812 or an
R/G/B LED.

```cpp
RGBWidget rgbLed;
rgbLed.begin("V8", 100);               // channel, brightness limit %
rgbLed.onChange([](uint8_t r, uint8_t g, uint8_t b) {
  analogWrite(25, r);
  analogWrite(26, g);
  analogWrite(27, b);
});
cloud.addWidget(rgbLed);
```

Methods: `setColor(r, g, b, report = true)`, `setBrightness(pct, report =
true)`, `red()`, `green()`, `blue()`, `brightness()`, `packedColor()`,
`outputRed/Green/Blue()` (after brightness).

Accepted payloads: `{"r":255,"g":0,"b":0}`, `{"color":"#ff0000"}`,
`{"hex":"#F00"}`, `{"value":"255,0,0"}`, `{"value":16711680}`,
`{"brightness":60}`.

**WS2812.** `examples/10_RGBLed/Ws2812Led.h` is a small driver included with the
example. No extra library is needed:

```cpp
#include "Ws2812Led.h"
Ws2812Led strip;

void setup() { strip.begin(5, 1); }    // data pin, number of LEDs (max 8)
void apply(uint8_t r, uint8_t g, uint8_t b) { strip.setAll(r, g, b); strip.show(); }
```

**R/G/B LED.** Use one resistor per colour leg (220 ohm for a start). For a
common-anode LED, write `255 - r` instead of `r`.

---

## GMapWidget

Places a marker on the dashboard Google Map.

```cpp
GMapWidget location;
location.begin("V3");
location.setMinInterval(5000);         // default 2000 ms; 0 disables the limit
cloud.addWidget(location);

location.setLocation(26.912434, 75.787270);
```

Full form: `setLocation(lat, lng, altitude, speed, heading, accuracy,
satellites)`.

The library has no GPS driver. Use any source:

```cpp
#include <TinyGPS++.h>                 // install it yourself
TinyGPSPlus gps;

// ESP32 RX=GPIO 16 <- GPS TX, ESP32 TX=GPIO 17 -> GPS RX (Serial2)
void setup() { Serial2.begin(9600, SERIAL_8N1, 16, 17); }

void loop() {
  while (Serial2.available()) gps.encode(Serial2.read());
  if (gps.location.isValid()) {
    location.setLocation(gps.location.lat(), gps.location.lng(),
                         gps.altitude.meters(), gps.speed.kmph(),
                         gps.course.deg(), -1.0f, gps.satellites.value());
  }
}
```

See `examples/03_GMap` for a u-blox GPS reader with no GPS library.

The widget rejects latitude outside ±90, longitude outside ±180 and `(0, 0)`.
To report a missing fix: `location.setNoFix("NO_DATA", 0)`.

One device controls one map marker per project.

---

## GaugeWidget

Numeric gauge with configurable precision.

```cpp
GaugeWidget temperature;
temperature.begin("V2", 0.0f, 100.0f, 2, "C");   // min, max, decimals, units
temperature.setValue(23.456f);                    // sends 23.46
cloud.addWidget(temperature);
```

- Values are clamped to `min..max`.
- `setDecimals(n)` accepts 0–6.
- `setRange(min, max)` and `setUnits(text)` change settings at runtime.
- `units()` is sketch-side only. The payload has no unit field.
- `onChange(cb)` runs only on real changes.

---

## WaterLevelWidget

Tank level with status reporting.

```cpp
WaterLevelWidget waterTank;
waterTank.begin("V4");
waterTank.setTankHeightCm(120.0f);
waterTank.setTankCapacityLiters(500.0f);
waterTank.setThresholds(15.0f, 95.0f);           // low %, high %
waterTank.onThreshold([](bool low, bool high) { ... });
cloud.addWidget(waterTank);

// Analog water level sensor calibrated with a mV -> percent table.
// Resistive water sensors are not linear. Add one row for each measured
// height: {mV, percent}. The sketch interpolates between rows.
float sensorMv = analogReadMilliVolts(SENSOR_PIN);
float percentage = mvToPercent(sensorMv);
float levelCm = percentage / 100.0f * TANK_HEIGHT_CM;
waterTank.setLevel(levelCm, percentage, -1.0f, "OK");
```

Other send form: `setLevel(levelCm, percentage, distanceCm, status)`.

Status: `OK`, `DISCONNECTED`, `TIMEOUT`, `OUT_OF_RANGE`, `ERROR`. Other values
become `ERROR`. `onThreshold` runs only when a threshold is crossed.

---

## BatteryWidget

```cpp
BatteryWidget battery;
battery.begin("V5");
battery.setLowThreshold(20.0f);
battery.onLowBattery([](float pct) { Serial.println("low battery"); });
cloud.addWidget(battery);

battery.update(87.5f, 4.02f, BATTERY_DISCHARGING, "OK");
```

| Field | Meaning |
|---|---|
| `percentage` | 0–100, clamped |
| `voltage` | Volts. Pass `-1` if not measured. |
| `chargingState` | `BATTERY_UNKNOWN`, `BATTERY_CHARGING`, `BATTERY_DISCHARGING`, `BATTERY_FULL` |
| `status` | `OK`, or `UNAVAILABLE` from `setUnavailable()` |

Use `analogReadMilliVolts()` for the voltage. It uses the factory calibration.
One device controls one battery indicator per project.

---

## SerialMonitorWidget

Sends device logs to the dashboard without blocking the sketch.

```cpp
SerialMonitorWidget serialMonitor;
serialMonitor.begin("V6");
serialMonitor.setMinLevel(OCEAN_LOG_INFO);
serialMonitor.setFlushInterval(80);
serialMonitor.onCommand([](const char* cmd) { ... });
cloud.addWidget(serialMonitor);

serialMonitor.info("booted");
serialMonitor.printf(OCEAN_LOG_WARN, "heap=%u", ESP.getFreeHeap());
```

- `log()`, `debug()`, `info()`, `warn()`, `error()` and `printf()` only queue
  the message. `cloud.loop()` sends one message per interval.
- The queue holds 16 messages of up to 240 characters. Old messages are dropped
  when the queue is full.
- The device token is redacted automatically.
- `DEBUG` is filtered by default and sent as `INFO`. The platform accepts only
  `INFO`, `WARN` and `ERROR`.
- `pendingCount()` and `droppedCount()` give queue status.

Log state changes and periodic summaries. Do not log inside a tight loop.

---

## ResetWidget

Remote reboot. It needs no channel.

```cpp
ResetWidget resetButton;
resetButton.begin();
resetButton.onBeforeReset([]() {
  return !pumpIsRunning;          // false blocks the restart
});
cloud.addWidget(resetButton);
```

- A repeated `reset_id` is ignored, so it cannot cause a reboot loop.
- `onBeforeReset()` can refuse the restart.
- The device sends `command-ack` with `"status":"REBOOTING"`.
- The device disconnects cleanly, waits 150 ms and calls `ESP.restart()`.
- `requestReset()` restarts the device from local code.
- The old call `resetButton.begin("V7")` still compiles. The channel is ignored.

---

## Custom widget

1. Derive from `WidgetBase`. Set a `typeName()` and a pin index.
2. Implement `publishState()`. For a controllable widget, also implement
   `onCloudSet()`.
3. Send data with `publishStateJson(json)` or `publishTelemetry("kind", json)`.
4. Register with `cloud.addWidget(myWidget)`.

Example:

```cpp
#include "../WidgetBase.h"

class RelayWidget : public WidgetBase {
 public:
  RelayWidget() : WidgetBase(WIDGET_TYPE_CUSTOM, "relay") {}

  bool begin(const char* channel, int pin) {
    if (!WidgetBase::begin(channel)) return false;
    m_pin = pin;
    pinMode(m_pin, OUTPUT);
    digitalWrite(m_pin, LOW);
    return true;
  }

  bool onCloudSet(const char* payload, size_t len, const char* cmdId) override {
    bool closed = false;
    if (!ocloud::getBool(payload, "state", &closed)) {
      ackRejected(cmdId, ",\"error\":\"MISSING_STATE\"");
      return false;
    }
    m_closed = closed;
    digitalWrite(m_pin, m_closed ? HIGH : LOW);
    publishState();
    char extra[32];
    snprintf(extra, sizeof(extra), ",\"actual_state\":%d", m_closed ? 1 : 0);
    ackApplied(cmdId, extra);
    return true;
  }

  bool publishState() override {
    char json[48];
    snprintf(json, sizeof(json), "{\"state\":%d,\"actual_state\":%d}",
             m_closed ? 1 : 0, m_closed ? 1 : 0);
    return publishStateJson(json);
  }

 private:
  int m_pin = -1;
  bool m_closed = false;
};
```

`ocloud::` helpers in `CloudData.h`: `getString`, `getInt`, `getFloat`,
`getBool` (bounds-checked, no heap), `escapeJson`, `formatFloat`,
`equalsIgnoreCase`, `clampFloat`, `clampLong`, `isValidChannel`.

Checklist:

- [ ] Validate every inbound field. Ack rejections with a clear error.
- [ ] Keep payloads below about 250 bytes.
- [ ] Use stack buffers and `snprintf`. Do not allocate `String` per message.
- [ ] Do not call `delay()` or wait for a connection.
- [ ] Implement `publishState()` so state returns after a reconnect.
