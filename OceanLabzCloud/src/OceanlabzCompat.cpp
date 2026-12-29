#include "OceanlabzCompat.h"

#include <string.h>

#include "OceanCloud.h"
#include "widgets/SliderWidget.h"
#include "widgets/SwitchWidget.h"

namespace oceanlabz_compat {

namespace {

// Plain aggregates only: the registration table must be usable during static
// initialization, before any constructor in this translation unit has run.
HandlerEntry g_entries[OCEANLABZ_MAX_WIDGETS];
size_t g_count = 0;

// Storage for the widgets created by bindHandlers(). Pin is left at -1 so the
// OCEANLABZ_WRITE()/OCEANLABZ_SLIDER() block owns the hardware.
SwitchWidget g_switchWidgets[OCEANLABZ_MAX_WIDGETS];
SliderWidget g_sliderWidgets[OCEANLABZ_MAX_WIDGETS];
bool g_bound = false;

}  // namespace

bool registerHandler(const char* channel, Handler handler, bool slider) {
  if (channel == nullptr || channel[0] == '\0' || handler == nullptr) return false;
  if (g_count >= OCEANLABZ_MAX_WIDGETS) return false;

  for (size_t i = 0; i < g_count; ++i) {
    if (strcmp(g_entries[i].channel, channel) == 0) return false;  // duplicate block
  }

  g_entries[g_count].channel = channel;
  g_entries[g_count].handler = handler;
  g_entries[g_count].slider = slider;
  ++g_count;
  return true;
}

size_t handlerCount() { return g_count; }

const HandlerEntry* handlerAt(size_t index) {
  if (index >= g_count) return nullptr;
  return &g_entries[index];
}

void bindHandlers(OceanCloud& cloud) {
  if (g_bound) return;
  g_bound = true;

  size_t switchIndex = 0;
  size_t sliderIndex = 0;

  for (size_t i = 0; i < g_count; ++i) {
    const HandlerEntry& entry = g_entries[i];
    Handler handler = entry.handler;

    if (entry.slider) {
      if (sliderIndex >= OCEANLABZ_MAX_WIDGETS) break;
      SliderWidget& widget = g_sliderWidgets[sliderIndex++];
      // The dashboard slider range is not part of the macro, so use the
      // 0-255 range the console uses for PWM channels.
      if (!widget.begin(entry.channel, 0, 255, 1)) continue;
      widget.onChange([handler](long value) {
        OceanlabzParam param(value);
        handler(param);
      });
      if (cloud.addWidget(widget)) {
        OCEANLABZ_DEBUGF("[OceanLabz] %s: slider block registered\n", entry.channel);
      }
    } else {
      if (switchIndex >= OCEANLABZ_MAX_WIDGETS) break;
      SwitchWidget& widget = g_switchWidgets[switchIndex++];
      if (!widget.begin(entry.channel)) continue;
      widget.onChange([handler](bool on) {
        OceanlabzParam param(on ? 1 : 0);
        handler(param);
      });
      if (cloud.addWidget(widget)) {
        OCEANLABZ_DEBUGF("[OceanLabz] %s: OCEANLABZ_WRITE handler registered\n",
                         entry.channel);
      }
    }
  }
}

}  // namespace oceanlabz_compat
