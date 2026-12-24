#pragma once
#include <cstdint>

namespace max_detail {
extern bool g_on;       // the settings file's max_detail: nothing fades or shrinks away with distance
extern uint32_t g_fog;  // fog_distance: how far off the fog is, in percent of the original (100, the default)
uint32_t Fog();         // g_fog clamped to 100..1000
}  // namespace max_detail
