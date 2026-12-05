#include "high_frequency_menu_cursor.h"
#include "hud_aspect_ratio.h"
#include "high_frequency_menu_cursor_math.h"
#include "raw_input.h"
#include "game_window.h"
#include <cstdint>
#include <cstring>

namespace high_frequency_menu_cursor {
namespace {
constexpr uintptr_t kMenuInitialized = 0x00A3470C;
constexpr uintptr_t kGameWindow = 0x00F654FC;
constexpr uintptr_t kMouseX = 0x00F655E0;
constexpr uintptr_t kMouseY = 0x00F655E4;
constexpr uintptr_t kCursor = 0x00E93A8C;
constexpr uintptr_t kScaleX = 0x00F662F8;
constexpr uintptr_t kScaleY = 0x00F662FC;
constexpr uintptr_t kTickCall = 0x004EA54D;
constexpr uintptr_t kDrawJump = 0x0056F9B0;
constexpr uintptr_t kNativeTick = 0x0056F960;
constexpr uintptr_t kNativeDraw = 0x005773B0;
constexpr unsigned char kTickExpected[] = {0xE8,0x0E,0x54,0x08,0x00};
constexpr unsigned char kDrawExpected[] = {0xE9,0xFB,0x79,0x00,0x00};
using NativeFn = void(__cdecl*)();
bool g_enabled = false;
bool g_rawAvailable = false;
bool g_virtualValid = false;
HWND g_virtualWindow = nullptr;
uint32_t g_epoch = 0;
POINT g_virtual{};
int g_width = 0, g_height = 0;

template<class T> T& At(uintptr_t address) { return *reinterpret_cast<T*>(address); }

bool Sample(HWND window, POINT& result, bool& raw) {
    raw = false;
    if (!g_enabled || !At<int>(kMenuInitialized) || !window ||
        GetForegroundWindow() != window || IsIconic(window)) {
        Reset();
        return false;
    }
    RECT client{};
    POINT screen{}, os{};
    if (!GetClientRect(window, &client) || !GetCursorPos(&screen)) {
        Reset();
        return false;
    }
    os = screen;
    if (!ScreenToClient(window, &os)) { Reset(); return false; }
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0 || width > 32767 || height > 32767) {
        Reset(); return false;
    }
    LONG dx = 0, dy = 0;
    uint32_t epoch = 0;
    // Consume even outside the client, so returning to the window never replays
    // movement collected while the pointer was outside.
    const bool haveRaw = g_rawAvailable &&
        raw_input::TryConsumeMenuMovement(&dx, &dy, &epoch);
    if (!PtInRect(&client, os)) {
        Reset();
        return false; // respect native windowed desktop access
    }
    if (!haveRaw) {
        Reset();
        result = os;
        return true;
    }
    if (!g_virtualValid || g_virtualWindow != window || g_epoch != epoch ||
        g_width != width || g_height != height) {
        // Seed from the current OS position, which already reflects the first
        // movement. Do not apply the same accumulated movement twice.
        g_virtual = os;
        g_virtualValid = true;
        g_virtualWindow = window;
        g_epoch = epoch;
        g_width = width;
        g_height = height;
    } else {
        g_virtual.x = MoveAxis(g_virtual.x, dx, width);
        g_virtual.y = MoveAxis(g_virtual.y, dy, height);
    }
    // Keep the hidden native pointer aligned with the virtual pointer so that
    // the OS delivers button messages to the same client location. No warp
    // while unfocused, minimized, or outside the game client.
    if (g_virtual.x != os.x || g_virtual.y != os.y) {
        POINT target = g_virtual;
        if (!ClientToScreen(window, &target) || !SetCursorPos(target.x, target.y)) {
            Reset();
            result = os;
            return true;
        }
    }
    result = g_virtual;
    raw = true;
    return true;
}

bool Refresh(POINT& point) {
    const HWND window = At<HWND>(kGameWindow);
    if (g_enabled && window && At<int>(kMenuInitialized) &&
        GetForegroundWindow() == window && g_rawAvailable) {
        game_window::EnsureInstalled(window);
    }
    bool raw = false;
    if (!Sample(window, point, raw)) return false;
    // Sample and OS warping remain in physical client coordinates. Only
    // the final engine mouse/cursor projection uses the active GUI canvas.
    const auto canvas=hud_aspect_ratio::ActiveGuiCanvas();
    hud_aspect_ratio::LocalPoint(canvas,point.x,point.y);
    At<int>(kMouseX) = point.x;
    At<int>(kMouseY) = point.y;
    return true;
}

void __cdecl Tick() {
    POINT point{};
    Refresh(point);
    reinterpret_cast<NativeFn>(kNativeTick)();
}

void __cdecl Draw() {
    POINT point{};
    if (Refresh(point)) {
        const uintptr_t cursor = At<uintptr_t>(kCursor);
        if (cursor) {
            // Mirror only the coordinate projection at 0x577340..0x577391.
            // Do not call 0x577300 here: it also advances cursor animation.
            At<int>(cursor + 0xC0) = ProjectAxis(
                point.x, At<int>(cursor + 0xC8), At<float>(kScaleX));
            At<int>(cursor + 0xC4) = ProjectAxis(
                point.y, At<int>(cursor + 0xCC), At<float>(kScaleY));
        }
    }
    reinterpret_cast<NativeFn>(kNativeDraw)();
}

bool InstallHooks() {
    auto* tick = reinterpret_cast<unsigned char*>(kTickCall);
    auto* draw = reinterpret_cast<unsigned char*>(kDrawJump);
    if (std::memcmp(tick, kTickExpected, 5) || std::memcmp(draw, kDrawExpected, 5))
        return false;
    DWORD tickProtect = 0, drawProtect = 0, ignored = 0;
    if (!VirtualProtect(tick, 5, PAGE_EXECUTE_READWRITE, &tickProtect)) return false;
    if (!VirtualProtect(draw, 5, PAGE_EXECUTE_READWRITE, &drawProtect)) {
        VirtualProtect(tick, 5, tickProtect, &ignored);
        return false;
    }
    const uint32_t tickRelative = uint32_t(reinterpret_cast<uintptr_t>(&Tick) - (kTickCall + 5));
    const uint32_t drawRelative = uint32_t(reinterpret_cast<uintptr_t>(&Draw) - (kDrawJump + 5));
    std::memcpy(tick + 1, &tickRelative, 4);
    std::memcpy(draw + 1, &drawRelative, 4);
    FlushInstructionCache(GetCurrentProcess(), tick, 5);
    FlushInstructionCache(GetCurrentProcess(), draw, 5);
    VirtualProtect(draw, 5, drawProtect, &ignored);
    VirtualProtect(tick, 5, tickProtect, &ignored);
    return true;
}
}

void Reset() {
    g_virtualValid = false;
    g_virtualWindow = nullptr;
}

LPARAM RewriteMousePosition(HWND window, UINT message, LPARAM position) {
    if (!g_enabled || !g_rawAvailable || !At<int>(kMenuInitialized) ||
        window != At<HWND>(kGameWindow)) return position;
    switch (message) {
        case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        case WM_RBUTTONDBLCLK: case WM_MBUTTONDOWN: case WM_MBUTTONUP:
        case WM_MBUTTONDBLCLK: case WM_XBUTTONDOWN: case WM_XBUTTONUP:
        case WM_XBUTTONDBLCLK: break;
        default: return position;
    }
    POINT point{};
    bool raw = false;
    if (!Sample(window, point, raw) || !raw) return position;
    return MAKELPARAM(point.x, point.y);
}

bool Install(bool enabled, bool rawAvailable) {
    if (!enabled) return true;
    if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) != 0x00400000 ||
        !InstallHooks()) return false;
    g_rawAvailable = rawAvailable;
    g_enabled = true;
    if (rawAvailable) raw_input::EnableMenuMovement();
    return true;
}
}
