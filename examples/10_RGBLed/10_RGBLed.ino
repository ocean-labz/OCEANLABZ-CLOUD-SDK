/*
 * 10_RGBLed - control one RGB LED from the browser.
 *
 * The dashboard RGB widget sends a colour to channel V8. This sketch applies it
 * to either LED type - only one #define changes.
 *
 * ---------------------------------------------------------------------------
 * CHOOSE YOUR LED (one line, below the credentials)
 *
 *   RGB_LED_TYPE = RGB_LED_WS2812        addressable LED / strip (1 LED)
 *   RGB_LED_TYPE = RGB_LED_THROUGHHOLE   classic 4-pin R, G, B, GND LED
 * ---------------------------------------------------------------------------
 *
 * WIRING - WS2812 / WS2812B (single LED or strip of up to 8):
 *
 *   LED VCC / 5V  ->  5V            (3.3 V data is accepted by most WS2812B)
 *   LED DIN       ->  D2 / GPIO 2   (330 ohm in series is good practice)
 *   LED GND       ->  GND
 *   LED DOUT      ->  next LED DIN  (strip only)
 *
 * WIRING - through-hole RGB LED, common cathode (R, G, B, GND):
 *
 *   R leg -> 220 ohm -> GPIO 15
 *   G leg -> 220 ohm -> GPIO 2
 *   B leg -> 220 ohm -> GPIO 4
 *   GND leg          -> GND   (longest leg)
 *
 *   Use one resistor per colour leg. A common-anode LED (longest leg to 3V3)
 *   also works: invert the three analogWrite values in applyColor().
 *
 *   GPIO 2 and GPIO 15 are boot pins. If the board will not flash, unplug
 *   the LED wires from GPIO 2 and GPIO 15 during the upload.
 *
 * DASHBOARD: add one RGB widget on channel V8. V0..V6 are used by the other
 *            examples (Switch, Slider, Gauge, Map, Water, Battery, Serial).
 *            Reset needs no channel, so the whole set can run on one device.
 */

#define OCEANLABZ_FIRMWARE_VERSION "1.0.0"

#include <WiFi.h>
#include <esp_system.h>
#include <OceanLabzCloud.h>

#include "Ws2812Led.h"

// ------------------------- EDIT THESE FOUR VALUES --------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* DEVICE_ID     = "YOUR_DEVICE_ID";  // label only: begin() resolves the real
                                             // dev_... id from the token on the cloud
const char* DEVICE_TOKEN  = "YOUR_DEVICE_TOKEN";
// ---------------------------------------------------------------------------

#define RGB_CHANNEL "V8"

// ---- Pick ONE: RGB_LED_WS2812 or RGB_LED_THROUGHHOLE ----------------------
#define RGB_LED_WS2812      1
#define RGB_LED_THROUGHHOLE 2

#ifndef RGB_LED_TYPE
#define RGB_LED_TYPE RGB_LED_THROUGHHOLE
#endif

#define WS2812_PIN    2    // WS2812 data in (D2 on ESP32)
#define WS2812_COUNT  1   // number of LEDs in the chain (max 8)

// Runs red, green, blue, white once in setup() so you can check the LED
// without the cloud. Set to 0 to skip the test.
#define LED_SELF_TEST 1

#define PIN_RED       15  // through-hole R leg
#define PIN_GREEN     2   // through-hole G leg (same pin as WS2812 data)
#define PIN_BLUE      4   // through-hole B leg

OceanCloud Oceanlabz;  // cloud object (same name as the SDK)
RGBWidget rgbLed;

#if RGB_LED_TYPE == RGB_LED_WS2812
Ws2812Led strip;
#endif

// Writes one colour to the LED. The widget already applied the dashboard
// brightness, so r/g/b here are the final 0..255 values.
void applyColor(uint8_t r, uint8_t g, uint8_t b) {
#if RGB_LED_TYPE == RGB_LED_WS2812
  strip.setAll(r, g, b);
  strip.show();
#else
  analogWrite(PIN_RED, r);
  analogWrite(PIN_GREEN, g);
  analogWrite(PIN_BLUE, b);
#endif
  Serial.printf("RGB: r=%u g=%u b=%u (#%02X%02X%02X)", (unsigned)r, (unsigned)g,
                (unsigned)b, (unsigned)r, (unsigned)g, (unsigned)b);
#if RGB_LED_TYPE == RGB_LED_WS2812
  Serial.printf(" -> WS2812 data pin GPIO %d\n", WS2812_PIN);
#else
  Serial.printf(" -> GPIO %d/%d/%d\n", PIN_RED, PIN_GREEN, PIN_BLUE);
#endif
}

static const char* resetReasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "POWERON (power was applied)";
    case ESP_RST_EXT:       return "EXTERNAL PIN";
    case ESP_RST_SW:        return "SOFTWARE (restart() or crash handler)";
    case ESP_RST_PANIC:     return "PANIC (exception/crash)";
    case ESP_RST_INT_WDT:   return "INTERRUPT WATCHDOG";
    case ESP_RST_TASK_WDT:  return "TASK WATCHDOG";
    case ESP_RST_WDT:       return "OTHER WATCHDOG";
    case ESP_RST_DEEPSLEEP: return "DEEP SLEEP WAKE";
    case ESP_RST_BROWNOUT:  return "BROWNOUT (3.3 V rail sagged)";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n=======================================================");
  Serial.println("OceanLabz ESP32 firmware initializing...");
  Serial.printf("Firmware: %s | Channel %s: RGB LED\n", OCEANLABZ_FIRMWARE_VERSION,
                RGB_CHANNEL);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

#if RGB_LED_TYPE == RGB_LED_WS2812
  Serial.printf("LED type: WS2812 on GPIO %d (%u LED)\n", WS2812_PIN,
                (unsigned)WS2812_COUNT);
  if (!strip.begin(WS2812_PIN, WS2812_COUNT)) {
    Serial.println("WS2812 init failed - check the data pin");
  } else {
#if LED_SELF_TEST
    // One-time LED test: red, green, blue, white, then off.
    Serial.println("WS2812 self-test: red, green, blue, white");
    const uint8_t testColors[4][3] = {
        {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
    for (uint8_t i = 0; i < 4; ++i) {
      strip.setAll(testColors[i][0], testColors[i][1], testColors[i][2]);
      strip.show();
      delay(300);
    }
    strip.clear();
    Serial.println("WS2812 self-test done");
#endif
  }
#else
  Serial.printf("LED type: common-cathode RGB on GPIO %d/%d/%d\n", PIN_RED, PIN_GREEN,
                PIN_BLUE);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_BLUE, OUTPUT);
  analogWriteResolution(PIN_RED, 8);
  analogWriteResolution(PIN_GREEN, 8);
  analogWriteResolution(PIN_BLUE, 8);
#if LED_SELF_TEST
  // One-time LED test: red, green, blue, white, then off.
  Serial.println("RGB LED self-test: red, green, blue, white");
  const uint8_t testColors[4][3] = {
      {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
  for (uint8_t i = 0; i < 4; ++i) {
    analogWrite(PIN_RED, testColors[i][0]);
    analogWrite(PIN_GREEN, testColors[i][1]);
    analogWrite(PIN_BLUE, testColors[i][2]);
    delay(300);
  }
  analogWrite(PIN_RED, 0);
  analogWrite(PIN_GREEN, 0);
  analogWrite(PIN_BLUE, 0);
  Serial.println("RGB LED self-test done");
#endif
#endif

  // Start dark until the dashboard sends a colour.
  applyColor(0, 0, 0);

  // Registers channel V8 and starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  // begin(channel, brightness). 100 % keeps every dashboard colour exact.
  if (!rgbLed.begin(RGB_CHANNEL, 100)) {
    Serial.println("RGB channel is invalid");
  }

  // Called for dashboard commands on channel V8 and for local setColor() calls.
  // This is the link from channel V8 to the LED pins.
  rgbLed.onChange([](uint8_t r, uint8_t g, uint8_t b) { applyColor(r, g, b); });

  Oceanlabz.addWidget(rgbLed);
#if RGB_LED_TYPE == RGB_LED_WS2812
  Serial.printf("Channel %s -> WS2812 data pin GPIO %d\n", RGB_CHANNEL, WS2812_PIN);
#else
  Serial.printf("Channel %s -> GPIO %d/%d/%d\n", RGB_CHANNEL, PIN_RED, PIN_GREEN, PIN_BLUE);
#endif

  Serial.println("RGB example ready - pick a colour on the dashboard");
}

void loop() {
  // Heartbeat, reconnect and the V8 command dispatch all run here.
  Oceanlabz.run();
}
