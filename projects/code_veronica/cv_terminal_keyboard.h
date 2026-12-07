#pragma once
/* Physical PC keyboard typing for Code Veronica's in-game computer terminals
 * (NTC0394, 1971, VERONICA). All three terminals share the same 10x4 virtual
 * keyboard grid inside the terminal main update function:
 *   row 0: 1 2 3 4 5 6 7 8 9 0
 *   row 1: [ESC] A B C D E F G H [BS]
 *   row 2: I J K L M N O P Q [END/ENTER]
 *   row 3: R S T U V W X Y Z [END/ENTER]
 * Controlled by CV_TERMINAL_KEYBOARD=1 (default OFF). Gamepad & arrow keys
 * remain untouched. */
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include "cv_scene_region.h"

extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*));

namespace cv_terminal_keyboard {

struct KeyPos { uint16_t col, row; };

inline std::atomic<uint64_t> last_active_ms{0};

inline bool enabled() {
    static const bool on = [] {
        const char* e = std::getenv("CV_TERMINAL_KEYBOARD");
        return e && std::strcmp(e, "1") == 0;
    }();
    return on;
}

inline bool is_typing_vk(int vk) {
    return (vk >= '0' && vk <= '9') ||
           (vk >= 'A' && vk <= 'Z') ||
           (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) ||
           vk == VK_BACK || vk == VK_RETURN;
}

// Consumes A-Z, 0-9, Backspace and Enter from gameplay pad mapping while the
// in-game computer keyboard is open so typing never triggers Cancel/Move/Action.
inline int key_consumed(int vk) {
#ifdef _WIN32
    if (!enabled() || !is_typing_vk(vk)) return 0;
    const uint64_t last = last_active_ms.load(std::memory_order_relaxed);
    if (!last) return 0;
    return (GetTickCount64() - last) <= 140 ? 1 : 0;
#else
    (void)vk;
    return 0;
#endif
}

inline bool map_vk_to_grid(int vk, KeyPos& out) {
    if (vk >= '0' && vk <= '9') {
        const int d = vk - '0';
        out = { uint16_t(d == 0 ? 9 : d - 1), 0 };
        return true;
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        const int d = vk - VK_NUMPAD0;
        out = { uint16_t(d == 0 ? 9 : d - 1), 0 };
        return true;
    }
    if (vk >= 'A' && vk <= 'H') { out = { uint16_t(1 + (vk - 'A')), 1 }; return true; }
    if (vk >= 'I' && vk <= 'Q') { out = { uint16_t(vk - 'I'), 2 }; return true; }
    if (vk >= 'R' && vk <= 'Z') { out = { uint16_t(vk - 'R'), 3 }; return true; }
    if (vk == VK_BACK)          { out = { 9, 1 }; return true; }
    if (vk == VK_RETURN)        { out = { 9, 2 }; return true; }
    return false;
}

inline bool window_focused() {
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
#else
    return false;
#endif
}

inline void terminal_main_hook(ppu_context* ctx) {
#ifdef _WIN32
    if (!enabled()) { CV_TERMINAL_MAIN_FN(ctx); return; }
    const uint32_t system = vm_read32(CV_SCENE_SYSTEM);
    const uint32_t terminal = system ? vm_read32(system + 0x2A6ECu) : 0;
    const bool kbd_open = system && terminal &&
        vm_read16(system + 0x2A6E6u) == 0x000Au &&
        (vm_read32(system + 0x2A6E0u) & 0x10u) != 0 &&
        (vm_read32(terminal + 0x5C74u) & 0x08u) != 0;

    if (!kbd_open) {
        CV_TERMINAL_MAIN_FN(ctx);
        return;
    }

    const uint64_t now = GetTickCount64();
    const uint64_t prev_active = last_active_ms.exchange(now, std::memory_order_relaxed);
    const bool fresh_open = (prev_active == 0 || (now - prev_active) > 250);

    static bool prev_down[256] = {};
    static std::deque<KeyPos> queue;

    if (fresh_open) {
        queue.clear();
        for (int vk = 0; vk < 256; vk++) {
            prev_down[vk] = is_typing_vk(vk) && ((GetAsyncKeyState(vk) & 0x8000) != 0);
        }
    } else if (window_focused()) {
        for (int vk = 0; vk < 256; vk++) {
            if (!is_typing_vk(vk)) continue;
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !prev_down[vk] && queue.size() < 16) {
                KeyPos pos{};
                if (map_vk_to_grid(vk, pos)) queue.push_back(pos);
            }
            prev_down[vk] = down;
        }
    }

    if (!queue.empty()) {
        const KeyPos pos = queue.front();
        queue.pop_front();
        // Move virtual cursor directly to the typed key and pulse Confirm (0x800).
        vm_write16(terminal + 0x5C94u, pos.col);
        vm_write16(terminal + 0x5C96u, pos.row);
        vm_write16(terminal + 0x5C98u, uint16_t(-1));
        vm_write16(terminal + 0x5C9Au, 0);
        const uint32_t orig_c0 = vm_read32(system + 0x1B0C0u);
        const uint32_t orig_c8 = vm_read32(system + 0x1B0C8u);
        vm_write32(system + 0x1B0C0u, orig_c0 & ~0xFu);
        vm_write32(system + 0x1B0C8u, orig_c8 | 0x800u);
        CV_TERMINAL_MAIN_FN(ctx);
        vm_write32(system + 0x1B0C0u, orig_c0);
        vm_write32(system + 0x1B0C8u, orig_c8);
        return;
    }
#endif
    CV_TERMINAL_MAIN_FN(ctx);
}

inline void register_hook() {
    if (enabled()) {
        ppu_register_function(CV_TERMINAL_MAIN_ADDR, terminal_main_hook);
    }
}

} // namespace cv_terminal_keyboard
