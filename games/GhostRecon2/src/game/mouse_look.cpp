// Raw mouse look. Every soldier has a controller (vtable 0x52A3F8) with its camera state record at controller + 0x218:
// turn at +0x238 (radians, wrapped by 0x1EE3E0), tilt at +0x23C. The player's look input runs in the controller's
// input step (0x219260), which takes the stick's turn and tilt for the frame (+0x3CC / +0x3D4, filled by the input
// code, scaled by aim assist in 0x216180) and applies them:
//   0x1F4C80 (thiscall, called at 0x219325): turn input (speed, acceleration, dt) added to +0x238, wrapped, the
//            orientation rebuilt (0x212F40)
//   0x1F1C20 (called at 0x21934D): tilt input added to +0x23C, clamped to the look limits, the orientation rebuilt
// then the inputs are cleared. The mouse's movement is added to +0x238 / +0x23C just before each runs, so the game
// wraps, clamps and rebuilds them its own way: no stick emulation, no acceleration, no top speed.
// Only the player's controller: the game's own test (vtable + 0x90, 0x1F6B30) is bit 2 of controller + 0x67C (and
// the controller being on this machine, 0x1E2520). Found 2026-11-20: a write watch on the player's turn named 0x1F4C80
// from 0x219260 (findcam.cpp and an F12 test here, both since moved to _to_delete).
#include <cmath>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kFromTurnInput = 0x0021932A;  // return address of 0x219260's call to 0x1F4C80
constexpr uint32_t kFromTiltInput = 0x00219352;  // ... and to 0x1F1C20
constexpr uint32_t kInputLocked = 0x005DAB2C;    // byte: set, the player's look input is ignored (both functions)
constexpr float kRadiansPerCount = 0.0008f;      // at the overlay's sensitivity 1
float g_mx = 0, g_my = 0;                        // mouse counts not yet given to the camera

bool Player(uint32_t controller) { return (kernel::R32(controller + 0x67C) & 2) != 0; }

}  // namespace

extern float g_view_fov;  // widescreen.cpp: the player's view angle as the game set it

// zoom sensitivity (as AARoaS): the mouse turns slower by the view's angle against the game's own 90 degrees, so a
// scope's picture moves about as fast on screen as without it. The game's angle, before the Field of View slider.
static float ZoomScale() {
    float base = app::kGame.fov * 3.14159265f / 180.0f;
    float z = g_view_fov > 0.01f && g_view_fov < 3.0f ? g_view_fov / base : 1.0f;
    z = z > 1.0f ? 1.0f : z;  // wider than the game's own view: no faster
    static float told = 1.0f;
    if (std::fabs(z - told) > 0.05f) {
        told = z;
        LOGR("gr2: mouse look zoom %.3f (view %.3f rad)", z, g_view_fov);
    }
    return z;
}

// once a frame (hooks.cpp, the frame limiter): the mouse's movement taken, while the game has it (in play)
void MouseLookFrame() {
    float dx, dy;
    if (input::TakeMouse(dx, dy)) {
        g_mx += dx;
        g_my += dy;
    } else {
        g_mx = g_my = 0;  // a menu or the overlay has the mouse: nothing kept for later
    }
}

// the turn
X86_EXTERN_FUNC(__imp__sub_001F4C80);
X86_FUNC(sub_001F4C80) {
    uint32_t c = ctx.ecx;
    if (X86_MEM32(ctx.esp) == kFromTurnInput && Player(c) && g_mx != 0) {
        if (!X86_MEM8(kInputLocked)) {
            const app::Settings& s = app::Get();
            // right turns the turn angle down (as the stick does)
            float turn = -g_mx * kRadiansPerCount * ZoomScale() * s.mouse_x * (s.invert_mouse_x ? -1.0f : 1.0f);
            X86_MEMF32(c + 0x238) = X86_MEMF32(c + 0x238) + turn;
            static bool told = false;
            if (!told) {
                told = true;
                LOGR("gr2: mouse look on the player's controller %08X", c);
            }
        }
        g_mx = 0;
    }
    __imp__sub_001F4C80(ctx, base);
}

// the tilt
X86_EXTERN_FUNC(__imp__sub_001F1C20);
X86_FUNC(sub_001F1C20) {
    uint32_t c = ctx.ecx;
    if (X86_MEM32(ctx.esp) == kFromTiltInput && Player(c) && g_my != 0) {
        if (!X86_MEM8(kInputLocked)) {
            const app::Settings& s = app::Get();
            // the tilt follows the mouse's y (down looks down: tested)
            float tilt = g_my * kRadiansPerCount * ZoomScale() * s.mouse_y * app::kGame.mouse_y_ratio * (s.invert_mouse_y ? -1.0f : 1.0f);
            X86_MEMF32(c + 0x23C) = X86_MEMF32(c + 0x23C) + tilt;
        }
        g_my = 0;
    }
    __imp__sub_001F1C20(ctx, base);
}
