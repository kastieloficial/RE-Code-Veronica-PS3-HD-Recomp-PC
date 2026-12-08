/* The click ring of the custom cursor (the "Anel" preview, docs/previas-cursor-barra): a thin ring opens
 * from the cursor tip and fades in 0.38 s, in the colour of the chosen cursor style.
 *
 * One low-level mouse hook, on its own idle thread, sees the left button go down. The ring is drawn only
 * when that click lands on one of this program's windows AND the cursor shown is one of our themed
 * cursors: so it follows the launcher's setting, appears in the launcher, the port's menus and the game
 * whenever the custom cursor is visible, and never anywhere else. The ring itself is a small click-through,
 * non-activating, topmost layered window (a few of them, so quick clicks do not cut each other short).
 * Nothing here touches the renderer. */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include "cv_custom_cursor.h"

namespace {
constexpr UINT WM_RING = WM_APP + 41, WM_STYLE = WM_APP + 42;
constexpr int POOL = 3;
constexpr ULONGLONG DURATION_MS = 380;

std::atomic<int> style{0};
std::atomic<DWORD> thread_id{0};
std::atomic<bool> started{false};
HHOOK hook = nullptr;

struct Ring {
    HWND w = nullptr;
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* px = nullptr;
    int size = 0;
    POINT at{};
    ULONGLONG t0 = 0;
    bool live = false;
};
Ring rings[POOL];
int next_ring = 0;

struct Rgb { float r, g, b; };
Rgb base_colour(int s) {
    switch (s) {
    case cv_custom_cursor::STYLE_UMBRELLA: return {215, 222, 235};
    case cv_custom_cursor::STYLE_RUBY:     return {235, 60, 60};
    case cv_custom_cursor::STYLE_VERONICA: return {110, 190, 255};
    default:                               return {226, 184, 80};   // Ashford
    }
}
Rgb light(Rgb c) { return {c.r + (255 - c.r) * .6f, c.g + (255 - c.g) * .6f, c.b + (255 - c.b) * .6f}; }

// The ring's scale follows the cursor's (cv_custom_cursor: 1.25 x the system cursor size; 40 px at 100%).
float ui_scale() {
    int sys = GetSystemMetrics(SM_CXCURSOR);
    if (sys < 32) sys = 32;
    const float sz = std::clamp(float(std::lround(sys * 1.25)), 36.f, 64.f);
    return sz / 40.f;
}

bool our_cursor_showing() {
    CURSORINFO ci{sizeof ci};
    if (!GetCursorInfo(&ci) || !(ci.flags & CURSOR_SHOWING) || !ci.hCursor) return false;
    const int s = style.load();
    return ci.hCursor == cv_custom_cursor::get(s, false) || ci.hCursor == cv_custom_cursor::get(s, true);
}

bool ours(POINT p) {
    HWND w = WindowFromPoint(p);
    DWORD pid = 0;
    if (!w) return false;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

// Anti-aliased coverage of a ring of radius r and width wd at distance d from the centre.
inline float band(float d, float r, float wd) {
    const float half = wd * .5f;
    return std::clamp(half + .5f - std::fabs(d - r), 0.f, 1.f);
}

void paint(Ring& rg, float t) {
    const float k = ui_scale();
    const float e = 1.f - (1.f - t) * (1.f - t) * (1.f - t);   // ease-out cubic
    const float r = (4.f + 20.f * e) * k;
    const float w1 = (2.2f * (1.f - t) + .6f) * k, a1 = .95f * (1.f - t);
    const float w2 = 1.f * k, a2 = .5f * (1.f - t);
    const Rgb c0 = base_colour(style.load()), c1 = light(c0);
    const float cx = rg.size * .5f, cy = rg.size * .5f;
    for (int y = 0; y < rg.size; y++) {
        uint32_t* row = rg.px + size_t(y) * rg.size;
        const float dy = y + .5f - cy;
        for (int x = 0; x < rg.size; x++) {
            const float dx = x + .5f - cx, d = std::sqrt(dx * dx + dy * dy);
            const float o = band(d, r, w1) * a1, i = band(d, r * .6f, w2) * a2;   // outer light ring over a fainter inner one
            const float a = o + i * (1.f - o);
            if (a <= .002f) { row[x] = 0; continue; }
            // premultiplied BGRA
            const float R = c1.r * o + c0.r * i * (1.f - o), G = c1.g * o + c0.g * i * (1.f - o), B = c1.b * o + c0.b * i * (1.f - o);
            row[x] = uint32_t(std::lround(a * 255)) << 24 | uint32_t(std::lround(R)) << 16 | uint32_t(std::lround(G)) << 8 | uint32_t(std::lround(B));
        }
    }
    POINT dst{rg.at.x - rg.size / 2, rg.at.y - rg.size / 2}, src{0, 0};
    SIZE sz{rg.size, rg.size};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(rg.w, nullptr, &dst, &sz, rg.dc, &src, 0, &bf, ULW_ALPHA);
}

void ensure_surface(Ring& rg) {
    const int want = int(std::ceil((24.f * ui_scale() + 6.f) * 2.f));
    if (rg.bmp && rg.size == want) return;
    if (rg.bmp) { DeleteObject(rg.bmp); rg.bmp = nullptr; }
    if (!rg.dc) rg.dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = want;
    bi.bmiHeader.biHeight = -want;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    rg.bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    rg.px = static_cast<uint32_t*>(bits);
    rg.size = rg.bmp ? want : 0;
    if (rg.bmp) SelectObject(rg.dc, rg.bmp);
}

void start(POINT p) {
    Ring& rg = rings[next_ring];
    next_ring = (next_ring + 1) % POOL;
    ensure_surface(rg);
    if (!rg.w || !rg.px) return;
    rg.at = p;
    rg.t0 = GetTickCount64();
    rg.live = true;
    paint(rg, 0.f);
    SetWindowPos(rg.w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

LRESULT CALLBACK ring_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, msg, wp, lp);
}

LRESULT CALLBACK mouse_hook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == WM_LBUTTONDOWN && style.load() > 0) {
        const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
        const POINT p = m->pt;
        if (ours(p) && our_cursor_showing()) PostThreadMessageW(GetCurrentThreadId(), WM_RING, 0, MAKELPARAM(short(p.x), short(p.y)));
    }
    return CallNextHookEx(hook, code, wp, lp);
}

void update_hook() {
    const bool want = style.load() > 0;
    if (want && !hook) hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, GetModuleHandleW(nullptr), 0);
    else if (!want && hook) { UnhookWindowsHookEx(hook); hook = nullptr; }
}

void run() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = ring_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"cv_click_ring";
    RegisterClassW(&wc);
    for (auto& rg : rings)
        rg.w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                               wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    update_hook();
    MSG msg;
    bool animating = false;
    for (;;) {
        // While a ring plays, wake every ~8 ms (frames land on the display's own pace through DWM);
        // otherwise sleep until the hook or a style change posts something.
        const DWORD wait = animating ? 8 : INFINITE;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, wait, QS_ALLINPUT);
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_RING) start(POINT{GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)});
            else if (msg.message == WM_STYLE) update_hook();
            else { TranslateMessage(&msg); DispatchMessageW(&msg); }
        }
        animating = false;
        const ULONGLONG now = GetTickCount64();
        for (auto& rg : rings) {
            if (!rg.live) continue;
            const float t = float(now - rg.t0) / float(DURATION_MS);
            if (t >= 1.f) { rg.live = false; ShowWindow(rg.w, SW_HIDE); continue; }
            paint(rg, t);
            animating = true;
        }
    }
}
}  // namespace

void cv_cursor_fx_set_style(int s) {
    style = s;
    if (!started.load()) {
        if (s <= 0 || started.exchange(true)) return;   // nothing to start while the Windows cursor is used
        std::thread t([] { thread_id = GetCurrentThreadId(); run(); });
        t.detach();
        return;
    }
    if (const DWORD id = thread_id.load()) PostThreadMessageW(id, WM_STYLE, 0, 0);   // not yet running: run() reads the style itself
}
