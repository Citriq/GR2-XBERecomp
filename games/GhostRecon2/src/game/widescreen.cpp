// Widescreen: the 3D view widens instead of stretching. With Aspect 16:9 the runtime shows the frame 16:9
// (app::Widescreen) and the camera keeps its vertical view and takes in 4/3 more across.
#include <cmath>
#include <algorithm>
#include <mutex>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"

namespace {

// the HUD's cameras, by their set up (logged below): kept 4:3 and placed with the 2D by the runtime
//   text: 45 degrees, near 1, far 1000, at the origin looking down +x (the letters of menus and the HUD at x = 1);
//         its draws are told apart by their matrix (game_info.cpp CanvasProgram)
//   (the weapon pictures in the ammo panel and the weapon selector are drawn flat into boxes of the frame: the
//   runtime places them by their box, gpu/screen2d.cpp SubViewport)
bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

constexpr uint32_t kFromPlayerView = 0x00053B45;  // the caller that sets up the player's view camera each frame

}  // namespace

float g_view_fov = 0;  // the player's view angle (radians) as the game set it; 0 before the first
uint32_t g_view_setups = 0;  // the player's view camera set ups so far: none for a while, a front end menu (menus.cpp)

// The camera's matrix update (thiscall, this = camera; 0x360E0). A perspective camera ([+4] == 0) builds its
// projection from its horizontal FOV (+0x38, radians), aspect (+0x3C, width / height), near (+0x54) and far (+0x58):
// half width = near * tan(fov / 2), half height = that / aspect, then an off centre frustum (0x44609E) into +0xAC,
// the view times projection into +0xEC. The frustum's extents (+0x44..+0x50) are kept for culling, so changing the
// view here changes what is drawn too. Only the world's 4:3 cameras are changed; square ones (shadows, render to
// texture) and the HUD's keep theirs. FOV and aspect are put back after, so nothing compounds frame to frame.
//   Field of View (the overlay, app::FovScale against GameInfo::fov 90): the world camera's tan(fov / 2) scaled, its
//   aim and scope zooms with it in proportion.
//   16:9: the same height of view, 4/3 as much across.
//   Ambient occlusion: armed with the world camera's projection (+0xAC, row vectors) as it is made; the cameras are
//   all set up before the frame's draws, and the runtime runs AO by draw order (d3d8.cpp BeforeDraw).
X86_EXTERN_FUNC(__imp__sub_000360E0);
X86_FUNC(sub_000360E0) {
    uint32_t cam = ctx.ecx;
    if (X86_MEM32(ctx.esp) == kFromPlayerView) g_view_setups++;
    constexpr float kWiden = 4.0f / 3.0f;  // 16:9 over 4:3
    bool world = false, wide = app::Widescreen();
    float fov = 0, aspect = 0;
    if (X86_MEM32(cam + 0x04) == 0) {
        fov = X86_MEMF32(cam + 0x38);
        aspect = X86_MEMF32(cam + 0x3C);
        float near_plane = X86_MEMF32(cam + 0x54), far_plane = X86_MEMF32(cam + 0x58);
        bool four_three = std::fabs(aspect - 4.0f / 3.0f) < 0.02f;
        bool text = Near(near_plane, 1.0f);
        world = four_three && !text && fov > 0.01f && fov < 3.0f;
        // each kind of camera once, with its caller
        static int told = 0;
        static uint32_t seen[16][2];
        uint32_t from = X86_MEM32(ctx.esp), key = uint32_t(std::lround(fov * 1000)) ^ (uint32_t(std::lround(near_plane * 1000)) << 12);
        bool known = false;
        for (int i = 0; i < told; i++) known |= seen[i][0] == from && seen[i][1] == key;
        if (!known && told < 16) {
            seen[told][0] = from;
            seen[told][1] = key;
            told++;
            LOGR("gr2: camera %08X from %08X fov %.3f aspect %.3f near %.3f far %.1f: %s", cam, from, fov, aspect,
                 near_plane, far_plane, world ? "world" : text ? "text" : "kept");
        }
    }
    if (world) {
        // the player's view (0x53B45's camera): its angle as the game set it, scopes and sights included, for the
        // mouse's zoom sensitivity (mouse_look.cpp)
        if (X86_MEM32(ctx.esp) == kFromPlayerView) g_view_fov = fov;
        float t = std::tan(fov * 0.5f) * app::FovScale() * (wide ? kWiden : 1.0f);
        X86_MEMF32(cam + 0x38) = 2.0f * std::atan(t);
        X86_MEMF32(cam + 0x3C) = aspect * (wide ? kWiden : 1.0f);
    }
    __imp__sub_000360E0(ctx, base);
    if (world) {
        X86_MEMF32(cam + 0x38) = fov;
        X86_MEMF32(cam + 0x3C) = aspect;
        if (uint32_t ao = app::Get().ambient_occlusion) {
            float m[16];
            for (uint32_t i = 0; i < 16; i++) m[i] = X86_MEMF32(cam + 0xAC + i * 4);
            d3d::ArmOcclusion(m, ao == 2);
            static bool told = false;
            if (!told) {
                told = true;
                LOGR("gr2: AO armed with projection %g %g %g %g / %g %g %g %g", m[0], m[5], m[10], m[11], m[14], m[15],
                     m[8], m[9]);
            }
        }
    }
}

// GameInfo::canvas_tag: the markers over the world, drawn from the HUD's button atlas (256x256 0c7947fb12cc4f4b), are
// placed by the game through the widened camera, so their place is already right across 16:9: the runtime keeps it
// and narrows only their shape (screen2d Canvas::Tag). Anchored like the rest of the HUD, they slid sideways as the
// view turned (user, 2026-11-21). Their cells in atlas pixels, found by logging every atlas piece drawn in play:
//   the objective marker u 135..159, v 229..253; the teammates' marker u 49..69, v 131..151 (a soft triangle, turned
//   and tinted light blue); a texel or two around each. (Other pieces: the ammo panel, u 0..256 v 0..240, one draw.)
bool WorldTag(uint64_t texture, const float* uv, const float* box) {
    (void)box;
    constexpr uint64_t kAtlas = 0x0c7947fb12cc4f4bull;
    if (texture != kAtlas || uv[2] <= uv[0]) return false;
    float u0 = uv[0] * 256, v0 = uv[1] * 256, u1 = uv[2] * 256, v1 = uv[3] * 256;
    struct Cell {
        float u0, v0, u1, v1;
    };
    static const Cell kMarkers[] = {{133, 227, 161, 256}, {47, 129, 71, 153}};
    bool marker = false;
    for (const Cell& c : kMarkers) marker |= u0 >= c.u0 && v0 >= c.v0 && u1 <= c.u1 && v1 <= c.v1;
    return marker;
}
