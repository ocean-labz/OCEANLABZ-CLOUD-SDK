#include "WidgetManager.h"

#include <string.h>

#include "CloudData.h"

WidgetManager::WidgetManager() {
  for (size_t i = 0; i < OCEANLABZ_MAX_WIDGETS; ++i) m_widgets[i] = nullptr;
}

bool WidgetManager::add(WidgetBase& widget) {
  if (!widget.isBegun()) {
    OCEANLABZ_DEBUGF("[OceanLabz] addWidget() rejected: call widget.begin(...) first\n");
    return false;
  }

  if (widget.usesChannel() && find(widget.channel()) != nullptr) {
    OCEANLABZ_DEBUGF("[OceanLabz] addWidget() rejected: channel '%s' already registered\n",
                     widget.channel());
    return false;
  }

  if (full()) {
    OCEANLABZ_DEBUGF("[OceanLabz] addWidget() rejected: OCEANLABZ_MAX_WIDGETS (%u) reached\n",
                     (unsigned)OCEANLABZ_MAX_WIDGETS);
    return false;
  }

  m_widgets[m_count++] = &widget;
  return true;
}

WidgetBase* WidgetManager::find(const char* channel) {
  if (channel == nullptr || channel[0] == '\0') return nullptr;

  char upper[16];
  strncpy(upper, channel, sizeof(upper) - 1);
  upper[sizeof(upper) - 1] = '\0';
  ocloud::toUpperInPlace(upper);

  for (size_t i = 0; i < m_count; ++i) {
    WidgetBase* w = m_widgets[i];
    if (w != nullptr && w->channel()[0] != '\0' && strcmp(w->channel(), upper) == 0) return w;
  }
  return nullptr;
}

WidgetBase* WidgetManager::findByType(WidgetType type) {
  for (size_t i = 0; i < m_count; ++i) {
    WidgetBase* w = m_widgets[i];
    if (w != nullptr && w->type() == type) return w;
  }
  return nullptr;
}

WidgetBase* WidgetManager::at(size_t index) const {
  if (index >= m_count) return nullptr;
  return m_widgets[index];
}

void WidgetManager::attachAll(CloudConnection* connection) {
  for (size_t i = 0; i < m_count; ++i) {
    if (m_widgets[i] != nullptr) m_widgets[i]->attach(connection);
  }
}

void WidgetManager::attachCloudAll(OceanCloud* cloud) {
  for (size_t i = 0; i < m_count; ++i) {
    if (m_widgets[i] != nullptr) m_widgets[i]->attachCloud(cloud);
  }
}

void WidgetManager::loopAll() {
  for (size_t i = 0; i < m_count; ++i) {
    if (m_widgets[i] != nullptr) m_widgets[i]->loop();
  }
}

void WidgetManager::publishAll() {
  for (size_t i = 0; i < m_count; ++i) {
    if (m_widgets[i] != nullptr) m_widgets[i]->publishState();
  }
}

void WidgetManager::connectedAll() {
  for (size_t i = 0; i < m_count; ++i) {
    if (m_widgets[i] != nullptr) m_widgets[i]->onCloudConnected();
  }
}
