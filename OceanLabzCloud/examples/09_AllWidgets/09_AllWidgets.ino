/*
 * 09_AllWidgets - all widgets on a single device.
 *
 * Dashboard channel map (create the widgets with these channels, in the same
 * order the single-widget examples use):
 *   V0  Switch          - relay/LED on GPIO 2
 *   V1  Slider          - LED PWM on GPIO 5
 *   V2  Gauge           - temperature (swap for a potentiometer on GPIO 34 as
 *                         in 04_Gauge)
 *   V3  Google Map      - location
 *   V4  Water Level     - tank
 *   V5  Battery         - battery
 *   V6  Serial Monitor  - logs
 *   (Reset Button needs no channel - it uses the device commands topic)
 *   V8  RGB LED         - through-hole R/G/B LED on GPIO 25/26/27
 *                         (for a WS2812, see 10_RGBLed)
 *
 * Every widget shares one Wi-Fi connection and one MQTT session.
 */

#define OCEANLABZ_FIRMWARE_VERSION "1.0.0"

#include <WiFi.h>
#include <esp_system.h>
#include <OceanLabzCloud.h>

// ------------------------- EDIT THESE FOUR VALUES --------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* DEVICE_ID     = "YOUR_DEVICE_ID";  // label only: begin() resolves the real
                                             // dev_... id from the token on the cloud
const char* DEVICE_TOKEN  = "YOUR_DEVICE_TOKEN";
// ---------------------------------------------------------------------------

#define CH_SWITCH "V0"
#define CH_SLIDER "V1"
#define CH_GAUGE "V2"
#define CH_MAP "V3"
#define CH_WATER "V4"
#define CH_BATTERY "V5"
#define CH_SERIAL "V6"
#define CH_RGB "V8"

#define PWM_PIN 5
#define SWITCH_PIN 2
#define TANK_HEIGHT_CM 120.0f
#define PIN_RED 25
#define PIN_GREEN 26
#define PIN_BLUE 27

OceanCloud Oceanlabz;  // cloud object (same name as the SDK)
SliderWidget slider;
SwitchWidget relay;
GaugeWidget temperature;
GMapWidget location;
WaterLevelWidget waterTank;
BatteryWidget battery;
SerialMonitorWidget serialMonitor;
ResetWidget resetButton;
RGBWidget rgbLed;

// A device that keeps rebooting looks like a broken connection on the
// dashboard: it goes ONLINE after each connect and OFFLINE while the board
// boots again. Printing why the board restarted separates a network fault
// from a power fault.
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
  Serial.printf("Firmware: %s | All widgets examples\n", OCEANLABZ_FIRMWARE_VERSION);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  pinMode(SWITCH_PIN, OUTPUT);
  digitalWrite(SWITCH_PIN, LOW);
  pinMode(PWM_PIN, OUTPUT);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_BLUE, OUTPUT);
  analogWriteResolution(PIN_RED, 8);
  analogWriteResolution(PIN_GREEN, 8);
  analogWriteResolution(PIN_BLUE, 8);

  // ---- Cloud -------------------------------------------------------------
  // Starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);
  Oceanlabz.onConnect([]() { Serial.println("Cloud connected"); });
  Oceanlabz.onDisconnect([]() { Serial.println("Cloud disconnected"); });

  // ---- Widgets -----------------------------------------------------------
  slider.begin(CH_SLIDER, 0, 255, 1);
  slider.onChange([](long value) { analogWrite(PWM_PIN, (int)value); });

  relay.begin(CH_SWITCH, SWITCH_PIN, true);
  relay.onChange([](bool on) { Serial.printf("Relay: %s\n", on ? "ON" : "OFF"); });

  temperature.begin(CH_GAUGE, 0.0f, 100.0f, 2, "C");

  location.begin(CH_MAP);
  location.setMinInterval(5000);

  waterTank.begin(CH_WATER);
  waterTank.setTankHeightCm(TANK_HEIGHT_CM);
  waterTank.setThresholds(15.0f, 95.0f);

  battery.begin(CH_BATTERY);

  serialMonitor.begin(CH_SERIAL);
  serialMonitor.onCommand([](const char* command) {
    serialMonitor.printf(OCEAN_LOG_INFO, "command received: %s", command);
  });

  resetButton.begin();  // no channel needed

  rgbLed.begin(CH_RGB);
  rgbLed.onChange([](uint8_t r, uint8_t g, uint8_t b) {
    analogWrite(PIN_RED, r);
    analogWrite(PIN_GREEN, g);
    analogWrite(PIN_BLUE, b);
  });

  // ---- Register ----------------------------------------------------------
  Oceanlabz.addWidget(slider);
  Oceanlabz.addWidget(relay);
  Oceanlabz.addWidget(temperature);
  Oceanlabz.addWidget(location);
  Oceanlabz.addWidget(waterTank);
  Oceanlabz.addWidget(battery);
  Oceanlabz.addWidget(serialMonitor);
  Oceanlabz.addWidget(resetButton);
  Oceanlabz.addWidget(rgbLed);

  Serial.printf("Channel %s -> Switch on GPIO %d\n", CH_SWITCH, SWITCH_PIN);
  Serial.printf("Channel %s -> Slider PWM on GPIO %d\n", CH_SLIDER, PWM_PIN);
  Serial.printf("Channel %s -> Gauge (temperature)\n", CH_GAUGE);
  Serial.printf("Channel %s -> Google Map (location)\n", CH_MAP);
  Serial.printf("Channel %s -> Water Level (tank %.1f cm)\n", CH_WATER, TANK_HEIGHT_CM);
  Serial.printf("Channel %s -> Battery\n", CH_BATTERY);
  Serial.printf("Channel %s -> Serial Monitor (telemetry/serial)\n", CH_SERIAL);
  Serial.printf("Channel %s -> RGB LED on GPIO %d/%d/%d\n", CH_RGB, PIN_RED, PIN_GREEN,
                PIN_BLUE);
  Serial.println("Reset Button -> device commands (no channel)");

  serialMonitor.info("All widgets example started");
  Serial.println("All widgets example ready");
}

void loop() {
  // Heartbeat, reconnect and the command dispatch all run here.
  Oceanlabz.run();

  if (!Oceanlabz.connected()) return;

  // ---- Telemetry (simulated inputs) --------------------------------------
  static unsigned long lastSlow = 0;
  if (millis() - lastSlow >= 5000) {
    lastSlow = millis();

    // Gauge
    static float celsius = 24.0f;
    celsius += 0.4f;
    if (celsius > 40.0f) celsius = 24.0f;
    temperature.setValue(celsius);

    // Map
    static float drift = 0.0f;
    drift += 0.0004f;
    location.setLocation(26.912434 + drift, 75.787270 + drift, 280.0f, 10.0f, 45.0f, 3.0f, 8);

    // Water level
    const float simulatedLevel = 40.0f + (millis() / 1000UL % 60);
    waterTank.updateFromLevelCm(simulatedLevel);

    // Battery
    battery.update(87.5f, 4.02f, BATTERY_DISCHARGING, "OK");

    serialMonitor.printf(OCEAN_LOG_INFO, "tick: heap=%uB rssi=%ddBm", ESP.getFreeHeap(),
                         WiFi.RSSI());
  }

  // ---- Local switch toggle every 20 s ------------------------------------
  static unsigned long lastToggle = 0;
  if (millis() - lastToggle >= 20000) {
    lastToggle = millis();
    relay.setState(!relay.state());
  }
}
