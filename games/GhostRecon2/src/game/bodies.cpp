// Persistent Bodies (Settings::persistent_bodies, the overlay's Off / 32 / 64 / 128 / All): how many dead soldiers stay.
//
// The game's rule, in the soldier's update (0x218F80, from [actor]+0xE0 = 0x219260; 0x2190E9..0x2191AC): a dead
// soldier counts the time since death at actor+0x4F0. Once it reaches [0x52AF38] (10 s), 3 s out of view
// ([0x5129A0]; actor+0x4F4 the time unseen, the view test [interface]+0x38 -> +0x38) hide the body; at [0x52AF34]
// (60 s; 10 s for some, actor+0x477) it is hidden even in view. Hiding is [actor+0x28]'s [+0x54](1), called every
// frame from then on. The two limits are read only there, so with the setting on they are put out of reach and the
// bodies past the count are hidden here instead, the oldest first and only when out of view, by the same call.
// Found by measurement (2026-11-27): bodies stay in the actor list; their death timer rose by the time between two
// F7 snapshots, and the rule reads it.
//
// The world's update 0x1C6010 (ecx = world + 4) walks the actors: [world+0x164], next [actor+0xC4], to world+0x1C4;
// on the interface at actor+0x1C [+0x50] human, [+0x40] dead (0x1F69D0: actor+0x284, the time of death, != FLT_MAX).
// Not covered: on missions whose enemies respawn (the first solo mission) the game reuses a dead soldier's object for
// the next enemy every 10 s, and the body goes with it (log: the same three objects died again and again).
#include <algorithm>
#include <cstring>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"


namespace {

constexpr uint32_t kLimitInView = 0x52AF34;  // float, 60 s: hidden even in view
constexpr uint32_t kLimitUnseen = 0x52AF38;  // float, 10 s: hidden once 3 s out of view

uint32_t VCall(X86Context& ctx, uint32_t obj, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
    uint32_t fn = kernel::R32(kernel::R32(obj) + slot);
    uint32_t ecx = ctx.ecx;
    ctx.ecx = obj;
    uint32_t r = kernel::CallGuest(ctx, fn, args);
    ctx.ecx = ecx;
    return r;
}

void SetFloat(uint32_t at, float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    if (kernel::R32(at) != bits) kernel::W32(at, bits);
}

float Float(uint32_t at) {
    uint32_t bits = kernel::R32(at);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

void Bodies(X86Context& ctx, uint32_t world) {
    uint32_t keep = app::Get().persistent_bodies;
    static uint32_t told = ~0u;
    if (keep != told) {
        told = keep;
        LOGR("gr2: persistent bodies %s", !keep ? "off (the game's own)" : keep == app::kBodiesAll ? "all" : "kept");
        if (keep && keep != app::kBodiesAll) LOGR("gr2: persistent bodies: %u kept", keep);
    }
    if (!keep) {
        SetFloat(kLimitInView, 60.0f);
        SetFloat(kLimitUnseen, 10.0f);
        return;
    }
    SetFloat(kLimitInView, 1e30f);
    SetFloat(kLimitUnseen, 1e30f);
    if (keep == app::kBodiesAll) return;
    struct Body {
        uint32_t actor;
        float age;
    };
    static std::vector<Body> dead;
    dead.clear();
    uint32_t end = world + 0x1C4, n = 0;
    for (uint32_t a = kernel::R32(world + 0x164); a && a != end && n < 4096; a = kernel::R32(a + 0xC4), n++) {
        uint32_t i = a + 0x1C;
        // a respawning team's waiting soldiers count as dead with time of death 0 (respawn_bodies.cpp): not bodies
        if ((VCall(ctx, i, 0x50) & 0xFF) && (VCall(ctx, i, 0x40) & 0xFF) && kernel::R32(a + 0x284))
            dead.push_back({a, Float(a + 0x4F0)});
    }
    if (dead.size() <= keep) return;
    std::sort(dead.begin(), dead.end(), [](const Body& x, const Body& y) { return x.age > y.age; });
    for (size_t k = 0; k < dead.size() - keep; k++) {
        uint32_t a = dead[k].actor, i = a + 0x1C;
        uint32_t view = VCall(ctx, i, 0x38);
        if (view && (VCall(ctx, view, 0x38) & 0xFF)) continue;  // in view: hidden once it is not, like the game's
        uint32_t model = kernel::R32(a + 0x28);
        if (model) VCall(ctx, model, 0x54, {1});
    }
}

}  // namespace

X86_EXTERN_FUNC(__imp__sub_001C6010);
X86_FUNC(sub_001C6010) {
    uint32_t world = ctx.ecx;
    __imp__sub_001C6010(ctx, base);
    X86Context saved = ctx;
    Bodies(ctx, world);
    ctx = saved;
}
