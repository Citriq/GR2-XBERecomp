// Button icons as the keyboard and mouse's keys while they are in use (as AARoaS). GR2 draws its face buttons (A X B
// Y, Start) from one HUD atlas, 256x256 key 0c7947fb12cc4f4b (texturedumper Key), bottom right, 24 px each. Nothing
// of the game's is shipped: the first time the atlas is seen it is saved from the player's own copy into
// textures\replacement\@kbsrc\ (a group never switched on, texturedumper::AddMaker), and from that two versions are
// drawn at 4x with key caps over the buttons:
//   @kbmenu: the menus' own keys (core/keyboard.cpp's menu layout): A Enter, B Esc, X X, Y Y, Start M
//   @kbplay: play's bindings (game_info.cpp key actions): A Reload, B Inventory, X Vision, Y Command, Start Pause
//            Menu, drawn again whenever a binding changes
// The groups follow the device used last (input::UsingPad) and whether a game menu has the input (menus.cpp).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/texturedumper.h"

namespace {

namespace gp = Gdiplus;
namespace fs = std::filesystem;

constexpr uint64_t kAtlas = 0x0c7947fb12cc4f4bull;
constexpr const char* kStem = "256x256_0c7947fb12cc4f4b";
constexpr int kScale = 4;   // drawn at 4x for sharp keys
constexpr int kCell = 24;   // a button's square in the atlas

// the buttons in the atlas (top left of each 24 px square), with play's action for each
struct Button {
    int x, y;
    const char* action;  // play's binding (GameInfo::key_actions name)
    uint16_t menu_key;   // the menus' key, 0: left as the game's
};
constexpr Button kButtons[] = {
    {208, 206, "Reload", VK_RETURN},                 // A
    {232, 206, "Vision", 'X'},                      // X
    {208, 230, "Inventory", VK_ESCAPE},             // B
    {232, 230, "Command / Lock / Range", 'Y'},      // Y
    {232, 182, "Pause Menu", 'M'},                  // Start: the menus' "Menu" prompt (core/keyboard.cpp)
};

const gp::Color kCap(255, 28, 31, 24);      // key face
const gp::Color kEdge(255, 214, 214, 190);  // key rim, text
const gp::Color kLit(255, 150, 196, 84);    // the mouse button meant

uint16_t KeyOf(const char* action) {
    const auto& actions = app::kGame.key_actions;
    const auto& keys = app::Get().keys;
    for (size_t i = 0; i < actions.size() && i < keys.size(); i++)
        if (std::strcmp(actions[i].name, action) == 0) return keys[i][0] ? keys[i][0] : keys[i][1];
    return 0;
}

std::wstring Label(uint16_t key) {
    std::string n = input::KeyName(key);
    auto drop = [&](const char* prefix) {
        if (n.rfind(prefix, 0) == 0) n = n.substr(std::strlen(prefix));
    };
    drop("LEFT ");
    drop("RIGHT ");
    if (n == "MOUSE 4") n = "M4";
    if (n == "MOUSE 5") n = "M5";
    if (n == "BACKSPACE") n = "BKSP";
    if (n == "ESCAPE") n = "ESC";
    if (n == "RETURN") n = "ENTER";
    if (key == VK_UP) return L"\x2191";
    if (key == VK_DOWN) return L"\x2193";
    if (key == VK_LEFT) return L"\x2190";
    if (key == VK_RIGHT) return L"\x2192";
    std::wstring w;
    for (char c : n) w += wchar_t(uint8_t(c));
    return w;
}

void RoundRect(gp::GraphicsPath& p, float x, float y, float w, float h, float r) {
    p.AddArc(x, y, 2 * r, 2 * r, 180, 90);
    p.AddArc(x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    p.AddArc(x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90);
    p.AddArc(x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    p.CloseFigure();
}

void Key(gp::Graphics& g, float x, float y, float s, const std::wstring& label) {
    float m = s * 0.06f;
    gp::SolidBrush face(kCap), text(kEdge);
    gp::Pen rim(kEdge, s * 0.06f);
    gp::GraphicsPath cap;
    RoundRect(cap, x + m, y + m, s - 2 * m, s - 2 * m, s * 0.16f);
    g.FillPath(&face, &cap);
    g.DrawPath(&rim, &cap);
    if (label.empty()) return;
    gp::FontFamily family(L"Arial");
    float box = s - 4 * m, size = s * 0.62f;
    gp::StringFormat fmt;
    fmt.SetAlignment(gp::StringAlignmentCenter);
    fmt.SetLineAlignment(gp::StringAlignmentCenter);
    for (; size > 4; size *= 0.9f) {
        gp::Font font(&family, size, gp::FontStyleBold, gp::UnitPixel);
        gp::RectF fit;
        g.MeasureString(label.c_str(), -1, &font, gp::PointF(0, 0), &fmt, &fit);
        if (fit.Width <= box) break;
    }
    gp::Font font(&family, size, gp::FontStyleBold, gp::UnitPixel);
    g.DrawString(label.c_str(), -1, &font, gp::RectF(x, y + s * 0.02f, s, s), &fmt, &text);
}

enum class MouseButton { Left, Right, Middle, Wheel };

void Mouse(gp::Graphics& g, float x, float y, float s, MouseButton button) {
    float w = s * 0.56f, h = s * 0.84f, mx = x + (s - w) / 2, my = y + (s - h) / 2, r = w * 0.45f;
    gp::SolidBrush face(kCap), lit(kLit);
    gp::Pen rim(kEdge, s * 0.06f), thin(kEdge, s * 0.04f);
    gp::GraphicsPath body;
    RoundRect(body, mx, my, w, h, r);
    g.FillPath(&face, &body);
    float split = my + h * 0.42f;
    g.SetClip(&body);
    if (button == MouseButton::Left) g.FillRectangle(&lit, mx, my, w / 2, split - my);
    if (button == MouseButton::Right) g.FillRectangle(&lit, mx + w / 2, my, w / 2, split - my);
    g.ResetClip();
    g.DrawPath(&rim, &body);
    g.DrawLine(&thin, mx, split, mx + w, split);
    g.DrawLine(&thin, mx + w / 2, my, mx + w / 2, split);
    gp::RectF wheel(mx + (w - w * 0.2f) / 2, my + h * 0.12f, w * 0.2f, h * 0.2f);
    bool wheel_lit = button == MouseButton::Middle || button == MouseButton::Wheel;
    g.FillRectangle(wheel_lit ? static_cast<gp::Brush*>(&lit) : &face, wheel);
    g.DrawRectangle(&thin, wheel);
}

void Draw(gp::Graphics& g, float x, float y, float s, uint16_t key) {
    switch (key) {
        case VK_LBUTTON: return Mouse(g, x, y, s, MouseButton::Left);
        case VK_RBUTTON: return Mouse(g, x, y, s, MouseButton::Right);
        case VK_MBUTTON: return Mouse(g, x, y, s, MouseButton::Middle);
        case input::kWheel:
        case input::kWheelUp:
        case input::kWheelDown: return Mouse(g, x, y, s, MouseButton::Wheel);
    }
    Key(g, x, y, s, Label(key));
}

bool PngEncoder(CLSID& out) {
    UINT n = 0, bytes = 0;
    gp::GetImageEncodersSize(&n, &bytes);
    std::vector<uint8_t> buf(bytes);
    auto* codecs = reinterpret_cast<gp::ImageCodecInfo*>(buf.data());
    if (!bytes || gp::GetImageEncoders(n, bytes, codecs) != gp::Ok) return false;
    for (UINT i = 0; i < n; i++)
        if (std::wcscmp(codecs[i].MimeType, L"image/png") == 0) {
            out = codecs[i].Clsid;
            return true;
        }
    return false;
}

fs::path PackDir() { return app::ExeDir() / "textures" / "replacement"; }
fs::path Source() { return PackDir() / "@kbsrc" / (std::string(kStem) + "_source.png"); }

// the atlas at 4x with the buttons drawn as keys (keys[i] for kButtons[i], 0 left as the game's) into group
bool Write(const char* group, const std::array<uint16_t, std::size(kButtons)>& keys) {
    static ULONG_PTR token = 0;
    if (!token) {
        gp::GdiplusStartupInput in;
        if (gp::GdiplusStartup(&token, &in, nullptr) != gp::Ok) return false;
    }
    CLSID png;
    if (!PngEncoder(png)) return false;
    gp::Bitmap src(Source().c_str());
    if (src.GetLastStatus() != gp::Ok || src.GetWidth() != 256) return false;
    const int side = 256 * kScale;
    gp::Bitmap bmp(side, side, PixelFormat32bppARGB);
    {
        // The atlas also holds the menus' frame and see-through background panels: the 4x copy must not change them.
        // GDI+'s scaling (border texels faded) and then a hand made bilinear both changed them (brighter panels): an
        // exact copy instead.
        gp::Rect all(0, 0, 256, 256), big(0, 0, side, side);
        gp::BitmapData in{}, out{};
        if (src.LockBits(&all, gp::ImageLockModeRead, PixelFormat32bppARGB, &in) != gp::Ok) return false;
        if (bmp.LockBits(&big, gp::ImageLockModeWrite, PixelFormat32bppARGB, &out) != gp::Ok) {
            src.UnlockBits(&in);
            return false;
        }
        // each texel copied to a 4 x 4 block as it is: a point sampled lookup (the menus' background panels) reads the
        // very colour the game's texture has, which any blending of neighbours changed (brighter panels, striped frame)
        for (int oy = 0; oy < side; oy++) {
            const uint8_t* src_row = static_cast<const uint8_t*>(in.Scan0) + (oy / kScale) * in.Stride;
            uint8_t* row = static_cast<uint8_t*>(out.Scan0) + oy * out.Stride;
            for (int ox = 0; ox < side; ox++) std::memcpy(row + ox * 4, src_row + (ox / kScale) * 4, 4);
        }
        bmp.UnlockBits(&out);
        src.UnlockBits(&in);
        gp::Graphics g(&bmp);
        g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(gp::TextRenderingHintAntiAliasGridFit);
        g.SetCompositingMode(gp::CompositingModeSourceCopy);
        for (size_t i = 0; i < std::size(kButtons); i++) {
            if (!keys[i]) continue;
            const Button& b = kButtons[i];
            gp::SolidBrush clear(gp::Color(0, 0, 0, 0));
            g.FillRectangle(&clear, b.x * kScale, b.y * kScale, kCell * kScale, kCell * kScale);
        }
        g.SetCompositingMode(gp::CompositingModeSourceOver);
        for (size_t i = 0; i < std::size(kButtons); i++) {
            if (!keys[i]) continue;
            const Button& b = kButtons[i];
            Draw(g, float(b.x * kScale), float(b.y * kScale), float(kCell * kScale), keys[i]);
        }
    }
    fs::path dir = PackDir() / (std::string("@") + group);
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::path file = dir / (std::string(kStem) + "_" + group + ".png");
    return bmp.Save(file.c_str(), &png, nullptr) == gp::Ok;
}

// the texture maker: the player's own atlas, as it is, kept to draw from
bool KeepSource(const uint8_t* bgra, uint32_t w, uint32_t h, std::vector<uint8_t>& out, uint32_t& ow, uint32_t& oh) {
    out.assign(bgra, bgra + size_t(w) * h * 4);
    ow = w;
    oh = h;
    return true;
}

std::array<uint16_t, std::size(kButtons)> g_drawn_play{};
bool g_drawn_menu = false;
std::atomic<bool> g_busy{false};

}  // namespace

// each frame (hooks.cpp): the icons kept current, the groups following the device and the menus
void KeyIconsFrame(bool menu) {
    static bool added = false;
    if (!added) {
        added = true;
        std::string file = std::string("@kbsrc/") + kStem + "_source.png";
        static std::string keep = file;  // AddMaker keeps the pointer
        gpu::texturedumper::AddMaker(kAtlas, keep.c_str(), KeepSource);
    }
    bool keyboard = !input::UsingPad();
    gpu::texturedumper::SetPackGroup("kbmenu", keyboard && menu);
    gpu::texturedumper::SetPackGroup("kbplay", keyboard && !menu);
    static int tick = 0;
    if (g_busy || ++tick % 30) return;  // twice a second
    std::error_code ec;
    if (!fs::exists(Source(), ec)) return;
    std::array<uint16_t, std::size(kButtons)> play{}, menu_keys{};
    for (size_t i = 0; i < std::size(kButtons); i++) {
        play[i] = KeyOf(kButtons[i].action);
        menu_keys[i] = kButtons[i].menu_key;
    }
    if (play == g_drawn_play && g_drawn_menu) return;
    bool do_menu = !g_drawn_menu;
    g_drawn_play = play;
    g_drawn_menu = true;
    g_busy = true;
    std::thread([play, menu_keys, do_menu] {
        bool ok = Write("kbplay", play);
        if (do_menu) ok = Write("kbmenu", menu_keys) && ok;
        LOGR("key icons: %s", ok ? "drawn" : "not drawn");
        g_busy = false;
    }).detach();
}
