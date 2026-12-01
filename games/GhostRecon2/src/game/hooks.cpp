// Hooks for default.xbe. A strong definition replaces the recompiled function at that address, for example:
//
// #include "xdk/hle.h"
//
// X86_EXTERN_FUNC(__imp__sub_00012345);
// X86_FUNC(sub_00012345) {
//     __imp__sub_00012345(ctx, base);  // the original
// }


#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

// the game's fatal error (level, printf format, args): shows the "A problem has occurred. Please restart your Xbox"
// image (from an XBE section) forever; log its message so the cause is in run_log.txt
X86_EXTERN_FUNC(__imp__sub_0007C7C0);
X86_FUNC(sub_0007C7C0) {
    uint32_t level = kernel::R32(ctx.esp + 4), fmt = kernel::R32(ctx.esp + 8), arg = kernel::R32(ctx.esp + 12);
    LOGE("game fatal error %u: \"%s\", first argument %08X \"%.200s\"", level, reinterpret_cast<const char*>(base + fmt), arg,
         arg >= 0x10000 && arg < 0x84000000 ? reinterpret_cast<const char*>(base + arg) : "");
    kernel::LogGuestStack(ctx, 256);
    __imp__sub_0007C7C0(ctx, base);
}

// XOnlineGetUsers(XONLINE_USER users[8], DWORD* count), stdcall, ret 8: the accounts stored on the console.
// The runtime's XOnlineStartup is a stub, so the library's own code (a thunk on the null XOnline object at
// [0x5D65A0]) returns XONLINE_E_NOT_INITIALIZED (0x80150005); UIX's create (0x13E627, from IkeUIMgr at 0x7A836)
// fails with it and the game then uses the null UIX object (crash in 0x13DEF8). A console without accounts answers
// with none. Same fix as AARoaS (its 0x3F2E56).
X86_FUNC(sub_004830F6) {
    uint32_t users = kernel::R32(ctx.esp + 4), count = kernel::R32(ctx.esp + 8);
    for (uint32_t i = 0; users && i < 0x700; i += 4) kernel::W32(users + i, 0);
    if (count) kernel::W32(count, 0);
    LOG_FIRST(1, "gr2: XOnlineGetUsers, no accounts");
    ctx.eax = 0;
    ctx.esp += 4 + 8;
}

void MouseLookFrame();  // mouse_look.cpp
void CameraFrame(X86Context& ctx);  // camera_view.cpp
void MenusFrame();  // menus.cpp

// The game's frame limiter (0x7E110, once a frame from 0x7EDB0): it times the frame with QueryPerformanceCounter
// (0x139AE0) and Sleeps (0x21B21) for what is left of the "frametimecap" setting (a float in ms at 0x57BF1C,
// registered by 0x4148B0), which holds it at 30 FPS. The cap is set to 0 before it runs: no sleep, the runtime's
// Max Frame Rate (the monitor's refresh rate by default) paces the frames instead.
X86_EXTERN_FUNC(__imp__sub_0007E110);
X86_FUNC(sub_0007E110) {
    constexpr uint32_t kFrameTimeCap = 0x57BF1C;
    if (kernel::R32(kFrameTimeCap)) {
        float was;
        uint32_t bits = kernel::R32(kFrameTimeCap);
        std::memcpy(&was, &bits, 4);
        LOG_FIRST(1, "gr2: frame time cap %.2f ms lifted", was);
        kernel::W32(kFrameTimeCap, 0);
    }
    // Toggle HUD (game_info.cpp key action 0, H): the overlay's Hide HUD switched and saved, on the press
    static bool hud_was = false;
    bool hud_now = input::ActionHeld(0);
    if (hud_now && !hud_was) {
        app::Get().hide_hud = !app::Get().hide_hud;
        app::Save();
        LOGR("gr2: Hide HUD %s", app::Get().hide_hud ? "on" : "off");
    }
    hud_was = hud_now;
    // Level of Detail (game_info.cpp value 2): the game's tuning value modelProjSizeScale (registered by name like
    // frametimecap, 1 by default), set each frame. A smaller scale keeps detail farther out: 4 made it nearer (user,
    // 2026-11-21), so the slider's multiple is its inverse.
    // (grassdistalpha, 10, is not the grass's reach: only near grass cells within it get the second alpha pass,
    // 0x26CC4F. The reach is the grass object's [+0x218] * [+0x21C], 0x26CBBB; not changed yet)
    constexpr uint32_t kModelProjSizeScale = 0x57B24C;
    float scale = 1.0f / std::max(app::Value(2), 1.0f);
    uint32_t bits;
    std::memcpy(&bits, &scale, 4);
    if (kernel::R32(kModelProjSizeScale) != bits) kernel::W32(kModelProjSizeScale, bits);
    // Grass AO Distance (value 4): grassdistalpha (10 m) is where grass cells stop getting the solid, depth writing
    // pass (0x26CC4F); past it the grass is only blended, no depth, so AO stopped a few metres out (user, 2026-11-21)
    constexpr uint32_t kGrassDistAlpha = 0x5AE470;
    float near_grass = 10.0f * std::max(app::Value(4), 1.0f);
    std::memcpy(&bits, &near_grass, 4);
    if (kernel::R32(kGrassDistAlpha) != bits) kernel::W32(kGrassDistAlpha, bits);
    MouseLookFrame();  // mouse_look.cpp: the mouse's movement for the camera
    CameraFrame(ctx);  // camera_view.cpp: first / third person and shoulder keys
    MenusFrame();  // menus.cpp: a game menu has the keyboard and mouse
    {  // a mission's world set up or let go ([0x5DA460], the world), a mark in the log: the F7 sound check's 30 s
       // summaries then read as a timeline across mission loads (sound wrong on a later load; user, 2026-11-28)
        static uint32_t world_was = 0;
        static int loads = 0;
        uint32_t world = kernel::R32(0x5DA460);
        if (world != world_was) {
            if (world) LOGR("gr2: ===== mission world %d set up (%08X) =====", ++loads, world);
            else LOGR("gr2: ===== mission world let go =====");
            world_was = world;
        }
    }
    __imp__sub_0007E110(ctx, base);
}
