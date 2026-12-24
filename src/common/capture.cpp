// The capture camera (F4): the view let go of where it is, flown freely, with no HUD, while the world keeps moving.
//
// Each frame the engine (0x467B0) runs every component's world pass (vtable +0x20, through 0x12F950) and then every
// component's 2D pass (vtable +0x24, through 0x12F980): the HUD, the reticle, the unit brackets, prompts and menus.
// - The camera: a player's world pass starts in 0x1263D0 (thiscall, one argument), whose view object is at this+0xAB4:
//   the eye at +0x04, the point looked at +0x10, up +0x1C (three floats each) and the field of view at +0x44. The
//   plane's update writes them anew every frame. They are replaced there, before anything is drawn, so the culling, the
//   distance fades and the picture all go by the free camera. 0x2D410 (max_detail.cpp), which turns a view into the
//   matrices, puts them in place again for a view set up later in the frame.
// - The HUD: the whole 2D pass is left out.
// - The controls: the pads the game polls read as let go. START or BACK ends the capture and reaches the game, because
//   the pause menu is part of the 2D pass.
// When no player's view has been drawn for a moment (the mission ended), the capture ends on its own.
#include "capture.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

#include "app/app.h"
#include "capture_view.h"
#include "core/input.h"
#include "core/log.h"
#include "cpu/x86_ops.h"

namespace {
int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

std::atomic<bool> g_on{false};
std::atomic<int64_t> g_drawn_ms{-1000000};  // a player's view was last drawn
bool InFlight() { return NowMs() - g_drawn_ms.load() < 500; }

// the camera's controls, each port's as last polled (the game's input code writes, its render code reads)
struct Controls {
    float move_x = 0, move_y = 0, look_x = 0, look_y = 0, rise = 0, roll = 0, zoom = 0;
    bool fast = false, slow = false, reset = false;
};
std::mutex g_lock;
Controls g_controls[4];

using Vec = float[3];
void Cross(const Vec a, const Vec b, Vec o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
float Length(const Vec v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// the camera: a position, heading, pitch and roll (radians) and field of view. Only the game's thread touches it
constexpr float kPi = 3.14159265f;
uint32_t g_view = 0;  // the view object held, 0 until the first one drawn after F4
float g_eye[3], g_yaw, g_pitch, g_roll, g_fov, g_fov_start;
uint8_t g_game[36], g_ours[36];  // the view's three vectors as the game left them, and as last written here
std::chrono::steady_clock::time_point g_last;

void Axes(Vec forward, Vec right, Vec up) {
    float cp = std::cos(g_pitch), sp = std::sin(g_pitch), cy = std::cos(g_yaw), sy = std::sin(g_yaw);
    forward[0] = sy * cp, forward[1] = sp, forward[2] = cy * cp;
    // left-handed, y up: right is up x forward
    const Vec r = {cy, 0, -sy};
    Vec u;
    Cross(forward, r, u);
    float c = std::cos(g_roll), s = std::sin(g_roll);
    for (int i = 0; i < 3; i++) {
        right[i] = r[i] * c - u[i] * s;
        up[i] = u[i] * c + r[i] * s;
    }
}

// the game's own camera as it was at that moment
bool Take(const uint8_t* base, uint32_t view) {
    float at[3], up[3];
    std::memcpy(g_game, base + view + 0x04, sizeof g_game);
    std::memcpy(g_eye, base + view + 0x04, 12);
    std::memcpy(at, base + view + 0x10, 12);
    std::memcpy(up, base + view + 0x1C, 12);
    std::memcpy(&g_fov, base + view + 0x44, 4);
    Vec f = {at[0] - g_eye[0], at[1] - g_eye[1], at[2] - g_eye[2]};
    float n = Length(f);
    if (!(n > 1e-4f) || !std::isfinite(n) || !(g_fov > 0.01f && g_fov < 3.0f)) return false;
    for (float& v : f) v /= n;
    g_pitch = std::asin(std::clamp(f[1], -1.0f, 1.0f));
    g_yaw = std::atan2(f[0], f[2]);
    g_roll = 0;
    Vec fw, right, level;
    Axes(fw, right, level);
    float x = up[0] * right[0] + up[1] * right[1] + up[2] * right[2];
    float y = up[0] * level[0] + up[1] * level[1] + up[2] * level[2];
    if (std::isfinite(x) && std::isfinite(y) && (x != 0 || y != 0)) g_roll = std::atan2(x, y);
    g_fov_start = g_fov;
    g_last = std::chrono::steady_clock::now();
    LOGR("capture: camera at %.1f %.1f %.1f, heading %.1f, pitch %.1f, roll %.1f degrees, fov %.3f", g_eye[0], g_eye[1],
         g_eye[2], g_yaw * 180 / kPi, g_pitch * 180 / kPi, g_roll * 180 / kPi, g_fov);
    return true;
}

// one frame of flight, in real time
void Move() {
    auto now = std::chrono::steady_clock::now();
    float dt = std::min(std::chrono::duration<float>(now - g_last).count(), 0.1f);
    g_last = now;
    Controls c;
    {
        std::lock_guard lock(g_lock);
        for (const Controls& p : g_controls) {
            c.move_x += p.move_x, c.move_y += p.move_y, c.look_x += p.look_x, c.look_y += p.look_y;
            c.rise += p.rise, c.roll += p.roll, c.zoom += p.zoom;
            c.fast |= p.fast, c.slow |= p.slow, c.reset |= p.reset;
        }
    }
    float turn = 1.6f * dt * (g_fov / g_fov_start);  // slower when zoomed in
    g_yaw = std::remainder(g_yaw + c.look_x * turn, 2 * kPi);
    g_pitch = std::clamp(g_pitch + c.look_y * turn, -1.55f, 1.55f);
    g_roll = std::remainder(g_roll + c.roll * 0.8f * dt, 2 * kPi);
    g_fov = std::clamp(g_fov * std::exp(-c.zoom * 0.8f * dt), 0.1f, 2.4f);
    if (c.reset) g_roll = 0, g_fov = g_fov_start;
    Vec forward, right, up;
    Axes(forward, right, up);
    float go = 60.0f * dt * (c.fast ? 5.0f : c.slow ? 0.2f : 1.0f);  // game units
    for (int i = 0; i < 3; i++) g_eye[i] += (forward[i] * c.move_y + right[i] * c.move_x) * go;
    g_eye[1] += c.rise * go;
}

void Write(uint8_t* base, uint32_t view) {
    Vec forward, right, up;
    Axes(forward, right, up);
    float at[3];
    for (int i = 0; i < 3; i++) at[i] = g_eye[i] + forward[i] * 10.0f;
    std::memcpy(base + view + 0x04, g_eye, 12);
    std::memcpy(base + view + 0x10, at, 12);
    std::memcpy(base + view + 0x1C, up, 12);
    std::memcpy(base + view + 0x44, &g_fov, 4);
    std::memcpy(g_ours, base + view + 0x04, sizeof g_ours);
}

// the capture over: what the game has not written since goes back to what it was
void GiveBack(uint8_t* base, uint32_t view) {
    if (!std::memcmp(base + view + 0x04, g_ours, sizeof g_ours)) std::memcpy(base + view + 0x04, g_game, sizeof g_game);
    if (!std::memcmp(base + view + 0x44, &g_fov, 4)) std::memcpy(base + view + 0x44, &g_fov_start, 4);
}

void Set(bool on, const char* why) {
    if (g_on.exchange(on) == on) return;
    LOGR("capture: %s (%s)", on ? "on" : "off", why);
}
}  // namespace

namespace capture {
bool Active() { return g_on; }

void Hold(uint8_t* base, uint32_t view) {
    if (g_on && view && view == g_view) Write(base, view);
}

bool Message(void*, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
#ifdef _WIN32
    if (msg != WM_KEYDOWN || wp != VK_F4 || (GetKeyState(VK_CONTROL) & 0x8000)) return false;  // Ctrl+F4: 3D convergence
    *result = 0;
    if (lp & (1 << 30)) return true;  // the key's auto-repeat
    if (g_on) {
        Set(false, "F4");
    } else if (InFlight()) {
        Set(true, "F4");
    } else {
        app::PostNote("The capture camera works while flying");
    }
    return true;
#else
    (void)msg, (void)wp, (void)lp, (void)result;
    return false;
#endif
}

void Pad(int port, input::Pad& pad) {
    if (port < 0 || port > 3) return;
    if (!g_on) return;
    constexpr uint16_t kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kStartBack = 0x10 | 0x20;
    if (!InFlight()) {
        Set(false, "no view drawn");
        return;
    }
    if (pad.buttons & kStartBack) {
        Set(false, "START or BACK");
        return;
    }
    auto axis = [](int16_t v) {  // a dead zone, then finer near the middle
        float f = float(v) / 32767.0f, a = std::fabs(f);
        if (a < 0.2f) return 0.0f;
        a = std::min((a - 0.2f) / 0.8f, 1.0f);
        return std::copysign(a * a, f);
    };
    // A B X Y black white LT RT
    Controls c;
    c.move_x = axis(pad.lx), c.move_y = axis(pad.ly);
    c.look_x = axis(pad.rx), c.look_y = axis(pad.ry);
    c.rise = (float(pad.analog[7]) - float(pad.analog[6])) / 255.0f;
    c.fast = pad.analog[3] > 60, c.slow = pad.analog[1] > 60, c.reset = pad.analog[2] > 60;
    c.zoom = float(!!(pad.buttons & kUp)) - float(!!(pad.buttons & kDown));
    c.roll = float(!!(pad.buttons & kRight)) - float(!!(pad.buttons & kLeft));
    {
        std::lock_guard lock(g_lock);
        g_controls[port] = c;
    }
    bool connected = pad.connected;
    pad = {};
    pad.connected = connected;
}
}  // namespace capture

// a player's world pass
X86_EXTERN_FUNC(__imp__sub_001263D0);
X86_FUNC(sub_001263D0) {
    uint32_t view = 0;
    if (ctx.ecx) std::memcpy(&view, base + ctx.ecx + 0xAB4, 4);
    if (view) g_drawn_ms = NowMs();
    if (!g_on) {
        if (g_view && view == g_view) GiveBack(base, view);
        g_view = 0;
    } else if (view) {
        if (!g_view) {
            {
                std::lock_guard lock(g_lock);
                for (Controls& c : g_controls) c = {};
            }
            if (Take(base, view)) g_view = view;  // split screen: the first player's
            else Set(false, "the view could not be read");
        } else if (view == g_view) {
            Move();
        }
        capture::Hold(base, view);
    }
    __imp__sub_001263D0(ctx, base);
}

// every component's 2D pass: thiscall, one argument, ret 0x04
X86_EXTERN_FUNC(__imp__sub_0012F980);
X86_FUNC(sub_0012F980) {
    if (g_on && g_view && InFlight()) {
        ctx.esp += 8;
        return;
    }
    __imp__sub_0012F980(ctx, base);
}
