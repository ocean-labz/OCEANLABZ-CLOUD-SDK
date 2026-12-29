/*
 * ======================================================================
 *  OceanLabz-Cloud-SDK - Arduino firmware library for cloud.oceanlabz.com
 * ======================================================================
 *
 *  Quick start:
 *
 *    #include <OceanLabzCloud.h>
 *
 *    OceanCloud Oceanlabz;
 *
 *    // Channel V0 -> this block, exactly like the generated firmware.
 *    OCEANLABZ_WRITE(V0) {
 *      digitalWrite(2, param.asInt() ? HIGH : LOW);
 *    }
 *
 *    void setup() {
 *      Serial.begin(115200);
 *      Oceanlabz.begin("YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD", "YOUR_DEVICE_ID", "YOUR_DEVICE_TOKEN");
 *    }
 *
 *    void loop() { Oceanlabz.run(); }
 *
 *  The widget classes (SwitchWidget, SliderWidget, ...) remain available for
 *  sketches that prefer to wire a widget up by hand.
 *
 *  Targets ESP32 and ESP32-S3 with the Arduino IDE. No third-party
 *  dependencies: MQTT 3.1.1 over TLS is implemented in-library and follows the
 *  existing platform protocol exactly.
 * ======================================================================
 */
#pragma once

#include "OceanLabzCloudConfig.h"

#include "CloudData.h"
#include "CloudConnection.h"
#include "MqttLite.h"
#include "OceanlabzCompat.h"
#include "OceanCloud.h"
#include "WidgetBase.h"
#include "WidgetManager.h"

#include "widgets/BatteryWidget.h"
#include "widgets/GMapWidget.h"
#include "widgets/GaugeWidget.h"
#include "widgets/RGBWidget.h"
#include "widgets/ResetWidget.h"
#include "widgets/SerialMonitorWidget.h"
#include "widgets/SliderWidget.h"
#include "widgets/SwitchWidget.h"
#include "widgets/WaterLevelWidget.h"
