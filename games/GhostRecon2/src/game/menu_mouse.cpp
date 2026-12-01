// The game menus with the mouse: what a click does where, and icons for the mouse's ways. GR2's front end menus share
// a layout (the menus are 4:3, as high as the window; places in window heights, x from the middle, from 2000 x 1125
// shots of the main and Single Player menus):
//   the list turns through the middle, its highlighted item there (y 0.538, x +0.08, +-0.33 by +-0.05): a click on it
//   is A; up / down arrows above and below (x +0.086, y 0.338 / 0.751): a click is the D-pad that way
//   the prompt bar (y 0.876): ENTER / Accept (x -0.09 .. +0.09) a click is A, ESC / Back (x -0.30 .. -0.16) a click
//   is B. Clicks elsewhere do nothing (right click is B anywhere, core/keyboard.cpp); the name wheel takes clicks
//   anywhere (name_entry.cpp)
// Drawn on the overlay while the keyboard and mouse are used: beside each arrow an arrow key and the mouse wheel, and
// right of Accept a left click (A) and, where there is a Back, a right click (B); lit under the cursor. The list menus
// are known by the green bar behind the highlighted item (256x128 4ac2c96fc89f0f0d), the main menu (no Back) by its
// logo strip (512x128 2d40ac1bd675ccdd), both from a texture dump.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>
#include <cmath>

#include <imgui.h>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/texturedumper.h"

namespace {

constexpr uint64_t kListBar = 0x4ac2c96fc89f0f0dull;
constexpr uint64_t kMainMenuLogo = 0x2d40ac1bd675ccddull;
// the title screen: its picture (1024x512 48d779863b944210, the soldiers and the logo; a texture dump), or the logo
// alone (512x512 3806a227e2dab436)
constexpr uint64_t kTitlePicture = 0x48d779863b944210ull, kTitleLogo = 0x3806a227e2dab436ull;
constexpr uint32_t kStepMs = 90;  // a button held for a click

struct Box {
    float x0, x1, y0, y1;  // x from the middle, y from the top, in window heights
    bool In(float x, float y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};
constexpr float kArrowX = 0.086f, kUpY = 0.338f, kDownY = 0.751f;
constexpr Box kUp = {kArrowX - 0.10f, kArrowX + 0.10f, kUpY - 0.05f, kUpY + 0.05f};
constexpr Box kDown = {kArrowX - 0.10f, kArrowX + 0.10f, kDownY - 0.05f, kDownY + 0.05f};
constexpr Box kItem = {0.08f - 0.33f, 0.08f + 0.33f, 0.538f - 0.05f, 0.538f + 0.05f};
constexpr float kBarY = 0.876f;
constexpr Box kEnter = {-0.09f, 0.09f, kBarY - 0.03f, kBarY + 0.03f};
constexpr Box kBack = {-0.30f, -0.16f, kBarY - 0.03f, kBarY + 0.03f};
// the mouse icons right of Accept
constexpr float kIcon = 0.045f;
constexpr Box kLeftIcon = {0.19f - 0.03f, 0.19f + 0.03f, kBarY - 0.03f, kBarY + 0.03f};
constexpr Box kRightIcon = {0.27f - 0.03f, 0.27f + 0.03f, kBarY - 0.03f, kBarY + 0.03f};

// The picture list screens (Select Map, Load Campaign; user screenshots 2000 x 1125, 2026-11-21): no green list bar;
// a picture and its text in the middle (a click is A), arrows straight above and below it (x 0, y 0.249 / 0.787),
// and more prompts on the bar: Menu left of Back (Start, x -0.52), X and Y right of Accept, each with its label
constexpr float kPicUpY = 0.249f, kPicDownY = 0.787f;
constexpr Box kPicUp = {-0.10f, 0.10f, kPicUpY - 0.05f, kPicUpY + 0.05f};
constexpr Box kPicDown = {-0.10f, 0.10f, kPicDownY - 0.05f, kPicDownY + 0.05f};
constexpr Box kPicItem = {-0.42f, 0.62f, 0.30f, 0.62f};
constexpr Box kMenuPrompt = {-0.58f, -0.40f, kBarY - 0.04f, kBarY + 0.04f};
constexpr Box kMenuIcon = {-0.56f, -0.48f, kBarY - 0.03f, kBarY + 0.03f};  // where its icon's middle is
// an icon right of Accept (X, Y): the mouse icons go elsewhere; the icon and its label (to its right) are its spot
constexpr Box kRightOfAccept = {0.11f, 0.70f, kBarY - 0.04f, kBarY + 0.04f};

enum Spot { kNone, kSpotUp, kSpotDown, kSpotAccept, kSpotBack, kSpotMenu, kSpotX, kSpotY, kSpotSlot, kSpotLeft, kSpotRight, kSpotPick };

// The Equipment Setup before a mission (user screenshot 2000 x 1125, 2026-11-25): four slots in a diamond, each the
// D-pad that way (primary up, sidearm left, the third right, grenades down); A opens the one highlighted, the D-pad
// left / right then cycles its choices, A takes one. Known by its prompts: Accept and X (Squad Details), no Back
constexpr Box kSlots[4] = {{-0.16f, 0.16f, 0.30f, 0.484f},     // up
                           {-0.16f, 0.16f, 0.613f, 0.80f},     // down
                           {-0.25f, -0.067f, 0.39f, 0.71f},    // left
                           {0.064f, 0.247f, 0.39f, 0.71f}};    // right

std::atomic<bool> g_in_menu{false};  // menus.cpp: a game menu has the input
std::atomic<bool> g_front_end{false};  // menus.cpp: ... and it is the front end's (not the Start menu in play)
std::atomic<int> g_spot{kNone};      // what the cursor is on
int g_slot_opened = -1;  // the Equipment Setup slot last opened by a click (-1 none)
std::atomic<bool> g_click_anywhere{false};  // a dialog or the title screen: a left click anywhere is A

bool Drawn(uint64_t key) {
    gpu::texturedumper::Watch(key);  // once each (Watch ignores a key it has)
    return gpu::texturedumper::DrawnWithin(key, 200);
}

constexpr uint64_t kButtonAtlas = 0x0c7947fb12cc4f4bull;  // A X B Y Start (key_icons.cpp)

// the button icons drawn from the atlas in the last frame, as boxes in window heights (x from the middle, y from the
// top). Each new arrangement goes to the log once (up to 40), to place a new screen's prompts
std::vector<Box> AtlasIcons() {
    static bool watched = (gpu::texturedumper::WatchBoxes(kButtonAtlas), true);
    (void)watched;
    std::vector<Box> out;
    for (const auto& b : gpu::texturedumper::DrawnBoxes(kButtonAtlas))
        out.push_back({b.x0 * 2 / 3, b.x1 * 2 / 3, (1 - b.y1) / 2, (1 - b.y0) / 2});
    static std::vector<Box> told_last;
    static int told = 0;
    bool same = out.size() == told_last.size();
    for (size_t i = 0; same && i < out.size(); i++)
        same = std::fabs(out[i].x0 - told_last[i].x0) < 0.01f && std::fabs(out[i].y0 - told_last[i].y0) < 0.01f;
    if (!same && !out.empty() && told < 40) {
        told++;
        told_last = out;
        std::string s;
        for (const Box& b : out) {
            char t[64];
            std::snprintf(t, sizeof t, " (%.3f..%.3f, %.3f..%.3f)", b.x0, b.x1, b.y0, b.y1);
            s += t;
        }
        LOGR("gr2: menu mouse: icons at%s", s.c_str());
    }
    return out;
}

// an icon centred in the box
bool IconIn(const std::vector<Box>& icons, const Box& place) {
    for (const Box& b : icons)
        if (place.In((b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f)) return true;
    return false;
}

const ImU32 kCap =IM_COL32(28, 31, 24, 230), kEdge = IM_COL32(214, 214, 190, 255), kLit = IM_COL32(150, 196, 84, 255);

void ArrowKey(ImDrawList* dl, ImVec2 at, float s, bool up, bool lit) {
    dl->AddRectFilled(at, {at.x + s, at.y + s}, kCap, s * 0.16f);
    dl->AddRect(at, {at.x + s, at.y + s}, lit ? kLit : kEdge, s * 0.16f, 0, s * 0.06f);
    float cx = at.x + s / 2, cy = at.y + s / 2, a = s * 0.22f;
    ImU32 c = lit ? kLit : kEdge;
    if (up) dl->AddTriangleFilled({cx, cy - a}, {cx - a, cy + a * 0.7f}, {cx + a, cy + a * 0.7f}, c);
    else dl->AddTriangleFilled({cx, cy + a}, {cx + a, cy - a * 0.7f}, {cx - a, cy - a * 0.7f}, c);
}

enum class Lit { Wheel, Left, Right };

// a mouse with one part lit: the wheel (with an arrow for the way it turns), or a button
void Mouse(ImDrawList* dl, ImVec2 at, float s, Lit part, bool up, bool lit) {
    float w = s * 0.56f, h = s * 0.84f, mx = at.x + (s - w) / 2 - (part == Lit::Wheel ? s * 0.06f : 0), my = at.y + (s - h) / 2;
    float r = w * 0.45f, split = my + h * 0.42f;
    dl->AddRectFilled({mx, my}, {mx + w, my + h}, kCap, r);
    ImU32 on = lit ? kLit : kEdge;
    if (part == Lit::Left)
        dl->AddRectFilled({mx, my}, {mx + w / 2, split}, on, r, ImDrawFlags_RoundCornersTopLeft);
    if (part == Lit::Right)
        dl->AddRectFilled({mx + w / 2, my}, {mx + w, split}, on, r, ImDrawFlags_RoundCornersTopRight);
    dl->AddRect({mx, my}, {mx + w, my + h}, kEdge, r, 0, s * 0.05f);
    dl->AddLine({mx, split}, {mx + w, split}, kEdge, s * 0.035f);
    dl->AddLine({mx + w / 2, my}, {mx + w / 2, split}, kEdge, s * 0.035f);
    if (part != Lit::Wheel) return;
    float ww = w * 0.22f, wh = h * 0.22f, wx = mx + (w - ww) / 2, wy = my + h * 0.1f;
    dl->AddRectFilled({wx, wy}, {wx + ww, wy + wh}, on, ww * 0.4f);
    float ax = mx + w + s * 0.07f, aw = s * 0.14f, ay = wy + wh / 2;
    if (up) dl->AddTriangleFilled({ax + aw / 2, ay - aw}, {ax, ay}, {ax + aw, ay}, on);
    else dl->AddTriangleFilled({ax + aw / 2, ay + aw}, {ax + aw, ay}, {ax, ay}, on);
}

}  // namespace

// menus.cpp, each frame: whether a game menu has the input and whether it is the front end's; true when a left click
// there is A
bool MenuMouseFrame(bool in_menu, bool front_end) {
    g_in_menu = in_menu;
    g_front_end = front_end;
    return g_spot.load() == kSpotAccept || g_click_anywhere.load();
}

// GameInfo::ui (game_info.cpp): inside the overlay's ImGui frame, each frame
void MenuMouseUi(double) {
    // the list menus only (their highlight bar drawn): nothing on the title screen (no prompt bar). The pause menu in
    // play (titled START MENU) the same (the user's "start menu" was the title screen)
    bool keys = g_in_menu.load() && !input::UsingPad();
    // A menu: the prompt bar's Accept up (the button atlas's draws on screen, texturedumper's boxes: the 4:3 canvas's
    // clip space, 4/3 heights across). A dialog: button icons up but none on Accept's place (the pause menu's "leave
    // the mission?" shows only Back there; the After Action Review's "Press ENTER to continue" sits in its box)
    std::vector<Box> icons = keys ? AtlasIcons() : std::vector<Box>{};
    // Each thing seen is held kHoldMs: the last frame's icons come back empty or partial now and then, and the icons
    // beside the arrows flickered and jumped between the two layouts (user, 2026-11-25)
    constexpr uint64_t kHoldMs = 250;
    uint64_t now = GetTickCount64();
    struct Seen {
        uint64_t at = 0;
        bool Hold(bool now_seen, uint64_t t) {
            if (now_seen) at = t;
            return at && t - at < kHoldMs;
        }
    };
    static Seen s_accept, s_any, s_menu_icon, s_x, s_y, s_back;
    if (!keys) s_accept = s_any = s_menu_icon = s_x = s_y = s_back = {};
    bool accept_up = s_accept.Hold(IconIn(icons, kEnter), now);
    bool any_icon = s_any.Hold(!icons.empty(), now);
    bool bar = Drawn(kListBar);
    bool menu = keys && accept_up;
    bool dialog = keys && !accept_up && any_icon;
    // the layout: the green list bar's carousel, or a picture list (its Menu prompt on the bar, no list bar)
    // The layout changes only once the new one has held kLayoutMs: the carousel stops drawing its green bar while it
    // scrolls, and for that moment it looked like a picture list, the arrow icons jumping there and back on each
    // scroll (user, 2026-11-25)
    constexpr uint64_t kLayoutMs = 700;
    enum { kNoLayout, kListLayout, kPictureLayout };
    bool picture_now = menu && !bar && s_menu_icon.Hold(IconIn(icons, kMenuIcon), now);
    int seen_layout = !menu ? kNoLayout : bar ? kListLayout : picture_now ? kPictureLayout : kNoLayout;
    static int layout = kNoLayout, pending = kNoLayout;
    static uint64_t pending_at = 0;
    // a scroll just made (the arrow keys, the wheel, a click on an arrow): the carousel drops its bar for it. With none
    // in the last kScrollMs the bar missing is another screen (Select Map, mission selection), switched at once
    constexpr uint64_t kScrollMs = 1200;
    static uint64_t scrolled_at = 0;
    bool scroll_input = (GetAsyncKeyState(VK_UP) & 0x8000) || (GetAsyncKeyState(VK_DOWN) & 0x8000) ||
                        ImGui::GetIO().MouseWheel != 0 ||
                        ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) && (g_spot == kSpotUp || g_spot == kSpotDown));
    if (scroll_input) scrolled_at = now;
    bool scrolling = scrolled_at && now - scrolled_at < kScrollMs;
    // ... unless the prompts changed with it: another screen (the Profile List's X and Y), not a scroll; then at once
    // (the icons waited there in the carousel's places first; user, 2026-11-25)
    uint32_t prompts = 0;
    for (const Box& b : icons)
        if (b.y0 > kBarY - 0.06f) prompts = prompts * 31 + uint32_t(std::lround((b.x0 + b.x1) * 20) + 100);
    static uint32_t layout_prompts = 0;
    bool new_screen = !icons.empty() && prompts != layout_prompts;
    if (!menu) layout = pending = kNoLayout;
    else if (seen_layout == layout) pending = layout, layout_prompts = icons.empty() ? layout_prompts : prompts;
    else if (new_screen) layout = pending = seen_layout, layout_prompts = prompts;
    else if (layout == kNoLayout) layout = pending = seen_layout;
    else if (!scrolling) layout = pending = seen_layout, layout_prompts = prompts;
    else if (seen_layout != pending) pending = seen_layout, pending_at = now;
    else if (now - pending_at >= kLayoutMs) layout = seen_layout;
    bool picture = layout == kPictureLayout;
    bool has_x = picture && s_x.Hold(IconIn(icons, {0.11f, 0.30f, kBarY - 0.03f, kBarY + 0.03f}), now);
    bool has_y = picture && s_y.Hold(IconIn(icons, {0.31f, 0.70f, kBarY - 0.03f, kBarY + 0.03f}), now);
    // the X and Y spots: from each icon to the next (its label between)
    float x_end = 0.31f;
    for (const Box& b : icons)
        if (kRightOfAccept.In((b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f) && (b.x0 + b.x1) * 0.5f > 0.31f)
            x_end = std::min(x_end, b.x0 - 0.01f);
    Box x_spot = {0.11f, x_end, kBarY - 0.04f, kBarY + 0.04f}, y_spot = {x_end + 0.01f, 0.70f, kBarY - 0.04f, kBarY + 0.04f};
    // the mouse icons right of Accept, unless prompts are there
    static Seen s_crowded;
    bool crowded = s_crowded.Hold(IconIn(icons, kRightOfAccept), now);
    // The arrows: the game draws them from the button atlas too (its cell u 0.527..0.645, v 0.281..0.367, wider than
    // high; found with an F7 dump, 2026-11-25), so their boxes are among the icons wherever a screen puts them: the
    // carousel's right of the middle, the picture lists' over the middle, the Profile List's elsewhere. The icons and
    // the click spots go beside them (the layouts' guessed places flickered and lagged; user, 2026-11-25). Held
    // kArrowHoldMs over frames that miss them
    constexpr uint64_t kArrowHoldMs = 300;
    static Box s_up{}, s_down{};
    // The chevrons bob up and down: each arrow's place is held at the middle of its bob (the lowest and highest seen
    // while it stays put), so the icons stand still; a move to the side or past a bob is a new place (user, 2026-11-25)
    struct Anchor {
        bool set = false;
        float x0 = 0, x1 = 0, ylo = 0, yhi = 0, h = 0;
        Box Take(const Box& b) {
            float cy = (b.y0 + b.y1) * 0.5f;
            if (!set || std::fabs(b.x0 - x0) > 0.01f || cy < ylo - 0.04f || cy > yhi + 0.04f)
                set = true, x0 = b.x0, x1 = b.x1, ylo = yhi = cy, h = b.y1 - b.y0;
            ylo = std::min(ylo, cy), yhi = std::max(yhi, cy);
            float mid = (ylo + yhi) * 0.5f;
            return {x0, x1, mid - h * 0.5f, mid + h * 0.5f};
        }
    };
    static Anchor s_up_anchor, s_down_anchor;
    static uint64_t s_arrows_at = 0;
    {
        std::vector<Box> arrows;
        for (const Box& b : icons) {
            float bw = b.x1 - b.x0, bh = b.y1 - b.y0;
            if (bw > 0.09f && bw < 0.17f && bh > 0.03f && bh < 0.06f && b.y1 < kBarY - 0.05f) arrows.push_back(b);
        }
        if (arrows.size() >= 2) {
            auto hi = std::min_element(arrows.begin(), arrows.end(), [](const Box& a, const Box& b) { return a.y0 < b.y0; });
            auto lo = std::max_element(arrows.begin(), arrows.end(), [](const Box& a, const Box& b) { return a.y0 < b.y0; });
            s_up = s_up_anchor.Take(*hi), s_down = s_down_anchor.Take(*lo), s_arrows_at = now;
        }
    }
    bool arrows = menu && s_arrows_at && now - s_arrows_at < kArrowHoldMs;
    auto grow = [](const Box& b) { return Box{b.x0 - 0.03f, b.x1 + 0.13f, b.y0 - 0.03f, b.y1 + 0.03f}; };
    Box up_spot = grow(s_up), down_spot = grow(s_down);
    // A dialog, and the title screen (its big logo): a left click anywhere is A (the runtime's click), a right click B
    bool title = keys && !menu && !dialog && (Drawn(kTitlePicture) || Drawn(kTitleLogo));
    static bool title_was = false;
    if (title != title_was) LOGR("gr2: menu mouse: title screen %s", title ? "up: a left click is Enter" : "gone");
    title_was = title;
    // a menu showing no button prompts at all (a cutscene: the mission's opening one counts as the front end; a loading
    // screen, a movie): a left click is A, which skips it (any button does; user, 2026-11-25)
    bool bare = keys && !any_icon && !title;
    static bool bare_was = false;
    if (bare != bare_was) LOGR("gr2: menu mouse: %s", bare ? "no prompts (a cutscene?): a left click is A" : "prompts back");
    bare_was = bare;
    g_click_anywhere = dialog || title || bare;
    static bool right_was = false;
    bool right = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    if (dialog && right && !right_was) input::PressMenuAnalog(1u << 1, kStepMs);
    right_was = right;
    bool front = menu;  // the pause menu (in play) as the front end's (user)
    bool list = front && layout == kListLayout;  // the carousel's arrows
    bool main_menu = menu && Drawn(kMainMenuLogo);
    bool has_back = !main_menu && s_back.Hold(IconIn(icons, kBack), now);
    static Seen s_x_any;
    bool x_icon = s_x_any.Hold(IconIn(icons, {0.11f, 0.30f, kBarY - 0.03f, kBarY + 0.03f}), now);
    bool equipment = menu && x_icon && !has_back && !main_menu && !arrows;
    static bool equipment_was = false;
    if (equipment != equipment_was) LOGR("gr2: menu mouse: equipment setup %s", equipment ? "up" : "gone");
    equipment_was = equipment;
    // its choice screen (a slot picked: Back up, and small arrows left and right near the top, x +-0.21 y 0.21..0.25):
    // the wheel and the arrows step left / right, a click on the middle takes the choice (A)
    static Seen s_picker;
    bool picker = menu && s_picker.Hold(IconIn(icons, {-0.26f, -0.16f, 0.19f, 0.27f}) && IconIn(icons, {0.16f, 0.26f, 0.19f, 0.27f}), now);
    static bool picker_was = false;
    if (picker != picker_was) LOGR("gr2: menu mouse: equipment choice %s", picker ? "up" : "gone");
    picker_was = picker;
    // a slot open, with choices or none (the rocket launcher's: no arrows, only A moves on; user, 2026-11-25): Back and X
    bool slot_open = menu && x_icon && has_back && !main_menu && !arrows;
    input::SetMenuWheelSideways(equipment || picker);
    constexpr Box kPickLeft = {-0.34f, -0.15f, 0.18f, 0.28f}, kPickRight = {0.15f, 0.34f, 0.18f, 0.28f};
    constexpr Box kPickMiddle = {-0.27f, 0.27f, 0.29f, 0.81f};
    if ((!equipment && !slot_open) || (GetAsyncKeyState(VK_RETURN) & 0x8000) || (GetAsyncKeyState(VK_SPACE) & 0x8000) ||
        (GetAsyncKeyState(VK_ESCAPE) & 0x8000))
        g_slot_opened = -1;  // left, or taken or left from the keyboard
    int slot = -1;  // the Equipment Setup slot under the cursor (left and right first: the diamond's corners overlap)
    int x, y, w, h;
    int spot = kNone;
    if (menu && input::CursorInWindow(x, y, w, h) && h > 0) {
        float fx = (x - w * 0.5f) / h, fy = float(y) / h;
        if (equipment) {
            for (int k : {2, 3, 0, 1})
                if (slot < 0 && kSlots[k].In(fx, fy)) slot = k;
        }
        if (slot >= 0) spot = kSpotSlot;  // a click picks it: its D-pad way (the way is the pick)
        else if (picker && kPickLeft.In(fx, fy)) spot = kSpotLeft;
        else if (picker && kPickRight.In(fx, fy)) spot = kSpotRight;
        else if (slot_open && kPickMiddle.In(fx, fy)) spot = kSpotPick;  // A on a fresh press only (below)
        else if (arrows && up_spot.In(fx, fy)) spot = kSpotUp;
        else if (arrows && down_spot.In(fx, fy)) spot = kSpotDown;
        else if (list && kItem.In(fx, fy)) spot = kSpotAccept;
        else if (picture && kPicItem.In(fx, fy)) spot = kSpotAccept;
        else if (kEnter.In(fx, fy) || (!crowded && kLeftIcon.In(fx, fy))) spot = kSpotAccept;
        else if (has_back && (kBack.In(fx, fy) || (!crowded && kRightIcon.In(fx, fy)))) spot = kSpotBack;
        else if (picture && kMenuPrompt.In(fx, fy)) spot = kSpotMenu;
        else if (has_x && x_spot.In(fx, fy)) spot = kSpotX;
        else if (has_y && y_spot.In(fx, fy)) spot = kSpotY;
    }
    g_spot = spot;
    // clicks the runtime does not make: the arrows (the D-pad), Back (B), Menu (Start), X and Y; Accept is the
    // runtime's own click
    static bool was_down = false;
    // a click on the F10 overlay is the overlay's, not the menu's underneath
    bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0 && !app::MenuOpen();
    if (down && !was_down) {
        // a slot: its D-pad way opens it; the slot just opened clicked again is A (one with no choices, the rocket
        // launcher's, shows the same prompts as the setup itself: no Back, no arrows; user, 2026-11-25)
        if (spot == kSpotSlot && slot == g_slot_opened) input::PressMenuAnalog(1u << 0, kStepMs), g_slot_opened = -1;
        else if (spot == kSpotSlot) input::PressMenuButtons(uint16_t(1u << slot), kStepMs), g_slot_opened = slot;
        if (spot == kSpotPick || spot == kSpotAccept) g_slot_opened = -1;
        // A from a press begun here: the runtime's click (held) went on into the next stage, a slot's click opening
        // the class and taking it at once (user, 2026-11-25)
        if (spot == kSpotPick) input::PressMenuAnalog(1u << 0, kStepMs);
        if (spot == kSpotLeft) input::PressMenuButtons(1u << 2, kStepMs);
        if (spot == kSpotRight) input::PressMenuButtons(1u << 3, kStepMs);
        if (spot == kSpotUp) input::PressMenuButtons(1u << 0, kStepMs);
        if (spot == kSpotDown) input::PressMenuButtons(1u << 1, kStepMs);
        if (spot == kSpotMenu) input::PressMenuButtons(1u << 4, kStepMs);
        if (spot == kSpotBack) input::PressMenuAnalog(1u << 1, kStepMs);
        if (spot == kSpotX) input::PressMenuAnalog(1u << 2, kStepMs);
        if (spot == kSpotY) input::PressMenuAnalog(1u << 3, kStepMs);
    }
    was_down = down;
    if (!front) return;  // the icons: the front end's menus only
    // under ImGui's windows (the F10 overlay over them; user, 2026-11-28), over the game's picture
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImVec2 size = ImGui::GetIO().DisplaySize;
    float H = size.y, mid = size.x * 0.5f, s = H * kIcon, gap = H * 0.012f;
    if (arrows) {  // right of each arrow: an arrow key, then the wheel
        for (int k = 0; k < 2; k++) {
            bool up = k == 0;
            const Box& a = up ? s_up : s_down;
            float left = mid + (a.x1 + 0.015f) * H, cy = (a.y0 + a.y1) * 0.5f * H;
            bool lit = spot == (up ? kSpotUp : kSpotDown);
            ArrowKey(dl, {left, cy - s / 2}, s, up, lit);
            Mouse(dl, {left + s + gap, cy - s / 2}, s, Lit::Wheel, up, lit);
        }
    }
    // right of Accept: left click, and right click where there is a Back; with prompts there (X, Y), above Accept and
    // Back instead
    float cy = kBarY * H;
    if (!crowded) {
        auto at = [&](const Box& b) { return ImVec2{mid + (b.x0 + b.x1) * 0.5f * H - s / 2, cy - s / 2}; };
        Mouse(dl, at(kLeftIcon), s, Lit::Left, false, spot == kSpotAccept);
        if (has_back) Mouse(dl, at(kRightIcon), s, Lit::Right, false, spot == kSpotBack);
    } else {
        float above = cy - s * 1.5f, small = s * 0.75f;
        auto at = [&](const Box& b) { return ImVec2{mid + (b.x0 + b.x1) * 0.5f * H - small / 2, above - small / 2}; };
        Mouse(dl, at(kEnter), small, Lit::Left, false, spot == kSpotAccept);
        if (has_back) Mouse(dl, at(kBack), small, Lit::Right, false, spot == kSpotBack);
    }
}
