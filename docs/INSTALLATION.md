# Installation

## Requirements

| Item | Version |
|---|---|
| Arduino IDE | 1.8.x or 2.x |
| ESP32 Arduino core | 2.0.0 or newer (tested on 3.3.12) |
| Board | ESP32 or ESP32-S3 |
| Account | [cloud.oceanlabz.com](https://cloud.oceanlabz.com) |

No other libraries are needed.

## Install the ESP32 core

Open **File → Preferences**. Add this URL to **Additional Boards Manager URLs**:

```text
https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

Open **Tools → Board → Boards Manager**, search for `esp32` and install
**esp32 by Espressif Systems**.

## Install the library

**ZIP (Arduino IDE 2.x):** zip the `OceanLabz-Cloud-SDK` folder, then use
**Sketch → Include Library → Add .ZIP Library…** and select the file. Restart
the IDE.

**Manual copy:** copy the `OceanLabz-Cloud-SDK` folder into your Arduino `libraries`
folder (Windows: `Documents\Arduino\libraries`). Restart the IDE. The examples
appear under **File → Examples → OceanLabz-Cloud-SDK**.

**arduino-cli:**

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 --libraries /path/to/OceanLabz-Cloud-SDK \
  examples/09_AllWidgets
```

## Get your credentials

1. Sign in at <https://cloud.oceanlabz.com>.
2. Open your project and select the device.
3. Open the device section. It shows the **Device ID** (for example
   `dev_c649d1077273ce1e`) and the **device token**.

A device token works like a password. Do not commit a real token to a public
repository. The library removes the token from logs.

## Match dashboard channels

Each dashboard widget has a channel such as `V0`. The channel links the widget
to the firmware call.

| Widget | Channel | Firmware call |
|---|---|---|
| Switch | V0 | `ledSwitch.begin("V0", 2)` |
| Slider | V1 | `slider.begin("V1", 0, 255)` |
| Gauge | V2 | `temperature.begin("V2", 0, 100)` |
| Google Map | V3 | `location.begin("V3")` |
| Water Level | V4 | `waterTank.begin("V4")` |
| Battery | V5 | `battery.begin("V5")` |
| Serial Monitor | V6 | `serialMonitor.begin("V6")` |
| Reset Button | none | `resetButton.begin()` |
| RGB LED | V8 | `rgbLed.begin("V8")` |

A channel mismatch is the most common setup error. The device sends data, but
the dashboard widget does not change.

## First upload

Open **File → Examples → OceanLabz-Cloud-SDK → 01_Switch**. Edit the four values at
the top of the sketch:

```cpp
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* DEVICE_ID     = "YOUR_DEVICE_ID";
const char* DEVICE_TOKEN  = "YOUR_DEVICE_TOKEN";
```

Select your board and upload the sketch. Open the Serial Monitor at **115200
baud**. You should see:

```text
[OceanLabz] Device ID: dev_c649d1077273ce1e
[OceanLabz] Broker:    cloud.oceanlabz.com:8883 (TLS: yes)
[OceanLabz] Wi-Fi connected: 192.168.1.42 (RSSI -58 dBm)
[OceanLabz] MQTT connected as 'dev_c649d1077273ce1e'
[OceanLabz] Widget registered: switch on channel
[OceanLabz]   channel: V0
```

The device shows as online in the dashboard. Toggling the switch changes the
on-board LED.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `begin(): device ID is required` | `DEVICE_ID` is empty. |
| Serial stops at `Wi-Fi connecting` | Wrong SSID or password. The ESP32 uses only 2.4 GHz. |
| `CONNACK rejected: 4` | The token does not belong to this device, or it was regenerated. |
| `CONNACK rejected: 5` | The device was deleted or disabled in the dashboard. |
| Drops every ~30 s | No PINGRESP. A firewall or captive portal blocks port 8883. |
| Dashboard flips ONLINE and OFFLINE | The board resets. Look for `Brownout detector was triggered` in the log. Use a 5 V supply with at least 1 A and a short, thick USB cable. |
| Widget does not move | The channel in `begin()` does not match the dashboard channel. |
| Dashboard shows `pending` | No hardware ack. Check for `<< devices/.../widgets/V0/set` in the log. `unregistered channel` means the channel differs. |
| `Sketch too big` in `09_AllWidgets` | Set **Tools → Partition Scheme → Huge APP (3MB No OTA)**. |

## Debug logs

The library prints diagnostics on USB serial by default. To turn them off:

```cpp
#define OCEANLABZ_ENABLE_DEBUG_LOG 0
#include <OceanLabzCloud.h>
```

The device token is never printed.
