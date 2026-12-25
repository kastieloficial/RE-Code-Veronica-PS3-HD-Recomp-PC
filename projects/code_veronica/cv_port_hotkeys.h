#pragma once
/* The port's keyboard shortcuts (F2, F6..F10), which the player may move to
 * other keys on the launcher's Shortcuts page. The launcher and the game share
 * one process: the launcher sets the keys (load and every change) and the
 * game's handlers read them here. Controller chords never change. */
#include <atomic>
#include <algorithm>

namespace cv_port_hotkeys {
enum Id { TITLE, MENU, ITEMS, MAPS, SRT, TEXTURES, SHOT, FREEZE, CAMERA, COUNT };
/* VK_F2, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, 0 of the number row, the "-" key (no <windows.h> needed here) */
constexpr int k_default[COUNT] = { 0x71, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x30, 0xBD };
/* the cv_launcher.ini keys, in [atalhos_teclado] */
constexpr const wchar_t* k_ini[COUNT] = { L"titulo", L"launcher", L"itens", L"mapas", L"srt", L"texturas", L"captura", L"inimigos_parados", L"camera_livre" };
inline std::atomic<int> g_key[COUNT] = { {k_default[0]}, {k_default[1]}, {k_default[2]}, {k_default[3]}, {k_default[4]}, {k_default[5]}, {k_default[6]}, {k_default[7]}, {k_default[8]} };

inline int get(int id) { return id >= 0 && id < COUNT ? g_key[id].load(std::memory_order_relaxed) : 0; }
inline bool is(int id, unsigned vk) { return vk != 0 && int(vk) == get(id); }
/* which shortcut uses this key, or -1 */
inline int find(unsigned vk) { for (int i = 0; i < COUNT; i++) if (is(i, vk)) return i; return -1; }
/* letters, digits, the numeric keypad and punctuation: keys that type into a text box */
inline bool typable(unsigned vk) { return (vk >= 0x30 && vk <= 0x5A) || (vk >= 0x60 && vk <= 0x6F) || (vk >= 0xBA && vk <= 0xE2) || vk == 0x20; }
inline void set(int id, int vk) { if (id >= 0 && id < COUNT) g_key[id].store(vk > 0 && vk < 256 ? vk : k_default[id], std::memory_order_relaxed); }
}

/* The screenshot key, read by the game window (libs/video/rsx_d3d12_backend.c). */
extern "C" volatile long g_rsx_shot_key;
