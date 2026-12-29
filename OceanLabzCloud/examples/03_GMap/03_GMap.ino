/*
 * 03_GMap - place a marker on the dashboard Google Map from a real GPS.
 *
 * NO GPS LIBRARY IS REQUIRED. This sketch reads NMEA sentences from a u-blox
 * GPS module on Serial2 and publishes the fix to devices/{id}/telemetry/gps.
 *
 * WIRING (u-blox module):
 *   GPS TX  ->  ESP32 GPIO 16  (Serial2 RX)
 *   GPS RX  ->  ESP32 GPIO 17  (Serial2 TX)
 *   GPS VCC ->  3.3 V or 5 V (check your module)
 *   GPS GND ->  GND
 *
 * The sketch finds the GPS baud rate automatically (9600, 38400, 57600,
 * 115200, 4800, 230400) and prints the first NMEA lines on Serial so you can
 * see what the module sends.
 *
 * DASHBOARD: add a Google Map widget on channel V4.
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

#define MAP_CHANNEL "V4"

#define GPS_BAUD 9600      // fallback baud if auto-detect finds nothing
#define GPS_RX_PIN 16      // ESP32 RX <- GPS TX
#define GPS_TX_PIN 17      // ESP32 TX -> GPS RX
#define GPS_RAW_DEBUG 1    // print the first 5 NMEA lines on Serial

#define PUBLISH_INTERVAL_MS 5000UL  // send a position at most every 5 s
#define FIX_TIMEOUT_MS 10000UL      // no fix for 10 s -> report NO_FIX

OceanCloud Oceanlabz;  // cloud object (same name as the SDK)
GMapWidget location;

// Latest values parsed from the NMEA stream.
struct GpsState {
  double latitude = 0.0;
  double longitude = 0.0;
  float altitude = 0.0f;
  float speedKmph = -1.0f;
  float heading = -1.0f;
  int satellites = 0;
  bool hasFix = false;
  unsigned long lastFixMs = 0;
  unsigned long lastNmeaMs = 0;   // time of the last valid NMEA sentence
  uint32_t bytesSeen = 0;         // raw bytes read from the GPS
  uint32_t badChecksums = 0;      // sentences with a bad checksum
  int rawLinesPrinted = 0;
} gps;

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

// XOR checksum between '$' and '*'.
static bool nmeaChecksumOk(const char* line) {
  if (line[0] != '$') return false;
  const char* star = strchr(line, '*');
  if (star == nullptr || star[1] == '\0' || star[2] == '\0') return false;

  uint8_t sum = 0;
  for (const char* p = line + 1; p < star; ++p) sum ^= (uint8_t)*p;

  const char hex[3] = {star[1], star[2], '\0'};
  char* end = nullptr;
  const unsigned long expected = strtoul(hex, &end, 16);
  if (end == hex) return false;
  return (uint8_t)expected == sum;
}

// Split "$GPGGA,123519,4807.038,N,...*47" on commas. The checksum is cut off
// the last field. Returns the number of fields written.
static int splitFields(const char* line, char fields[][16], int maxFields) {
  int count = 0;
  const char* p = (line[0] == '$') ? line + 1 : line;

  while (count < maxFields) {
    const char* comma = strchr(p, ',');
    const char* end = (comma != nullptr) ? comma : p + strlen(p);
    const char* star = strchr(p, '*');
    if (star != nullptr && star < end) end = star;

    size_t len = (size_t)(end - p);
    if (len > 15) len = 15;
    memcpy(fields[count], p, len);
    fields[count][len] = '\0';
    ++count;

    if (comma == nullptr) break;
    p = comma + 1;
  }
  return count;
}

// "4807.038" + "N" -> 48.117300
static double nmeaToDegrees(const char* value, const char* hemisphere) {
  if (value[0] == '\0') return 0.0;
  const double raw = atof(value);
  const int degrees = (int)(raw / 100.0);
  const double minutes = raw - degrees * 100.0;
  double result = degrees + minutes / 60.0;
  if (hemisphere[0] == 'S' || hemisphere[0] == 'W') result = -result;
  return result;
}

// Parse one NMEA sentence. GGA gives position, altitude and satellites.
// RMC gives speed and heading. Returns true when the checksum is valid.
static bool handleNmeaLine(const char* line) {
  if (!nmeaChecksumOk(line)) return false;
  gps.lastNmeaMs = millis();

  char fields[20][16];
  const int count = splitFields(line, fields, 20);
  if (count < 7 || strlen(fields[0]) < 5) return true;

  const char* type = fields[0] + 2;  // skip the talker id (GP, GN, ...)

  if (strcmp(type, "GGA") == 0 && count >= 15) {
    gps.satellites = atoi(fields[7]);
    const int fixQuality = atoi(fields[6]);

    if (fixQuality > 0 && fields[2][0] != '\0' && fields[4][0] != '\0') {
      gps.latitude = nmeaToDegrees(fields[2], fields[3]);
      gps.longitude = nmeaToDegrees(fields[4], fields[5]);
      if (fields[9][0] != '\0') gps.altitude = (float)atof(fields[9]);
      gps.hasFix = true;
      gps.lastFixMs = millis();
    } else {
      gps.hasFix = false;
    }
  } else if (strcmp(type, "RMC") == 0 && count >= 10) {
    if (fields[2][0] == 'A') {  // A = valid, V = void
      if (fields[7][0] != '\0') gps.speedKmph = (float)(atof(fields[7]) * 1.852);  // knots
      if (fields[8][0] != '\0') gps.heading = (float)atof(fields[8]);
    }
  }
  return true;
}

// Read bytes from the GPS and parse complete lines.
static void pollGps() {
  static char line[96];
  static size_t lineLen = 0;
  static bool inSentence = false;

  while (Serial2.available() > 0) {
    const char c = (char)Serial2.read();
    ++gps.bytesSeen;
    if (c == '\r') continue;

    if (c == '$') {  // start of a new sentence
      lineLen = 0;
      inSentence = true;
    }
    if (!inSentence) continue;  // skip fragments before the first '$'

    if (c == '\n') {
      line[lineLen] = '\0';
      if (lineLen > 1) {
        if (GPS_RAW_DEBUG && gps.rawLinesPrinted < 5) {
          ++gps.rawLinesPrinted;
          Serial.printf("GPS raw: %s\n", line);
        }
        if (!handleNmeaLine(line)) {
          ++gps.badChecksums;
          if (gps.badChecksums <= 3) {
            Serial.printf("GPS: bad checksum: %s\n", line);
          }
        }
      }
      lineLen = 0;
      inSentence = false;
      continue;
    }

    if (lineLen < sizeof(line) - 1) line[lineLen++] = c;
  }
}

// Wait up to timeoutMs for a sentence that starts like an NMEA line
// ($GPGGA, $GNGGA, $GPRMC, ...). Returns true when one is found.
static bool gpsBaudWorks(unsigned long baud, unsigned long timeoutMs) {
  Serial2.begin(baud, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  const unsigned long start = millis();
  char head[4];
  int idx = 0;

  while (millis() - start < timeoutMs) {
    while (Serial2.available() > 0) {
      const char c = (char)Serial2.read();
      if (idx == 0) {
        if (c == '$') head[idx++] = c;
        continue;
      }
      head[idx++] = c;
      if (idx >= 3) {
        if (head[1] == 'G' && (head[2] == 'P' || head[2] == 'N' || head[2] == 'L' ||
                               head[2] == 'A' || head[2] == 'B')) {
          return true;
        }
        idx = 0;
        if (c == '$') head[idx++] = c;
      }
    }
    delay(1);
  }
  return false;
}

// Try the common u-blox baud rates until valid NMEA data arrives.
// Returns the baud rate, or 0 when no data was found.
static unsigned long detectGpsBaud() {
  static const unsigned long kRates[] = {9600, 38400, 57600, 115200, 4800, 230400};
  for (size_t i = 0; i < sizeof(kRates) / sizeof(kRates[0]); ++i) {
    if (kRates[i] == GPS_BAUD) continue;  // already tried first
    if (gpsBaudWorks(kRates[i], 1500)) return kRates[i];
  }
  return 0;
}

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n=======================================================");
  Serial.println("OceanLabz ESP32 firmware initializing...");
  Serial.printf("Firmware: %s | Channel %s: Google Map (telemetry/gps)\n",
                OCEANLABZ_FIRMWARE_VERSION, MAP_CHANNEL);
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("=======================================================");

  // u-blox GPS on Serial2: ESP32 RX = GPIO 16, ESP32 TX = GPIO 17.
  Serial.printf("GPS: Serial2 RX=GPIO %d TX=GPIO %d, detecting baud...\n", GPS_RX_PIN,
                GPS_TX_PIN);
  unsigned long gpsBaud = 0;
  if (gpsBaudWorks(GPS_BAUD, 2000)) {
    gpsBaud = GPS_BAUD;
  } else {
    gpsBaud = detectGpsBaud();
  }
  if (gpsBaud == 0) {
    Serial2.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
    Serial.println("GPS: no NMEA data found. Check GPS TX -> GPIO 16 and GPS power.");
  } else {
    Serial.printf("GPS: NMEA data found at %lu baud\n", gpsBaud);
  }

  // Starts Wi-Fi, NTP and MQTT.
  Oceanlabz.begin(WIFI_SSID, WIFI_PASSWORD, DEVICE_ID, DEVICE_TOKEN);

  // The GPS module adds load on the 3.3 V rail. Lower the Wi-Fi TX power to
  // reduce current spikes that trigger the brownout detector.
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  if (!location.begin(MAP_CHANNEL)) {
    Serial.println("Map channel is invalid");
  }

  // Publish at most one position every 5 seconds (default is 2 s).
  location.setMinInterval(PUBLISH_INTERVAL_MS);

  // Optional: react when the dashboard pushes coordinates to the widget.
  location.onLocationFromCloud([](double lat, double lon) {
    Serial.printf("Dashboard set target: %.6f, %.6f\n", lat, lon);
  });

  Oceanlabz.addWidget(location);
  Serial.printf("Channel %s -> Google Map (telemetry/gps)\n", MAP_CHANNEL);
  Serial.println("Map example ready");
}

void loop() {
  // Heartbeat, reconnect and the V3 command dispatch all run here.
  Oceanlabz.run();

  // Always read the GPS, even while the cloud is connecting.
  pollGps();

  if (!Oceanlabz.connected()) return;

  static unsigned long lastPublish = 0;
  static unsigned long lastNoFix = 0;
  const unsigned long now = millis();

  if (gps.hasFix && now - gps.lastFixMs <= FIX_TIMEOUT_MS) {
    if (now - lastPublish >= PUBLISH_INTERVAL_MS) {
      lastPublish = now;
      if (location.setLocation(gps.latitude, gps.longitude, gps.altitude, gps.speedKmph,
                               gps.heading, -1.0f, gps.satellites)) {
        Serial.printf("GPS fix: %.6f, %.6f alt=%.1fm sats=%d\n", gps.latitude, gps.longitude,
                      gps.altitude, gps.satellites);
      }
    }
  } else if (now - lastNoFix >= FIX_TIMEOUT_MS) {
    lastNoFix = now;
    location.setNoFix("NO_FIX", gps.satellites);
    if (gps.lastNmeaMs == 0) {
      Serial.printf("GPS: no NMEA data yet (bytes=%lu). Check GPS TX -> GPIO 16.\n",
                    (unsigned long)gps.bytesSeen);
    } else if (now - gps.lastNmeaMs > 5000) {
      Serial.printf("GPS: NMEA stopped (bytes=%lu, bad=%lu). Check wiring.\n",
                    (unsigned long)gps.bytesSeen, (unsigned long)gps.badChecksums);
    } else {
      Serial.printf("GPS: no fix yet (sats=%d). Searching for satellites...\n",
                    gps.satellites);
    }
  }
}
