/*
 * OceanLabz-Cloud-SDK - WidgetManager
 *
 * Fixed-capacity registry (no heap) that maps dashboard channels to widget
 * instances and fans out lifecycle events. Adding a widget never requires
 * changing this class.
 */
#pragma once

#include <Arduino.h>

#include "WidgetBase.h"

class WidgetManager {
 public:
  WidgetManager();

  // Registers a widget. Fails on duplicate channel, missing begin(), or when
  // OCEANLABZ_MAX_WIDGETS is exceeded.
  bool add(WidgetBase& widget);

  WidgetBase* find(const char* channel);
  WidgetBase* findByType(WidgetType type);

  size_t count() const { return m_count; }
  WidgetBase* at(size_t index) const;
  bool full() const { return m_count >= OCEANLABZ_MAX_WIDGETS; }

  void attachAll(CloudConnection* connection);
  void attachCloudAll(class OceanCloud* cloud);

  void loopAll();
  void publishAll();
  void connectedAll();

 private:
  WidgetBase* m_widgets[OCEANLABZ_MAX_WIDGETS];
  size_t m_count = 0;
};
