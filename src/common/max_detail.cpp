// max_detail: the most the level has to show, at any distance, and fog_distance, a setting of its own that keeps the
// original fog unless raised. Four things take objects away in the original:
//
// - Small scenery (trees, cacti, rocks, lamp posts: ca/res/detail.db). Each type has a MaxDistance, 100 to 1000 in the
//   shipped data. Its loader (0x9AFB0, thiscall) stores the distance at type+0x28, its square at +0x2C, 0.7 of it at +0x30
//   and the square of that at +0x34; the draw (0x9AC50) shrinks an object from 0.7 of the distance on and leaves it out
//   past it. The four are replaced after the loader ran.
// - Flocks (0x144810 and 0x149690 load them): MinFadeDist and MaxFadeDist, stored squared at +0x1B0 and +0x1B4, 300 to
//   1000, measured from the player's plane (0x143950).
// - The far clip distance, view+0x50: the player's world pass (0x1263D0) copies it from the level's settings
//   ([[0x3219C8]+0x100]+0x68), which missions change too, so it is raised where a view becomes matrices (0x2D410,
//   thiscall: the view at this+0xE3C), for the projection and the culling box alike.
// - The fog, which is full before the far clip in nearly every level (1650 of 1850, 4250 of 5000), so that a longer
//   clip alone shows shapes in the fog's color. The same function reads its start and stop from the level's settings (+0xD0,
//   +0xD4) for the shaders; they are scaled while it runs.
#include "max_detail.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "capture_view.h"
#include "core/log.h"
#include "cpu/x86_ops.h"

namespace max_detail {
bool g_on = true;
uint32_t g_fog = 100;
uint32_t Fog() { return std::clamp(g_fog, 100u, 1000u); }
}  // namespace max_detail

namespace {
uint32_t R32(const uint8_t* base, uint32_t a) {
    uint32_t v;
    std::memcpy(&v, base + a, 4);
    return v;
}
float F32(const uint8_t* base, uint32_t a) {
    float v;
    std::memcpy(&v, base + a, 4);
    return v;
}
void WF32(uint8_t* base, uint32_t a, float v) { std::memcpy(base + a, &v, 4); }

constexpr float kFar = 100000.0f;  // further than any level reaches

float FarClip(float level) { return std::max(level, std::clamp(level * 4.0f, 20000.0f, 50000.0f)); }

void Flock(uint8_t* base, uint32_t self) {
    if (!max_detail::g_on || !self || !(F32(base, self + 0x1B4) > 0)) return;
    WF32(base, self + 0x1B0, kFar * kFar);
    WF32(base, self + 0x1B4, 4 * kFar * kFar);
}
}  // namespace

// a small scenery type's loader
X86_EXTERN_FUNC(__imp__sub_0009AFB0);
X86_FUNC(sub_0009AFB0) {
    uint32_t type = ctx.ecx;
    __imp__sub_0009AFB0(ctx, base);
    if (!max_detail::g_on || !type) return;
    WF32(base, type + 0x28, 2 * kFar);
    WF32(base, type + 0x2C, 4 * kFar * kFar);
    WF32(base, type + 0x30, kFar);
    WF32(base, type + 0x34, kFar * kFar);
}

X86_EXTERN_FUNC(__imp__sub_00144810);
X86_FUNC(sub_00144810) {
    uint32_t self = ctx.ecx;
    __imp__sub_00144810(ctx, base);
    Flock(base, self);
}

X86_EXTERN_FUNC(__imp__sub_00149690);
X86_FUNC(sub_00149690) {
    uint32_t self = ctx.ecx;
    __imp__sub_00149690(ctx, base);
    Flock(base, self);
}

// a view into the matrices, the fog constants and the culling box
X86_EXTERN_FUNC(__imp__sub_0002D410);
X86_FUNC(sub_0002D410) {
    uint32_t view = ctx.ecx ? R32(base, ctx.ecx + 0xE3C) : 0;
    capture::Hold(base, view);
    uint32_t engine = R32(base, 0x3219C8), level = engine ? R32(base, engine + 0x100) : 0;
    if ((!max_detail::g_on && max_detail::Fog() == 100) || !view || !level) {
        __imp__sub_0002D410(ctx, base);
        return;
    }
    float clip = F32(base, level + 0x68);
    // only a view that has the level's own distance: not the menus' and the HUD's
    if (max_detail::g_on && clip > 0 && clip < 1.0e7f && F32(base, view + 0x50) == clip) {
        static float said = 0;
        if (said != clip) LOGR("max detail: far clip %.0f -> %.0f, fog %.0f to %.0f at %u%%", clip, FarClip(clip),
                               F32(base, level + 0xD0), F32(base, level + 0xD4), max_detail::Fog());
        said = clip;
        WF32(base, view + 0x50, FarClip(clip));
    }
    float start = F32(base, level + 0xD0), stop = F32(base, level + 0xD4);
    float k = float(max_detail::Fog()) / 100.0f;
    WF32(base, level + 0xD0, start > 0 ? start * k : start);
    WF32(base, level + 0xD4, stop > 0 ? stop * k : stop);
    __imp__sub_0002D410(ctx, base);
    WF32(base, level + 0xD0, start);
    WF32(base, level + 0xD4, stop);
}
