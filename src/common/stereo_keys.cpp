// Stereoscopic 3D, the player's side: the keys that turn it on, choose its output and tune its depth while playing.
// The renderer (sdk/runtime/gpu/d3d12.cpp) reads the settings these change before every frame.
#include "stereo_keys.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "app/app.h"
#include "core/log.h"
#include "gpu/stereo.h"

namespace stereo_keys {
uint32_t g_last_mode = stereo::kSideBySide;

const char* ModeLabel(uint32_t mode) {
    switch (mode) {
        case stereo::kSideBySide: return "side by side (half)";
        case stereo::kSideBySideFull: return "side by side (full)";
        case stereo::kOverUnder: return "over under (half)";
        case stereo::kOverUnderFull: return "over under (full)";
        case stereo::kLeiaSR: return "LeiaSR (glasses-free)";
        case stereo::kOpenXR: return "VR headset (OpenXR)";
        default: return "off";
    }
}

void ResetDepth() {
    const app::Settings defaults;
    app::Settings& s = app::Get();
    s.Separation() = s.stereo_mode == stereo::kOpenXR ? defaults.xr_separation : defaults.stereo_separation;  // the output in use
    s.stereo_convergence = defaults.stereo_convergence;
    s.stereo_auto_convergence = defaults.stereo_auto_convergence;
    s.stereo_hud_depth = defaults.stereo_hud_depth;
}

namespace {
void SetMode(uint32_t mode) {
    app::Settings& s = app::Get();
    if (s.stereo_mode != stereo::kOff) g_last_mode = s.stereo_mode;  // what F11 brings back
    s.stereo_mode = mode;
    if (mode != stereo::kOff) g_last_mode = mode;
    app::PostNote(std::string("3D: ") + ModeLabel(mode));
}

// v changed by step within lo..hi
void Tune(uint32_t& v, int step, uint32_t lo, uint32_t hi) {
    v = uint32_t(std::clamp(int(v) + step, int(lo), int(hi)));
}

void Tell(const char* format, double value) {
    char b[80];
    std::snprintf(b, sizeof b, format, value);
    app::PostNote(b);
}

bool Adjust(uintptr_t key) {
    app::Settings& s = app::Get();
    switch (key) {
        case VK_F1:
        case VK_F2:
            Tune(s.Separation(), key == VK_F1 ? -1 : 1, 0, 100);
            Tell("3D separation: %.1f%%", s.Separation() / 10.0);
            return true;
        case VK_F3:
        case VK_F4: {
            int step = std::max(1, int(s.stereo_convergence) / 15);  // finer close by
            Tune(s.stereo_convergence, key == VK_F3 ? -step : step, 1, 1000);
            Tell("3D convergence: %.0f", s.stereo_convergence);
            return true;
        }
        case VK_F5:
        case VK_F6:
            if (s.stereo_mode == stereo::kOpenXR && key == VK_F6) {  // VR: the world drawn wider (a test of the size the headset shows it at)
                static const float steps[] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f};
                static int at = 3;  // the run starts at CS_XR_ZOOM 4
                at = (at + 1) % 7;
                stereo::g_xr_zoom = steps[at];
                LOGR("xr: world size test %.2f", steps[at]);
                Tell("VR world zoom-out: %.2f", steps[at]);
                return true;
            }
            if (s.stereo_mode == stereo::kOpenXR && key == VK_F5) {  // VR: a test of the world layer's eye shift
                int v = stereo::g_xr_shift.load();
                v = v == 1 ? 0 : v == 0 ? -1 : v == -1 ? 2 : 1;
                stereo::g_xr_shift = v;
                LOGR("xr: eye test mode %d", v);
                Tell("VR eye shift test: %.0f", v);
                return true;
            }
            Tune(s.stereo_hud_depth, key == VK_F5 ? -5 : 5, 0, 100);
            Tell("3D HUD depth: %.0f%%", s.stereo_hud_depth);
            return true;
        case VK_F10:
            if (s.stereo_mode != stereo::kOpenXR) return false;
            {  // VR: the left-right trim of the world pictures, to the eyes' real distance
                static const float steps[] = {0.0f, 0.01f, 0.02f, 0.04f, -0.01f, -0.02f, -0.04f};
                static int at = 0;
                at = (at + 1) % 7;
                stereo::g_xr_trim = steps[at];
                LOGR("xr: eye trim %.2f", steps[at]);
                Tell("VR eye trim: %.0f", steps[at] * 100);
            }
            return true;
        case VK_F7:
            s.stereo_swap_eyes = !s.stereo_swap_eyes;
            app::PostNote(s.stereo_swap_eyes ? "3D eyes swapped" : "3D eyes as they should be");
            return true;
        case VK_HOME:
        case VK_END:
            if (s.stereo_mode != stereo::kOpenXR) return false;
            Tune(s.xr_camera_back, key == VK_HOME ? 2 : -2, 0, 100);  // VR: the chase camera further from the plane
            Tell("VR camera pulled back: %.0f units", s.xr_camera_back);
            return true;
        case VK_PRIOR:
        case VK_NEXT:
            if (s.stereo_mode != stereo::kOpenXR) return false;
            Tune(s.xr_hud_scale, key == VK_PRIOR ? 5 : -5, 30, 100);  // VR: how large the HUD is drawn
            Tell("VR HUD size: %.0f%%", s.xr_hud_scale);
            return true;
        case VK_F9:
            if (s.stereo_mode != stereo::kOpenXR) return false;
            stereo::g_xr_recenter = true;
            app::PostNote("VR screen recentred");
            return true;
        case VK_F8:
            ResetDepth();
            app::PostNote("3D depth, convergence and HUD reset to default");
            return true;
        default: return false;
    }
}
}  // namespace

bool Message(void*, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    if (msg != WM_KEYDOWN) return false;
    bool repeat = lp & (1 << 30);
    bool ctrl = GetKeyState(VK_CONTROL) & 0x8000;
    uint32_t mode = app::Get().stereo_mode;
    if (wp == VK_F11) {
        if (!repeat) {
            if (ctrl) SetMode(mode + 1 < stereo::kModes ? mode + 1 : uint32_t(stereo::kSideBySide));
            else if (mode != stereo::kOff) SetMode(stereo::kOff);
            else SetMode(g_last_mode && g_last_mode < stereo::kModes ? g_last_mode : uint32_t(stereo::kSideBySide));
            app::Save();
        }
    } else if (!ctrl || mode == stereo::kOff || (repeat && (wp == VK_F7 || wp == VK_F8)) || !Adjust(wp)) {
        return false;
    } else {
        app::Save();  // each step of a held key too: the last one is what stays
    }
    *result = 0;
    return true;
}
}  // namespace stereo_keys
