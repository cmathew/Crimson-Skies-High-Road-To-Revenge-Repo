// health_ammo_pickups = false: no health or ammo to pick up. Money, upgrade tokens and pilots stay: missions wait for
// tokens to be picked up, and none of the game's own missions waits for health or ammo.
//
// - Placed in a level, or made by a script: a Powerup (vtable 0x29A600; 0x2D0770 the network's copy of one) has its
//   PowerupType, an entry of ca/res/powerup.db such as "Health_50" or "Ammo_25", as a string at +0x1E8 (its loader is
//   0xA7560). Whether it is drawn (0x16D430), can be flown into (0xA7100) and is picked up (0xA8170) all ask the
//   vtable's +0xAC (0x169130, shared with other units, al = shown): it answers no for these, whatever a script's
//   show command or the respawn timer (0xA7F10) says. Its lights are effects of their own, started when it is shown
//   (0x172140) and drawn without asking, so it is also hidden the way a script hides one: 0x173090 (vtable +0xB0,
//   thiscall, one argument, 0 hides: clears bit 0 of +0x114 and stops the effects), once loaded (0xA7DF0, vtable
//   +0x34) and on its update if it is shown again. Asked to show one, 0x173090 hides it.
// - Dropped by what is shot down: 0xA8380 (thiscall, ret 0x10) rolls the drops of a powerupgroup.db entry into a list of
//   names, 32 bytes each from this+0x118, their count at +0x518, let go one by one on parachutes (0xA7B60). The names are
//   taken out of the list, so no parachute appears either. An empty list is normal: every drop is a chance.
#include "pickups.h"

#include <cstring>

#include "core/log.h"
#include "cpu/x86_ops.h"

namespace pickups {
bool g_health_ammo = true;
}  // namespace pickups

namespace {
bool Starts(const uint8_t* s, const char* t) {
    for (; *t; s++, t++)
        if ((*s | 0x20) != uint8_t(*t)) return false;
    return true;
}
// by name, not by the entry's Type: "Bomb" has the type Health too
bool HealthOrAmmo(const uint8_t* name) { return Starts(name, "health") || Starts(name, "ammo"); }

// a pickup in the level that is to stay away
bool LeftOut(const uint8_t* base, uint32_t self) {
    if (pickups::g_health_ammo || !self) return false;
    uint32_t vtable;
    std::memcpy(&vtable, base + self, 4);
    return (vtable == 0x29A600 || vtable == 0x2D0770) && HealthOrAmmo(base + self + 0x1E8);
}
}  // namespace

X86_EXTERN_FUNC(__imp__sub_00173090);
X86_FUNC(sub_00173090) {
    uint8_t* show = base + ctx.esp + 4;  // the argument, a byte
    if (*show && LeftOut(base, ctx.ecx)) *show = 0;
    __imp__sub_00173090(ctx, base);
}

namespace {
void Hide(X86Context& ctx, uint8_t* base, uint32_t self) {
    if (!LeftOut(base, self) || !(base[self + 0x114] & 1)) return;
    const uint32_t stack[2] = {0, 0};  // a return address nobody reads, the argument
    ctx.esp -= 8;
    std::memcpy(base + ctx.esp, stack, 8);
    ctx.ecx = self;
    __imp__sub_00173090(ctx, base);  // takes both off the stack
    static uint32_t hidden = 0;
    if (hidden++ < 20) LOGR("pickups: %.31s hidden", reinterpret_cast<const char*>(base + self + 0x1E8));
}
}  // namespace

X86_EXTERN_FUNC(__imp__sub_000A7DF0);
X86_FUNC(sub_000A7DF0) {
    uint32_t self = ctx.ecx;
    __imp__sub_000A7DF0(ctx, base);
    Hide(ctx, base, self);
}

X86_EXTERN_FUNC(__imp__sub_000A7F10);
X86_FUNC(sub_000A7F10) {
    uint32_t self = ctx.ecx;
    Hide(ctx, base, self);
    ctx.ecx = self;
    __imp__sub_000A7F10(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_00169130);
X86_FUNC(sub_00169130) {
    uint32_t self = ctx.ecx;
    __imp__sub_00169130(ctx, base);
    if (LeftOut(base, self)) ctx.eax &= ~0xFFu;
}

X86_EXTERN_FUNC(__imp__sub_000A8380);
X86_FUNC(sub_000A8380) {
    uint32_t self = ctx.ecx;
    __imp__sub_000A8380(ctx, base);
    if (pickups::g_health_ammo || !self) return;
    uint32_t count, kept = 0;
    std::memcpy(&count, base + self + 0x518, 4);
    if (count > 32) return;
    uint8_t* names = base + self + 0x118;
    for (uint32_t i = 0; i < count; i++) {
        if (HealthOrAmmo(names + i * 32)) continue;
        if (kept != i) std::memcpy(names + kept * 32, names + i * 32, 32);
        kept++;
    }
    if (kept != count) LOGR("pickups: %u of %u drops left out", count - kept, count);
    std::memcpy(base + self + 0x518, &kept, 4);
}
