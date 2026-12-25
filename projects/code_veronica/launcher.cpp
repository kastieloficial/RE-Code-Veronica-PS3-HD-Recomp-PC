/*
 * Code Veronica launcher: the window shown before the game starts.
 *
 * Five pages -- Inicio (display mode, render resolution, anti-aliasing), Jogo
 * (game folder, licence .rap), Controles (keyboard and controller
 * mapping), Patches and Avancado (language, shader cache) -- drawn with GDI+ in
 * the Resident Evil palette, in Portuguese, English, Spanish or Japanese
 * (launcher_i18n.h). Every change is written to
 * cv_launcher.ini beside the executable at once; "Jogar" turns the settings
 * into the environment the runtime reads (RES_SCALE, WINDOW_MODE, PS3_VFS_ROOT,
 * PS3_RAP_DIR, PS3_DEV_FLASH, PAD_BTNMAP, PAD_KEYMAP) and hands back the
 * EBOOT.elf path. CV_NO_LAUNCHER=1 skips it.
 *
 * Images come from RCDATA resources (launcher_art/), optional: a build
 * without them draws plain panels.
 */
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "cv_enhanced_settings.h"
#include "cv_combat_hud.h"
#include "cv_manual_reload.h"
#include "cv_quick_select.h"
#include "quick_i18n.h"
#include "cv_shader_i18n.h"
#include "quick_edit_text.h"
#include "cv_enhanced_i18n.h"
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <set>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <mutex>
#include "pad_phys.h"
#include "../../libs/video/rsx_render_optimizations.h"
#include "pad_map.h"
#include "analog_bindings.h"
#include "analog_i18n.h"
#include "launcher_i18n.h"
#include "cv_door_skip_i18n.h"
#include "cv_renderer_text.h"
#include "cv_original_language.h"
#include "cv_native_language_overlay.h"
#include "launcher_design_i18n.h"
#include "launcher_stats_i18n.h"
#include "launcher_buttons_i18n.h"
#include "launcher_maps_i18n.h"
#include "launcher_discord_i18n.h"
#include "cv_custom_cursor.h"
#include "cv_trophies.h"
#include "cv_trophy_popup.h"
#include "cv_trophy_i18n.h"
#include <map>
#include "patch_files.h"
#include "cv_version.h"
#include "cv_srt.h"
#include "cv_srt_layout.h"
#include "launcher_srt_layout_i18n.h"
#include "cv_srt_i18n.h"
#include "cv_ghost_i18n.h"
#include "cv_ghost_load.h"
#include "cv_launcher_controls.h"
#include "log_viewer.h"
#include "cv_test_tools.h"
#include "cv_title_return.h"
#include "cv_item_menu.h"
#include "cv_save_library.h"
#include "cv_keycap_style.h"
#include "cv_retired_skins.h"
#include "cv_port_glyphs.h"
#include "cv_port_modal.h"
#include "cv_cheats.h"
#include "cv_texture_export.h"
#include "cv_texture_paths.h"
#include "../../libs/video/rsx_texture_pack.h"
#include "cv_updater.h"
#include "cv_launcher_cache.h"
#include "launcher_update_i18n.h"
#include "cv_port_hotkeys.h"
#include "cv_hotkey_text.h"
#include <thread>
#include <memory>

/* button_icons.cpp: the keycaps' short labels and font, shared with the game. */
std::wstring cv_key_cap_label(int vk);
const wchar_t* cv_key_cap_font(void);

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace fs = std::filesystem;
using namespace Gdiplus;

/* runtime hooks for the live options menu (rsx_d3d12_backend.c, cellPad.c) */
extern "C" {
void  rsx_win_set_window_mode(int mode);
void  rsx_win_set_monitor(const char* device);
void  rsx_win_set_res_scale(float f);
void  rsx_win_set_aa(int mode);
void  rsx_win_set_color_adjust(int brightness, int contrast);
void  rsx_win_set_saturation(int saturation);
void  rsx_win_set_sharpness(int pct);
void  rsx_win_set_vsync(int on);
void  rsx_win_set_vblank_target(int hz);
void  rsx_win_set_fps_cap(int hz);
void  cv_set_fps_cap(float hz);
void  cv_set_vblank_hz(double hz);
void  rsx_win_set_frame_pace(int hz);
void  rsx_win_close(void);
void* rsx_win_window(void);
extern void (*g_rsx_menu_hook)(void);
extern void (*g_rsx_key_hook)(unsigned vk);
extern "C" void rsx_win_request_screenshot(void);
extern int g_pad_shortcut_chords;
void  perf_overlay_toast(const wchar_t* text, int on);
void  cv_focus_pause_enable(int on);               /* cv_focus_pause.cpp */
void  cv_focus_pause_label(const wchar_t* text);
void  cv_focus_pause_toggle(void);
void  cv_focus_pause_set_manual(int on);
void  texpack_flags_changed(void);
void  cellpad_set_map(const int* btn, const int* key);
void  ps3_patch_set(const char* name, int on);
int   ps3_patch_writes(const char* id, const char* spec, int on);
}
namespace {
static bool opt30_comparison() {return rsx_opt30_parse(std::getenv("CV30_OPTIMIZATIONS"))>=0;}


/* ---------------------------------------------------------------- palette */
/* The redesign: accent red #d6082e, ivory text, dim #8f877c, hairlines at
 * rgba(225,214,200,.14). The fills are semi-opaque: the UI is drawn on a
 * transparent layer over the background plate and its drifting letters. */
const Color C_BG(255,16,16,18),C_SIDE(235,10,8,9),C_PANEL(235,14,10,11),
 C_LINE(36,225,214,200),C_TEXT(255,236,229,216),C_DIM(255,194,184,171),C_LABEL(255,194,184,171),
 C_RED(255,214,8,46),C_RED_HI(255,240,70,92),C_HOVER(20,255,255,255),
 C_FIELD(9,255,255,255),C_FIELD_BD(97,225,214,200),C_OK(255,120,192,140);

/* The versions this port is built for, one executable each, side by side
 * (cv_version.h, build-release-jp.cmd). The launcher of either accepts both:
 * a folder of the other version starts that version's executable, which
 * reads the same settings and starts at once. */
/* elf_sha1_alt: a second accepted ELF with the same code. The Japanese
 * NPJB00135 comes as a free-licence EBOOT (CONTENT00DISCPKG, whose data names
 * the Revival Selection disc BLJM60372) and the paid PSN one (CONTENT0000DLPKG,
 * needs a .rap). Decrypted, they are the same size with the same program
 * headers and code; only the 9-byte title string at file offset 0x864664
 * (data, past the code range) reads "BLJM60372" or "NPJB00135". */
struct GameVersion { const wchar_t* code; const char* elf_sha1; const wchar_t* exe; const wchar_t* name; const char* elf_sha1_alt; };
const GameVersion k_versions[] = {
    { L"NPEB00553", "d0c9d3ab3a5ed12c80ab77fe73fa58d464083fa1", L"CodeVeronicaPort.exe",
      L"Resident Evil Code: Veronica X (PSN)", nullptr },
    { L"NPUB30467", "93d060e5019d877df39cd091c28efff920b98e49", L"CodeVeronicaPort_US.exe",
      L"Resident Evil Code: Veronica X (PSN US)", nullptr },
    { L"NPJB00135", "ad17bbfadf23937480ba0330616262e595dfaa78", L"CodeVeronicaPort_JP.exe",
      L"BIOHAZARD CODE: Veronica Kanzenban (PSN)", "846f0f8c2c432aa3d5f14ae67f84f4a28f6be9c5" },
};
const wchar_t* GAME_CODE = L"" CV_TITLE_ID;
/* The text that names the compatible versions in the strings, replaced by
 * the one found where a message is about a particular folder. */
const wchar_t* CODES_TOKEN = L"NPEB00553 / NPJB00135 / NPUB30467";
const GameVersion* version_of(const std::wstring& code)
{
    for (const GameVersion& v : k_versions) if (code == v.code) return &v;
    return nullptr;
}
const GameVersion& own_version() { return *version_of(GAME_CODE); }
/* The executable for another version, beside this one; empty if absent. */
std::wstring sibling_exe(const GameVersion& v)
{
    wchar_t self[MAX_PATH]; GetModuleFileNameW(NULL, self, MAX_PATH);
    std::filesystem::path regional(v.exe);
    const std::filesystem::path p = std::filesystem::path(self).parent_path() / regional;
    std::error_code ec;
    return std::filesystem::exists(p, ec) ? p.wstring() : L"";
}
std::wstring folder_code();   /* the chosen folder's TITLE_ID, defined below */
std::wstring with_code(std::wstring m, const std::wstring& code)
{
    for (size_t at; (at = m.find(CODES_TOKEN)) != std::wstring::npos; )
        m.replace(at, wcslen(CODES_TOKEN), code);
    return m;
}

/* ---------------------------------------------------------------- language */
int g_lang = LANG_PT;        /* the language shown */
int g_lang_pick = -1;        /* the choice: -1 = Sistema (follow Windows), else a Lang */
/* The port's shortcuts the player moved (cv_port_hotkeys.h): a text that names "F6" names the chosen key
 * instead. One pass over the text, so moved keys never chain (F6 -> F7 -> ...); "F5" and the others stay. */
unsigned g_hk_gen = 1;   /* bumped when a shortcut changes: the cached texts are rebuilt */
bool hk_moved() { for (int i = 0; i < cv_port_hotkeys::COUNT; i++) if (cv_port_hotkeys::get(i) != cv_port_hotkeys::k_default[i]) return true; return false; }
std::wstring hk_rewrite(const wchar_t* t)
{
    std::wstring out; const size_t n = wcslen(t); out.reserve(n + 8);
    for (size_t i = 0; i < n; ) {
        if (t[i] == L'F' && (i == 0 || !iswalnum(t[i - 1])) && i + 1 < n && iswdigit(t[i + 1])) {
            size_t len = 2; int v = t[i + 1] - L'0';
            if (i + 2 < n && iswdigit(t[i + 2])) { v = v * 10 + (t[i + 2] - L'0'); len = 3; }
            if (i + len >= n || !iswalnum(t[i + len])) {
                int moved = -1;
                for (int k = 0; k < cv_port_hotkeys::COUNT; k++) if (cv_port_hotkeys::k_default[k] == 0x70 + v - 1) moved = k;
                if (moved >= 0 && cv_port_hotkeys::get(moved) != cv_port_hotkeys::k_default[moved]) { out += cv_key_cap_label(cv_port_hotkeys::get(moved)); i += len; continue; }
            }
        }
        out += t[i++];
    }
    return out;
}
const wchar_t* T_pads(int id);
const wchar_t* T(int id) {
    const wchar_t* t = T_pads(id);
    if (!hk_moved() || !wcschr(t, L'F')) return t;
    static std::wstring texts[LANG_COUNT][S_COUNT]; static unsigned gens[LANG_COUNT][S_COUNT];
    if (gens[g_lang][id] != g_hk_gen) { texts[g_lang][id] = hk_rewrite(t); gens[g_lang][id] = g_hk_gen; }
    return texts[g_lang][id].c_str();
}
const wchar_t* T_pads(int id) {
    /* Controller hints name every pad, whatever is connected: "R1+R2+L1+L2+□"
     * becomes "PlayStation: R1+R2+L1+L2+□ · Xbox: RB+RT+LB+LT+X · Switch: R+ZR+L+ZL+Y". */
    const wchar_t* original=k_str[g_lang][id];
    if(!wcsstr(original,L"R1+R2+L1+L2+")&&!wcsstr(original,L"L1/R1")&&!wcsstr(original,L"/A")&&!wcsstr(original,L"/X"))return original;
    static std::wstring hints[LANG_COUNT][S_COUNT];
    auto& hint=hints[g_lang][id];
    if(hint.empty()) {
        hint=original;
        const wchar_t* ps[]={L"R1+R2+L1+L2+L3",L"R1+R2+L1+L2+R3",L"R1+R2+L1+L2+△",L"R1+R2+L1+L2+○",L"R1+R2+L1+L2+✕",L"R1+R2+L1+L2+□",L"L1/R1",L"✕/A",L"□/X"};
        const wchar_t* xb[]={L"RB+RT+LB+LT+LS",L"RB+RT+LB+LT+RS",L"RB+RT+LB+LT+Y",L"RB+RT+LB+LT+B",L"RB+RT+LB+LT+A",L"RB+RT+LB+LT+X",L"LB/RB",L"A",L"X"};
        const wchar_t* sw[]={L"R+ZR+L+ZL+LS",L"R+ZR+L+ZL+RS",L"R+ZR+L+ZL+X",L"R+ZR+L+ZL+A",L"R+ZR+L+ZL+B",L"R+ZR+L+ZL+Y",L"L/R",L"B",L"Y"};
        const wchar_t* ps_name[]={nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,L"✕",L"□"};
        for(int i=0;i<9;i++)for(size_t at=0;(at=hint.find(ps[i],at))!=std::wstring::npos;){
            const std::wstring both=L"PlayStation: "+std::wstring(ps_name[i]?ps_name[i]:ps[i])+L" · Xbox: "+xb[i]+L" · Switch: "+sw[i];
            hint.replace(at,wcslen(ps[i]),both);at+=both.size();
        }
    }
    return hint.c_str();
}

/* Windows' display language -> ours; anything we lack shows in English. */
int system_lang()
{
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_PORTUGUESE: return LANG_PT;  case LANG_SPANISH: return LANG_ES;
    case LANG_JAPANESE:   return LANG_JA;  case LANG_FRENCH:  return LANG_FR;
    case LANG_GERMAN:     return LANG_DE;  case LANG_ITALIAN: return LANG_IT;
    case LANG_POLISH:     return LANG_PL;  case LANG_TURKISH: return LANG_TR;
    case LANG_ARABIC:     return LANG_AR;  case LANG_CHINESE: return LANG_ZH;
    case LANG_KOREAN:     return LANG_KO;  case LANG_RUSSIAN: return LANG_RU;
    default:              return LANG_EN;
    }
}
void set_lang_pick(int pick)
{
    g_lang_pick = pick;
    g_lang = pick < 0 ? system_lang() : pick;
    /* The Recomp Settings menu inside the game does not follow this language:
     * see refresh_game_menu_language(). */
}
std::wstring Tf(int id, int n)                   /* a text with one %d */
{
    wchar_t b[256]; swprintf(b, 256, T(id), n); return b;
}
/* Font families for a language. Georgia and Segoe UI cover Latin and
 * Cyrillic; Segoe UI also Arabic; Japanese, Chinese and Korean use the
 * system's faces for them (the first one installed wins). */
/* Roboto (Regular and Bold) ships inside the exe as RCDATA (launcher_art/roboto_*.ttf, Apache 2.0)
 * and is the interface face for the Latin and Cyrillic languages. It lives in a private collection:
 * a FontFamily for it must be built with ui_fc(name). Missing glyphs (the arrows) fall back to the
 * system's fonts as usual. */
Gdiplus::PrivateFontCollection* ui_collection()
{
    static Gdiplus::PrivateFontCollection* pfc = []() -> Gdiplus::PrivateFontCollection* {
        auto* c = new Gdiplus::PrivateFontCollection;
        int added = 0;
        for (const char* name : { "ROBOTO_REGULAR", "ROBOTO_BOLD" }) {
            HRSRC r = FindResourceA(NULL, name, MAKEINTRESOURCEA(10));
            if (!r) continue;
            void* p = LockResource(LoadResource(NULL, r));
            const DWORD sz = SizeofResource(NULL, r);
            if (p && sz && c->AddMemoryFont(p, INT(sz)) == Gdiplus::Ok) added++;
        }
        if (!added || c->GetFamilyCount() < 1) { delete c; return nullptr; }
        return c; }();
    return pfc;
}
const wchar_t* const UI_SANS = L"Roboto";
bool ui_sans_ok() { return ui_collection() != nullptr; }
/* The collection a family name needs: the private one for Roboto, else the system's (null). */
const Gdiplus::FontCollection* ui_fc(const wchar_t* name) { return name && wcscmp(name, UI_SANS) == 0 ? ui_collection() : nullptr; }
/* A font's family, safely. Font::GetFamily hands out the family without a reference of its own, and
 * the FontFamily's destructor then releases it: harmless for installed fonts, but it destroys a
 * family of the private collection (Roboto), and the next font of it breaks the process. So the name
 * is read through the flat API and the family comes from a cache of families that live forever. */
struct FontPeek : Gdiplus::Font { static Gdiplus::GpFont* native(const Gdiplus::Font& f) { return static_cast<const FontPeek&>(f).nativeFont; } };
std::wstring font_family_name(const Gdiplus::Font& f)
{
    Gdiplus::GpFontFamily* nf = nullptr; WCHAR nm[LF_FACESIZE] = {};
    if (Gdiplus::DllExports::GdipGetFamily(FontPeek::native(f), &nf) == Gdiplus::Ok && nf)
        Gdiplus::DllExports::GdipGetFamilyName(nf, nm, LANG_NEUTRAL);
    return nm;
}
const Gdiplus::FontFamily& family_of(const Gdiplus::Font& f)
{
    static std::map<std::wstring, std::unique_ptr<Gdiplus::FontFamily>> cache;
    const std::wstring name = font_family_name(f);
    auto& slot = cache[name];
    if (!slot) {
        slot = std::make_unique<Gdiplus::FontFamily>(name.c_str(), ui_fc(name.c_str()));
        if (slot->GetLastStatus() != Gdiplus::Ok) slot.reset(Gdiplus::FontFamily::GenericSansSerif()->Clone());
    }
    return *slot;
}
const wchar_t* family(bool serif, int lang)
{
    static const wchar_t* const ja_sans[] = { L"Yu Gothic UI", L"Meiryo UI", L"Meiryo", L"MS UI Gothic", nullptr };
    static const wchar_t* const ja_serif[] = { L"Yu Mincho", L"MS Mincho", L"Yu Gothic UI", L"Meiryo", nullptr };
    static const wchar_t* const zh[] = { L"Microsoft YaHei UI", L"Microsoft YaHei", L"SimHei", L"SimSun", nullptr };
    static const wchar_t* const ko[] = { L"Malgun Gothic", L"Gulim", L"Dotum", nullptr };
    const wchar_t* const* list = nullptr;
    if (lang == LANG_JA) list = serif ? ja_serif : ja_sans;
    else if (lang == LANG_ZH) list = zh;
    else if (lang == LANG_KO) list = ko;
    else if (lang == LANG_AR) return L"Segoe UI";
    else return serif ? L"Georgia" : (ui_sans_ok() ? UI_SANS : L"Segoe UI");
    for (int i = 0; list[i]; i++) { FontFamily f(list[i]); if (f.IsAvailable()) return list[i]; }
    return L"Segoe UI";
}
const int W = 1280, H = 880, SIDE = 224;

/* ---------------------------------------------------------------- settings */

static const wchar_t* ptbr_ui(int column) {
 static const wchar_t* const rows[LANG_COUNT][4]={
{L"Textos do jogo",L"Original",L"Portugu\u00eas (Brasil)",L"Vers\u00f5es europeia e americana. Reinicie o jogo para aplicar."},
{L"Game text",L"Original",L"Portugu\u00eas (Brasil)",L"European and American versions. Restart the game to apply."},
{L"Textos del juego",L"Original",L"Portugu\u00eas (Brasil)",L"Versiones europea y americana. Reinicia el juego para aplicar."},
{L"\u30b2\u30fc\u30e0\u306e\u30c6\u30ad\u30b9\u30c8",L"\u30aa\u30ea\u30b8\u30ca\u30eb",L"Portugu\u00eas (Brasil)",L"\u6b27\u5dde\u7248\u3068\u7c73\u56fd\u7248\u306b\u5bfe\u5fdc\u3002\u9069\u7528\u3059\u308b\u306b\u306f\u30b2\u30fc\u30e0\u3092\u518d\u8d77\u52d5\u3057\u3066\u304f\u3060\u3055\u3044\u3002"},
{L"Textes du jeu",L"D\u2019origine",L"Portugu\u00eas (Brasil)",L"Versions europ\u00e9enne et am\u00e9ricaine. Relancez le jeu pour appliquer."},
{L"Spieltexte",L"Original",L"Portugu\u00eas (Brasil)",L"Europ\u00e4ische und amerikanische Version. Zum Anwenden das Spiel neu starten."},
{L"Testi di gioco",L"Originale",L"Portugu\u00eas (Brasil)",L"Versioni europea e americana. Riavvia il gioco per applicare."},
{L"Teksty gry",L"Oryginalne",L"Portugu\u00eas (Brasil)",L"Wersje europejska i ameryka\u0144ska. Uruchom gr\u0119 ponownie, aby zastosowa\u0107."},
{L"Oyun metinleri",L"Orijinal",L"Portugu\u00eas (Brasil)",L"Avrupa ve Amerika s\u00fcr\u00fcmleri. Uygulamak i\u00e7in oyunu yeniden ba\u015flat\u0131n."},
{L"\u0646\u0635\u0648\u0635 \u0627\u0644\u0644\u0639\u0628\u0629",L"\u0627\u0644\u0623\u0635\u0644\u064a\u0629",L"Portugu\u00eas (Brasil)",L"\u0644\u0644\u0646\u0633\u062e\u062a\u064a\u0646 \u0627\u0644\u0623\u0648\u0631\u0648\u0628\u064a\u0629 \u0648\u0627\u0644\u0623\u0645\u0631\u064a\u0643\u064a\u0629. \u0623\u0639\u062f \u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0644\u0639\u0628\u0629 \u0644\u062a\u0637\u0628\u064a\u0642 \u0627\u0644\u062a\u063a\u064a\u064a\u0631."},
{L"\u6e38\u620f\u6587\u672c",L"\u539f\u7248",L"Portugu\u00eas (Brasil)",L"\u652f\u6301\u6b27\u6d32\u7248\u548c\u7f8e\u6d32\u7248\u3002\u91cd\u542f\u6e38\u620f\u540e\u751f\u6548\u3002"},
{L"\uac8c\uc784 \ud14d\uc2a4\ud2b8",L"\uc6d0\ubcf8",L"Portugu\u00eas (Brasil)",L"\uc720\ub7fd\ud310\uacfc \ubbf8\uad6d\ud310\uc744 \uc9c0\uc6d0\ud569\ub2c8\ub2e4. \uc801\uc6a9\ud558\ub824\uba74 \uac8c\uc784\uc744 \ub2e4\uc2dc \uc2dc\uc791\ud558\uc138\uc694."},
{L"\u0422\u0435\u043a\u0441\u0442\u044b \u0438\u0433\u0440\u044b",L"\u041e\u0440\u0438\u0433\u0438\u043d\u0430\u043b",L"Portugu\u00eas (Brasil)",L"\u0415\u0432\u0440\u043e\u043f\u0435\u0439\u0441\u043a\u0430\u044f \u0438 \u0430\u043c\u0435\u0440\u0438\u043a\u0430\u043d\u0441\u043a\u0430\u044f \u0432\u0435\u0440\u0441\u0438\u0438. \u041f\u0435\u0440\u0435\u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u0438\u0433\u0440\u0443 \u0434\u043b\u044f \u043f\u0440\u0438\u043c\u0435\u043d\u0435\u043d\u0438\u044f."}
 }; return rows[g_lang][column];
}

std::vector<std::wstring> game_text_choices(bool european){
    std::vector<std::wstring> items={ptbr_ui(1),ptbr_ui(2)};
    if(european)for(int lang:{LANG_EN,LANG_FR,LANG_DE,LANG_IT,LANG_ES})items.push_back(k_lang_name[lang]);
    return items;
}
struct Settings {
    int game_text_ptbr=0;
    int original_language=0; // Automatic preserves the English system-language default
    int mode = 0;          /* 0 janela, 1 sem borda, 2 tela cheia */
    std::wstring monitor;  /* empty = primary monitor, else \\.\DISPLAYn */
    int res = 1;           /* index into k_res */
    int aa = 0;            /* anti-aliasing: 0 off, 1 FXAA, 2 SMAA */
    int frame_generation = 0; /* opt-in FSR 3.1, restart required */
    int vsync = 1;         /* on by default in all FPS modes, never with frame generation; switches live */
    int frame_pace = 0;    /* precise frame pacing (even present slots), off with frame generation; switches live */
    int pose_device = 0; /* CPU default; GPU compute requires restart, 60 FPS only */
    int fps = 11;          /* index into k_fps_caps: 0=30, 1=60, ..., 11=unlimited (default) */
    int brightness = 0;   /* -80..80, zero leaves the image unchanged */
    int contrast = 100;   /* 50..180 percent */
    int saturation = 100; /* 0..200 percent */
    int sharpness = 0;    /* FSR 1 RCAS, 0..100 percent in steps of 10; 0 off */
    bool enhancements[12] = {}; // opt-in; applied at the next game start
    bool patch[8] = {};    /* k_patches on/off */
    int door_skip_mode = 0;/* 0 off, 1 classic, 2 fast, 3 supreme (mutually exclusive) */
    int layout = 2;        /* button icons: 0 PlayStation, 1 Xbox, 2 automatic, 3 keyboard, 4 Nintendo Switch */
    int rumble = 100;      /* vibration strength, percent (PAD_RUMBLE_SCALE): 0 off .. 200 */
    bool overlay = false;  /* the performance overlay (rsx_perf_overlay.h) */
    int overlay_items = 3; /* bits of k_overlay_items: FPS and frame time */
    int overlay_corner = 1, overlay_layout = 0;   /* 0 tl, 1 tr, 2 bl, 3 br; 0 a row, 1 a column */
    int overlay_size = 1, overlay_text_only = 0;  /* 0 small, 1 medium, 2 large; 1: no box behind the numbers */
    int shader_compiler=0; // 0 DXC default, 1 FXC compatibility; restart required
    int renderer=0;        // 0 DirectX 12 (default), 1 DirectX 11 (experimental); restart required
    bool shader_opt[6] = { true, true, true, true, true, true };   /* k_shader_opts, Desempenho page */
    std::wstring tex_dir;              /* texture mods (Mods page); empty: "mods/textures" beside the exe */
    std::wstring tex_dump_dir;         /* where dumps go; empty: <tex_dir>\<version>\dump */
    std::wstring skin_dir;             /* character skins (Mods page); empty: "mods/skins" beside the exe */
    bool tex_replace = false, tex_dump = false, tex_dump_all = false, tex_dds = false;
    bool test_tools=false; // optional experimental map window, off by default
    int music_volume=100,sfx_volume=100,voice_volume=100;
    bool battle_unlocked=false;
    bool film_filter=true;
    bool dynamic_shadows=true;
    bool no_letterbox=false;   /* CV_NO_LETTERBOX: no black bars in the 3D cutscenes */
    bool combat_hud=false;
    bool manual_reload=false;cv_quick::Config quick;
    int reload_key='R',reload_button=1;
    bool trophies=true,trophy_notifications=true;
    int trophy_corner=1;
    bool focus_pause=false; // replaced by manual pause hotkey (pause_key / pause_button)
    int pause_key = VK_F1;  // keyboard hotkey to pause/resume the game (0 = none)
    int pause_button = -1;  // controller button to pause/resume the game (-1 = none)
    bool items_menu=false; // F6 item menu in the game (cv_item_menu.cpp), off by default
    bool check_updates=true; // look for a newer GitHub release when the launcher opens (cv_updater.h)
    bool discord=true; // "Playing ..." on the player's Discord profile (cv_discord.cpp)
    bool anim_bg=true; // the launcher background's drifting letters move (launcher only, never while the game runs)
    int custom_cursor=cv_custom_cursor::STYLE_ASHFORD; // 0=Windows default, 1=Ashford Spear, 2=Umbrella, 3=Ruby, 4=Veronica
    bool srt=true;
    bool srt_parts[6]={false,false,false,false,false,false}; // name, health, time, stats, inventory, lrt
    bool srt_hits=false; // No-Damage / Hit counter in SRT panel
    bool srt_border=true;
    bool srt_free=true,srt_separate=true;
    int srt_inventory_scale=100,srt_main_x=0,srt_main_y=0,srt_inv_x=1000,srt_inv_y=0;
    int srt_enemies=0, srt_corner=0, srt_scale=100, srt_language=0, srt_opacity=70, srt_inventory_below=0, srt_window=0, srt_boss_bar=1; // 0 follow, 1 EN, 2 PT-BR; 3..13 other launcher languages
    bool ghost=false, ghost_practice=false, ghost_panel=true;
    int  ghost_corner=3, ghost_rows=4, ghost_panel_x=980, ghost_panel_y=780, ghost_figure=0, ghost_trail=0, ghost_opacity=100, ghost_panel_scale=100, ghost_panel_opacity=70, ghost_key_toggle=VK_F3, ghost_key_mode=VK_F4, ghost_key_rerec=VK_F11, ghost_key_power=VK_OEM_PLUS;
    std::wstring game, rap, fw, saves;
    std::wstring region_game[3],region_rap[3];int region_selected=0;
    std::wstring patch_dir;                 /* patch files (patch_files.h) */
    std::vector<std::string> patch_files_on; /* ids of the file patches turned on */
    int hotkey[cv_port_hotkeys::COUNT]={0x71,0x74,0x75,0x76,0x77,0x78,0x79};   /* the port's keyboard shortcuts (F2, F5..F10), [atalhos_teclado] */
    int key[PA_COUNT][PAD_KEY_SLOTS];   /* 0: empty; the first is what the game's icons show */
    int btn[PA_COUNT][PAD_BTN_SLOTS];   /* -1: empty */
};
/* What the performance overlay can show, in its order; the ids are
 * PERF_OVERLAY's. The frame time now rides with FPS: "ms" keeps its bit so
 * saved settings still line up, but it has no box of its own. */
const struct { const char* id; const wchar_t* name; } k_overlay_items[] = {
    { "fps", L"FPS" }, { "ms", nullptr }, { "cpu", L"CPU" }, { "gpu", L"GPU" }, { "ram", L"RAM" }, { "vram", L"VRAM" },
    { "spu", L"SPU" }, { "rsx", L"RSX" }, { "ppu", L"PPU" }, { "graph", L"GRAPH" } };
const int NOVERLAY = sizeof k_overlay_items / sizeof k_overlay_items[0];
std::wstring overlay_item_label(int i) {
    if (i == 9) {
        static const wchar_t* const k[LANG_COUNT] = {
            L"Gr\u00e1fico", L"Graph", L"Gr\u00e1fico", L"\u30b0\u30e9\u30d5", L"Graphe", L"Graph", L"Grafico",
            L"Wykres", L"Grafik", L"\u0631\u0633\u0645 \u0628\u064a\u0627\u0646\u064a", L"\u56fe\u8868",
            L"\uadf8\ub798\ud504", L"\u0413\u0440\u0430\u0444\u0438\u043a"
        };
        return k[g_lang >= 0 && g_lang < LANG_COUNT ? g_lang : LANG_EN];
    }
    return k_overlay_items[i].name ? k_overlay_items[i].name : L"";
}
struct ResOpt { const wchar_t* name; const char* scale; };
const ResOpt k_res[] = {
    { L"480p (854x480)", "0.6667" }, { L"Nativa (720p)", "1" }, { L"1080p (1920x1080)", "1.5" },
    { L"1440p (2560x1440)", "2" }, { L"4K (3840x2160)", "3" } };
const char* k_mode_env[] = { "window", "borderless", "fullscreen" };
std::wstring res_name(int i) { return i == 1 ? T(S_RES_NATIVE) : k_res[i].name; }
std::wstring mode_name(int i) { return T(S_MODE_WINDOW + i); }
std::wstring aa_name(int i) { return T(S_AA_OFF + i); }
std::wstring renderer_name(int i) { return cv_renderer_text::get(g_lang, i == 1 ? cv_renderer_text::Dx11 : cv_renderer_text::Dx12); }
const wchar_t* renderer_label() { return cv_renderer_text::get(g_lang, cv_renderer_text::Label); }
std::wstring pose_device_name(int i){return T(i?S_POSE_GPU:S_POSE_CPU);}
bool frame_generation_allowed(){const char* d=getenv("CV_FPS_DIAGNOSTIC"),*p=getenv("CV_FSR_DIAGNOSTIC");return !(d&&!strcmp(d,"1"))||(p&&!strcmp(p,"1"));}
/* Present-slot rate for the precise frame pacing option: 0 = off (option off, FPS comparison, or frame generation running). */
static int frame_pace_target(const Settings&){return 0;}   /* precise frame pacing removed: VSync alone paces the presents */
int pose_device_override(){const char* d=std::getenv("CV_FPS_DIAGNOSTIC"),*p=std::getenv("CV_POSE_COMPUTE");return d&&std::strcmp(d,"1")==0&&p?(std::strcmp(p,"1")==0?1:0):-1;}
static constexpr int k_fps_caps[] = { 30, 60, 70, 80, 90, 100, 120, 144, 165, 180, 240, 1000 };
static constexpr int FPS_COUNT = int(sizeof(k_fps_caps) / sizeof(k_fps_caps[0]));
static constexpr int FPS_UNLIMITED_IDX = FPS_COUNT - 1;
static int fps_index_from_hz(int hz) {
    if (hz <= 0 || hz >= 1000) return FPS_UNLIMITED_IDX;
    for (int i = 0; i < FPS_COUNT; i++) if (k_fps_caps[i] == hz) return i;
    return 1;
}
std::wstring fps_unlocked_label(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Ilimitado", L"Unlimited", L"Ilimitado", L"\u7121\u5236\u9650", L"Illimit\u00e9",
        L"Unbegrenzt", L"Illimitato", L"Bez limitu", L"S\u0131n\u0131rs\u0131z",
        L"\u063a\u064a\u0631 \u0645\u062d\u062f\u0648\u062f", L"\u65e0\u9650\u5236",
        L"\ubb34\uc81c\ud55c", L"\u0411\u0435\u0437 \u043e\u0433\u0440\u0430\u043d\u0438\u0447\u0435\u043d\u0438\u0439"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
std::wstring fps_unlocked_note(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Sem limite de FPS: a l\u00f3gica continua em 30 Hz com interpola\u00e7\u00e3o; compat\u00edvel com VSync e FSR Frame Gen.",
        L"Uncapped FPS: game logic stays at 30 Hz with interpolation; works with VSync and FSR Frame Gen.",
        L"Sin l\u00edmite de FPS: la l\u00f3gica sigue a 30 Hz con interpolaci\u00f3n; compatible con VSync y FSR Frame Gen.",
        L"FPS\u4e0a\u9650\u306a\u3057\uff1a\u30b2\u30fc\u30e0\u30ed\u30b8\u30c3\u30af\u306f30 Hz+\u88dc\u9593\u306e\u307e\u307e\u3001VSync\u3084FSR\u30d5\u30ec\u30fc\u30e0\u751f\u6210\u306b\u5bfe\u5fdc\u3002",
        L"FPS illimit\u00e9s : la logique reste \u00e0 30 Hz avec interpolation ; compatible avec VSync et FSR Frame Gen.",
        L"Unbegrenzte FPS: Spiellogik bleibt bei 30 Hz mit Interpolation; kompatibel mit VSync und FSR Frame Gen.",
        L"FPS illimitati: la logica resta a 30 Hz con interpolazione; compatibile con VSync e FSR Frame Gen.",
        L"Bez limitu FPS: logika gry pozostaje w 30 Hz z interpolacj\u0105; dzia\u0142a z VSync i FSR Frame Gen.",
        L"S\u0131n\u0131rs\u0131z FPS: oyun mant\u0131\u011f\u0131 interpolasyonla 30 Hz kal\u0131r; VSync ve FSR Frame Gen ile uyumludur.",
        L"\u0625\u0637\u0627\u0631\u0627\u062a \u063a\u064a\u0631 \u0645\u062d\u062f\u0648\u062f\u0629: \u064a\u0628\u0642\u0649 \u0645\u0646\u0637\u0642 \u0627\u0644\u0644\u0639\u0628\u0629 \u0639\u0646\u062f 30 \u0647\u0631\u062a\u0632 \u0645\u0639 \u0627\u0644\u0627\u0633\u062a\u064a\u0641\u0627\u0621\u061b \u064a\u0639\u0645\u0644 \u0645\u0639 VSync \u0648FSR Frame Gen.",
        L"\u65e0\u5e27\u7387\u4e0a\u9650\uff1a\u6e38\u620f\u903b\u8f91\u4fdd\u6301 30 Hz \u63d2\u503c\uff1b\u652f\u6301 VSync \u548c FSR \u5e27\u751f\u6210\u3002",
        L"FPS \uc81c\ud55c \uc5c6\uc74c: \uac8c\uc784 \ub85c\uc9c1\uc740 30 Hz \ubcf4\uac04\uc73c\ub85c \uc720\uc9c0\ub418\uba70 VSync \ubc0f FSR \ud504\ub808\uc784 \uc0dd\uc131\uacfc \ud568\uaed8 \uc791\ub3d9\ud569\ub2c8\ub2e4.",
        L"\u0411\u0435\u0437 \u043e\u0433\u0440\u0430\u043d\u0438\u0447\u0435\u043d\u0438\u044f FPS: \u043b\u043e\u0433\u0438\u043a\u0430 \u043e\u0441\u0442\u0430\u0451\u0442\u0441\u044f 30 \u0413\u0446 \u0441 \u0438\u043d\u0442\u0435\u0440\u043f\u043e\u043b\u044f\u0446\u0438\u0435\u0439; \u0440\u0430\u0431\u043e\u0442\u0430\u0435\u0442 \u0441 VSync \u0438 FSR Frame Gen."
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
std::wstring fps_name(int i) {
    if (i <= 0) return T(S_FPS_ORIG);
    if (i == 1) return T(S_FPS_60_DIAG);
    if (i >= FPS_UNLIMITED_IDX) return fps_unlocked_label(g_lang);
    return std::to_wstring(k_fps_caps[i]) + L" FPS";
}
std::wstring monitor_field_label(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Monitor", L"Monitor", L"Monitor", L"\u30e2\u30cb\u30bf\u30fc", L"\u00c9cran",
        L"Monitor", L"Monitor", L"Monitor", L"Monit\u00f6r",
        L"\u0627\u0644\u0634\u0627\u0634\u0629", L"\u663e\u793a\u5668",
        L"\ubaa8\ub2c8\ud130", L"\u041c\u043e\u043d\u0438\u0442\u043e\u0440"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
std::wstring monitor_primary_default(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Prim\u00e1rio (padr\u00e3o)", L"Primary (default)", L"Principal (predeterminado)",
        L"\u30d7\u30e9\u30a4\u30de\u30ea\uff08\u65e2\u5b9a\uff09", L"Principal (par d\u00e9faut)",
        L"Prim\u00e4r (Standard)", L"Principale (predefinito)", L"G\u0142\u00f3wny (domy\u015blny)",
        L"Birincil (varsay\u0131lan)", L"\u0627\u0644\u0623\u0633\u0627\u0633\u064a\u0629 (\u0627\u0641\u062a\u0631\u0627\u0636\u064a)",
        L"\u4e3b\u663e\u793a\u5668\uff08\u9ed8\u8ba4\uff09", L"\uae30\ubcf8 \ubaa8\ub2c8\ud130(\uae30\ubcf8\uac12)",
        L"\u041e\u0441\u043d\u043e\u0432\u043d\u043e\u0439 (\u043f\u043e \u0443\u043c\u043e\u043b\u0447\u0430\u043d\u0438\u044e)"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
std::wstring monitor_primary_tag(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"(prim\u00e1rio)", L"(primary)", L"(principal)", L"\uff08\u30d7\u30e9\u30a4\u30de\u30ea\uff09",
        L"(principal)", L"(prim\u00e4r)", L"(principale)", L"(g\u0142\u00f3wny)", L"(birincil)",
        L"(\u0623\u0633\u0627\u0633\u064a\u0629)", L"\uff08\u4e3b\uff09", L"(\uae30\ubcf8)",
        L"(\u043e\u0441\u043d\u043e\u0432\u043d\u043e\u0439)"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
struct MonitorChoice {
    std::wstring device; /* empty = Primary (default), else \\.\DISPLAYn */
    std::wstring label;
};
std::vector<MonitorChoice> list_monitors() {
    std::vector<MonitorChoice> out;
    out.push_back({ L"", monitor_primary_default(g_lang) });
    /* Map GDI device name (\\.\DISPLAY1) -> friendly EDID model name via QueryDisplayConfig. */
    std::vector<std::pair<std::wstring, std::wstring>> friendly;
    UINT32 npaths = 0, nmodes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &npaths, &nmodes) == ERROR_SUCCESS && npaths > 0) {
        std::vector<DISPLAYCONFIG_PATH_INFO> paths(npaths);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(nmodes);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &npaths, paths.data(), &nmodes, modes.data(), nullptr) == ERROR_SUCCESS) {
            for (UINT32 i = 0; i < npaths; ++i) {
                DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
                src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
                src.header.size = sizeof(src);
                src.header.adapterId = paths[i].sourceInfo.adapterId;
                src.header.id = paths[i].sourceInfo.id;
                DISPLAYCONFIG_TARGET_DEVICE_NAME tgt{};
                tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
                tgt.header.size = sizeof(tgt);
                tgt.header.adapterId = paths[i].targetInfo.adapterId;
                tgt.header.id = paths[i].targetInfo.id;
                if (DisplayConfigGetDeviceInfo(&src.header) == ERROR_SUCCESS &&
                    DisplayConfigGetDeviceInfo(&tgt.header) == ERROR_SUCCESS &&
                    tgt.monitorFriendlyDeviceName[0]) {
                    friendly.push_back({ src.viewGdiDeviceName, tgt.monitorFriendlyDeviceName });
                }
            }
        }
    }
    struct EnumCtx {
        std::vector<MonitorChoice>* out;
        const std::vector<std::pair<std::wstring, std::wstring>>* friendly;
        int idx;
    } ctx{ &out, &friendly, 0 };
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hmon, HDC, LPRECT, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lp);
        MONITORINFOEXW mi{}; mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(hmon, &mi)) return TRUE;
        ++c->idx;
        std::wstring dev = mi.szDevice;
        std::wstring model;
        for (const auto& kv : *c->friendly) {
            if (_wcsicmp(kv.first.c_str(), dev.c_str()) == 0) { model = kv.second; break; }
        }
        if (model.empty()) model = L"Display " + std::to_wstring(c->idx);
        const int mw = mi.rcMonitor.right - mi.rcMonitor.left;
        const int mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
        /* Keep the label compact so model + full resolution always fit inside
         * the Display card dropdown without ellipsis trimming. */
        if (model.size() > 16) model = model.substr(0, 15) + L"\u2026";
        std::wstring lbl = model + L" (" + std::to_wstring(mw) + L"\u00d7" + std::to_wstring(mh) + L")";
        c->out->push_back({ dev, lbl });
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return out;
}
std::wstring monitor_current_label(const std::wstring& dev) {
    auto mons = list_monitors();
    if (!dev.empty()) {
        for (const auto& m : mons)
            if (_wcsicmp(m.device.c_str(), dev.c_str()) == 0) return m.label;
    }
    return mons[0].label;
}
std::wstring sharp_name(int i) { return i ? std::to_wstring(i * 10) + L"%" : T(S_AA_OFF); }

/* Game patches (projects/code_veronica/patches.json, lifted as switchable
 * sites): id = the runtime flag name. */
struct PatchOpt { const char* id; int title, desc, credit; };
const PatchOpt k_patches[] = {
    { "cv_door_skip", S_PATCH_DOOR_T, S_PATCH_DOOR_D, S_PATCH_DOOR_C },
    { "cv_skip_logos", S_PATCH_LOGO_T, S_PATCH_LOGO_D, S_PATCH_LOGO_C },   /* boot_skip.cpp */
    { "cv_infinite_health", S_CHEAT_HP_T, S_CHEAT_HP_D, S_PATCH_LOGO_C },
    { "cv_infinite_ammo", S_CHEAT_AMMO_T, S_CHEAT_AMMO_D, S_PATCH_LOGO_C },
    { "cv_one_hit_kill", S_CHEAT_OHK_T, S_CHEAT_OHK_D, S_PATCH_LOGO_C },
};
const int NPATCHES = sizeof k_patches / sizeof k_patches[0];
enum Enhancement { E_SMOOTH, E_INPUT, E_NOTICES, E_DOF, E_AMMO, E_HIDE, E_SKIP_TRANSITIONS, E_FAST_INVENTORY, E_HOLD_DOOR, E_INVENTORY_EDGES, E_TERMINAL_KEYBOARD, E_SKIP_CUTSCENES, E_COUNT };
static_assert(E_COUNT==sizeof(Settings::enhancements)/sizeof(bool),"one stored switch per enhancement");
/* E_SKIP_TRANSITIONS: cv_test_tools.cpp elevator_skip (the area 7 elevator goes straight to the chosen floor) and
 * submarine_skip (the area 1 / area 4 voyage is not played; the character is inside, at the panel) and lift_skip
 * (the area 8 lift, up and down) and cave_lift_skip (the area 7 cave lift: its call and its ride). */
const char* const enhancement_env[E_COUNT]={"CV_SMOOTH_ANIMATION","CV_INPUT_COMFORT","CV_SKIP_START_NOTICES","CV_DISABLE_DOF","CV_AMMO_READOUT","CV_HIDE_LAUNCHER","CV_SKIP_EVENTS","CV_FAST_INVENTORY","CV_HOLD_DOOR","CV_INVENTORY_EDGES","CV_TERMINAL_KEYBOARD","CV_SKIP_ALL_CUTSCENES"};
const wchar_t* const enhancement_keys[E_COUNT]={L"smooth_animation",L"input_comfort",L"skip_start_notices",L"disable_dof",L"ammo_readout",L"hide_launcher",L"skip_transitions",L"fast_inventory",L"hold_door",L"inventory_edges",L"terminal_keyboard",L"skip_all_cutscenes"};

/* Infinite health and ammunition: shown on the Inventario page, beside the
 * item menu, rather than with the game patches. */
bool is_cheat(int i) { return !strncmp(k_patches[i].id, "cv_infinite_", 12) || !strcmp(k_patches[i].id, "cv_one_hit_kill"); }

/* The SHADERS switches on the Desempenho page (read by the game at start):
 * the pipeline library (PSO_LIBRARY), loading the saved shaders while the
 * game runs or before it goes on (SHADER_PRELOAD), building new ones on the
 * shader workers (FP_ASYNC), loading the saved ones on several threads
 * (SHADER_PRELOAD_PARALLEL) and the note in the game's corner while they load
 * (SHADER_PRELOAD_NOTE, which the game reads again as it draws, so it changes
 * at once). All on by default. */
struct ShaderOpt { const wchar_t* key; int title, desc; };
const ShaderOpt k_shader_opts[] = {
    { L"cache_pipelines", S_SH_PSO_T, S_SH_PSO_D },
    { L"carregar_em_segundo_plano", S_SH_LOAD_T, S_SH_LOAD_D },
    { L"compilar_em_segundo_plano", S_SH_BUILD_T, S_SH_BUILD_D },
    { L"carregamento_paralelo", S_SH_PAR_T, S_SH_PAR_D },
    { L"mostrar_progresso", S_SH_NOTE_T, S_SH_NOTE_D },
    /* RSX_GPU_VFETCH: the vertex shader converts the guest's vertices. Off by
     * default until it has been through the whole game; read at start. */
    { L"vertices_na_gpu", S_VF_T, S_VF_D },
};
const int NSHADER_OPTS = sizeof k_shader_opts / sizeof k_shader_opts[0];

/* Actions shown on the Controles page. */
const int k_rows[] = { PA_CROSS, PA_CIRCLE, PA_SQUARE, PA_TRIANGLE, PA_L1, PA_R1, PA_L2, PA_R2,
                       PA_L3, PA_R3, PA_UP, PA_DOWN, PA_LEFT, PA_RIGHT, PA_SELECT, PA_START,
                       PA_LS_UP, PA_LS_DOWN, PA_LS_LEFT, PA_LS_RIGHT, PA_RS_UP, PA_RS_DOWN, PA_RS_LEFT, PA_RS_RIGHT };
const int NROWS = sizeof k_rows / sizeof k_rows[0];
const wchar_t* k_action_name[PA_COUNT] = {
    L"Cross", L"Circle", L"Square", L"Triangle", L"L1", L"R1", L"L2", L"R2", L"L3", L"R3",
    L"Select", L"Start", L"D-pad cima", L"D-pad baixo", L"D-pad esquerda", L"D-pad direita" };
/* Physical buttons, by icon set (icon_layout): PlayStation, Xbox, Switch. */
const wchar_t* k_pb_name[3][PB_COUNT] = {
    { L"Cross", L"Circle", L"Square", L"Triangle", L"L1", L"R1", L"L2", L"R2", L"L3", L"R3",
      L"Select", L"Start", L"D-pad cima", L"D-pad baixo", L"D-pad esquerda", L"D-pad direita", L"PS", L"Touchpad" },
    { L"A", L"B", L"X", L"Y", L"LB", L"RB", L"LT", L"RT", L"LS", L"RS",
      L"Back", L"Start", L"D-pad cima", L"D-pad baixo", L"D-pad esquerda", L"D-pad direita", L"Guide", L"-" },
    { L"B", L"A", L"Y", L"X", L"L", L"R", L"ZL", L"ZR", L"LS", L"RS",
      L"Minus", L"Plus", L"D-pad cima", L"D-pad baixo", L"D-pad esquerda", L"D-pad direita", L"Home", L"Capture" } };
/* The d-pad's and the PlayStation face buttons' names are translated; the rest are the buttons' own names. */
std::wstring face_name(int i){return cv_button_names::texts[std::clamp(int(g_lang),0,12)][i];}
std::wstring action_name(int a)
{
    if(a>=PA_LS_UP&&a<PA_COUNT)return cv_axis_name(g_lang,a-PA_LS_UP);
    if(a>=PA_CROSS&&a<=PA_TRIANGLE)return face_name(a-PA_CROSS);
    return (a >= PA_UP && a <= PA_RIGHT) ? T(S_DPAD_UP + (a - PA_UP)) : k_action_name[a];
}
std::wstring pb_name(int layout, int pb)
{
    if (pb < 0) return L"-";
    if(pb>=CV_AXIS_FIRST&&pb<CV_BINDING_COUNT)return cv_axis_name(g_lang,pb-CV_AXIS_FIRST);
    if(layout==0&&pb>=PB_SOUTH&&pb<=PB_NORTH)return face_name(pb-PB_SOUTH);   /* table order: Cross, Circle, Square, Triangle */
    return (pb >= PB_UP && pb <= PB_RIGHT) ? T(S_DPAD_UP + (pb - PB_UP)) : k_pb_name[layout][pb];
}

std::wstring ini_path()
{
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    return (fs::path(exe).parent_path() / L"cv_launcher.ini").wstring();
}
std::wstring ini_get(const wchar_t* sec, const wchar_t* key, const std::wstring& def)
{
    wchar_t buf[1024];
    GetPrivateProfileStringW(sec, key, def.c_str(), buf, 1024, ini_path().c_str());
    return buf[0] ? buf : def;   /* an empty saved value means "not chosen yet" */
}
void ini_set(const wchar_t* sec, const wchar_t* key, const std::wstring& v)
{
    const auto path = ini_path();
    /* A fresh profile must be Unicode too, otherwise Windows converts a
     * selected save path to the active code page and can lose characters. */
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        const wchar_t bom = 0xFEFF; DWORD written = 0;
        WriteFile(file, &bom, sizeof bom, &written, NULL);
        CloseHandle(file);
    }
    /* save_settings() writes every key on each change (about 170), and every
     * WritePrivateProfileString rewrites the whole file: that made each click
     * in the launcher take over 100 ms. Read first and write only a key whose
     * stored value differs; a missing key reads as the \x01 sentinel. */
    wchar_t current[1024];
    GetPrivateProfileStringW(sec, key, L"\x01", current, 1024, path.c_str());
    if (current[0] != L'\x01' && v == current) return;
    WritePrivateProfileStringW(sec, key, v.c_str(), path.c_str());
}
// Editable beside all regional executables; defaults are seeded only once.
const wchar_t* k_social_keys[]={L"github",L"youtube"};
const wchar_t* k_social_defaults[]={
    L"https://github.com/kastiellcontato-design/re-cvx-ps3recomp",
    L"https://www.youtube.com/@kastieloficial"};
void init_social_links()
{
    for(int i=0;i<2;i++){
        wchar_t value[2048];
        GetPrivateProfileStringW(L"social",k_social_keys[i],L"__missing__",value,2048,ini_path().c_str());
        if(std::wstring(value)==L"__missing__")ini_set(L"social",k_social_keys[i],k_social_defaults[i]);
    }
}
std::wstring social_url(int index)
{
    wchar_t value[2048];
    GetPrivateProfileStringW(L"social",k_social_keys[index],k_social_defaults[index],value,2048,ini_path().c_str());
    std::wstring url(value);
    // Only web links go to the browser; never execute a path or another scheme.
    if(url.empty()||url.find_first_of(L" \t\r\n\"")!=std::wstring::npos)return {};
    if(_wcsnicmp(url.c_str(),L"https://",8)&&_wcsnicmp(url.c_str(),L"http://",7))return {};
    const auto host=url.find(L"://")+3;
    if(host>=url.size()||url[host]==L'/'||url[host]==L'?'||url[host]==L'#')return {};
    return url;
}
std::wstring widen(const char* s) { return std::wstring(s, s + strlen(s)); }
std::wstring env_w(const char* n) { const char* e = getenv(n); return e ? fs::path(e).wstring() : L""; }

std::wstring find_rap(const std::wstring& dir, const std::wstring& code = GAME_CODE)
{
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) return L"";
    for (auto& e : fs::directory_iterator(dir, ec)) {
        std::wstring n = e.path().filename().wstring();
        if (n.find(code) != std::wstring::npos && e.path().extension() == L".rap")
            return e.path().wstring();
    }
    return L"";
}

std::wstring rap_for_game(const Settings& s, const std::wstring& code)
{
    std::error_code ec;
    if (!s.rap.empty() && fs::exists(s.rap, ec) && fs::path(s.rap).filename().wstring().find(code) != std::wstring::npos)
        return s.rap;
    for (const std::wstring& dir : { fs::path(s.rap).parent_path().wstring(), s.game, env_w("PS3_RAP_DIR") }) {
        const auto found = find_rap(dir, code);
        if (!found.empty()) return found;
    }
    return s.rap;  /* also allow a manually chosen licence with a renamed file */
}

/* Whether a game folder's EBOOT.BIN needs a .rap: its NPD licence is 1 or 2
 * (paid). The Japanese release comes both ways under the same NPJB00135 --
 * a free-licence one (3, CONTENT00DISCPKG) and a paid one (issue #32) -- so
 * the folder decides, not the region. No EBOOT.BIN (a decrypted EBOOT.elf
 * only) needs none. Only the header is read, and the answer is kept per
 * file and modification time: the library card asks on every paint. */
bool eboot_needs_rap(const std::wstring& folder)
{
    static std::map<std::wstring, std::pair<long long, bool>> cache;
    std::error_code ec;
    const fs::path bin = fs::path(folder) / L"USRDIR" / L"EBOOT.BIN";
    if (folder.empty() || !fs::is_regular_file(bin, ec)) return false;
    const long long stamp = (long long)fs::last_write_time(bin, ec).time_since_epoch().count();
    auto hit = cache.find(bin.wstring());
    if (hit != cache.end() && hit->second.first == stamp) return hit->second.second;
    bool needs = false;
    std::ifstream f(bin, std::ios::binary);
    std::vector<unsigned char> d(0x10000);
    f.read((char*)d.data(), (std::streamsize)d.size());
    d.resize((size_t)f.gcount());
    auto be32 = [&](size_t o) { return o + 4 <= d.size() ? (unsigned)d[o] << 24 | d[o+1] << 16 | d[o+2] << 8 | d[o+3] : 0u; };
    auto be64 = [&](size_t o) { return (unsigned long long)be32(o) << 32 | be32(o + 4); };
    if (be32(0) == 0x53434500) {                                  /* "SCE\0" */
        const unsigned long long ctrl = be64(0x58), len = be64(0x60);
        for (unsigned long long o = ctrl; o + 0x10 <= ctrl + len && o + 0x20 <= d.size(); ) {
            const unsigned type = be32((size_t)o), size = be32((size_t)o + 4);
            if (type == 3 && be32((size_t)o + 0x10) == 0x4E504400) {  /* "NPD\0" */
                const unsigned licence = be32((size_t)o + 0x18);
                needs = licence == 1 || licence == 2;
                break;
            }
            if (!size) break;
            o += size;
        }
    }
    cache[bin.wstring()] = { stamp, needs };
    return needs;
}

// Host-only regional library. Slots follow k_versions: EU, US, JP.
std::string sfo_field(const fs::path&,const char*);
int region_index(const std::wstring& id){for(int i=0;i<3;i++)if(id==k_versions[i].code)return i;return -1;}
void library_load(Settings& s){
 const std::wstring legacy_game=s.game,legacy_rap=s.rap;
 for(int i=0;i<3;i++){const std::wstring section=L"biblioteca_"+std::wstring(k_versions[i].code);s.region_game[i]=ini_get(section.c_str(),L"pasta",L"");s.region_rap[i]=ini_get(section.c_str(),L"rap",L"");}
 for(int i=0;i<3;i++)if(s.region_rap[i].empty()&&!legacy_rap.empty()&&fs::path(legacy_rap).filename().wstring().find(k_versions[i].code)!=std::wstring::npos)s.region_rap[i]=legacy_rap;
 const int legacy=region_index(widen(sfo_field(fs::path(legacy_game)/L"PARAM.SFO","TITLE_ID").c_str()));
 if(legacy>=0&&s.region_game[legacy].empty()){s.region_game[legacy]=legacy_game;if(legacy!=2)s.region_rap[legacy]=rap_for_game(s,k_versions[legacy].code);}
 const int chosen=region_index(ini_get(L"biblioteca",L"selecionada",legacy>=0?k_versions[legacy].code:GAME_CODE));
 s.region_selected=chosen>=0?chosen:0;
 if(s.region_game[s.region_selected].empty()&&legacy>=0)s.region_selected=legacy;
 if(!s.region_game[s.region_selected].empty()){s.game=s.region_game[s.region_selected];s.rap=s.region_rap[s.region_selected];}
}
void library_save(const Settings& s){
 ini_set(L"biblioteca",L"selecionada",k_versions[s.region_selected].code);
 for(int i=0;i<3;i++){const std::wstring section=L"biblioteca_"+std::wstring(k_versions[i].code);ini_set(section.c_str(),L"pasta",s.region_game[i]);ini_set(section.c_str(),L"rap",s.region_rap[i]);}
}

Settings load_settings()
{
    Settings s;
    s.mode   = _wtoi(ini_get(L"tela", L"modo", L"0").c_str());
    s.monitor = ini_get(L"tela", L"monitor", L"");
    s.res    = _wtoi(ini_get(L"tela", L"resolucao", L"1").c_str());
    s.aa     = _wtoi(ini_get(L"tela", L"antialias", L"0").c_str());
    {
        std::wstring hz_str = ini_get(L"tela", L"fps_hz", L"");
        if (!hz_str.empty()) {
            s.fps = fps_index_from_hz(_wtoi(hz_str.c_str()));
        } else {
            int legacy = std::clamp(_wtoi(ini_get(L"tela", L"fps", L"2").c_str()), 0, 2);
            s.fps = (legacy == 2) ? FPS_UNLIMITED_IDX : (legacy == 1 ? fps_index_from_hz(60) : 0);
        }
    }
    s.quick.on=_wtoi(ini_get(L"jogo",L"atalhos_equipamento",L"0").c_str())!=0;
    s.quick.key=std::clamp(_wtoi(ini_get(L"jogo",L"atalhos_tecla",L"86").c_str()),0,255);
    s.quick.button=std::clamp(_wtoi(ini_get(L"jogo",L"atalhos_botao",L"4").c_str()),-1,PB_COUNT-1);
    s.quick.edit_key=std::clamp(_wtoi(ini_get(L"jogo",L"atalhos_editar_tecla",L"70").c_str()),0,255);s.quick.edit_button=std::clamp(_wtoi(ini_get(L"jogo",L"atalhos_editar_botao",L"3").c_str()),-1,PB_COUNT-1);
    s.quick.confirm_key=std::clamp(_wtoi(ini_get(L"jogo",L"atalhos_confirmar_tecla",L"13").c_str()),0,255);s.quick.confirm_button=std::clamp(_wtoi(ini_get(L"jogo",L"atalhos_confirmar_botao",L"0").c_str()),-1,PB_COUNT-1);
    for(int d=0;d<4;d++){auto k=L"atalhos_direcao_"+std::to_wstring(d),i=L"atalhos_item_"+std::to_wstring(d);s.quick.keys[d]=std::clamp(_wtoi(ini_get(L"jogo",k.c_str(),std::to_wstring(s.quick.keys[d]).c_str()).c_str()),0,255);s.quick.items[d]=_wtoi(ini_get(L"jogo",i.c_str(),L"0").c_str());}
    s.reload_key=std::clamp(_wtoi(ini_get(L"jogo",L"recarga_tecla",L"82").c_str()),0,255);
    for(int i=0;i<cv_port_hotkeys::COUNT;i++){const int v=_wtoi(ini_get(L"atalhos_teclado",cv_port_hotkeys::k_ini[i],std::to_wstring(cv_port_hotkeys::k_default[i]).c_str()).c_str());s.hotkey[i]=v>0&&v<256?v:cv_port_hotkeys::k_default[i];}
    s.reload_button=std::clamp(_wtoi(ini_get(L"jogo",L"recarga_botao",s.region_selected==2?L"8":L"1").c_str()),-1,PB_COUNT-1);
    s.manual_reload=_wtoi(ini_get(L"jogo",L"recarga_manual",L"0").c_str())!=0;
    s.combat_hud=_wtoi(ini_get(L"jogo",L"hud_combate",L"0").c_str())!=0;
    s.game_text_ptbr=_wtoi(ini_get(L"jogo",L"texto_ptbr_teste",L"0").c_str())==1;
    for(int i=0;i<E_COUNT;i++)s.enhancements[i]=ini_get(L"enhancements",enhancement_keys[i],L"0")==L"1";
    s.original_language=cv_original_language::parse(ini_get(L"jogo",L"idioma_original",L"auto").c_str());
    s.pose_device=0;   // CPU interpolation only; a saved interpolacao_gpu=1 is ignored
    s.frame_generation=_wtoi(ini_get(L"tela",L"fsr_frame_generation",L"0").c_str())==1;
    s.vsync=_wtoi(ini_get(L"tela",L"vsync",L"1").c_str())==1;
    if(s.frame_generation)s.vsync=0;   // frame generation paces its own swapchain
    s.frame_pace=_wtoi(ini_get(L"tela",L"ritmo_quadros",L"0").c_str())==1;
    s.frame_pace=0;   // the option was removed; an old ini value no longer turns frame generation off
    if(pose_device_override()>=0)s.pose_device=pose_device_override();
    if(opt30_comparison())s.fps=0;   // this process only; saved FPS choice is preserved
    // Forced anisotropy temporarily retired: never restore legacy 2x-16x preferences.
    s.brightness = _wtoi(ini_get(L"tela", L"brilho", L"0").c_str());
    s.contrast = _wtoi(ini_get(L"tela", L"contraste", L"100").c_str());
    s.saturation = _wtoi(ini_get(L"tela", L"saturacao", L"100").c_str());
    s.sharpness = std::clamp(_wtoi(ini_get(L"tela", L"nitidez", L"0").c_str()) / 10 * 10, 0, 100);
    s.layout = _wtoi(ini_get(L"controles", L"layout", L"2").c_str());
    s.rumble = std::clamp(_wtoi(ini_get(L"controles", L"vibracao", L"100").c_str()), 0, 200);
    { std::wstring l = ini_get(L"launcher", L"idioma", L"system");
      int pick = -1;
      for (int i = 0; i < LANG_COUNT; i++) if (l == widen(k_lang_id[i])) pick = i;
      set_lang_pick(pick); }
    for (int i = 0; i < NPATCHES; i++)
        s.patch[i] = _wtoi(ini_get(L"patches", widen(k_patches[i].id).c_str(), L"0").c_str()) != 0;
    {
        const std::wstring dm = ini_get(L"patches", L"door_skip_mode", L"");
        if (!dm.empty()) s.door_skip_mode = std::clamp(_wtoi(dm.c_str()), 0, 3);
        else s.door_skip_mode = s.patch[0] ? 1 : 0;   /* migrate legacy cv_door_skip=1 -> Classic */
        s.patch[0] = (s.door_skip_mode > 0);
    }
    if (s.mode < 0 || s.mode > 2) s.mode = 0;
    if (s.res < 0 || s.res > 4) s.res = 1;
    if (s.aa < 0 || s.aa > 2) s.aa = 0;
    s.brightness = std::clamp(s.brightness, -80, 80);
    s.contrast = std::clamp(s.contrast, 50, 180);
    s.saturation = std::clamp(s.saturation, 0, 200);
    if (s.layout < 0 || s.layout > 4) s.layout = 2;
    /* First run: take the paths the old launcher script set, if any. */
    std::wstring def_game = env_w("PS3_VFS_ROOT");
    if (def_game.empty()) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
        std::error_code ec;
        for (fs::path d = fs::path(exe).parent_path(); !d.empty() && d != d.root_path(); d = d.parent_path()) {
            fs::path g = d / L"JOGO" / GAME_CODE;   /* this checkout keeps the game in <root>/JOGO */
            if (fs::exists(g / L"USRDIR" / L"EBOOT.BIN", ec) || fs::exists(g / L"USRDIR" / L"EBOOT.elf", ec))
            { def_game = g.wstring(); break; }
        }
    }
    s.srt = _wtoi(ini_get(L"srt", L"mostrar", L"1").c_str()) != 0;
    { const wchar_t* keys[]={L"nome",L"vida",L"tempo",L"contadores",L"inventario",L"lrt"};
      for(int i=0;i<6;i++)s.srt_parts[i]=_wtoi(ini_get(L"srt",keys[i],L"0").c_str())!=0; }
    s.srt_hits=_wtoi(ini_get(L"srt",L"hits",L"0").c_str())!=0;
    s.srt_enemies=std::clamp(_wtoi(ini_get(L"srt",L"inimigos",L"0").c_str()),0,99);
    if(s.srt_enemies>5&&s.srt_enemies!=99)s.srt_enemies=5;
    s.srt_corner=std::clamp(_wtoi(ini_get(L"srt",L"posicao",L"0").c_str()),0,3);
    s.srt_free=true;
    s.srt_separate=true;
    s.srt_inventory_scale=std::clamp(_wtoi(ini_get(L"srt",L"tamanho_inventario",L"100").c_str()),50,200);
    s.srt_main_x=std::clamp(_wtoi(ini_get(L"srt",L"painel_x",L"0").c_str()),0,1000);
    s.srt_main_y=std::clamp(_wtoi(ini_get(L"srt",L"painel_y",L"0").c_str()),0,1000);
    s.srt_inv_x=std::clamp(_wtoi(ini_get(L"srt",L"inventario_x",L"1000").c_str()),0,1000);
    s.srt_inv_y=std::clamp(_wtoi(ini_get(L"srt",L"inventario_y",L"0").c_str()),0,1000);
    s.srt_scale=std::clamp(_wtoi(ini_get(L"srt",L"tamanho",L"100").c_str()),50,200);
    s.test_tools=_wtoi(ini_get(L"testes",L"mapas",L"0").c_str())!=0;
    s.items_menu=_wtoi(ini_get(L"inventario",L"menu_itens",L"0").c_str())!=0;
    s.music_volume=std::clamp(_wtoi(ini_get(L"audio",L"musica",L"100").c_str()),0,100);
    s.sfx_volume=std::clamp(_wtoi(ini_get(L"audio",L"efeitos",L"100").c_str()),0,100);
    // Voices and movie audio used to follow the single music slider: without a saved value, keep that level.
    s.voice_volume=std::clamp(_wtoi(ini_get(L"audio",L"vozes",std::to_wstring(s.music_volume)).c_str()),0,100);
    s.trophy_corner=std::clamp(_wtoi(ini_get(L"trofeus",L"posicao",L"1").c_str()),0,3);
    s.trophies=_wtoi(ini_get(L"trofeus",L"registrar",L"1").c_str())!=0;
    s.trophy_notifications=_wtoi(ini_get(L"trofeus",L"notificacoes",L"1").c_str())!=0;
    s.dynamic_shadows=_wtoi(ini_get(L"tela",L"sombras_dinamicas",L"1").c_str())!=0;
    s.film_filter=_wtoi(ini_get(L"tela",L"filtro_filme",L"1").c_str())!=0;
    s.no_letterbox=_wtoi(ini_get(L"tela",L"sem_faixas_cutscene",L"0").c_str())!=0;
    s.battle_unlocked=_wtoi(ini_get(L"extras",L"battle_game",L"0").c_str())!=0;
    s.focus_pause = false;
    s.pause_key = std::clamp(_wtoi(ini_get(L"jogo", L"pausa_tecla", L"112").c_str()), 0, 255);
    s.pause_button = std::clamp(_wtoi(ini_get(L"jogo", L"pausa_botao", L"-1").c_str()), -1, PB_COUNT - 1);
    s.check_updates=_wtoi(ini_get(L"launcher",L"procurar_atualizacoes",L"1").c_str())!=0;
    s.discord=_wtoi(ini_get(L"launcher",L"discord",L"1").c_str())!=0;
    s.anim_bg=_wtoi(ini_get(L"launcher",L"fundo_animado",L"1").c_str())!=0;
    s.custom_cursor=cv_custom_cursor::clamp_style(_wtoi(ini_get(L"launcher",L"cursor",L"1").c_str()));
    s.srt_opacity=std::clamp(_wtoi(ini_get(L"srt",L"opacidade",L"70").c_str()),0,100);
    s.srt_inventory_below=std::clamp(_wtoi(ini_get(L"srt",L"inventario_embaixo",L"0").c_str()),0,1);
    s.srt_window=std::clamp(_wtoi(ini_get(L"srt",L"janela",L"0").c_str()),0,1);
    s.srt_boss_bar=std::clamp(_wtoi(ini_get(L"srt",L"barra_chefe",L"1").c_str()),0,2);
    s.srt_border=_wtoi(ini_get(L"srt",L"borda",L"1").c_str())!=0;
    s.srt_language=std::clamp(_wtoi(ini_get(L"srt",L"idioma",L"0").c_str()),0,int(LANG_COUNT));
    s.ghost=_wtoi(ini_get(L"ghost",L"ativo",L"0").c_str())!=0;
    s.ghost_practice=_wtoi(ini_get(L"ghost",L"espera_na_sala",L"0").c_str())!=0;
    s.ghost_panel=_wtoi(ini_get(L"ghost",L"painel",L"1").c_str())!=0;
    s.ghost_corner=std::clamp(_wtoi(ini_get(L"ghost",L"painel_canto",L"3").c_str()),0,3);
    s.ghost_rows=std::clamp(_wtoi(ini_get(L"ghost",L"painel_linhas",L"4").c_str()),0,8);
    s.ghost_panel_x=std::clamp(_wtoi(ini_get(L"ghost",L"painel_x",L"980").c_str()),0,1000);
    s.ghost_panel_y=std::clamp(_wtoi(ini_get(L"ghost",L"painel_y",L"780").c_str()),0,1000);
    s.ghost_figure=std::clamp(_wtoi(ini_get(L"ghost",L"boneco",L"0").c_str()),0,2);
    s.ghost_trail=std::clamp(_wtoi(ini_get(L"ghost",L"linha",L"0").c_str()),0,2);
    s.ghost_opacity=std::clamp(_wtoi(ini_get(L"ghost",L"opacidade",L"100").c_str()),10,100);
    s.ghost_panel_scale=std::clamp(_wtoi(ini_get(L"ghost",L"painel_tamanho",L"100").c_str()),50,200);
    /* until it is chosen, as it was before the option: the SRT's */
    s.ghost_panel_opacity=std::clamp(_wtoi(ini_get(L"ghost",L"painel_opacidade",std::to_wstring(s.srt_opacity)).c_str()),0,100);
    s.ghost_key_toggle=std::clamp(_wtoi(ini_get(L"ghost",L"tecla_ativar",L"114").c_str()),0,255);
    s.ghost_key_mode=std::clamp(_wtoi(ini_get(L"ghost",L"tecla_modo",L"115").c_str()),0,255);
    s.ghost_key_rerec=std::clamp(_wtoi(ini_get(L"ghost",L"tecla_regravar",L"122").c_str()),0,255);
    s.ghost_key_power=std::clamp(_wtoi(ini_get(L"ghost",L"tecla_desligar",L"187").c_str()),0,255);
    s.overlay = _wtoi(ini_get(L"overlay", L"mostrar", L"0").c_str()) != 0;
    for (int i = 0; i < NSHADER_OPTS; i++)
        s.shader_opt[i] = _wtoi(ini_get(L"shaders", k_shader_opts[i].key, L"1").c_str()) != 0;
    s.shader_compiler=ini_get(L"shaders",L"compilador",L"dxc")==L"fxc"?1:0;
    s.renderer=ini_get(L"tela",L"renderizador",L"dx12")==L"dx11"?1:0;
    s.tex_dir = ini_get(L"texturas", L"pasta", L"");
    s.tex_dump_dir = ini_get(L"texturas", L"pasta_extraidas", L"");
    s.skin_dir = ini_get(L"skins", L"pasta", L"");
    s.tex_replace = _wtoi(ini_get(L"texturas", L"substituir", L"0").c_str()) != 0;
    s.tex_dump = _wtoi(ini_get(L"texturas", L"extrair", L"0").c_str()) != 0;
    s.tex_dds=ini_get(L"texturas",L"formato",L"png")==L"dds";
    s.tex_dump_all = _wtoi(ini_get(L"texturas", L"extrair_todos", L"0").c_str()) != 0;
    if(s.tex_dump_all)s.tex_dump=false;
    s.overlay_items = _wtoi(ini_get(L"overlay", L"itens", L"3").c_str()) & ((1 << NOVERLAY) - 1);
    s.overlay_corner = std::clamp(_wtoi(ini_get(L"overlay", L"posicao", L"1").c_str()), 0, 3);
    s.overlay_layout = std::clamp(_wtoi(ini_get(L"overlay", L"disposicao", L"0").c_str()), 0, 1);
    s.overlay_size = std::clamp(_wtoi(ini_get(L"overlay", L"tamanho", L"1").c_str()), 0, 2);
    s.overlay_text_only = std::clamp(_wtoi(ini_get(L"overlay", L"so_texto", L"0").c_str()), 0, 1);
    s.patch_dir = ini_get(L"pastas", L"patches", L"");
    {
        const std::wstring on = ini_get(L"patches", L"arquivos", L"");
        std::string cur;
        for (wchar_t c : on) {
            if (c == L',') { if (!cur.empty()) s.patch_files_on.push_back(cur); cur.clear(); }
            else cur += (char)c;
        }
        if (!cur.empty()) s.patch_files_on.push_back(cur);
    }
    s.game = ini_get(L"pastas", L"jogo", def_game);
    s.saves = ini_get(L"pastas", L"saves", L"");
    s.rap  = ini_get(L"pastas", L"rap", find_rap(env_w("PS3_RAP_DIR")));
    /* No page for it any more: without a firmware tree the runtime serves its
     * own flashATRAC.pic stand-in. A path in the ini still reaches PS3_DEV_FLASH. */
    s.fw   = ini_get(L"pastas", L"firmware", env_w("PS3_DEV_FLASH"));
    /* tecla_cross / botao_cross: the first slot; tecla_cross_2 ... the others */
    for (int a = 0; a < PA_COUNT; a++) {
        for (int k = 0; k < PAD_KEY_SLOTS; k++) {
            std::wstring kid = L"tecla_" + widen(k_pad_action_id[a]) + (k ? L"_" + std::to_wstring(k + 1) : L"");
            s.key[a][k] = _wtoi(ini_get(L"controles", kid.c_str(), std::to_wstring(k ? 0 : k_pad_default_key[a])).c_str());
        }
        for (int k = 0; k < PAD_BTN_SLOTS; k++) {
            std::wstring bid = L"botao_" + widen(k_pad_action_id[a]) + (k ? L"_" + std::to_wstring(k + 1) : L"");
            std::wstring b = ini_get(L"controles", bid.c_str(), widen(cv_binding_id(k ? -1 : k_pad_default_btn[a])));
            std::string nb(b.begin(), b.end());
            int pb = cv_binding_from_id(nb.c_str());
            s.btn[a][k] = pb >= 0 || nb == "none" ? pb : (k ? -1 : k_pad_default_btn[a]);
        }
    }
    library_load(s);
    return s;
}

void save_settings(const Settings& s)
{
    library_save(s);
    ini_set(L"tela", L"modo", std::to_wstring(s.mode));
    ini_set(L"tela", L"monitor", s.monitor);
    ini_set(L"tela", L"resolucao", std::to_wstring(s.res));
    ini_set(L"tela", L"antialias", std::to_wstring(s.aa));
    if(!opt30_comparison()) {
        const int cap_hz = (s.fps >= 0 && s.fps < FPS_COUNT) ? k_fps_caps[s.fps] : 30;
        ini_set(L"tela", L"fps_hz", std::to_wstring(s.fps >= FPS_UNLIMITED_IDX ? 0 : cap_hz));
        ini_set(L"tela", L"fps", std::to_wstring(s.fps == 0 ? 0 : (s.fps >= FPS_UNLIMITED_IDX ? 2 : 1)));
    }
    if(pose_device_override()<0)ini_set(L"tela",L"interpolacao_gpu",std::to_wstring(s.pose_device));
    ini_set(L"tela",L"fsr_frame_generation",std::to_wstring(s.frame_generation));
    ini_set(L"tela",L"vsync",std::to_wstring(s.vsync));
    ini_set(L"tela",L"ritmo_quadros",std::to_wstring(s.frame_pace));
    ini_set(L"tela", L"anisotropico", L"0");
    ini_set(L"tela", L"brilho", std::to_wstring(s.brightness));
    ini_set(L"tela", L"contraste", std::to_wstring(s.contrast));
    ini_set(L"tela", L"saturacao", std::to_wstring(s.saturation));
    ini_set(L"tela", L"nitidez", std::to_wstring(s.sharpness));
    ini_set(L"jogo",L"atalhos_editar_tecla",std::to_wstring(s.quick.edit_key));ini_set(L"jogo",L"atalhos_editar_botao",std::to_wstring(s.quick.edit_button));
    ini_set(L"jogo",L"atalhos_confirmar_tecla",std::to_wstring(s.quick.confirm_key));ini_set(L"jogo",L"atalhos_confirmar_botao",std::to_wstring(s.quick.confirm_button));
    ini_set(L"jogo",L"atalhos_equipamento",std::to_wstring(s.quick.on));ini_set(L"jogo",L"atalhos_tecla",std::to_wstring(s.quick.key));ini_set(L"jogo",L"atalhos_botao",std::to_wstring(s.quick.button));
    for(int d=0;d<4;d++){auto k=L"atalhos_direcao_"+std::to_wstring(d),i=L"atalhos_item_"+std::to_wstring(d);ini_set(L"jogo",k.c_str(),std::to_wstring(s.quick.keys[d]));ini_set(L"jogo",i.c_str(),std::to_wstring(s.quick.items[d]));}
    ini_set(L"jogo",L"recarga_tecla",std::to_wstring(s.reload_key));
    for(int i=0;i<cv_port_hotkeys::COUNT;i++)ini_set(L"atalhos_teclado",cv_port_hotkeys::k_ini[i],std::to_wstring(s.hotkey[i]));
    ini_set(L"jogo",L"recarga_botao",std::to_wstring(s.reload_button));
    ini_set(L"jogo",L"recarga_manual",s.manual_reload?L"1":L"0");
    ini_set(L"jogo",L"hud_combate",s.combat_hud?L"1":L"0");
    ini_set(L"jogo",L"texto_ptbr_teste",std::to_wstring(s.game_text_ptbr));
    for(int i=0;i<E_COUNT;i++)ini_set(L"enhancements",enhancement_keys[i],s.enhancements[i]?L"1":L"0");
    ini_set(L"jogo",L"idioma_original",cv_original_language::keys[s.original_language]);
    ini_set(L"controles", L"layout", std::to_wstring(s.layout));
    ini_set(L"controles", L"vibracao", std::to_wstring(s.rumble));
    ini_set(L"launcher", L"idioma", g_lang_pick < 0 ? std::wstring(L"system") : widen(k_lang_id[g_lang_pick]));
    for (int i = 0; i < NPATCHES; i++)
        ini_set(L"patches", widen(k_patches[i].id).c_str(), (i == 0 ? (s.door_skip_mode > 0) : s.patch[i]) ? L"1" : L"0");
    ini_set(L"patches", L"door_skip_mode", std::to_wstring(std::clamp(s.door_skip_mode, 0, 3)));
    ini_set(L"testes",L"mapas",s.test_tools?L"1":L"0");
    ini_set(L"inventario",L"menu_itens",s.items_menu?L"1":L"0");
    ini_set(L"audio",L"musica",std::to_wstring(s.music_volume));
    ini_set(L"audio",L"efeitos",std::to_wstring(s.sfx_volume));
    ini_set(L"audio",L"vozes",std::to_wstring(s.voice_volume));
    ini_set(L"extras",L"battle_game",s.battle_unlocked?L"1":L"0");
    ini_set(L"tela",L"filtro_filme",s.film_filter?L"1":L"0");
    ini_set(L"tela",L"sombras_dinamicas",s.dynamic_shadows?L"1":L"0");
    ini_set(L"tela",L"sem_faixas_cutscene",s.no_letterbox?L"1":L"0");
    ini_set(L"trofeus",L"posicao",std::to_wstring(s.trophy_corner));
    ini_set(L"trofeus",L"registrar",s.trophies?L"1":L"0");
    ini_set(L"trofeus",L"notificacoes",s.trophy_notifications?L"1":L"0");
    ini_set(L"jogo", L"pausa_tecla", std::to_wstring(s.pause_key));
    ini_set(L"jogo", L"pausa_botao", std::to_wstring(s.pause_button));
    ini_set(L"launcher",L"procurar_atualizacoes",s.check_updates?L"1":L"0");
    ini_set(L"launcher",L"discord",s.discord?L"1":L"0");
    ini_set(L"launcher",L"fundo_animado",s.anim_bg?L"1":L"0");
    ini_set(L"launcher",L"cursor",std::to_wstring(cv_custom_cursor::clamp_style(s.custom_cursor)));
    ini_set(L"srt", L"mostrar",s.srt?L"1":L"0");
    { const wchar_t* keys[]={L"nome",L"vida",L"tempo",L"contadores",L"inventario",L"lrt"};
      for(int i=0;i<6;i++)ini_set(L"srt",keys[i],s.srt_parts[i]?L"1":L"0"); }
    ini_set(L"srt",L"hits",s.srt_hits?L"1":L"0");
    ini_set(L"srt",L"inimigos",std::to_wstring(s.srt_enemies));
    ini_set(L"srt",L"posicao",std::to_wstring(s.srt_corner));
    ini_set(L"srt",L"mover_livremente",s.srt_free?L"1":L"0");
    ini_set(L"srt",L"separar_inventario",s.srt_separate?L"1":L"0");
    ini_set(L"srt",L"tamanho_inventario",std::to_wstring(s.srt_inventory_scale));
    ini_set(L"srt",L"painel_x",std::to_wstring(s.srt_main_x));ini_set(L"srt",L"painel_y",std::to_wstring(s.srt_main_y));
    ini_set(L"srt",L"inventario_x",std::to_wstring(s.srt_inv_x));ini_set(L"srt",L"inventario_y",std::to_wstring(s.srt_inv_y));
    ini_set(L"srt",L"tamanho",std::to_wstring(s.srt_scale));
    ini_set(L"srt",L"idioma",std::to_wstring(s.srt_language));
    ini_set(L"srt",L"opacidade",std::to_wstring(s.srt_opacity));
    ini_set(L"srt",L"inventario_embaixo",std::to_wstring(s.srt_inventory_below));
    ini_set(L"srt",L"janela",std::to_wstring(s.srt_window));
    ini_set(L"srt",L"barra_chefe",std::to_wstring(s.srt_boss_bar));
    ini_set(L"srt",L"borda",s.srt_border?L"1":L"0");
    ini_set(L"ghost",L"ativo",s.ghost?L"1":L"0");
    ini_set(L"ghost",L"espera_na_sala",s.ghost_practice?L"1":L"0");
    ini_set(L"ghost",L"painel",s.ghost_panel?L"1":L"0");
    ini_set(L"ghost",L"painel_canto",std::to_wstring(s.ghost_corner));
    ini_set(L"ghost",L"painel_linhas",std::to_wstring(s.ghost_rows));
    ini_set(L"ghost",L"painel_x",std::to_wstring(s.ghost_panel_x));
    ini_set(L"ghost",L"painel_y",std::to_wstring(s.ghost_panel_y));
    ini_set(L"ghost",L"boneco",std::to_wstring(s.ghost_figure));
    ini_set(L"ghost",L"linha",std::to_wstring(s.ghost_trail));
    ini_set(L"ghost",L"opacidade",std::to_wstring(s.ghost_opacity));
    ini_set(L"ghost",L"painel_tamanho",std::to_wstring(s.ghost_panel_scale));
    ini_set(L"ghost",L"painel_opacidade",std::to_wstring(s.ghost_panel_opacity));
    ini_set(L"ghost",L"tecla_ativar",std::to_wstring(s.ghost_key_toggle));
    ini_set(L"ghost",L"tecla_modo",std::to_wstring(s.ghost_key_mode));
    ini_set(L"ghost",L"tecla_regravar",std::to_wstring(s.ghost_key_rerec));
    ini_set(L"ghost",L"tecla_desligar",std::to_wstring(s.ghost_key_power));
    ini_set(L"overlay", L"mostrar", s.overlay ? L"1" : L"0");
    ini_set(L"overlay", L"itens", std::to_wstring(s.overlay_items));
    ini_set(L"overlay", L"posicao", std::to_wstring(s.overlay_corner));
    ini_set(L"overlay", L"disposicao", std::to_wstring(s.overlay_layout));
    ini_set(L"overlay", L"tamanho", std::to_wstring(s.overlay_size));
    ini_set(L"overlay", L"so_texto", std::to_wstring(s.overlay_text_only));
    for (int i = 0; i < NSHADER_OPTS; i++)
        ini_set(L"shaders", k_shader_opts[i].key, s.shader_opt[i] ? L"1" : L"0");
    ini_set(L"shaders",L"compilador",s.shader_compiler?L"fxc":L"dxc");
    ini_set(L"tela",L"renderizador",s.renderer?L"dx11":L"dx12");
    ini_set(L"texturas", L"pasta", s.tex_dir);
    ini_set(L"texturas", L"pasta_extraidas", s.tex_dump_dir);
    ini_set(L"skins", L"pasta", s.skin_dir);
    ini_set(L"texturas", L"substituir", s.tex_replace ? L"1" : L"0");
    ini_set(L"texturas", L"extrair", s.tex_dump ? L"1" : L"0");
    ini_set(L"texturas",L"formato",s.tex_dds?L"dds":L"png");
    ini_set(L"texturas", L"extrair_todos", s.tex_dump_all ? L"1" : L"0");
    ini_set(L"pastas", L"patches", s.patch_dir);
    {
        std::wstring on;
        for (const std::string& id : s.patch_files_on) on += (on.empty() ? L"" : L",") + std::wstring(id.begin(), id.end());
        ini_set(L"patches", L"arquivos", on);
    }
    ini_set(L"pastas", L"jogo", s.game);
    ini_set(L"pastas", L"rap", s.rap);
    ini_set(L"pastas", L"saves", s.saves);
    ini_set(L"pastas", L"firmware", s.fw);
    for (int a = 0; a < PA_COUNT; a++) {
        for (int k = 0; k < PAD_KEY_SLOTS; k++)
            ini_set(L"controles", (L"tecla_" + widen(k_pad_action_id[a]) + (k ? L"_" + std::to_wstring(k + 1) : L"")).c_str(),
                    std::to_wstring(s.key[a][k]));
        for (int k = 0; k < PAD_BTN_SLOTS; k++)
            ini_set(L"controles", (L"botao_" + widen(k_pad_action_id[a]) + (k ? L"_" + std::to_wstring(k + 1) : L"")).c_str(),
                    widen(cv_binding_id(s.btn[a][k])));
    }
}

/* The recompiled code is the translation of one exact EBOOT: the PSN European
 * release NPEB00553, APP_VER 01.00. PARAM.SFO names the title and version
 * cheaply enough to check on every repaint; the ELF's SHA-1 is checked once
 * on Jogar (prepare_eboot), since an update can change the EBOOT alone. */
const char* GAME_VERSION = "01.00";
const char* GAME_ELF_SHA1 = own_version().elf_sha1;

/* One string field of a PARAM.SFO, or "" if the file or the key is missing. */
std::string sfo_field(const fs::path& sfo, const char* key)
{
    FILE* f = _wfopen(sfo.c_str(), L"rb");
    if (!f) return "";
    std::vector<unsigned char> d(64 * 1024);
    d.resize(fread(d.data(), 1, d.size(), f));
    fclose(f);
    auto u32 = [&](size_t o) { return o + 4 <= d.size() ? (uint32_t)(d[o] | d[o+1] << 8 | d[o+2] << 16 | d[o+3] << 24) : 0u; };
    if (d.size() < 20 || (d[0] || memcmp(&d[1], "PSF", 3))) return "";
    const uint32_t keys = u32(8), data = u32(12), n = u32(16);
    for (uint32_t i = 0; i < n && 20 + 16 * i + 16 <= d.size(); i++) {
        const size_t e = 20 + 16 * (size_t)i;
        const size_t ko = keys + (d[e] | d[e+1] << 8), vo = data + u32(e + 12), len = u32(e + 4);
        if (ko >= d.size() || vo + len > d.size()) continue;
        if (strncmp((const char*)&d[ko], key, d.size() - ko) == 0)
            return std::string((const char*)&d[vo], strnlen((const char*)&d[vo], len));
    }
    return "";
}

/* Validation of the three paths. */
std::wstring check_game_uncached(const std::wstring& g, bool* ok);
/* Pages call this on every repaint (several folders per frame on Jogos):
 * reuse a result for a second instead of re-reading PARAM.SFO per frame. */
std::wstring check_game(const std::wstring& g, bool* ok)
{
    struct Entry { std::wstring path, msg; bool ok; int lang; ULONGLONG at; };
    static std::vector<Entry> cache;
    const ULONGLONG now = GetTickCount64();
    for (auto& e : cache)
        if (e.path == g && e.lang == g_lang && now - e.at < 1000) { *ok = e.ok; return e.msg; }
    std::wstring msg = check_game_uncached(g, ok);
    for (auto& e : cache) if (e.path == g) { e = { g, msg, *ok, g_lang, now }; return msg; }
    cache.push_back({ g, msg, *ok, g_lang, now });
    return msg;
}
std::wstring check_game_uncached(const std::wstring& g, bool* ok)
{
    std::error_code ec; *ok = false;
    if (g.empty()) return T(S_CHK_GAME_CHOOSE);
    const fs::path root(g);
    const bool bin = fs::exists(root / L"USRDIR" / L"EBOOT.BIN", ec);
    if (!bin && !fs::exists(root / L"USRDIR" / L"EBOOT.elf", ec)) return T(S_CHK_GAME_BAD);
    const std::string id = sfo_field(root / L"PARAM.SFO", "TITLE_ID");
    const std::string ver = sfo_field(root / L"PARAM.SFO", "APP_VER");
    if (id.empty()) return T(S_CHK_GAME_NO_SFO);
    const std::wstring wid = widen(id.c_str());
    const GameVersion* v = version_of(wid);
    if (!v || (wid != GAME_CODE && sibling_exe(*v).empty())) {
        std::wstring m = T(S_CHK_GAME_OTHER_FMT); m.replace(m.find(L"%s"), 2, wid); return m;
    }
    if (ver != GAME_VERSION) {
        std::wstring m = with_code(T(S_CHK_GAME_VER_FMT), wid); m.replace(m.find(L"%s"), 2, widen(ver.c_str())); return m;
    }
    *ok = true;
    return with_code(T(bin ? S_CHK_GAME_OK : S_CHK_GAME_ELF), wid);
}
/* ---------------------------------------------------------------- keys */
std::wstring key_name(int vk)
{
    switch (vk) {
    case 0: return L"-";
    case VK_SPACE: return T(S_KEY_SPACE); case VK_RETURN: return L"Enter"; case VK_BACK: return L"Backspace";
    case VK_TAB: return L"Tab"; case VK_ESCAPE: return L"Esc";
    case VK_LSHIFT: return T(S_KEY_LSHIFT); case VK_RSHIFT: return T(S_KEY_RSHIFT);
    case VK_LCONTROL: return T(S_KEY_LCTRL); case VK_RCONTROL: return T(S_KEY_RCTRL);
    case VK_LMENU: return T(S_KEY_LALT); case VK_RMENU: return T(S_KEY_RALT);
    case VK_UP: return T(S_KEY_UP); case VK_DOWN: return T(S_KEY_DOWN);
    case VK_LEFT: return T(S_KEY_LEFT); case VK_RIGHT: return T(S_KEY_RIGHT);
    case VK_INSERT: return L"Insert"; case VK_DELETE: return L"Delete"; case VK_HOME: return L"Home";
    case VK_END: return L"End"; case VK_PRIOR: return L"Page Up"; case VK_NEXT: return L"Page Down";
    case VK_CAPITAL: return L"Caps Lock";
    }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::wstring(1, (wchar_t)vk);
    if (vk >= VK_F1 && vk <= VK_F12) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"Num " + std::to_wstring(vk - VK_NUMPAD0);
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    wchar_t buf[64];
    if (sc && GetKeyNameTextW((LONG)(sc << 16), buf, 64) > 0) return buf;
    return Tf(S_KEY_N, vk);
}

/* ---------------------------------------------------------------- images */
Bitmap* load_png(const char* name)
{
    HRSRC r = FindResourceA(NULL, name, MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    if (!r) return nullptr;
    HGLOBAL h = LoadResource(NULL, r);
    DWORD sz = SizeofResource(NULL, r);
    void* p = LockResource(h);
    if (!p || !sz) return nullptr;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sz);
    memcpy(GlobalLock(mem), p, sz); GlobalUnlock(mem);
    IStream* st = nullptr;
    if (CreateStreamOnHGlobal(mem, TRUE, &st) != S_OK) { GlobalFree(mem); return nullptr; }
    Bitmap* b = Bitmap::FromStream(st);
    st->Release();
    if (b && b->GetLastStatus() != Ok) { delete b; return nullptr; }
    return b;
}

/* ---------------------------------------------------------------- UI state */
enum Page { P_INICIO, P_JOGO, P_SAVES, P_CONTROLES, P_ATALHOS, P_PATCHES, P_MODS, P_SRT, P_INVENTARIO, P_DESEMPENHO, P_PERF_OV, P_AVANCADO, P_LOG, P_TROPHIES, P_HUD, P_COUNT };
/* Each page's name in the side bar. */
const int k_nav[P_COUNT] = { S_NAV_HOME, S_NAV_GAME, S_NAV_GAME /* Saves: named by design::SAVES */, S_NAV_CONTROLS, S_NAV_SHORTCUTS, S_NAV_PATCHES, S_NAV_MODS, S_NAV_SRT, S_NAV_ITEMS, S_NAV_PERF, S_NAV_PERF /* Overlay */, S_NAV_ADVANCED, S_NAV_ADVANCED /* Log */, S_NAV_GAME, S_NAV_GAME };
/* Side bar order: the game library first. */
const int k_nav_order[P_COUNT] = { P_JOGO, P_INICIO, P_HUD, P_SAVES, P_CONTROLES, P_ATALHOS, P_PATCHES, P_MODS, P_SRT, P_INVENTARIO, P_TROPHIES, P_DESEMPENHO, P_PERF_OV, P_AVANCADO, P_LOG };
enum Capture { CAP_NONE, CAP_KEY, CAP_BTN, CAP_RELOAD_KEY, CAP_RELOAD_BTN, CAP_PAUSE_KEY, CAP_PAUSE_BTN, CAP_QUICK_KEY, CAP_QUICK_BTN, CAP_QUICK_DIR, CAP_QUICK_EDIT_KEY, CAP_QUICK_EDIT_BTN, CAP_QUICK_CONFIRM_KEY, CAP_QUICK_CONFIRM_BTN, CAP_HOTKEY, CAP_GHOST_TOGGLE, CAP_GHOST_MODE, CAP_GHOST_REREC, CAP_GHOST_POWER };

struct Hit { RectF r; int id; };
struct UI {
    HWND hwnd = nullptr;
    Settings s;
    Page page = P_INICIO;
    int hover = -1;
    int srt_layout_drag=-1;float srt_grab_x=0,srt_grab_y=0;bool srt_layout_dirty=false;
    int srt_drag = -1; bool srt_drag_dirty = false;
    int open_dd = -1;            /* open dropdown id */
    Capture cap = CAP_NONE; int cap_action = -1, cap_slot = 0; ULONGLONG cap_since = 0;
    std::wstring hk_error;   /* a key refused on the Shortcuts or Controls page; cleared by the next click or key */
    std::vector<FilePatch> fpatches;   /* read from s.patch_dir when it changes or the page opens */
    int fpatch_files = 0; float patch_scroll = 0, patch_scroll_max = 0;
    float page_scroll[P_COUNT] = {}, page_scroll_max[P_COUNT] = {};   /* each page scrolls on its own */
    bool page_drag = false; float page_grab = 0;                      /* dragging the page's scroll bar */
    RectF page_track, page_thumb;                                      /* where the bar was drawn */
    std::wstring log_msg;   /* after Copy / Save on the Advanced page */
    uint32_t pad_prev[PAD_PHYS_MAX] = {};
    uint32_t test_combo_prev=0;
    uint32_t items_combo_prev=0;   /* the F6 item menu chord, per controller */
    uint32_t title_pad_prev[PAD_PHYS_MAX]={};   /* last sample of each controller: the return-to-title chord needs the shoulders held first */
    uint32_t shot_combo_prev=0;    /* the F10 screenshot chord */
    uint32_t pause_btn_prev=0;     /* manual pause/resume controller button */
    std::vector<Hit> hits;
    std::wstring play_msg;
    int result = 0;              /* 1 = play */
    Bitmap* banner = nullptr;
    Bitmap* brand_logo=nullptr;
    std::wstring social_urls[2];
    Bitmap* castle=nullptr;Bitmap* cover[3]={},*cover_bg[3]={};std::wstring art_path[3];
    std::wstring pad_status;       /* connected model ("" = none) */
    int pad_count = 0;
    int pad_kind = 0;              /* PAD_KIND_* of the first connected pad */
    bool running = false;          /* Jogar pressed: the window stays as the options menu */
    int applied_mode = -1, applied_res = -1, applied_aa = -1, applied_fps = -1;
    std::wstring applied_monitor;
    uint32_t combo_prev = 0, tex_combo_prev = 0, srt_combo_prev = 0;
    std::string eboot;
    std::wstring cache_msg;        /* result of the last "clear shader cache" */
    int skin_count = 0;
    int tex_rep = -1, tex_dumped = 0;   /* PNGs in the texture folder (-1: not counted yet) */
    std::wstring tex_root_name;    /* the folder replacements are read from */
    int dd_scroll = 0;             /* first visible row of the open dropdown list */
    int dd_scroll_max = 0;         /* max first visible row of the open dropdown list */
    bool dd_drag = false; float dd_grab = 0;   /* dragging the open dropdown's scroll bar */
    RectF dd_track, dd_thumb;                  /* where the dropdown's scroll bar was drawn */
};
UI g;
/* A port shortcut's key in a hint line (shortcut_block, combo_line): drawn as its keycap, whatever the key. */
constexpr wchar_t HK_MARK = 0xE000;
std::wstring hk_key(int id) { return std::wstring{ HK_MARK, wchar_t(0xE100 + g.s.hotkey[id]) }; }

/* ids */
enum {
    ID_NAV = 100,               /* + page */
    ID_DD_MODE = 200, ID_DD_RES = 201, ID_DD_AA = 202, ID_DD_LANG = 203, ID_DD_FPS = 204, ID_DD_MONITOR = 205, ID_DD_SHARP = 206, ID_DD_POSE_DEVICE = 207, ID_GRAPHICS_FRAME_GEN = 208, ID_GRAPHICS_VSYNC = 209, ID_GRAPHICS_FILM = 210, ID_DD_GAME_TEXT = 211, ID_GRAPHICS_SHADOWS=212, ID_DD_COMBAT_HUD=213, ID_DD_MANUAL_RELOAD=214, ID_DD_ORIGINAL_LANGUAGE=215, ID_GRAPHICS_SMOOTH=216, ID_GRAPHICS_DOF=217, ID_GRAPHICS_LETTERBOX=218, ID_GRAPHICS_FRAME_PACE=219, ID_DD_RENDERER=230, ID_DD_ITEM = 300,  /* + item index */
    ID_DD_UP = 390, ID_DD_DOWN = 391, ID_DD_THUMB = 392, ID_DD_TRACK = 393,
    ID_PLAY = 400, ID_RESUME, ID_QUIT,
    ID_GAME_BROWSE = 500, ID_GAME_OPEN, ID_RAP_BROWSE, ID_RAP_OPEN, ID_SAVE_BROWSE, ID_SAVE_OPEN, ID_SAVE_DEFAULT,
    ID_LAYOUT_PS = 600, ID_LAYOUT_XB, ID_LAYOUT_AUTO, ID_LAYOUT_KB, ID_LAYOUT_SW, ID_RUMBLE,
    ID_ENHANCEMENT = 8000,
    ID_KEY = 700, ID_BTN = 800, ID_RESTORE = 900, ID_PATCH = 1000, ID_DOOR_MODE = 1020,  /* + index */
    ID_TEST_ENABLE=2500, ID_TEST_OPEN,
    ID_FOCUS_PAUSE=2550, ID_PAUSE_KEY, ID_PAUSE_BTN, ID_PAUSE_KEY_CLEAR, ID_PAUSE_BTN_CLEAR, ID_SHOT_OPEN,
    ID_SRT_BORDER=2560,
    ID_SRT_FREE=2760,ID_SRT_SEPARATE,ID_SRT_INV_SCALE,ID_SRT_MAIN_MOVE,ID_SRT_INV_MOVE,ID_SRT_RESET,
    ID_ITEMS_ENABLE=2570,
    ID_CACHE_CLEAR = 1100, ID_CACHE_OPEN,
    ID_KEY_CLEAR = 1200, ID_BTN_CLEAR = 1300,                      /* + action * slots + slot */
    ID_OVERLAY = 1400, ID_OVERLAY_ITEM = 1410,                     /* + item */
    ID_PATCH_DIR_BROWSE = 1500, ID_PATCH_DIR_OPEN, ID_PATCH_DIR_CLEAR, ID_FPATCH = 1600,  /* + file patch index */
    ID_LOG_VIEW = 2100, ID_LOG_COPY, ID_LOG_SAVE, ID_LOG_FOLDER,
    ID_HOTKEY=3300, ID_HOTKEY_RESET=3310, ID_HOTKEY_RESTORE=3320,   /* + cv_port_hotkeys::Id: the Shortcuts page */
    ID_SHADER_COMPILER=3090, ID_SHADER_OPT = 2200,                                          /* + k_shader_opts index */
    ID_SRT=2400, ID_SRT_PART=2410, ID_SRT_HITS=2419, ID_DD_SRT_ENEMIES=2420, ID_DD_SRT_CORNER, ID_DD_SRT_LANGUAGE, ID_SRT_SCALE, ID_SRT_OPACITY,
    ID_DD_OV_CORNER = 2450, ID_DD_OV_LAYOUT, ID_DD_SRT_INVPOS, ID_DD_SRT_WINDOW, ID_DD_SRT_BOSSBAR, ID_DD_OV_SIZE, ID_DD_OV_BG,
    ID_TEX_BROWSE = 2300, ID_TEX_OPEN, ID_TEX_REPLACE, ID_TEX_DUMP, ID_TEX_DUMP_BROWSE, ID_TEX_DUMP_OPEN, ID_TEX_ALL, ID_TEX_ALL_RUN, ID_TEX_FORMAT_PNG, ID_TEX_FORMAT_DDS,
    ID_SKIN_BROWSE = 2320, ID_SKIN_OPEN, ID_SKIN_DEFAULT,
    ID_SOCIAL_GITHUB=2580, ID_SOCIAL_YOUTUBE,
    ID_LOGTAB_COPY=2590, ID_LOGTAB_CLEAR, ID_LOGTAB_OPEN, ID_LOGTAB_FOLDER, ID_LOGTAB_SCROLL,
    ID_ANIM_BG=2588,ID_DISCORD=2589, ID_DD_CURSOR=2587, ID_UPD_TOGGLE=2590, ID_UPD_CHECK, ID_UPD_INSTALL, ID_UPD_LATER, ID_UPD_CANCEL, ID_UPD_CLOSE, ID_UPD_NOTES_THUMB, ID_UPD_NOTES_TRACK,
    ID_TROPHY_ENABLE=2800,ID_TROPHY_NOTIFY,ID_TROPHY_RESET,ID_TROPHY_REFRESH,ID_DD_TROPHY_FILTER,ID_DD_TROPHY_CORNER,
    ID_QUICK_ON=3000,ID_QUICK_KEY,ID_QUICK_BUTTON,ID_QUICK_KEY_CLEAR,ID_QUICK_BUTTON_CLEAR,ID_QUICK_RESET,ID_QUICK_DIR=3010,ID_QUICK_DIR_CLEAR=3020,ID_QUICK_SLOT=3030,ID_QUICK_EDIT_KEY=3040,ID_QUICK_EDIT_BUTTON,ID_QUICK_EDIT_KEY_CLEAR,ID_QUICK_EDIT_BUTTON_CLEAR,ID_QUICK_CONFIRM_KEY,ID_QUICK_CONFIRM_BUTTON,ID_QUICK_CONFIRM_KEY_CLEAR,ID_QUICK_CONFIRM_BUTTON_CLEAR,
    ID_HUD_ENABLED=2900,ID_HUD_RELOAD,ID_HUD_RELOAD_KEY,ID_HUD_RELOAD_BUTTON,ID_HUD_RELOAD_KEY_CLEAR,ID_HUD_RELOAD_BUTTON_CLEAR,ID_HUD_RELOAD_RESET,
    ID_GHOST=3400, ID_GHOST_PANEL, ID_DD_GHOST_MODE, ID_DD_GHOST_CORNER, ID_DD_GHOST_ROWS, ID_GHOST_KEY_TOGGLE, ID_GHOST_KEY_TOGGLE_CLR, ID_GHOST_KEY_MODE, ID_GHOST_KEY_MODE_CLR, ID_GHOST_KEY_REREC, ID_GHOST_KEY_REREC_CLR, ID_GHOST_OPEN, ID_GHOST_CLEAR, ID_GHOST_RESET_POS, ID_GHOST_PANEL_MOVE, ID_GHOST_KEY_TOGGLE_RST, ID_GHOST_KEY_MODE_RST, ID_GHOST_KEY_REREC_RST, ID_DD_GHOST_FIGURE, ID_DD_GHOST_TRAIL, ID_GHOST_OPACITY, ID_GHOST_KEY_POWER, ID_GHOST_KEY_POWER_CLR, ID_GHOST_KEY_POWER_RST, ID_GHOST_PANEL_SCALE, ID_GHOST_PANEL_OPACITY,
    ID_PAGE_THUMB = 2600, ID_PAGE_TRACK,
};

/* Page scrolling. A page draws in its own coordinates, as tall as it needs;
 * paint() shifts it up by the page's scroll and clips it above the Jogar bar
 * (PAGE_BOTTOM), so a page that grows past the window scrolls (wheel or bar)
 * instead of running under the button. While a page draws, hit areas and the
 * open dropdown's anchor move with it, and the lowest thing drawn sets how far
 * the page can scroll. */
const float PAGE_BOTTOM = H - 92.0f;
bool  g_in_page = false;
float g_page_dy = 0, g_page_end = 0;

void hit(float x, float y, float w, float h, int id)
{
    if (g_in_page) {
        g_page_end = std::max(g_page_end, y + h);
        y -= g_page_dy;
        const float top = std::max(y, 0.0f), bottom = std::min(y + h, PAGE_BOTTOM);
        if (bottom <= top) return;   /* scrolled out of view */
        h = bottom - top; y = top;
    }
    g.hits.push_back({ RectF(x, y, w, h), id });
}

/* round_rect, the glyph colours, g_label, key_glyph and btn_glyph live in cv_port_glyphs.h (shared with the in-game menus). */
using cv_port_glyphs::round_rect;
using cv_port_glyphs::G_LINE;using cv_port_glyphs::G_FILL;using cv_port_glyphs::G_INK;using cv_port_glyphs::G_DIM;
using cv_port_glyphs::g_label;using cv_port_glyphs::key_glyph;using cv_port_glyphs::btn_glyph;

/* Optical vertical centring. A line box centred in a rectangle puts the CAPITALS off-centre when the
 * font's ascent and descent are not balanced around its cap height (Bahnschrift's are not). For each
 * font the capital H is drawn once, the way text() and draw_label() draw, and its ink is measured:
 *   dy   how far text() must move a LineAlignmentCenter line so the caps sit on the box's centre
 *   capc where the caps' centre is below a typographic line's top (draw_label places the line by it)
 * Cached per family, style and size; Arabic and CJK keep the plain line centring. */
struct FontOpt { float dy = 0, capc = -1; };
FontOpt font_opt(const Font& f)
{
    if (g_lang == LANG_AR || g_lang == LANG_JA || g_lang == LANG_ZH || g_lang == LANG_KO) return FontOpt{};
    static std::map<std::wstring, FontOpt> cache;
    const std::wstring nm = font_family_name(f);
    wchar_t key[200]; swprintf(key, 200, L"%ls|%d|%.2f", nm.c_str(), (int)f.GetStyle(), f.GetSize());
    auto it = cache.find(key); if (it != cache.end()) return it->second;
    FontOpt o;
    const float sz = f.GetSize();
    const int N = int(sz * 2) + 16, Hb = std::max(40, int(sz * 1.6f)), CH = Hb + 12;
    auto ink = [&](Bitmap& bm, float& top, float& bot) {
        BitmapData bd{}; Rect lr(0, 0, N, CH); top = bot = -1;
        if (bm.LockBits(&lr, ImageLockModeRead, PixelFormat32bppPARGB, &bd) != Ok) return false;
        for (int j = 0; j < CH; j++) {
            const uint32_t* row = (const uint32_t*)((const BYTE*)bd.Scan0 + j * bd.Stride);
            for (int i = 0; i < N; i++) if ((row[i] >> 24) >= 110) { if (top < 0) top = float(j); bot = float(j); break; }
        }
        bm.UnlockBits(&bd);
        return top >= 0;
    };
    SolidBrush white(Color(255, 255, 255, 255));
    {   /* as text(): the line centred in a rectangle */
        Bitmap bm(N, CH, PixelFormat32bppPARGB); Graphics g2(&bm); g2.Clear(Color(0, 0, 0, 0)); g2.SetTextRenderingHint(TextRenderingHintAntiAlias);
        StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetTrimming(StringTrimmingEllipsisPath); sf.SetFormatFlags(StringFormatFlagsNoWrap);
        g2.DrawString(L"H", 1, &f, RectF(4, 6, float(N - 8), float(Hb)), &sf, &white);
        float t, b; if (ink(bm, t, b)) o.dy = std::round(6 + Hb / 2.f - (t + b + 1) / 2.f);
    }
    {   /* as draw_label(): a typographic line at a point */
        Bitmap bm(N, CH, PixelFormat32bppPARGB); Graphics g2(&bm); g2.Clear(Color(0, 0, 0, 0)); g2.SetTextRenderingHint(TextRenderingHintAntiAlias);
        StringFormat tf(StringFormat::GenericTypographic()); tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
        g2.DrawString(L"H", 1, &f, PointF(4, 6), &tf, &white);
        float t, b; if (ink(bm, t, b)) o.capc = (t + b + 1) / 2.f - 6;
    }
    cache[key] = o;
    return o;
}

void text(Graphics& gr, const std::wstring& t, float x, float y, const Font& f, const Color& c,
          StringAlignment h = StringAlignmentNear, float w = 0, float hh = 0)
{
    if (g_in_page) g_page_end = std::max(g_page_end, y + (hh > 0 ? hh : f.GetHeight(&gr)));
    if (w > 0 && hh > 0) y += font_opt(f).dy;   /* caps on the box's centre */
    SolidBrush b(c);
    /* Arabic reads right to left: embed each text as a right-to-left run so
     * mixed text like "(720p)" and the final full stop land where they belong. */
    if (g_lang == LANG_AR) {
        const std::wstring rtl = L"\u202B" + t + L"\u202C";
        StringFormat sf; sf.SetAlignment(h); sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
        if (w > 0) gr.DrawString(rtl.c_str(), -1, &f, RectF(x, y, w, hh), &sf, &b);
        else { StringFormat s2; gr.DrawString(rtl.c_str(), -1, &f, PointF(x, y), &s2, &b); }
        return;
    }
    /* The fonts draw the PlayStation square (□) tiny: draw it as a box instead,
     * between the text around it. Left-aligned lines only (all the hints). */
    const size_t sq = t.find_first_of(L"□◻");
    if (sq != std::wstring::npos && h == StringAlignmentNear && w > 0 && hh > 0) {
        StringFormat tf(StringFormat::GenericTypographic()); tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
        tf.SetLineAlignment(StringAlignmentCenter);
        const float side = f.GetHeight(&gr) * 0.55f; float cx = x + 2;
        size_t from = 0;
        for (size_t at = sq; ; at = t.find_first_of(L"□◻", from)) {
            const std::wstring part = t.substr(from, at == std::wstring::npos ? std::wstring::npos : at - from);
            if (!part.empty()) {
                RectF m; gr.MeasureString(part.c_str(), -1, &f, PointF(0, 0), &tf, &m);
                gr.DrawString(part.c_str(), -1, &f, RectF(cx, y, std::max(0.f, x + w - cx), hh), &tf, &b);
                cx += m.Width;
            }
            if (at == std::wstring::npos) break;
            Pen box(c, 1.3f); gr.DrawRectangle(&box, cx + 2, y + (hh - side) / 2, side, side);
            cx += side + 4; from = at + 1;
        }
        return;
    }
    StringFormat sf; sf.SetAlignment(h); sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisPath);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    if (w > 0) gr.DrawString(t.c_str(), -1, &f, RectF(x, y, w, hh), &sf, &b);
    else { StringFormat s2; gr.DrawString(t.c_str(), -1, &f, PointF(x, y), &s2, &b); }
}

/* ---------------------------------------------------------------- redesign helpers
 * The launcher draws its UI on a transparent layer (paint()) over the
 * background plate and its drifting letters; these are the shared pieces of
 * the look: condensed display font, letter-spaced labels, panels with corner
 * ticks and the PLAY button's wipe. */
const wchar_t* sx(cv_launcher_stats::Id id) {
    const wchar_t* t = cv_launcher_stats::texts[g_lang][id];
    if (!hk_moved() || !wcschr(t, L'F')) return t;
    static std::map<std::pair<int,int>, std::pair<unsigned,std::wstring>> texts;   /* moved shortcuts, as T() */
    auto& e = texts[{g_lang, int(id)}];
    if (e.first != g_hk_gen) { e.second = hk_rewrite(t); e.first = g_hk_gen; }
    return e.second.c_str();
}

/* Scripts without letter case or with joined letters get no uppercase and no
 * letter spacing (and Arabic never gets a per-character layout). */
bool spaced_ok() { return g_lang != LANG_AR && g_lang != LANG_JA && g_lang != LANG_ZH && g_lang != LANG_KO; }
const wchar_t* locale_of(int lang)
{
    static const wchar_t* const n[LANG_COUNT] = { L"pt-BR", L"en-US", L"es-ES", L"ja-JP", L"fr-FR", L"de-DE", L"it-IT",
                                                  L"pl-PL", L"tr-TR", L"ar-SA", L"zh-CN", L"ko-KR", L"ru-RU" };
    return n[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
std::wstring upper(const std::wstring& t)
{
    if (!spaced_ok() || t.empty()) return t;
    const wchar_t* ln = locale_of(g_lang);
    const int n = LCMapStringEx(ln, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, t.c_str(), (int)t.size(), nullptr, 0, nullptr, nullptr, 0);
    if (n <= 0) return t;
    std::wstring o((size_t)n, L'\0');
    if (LCMapStringEx(ln, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, t.c_str(), (int)t.size(), &o[0], n, nullptr, nullptr, 0) <= 0) return t;
    return o;
}

/* Bahnschrift SemiCondensed (Windows 10+), else Bahnschrift, else the plain face. */
const wchar_t* cond_family_name()
{
    static const wchar_t* const name = []() -> const wchar_t* {
        for (const wchar_t* c : { L"Bahnschrift SemiCondensed", L"Bahnschrift" }) { FontFamily f(c); if (f.IsAvailable()) return c; }
        return nullptr; }();
    return name;
}
struct UiFonts {
    int lang = -1;
    std::unique_ptr<Font> sec, btn, play, idx, hero_k, hero, tile, chip, panel_hd;
};
UiFonts g_uf;
std::map<std::pair<const Font*, wchar_t>, float> g_adv_cache;   /* advance widths of the letter-spaced fonts above */
void ui_fonts_build()
{
    if (g_uf.lang == g_lang && g_uf.sec) return;
    g_uf = UiFonts{}; g_adv_cache.clear();
    g_uf.lang = g_lang;
    const wchar_t* cn = spaced_ok() ? cond_family_name() : nullptr;
    const wchar_t* sn = family(false, g_lang); const wchar_t* cnn = cn ? cn : sn;
    FontFamily sans(sn, ui_fc(sn)), cond(cnn, ui_fc(cnn)), georgia(family(true, LANG_EN));
    auto mk = [&](const FontFamily& f, float px, int style) {
        if (!f.IsStyleAvailable(style)) style = FontStyleRegular;
        auto font = std::make_unique<Font>(&f, px, style, UnitPixel);
        if (font->GetLastStatus() != Ok) font = std::make_unique<Font>(&sans, px, FontStyleRegular, UnitPixel);
        return font;
    };
    g_uf.sec = mk(cond, 15, FontStyleBold);      g_uf.btn = mk(cond, 15, FontStyleBold);
    g_uf.play = mk(cond, 22, FontStyleBold);     g_uf.idx = mk(cond, 13, FontStyleBold);
    g_uf.hero_k = mk(cond, 13, FontStyleBold);   g_uf.panel_hd = mk(cond, 17, FontStyleBold);
    g_uf.hero = mk(georgia, 44, FontStyleBold);
    g_uf.tile = mk(sans, 12, FontStyleRegular);  g_uf.chip = mk(sans, 13, FontStyleRegular);
}
float spaced_advance(Graphics& gr, wchar_t ch, const Font& f, const StringFormat& tf)
{
    const auto key = std::make_pair(&f, ch);
    auto hit_it = g_adv_cache.find(key);
    if (hit_it != g_adv_cache.end()) return hit_it->second;
    RectF m; gr.MeasureString(&ch, 1, &f, PointF(0, 0), &tf, &m);
    g_adv_cache[key] = m.Width;
    return m.Width;
}
/* A label in the condensed font: uppercase, letters spaced by sp pixels. Where the
 * script cannot take it, or the text does not fit, the plain text() draws it. */
void draw_label(Graphics& gr, const std::wstring& raw, float x, float y, float w, float h, const Font& cond, const Font& plain,
                const Color& c, StringAlignment al, float sp, bool up = true)
{
    if (!spaced_ok() || w <= 0 || h <= 0) { text(gr, raw, x, y, plain, c, al, w, h); return; }
    const std::wstring t = up ? upper(raw) : raw;
    StringFormat tf(StringFormat::GenericTypographic());
    tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    auto width_of = [&](float spacing) {
        float tw = 0; for (wchar_t ch : t) tw += spaced_advance(gr, ch, cond, tf);
        return tw + spacing * (t.empty() ? 0.f : float(t.size() - 1));
    };
    float total = width_of(sp);
    if (total > w) { sp = 0; total = width_of(0); }
    if (total > w) {   /* no spacing is not enough: the same face a little smaller, then the plain text */
        const FontFamily& fam = family_of(cond);
        for (float k : { 0.92f, 0.85f }) {
            Font fs(&fam, cond.GetSize() * k, cond.GetStyle(), UnitPixel); RectF m;
            gr.MeasureString(t.c_str(), -1, &fs, PointF(0, 0), &tf, &m);
            if (m.Width > w) continue;
            if (g_in_page) g_page_end = std::max(g_page_end, y + h);
            const float sx0 = al == StringAlignmentCenter ? x + (w - m.Width) / 2 : al == StringAlignmentFar ? x + w - m.Width : x;
            const FontOpt fo2 = font_opt(fs);
            const float ly2 = fo2.capc > 0 ? floorf(y + h / 2 - fo2.capc + .5f) : y + (h - fs.GetHeight(&gr)) / 2;
            SolidBrush b2(c); gr.DrawString(t.c_str(), -1, &fs, PointF(sx0, ly2), &tf, &b2);
            return;
        }
        text(gr, raw, x, y, plain, c, al, w, h); return;
    }
    if (g_in_page) g_page_end = std::max(g_page_end, y + h);
    float cx = al == StringAlignmentCenter ? x + (w - total) / 2 : al == StringAlignmentFar ? x + w - total : x;
    const FontOpt fo = font_opt(cond);
    const float ly = fo.capc > 0 ? floorf(y + h / 2 - fo.capc + .5f) : y + (h - cond.GetHeight(&gr)) / 2;   /* caps on the centre */
    SolidBrush b(c);
    for (wchar_t ch : t) { gr.DrawString(&ch, 1, &cond, PointF(cx, ly), &tf, &b); cx += spaced_advance(gr, ch, cond, tf) + sp; }
}
/* The same label's width, for things placed after it. */
float label_width(Graphics& gr, const std::wstring& raw, const Font& cond, float sp, bool up = true)
{
    const std::wstring t = up ? upper(raw) : raw;
    StringFormat tf(StringFormat::GenericTypographic());
    tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    float tw = 0; for (wchar_t ch : t) tw += spaced_advance(gr, ch, cond, tf);
    return tw + sp * (t.empty() ? 0.f : float(t.size() - 1));
}

/* A panel: square corners, semi-opaque fill, no outline, 10 px ticks at the
 * four corners; "on" adds a 2 px accent bar on the left. */
void corner_ticks(Graphics& gr, float x0, float y0, float x1, float y1)
{
    SolidBrush t(Color(115, 225, 214, 200));
    const float L = 10;
    gr.FillRectangle(&t, x0, y0, L, 1.f);          gr.FillRectangle(&t, x0, y0, 1.f, L);
    gr.FillRectangle(&t, x1 - L, y0, L, 1.f);      gr.FillRectangle(&t, x1 - 1, y0, 1.f, L);
    gr.FillRectangle(&t, x0, y1 - 1, L, 1.f);      gr.FillRectangle(&t, x0, y1 - L, 1.f, L);
    gr.FillRectangle(&t, x1 - L, y1 - 1, L, 1.f); gr.FillRectangle(&t, x1 - 1, y1 - L, 1.f, L);
}
void panel(Graphics& gr, RectF r, bool on = false, bool hot = false, Color accent = C_RED, int alpha = 230, bool ticks = true)
{
    const float x0 = floorf(r.X + .5f), y0 = floorf(r.Y + .5f), x1 = floorf(r.X + r.Width + .5f), y1 = floorf(r.Y + r.Height + .5f);
    /* deeper wine -> dark graphite with stronger opacity & subtle perimeter hairline for crisp contrast over the background */
    const float k = std::min(1.2f, alpha / 230.f); const int up = hot ? 18 : 0;
    const int a0 = std::min(255, int(214 * k) + up), a1 = std::min(255, int(226 * k) + up);
    const Color left_c(a0, hot ? 94 : 76, hot ? 22 : 15, hot ? 34 : 25);
    const Color right_c(a1, hot ? 34 : 23, hot ? 28 : 19, hot ? 30 : 21);
    LinearGradientBrush fill(PointF(x0, y0), PointF(std::max(x1, x0 + 1), y0), left_c, right_c);
    const Color cols[3] = { left_c, right_c, right_c };
    const REAL pos[3] = { 0.f, .45f, 1.f };
    fill.SetInterpolationColors(cols, pos, 3);
    gr.FillRectangle(&fill, x0, y0, x1 - x0, y1 - y0);
    Pen edge(on ? Color(120, accent.GetR(), accent.GetG(), accent.GetB()) : Color(64, 215, 202, 188), 1.f);
    gr.DrawRectangle(&edge, x0, y0, std::max(0.f, x1 - x0 - 1.f), std::max(0.f, y1 - y0 - 1.f));
    if (on) { SolidBrush bar(accent); gr.FillRectangle(&bar, x0, y0, 3.f, y1 - y0); }
    if (ticks) corner_ticks(gr, x0, y0, x1, y1);
}

/* PLAY / RESUME: a flat red rectangle; under the pointer a light grey wipes in
 * from the left in 300 ms (ease-out), and wipes back to red the same way. The
 * face is composed over the cached UI layer (compose_frame), so the wipe does
 * not repaint the page. */
struct PlayFace { bool valid = false, dynamic = false; RectF r; std::wstring label; };
PlayFace g_play;
Bitmap* g_hud_prev = nullptr;   /* HUD_PREVIEW: in-game screenshot for the HUD page; null hides the preview */
Bitmap* g_plate = nullptr;   /* LAUNCHER_BG: the background plate; null falls back to the castle */
struct Wipe { bool gray = false, active = false; ULONGLONG t0 = 0; float q = 1; };
Wipe g_wipe;
bool g_play_static = false;   /* a modal or an open list is over the button: it is drawn into the UI layer */
const Color C_PLAY_GRAY(255, 216, 214, 207), C_PLAY_INK(255, 21, 18, 19);
bool play_hot() { return g_play.valid && g_play.dynamic && (g.hover == ID_PLAY || g.hover == ID_RESUME); }
void wipe_sync(ULONGLONG now)
{
    const bool want = play_hot();
    if (want != g_wipe.gray) { g_wipe.gray = want; g_wipe.t0 = now; g_wipe.q = 0; g_wipe.active = true; }
    if (g_wipe.active) {
        const double u = std::min(1.0, double(now - g_wipe.t0) / 300.0);
        g_wipe.q = float(1.0 - std::pow(1.0 - u, 3.0));
        if (u >= 1.0) { g_wipe.q = 1; g_wipe.active = false; }
    }
}
void play_face_draw(Graphics& gr, RectF r, const std::wstring& label, bool enabled)
{
    const float x0 = floorf(r.X + .5f), y0 = floorf(r.Y + .5f), w = floorf(r.Width + .5f), h = floorf(r.Height + .5f);
    if (!enabled) {
        SolidBrush dim(Color(110, 214, 8, 46)); gr.FillRectangle(&dim, x0, y0, w, h);
    } else {
        const float split = floorf(w * g_wipe.q + .5f);
        const Color left = g_wipe.gray ? C_PLAY_GRAY : C_RED, right = g_wipe.gray ? C_RED : C_PLAY_GRAY;
        SolidBrush bl(left), br(right);
        if (split > 0) gr.FillRectangle(&bl, x0, y0, split, h);
        if (split < w) gr.FillRectangle(&br, x0 + split, y0, w - split, h);
    }
    draw_label(gr, label, x0, y0, w, h, *g_uf.play, *g_uf.play, enabled ? C_PLAY_INK : C_DIM, StringAlignmentCenter, 4.0f);
}

void field(Graphics& gr, RectF r, bool hot, bool active, bool light = false)
{
    const float x0 = floorf(r.X + .5f), y0 = floorf(r.Y + .5f), x1 = floorf(r.X + r.Width + .5f), y1 = floorf(r.Y + r.Height + .5f);
    SolidBrush bg(light ? Color(13, 255, 255, 255) : Color(56, 0, 0, 0));   /* rgba(0,0,0,.22) inside a panel; the light one (tables) rgba(255,255,255,.05) */
    gr.FillRectangle(&bg, x0, y0, x1 - x0, y1 - y0);
    if (hot || active) { SolidBrush lift(Color(15, 255, 255, 255)); gr.FillRectangle(&lift, x0, y0, x1 - x0, y1 - y0); }   /* +rgba(255,255,255,.06) */
    SolidBrush line((hot || active) ? C_RED : Color(64, 225, 214, 200));
    gr.FillRectangle(&line, x0, y1 - 1, x1 - x0, 1.f);
    if (hot) { SolidBrush bar(C_RED); gr.FillRectangle(&bar, x0, y0, 2.f, y1 - y0); }
}

void button(Graphics& gr, RectF r, const std::wstring& label, int id, const Font& f, bool primary = false,
            bool enabled = true)
{
    bool hot = g.hover == id && enabled;
    if (primary && (id == ID_PLAY || id == ID_RESUME)) {
        g_play.valid = true; g_play.r = r; g_play.label = label; g_play.dynamic = enabled && !g_play_static;
        if (!g_play.dynamic) play_face_draw(gr, r, label, enabled);   /* else compose_frame draws it */
        if (enabled) hit(r.X, r.Y, r.Width, r.Height, id);
        return;
    }
    const float x0 = floorf(r.X + .5f), y0 = floorf(r.Y + .5f), x1 = floorf(r.X + r.Width + .5f), y1 = floorf(r.Y + r.Height + .5f);
    if (primary) {
        SolidBrush bg(!enabled ? Color(110, 214, 8, 46) : hot ? Color(255, 236, 34, 68) : C_RED);
        gr.FillRectangle(&bg, x0, y0, x1 - x0, y1 - y0);
    } else {
        SolidBrush bg(hot ? Color(38, 214, 8, 46) : Color(8, 255, 255, 255));
        gr.FillRectangle(&bg, x0, y0, x1 - x0, y1 - y0);
        Pen pen(hot ? C_RED : enabled ? C_FIELD_BD : Color(38, 225, 214, 200), 1);
        gr.DrawRectangle(&pen, x0 + .5f, y0 + .5f, x1 - x0 - 1, y1 - y0 - 1);
    }
    const Color ink = !enabled ? C_DIM : primary ? C_PLAY_INK : C_TEXT;
    draw_label(gr, label, r.X, r.Y, r.Width, r.Height, *g_uf.btn, f, ink, StringAlignmentCenter, 1.5f);
    if (enabled) hit(r.X, r.Y, r.Width, r.Height, id);
}

RectF g_dd_anchor;   /* where the open dropdown was drawn this frame */
const int DD_VISIBLE = 9;  /* rows a dropdown list shows before it scrolls */
const int ID_DD_LIST = 392;   /* the list's background: clicks there do nothing */

void dropdown(Graphics& gr, RectF r, const std::wstring& value, int id, const Font& f, bool enabled = true)
{
    bool hot = g.hover == id && enabled;
    const bool open = id >= 0 && g.open_dd == id;
    field(gr, r, hot, open);
    text(gr, value, r.X + 12, r.Y, f, enabled ? C_TEXT : C_DIM, StringAlignmentNear, r.Width - 36, r.Height);
    /* a thin chevron (two lines), up while the list is open */
    Pen ap(enabled ? Color(255, 163, 155, 143) : Color(255, 80, 72, 70), 1.5f);
    ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound); ap.SetLineJoin(LineJoinRound);
    const float acx = r.X + r.Width - 16, acy = r.Y + r.Height / 2 + (open ? 1.5f : -1.5f), d = open ? -1.f : 1.f;
    PointF chev[3] = { PointF(acx - 4, acy - 2 * d), PointF(acx, acy + 2 * d), PointF(acx + 4, acy - 2 * d) };
    gr.DrawLines(&ap, chev, 3);
    if (enabled) hit(r.X, r.Y, r.Width, r.Height, id);
    if (id >= 0 && id == g.open_dd) { g_dd_anchor = r; g_dd_anchor.Y -= g_page_dy; }
}

void section(Graphics& gr, const std::wstring& t, float x, float y, float w, const Font& f)
{
    draw_label(gr, t, x, y + 3, w, 20, *g_uf.sec, f, C_TEXT, StringAlignmentNear, 3.0f);
    const float ry = floorf(y + 26), rx = floorf(x);
    SolidBrush line(C_LINE), red(C_RED);
    gr.FillRectangle(&line, rx, ry, w, 1.f);       /* hairline to the end ... */
    gr.FillRectangle(&red, rx, ry, 30.f, 2.f);     /* ... 30 px of accent at its start */
}


/* Release shown under the sidebar, beside the credit. Bump it per release. */
const wchar_t* const k_launcher_version = L"v2.9.5";
extern "C" const wchar_t* cv_launcher_version(void) { return k_launcher_version; }   /* cv_discord.cpp */

/* ---------------------------------------------------------------- updates
 * cv_updater.h does the network and file work on threads of its own, which
 * post WM_UPDATE back here; the window shows the offer, the download and
 * the result as a dialog over the launcher. k_launcher_version is the
 * version compared with the release's tag. */
namespace upd_text = cv_update_text;
const wchar_t* ux(upd_text::Id id) { return upd_text::texts[g_lang][id]; }
const UINT WM_UPDATE = WM_APP + 30;
enum { UPD_MSG_CHECKED = 1, UPD_MSG_PROGRESS, UPD_MSG_INSTALLING, UPD_MSG_FINISHED };   /* WM_UPDATE's wp */
enum UpdStep { UPD_NONE, UPD_CHECKING, UPD_OFFER, UPD_DOWNLOADING, UPD_INSTALLING, UPD_FAILED };
struct UpdState {
    UpdStep step = UPD_NONE;
    bool manual = false;            /* "Procurar agora": also report "up to date" and errors */
    cv_update::Release rel;
    std::wstring notes;             /* rel.notes made readable */
    float notes_scroll=0,notes_max=0,notes_height=0,notes_grab=0,notes_width=0;
    bool notes_drag=false;int notes_lang=-1;
    std::wstring measured_notes;
    RectF notes_box,notes_view,notes_track,notes_thumb;
    cv_update::Progress prog;
    cv_update::Error err = cv_update::OK;
    std::wstring status;            /* the line beside "Procurar agora" */
};
UpdState g_upd;
struct UpdCheck { cv_update::Error err; cv_update::Release rel; };

std::wstring upd_fill(std::wstring t, const std::wstring& a, const std::wstring& b = L"")
{
    if (size_t at = t.find(L"%1"); at != std::wstring::npos) t.replace(at, 2, a);
    if (size_t at = t.find(L"%2"); at != std::wstring::npos) t.replace(at, 2, b);
    return t;
}
const wchar_t* upd_error_text(cv_update::Error e)
{
    switch (e) {
    case cv_update::ERR_NO_RELEASE:  return ux(upd_text::ERR_NO_RELEASE);
    case cv_update::ERR_NO_PACKAGE:  return ux(upd_text::ERR_NO_PACKAGE);
    case cv_update::ERR_DOWNLOAD: case cv_update::ERR_CANCELED: return ux(upd_text::ERR_DOWNLOAD);
    case cv_update::ERR_CHECKSUM:    return ux(upd_text::ERR_CHECKSUM);
    case cv_update::ERR_EXTRACT:     return ux(upd_text::ERR_EXTRACT);
    case cv_update::ERR_BAD_PACKAGE: return ux(upd_text::ERR_BAD_PACKAGE);
    case cv_update::ERR_WRITE:       return ux(upd_text::ERR_WRITE);
    default:                         return ux(upd_text::ERR_NETWORK);
    }
}
/* Release notes are Markdown: drop the heading marks and bold, show bullets. */
std::wstring upd_plain_notes(const std::wstring& md)
{
    std::wstring out, line;
    auto flush = [&] {
        size_t i = line.find_first_not_of(L" \t");
        std::wstring l = i == std::wstring::npos ? L"" : line.substr(i);
        while (!l.empty() && l[0] == L'#') l.erase(0, 1);
        if (l.size() > 1 && (l[0] == L'-' || l[0] == L'*') && l[1] == L' ') l = L"•" + l.substr(1);
        for (size_t at; (at = l.find(L"**")) != std::wstring::npos; ) l.erase(at, 2);
        i = l.find_first_not_of(L" \t");
        out += (i == std::wstring::npos ? L"" : l.substr(i)) + L"\n";
        line.clear();
    };
    for (wchar_t c : md) { if (c == L'\r') continue; if (c == L'\n') flush(); else line += c; }
    if (!line.empty()) flush();
    while (!out.empty() && (out.back() == L'\n' || out.back() == L' ')) out.pop_back();
    return out;
}

void upd_check(bool manual)
{
    if (g_upd.step != UPD_NONE) return;
    g_upd.step = UPD_CHECKING; g_upd.manual = manual; g_upd.status.clear();
    const HWND hwnd = g.hwnd;
    std::thread([hwnd] {
        auto* r = new UpdCheck{};
        try{r->err = cv_update::fetch_latest(&r->rel);}catch(...){r->err=cv_update::ERR_NETWORK;}
        if (!PostMessageW(hwnd, WM_UPDATE, UPD_MSG_CHECKED, LPARAM(r))) delete r;
    }).detach();
}
void upd_start_install()
{
    wchar_t self[MAX_PATH]; GetModuleFileNameW(NULL, self, MAX_PATH);
    const fs::path exe(self);
    g_upd.step = UPD_DOWNLOADING; g_upd.prog.done = 0; g_upd.prog.total = g_upd.rel.asset_size; g_upd.prog.cancel = false;
    const HWND hwnd = g.hwnd;
    const cv_update::Release rel = g_upd.rel;
    std::thread([hwnd, rel, exe] {
        std::atomic<bool> busy{true};
        std::thread tick([&] {   /* the bar moves ten times a second */
            while (busy) { PostMessageW(hwnd, WM_UPDATE, UPD_MSG_PROGRESS, 0); Sleep(100); }
        });
        fs::path zip;
        cv_update::Error e=cv_update::ERR_DOWNLOAD;
        try{e = cv_update::download(rel, cv_update::work_dir(), &g_upd.prog, &zip);}catch(...){e=cv_update::ERR_DOWNLOAD;}
        busy = false; tick.join();
        if(e==cv_update::OK&&g_upd.prog.cancel)e=cv_update::ERR_CANCELED;
        if (e == cv_update::OK) {
            PostMessageW(hwnd, WM_UPDATE, UPD_MSG_INSTALLING, 0);
            try{
                auto install_directory=exe.parent_path();
                std::wstring entry_name=exe.filename().wstring();
#ifdef CV_DISTRIBUTION
                if(install_directory.filename()==L"bin" &&
                   fs::is_regular_file(install_directory.parent_path()/L"Code Veronica.exe")) {
                    install_directory=install_directory.parent_path();
                    entry_name=L"Code Veronica.exe";
                }
#endif
                e=cv_update::install(zip,install_directory,entry_name);
            }catch(...){e=cv_update::ERR_WRITE;}
        }
        PostMessageW(hwnd, WM_UPDATE, UPD_MSG_FINISHED, LPARAM(e));
    }).detach();
}
/* The new files are in place: start the new executable, which deletes the
 * old copies once this process has gone (cv_update::cleanup), and leave. */
void upd_relaunch()
{
    wchar_t self[MAX_PATH]; GetModuleFileNameW(NULL, self, MAX_PATH);
    wchar_t cwd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, cwd);
    SetEnvironmentVariableW(L"CV_UPDATE_DONE", std::to_wstring(GetCurrentProcessId()).c_str());
    std::wstring cmd = L"\"" + std::wstring(self) + L"\"";
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
    if (CreateProcessW(self, &cmd[0], NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        ExitProcess(0);
    }
    SetEnvironmentVariableW(L"CV_UPDATE_DONE",nullptr);
    g_upd.step=UPD_FAILED;g_upd.err=cv_update::ERR_WRITE;
    InvalidateRect(g.hwnd,nullptr,FALSE);
}

/* The offer and a failure ask for an answer, so they come as a dialog; the
 * download and the install run in a card at the foot of the sidebar while
 * the rest of the launcher stays usable. */
bool upd_modal() { return g_upd.step == UPD_OFFER || g_upd.step == UPD_FAILED; }
bool upd_busy() { return g_upd.step == UPD_DOWNLOADING || g_upd.step == UPD_INSTALLING; }
void draw_update_card(Graphics& gr, const Font& body, const Font& fsm)
{
    if (!upd_busy()) return;
    const bool installing = g_upd.step == UPD_INSTALLING;   /* no numbers and no Cancel then */
    const float x = 12, w = SIDE - 24.0f, h = installing ? 82.0f : 138.0f, y = H - 12 - h, px = x + 12, pw = w - 24;
    panel(gr, RectF(x, y, w, h), true, false, C_RED, 244);
    {   /* "Instalando… o launcher vai reabrir sozinho." takes two lines here */
        StringFormat wrap; wrap.SetTrimming(StringTrimmingEllipsisWord);
        if (g_lang == LANG_AR) wrap.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
        SolidBrush ink(C_TEXT);
        gr.DrawString(ux(installing ? upd_text::INSTALLING : upd_text::DOWNLOADING), -1, &fsm, RectF(px, y + 10, pw, 40), &wrap, &ink);
    }
    const uint64_t done = g_upd.prog.done, total = g_upd.prog.total;
    const float frac = installing ? 1.0f : total ? std::min(1.0f, float(double(done) / double(total))) : 0.0f;
    if (!installing) {
        wchar_t b[96];
        if (total) swprintf(b, 96, L"%d%%   %.1f / %.1f MB", int(frac * 100), done / 1048576.0, total / 1048576.0);
        else swprintf(b, 96, L"%.1f MB", done / 1048576.0);
        text(gr, b, px, y + 50, fsm, C_DIM, StringAlignmentNear, pw, 20);
    }
    RectF bar(px, y + (installing ? 58.0f : 76.0f), pw, 10);
    GraphicsPath* tp = round_rect(bar, 5); SolidBrush track(C_FIELD); gr.FillPath(&track, tp);
    Pen tb(C_FIELD_BD, 1); gr.DrawPath(&tb, tp); delete tp;
    if (frac > 0.01f) {
        GraphicsPath* fp = round_rect(RectF(bar.X, bar.Y, std::max(10.0f, bar.Width * frac), bar.Height), 5);
        SolidBrush fill(installing ? C_RED : C_RED_HI); gr.FillPath(&fill, fp); delete fp;
    }
    if (!installing) button(gr, RectF(px, y + 96, pw, 30), ux(upd_text::CANCEL), ID_UPD_CANCEL, body);
}

/* Release notes scroll independently of the page behind this modal. The
 * complete wrapped text is measured, then drawn under a viewport clip. */
void upd_notes_scroll_to(float offset)
{
    const float value=std::clamp(offset,0.f,g_upd.notes_max);
    if(value!=g_upd.notes_scroll){g_upd.notes_scroll=value;InvalidateRect(g.hwnd,nullptr,FALSE);}
}
void upd_notes_drag_to(float y)
{
    const float travel=g_upd.notes_track.Height-g_upd.notes_thumb.Height;
    if(travel>0)upd_notes_scroll_to((y-g_upd.notes_grab-g_upd.notes_track.Y)/travel*g_upd.notes_max);
}
void draw_update_notes(Graphics& gr,RectF box,const Font& font)
{
    g_upd.notes_box=box;g_upd.notes_view=RectF(box.X+12,box.Y+10,box.Width-42,box.Height-20);
    const RectF view=g_upd.notes_view;
    const std::wstring value=g_upd.notes.empty()?ux(upd_text::NO_NOTES):g_upd.notes;
    StringFormat wrap;wrap.SetTrimming(StringTrimmingNone);
    if(g_lang==LANG_AR)wrap.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
    if(g_upd.measured_notes!=value||g_upd.notes_width!=view.Width||g_upd.notes_lang!=g_lang){
        RectF measured;gr.MeasureString(value.c_str(),-1,&font,RectF(0,0,view.Width,1000000.f),&wrap,&measured);
        g_upd.notes_height=std::ceil(measured.Height)+2.f;
        g_upd.measured_notes=value;g_upd.notes_width=view.Width;g_upd.notes_lang=g_lang;
    }
    g_upd.notes_max=std::max(0.f,g_upd.notes_height-view.Height);
    g_upd.notes_scroll=std::clamp(g_upd.notes_scroll,0.f,g_upd.notes_max);
    SolidBrush bg(Color(60,0,0,0));gr.FillRectangle(&bg,box);Pen border(C_LINE,1);gr.DrawRectangle(&border,box);
    GraphicsState saved=gr.Save();gr.SetClip(view,CombineModeIntersect);
    SolidBrush ink(g_upd.notes.empty()?C_DIM:C_TEXT);
    gr.DrawString(value.c_str(),-1,&font,RectF(view.X,view.Y-g_upd.notes_scroll,view.Width,std::max(view.Height,g_upd.notes_height)),&wrap,&ink);
    gr.Restore(saved);
    g_upd.notes_track=g_upd.notes_thumb=RectF();
    if(g_upd.notes_max>0){
        RectF track(box.GetRight()-17,box.Y+8,10,box.Height-16);
        const float size=std::max(24.f,track.Height*view.Height/g_upd.notes_height);
        RectF thumb(track.X,track.Y+(track.Height-size)*g_upd.notes_scroll/g_upd.notes_max,track.Width,size);
        g_upd.notes_track=track;g_upd.notes_thumb=thumb;
        SolidBrush tb(Color(255,45,37,39));gr.FillRectangle(&tb,track);
        SolidBrush sb(g_upd.notes_drag||g.hover==ID_UPD_NOTES_THUMB?C_RED_HI:C_RED);GraphicsPath* shape=round_rect(thumb,4);gr.FillPath(&sb,shape);delete shape;
        hit(track.X-3,track.Y,track.Width+6,track.Height,ID_UPD_NOTES_TRACK);
        hit(thumb.X-3,thumb.Y,thumb.Width+6,thumb.Height,ID_UPD_NOTES_THUMB);
    }
}

/* The dialog, over everything; while it is up only its controls answer. */
void draw_update_dialog(Graphics& gr, const Font& title, const Font& body, const Font& fsm)
{
    if (!upd_modal()) return;
    g.hits.clear();
    SolidBrush dim(Color(210, 8, 8, 10)); gr.FillRectangle(&dim, 0, 0, W, H);
    const float bw = 620, bh = 440, x = (W - bw) / 2, y = (H - bh) / 2, px = x + 30, pw = bw - 60;
    panel(gr, RectF(x, y, bw, bh), true, false, C_RED, 248);
    const bool failed = g_upd.step == UPD_FAILED;
    float cy = y + 26;
    text(gr, ux(failed ? upd_text::FAILED : upd_text::TITLE), px, cy, title, failed ? C_RED_HI : C_TEXT, StringAlignmentNear, pw, 32);
    cy += 40;
    text(gr, upd_fill(ux(upd_text::VERSIONS), k_launcher_version, g_upd.rel.tag), px, cy, body, C_DIM, StringAlignmentNear, pw, 22);
    cy += 34;
    Pen line(C_LINE, 1); gr.DrawLine(&line, px, cy, px + pw, cy);
    cy += 14;
    StringFormat wrap; wrap.SetTrimming(StringTrimmingEllipsisWord);
    if (g_lang == LANG_AR) wrap.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
    if (failed) {
        SolidBrush ink(C_TEXT);
        gr.DrawString(upd_error_text(g_upd.err), -1, &body, RectF(px, cy, pw, 120), &wrap, &ink);
    } else {
        text(gr, ux(upd_text::NOTES), px, cy, body, C_RED_HI, StringAlignmentNear, pw, 22);
        cy += 28;
        draw_update_notes(gr,RectF(px,cy,pw,178),fsm);
        cy += 190;
        text(gr, ux(upd_text::KEEP_NOTE), px, cy, fsm, C_DIM, StringAlignmentNear, pw, 20);
    }
    const float by = y + bh - 66;
    if (g_upd.step == UPD_OFFER) {
        button(gr, RectF(x + bw - 30 - 180, by, 180, 40), ux(upd_text::INSTALL), ID_UPD_INSTALL, body, true);
        button(gr, RectF(x + bw - 30 - 180 - 14 - 150, by, 150, 40), ux(upd_text::LATER), ID_UPD_LATER, body);
    } else {
        button(gr, RectF(x + bw - 30 - 150, by, 150, 40), ux(upd_text::CLOSE), ID_UPD_CLOSE, body);
    }
}

/* WM_UPDATE: a step of the check or the install has finished. */
void upd_message(WPARAM wp, LPARAM lp)
{
    if (wp == UPD_MSG_CHECKED) {
        std::unique_ptr<UpdCheck> r(reinterpret_cast<UpdCheck*>(lp));
        const bool manual = g_upd.manual;
        g_upd.step = UPD_NONE;
        if (r->err != cv_update::OK) {
            /* the check at start stays quiet when offline or nothing is published */
            g_upd.status = manual ? upd_error_text(r->err) : L"";
        } else if (cv_update::compare_versions(r->rel.tag, k_launcher_version) <= 0) {
            g_upd.status = manual ? upd_fill(ux(upd_text::LATEST), k_launcher_version) : L"";
        } else if (!g.running) {   /* never over the running game's menu */
            g_upd.rel = r->rel; g_upd.notes = upd_plain_notes(r->rel.notes);
            g_upd.notes_scroll=0;g_upd.notes_drag=false;g_upd.notes_lang=-1;
            g_upd.step = UPD_OFFER; g.open_dd = -1; g.hover = -1;
        }
    } else if (wp == UPD_MSG_INSTALLING) {
        g_upd.step = UPD_INSTALLING;
    } else if (wp == UPD_MSG_FINISHED) {
        const auto e = cv_update::Error(lp);
        if (e == cv_update::OK) upd_relaunch();   /* returns only if the new executable did not start */
        else if (e == cv_update::ERR_CANCELED) { g_upd.step = UPD_NONE; g_upd.status.clear(); }
        else { g_upd.step = UPD_FAILED; g_upd.err = e; }
    }
    InvalidateRect(g.hwnd, NULL, FALSE);
}

/* ---------------------------------------------------------------- pages */
namespace design=cv_launcher_design;
const wchar_t* lx(design::Id id){return design::texts[g_lang][id];}
const wchar_t* region_name(int i){return T(i==2?S_REGION_JP:i==1?S_REGION_US:S_REGION_EU);}
const int region_order[]={2,1,0};
/* A small flag for a k_versions slot (0 Europe, 1 America, 2 Japan), drawn as vectors. */
void flag(Graphics& gr,int region,float x,float y,float w,float h){
 GraphicsState st=gr.Save();gr.SetSmoothingMode(SmoothingModeAntiAlias);
 if(region==2){SolidBrush white(Color(255,245,245,245)),red(Color(255,188,0,45));gr.FillRectangle(&white,x,y,w,h);
  const float d=h*0.6f;gr.FillEllipse(&red,x+(w-d)/2,y+(h-d)/2,d,d);}
 else if(region==1){SolidBrush red(Color(255,178,34,52)),white(Color(255,245,245,245)),blue(Color(255,60,59,110));
  const int stripes=7;const float sh=h/stripes;
  for(int k=0;k<stripes;k++)gr.FillRectangle(k%2?&white:&red,x,y+k*sh,w,sh+0.3f);
  const float cw=w*0.42f,ch=sh*4;gr.FillRectangle(&blue,x,y,cw,ch);
  for(int r=0;r<3;r++)for(int c=0;c<3;c++)gr.FillEllipse(&white,x+cw*(0.2f+c*0.3f)-0.6f,y+ch*(0.2f+r*0.3f)-0.6f,1.2f,1.2f);}
 else{SolidBrush blue(Color(255,0,51,153)),gold(Color(255,255,204,0));gr.FillRectangle(&blue,x,y,w,h);
  const float cx=x+w/2,cy=y+h/2,r=h*0.33f;
  for(int k=0;k<12;k++){const float a=k*0.5235988f;gr.FillEllipse(&gold,cx+r*cosf(a)-0.9f,cy+r*sinf(a)-0.9f,1.8f,1.8f);}}
 Pen edge(Color(90,0,0,0),1.f);gr.DrawRectangle(&edge,x,y,w,h);
 gr.Restore(st);
}
/* Bicubic scaling of the castle and the PIC1/ICON0 art is the slow part of a
 * repaint, and a scroll repaints every wheel tick: scale each image once per
 * box size and copy it 1:1 afterwards. */
struct FitCache { Bitmap* src; int w, h; bool cover; Bitmap* out; };
std::vector<FitCache> g_fit_cache;
void image_fit_forget(){for(auto& c:g_fit_cache)delete c.out;g_fit_cache.clear();}
void image_fit(Graphics& gr,Bitmap* image,RectF box,bool cover=false){
 if(!image||!image->GetWidth()||!image->GetHeight())return;
 const int bw=int(box.Width+.5f),bh=int(box.Height+.5f);if(bw<=0||bh<=0)return;
 Bitmap* scaled=nullptr;
 for(auto& c:g_fit_cache)if(c.src==image&&c.w==bw&&c.h==bh&&c.cover==cover){scaled=c.out;break;}
 if(!scaled){
  const float iw=float(image->GetWidth()),ih=float(image->GetHeight());
  const float scale=cover?std::max(bw/iw,bh/ih):std::min(bw/iw,bh/ih);
  scaled=new Bitmap(bw,bh,PixelFormat32bppPARGB);
  {Graphics sg(scaled);sg.SetInterpolationMode(InterpolationModeHighQualityBicubic);sg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
   sg.DrawImage(image,RectF((bw-iw*scale)/2,(bh-ih*scale)/2,iw*scale,ih*scale));}
  g_fit_cache.push_back({image,bw,bh,cover,scaled});
 }
 gr.DrawImage(scaled,int(box.X+.5f),int(box.Y+.5f),bw,bh);
}
void library_art(){
 for(int i=0;i<3;i++){
  if(g.art_path[i]==g.s.region_game[i])continue;g.art_path[i]=g.s.region_game[i];
  image_fit_forget();
  delete g.cover[i];delete g.cover_bg[i];g.cover[i]=g.cover_bg[i]=nullptr;
  if(g.art_path[i].empty())continue;
  auto load=[&](const wchar_t* name)->Bitmap*{const auto path=fs::path(g.art_path[i])/name;std::error_code ec;if(!fs::is_regular_file(path,ec))return nullptr;auto* img=new Bitmap(path.c_str());if(img->GetLastStatus()!=Ok||!img->GetWidth()||!img->GetHeight()){delete img;return nullptr;}return img;};
  g.cover[i]=load(L"ICON0.PNG");g.cover_bg[i]=load(L"PIC1.PNG");
 }
}
void nav_icon(Graphics& gr,int page,float x,float y,Color color){
 Pen p(color,1.5f);p.SetLineJoin(LineJoinRound);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);
 if(page==P_INICIO){gr.DrawRectangle(&p,x,y,23.f,15.f);gr.DrawLine(&p,x+11,y+16,x+11,y+21);gr.DrawLine(&p,x+5,y+21,x+18,y+21);}
 else if(page==P_HUD){gr.DrawArc(&p,x+1,y+1,22.f,22.f,90.f,270.f);gr.DrawArc(&p,x+5,y+5,14.f,14.f,90.f,210.f);gr.DrawLine(&p,x+15,y+19,x+24,y+19);gr.DrawLine(&p,x+19,y+15,x+19,y+23);}
 else if(page==P_TROPHIES){
  // Original compact cup silhouette: rolled rim, curved handles, fluted bowl,
  // narrow stem and stepped pedestal. Drawn as vectors at the sidebar scale.
  GraphicsState saved=gr.Save();gr.TranslateTransform(x,y);gr.ScaleTransform(1.f,1.f);
  Pen outline(color,1.15f);outline.SetLineJoin(LineJoinRound);outline.SetStartCap(LineCapRound);outline.SetEndCap(LineCapRound);
  GraphicsPath cup;cup.StartFigure();cup.AddBezier(5.f,3.f,5.5f,12.5f,7.4f,15.f,12.f,15.8f);cup.AddBezier(12.f,15.8f,16.6f,15.f,18.5f,12.5f,19.f,3.f);gr.DrawPath(&outline,&cup);
  gr.DrawEllipse(&outline,4.f,0.7f,16.f,3.f);gr.DrawLine(&outline,5.f,4.f,19.f,4.f);
  GraphicsPath left;left.AddBezier(4.6f,4.7f,-1.f,2.f,-1.f,13.f,8.f,15.f);left.StartFigure();left.AddBezier(4.7f,6.5f,1.3f,5.f,2.f,11.f,6.5f,12.7f);gr.DrawPath(&outline,&left);
  GraphicsPath right;right.AddBezier(19.4f,4.7f,25.f,2.f,25.f,13.f,16.f,15.f);right.StartFigure();right.AddBezier(19.3f,6.5f,22.7f,5.f,22.f,11.f,17.5f,12.7f);gr.DrawPath(&outline,&right);
  gr.DrawLine(&outline,8.f,5.5f,9.f,11.8f);gr.DrawLine(&outline,11.f,5.7f,11.4f,13.7f);
  gr.DrawEllipse(&outline,10.f,16.f,4.f,1.8f);gr.DrawLine(&outline,11.f,18.f,10.f,20.f);gr.DrawLine(&outline,13.f,18.f,14.f,20.f);
  gr.DrawRectangle(&outline,8.f,20.f,8.f,2.f);gr.DrawRectangle(&outline,6.f,22.f,12.f,2.f);gr.DrawLine(&outline,4.f,25.f,20.f,25.f);gr.Restore(saved);
 }
 else if(page==P_JOGO){gr.DrawEllipse(&p,x+1,y,22.f,22.f);gr.DrawEllipse(&p,x+9,y+8,6.f,6.f);gr.DrawArc(&p,x+5,y+4,14.f,14.f,200.f,70.f);}
 else if(page==P_PATCHES){GraphicsState s=gr.Save();gr.TranslateTransform(x+12,y+11);gr.RotateTransform(-45.f);GraphicsPath band;band.AddArc(-14.f,-5.f,10.f,10.f,90.f,180.f);band.AddArc(4.f,-5.f,10.f,10.f,270.f,180.f);band.CloseFigure();gr.DrawPath(&p,&band);gr.DrawLine(&p,-5.f,-5.f,-5.f,5.f);gr.DrawLine(&p,5.f,-5.f,5.f,5.f);for(int a=0;a<2;a++)for(int b=0;b<2;b++)gr.DrawLine(&p,-2.f+b*4,-2.f+a*4,-1.5f+b*4,-2.f+a*4);gr.Restore(s);}
 else if(page==P_SRT){gr.DrawEllipse(&p,x+2,y+3,20.f,20.f);gr.DrawLine(&p,x+9,y,x+15,y);gr.DrawLine(&p,x+12,y,x+12,y+3);gr.DrawLine(&p,x+20,y+4,x+22,y+6);gr.DrawLine(&p,x+12,y+13,x+12,y+8);gr.DrawLine(&p,x+12,y+13,x+16,y+15);}
 else if(page==P_CONTROLES){GraphicsPath path;PointF a[]={{x+4,y+3},{x+20,y+3},{x+25,y+18},{x+21,y+22},{x+16,y+15},{x+8,y+15},{x+2,y+22},{x-2,y+18}};path.AddPolygon(a,8);gr.DrawPath(&p,&path);gr.DrawLine(&p,x+4,y+8,x+10,y+8);gr.DrawLine(&p,x+7,y+5,x+7,y+11);gr.DrawEllipse(&p,x+17,y+7,2.f,2.f);}
 else if(page==P_ATALHOS){gr.DrawRectangle(&p,x,y+2,24.f,17.f);for(int a=0;a<3;a++)for(int b=0;b<6;b++)gr.DrawLine(&p,x+3+b*3,y+6+a*4,x+4+b*3,y+6+a*4);}
 else if(page==P_DESEMPENHO){for(int a=0;a<4;a++)gr.DrawRectangle(&p,x+a*6,y+17-a*5,4.f,7.f+a*5);}
 else if(page==P_PERF_OV){gr.DrawRectangle(&p,x+1,y+3,22.f,17.f);PointF wv[]={{x+4,y+13},{x+8,y+13},{x+10.5f,y+7},{x+13.5f,y+16},{x+16,y+11},{x+20,y+11}};gr.DrawLines(&p,wv,6);}
 else if(page==P_AVANCADO){GraphicsPath gear;PointF t[32];for(int k=0;k<8;k++){const float a=k*0.785398f,d[4]={-0.26f,-0.13f,0.13f,0.26f},r[4]={8.f,11.f,11.f,8.f};for(int j=0;j<4;j++)t[k*4+j]=PointF(x+12+r[j]*cosf(a+d[j]),y+12+r[j]*sinf(a+d[j]));}gear.AddPolygon(t,32);gr.DrawPath(&p,&gear);gr.DrawEllipse(&p,x+8.5f,y+8.5f,7.f,7.f);}
 else if(page==P_LOG){gr.DrawRectangle(&p,x+1,y+2,22.f,19.f);gr.DrawLine(&p,x+5,y+8,x+9,y+11.5f);gr.DrawLine(&p,x+9,y+11.5f,x+5,y+15);gr.DrawLine(&p,x+11,y+15,x+18,y+15);}
 else if(page==P_INVENTARIO){gr.DrawLine(&p,x+2,y+22,x+15,y+9);gr.DrawLine(&p,x+15,y+9,x+17,y+11);gr.DrawLine(&p,x+17,y+11,x+4,y+24);
  const float sx=x+19,sy=y+5;gr.DrawLine(&p,sx,sy-4,sx,sy+4);gr.DrawLine(&p,sx-4,sy,sx+4,sy);gr.DrawLine(&p,x+9,y+3,x+9,y+7);gr.DrawLine(&p,x+7,y+5,x+11,y+5);gr.DrawLine(&p,x+23,y+14,x+23,y+16);gr.DrawLine(&p,x+22,y+15,x+24,y+15);}
 else if(page==P_SAVES){gr.DrawRectangle(&p,x+1,y+1,22.f,22.f);gr.DrawRectangle(&p,x+6,y+1,12.f,7.f);gr.DrawLine(&p,x+14,y+3,x+14,y+6);gr.DrawRectangle(&p,x+5,y+13,14.f,10.f);}
 else if(page==P_MODS){GraphicsPath piece;piece.AddLine(x+3,y+6,x+8,y+6);piece.AddLine(x+8,y+6,x+8,y+4);piece.AddArc(x+8,y+1,6.f,6.f,180.f,180.f);piece.AddLine(x+14,y+4,x+14,y+6);piece.AddLine(x+14,y+6,x+19,y+6);piece.AddLine(x+19,y+6,x+19,y+11);piece.AddLine(x+19,y+11,x+21,y+11);piece.AddArc(x+18,y+11,6.f,6.f,270.f,180.f);piece.AddLine(x+21,y+17,x+19,y+17);piece.AddLine(x+19,y+17,x+19,y+22);piece.AddLine(x+19,y+22,x+3,y+22);piece.CloseFigure();gr.DrawPath(&p,&piece);}
 else{gr.DrawRectangle(&p,x+3,y,18.f,24.f);for(int a=0;a<3;a++)gr.DrawLine(&p,x+7,y+6+a*5,x+17,y+6+a*5);}
}
void brand(Graphics& gr,float x,float y,float width){
 if(g.brand_logo){image_fit(gr,g.brand_logo,RectF(x,y,width,96.f));return;}
 FontFamily face(L"Impact");Font logo(&face,34,FontStyleRegular,UnitPixel);SolidBrush ink(C_TEXT);StringFormat sf;sf.SetFormatFlags(StringFormatFlagsNoWrap);GraphicsState saved=gr.Save();gr.TranslateTransform(x,y);gr.ScaleTransform(width/218.f,1.f);gr.DrawString(L"RESIDENT EVIL",-1,&logo,PointF(0,0),&sf,&ink);gr.Restore(saved);
 FontFamily serif(L"Georgia");Font hint_font(&serif,14,FontStyleBold,UnitPixel);text(gr,L"CODE: VERONICA X",x,y+44,hint_font,C_RED_HI,StringAlignmentNear,width,25);
}
// Flat vector glyphs: no button outline, tile, or enclosing decoration.
void social_icon(Graphics& gr,int index,float x,float y,Color color)
{
    GraphicsState saved=gr.Save();gr.TranslateTransform(x,y);gr.ScaleTransform(28.f/24.f,28.f/24.f);
    SolidBrush ink(color);
    GraphicsPath shape;
    if(index==1){
        shape.AddArc(0.f,3.f,8.f,8.f,180.f,90.f);shape.AddArc(16.f,3.f,8.f,8.f,270.f,90.f);
        shape.AddArc(16.f,13.f,8.f,8.f,0.f,90.f);shape.AddArc(0.f,13.f,8.f,8.f,90.f,90.f);shape.CloseFigure();
        PointF play[]={{9.5f,7.5f},{16.5f,12.f},{9.5f,16.5f}};shape.AddPolygon(play,3);
        gr.FillPath(&ink,&shape); // alternate fill leaves the play triangle transparent
    }else{
        // Primer Octicons mark-github-16, MIT; see launcher_art/github-octicons-LICENSE.txt.
        gr.ScaleTransform(1.5f,1.5f);
        shape.AddBezier(6.76600f,11.32800f,4.70300f,11.07800f,3.25000f,9.59400f,3.25000f,7.67200f);
        shape.AddBezier(3.25000f,7.67200f,3.25000f,6.89100f,3.53100f,6.04700f,4.00000f,5.48400f);
        shape.AddBezier(4.00000f,5.48400f,3.79700f,4.96900f,3.82800f,3.87500f,4.06300f,3.42200f);
        shape.AddBezier(4.06300f,3.42200f,4.68800f,3.34400f,5.53100f,3.67200f,6.03100f,4.12500f);
        shape.AddBezier(6.03100f,4.12500f,6.62500f,3.93800f,7.25000f,3.84400f,8.01600f,3.84400f);
        shape.AddBezier(8.01600f,3.84400f,8.78100f,3.84400f,9.40600f,3.93800f,9.96900f,4.10900f);
        shape.AddBezier(9.96900f,4.10900f,10.45300f,3.67200f,11.31300f,3.34400f,11.93800f,3.42200f);
        shape.AddBezier(11.93800f,3.42200f,12.15600f,3.84400f,12.18800f,4.93700f,11.98400f,5.46900f);
        shape.AddBezier(11.98400f,5.46900f,12.48400f,6.06200f,12.75000f,6.85900f,12.75000f,7.67200f);
        shape.AddBezier(12.75000f,7.67200f,12.75000f,9.59400f,11.29700f,11.04700f,9.20300f,11.31200f);
        shape.AddBezier(9.20300f,11.31200f,9.73400f,11.65600f,10.09300f,12.40600f,10.09300f,13.26600f);
        shape.AddLine(10.09300f,13.26600f,10.09300f,14.89100f);
        shape.AddBezier(10.09300f,14.89100f,10.09300f,15.35900f,10.48400f,15.62500f,10.95300f,15.43800f);
        shape.AddBezier(10.95300f,15.43800f,13.78100f,14.35900f,16.00000f,11.53000f,16.00000f,8.03000f);
        shape.AddBezier(16.00000f,8.03000f,16.00000f,3.61000f,12.40600f,0.00000f,7.98400f,0.00000f);
        shape.AddBezier(7.98400f,0.00000f,3.56300f,0.00000f,0.00000f,3.61000f,0.00000f,8.03100f);
        shape.AddBezier(0.00000f,8.03100f,0.00000f,11.36000f,2.10000f,14.32000f,5.17200f,15.45300f);
        shape.AddBezier(5.17200f,15.45300f,5.59400f,15.60900f,6.00000f,15.32800f,6.00000f,14.90600f);
        shape.AddLine(6.00000f,14.90600f,6.00000f,13.65600f);
        shape.AddBezier(6.00000f,13.65600f,5.78100f,13.75000f,5.50000f,13.81200f,5.25000f,13.81200f);
        shape.AddBezier(5.25000f,13.81200f,4.21900f,13.81200f,3.61000f,13.25000f,3.17200f,12.20300f);
        shape.AddBezier(3.17200f,12.20300f,3.00000f,11.78100f,2.81200f,11.53100f,2.45300f,11.48400f);
        shape.AddBezier(2.45300f,11.48400f,2.26600f,11.46900f,2.20300f,11.39100f,2.20300f,11.29700f);
        shape.AddBezier(2.20300f,11.29700f,2.20300f,11.10900f,2.51600f,10.96900f,2.82800f,10.96900f);
        shape.AddBezier(2.82800f,10.96900f,3.28100f,10.96900f,3.67200f,11.25000f,4.07800f,11.82900f);
        shape.AddBezier(4.07800f,11.82900f,4.39100f,12.28100f,4.71800f,12.48400f,5.10900f,12.48400f);
        shape.AddBezier(5.10900f,12.48400f,5.50000f,12.48400f,5.75000f,12.34400f,6.10900f,11.98400f);
        shape.AddBezier(6.10900f,11.98400f,6.37500f,11.71900f,6.57900f,11.48400f,6.76600f,11.32800f);
        shape.CloseFigure();gr.FillPath(&ink,&shape);
    }
    gr.Restore(saved);
}
static const wchar_t* lang_short_code(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"PT-BR", L"EN", L"ES", L"JA", L"FR", L"DE", L"IT", L"PL", L"TR", L"AR", L"ZH", L"KO", L"RU"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
static std::wstring log_nav_label(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Log", L"Log", L"Registro", L"\u30ed\u30b0", L"Journal", L"Log", L"Log",
        L"Log", L"G\u00fcnl\u00fck", L"\u0627\u0644\u0633\u062c\u0644", L"\u65e5\u5fd7",
        L"\ub85c\uadf8", L"\u041b\u043e\u0433"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
static std::wstring overlay_nav_label(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Overlay FPS", L"FPS Overlay", L"Overlay FPS", L"FPS\u8868\u793a", L"Overlay FPS", L"FPS-Overlay",
        L"Overlay FPS", L"Nak\u0142adka FPS", L"FPS Katman\u0131", L"\u0639\u0631\u0636 FPS", L"FPS \u6d6e\u5c42",
        L"FPS \uc624\ubc84\ub808\uc774", L"FPS \u041e\u0432\u0435\u0440\u043b\u0435\u0439"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
void draw_social_links(Graphics& gr,const Font& font)
{
    Pen divider(C_FIELD_BD);gr.DrawLine(&divider,22.f,H-140.f,SIDE-22.f,H-140.f);
    for(int i=0;i<2;i++){
        const int id=ID_SOCIAL_GITHUB+i;const float x=20.f+i*48.f,y=H-118.f;
        const bool available=!g.social_urls[i].empty();
        social_icon(gr,i,x,y,available?C_TEXT:C_DIM);
        if(available)hit(x-8,y-8,40,40,id);
    }
    /* Compact language switcher right next to YouTube icon (always visible) */
    {
        const RectF r(116.f, H-119.f, float(SIDE)-134.f, 28.f);
        const bool hot = (g.hover == ID_DD_LANG || g.open_dd == ID_DD_LANG);
        SolidBrush bg(hot ? Color(255, 42, 22, 24) : Color(255, 24, 20, 21));
        Pen bd(hot ? C_RED : C_FIELD_BD, 1.f);
        GraphicsPath* sh = round_rect(r, 4.f);
        gr.FillPath(&bg, sh); gr.DrawPath(&bd, sh); delete sh;
        Pen gp(hot ? C_TEXT : Color(255, 195, 188, 180), 1.2f);
        const float gx = r.X + 13.f, gy = r.Y + r.Height * 0.5f, grd = 5.5f;
        gr.DrawEllipse(&gp, gx - grd, gy - grd, grd * 2.f, grd * 2.f);
        gr.DrawLine(&gp, gx - grd, gy, gx + grd, gy);
        gr.DrawEllipse(&gp, gx - 2.6f, gy - grd, 5.2f, grd * 2.f);
        text(gr, lang_short_code(g_lang), r.X + 22.f, r.Y, font, hot ? C_TEXT : Color(255, 215, 208, 200),
             StringAlignmentCenter, r.Width - 36.f, r.Height);
        PointF tri[3] = { PointF(r.X+r.Width-13.f, gy-2.f), PointF(r.X+r.Width-7.f, gy-2.f), PointF(r.X+r.Width-10.f, gy+2.5f) };
        SolidBrush tb(hot ? C_TEXT : C_DIM);
        gr.FillPolygon(&tb, tri, 3);
        hit(r.X, r.Y, r.Width, r.Height, ID_DD_LANG);
        if (g.open_dd == ID_DD_LANG) g_dd_anchor = RectF(18.f, r.Y, float(SIDE) - 36.f, r.Height);
    }
}
void draw_sidebar(Graphics& gr,const Font&,const Font&,const Font& nav,const Font& footer_font){
 {LinearGradientBrush side(PointF(0,0),PointF(float(SIDE),0),Color(242,8,6,7),Color(219,12,9,10));gr.FillRectangle(&side,0.f,0.f,float(SIDE),float(H));}
 {SolidBrush edge(C_LINE);gr.FillRectangle(&edge,float(SIDE-1),0.f,1.f,float(H));}
 brand(gr,20,22,SIDE-38.f);
 for(int slot=0;slot<P_COUNT;slot++){const int i=k_nav_order[slot];float y=126.f+slot*39.f;bool active=g.page==i,hot=g.hover==ID_NAV+i;if(active||hot){LinearGradientBrush b(PointF(0,y),PointF(float(SIDE),y),active?Color(71,214,8,46):Color(26,255,255,255),active?Color(0,214,8,46):Color(0,255,255,255));gr.FillRectangle(&b,0.f,y,float(SIDE),36.f);}if(active){SolidBrush b(C_RED);gr.FillRectangle(&b,0.f,y+6,3.f,24.f);}const Color nav_ink=active||hot?C_TEXT:Color(255,169,161,150);nav_icon(gr,i,22,y+7,nav_ink);text(gr,i==P_HUD?std::wstring(L"HUD"):i==P_SRT?std::wstring(L"Speedrun Tools"):i==P_INICIO?lx(design::GRAPHICS):i==P_JOGO?lx(design::GAMES):i==P_SAVES?lx(design::SAVES):i==P_PERF_OV?overlay_nav_label(g_lang):i==P_LOG?log_nav_label(g_lang):i==P_TROPHIES?cv_trophy_text::get(g_lang,cv_trophy_text::Title):T(k_nav[i]),62,y,nav,nav_ink,StringAlignmentNear,SIDE-72.f,36);hit(0,y,SIDE,36,ID_NAV+i);}
 if(upd_busy())return;   /* the update card takes the foot of the sidebar */
 draw_social_links(gr,footer_font);
 text(gr,T(S_CREDIT_KASTIEL),22,H-62.f,footer_font,C_DIM,StringAlignmentNear,SIDE-38.f,22);text(gr,k_launcher_version,22,H-38.f,footer_font,C_DIM);
}
void draw_play(Graphics& gr,const Font& big,const Font& hint_font){
 {SolidBrush bg(Color(235,8,6,7));gr.FillRectangle(&bg,float(SIDE),PAGE_BOTTOM,float(W-SIDE),float(H)-PAGE_BOTTOM);SolidBrush line(C_LINE);gr.FillRectangle(&line,float(SIDE),PAGE_BOTTOM,float(W-SIDE),1.f);}
 if(g.running){button(gr,RectF(W-310.f,H-72.f,280,50),T(S_RESUME),ID_RESUME,big,true);button(gr,RectF(W-460.f,H-64.f,135,36),T(S_QUIT),ID_QUIT,hint_font);return;}
 int installed=0;for(const auto& path:g.s.region_game)installed+=!path.empty();
 {   /* "3 / 3" in the accent, the rest in ivory, both in the condensed font */
  const std::wstring count=std::to_wstring(installed)+L" / 3";const float fx=SIDE+30.f,fy=H-72.f;
  const float cw=spaced_ok()?label_width(gr,count,*g_uf.btn,2.f,false):0;
  if(spaced_ok()){draw_label(gr,count,fx,fy,cw+2,25,*g_uf.btn,hint_font,C_RED,StringAlignmentNear,2.f,false);
   draw_label(gr,lx(design::CONFIGURED),fx+cw+10,fy,430-cw-10,25,*g_uf.btn,hint_font,C_TEXT,StringAlignmentNear,2.f);}
  else if(g_lang==LANG_AR)text(gr,count+L"  "+lx(design::CONFIGURED),fx,fy,hint_font,C_TEXT,StringAlignmentNear,430,25);   /* one right-to-left run, as before */
  else{RectF m;StringFormat tf(StringFormat::GenericTypographic());tf.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);gr.MeasureString(count.c_str(),-1,&hint_font,PointF(0,0),&tf,&m);
   text(gr,count,fx,fy,hint_font,C_RED,StringAlignmentNear,m.Width+4,25);text(gr,lx(design::CONFIGURED),fx+m.Width+12,fy,hint_font,C_TEXT,StringAlignmentNear,430-m.Width-12,25);}
 }
 text(gr,g.play_msg.empty()?lx(design::SELECT_HINT):g.play_msg,SIDE+30.f,H-44.f,hint_font,g.play_msg.empty()?C_DIM:C_RED_HI,StringAlignmentNear,W-SIDE-400.f,25);
 button(gr,RectF(W-310.f,H-72.f,280,50),T(S_PLAY),ID_PLAY,big,true,!upd_busy());
}
bool region_ready(int i);   /* defined with the Jogo page */
void draw_enhancement(Graphics& gr,float x,float& y,float w,int option,const Font& body,const Font& fsm);
void draw_inicio(Graphics& gr,const Font& head,const Font& body,const Font&,const Font& hint_font){
 const float x=SIDE+30.f,w=W-SIDE-60.f,bh=396;
 if(g.banner&&!g_plate){   /* the old look, only when the background plate could not be loaded */
  {const float iw=float(g.banner->GetWidth()),ih=float(g.banner->GetHeight()),sc=std::max(float(W-SIDE)/iw,bh/ih);GraphicsState save=gr.Save();gr.SetClip(RectF(float(SIDE),0,float(W-SIDE),bh),CombineModeIntersect);gr.DrawImage(g.banner,RectF(float(SIDE)+(W-SIDE-iw*sc)/2,0,iw*sc,ih*sc));gr.Restore(save);}
  LinearGradientBrush fade(PointF(float(SIDE),0),PointF(float(W),0),Color(145,12,13,16),Color(15,12,13,16));gr.FillRectangle(&fade,float(SIDE),0.f,float(W-SIDE),bh);
  LinearGradientBrush bottom(PointF(0,bh-210),PointF(0,bh+1),Color(0,16,15,17),C_BG);gr.FillRectangle(&bottom,float(SIDE),bh-210,float(W-SIDE),212.f);
 }
 {   /* header: RESIDENT EVIL (accent, spaced), CODE: VERONICA X (serif) and the version's region */
  const int sel=g.s.region_selected;
  draw_label(gr,L"RESIDENT EVIL",x,236,420,20,*g_uf.hero_k,*g_uf.hero_k,C_RED,StringAlignmentNear,6.f,false);
  draw_label(gr,L"CODE: VERONICA X",x,254,w-300,58,*g_uf.hero,*g_uf.hero,C_TEXT,StringAlignmentNear,3.f,false);
  text(gr,std::wstring(region_name(sel))+L"  ·  "+k_versions[sel].code,x,320,hint_font,C_DIM,StringAlignmentNear,w-300,24);
 }
 const float gap=16,cw=(w-2*gap)/3,cy=362,ch=372;
 const wchar_t* titles[]={lx(design::DISPLAY),lx(design::QUALITY),lx(design::PERFORMANCE)};
 for(int i=0;i<3;i++){
  const float xx=x+i*(cw+gap);panel(gr,RectF(xx,cy,cw,ch));
  const std::wstring idx=L"0"+std::to_wstring(i+1);
  draw_label(gr,idx,xx+17,cy+13,26,24,*g_uf.idx,*g_uf.idx,C_RED,StringAlignmentNear,1.f,false);
  draw_label(gr,titles[i],xx+17+28,cy+13,cw-34-28,24,*g_uf.panel_hd,head,C_TEXT,StringAlignmentNear,3.f);
  SolidBrush hair(C_LINE),acc(C_RED);gr.FillRectangle(&hair,floorf(xx+17),cy+46,floorf(cw-34),1.f);gr.FillRectangle(&acc,floorf(xx+17),cy+46,30.f,2.f);
 }
 auto setting=[&](int card,int row,const wchar_t* name,const std::wstring& value,int id,bool enabled=true){float xx=x+card*(cw+gap)+16,yy=cy+60+row*61; text(gr,name,xx,yy,hint_font,C_DIM,StringAlignmentNear,cw-32,21);dropdown(gr,RectF(xx,yy+22,cw-32,29),value,id,body,enabled);};
 auto toggle=[&](int card,int row,const std::wstring& label,bool on,int id,bool enabled=true,const wchar_t* desc=nullptr){
  const float xx=floorf(x+card*(cw+gap)+16),yy=floorf(cy+60+row*61);
  if(desc&&*desc){
   text(gr,label,xx,yy,hint_font,enabled?C_TEXT:C_DIM,StringAlignmentNear,floorf(cw-92),20);
   StringFormat dsf; dsf.SetLineAlignment(StringAlignmentNear);
   if(g_lang==LANG_AR) dsf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
   SolidBrush dink(C_DIM);
   gr.DrawString(desc,-1,&hint_font,RectF(xx,yy+21,floorf(cw-92),38),&dsf,&dink);
  }else{
   text(gr,label,xx,yy,hint_font,enabled?C_TEXT:C_DIM,StringAlignmentNear,floorf(cw-92),51);
  }
  RectF sw(xx+cw-80,yy+12,48,26);GraphicsPath* shape=round_rect(sw,13);
  SolidBrush track(enabled&&on?C_RED:Color(255,60,52,52));gr.FillPath(&track,shape);delete shape;
  SolidBrush knob(enabled?C_TEXT:C_DIM);gr.FillEllipse(&knob,on?sw.X+25:sw.X+3,sw.Y+3,20.f,20.f);
  if(enabled)hit(xx,yy,cw-32,51,id);
 };
 setting(0,0,T(S_DISPLAY_MODE),mode_name(g.s.mode),ID_DD_MODE);
 setting(0,1,monitor_field_label(g_lang).c_str(),monitor_current_label(g.s.monitor),ID_DD_MONITOR);
 setting(0,2,T(S_RENDER_RES),res_name(g.s.res),ID_DD_RES);
 toggle(0,3,cv_enhanced_text::get(g_lang,cv_enhanced_text::FilmFilter),g.s.film_filter,ID_GRAPHICS_FILM,true,
        cv_ghost_i18n::get(g_lang,cv_ghost_i18n::GFX_FILM_DESC));
 toggle(0,4,cv_enhanced_text::get(g_lang,cv_enhanced_text::DynamicShadows),g.s.dynamic_shadows,ID_GRAPHICS_SHADOWS,true,
        cv_ghost_i18n::get(g_lang,cv_ghost_i18n::GFX_SHADOWS_DESC));
 setting(1,0,T(S_AA),aa_name(g.s.aa),ID_DD_AA);setting(1,1,T(S_SHARPNESS),sharp_name(g.s.sharpness/10),ID_DD_SHARP);
 toggle(1,2,enhancement_text(g_lang,E_DOF,false),!g.s.enhancements[E_DOF],ID_GRAPHICS_DOF,!g.running,
        cv_ghost_i18n::get(g_lang,cv_ghost_i18n::GFX_DOF_DESC));
 { static const wchar_t* const bars[LANG_COUNT]={L"Remover faixas pretas das cutscenes",L"Remove cutscene black bars",L"Quitar franjas negras de las escenas",L"ムービーの黒帯を消す",L"Retirer les bandes noires des cinématiques",L"Schwarze Balken in Zwischensequenzen entfernen",L"Rimuovi le bande nere dei filmati",L"Usuń czarne pasy w przerywnikach",L"Ara sahnelerdeki siyah bantları kaldır",L"إزالة الأشرطة السوداء من المشاهد",L"移除过场动画黑边",L"컷신 검은 띠 제거",L"Убрать чёрные полосы в роликах"};
   toggle(1,3,bars[g_lang>=0&&g_lang<LANG_COUNT?g_lang:1],g.s.no_letterbox,ID_GRAPHICS_LETTERBOX,!g.running,
          cv_ghost_i18n::get(g_lang,cv_ghost_i18n::GFX_BARS_DESC)); }
 const bool fps_live_ok = g.running && g.applied_fps >= 1;
 setting(2,0,T(S_FRAME_LIMIT),fps_name(g.s.fps),(g.running&&!fps_live_ok)||opt30_comparison()?-1:ID_DD_FPS,(!g.running||fps_live_ok)&&!opt30_comparison());
 if((g.s.fps>=1||pose_device_override()>=0)&&!opt30_comparison())toggle(2,1,std::wstring(T(S_FRAME_GEN))+L" (FSR 3.1)",frame_generation_allowed()&&g.s.frame_generation,ID_GRAPHICS_FRAME_GEN,!g.running&&frame_generation_allowed(),
        cv_ghost_i18n::get(g_lang,cv_ghost_i18n::GFX_FG_DESC));
 /* VSync switches live in all FPS modes, except when frame generation is active (its swapchain paces itself). */
 if(!opt30_comparison()){const bool show_fg=(g.s.fps>=1||pose_device_override()>=0);
  const bool fg_active=g.s.fps>=1&&g.s.frame_generation&&frame_generation_allowed();
  const bool fg_locked=g.running&&fg_active;
  const int vsync_row=show_fg?2:1;
  toggle(2,vsync_row,T(S_VSYNC),!fg_active&&g.s.vsync,ID_GRAPHICS_VSYNC,!fg_locked);
  static const wchar_t* const vsync_hint[LANG_COUNT]={
   L"Desativado permite tearing para menor lat\u00eancia.",
   L"Off allows tearing for the lowest latency.",
   L"Desactivado permite tearing para menor latencia.",
   L"\u30aa\u30d5\u306b\u3059\u308b\u3068\u30c6\u30a3\u30a2\u30ea\u30f3\u30b0\u304c\u767a\u751f\u3057\u307e\u3059\u304c\u3001\u9045\u5ef6\u304c\u6700\u5c0f\u306b\u306a\u308a\u307e\u3059\u3002",
   L"D\u00e9sactiv\u00e9 autorise le tearing pour une latence minimale.",
   L"Aus erlaubt Tearing f\u00fcr die geringste Latenz.",
   L"Disattivato consente il tearing per la minima latenza.",
   L"Wy\u0142. dopuszcza tearing dla najni\u017cszego op\u00f3\u017anienia.",
   L"Kapal\u0131yken en d\u00fc\u015f\u00fck gecikme i\u00e7in tearing'e izin verir.",
   L"\u0627\u0644\u0625\u064a\u0642\u0627\u0641 \u064a\u0633\u0645\u062d \u0628\u062a\u0645\u0632\u0642 \u0627\u0644\u0635\u0648\u0631\u0629 \u0644\u0623\u0642\u0644 \u0632\u0645\u0646 \u0627\u0633\u062a\u062c\u0627\u0628\u0629.",
   L"\u5173\u95ed\u5141\u8bb8\u753b\u9762\u6495\u88c2\u4ee5\u83b7\u5f97\u6700\u4f4e\u5ef6\u8fdf\u3002",
   L"\ub044\uba74 \ud654\uba74 \ucc22\uc5b4\uc9d0\uc744 \ud5c8\uc6a9\ud574 \uc9c0\uc5f0 \uc2dc\uac04\uc774 \ucd5c\uc18c\ud654\ub429\ub2c8\ub2e4.",
   L"\u0412\u044b\u043a\u043b. \u0434\u043e\u043f\u0443\u0441\u043a\u0430\u0435\u0442 \u0440\u0430\u0437\u0440\u044b\u0432\u044b \u043a\u0430\u0434\u0440\u0430 \u0434\u043b\u044f \u043c\u0438\u043d\u0438\u043c\u0430\u043b\u044c\u043d\u043e\u0439 \u0437\u0430\u0434\u0435\u0440\u0436\u043a\u0438."
  };
  const float vhx=x+2*(cw+gap)+16, vhy=cy+60+vsync_row*61+44;
  StringFormat vsf; vsf.SetLineAlignment(StringAlignmentNear);
  if(g_lang==LANG_AR) vsf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
  SolidBrush vink(C_DIM);
  gr.DrawString(vsync_hint[g_lang>=0&&g_lang<LANG_COUNT?g_lang:1],-1,&hint_font,RectF(vhx,vhy,cw-32,48),&vsf,&vink);
  /* "Ritmo de quadros preciso" was removed: its CPU wait before Present(1) could miss a vblank and judder (VSync alone paces). */}
 /* DirectX 11 is an opt-in for weak PCs; DirectX 12 stays the default. Applied on the next start. */
 setting(2,4,renderer_label(),renderer_name(g.s.renderer),g.running?-1:ID_DD_RENDERER,!g.running);
 text(gr,cv_enhanced_text::get(g_lang,cv_enhanced_text::RestartApply),x,749,hint_font,C_DIM,StringAlignmentNear,w,24);
 text(gr,cv_dof_help(g_lang),x,779,hint_font,C_DIM,StringAlignmentNear,w,32);
 std::wstring note=(g.s.fps>=FPS_UNLIMITED_IDX)?fps_unlocked_note(g_lang):T(g.s.fps?S_FPS_NOTE_60:S_FPS_NOTE_30);if(g.s.fps>=1&&g.s.frame_generation&&frame_generation_allowed())note+=L"\n"+std::wstring(T(S_FPS_NOTE_FG));if(g.s.vsync&&!(g.s.fps>=1&&g.s.frame_generation&&frame_generation_allowed()))note+=L"\n"+std::wstring(T(S_FPS_NOTE_VSYNC));
 if(g.s.renderer==1)note+=L"\n"+std::wstring(cv_renderer_text::get(g_lang,cv_renderer_text::Note));
 StringFormat sf;sf.SetLineAlignment(StringAlignmentNear);if(g_lang==LANG_AR)sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);SolidBrush ink(C_DIM);
 /* The note grows with VSync and frame pacing on: size it to its text so no paragraph is clipped and the page scrolls to it. */
 RectF note_size;gr.MeasureString(note.c_str(),-1,&hint_font,RectF(0,0,w,100000.f),&sf,&note_size);const float note_h=std::max(60.f,note_size.Height+4);
 gr.DrawString(note.c_str(),-1,&hint_font,RectF(x,809,w,note_h),&sf,&ink);g_page_end=809+note_h;
}

void path_row(Graphics& gr, float x, float y, const std::wstring& label, const std::wstring& value,
              const std::wstring& note, bool ok, int id_browse, int id_open, const Font& body, const Font& fsm, float label_width = 170)
{
    text(gr, label, x, y, body, C_TEXT, StringAlignmentNear, label_width, 32);
    RectF fr(x + label_width + 5, y, 640 - label_width, 32);
    field(gr, fr, false, false);
    text(gr, value.empty() ? std::wstring(T(S_NOT_SET)) : value, fr.X + 8, fr.Y, body, value.empty() ? C_DIM : C_TEXT,
         StringAlignmentNear, fr.Width - 14, fr.Height);
    button(gr, RectF(x + 655, y, 110, 32), T(S_BROWSE), id_browse, body, false, id_browse >= 0);
    button(gr, RectF(x + 773, y, 80, 32), T(S_OPEN), id_open, body, false, !value.empty());
    text(gr, (ok ? L"✔  " : L"✖  ") + note, x + label_width + 5, y + 36, fsm, ok ? C_OK : C_RED_HI,
         StringAlignmentNear, 850 - label_width, 20);
}


/* This is the existing save root relative to the launch directory, not the
 * game installation. Picking a folder changes only the next game session. */
fs::path save_folder()
{
    return fs::absolute(g.s.saves.empty()
        ? fs::path(L"gamedata/dev_hdd0/home/00000001/savedata") : fs::path(g.s.saves));
}
std::string save_utf8(const fs::path& path)
{
    const auto u8 = path.u8string();
    return std::string(u8.begin(), u8.end());
}
bool prepare_save_folder()
{
    const fs::path dir = save_folder();
    if (save_utf8(dir).size() > 800) return false;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec || !fs::is_directory(dir, ec)) return false;
    /* An exclusive, automatically deleted probe: never overwrite a save. */
    const fs::path probe = dir / (L".cv-write-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}
void save_note(Graphics& gr, const wchar_t* message, float x, float y, const Font& font)
{
    StringFormat sf;
    sf.SetLineAlignment(StringAlignmentNear);
    if (g_lang == LANG_AR) sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
    SolidBrush brush(C_DIM);
    gr.DrawString(message, -1, &font, RectF(x, y, 655, 52), &sf, &brush);
}

void option_card(Graphics& gr, float x, float y, float w, float h, bool on, int id,
                 const std::wstring& title, const std::wstring& desc, const Font& body, const Font& fsm);

/* Whether version i needs a .rap: EU and US always; JP when its EBOOT.BIN
 * carries a paid licence (eboot_needs_rap). */
bool region_needs_rap(int i) { return i != 2 || eboot_needs_rap(g.s.region_game[i]); }
/* A version is ready when its folder holds the game and, when it needs one, its RAP is set. */
bool region_ready(int i)
{
    if (g.s.region_game[i].empty()) return false;
    bool valid = false; check_game(g.s.region_game[i], &valid);
    std::error_code ec;
    return valid && (!region_needs_rap(i) || (!g.s.region_rap[i].empty() && fs::is_regular_file(g.s.region_rap[i], ec)));
}
int ready_count() { int n = 0; for (int i = 0; i < 3; i++) n += region_ready(i); return n; }
bool g_version_picked = false;   /* a card was clicked this session (needed with 2+ ready versions) */

/* A shortcut on all four: keyboard, PlayStation, Xbox and Switch controllers. */
/* Draws a line with button combos as the port's icons (defined with the Cheats page). */
float combo_line(Graphics& gr, const std::wstring& t, float x, float y, float w, float h, const Font& f, const Color& c,
                 float gs, int layout = -1);
float shortcut_block(Graphics& gr, float x, float y, float w, const std::wstring& title, const std::wstring& desc,
                     const wchar_t* key, const wchar_t* ps, const wchar_t* xb, const wchar_t* sw, const Font& body, const Font& fsm);
std::wstring shortcut_text(const wchar_t* key, const wchar_t* ps, const wchar_t* xbox, const wchar_t* sw)
{
    return std::wstring(T(S_SC_COL_KEY)) + L": " + key + L"   ·   PlayStation: " + ps + L"   ·   Xbox: " + xbox +
           L"   ·   Switch: " + sw;
}

constexpr int ID_AUDIO_MUSIC=2780,ID_AUDIO_SFX=2781,ID_BATTLE=2782,ID_AUDIO_VOICE=2783;
RectF g_audio_slider[3];   // music, effects, voices
static int audio_slider_slot(int id){return id==ID_AUDIO_VOICE?2:id-ID_AUDIO_MUSIC;}
static bool is_audio_slider(int id){return id==ID_AUDIO_MUSIC||id==ID_AUDIO_SFX||id==ID_AUDIO_VOICE;}
void srt_slider(Graphics&,int,RectF,int,int,int,const Font&,bool);
float draw_stats(Graphics& gr, float x, float y, float w, const Font& fsm);
uint64_t stats_region_seconds(int region);
std::wstring fmt_duration(uint64_t secs);
void draw_jogo(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    library_art();
    const float x=SIDE+30.f,w=W-SIDE-60.f,gap=18,card_w=(w-2*gap)/3;
    FontFamily face(family(true,g_lang));Font title(&face,29,FontStyleBold,UnitPixel);
    const Color gold(255,208,177,119),amber(255,226,160,80);
    text(gr,lx(design::LIBRARY),x,24,title,C_TEXT,StringAlignmentNear,w-440,46);
    text(gr,lx(design::DESCRIPTION),x,72,fsm,C_DIM,StringAlignmentNear,w-440,22);
    if(!g.pad_status.empty()){
        std::wstring pad=lx(design::PAD_CONNECTED);const size_t at=pad.find(L"%s");
        if(at!=std::wstring::npos)pad.replace(at,2,g.pad_kind==PAD_KIND_XINPUT?std::wstring(T(S_PAD_XBOX)):g.pad_status);
        text(gr,L"●  "+pad,x,96,fsm,C_OK,StringAlignmentNear,w-440,20);
    }
    const float sy=g.pad_status.empty()?104.f:124.f,yy=sy+draw_stats(gr,x,sy,w,fsm)+12,hh=328;   /* compact: the whole page fits without scrolling */
    /* Only added versions get a card; the next slot offers to add another. */
    int shown[3],n=0;for(int r:region_order)if(!g.s.region_game[r].empty())shown[n++]=r;
    /* Several-line hint, centered in a box (text() is one line). */
    auto wrap=[&](const wchar_t* t,RectF r){const std::wstring s=g_lang==LANG_AR?L"‫"+std::wstring(t)+L"‬":std::wstring(t);
        StringFormat sf;sf.SetAlignment(StringAlignmentCenter);sf.SetLineAlignment(StringAlignmentNear);SolidBrush b(C_DIM);gr.DrawString(s.c_str(),-1,&fsm,r,&sf,&b);};
    if(!n){   /* nothing added yet: one big Add version in the middle */
        panel(gr,RectF(x,yy,w,hh));
        FontFamily face2(family(true,g_lang));Font big(&face2,22,FontStyleBold,UnitPixel);
        button(gr,RectF(x+w/2-200,yy+120,400,64),L"+   "+std::wstring(lx(design::ADD)),2710,big,true,!g.running);
        wrap(lx(design::ADD_HINT),RectF(x+60,yy+204,w-120,22));
    }
    for(int slot=0;slot<n;slot++){
        const int i=shown[slot];const float xx=x+slot*(card_w+gap);
        /* With several ready versions nothing looks chosen until a card is clicked. */
        const bool added=!g.s.region_game[i].empty(),active=added&&g.s.region_selected==i&&(g_version_picked||ready_count()<=1);
        panel(gr,RectF(xx,yy,card_w,hh),false,!g.running&&!active&&g.hover==2700+i,C_RED,236);
        if(!g.running)hit(xx,yy,card_w,hh,added?2700+i:2710);   /* inner buttons are added later and win */
        /* art */
        const RectF art(xx+8,yy+8,card_w-16,100);
        SolidBrush art_bg(Color(255,12,12,14));gr.FillRectangle(&art_bg,art);
        image_fit(gr,g.cover_bg[i],art,true);
        SolidBrush dim(Color(120,9,10,12));gr.FillRectangle(&dim,art);
        if(g.cover[i])image_fit(gr,g.cover[i],RectF(art.X+10,art.Y+10,art.Width-20,art.Height-20));
        else text(gr,lx(design::NO_ART),art.X+10,art.Y+50,fsm,C_DIM,StringAlignmentCenter,art.Width-20,40);
        /* name, code, state */
        const float tx=xx+14,tw=card_w-28;
        text(gr,region_name(i),tx,yy+116,head,C_TEXT,StringAlignmentNear,tw,26);
        {   /* the region's flag beside its name */
            RectF m;StringFormat sf(StringFormat::GenericTypographic());const std::wstring nm=region_name(i);
            gr.MeasureString(nm.c_str(),-1,&head,PointF(0,0),&sf,&m);
            flag(gr,i,tx+m.Width+12,yy+122,22,15);
        }
        {   /* the code, and this version's play time beside it */
            std::wstring code=k_versions[i].code;const uint64_t played=stats_region_seconds(i);
            if(played)code+=L"  ·  "+std::wstring(sx(cv_launcher_stats::SECTION))+L": "+fmt_duration(played);
            text(gr,code,tx,yy+142,fsm,C_DIM,StringAlignmentNear,tw,18);
        }
        bool valid=false;if(added)check_game(g.s.region_game[i],&valid);
        std::error_code ec;const bool needs_rap=region_needs_rap(i),rap_ok=!needs_rap||(!g.s.region_rap[i].empty()&&fs::is_regular_file(g.s.region_rap[i],ec));
        const wchar_t* status=!added?lx(design::MISSING):!valid?T(S_CHK_GAME_BAD):!rap_ok?lx(design::RAP_PENDING):lx(design::READY);
        const Color sc=!added?C_DIM:!valid?C_RED_HI:!rap_ok?amber:C_OK;
        {SolidBrush dot(sc);gr.FillEllipse(&dot,tx,yy+167,9.f,9.f);}
        text(gr,status,tx+16,yy+160,body,sc,StringAlignmentNear,tw-16,22);
        {
            /* game folder (set by Add version), then the license */
            text(gr,T(S_GAME_FOLDER),tx,yy+186,fsm,C_LABEL,StringAlignmentNear,tw,18);
            field(gr,RectF(tx,yy+204,tw,30),false,false);
            text(gr,g.s.region_game[i],tx+8,yy+204,fsm,C_TEXT,StringAlignmentNear,tw-16,30);
            text(gr,T(S_LICENSE),tx,yy+238,fsm,C_LABEL,StringAlignmentNear,tw,18);
            if(!needs_rap){
                field(gr,RectF(tx,yy+256,tw,30),false,false);
                text(gr,lx(design::RAP_NOT_NEEDED),tx+8,yy+256,fsm,C_DIM,StringAlignmentNear,tw-16,30);
            } else {
                const RectF rf(tx,yy+256,tw-40,30);field(gr,rf,false,false);
                if(!rap_ok&&g.play_msg==lx(design::RAP_REQUIRED)&&g.s.region_selected==i){Pen need(amber,2.f);gr.DrawRectangle(&need,rf);}   /* where to fix it */
                const bool has=!g.s.region_rap[i].empty();
                text(gr,has?fs::path(g.s.region_rap[i]).filename().wstring():std::wstring(lx(design::RAP_PICK)),tx+8,yy+256,fsm,has&&rap_ok?C_TEXT:C_DIM,StringAlignmentNear,rf.Width-16,30);
                button(gr,RectF(tx+tw-34,yy+256,34,30),L"…",2720+i,body,false,!g.running);
            }
            /* actions */
            const float ay=yy+hh-34,half=(tw-10)/2;
            button(gr,RectF(tx,ay,half,26),lx(design::OPEN_FOLDER),2730+i,fsm);
            button(gr,RectF(tx+half+10,ay,half,26),lx(design::REMOVE),2740+i,fsm,false,!g.running);
        }
        if(active){Pen edge(C_RED,1.f);gr.DrawRectangle(&edge,xx+.5f,yy+.5f,card_w-1,hh-1);}
        if(active){Pen tick(C_RED,2.f);tick.SetStartCap(LineCapRound);tick.SetEndCap(LineCapRound);tick.SetLineJoin(LineJoinRound);
            PointF v[3]={PointF(xx+card_w-32,yy+128),PointF(xx+card_w-26,yy+134),PointF(xx+card_w-16,yy+122)};gr.DrawLines(&tick,v,3);}
    }
    if(n&&n<3){   /* beside the last card: add another version */
        const float xx=x+n*(card_w+gap);const bool hot=g.hover==2710;
        panel(gr,RectF(xx,yy,card_w,hh),false,hot,C_RED,176,false);
        Pen edge(hot?C_TEXT:C_FIELD_BD,1.f);edge.SetDashStyle(DashStyleDash);gr.DrawRectangle(&edge,xx+.5f,yy+.5f,card_w-1,hh-1);
        Pen plus(hot?C_TEXT:C_DIM,2.f);const float cx=xx+card_w/2,cy=yy+110;
        gr.DrawEllipse(&plus,cx-28,cy-28,56.f,56.f);gr.DrawLine(&plus,cx-12,cy,cx+12,cy);gr.DrawLine(&plus,cx,cy-12,cx,cy+12);
        text(gr,lx(design::ADD_ANOTHER),xx+14,cy+44,head,hot?C_TEXT:C_DIM,StringAlignmentCenter,card_w-28,28);
        wrap(lx(design::ADD_HINT),RectF(xx+20,cy+84,card_w-40,40));
        if(!g.running)hit(xx,yy,card_w,hh,2710);
    }
    /* Compact manual Pause / Resume hotkey card (keyboard + controller at the same time) */
    {
        int icon_layout();
        int shown_button(int pb);
        static const wchar_t* const k_pause_title[LANG_COUNT] = {
            L"Pausar / Retomar jogo", L"Pause / Resume game", L"Pausar / Reanudar juego", L"ゲームの一時停止 / 再開",
            L"Mettre en pause / Reprendre", L"Spiel pausieren / fortsetzen", L"Metti in pausa / Riprendi", L"Wstrzymaj / Wznów grę",
            L"Oyunu duraklat / devam ettir", L"إيقاف مؤقت / استئناف اللعبة", L"暂停 / 继续游戏", L"게임 일시 정지 / 재개", L"Пауза / Продолжить игру"
        };
        static const wchar_t* const k_pause_desc[LANG_COUNT] = {
            L"Congela o jogo e o áudio instantaneamente. Configure no teclado ou controle.",
            L"Freezes gameplay and audio instantly. Set a keyboard or controller button.",
            L"Congela el juego y el audio al instante. Configura en teclado o mando.",
            L"ゲームと音声を即座に一時停止します。キーボード・コントローラー対応。",
            L"Fige le jeu et l’audio instantanément. Configurez au clavier ou à la manette.",
            L"Friert Spiel und Audio sofort ein. Für Tastatur oder Gamepad belegbar.",
            L"Congela gioco e audio all’istante. Configura su tastiera o controller.",
            L"Natychmiast wstrzymuje grę i dźwięk. Ustaw na klawiaturze lub padzie.",
            L"Oyunu ve sesi anında dondurur. Klavye veya oyun kolu atayın.",
            L"يُجمّد اللعبة والصوت فورًا. يمكنك التعيين على لوحة المفاتيح أو يد التحكم.",
            L"立即冻结画面与音频。可设置键盘或手柄按键。",
            L"게임과 오디오를 즉시 일시 정지합니다. 키보드 또는 컨트롤러에 설정 가능.",
            L"Мгновенно ставит игру и звук на паузу. Назначьте клавиатуру или геймпад."
        };
        const int lg = (g_lang >= 0 && g_lang < LANG_COUNT) ? g_lang : LANG_EN;
        const float fy = yy + hh + 14.f;
        const float fh = 60.f;
        panel(gr, RectF(x, fy, w, fh), true);
        const float bw = 158.f, gap = 8.f;
        const float right_w = bw * 2.f + gap + 14.f;
        text(gr, k_pause_title[lg], x + 14.f, fy + 8.f, body, C_TEXT, StringAlignmentNear, w - right_w - 20.f, 22.f);
        text(gr, k_pause_desc[lg], x + 14.f, fy + 31.f, fsm, C_DIM, StringAlignmentNear, w - right_w - 20.f, 22.f);
        auto pcap = [&](float bx, float by, float cw, int id, int clr, bool active, int val, bool pad) {
            RectF r(bx, by, cw - 28.f, 32.f);
            field(gr, r, g.hover == id, active);
            const bool has = pad ? val >= 0 : val > 0;
            if (has && !active) {
                if (pad) btn_glyph(gr, icon_layout(), shown_button(val), r.X + 6.f, r.Y + 4.f, 24.f);
                else key_glyph(gr, val, r.X + 6.f, r.Y + 4.f, 24.f);
            }
            const auto lbl = active ? T(pad ? S_PRESS_BTN : S_PRESS_KEY)
                           : has ? (pad ? pb_name(icon_layout(), shown_button(val)) : key_name(val))
                           : std::wstring(L"—");
            text(gr, lbl, r.X + (has && !active ? 35.f : 8.f), r.Y, fsm, active ? C_RED_HI : C_TEXT, StringAlignmentNear, r.Width - (has && !active ? 39.f : 12.f), r.Height);
            hit(r.X, r.Y, r.Width, r.Height, id);
            button(gr, RectF(bx + cw - 26.f, by, 26.f, 32.f), L"×", clr, body);
        };
        const float bx1 = x + w - right_w;
        const float bx2 = bx1 + bw + gap;
        const float by = fy + (fh - 32.f) * 0.5f;
        pcap(bx1, by, bw, ID_PAUSE_KEY, ID_PAUSE_KEY_CLEAR, g.cap == CAP_PAUSE_KEY, g.s.pause_key, false);
        pcap(bx2, by, bw, ID_PAUSE_BTN, ID_PAUSE_BTN_CLEAR, g.cap == CAP_PAUSE_BTN, g.s.pause_button, true);
    }
    using namespace cv_enhanced_text;
    const float ty=yy+hh+86;
    text(gr,ptbr_ui(0),x,ty,body,C_TEXT,StringAlignmentNear,240,32);
    const auto text_choices=g.s.region_selected==2?std::vector<std::wstring>{k_lang_name[LANG_JA]}:game_text_choices(true);
    const int text_choice=g.s.region_selected==2?0:cv_original_language::text_entry(g.s.original_language,g.s.game_text_ptbr,true);
    dropdown(gr,RectF(x+250,ty,w-250,32),text_choices[text_choice].c_str(),ID_DD_GAME_TEXT,body,!g.running&&g.s.region_selected!=2);
    text(gr,ptbr_ui(3),x,ty+36,fsm,C_DIM,StringAlignmentNear,w,20);
}

/* ---------------------------------------------------------------- play-time statistics
 * cv_stats.ini, beside cv_launcher.ini ([stats], plain decimal numbers):
 *   total_seconds, sessions, longest_seconds, last_seconds, last_played (UTC unix time), resets,
 *   total_seconds_<TITLE_ID> for each version (NPEB00553 / NPUB30467 / NPJB00135).
 * The launcher and the game share one process (a crash ends both), so the running session is
 * written every 60 s and on every clean stop: at most a minute is lost. All counters are
 * unsigned 64-bit and saturate instead of wrapping. "Resets" are the returns to the title
 * screen confirmed in the launcher's box (cv_title_return.cpp). */
struct Stats { uint64_t total = 0, sessions = 0, longest = 0, last = 0, last_played = 0, resets = 0, region[3] = { 0, 0, 0 }; };
Stats g_stats;
struct StatsClock { bool active = false; uint64_t last_ms = 0, carry = 0, session = 0; int region = -1; };
StatsClock g_sc;
std::mutex g_stats_mx;   /* the launcher thread draws and ticks; the game's thread may stop the session at exit */
uint64_t sat_add(uint64_t a, uint64_t b) { return a > UINT64_MAX - b ? UINT64_MAX : a + b; }
uint64_t unbiased_ms() { ULONGLONG t = 0; QueryUnbiasedInterruptTime(&t); return uint64_t(t / 10000); }   /* sleep and hibernation do not count */
uint64_t unix_now()
{
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    return u.QuadPart >= 116444736000000000ULL ? (u.QuadPart - 116444736000000000ULL) / 10000000ULL : 0;
}
std::wstring stats_path() { return (fs::path(ini_path()).parent_path() / L"cv_stats.ini").wstring(); }
uint64_t stats_u64(const std::wstring& path, const wchar_t* key)
{
    wchar_t b[64]; GetPrivateProfileStringW(L"stats", key, L"", b, 64, path.c_str());
    const wchar_t* p = b; while (*p == L' ') ++p;
    if (*p < L'0' || *p > L'9') return 0;
    errno = 0; const unsigned long long v = wcstoull(p, nullptr, 10);
    return errno == ERANGE ? UINT64_MAX : (uint64_t)v;
}
void stats_load()
{
    std::lock_guard<std::mutex> lock(g_stats_mx);
    const std::wstring path = stats_path();
    g_stats = Stats{};
    g_stats.total = stats_u64(path, L"total_seconds");       g_stats.sessions = stats_u64(path, L"sessions");
    g_stats.longest = stats_u64(path, L"longest_seconds");   g_stats.last = stats_u64(path, L"last_seconds");
    g_stats.last_played = stats_u64(path, L"last_played");   g_stats.resets = stats_u64(path, L"resets");
    for (int i = 0; i < 3; i++) g_stats.region[i] = stats_u64(path, (L"total_seconds_" + std::wstring(k_versions[i].code)).c_str());
}
void stats_save_locked()
{
    const std::wstring path = stats_path(), tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    fprintf(f, "[stats]\r\ntotal_seconds=%llu\r\nsessions=%llu\r\nlongest_seconds=%llu\r\nlast_seconds=%llu\r\nlast_played=%llu\r\nresets=%llu\r\n",
            (unsigned long long)g_stats.total, (unsigned long long)g_stats.sessions, (unsigned long long)g_stats.longest,
            (unsigned long long)g_stats.last, (unsigned long long)g_stats.last_played, (unsigned long long)g_stats.resets);
    for (int i = 0; i < 3; i++) fprintf(f, "total_seconds_%ls=%llu\r\n", k_versions[i].code, (unsigned long long)g_stats.region[i]);
    const bool ok = fflush(f) == 0; fclose(f);
    if (ok) MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    else DeleteFileW(tmp.c_str());
}
/* Adds the time since the last checkpoint (whole seconds) to the totals and writes the file. */
void stats_checkpoint_locked(bool stop)
{
    if (!g_sc.active) return;
    const uint64_t now = unbiased_ms();
    g_sc.carry += now - g_sc.last_ms; g_sc.last_ms = now;
    const uint64_t secs = g_sc.carry / 1000; g_sc.carry %= 1000;
    g_stats.total = sat_add(g_stats.total, secs);
    if (g_sc.region >= 0) g_stats.region[g_sc.region] = sat_add(g_stats.region[g_sc.region], secs);
    g_sc.session = sat_add(g_sc.session, secs);
    g_stats.last = g_sc.session; g_stats.longest = std::max(g_stats.longest, g_sc.session);
    g_stats.last_played = unix_now();
    stats_save_locked();
    if (stop) g_sc.active = false;
}
void stats_stop() { std::lock_guard<std::mutex> lock(g_stats_mx); stats_checkpoint_locked(true); }
void stats_start()   /* the game starts: one session */
{
    std::lock_guard<std::mutex> lock(g_stats_mx);
    if (g_sc.active) return;
    g_sc = StatsClock{}; g_sc.active = true; g_sc.last_ms = unbiased_ms(); g_sc.region = region_index(GAME_CODE);
    g_stats.sessions = sat_add(g_stats.sessions, 1); g_stats.last = 0; g_stats.last_played = unix_now();
    stats_save_locked();
    static bool registered = false;
    if (!registered) { registered = true; std::atexit([] { stats_stop(); }); }
}
void stats_tick()   /* the 30 ms timer, while the game runs */
{
    std::lock_guard<std::mutex> lock(g_stats_mx);
    if (g_sc.active && unbiased_ms() - g_sc.last_ms >= 60000) stats_checkpoint_locked(false);
}
/* What the page shows: the file's totals plus the running session's time since its last checkpoint. */
Stats stats_snapshot()
{
    std::lock_guard<std::mutex> lock(g_stats_mx);
    Stats s = g_stats;
    if (g_sc.active) {
        const uint64_t extra = (g_sc.carry + (unbiased_ms() - g_sc.last_ms)) / 1000;
        s.total = sat_add(s.total, extra);
        if (g_sc.region >= 0) s.region[g_sc.region] = sat_add(s.region[g_sc.region], extra);
        s.last = sat_add(g_sc.session, extra); s.longest = std::max(s.longest, s.last);
    }
    return s;
}

/* 1234567 -> "1,234,567" with the language's grouping mark (a space where the locale uses a no-break one). */
std::wstring group_digits(uint64_t v)
{
    const std::wstring d = std::to_wstring(v);
    if (d.size() <= 3) return d;
    wchar_t mark[8] = {};
    if (!GetLocaleInfoEx(locale_of(g_lang), LOCALE_STHOUSAND, mark, 8) || !mark[0]) { mark[0] = L','; mark[1] = 0; }
    if (mark[0] == 0x00A0 || mark[0] == 0x202F || mark[0] == 0x2009) { mark[0] = L' '; mark[1] = 0; }
    else if (mark[0] > 127) { mark[0] = L','; mark[1] = 0; }
    std::wstring o;
    for (size_t i = 0; i < d.size(); i++) { if (i && (d.size() - i) % 3 == 0) o += mark; o += d[i]; }
    return o;
}
/* "2 h 41 m"; under an hour "41 m"; under a minute "0 m". */
std::wstring fmt_duration(uint64_t secs)
{
    const uint64_t h = secs / 3600, m = (secs % 3600) / 60;
    const std::wstring hu = sx(cv_launcher_stats::UNIT_H), mu = sx(cv_launcher_stats::UNIT_M);
    if (h) return group_digits(h) + L" " + hu + L" " + std::to_wstring(m) + L" " + mu;
    if (!m) return std::to_wstring(secs) + L" " + sx(cv_launcher_stats::UNIT_S);   /* under a minute: show the seconds, not "0 min" */
    return std::to_wstring(m) + L" " + mu;
}
uint64_t stats_region_seconds(int region) { const Stats s = stats_snapshot(); return region >= 0 && region < 3 ? s.region[region] : 0; }
std::wstring fmt_date(uint64_t unix_time)
{
    if (!unix_time || unix_time > 200000000000ULL) return L"-";
    ULARGE_INTEGER u; u.QuadPart = unix_time * 10000000ULL + 116444736000000000ULL;
    FILETIME ft; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    SYSTEMTIME utc, loc;
    if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &loc)) return L"-";
    wchar_t b[64];
    if (g_lang != LANG_AR && GetDateFormatEx(locale_of(g_lang), DATE_SHORTDATE, &loc, nullptr, b, 64, nullptr) > 0) return b;
    swprintf(b, 64, L"%04d-%02d-%02d", loc.wYear, loc.wMonth, loc.wDay);
    return b;
}
/* A slim row of tiles (Games page) and the line under it; returns the height used. */
float draw_stats(Graphics& gr, float x, float y, float w, const Font& fsm)
{
    namespace cs = cv_launcher_stats;
    const Stats s = stats_snapshot();
    const float gap = 10, tw = (w - 4 * gap) / 5, th = 46;
    const cs::Id ids[5] = { cs::TOTAL, cs::SESSIONS, cs::LONGEST, cs::LAST, cs::RESETS };
    const std::wstring values[5] = { fmt_duration(s.total), group_digits(s.sessions), fmt_duration(s.longest), fmt_duration(s.last), group_digits(s.resets) };
    const FontFamily& fam = family_of(*g_uf.panel_hd);
    const int style = g_uf.panel_hd->GetStyle();
    const FontFamily& lfam = family_of(*g_uf.tile);
    Font lab(&lfam, 11, FontStyleRegular, UnitPixel);
    StringFormat tf(StringFormat::GenericTypographic()); tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    for (int i = 0; i < 5; i++) {
        const float tx = x + i * (tw + gap);
        panel(gr, RectF(tx, y, tw, th), false, false, C_RED, 230, false);
        { SolidBrush top(C_RED); gr.FillRectangle(&top, floorf(tx + .5f), floorf(y + .5f), floorf(tw + .5f), 2.f); }
        float px = 18;   /* the largest size that fits the tile: a huge total shrinks instead of being cut */
        for (; px > 11; px -= 1) {
            Font f(&fam, px, style, UnitPixel); RectF m;
            gr.MeasureString(values[i].c_str(), -1, &f, PointF(0, 0), &tf, &m);
            if (m.Width <= tw - 24) break;
        }
        Font vf(&fam, px, style, UnitPixel);
        text(gr, values[i], tx + 12, y + 5, vf, C_TEXT, StringAlignmentNear, tw - 24, 24);
        draw_label(gr, sx(ids[i]), tx + 12, y + 28, tw - 24, 14, lab, lab, C_LABEL, StringAlignmentNear, 1.2f);
    }
    std::wstring line;
    if (!s.sessions) line = sx(cs::NONE_YET);
    else {
        line = std::wstring(sx(cs::LAST_PLAYED)) + L":  " + fmt_date(s.last_played);   /* each version's time is on its card */
    }
    line += L"      ·      " + std::wstring(sx(cs::RESETS_HINT));   /* what "resets" counts: the port's return to the title screen only */
    if (g_lang == LANG_AR) line = L"‫" + line + L"‬";
    const float lh = combo_line(gr, line, x, y + th + 5, w, 30.f, fsm, C_DIM, 25.f, -1);
    return th + 5.f + lh;
}

void draw_saves(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    const float x=SIDE+30.f,w=W-SIDE-60.f;
    FontFamily face(family(true,g_lang));Font title(&face,29,FontStyleBold,UnitPixel);
    text(gr,lx(design::SAVES_TITLE),x,24,title,C_TEXT,StringAlignmentNear,w,46);
    text(gr,lx(design::SAVES_DESC),x,76,fsm,C_DIM,StringAlignmentNear,w,25);
    float y=124;
    section(gr,T(S_SAVE_FOLDER),x,y,w,head);
    y+=44;
    path_row(gr, x, y, T(S_SAVE_FOLDER), save_folder().wstring(),
             T(g.s.saves.empty() ? S_SAVE_USING_DEFAULT : S_SAVE_SELECTED), true,
             ID_SAVE_BROWSE, ID_SAVE_OPEN, body, fsm);
    save_note(gr, T(S_SAVE_HINT), x + 175, y + 62, fsm);
    save_note(gr, T(S_SAVE_NO_MOVE), x + 175, y + 114, fsm);
    button(gr, RectF(x + 175, y + 168, 330, 32), T(S_SAVE_DEFAULT), ID_SAVE_DEFAULT,
           body, false, !g.s.saves.empty());
    if (g.running)
        text(gr, T(S_PATHS_RESTART), x + 520, y + 172, body, C_RED_HI,
             StringAlignmentNear, w - 520, 24);
    y+=230;
    section(gr,lx(design::SHOT_TITLE),x,y,w,head);
    y+=44;
    text(gr,lx(design::SHOT_DESC),x,y,fsm,C_DIM,StringAlignmentNear,w,20);
    const float sh=shortcut_block(gr,x,y+26,w,L"",L"",hk_key(cv_port_hotkeys::SHOT).c_str(),L"R1+R2+L1+L2+R3",L"RB+RT+LB+LT+RS",L"R+ZR+L+ZL+RS",body,fsm);
    button(gr,RectF(x,y+24+sh+8,330,32),T(S_SHOT_OPEN),ID_SHOT_OPEN,body);
}

bool file_patch_on(const FilePatch& p)
{
    for (const std::string& id : g.s.patch_files_on) if (id == p.id) return p.status == FilePatch::OK;
    return false;
}

/* A patch's card: title, one line of notes, a dim third line, the switch. */
void patch_card(Graphics& gr, float x, float y, float w, float h, bool on, bool usable, int id,
                const std::wstring& title, const std::wstring& desc, const std::wstring& foot, bool foot_warn,
                const Font& body, const Font& fsm)
{
    const bool hot = usable && g.hover == id;
    RectF card(x, y, w, h);
    panel(gr, card, on, hot);
    RectF sw(x + w - 56, y + (h - 22) / 2, 40, 22);
    GraphicsPath* sp = round_rect(sw, 11);
    SolidBrush sb(on ? C_RED : usable ? Color(255, 60, 52, 52) : Color(255, 40, 36, 36)); gr.FillPath(&sb, sp); delete sp;
    SolidBrush knob(usable ? C_TEXT : Color(255, 90, 84, 84));
    gr.FillEllipse(&knob, on ? sw.X + sw.Width - 19 : sw.X + 3, sw.Y + 3, 16.0f, 16.0f);
    const Color foot_c = foot_warn ? C_RED_HI : Color(255, 120, 110, 104);
    text(gr, title, x + 14, y + 6, body, usable ? C_TEXT : C_DIM, StringAlignmentNear, w - 190, 22);
    {
        const std::wstring dt = g_lang == LANG_AR ? L"\u202B" + desc + L"\u202C" : desc;
        StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
        sf.SetTrimming(StringTrimmingEllipsisWord);
        SolidBrush db(C_DIM);
        const float desc_h = (h < 70) ? std::max(20.f, h - 32.f) : 20.f;
        gr.DrawString(dt.c_str(), -1, &fsm, RectF(x + 14, y + 28, w - 90, desc_h), &sf, &db);
    }
    if (h < 70)   /* compact: the foot on the title's line, at the right */
        text(gr, foot, x + 14, y + 7, fsm, foot_c, StringAlignmentFar, w - 80, 20);
    else
        text(gr, foot, x + 14, y + 48, fsm, foot_c, StringAlignmentNear, w - 90, 20);
    if (usable) hit(x, y, w, h, id);
}

void scan_patch_dir()
{
    g.fpatches = patch_files_scan(g.s.patch_dir, &g.fpatch_files);
    g.patch_scroll = 0;
}

bool enhancement_is_live(int opt) {
    return opt == E_HIDE || opt == E_SKIP_TRANSITIONS || opt == E_SKIP_CUTSCENES || opt == E_FAST_INVENTORY
        || opt == E_HOLD_DOOR || opt == E_INVENTORY_EDGES || opt == E_TERMINAL_KEYBOARD;
}
void draw_enhancement(Graphics& gr,float x,float& y,float w,int option,const Font& body,const Font& fsm) {
    if(option==E_SMOOTH)return;
    const bool usable=!g.running||enhancement_is_live(option);
    option_card(gr,x,y,w,56,g.s.enhancements[option],usable?ID_ENHANCEMENT+option:-1,
                enhancement_text(g_lang,option,false),enhancement_text(g_lang,option,true),body,fsm);
    y+=62;
}
/* Door skip 4-mode mutually-exclusive selector (Off / Classic / Fast / Supreme)
 * paired with the independent elevator/submarine skip and RE3 hold-to-open
 * toggles in the same Transitions & Doors card. */
void door_skip_card(Graphics& gr, float x, float y, float w, const Font& body, const Font& fsm)
{
    const float h = 300.0f;
    const int mode = std::clamp(g.s.door_skip_mode, 0, 3);
    const bool skip_on = g.s.enhancements[E_SKIP_TRANSITIONS] != 0;
    const bool cutscenes_on = g.s.enhancements[E_SKIP_CUTSCENES] != 0;
    const bool hold_on = g.s.enhancements[E_HOLD_DOOR] != 0;
    const bool usable = !g.running || enhancement_is_live(E_SKIP_TRANSITIONS);
    const int skip_id = ID_ENHANCEMENT + E_SKIP_TRANSITIONS;
    const int cutscenes_id = ID_ENHANCEMENT + E_SKIP_CUTSCENES;
    const int hold_id = ID_ENHANCEMENT + E_HOLD_DOOR;
    RectF card(x, y, w, h);
    panel(gr, card, mode > 0 || skip_on || cutscenes_on || hold_on);

    const Color foot_c(255, 120, 110, 104);
    text(gr, T(S_PATCH_DOOR_T), x + 14, y + 6, body, C_TEXT, StringAlignmentNear, w - 260, 22);

    const float gap = 8.0f;
    const float bw = (w - 28.0f - gap * 3.0f) / 4.0f;
    for (int m = 0; m < 4; ++m) {
        RectF r(x + 14.0f + m * (bw + gap), y + 32.0f, bw, 30.0f);
        const bool sel = (mode == m);
        const bool hot = (g.hover == ID_DOOR_MODE + m);
        {
            SolidBrush bb(sel ? (hot ? Color(255, 236, 34, 68) : C_RED) : (hot ? Color(38, 214, 8, 46) : Color(8, 255, 255, 255)));
            gr.FillRectangle(&bb, r);
            if (!sel) { Pen bpen(hot ? C_RED : C_FIELD_BD, 1); gr.DrawRectangle(&bpen, r.X + .5f, r.Y + .5f, r.Width - 1, r.Height - 1); }
        }
        text(gr, cv_door_skip_text::label(g_lang, m), r.X, r.Y, body,
             sel ? C_PLAY_INK : hot ? C_TEXT : C_DIM, StringAlignmentCenter, r.Width, r.Height);
        hit(r.X, r.Y, r.Width, r.Height, ID_DOOR_MODE + m);
    }

    const std::wstring credit = std::wstring(cv_door_skip_text::label(g_lang, 1)) + L": Kapdap (RPCS3)  ·  " +
        cv_door_skip_text::label(g_lang, 2) + L" / " + cv_door_skip_text::label(g_lang, 3) + L": Kastiel";
    RectF credit_box;
    gr.MeasureString(credit.c_str(), -1, &fsm, PointF(0, 0), &credit_box);
    const float credit_w = std::min(credit_box.Width + 4.0f, (w - 28.0f) * 0.5f);
    text(gr, credit, x + w - 14 - credit_w, y + 68, fsm, foot_c, StringAlignmentFar, credit_w, 20);
    text(gr, cv_door_skip_text::desc(g_lang, mode), x + 14, y + 68, fsm, C_DIM,
         StringAlignmentNear, w - 28 - credit_w - 12, 20);

    auto inner_toggle = [&](float ty, int opt_id, bool on, int enh, bool show_credit) {
        const float th = 64.0f;
        const bool hot = usable && g.hover == opt_id;
        if (hot) {
            RectF hr(x + 4.0f, ty, w - 8.0f, th);
            SolidBrush hb(C_HOVER); gr.FillRectangle(&hb, hr);
        }
        RectF sw(x + w - 56, ty + (th - 22) / 2, 40, 22);
        GraphicsPath* sp = round_rect(sw, 11);
        SolidBrush sb(on ? C_RED : usable ? Color(255, 60, 52, 52) : Color(255, 40, 36, 36)); gr.FillPath(&sb, sp); delete sp;
        SolidBrush knob(usable ? C_TEXT : Color(255, 90, 84, 84));
        gr.FillEllipse(&knob, on ? sw.X + sw.Width - 19 : sw.X + 3, sw.Y + 3, 16.0f, 16.0f);
        if (show_credit) {
            text(gr, T(S_PATCH_LOGO_C), x + w - 220, ty + 7, fsm, foot_c, StringAlignmentFar, 154, 18);
        }
        text(gr, enhancement_text(g_lang, enh, false), x + 14, ty + 6, body,
             usable ? C_TEXT : C_DIM, StringAlignmentNear, w - (show_credit ? 240 : 90), 22);
        {
            const std::wstring d = enhancement_text(g_lang, enh, true);
            const std::wstring dt = g_lang == LANG_AR ? L"\u202B" + d + L"\u202C" : d;
            StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
            sf.SetTrimming(StringTrimmingEllipsisWord);
            SolidBrush db(C_DIM);
            gr.DrawString(dt.c_str(), -1, &fsm, RectF(x + 14, ty + 28, w - 90, 32), &sf, &db);
        }
        if (usable) hit(x + 4.0f, ty, w - 8.0f, th, opt_id);
    };

    Pen sep(Color(255, 56, 46, 38), 1);
    gr.DrawLine(&sep, x + 14.0f, y + 94.0f, x + w - 14.0f, y + 94.0f);
    inner_toggle(y + 96.0f, skip_id, skip_on, E_SKIP_TRANSITIONS, true);
    gr.DrawLine(&sep, x + 14.0f, y + 162.0f, x + w - 14.0f, y + 162.0f);
    inner_toggle(y + 164.0f, cutscenes_id, cutscenes_on, E_SKIP_CUTSCENES, true);
    gr.DrawLine(&sep, x + 14.0f, y + 230.0f, x + w - 14.0f, y + 230.0f);
    inner_toggle(y + 232.0f, hold_id, hold_on, E_HOLD_DOOR, true);
}

void draw_patches(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    float x = SIDE + 32.0f, y = 26;
    const float w = W - SIDE - 64.0f;
    section(gr, T(S_PATCHES_TITLE), x, y, w, head);
    text(gr, T(S_PATCHES_HINT),
         x, y + 32, fsm, C_DIM, StringAlignmentNear, w, 20);
    y += 62;

    auto patch_cat = [&](int cat) {
        const wchar_t* label = patch_category_text(g_lang, cat);
        const Color gold(255, 196, 168, 118);
        const Color line_c(255, 68, 54, 42);
        RectF tb;
        gr.MeasureString(label, -1, &fsm, PointF(0, 0), &tb);
        text(gr, label, x, y, fsm, gold, StringAlignmentNear, w, 18);
        Pen lp(line_c, 1);
        const float lx = x + tb.Width + 10.0f;
        if (lx < x + w - 8.0f) gr.DrawLine(&lp, lx, y + 9.0f, x + w, y + 9.0f);
        y += 22.0f;
    };

    /* 1. Transitions & Doors */
    patch_cat(0);
    door_skip_card(gr, x, y, w, body, fsm);
    y += 310;

    /* 2. Inventory */
    patch_cat(1);
    patch_card(gr, x, y, w, 64, g.s.enhancements[E_FAST_INVENTORY], true, ID_ENHANCEMENT + E_FAST_INVENTORY,
               enhancement_text(g_lang, E_FAST_INVENTORY, false), enhancement_text(g_lang, E_FAST_INVENTORY, true),
               T(S_PATCH_LOGO_C), false, body, fsm);
    y += 70;
    patch_card(gr, x, y, w, 64, g.s.enhancements[E_INVENTORY_EDGES], true, ID_ENHANCEMENT + E_INVENTORY_EDGES,
               enhancement_text(g_lang, E_INVENTORY_EDGES, false), enhancement_text(g_lang, E_INVENTORY_EDGES, true),
               T(S_PATCH_LOGO_C), false, body, fsm);
    y += 70;
    {
        const bool on = g.s.enhancements[E_TERMINAL_KEYBOARD], hot = g.hover == ID_ENHANCEMENT + E_TERMINAL_KEYBOARD;
        const float ch = 88.f;
        panel(gr, RectF(x, y, w, ch), on, hot);
        RectF sw(x + w - 56, y + (ch - 22) / 2, 40, 22);
        GraphicsPath* sp = round_rect(sw, 11);
        SolidBrush sb(on ? C_RED : Color(255, 60, 52, 52)); gr.FillPath(&sb, sp); delete sp;
        SolidBrush knob(C_TEXT);
        gr.FillEllipse(&knob, on ? sw.X + sw.Width - 19 : sw.X + 3, sw.Y + 3, 16.0f, 16.0f);
        text(gr, enhancement_text(g_lang, E_TERMINAL_KEYBOARD, false), x + 14, y + 6, body, C_TEXT, StringAlignmentNear, w - 190, 22);
        text(gr, T(S_PATCH_LOGO_C), x + 14, y + 7, fsm, Color(255, 120, 110, 104), StringAlignmentFar, w - 80, 20);
        {
            const std::wstring d = enhancement_text(g_lang, E_TERMINAL_KEYBOARD, true);
            const std::wstring dt = g_lang == LANG_AR ? L"\u202B" + d + L"\u202C" : d;
            StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
            sf.SetTrimming(StringTrimmingEllipsisWord);
            SolidBrush db(C_DIM);
            gr.DrawString(dt.c_str(), -1, &fsm, RectF(x + 14, y + 28, w - 90, 32), &sf, &db);
        }
        static const wchar_t* const k_esc_hint[LANG_COUNT] = {
            L"para sair do computador no jogo.", L"to exit the in-game computer.", L"para salir del ordenador del juego.",
            L"\u3067\u30b2\u30fc\u30e0\u5185\u7aef\u672b\u3092\u9589\u3058\u307e\u3059\u3002", L"pour quitter l\u2019ordinateur du jeu.",
            L"zum Verlassen des Spiel-Terminals.", L"per uscire dal computer del gioco.", L"aby wyj\u015b\u0107 z komputera w grze.",
            L"oyun i\u00e7i bilgisayardan \u00e7\u0131kmak i\u00e7in.", L"\u0644\u0644\u062e\u0631\u0648\u062c \u0645\u0646 \u0627\u0644\u062d\u0627\u0633\u0648\u0628 \u062f\u0627\u062e\u0644 \u0627\u0644\u0644\u0639\u0628\u0629.",
            L"\u9000\u51fa\u6e38\u620f\u5185\u7535\u8111\u754c\u9762\u3002", L"\uac8c\uc784 \ub0b4 \ucef4\ud4e8\ud130\uc5d0\uc11c \ub098\uac00\uae30.",
            L"\u0434\u043b\u044f \u0432\u044b\u0445\u043e\u0434\u0430 \u0438\u0437 \u0438\u0433\u0440\u043e\u0432\u043e\u0433\u043e \u043a\u043e\u043c\u043f\u044c\u044e\u0442\u0435\u0440\u0430."
        };
        const int lg = (g_lang >= 0 && g_lang < LANG_COUNT) ? g_lang : LANG_EN;
        const float ey = y + 63.f;
        key_glyph(gr, VK_ESCAPE, x + 14.f, ey, 19.f);
        text(gr, k_esc_hint[lg], x + 38.f, ey - 1.f, fsm, C_DIM, StringAlignmentNear, w - 132.f, 21.f);
        hit(x, y, w, ch, ID_ENHANCEMENT + E_TERMINAL_KEYBOARD);
    }
    y += 98;

    /* 3. Startup */
    patch_cat(2);
    for (int i = 1; i < NPATCHES; i++) {
        if (is_cheat(i)) continue;   /* on the Cheats page */
        patch_card(gr, x, y, w, 50, g.s.patch[i], true, ID_PATCH + i, T(k_patches[i].title), T(k_patches[i].desc),
                   T(k_patches[i].credit), false, body, fsm);
        y += 56;
    }
    patch_card(gr, x, y, w, 56, g.s.enhancements[E_NOTICES], !g.running, ID_ENHANCEMENT + E_NOTICES,
               enhancement_text(g_lang, E_NOTICES, false), enhancement_text(g_lang, E_NOTICES, true),
               T(S_PATCH_LOGO_C), false, body, fsm);
    y += 66;
    /* patches from files: made by the player or shared by others */
    section(gr, T(S_PATCH_CUSTOM_T), x, y, w, head);
    { StringFormat sf; sf.SetLineAlignment(StringAlignmentNear);   /* two lines, wrapped */
      if (g_lang == LANG_AR) sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
      SolidBrush brush(C_DIM);
      gr.DrawString(T(S_PATCH_CUSTOM_D), -1, &fsm, RectF(x, y + 34, w, 40), &sf, &brush); }
    y += 80;
    std::wstring note;
    if (!g.s.patch_dir.empty()) {
        wchar_t b[200];
        if (g.fpatches.empty()) note = T(S_PATCH_NONE);
        else { swprintf(b, 200, T(S_PATCH_FOUND_FMT), (int)g.fpatches.size(), g.fpatch_files); note = b; }
    }
    path_row(gr, x, y, T(S_PATCH_FOLDER), g.s.patch_dir, g.s.patch_dir.empty() ? std::wstring(T(S_PATCH_FOLDER_HINT)) : note,
             !g.fpatches.empty() || g.s.patch_dir.empty(), ID_PATCH_DIR_BROWSE, ID_PATCH_DIR_OPEN, body, fsm);
    button(gr, RectF(x + 175, y + 62, 230, 32), T(S_PATCH_CLEAR_PATH), ID_PATCH_DIR_CLEAR,
           body, false, !g.s.patch_dir.empty());
    text(gr, T(S_PATCH_CLEAR_PATH_HINT), x + 419, y + 62, fsm, C_DIM,
         StringAlignmentNear, w - 419, 36);
    y += 108;
    g_page_end = std::max(g_page_end, y + 20.0f);
    /* Custom .yml patches flow directly inside the page's vertical scroll */
    g.patch_scroll_max = 0.0f;
    g.patch_scroll = 0.0f;
    const float ch = 76, gap = 8;
    for (size_t i = 0; i < g.fpatches.size(); i++) {
        const FilePatch& p = g.fpatches[i];
        std::wstring foot;
        wchar_t b[400];
        if (p.status == FilePatch::CODE) foot = T(S_PATCH_CODE);
        else if (p.status == FilePatch::TYPE) { swprintf(b, 400, T(S_PATCH_TYPE_FMT), p.bad_type.c_str()); foot = b; }
        else { swprintf(b, 400, T(S_PATCH_FROM_FMT), p.author.empty() ? L"?" : p.author.c_str(), p.file.c_str()); foot = b; }
        patch_card(gr, x, y, w, ch, file_patch_on(p), p.status == FilePatch::OK, ID_FPATCH + (int)i, p.title, p.notes, foot,
                   p.status != FilePatch::OK, body, fsm);
        y += ch + gap;
    }
    g_page_end = std::max(g_page_end, y + 20.0f);
}

void draw_radio(Graphics& gr, float x, float y, const std::wstring& t, bool on, int id, const Font& f)
{
    Pen pen(on ? C_TEXT : C_DIM, 1.5f);
    gr.DrawEllipse(&pen, x, y + 6, 16.0f, 16.0f);
    if (on) { SolidBrush b(C_TEXT); gr.FillEllipse(&b, x + 4, y + 10, 8.0f, 8.0f); }
    text(gr, t, x + 24, y, f, C_TEXT, StringAlignmentNear, 120, 28);
    hit(x, y, 140, 28, id);
}

/* The connected controller, drawn as a vector in a 100 x 68 design box and
 * scaled into r: DualSense (light shell, dark centre band), DualShock 4 (one
 * tone, dark touchpad), Xbox (rounder, offset sticks, logo button) or Switch
 * (the Xbox outline as Joy-Con in a grip: neon blue and red halves). */
void draw_controller(Graphics& gr, int kind, RectF r)
{
    GraphicsState st = gr.Save();
    gr.TranslateTransform(r.X, r.Y);
    gr.ScaleTransform(r.Width / 100.0f, r.Height / 68.0f);
    const Color shell = kind == PAD_KIND_DUALSENSE ? Color(255, 236, 232, 226) : Color(255, 200, 196, 190);
    const Color dark(255, 34, 30, 30), mid(255, 92, 86, 84);
    SolidBrush bShell(shell), bDark(dark), bMid(mid);
    Pen pDark(dark, 1.8f), pShell(shell, 1.8f);
    pDark.SetLineJoin(LineJoinRound); pShell.SetLineJoin(LineJoinRound);
    auto ring = [&](Pen& p, float cx, float cy, float rr) { gr.DrawEllipse(&p, cx - rr, cy - rr, 2 * rr, 2 * rr); };
    auto disc = [&](Brush& b, float cx, float cy, float rr) { gr.FillEllipse(&b, cx - rr, cy - rr, 2 * rr, 2 * rr); };
    auto cross = [&](Brush& b, float cx, float cy, float a, float w) {
        gr.FillRectangle(&b, cx - w / 2, cy - a, w, 2 * a); gr.FillRectangle(&b, cx - a, cy - w / 2, 2 * a, w); };
    GraphicsPath body;
    if (kind == PAD_KIND_XINPUT || kind == PAD_KIND_SWITCH) {
        body.StartFigure();
        body.AddLine(24.0f, 9.0f, 76.0f, 9.0f);
        body.AddBezier(76.0f, 9.0f, 88.0f, 9.0f, 95.0f, 16.0f, 96.0f, 28.0f);
        body.AddBezier(96.0f, 28.0f, 98.0f, 44.0f, 98.0f, 58.0f, 92.0f, 64.0f);
        body.AddBezier(92.0f, 64.0f, 88.0f, 68.0f, 80.0f, 66.0f, 76.0f, 60.0f);
        body.AddBezier(76.0f, 60.0f, 72.0f, 54.0f, 66.0f, 52.0f, 60.0f, 52.0f);
        body.AddLine(60.0f, 52.0f, 40.0f, 52.0f);
        body.AddBezier(40.0f, 52.0f, 34.0f, 52.0f, 28.0f, 54.0f, 24.0f, 60.0f);
        body.AddBezier(24.0f, 60.0f, 20.0f, 66.0f, 12.0f, 68.0f, 8.0f, 64.0f);
        body.AddBezier(8.0f, 64.0f, 2.0f, 58.0f, 2.0f, 44.0f, 4.0f, 28.0f);
        body.AddBezier(4.0f, 28.0f, 5.0f, 16.0f, 12.0f, 9.0f, 24.0f, 9.0f);
        body.CloseFigure();
        if (kind == PAD_KIND_SWITCH) {
            Region clip(&body); gr.SetClip(&clip, CombineModeIntersect);
            SolidBrush blue(Color(255, 0, 165, 225)), red(Color(255, 240, 72, 64)), grip(Color(255, 70, 68, 72));
            gr.FillRectangle(&blue, 0.0f, 0.0f, 44.0f, 68.0f);
            gr.FillRectangle(&red, 56.0f, 0.0f, 44.0f, 68.0f);
            gr.FillRectangle(&grip, 44.0f, 0.0f, 12.0f, 68.0f);
            gr.ResetClip();
            ring(pDark, 24, 26, 6.5f); disc(bDark, 24, 26, 3.6f);        /* left stick, high */
            ring(pDark, 34, 39, 2.3f); ring(pDark, 34, 49, 2.3f);        /* the four arrow buttons */
            ring(pDark, 29, 44, 2.3f); ring(pDark, 39, 44, 2.3f);
            ring(pDark, 76, 19, 3.0f); ring(pDark, 83, 26, 3.0f);        /* X A B Y */
            ring(pDark, 76, 33, 3.0f); ring(pDark, 69, 26, 3.0f);
            ring(pDark, 66, 46, 6.5f); disc(bDark, 66, 46, 3.6f);        /* right stick, low */
            Pen pm(dark, 1.4f);
            gr.DrawLine(&pm, 38.0f, 15.0f, 42.0f, 15.0f);                /* minus */
            gr.DrawLine(&pm, 58.0f, 15.0f, 62.0f, 15.0f); gr.DrawLine(&pm, 60.0f, 13.0f, 60.0f, 17.0f);   /* plus */
            gr.DrawRectangle(&pm, 39.0f, 51.0f, 3.2f, 3.2f);              /* capture */
            ring(pm, 61, 39, 1.8f);                                      /* home */
            gr.Restore(st);
            return;
        }
        gr.FillPath(&bShell, &body);
        ring(pDark, 26, 27, 7.5f); ring(pDark, 26, 27, 4.5f);        /* left stick, high */
        ring(pDark, 62, 44, 7.5f); ring(pDark, 62, 44, 4.5f);        /* right stick, low */
        cross(bDark, 38, 44, 6.5f, 3.6f);                            /* d-pad */
        ring(pDark, 76, 19, 3.2f); ring(pDark, 83, 26, 3.2f);        /* A B X Y */
        ring(pDark, 76, 33, 3.2f); ring(pDark, 69, 26, 3.2f);
        ring(pDark, 50, 17, 4.6f);                                   /* Xbox button */
        Pen x(dark, 1.4f); gr.DrawLine(&x, 47.6f, 14.6f, 52.4f, 19.4f); gr.DrawLine(&x, 47.6f, 19.4f, 52.4f, 14.6f);
        disc(bDark, 43, 27, 1.6f); disc(bDark, 57, 27, 1.6f);        /* view / menu */
    } else {
        body.StartFigure();
        body.AddLine(20.0f, 8.0f, 80.0f, 8.0f);
        body.AddBezier(80.0f, 8.0f, 88.0f, 8.0f, 94.0f, 12.0f, 95.0f, 22.0f);
        body.AddBezier(95.0f, 22.0f, 97.0f, 36.0f, 99.0f, 52.0f, 96.0f, 62.0f);
        body.AddBezier(96.0f, 62.0f, 94.0f, 68.0f, 84.0f, 68.0f, 80.0f, 62.0f);
        body.AddBezier(80.0f, 62.0f, 76.0f, 56.0f, 70.0f, 48.0f, 62.0f, 48.0f);
        body.AddLine(62.0f, 48.0f, 38.0f, 48.0f);
        body.AddBezier(38.0f, 48.0f, 30.0f, 48.0f, 24.0f, 56.0f, 20.0f, 62.0f);
        body.AddBezier(20.0f, 62.0f, 16.0f, 68.0f, 6.0f, 68.0f, 4.0f, 62.0f);
        body.AddBezier(4.0f, 62.0f, 1.0f, 52.0f, 3.0f, 36.0f, 5.0f, 22.0f);
        body.AddBezier(5.0f, 22.0f, 6.0f, 12.0f, 12.0f, 8.0f, 20.0f, 8.0f);
        body.CloseFigure();
        gr.FillPath(&bShell, &body);
        if (kind == PAD_KIND_DUALSENSE) {
            /* the dark centre band that holds the sticks */
            GraphicsPath band;
            band.StartFigure();
            band.AddBezier(22.0f, 30.0f, 34.0f, 27.0f, 66.0f, 27.0f, 78.0f, 30.0f);
            band.AddBezier(78.0f, 30.0f, 74.0f, 38.0f, 68.0f, 48.0f, 62.0f, 48.0f);
            band.AddLine(62.0f, 48.0f, 38.0f, 48.0f);
            band.AddBezier(38.0f, 48.0f, 32.0f, 48.0f, 26.0f, 38.0f, 22.0f, 30.0f);
            band.CloseFigure();
            gr.FillPath(&bDark, &band);
            GraphicsPath* tp = round_rect(RectF(33, 6, 34, 20), 3);   /* touchpad */
            gr.FillPath(&bShell, tp); Pen tpe(mid, 1.2f); gr.DrawPath(&tpe, tp); delete tp;
            ring(pShell, 38, 39, 5.5f); ring(pShell, 62, 39, 5.5f);  /* sticks on the band */
            disc(bShell, 50, 41, 1.8f);                              /* PS button */
        } else {
            GraphicsPath* tp = round_rect(RectF(34, 8, 32, 18), 3);   /* touchpad */
            gr.FillPath(&bDark, tp); delete tp;
            disc(bDark, 36, 41, 6.5f); disc(bDark, 64, 41, 6.5f);   /* sticks */
            disc(bMid, 36, 41, 3.2f); disc(bMid, 64, 41, 3.2f);
            disc(bDark, 50, 36, 2.2f);                               /* PS button */
        }
        cross(bDark, 18, 26, 6.0f, 3.4f);                            /* d-pad */
        ring(pDark, 82, 19, 2.8f); ring(pDark, 88, 26, 2.8f);        /* face buttons */
        ring(pDark, 82, 33, 2.8f); ring(pDark, 76, 26, 2.8f);
    }
    gr.Restore(st);
}

/* Controller status: a card with the connected controller, a coloured dot
 * and the model; a struck-through generic pad when there is none. */
/* No controller: a gamepad outline (body with two grips, d-pad, four buttons, two sticks, centre buttons) in a
 * 100 x 68 design box, with a small red "disconnected" badge on the right grip. */
void draw_pad_none(Graphics& gr, RectF r)
{
    GraphicsState st = gr.Save();
    gr.TranslateTransform(r.X, r.Y); gr.ScaleTransform(r.Width / 100.f, r.Height / 68.f * 1.f);
    const float lw = 1.6f / (r.Width / 100.f);   /* 1.6 px strokes */
    Pen pen(C_DIM, lw); pen.SetLineJoin(LineJoinRound); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
    GraphicsPath body;
    body.AddLine(28.f, 8.f, 72.f, 8.f);
    body.AddBezier(72.f, 8.f, 84.f, 8.f, 92.f, 16.f, 95.f, 30.f);
    body.AddBezier(95.f, 30.f, 98.f, 44.f, 98.f, 56.f, 90.f, 60.f);
    body.AddBezier(90.f, 60.f, 82.f, 64.f, 76.f, 56.f, 72.f, 48.f);
    body.AddBezier(72.f, 48.f, 68.f, 46.f, 64.f, 44.f, 60.f, 44.f);
    body.AddLine(60.f, 44.f, 40.f, 44.f);
    body.AddBezier(40.f, 44.f, 36.f, 44.f, 32.f, 46.f, 28.f, 48.f);
    body.AddBezier(28.f, 48.f, 24.f, 56.f, 18.f, 64.f, 10.f, 60.f);
    body.AddBezier(10.f, 60.f, 2.f, 56.f, 2.f, 44.f, 5.f, 30.f);
    body.AddBezier(5.f, 30.f, 8.f, 16.f, 16.f, 8.f, 28.f, 8.f);
    body.CloseFigure();
    gr.DrawPath(&pen, &body);
    {   /* d-pad: a plus */
        const float cx = 24, cy = 24, a = 2.9f, l = 7.f;
        PointF p[12] = { PointF(cx - a, cy - l), PointF(cx + a, cy - l), PointF(cx + a, cy - a), PointF(cx + l, cy - a), PointF(cx + l, cy + a), PointF(cx + a, cy + a),
                         PointF(cx + a, cy + l), PointF(cx - a, cy + l), PointF(cx - a, cy + a), PointF(cx - l, cy + a), PointF(cx - l, cy - a), PointF(cx - a, cy - a) };
        gr.DrawPolygon(&pen, p, 12);
    }
    const float bx = 76, by = 24, d = 6.5f, br = 2.9f;   /* four face buttons */
    for (const PointF& c : { PointF(bx, by - d), PointF(bx, by + d), PointF(bx - d, by), PointF(bx + d, by) }) gr.DrawEllipse(&pen, c.X - br, c.Y - br, 2 * br, 2 * br);
    gr.DrawEllipse(&pen, 40.f - 5.5f, 35.f - 5.5f, 11.f, 11.f);   /* sticks */
    gr.DrawEllipse(&pen, 60.f - 5.5f, 35.f - 5.5f, 11.f, 11.f);
    { SolidBrush dot(C_DIM); gr.FillEllipse(&dot, 44.f, 20.f, 3.6f, 3.6f); gr.FillEllipse(&dot, 52.4f, 20.f, 3.6f, 3.6f); }   /* centre buttons */
    {   /* the red badge, with a dark ring to lift it off the outline */
        const float cx = 86, cy = 56;
        SolidBrush ring(Color(255, 40, 30, 32)); gr.FillEllipse(&ring, cx - 13, cy - 13, 26.f, 26.f);
        SolidBrush red(C_RED); gr.FillEllipse(&red, cx - 10, cy - 10, 20.f, 20.f);
        Pen x(C_TEXT, lw * 1.2f); x.SetStartCap(LineCapRound); x.SetEndCap(LineCapRound);
        gr.DrawLine(&x, cx - 4.f, cy - 4.f, cx + 4.f, cy + 4.f); gr.DrawLine(&x, cx - 4.f, cy + 4.f, cx + 4.f, cy - 4.f);
    }
    gr.Restore(st);
}
void draw_pad_card(Graphics& gr, float x, float y, float w, float h, const Font& body, const Font& fsm)
{
    const bool on = !g.pad_status.empty();
    const Color accent = on ? Color(255, 110, 200, 100) : Color(255, 200, 70, 70);
    panel(gr, RectF(x, y, w, h), true, false, accent);
    { SolidBrush tint(Color(on ? 26 : 34, accent.GetR(), accent.GetG(), accent.GetB())); gr.FillRectangle(&tint, RectF(x, y, w, h)); }
    if (on) draw_controller(gr, g.pad_kind, RectF(x + 10, y + (h - 40) / 2, 59, 40));
    if (!on) draw_pad_none(gr, RectF(x + 12, y + (h - 38) / 2, 56, 38));
    /* model + hint */
    const std::wstring model = g.pad_kind == PAD_KIND_XINPUT ? std::wstring(T(S_PAD_XBOX)) : g.pad_status;
    std::wstring title = T(S_PAD_NONE);
    if (on) { title = T(S_PAD_CONNECTED_FMT); title.replace(title.find(L"%s"), 2, model); }
    if (on && g.pad_count > 1) title += L"  (+" + std::to_wstring(g.pad_count - 1) + L")";
    /* The card's colour and this dot carry the state, so the text gets the
     * whole width (the old CONECTADO pill left it ~100 px and cut it off). */
    SolidBrush dot(accent); gr.FillEllipse(&dot, x + 82, y + h / 2 - 15, 8.0f, 8.0f);
    /* Long translations (or a long model name) shrink to fit instead of
     * being cut with "...", down to 65% of the size. */
    auto fit = [&](const std::wstring& t, const Font& f, float avail) -> std::unique_ptr<Font> {
        RectF m; gr.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &m);
        if (m.Width <= avail) return nullptr;
        const float sz = std::max(f.GetSize() * 0.65f, f.GetSize() * avail / m.Width);
        return std::make_unique<Font>(&family_of(f), sz, f.GetStyle(), f.GetUnit());
    };
    const std::wstring hint = T(on ? S_PAD_KB_TOO : S_PAD_PLUG);
    auto tf = fit(title, body, w - 108), hf = fit(hint, fsm, w - 94);
    text(gr, title, x + 96, y + h / 2 - 22, tf ? *tf : body, on ? C_TEXT : C_RED_HI, StringAlignmentNear, w - 104, 22);
    text(gr, hint, x + 82, y + h / 2, hf ? *hf : fsm, C_DIM, StringAlignmentNear, w - 90, 20);
}

/* The icon set in use: the chosen one, or the connected controller's. */
/* (Automatic and keyboard name the controller's own buttons in this table.) */
int icon_layout()
{
    if (g.s.layout == 4) return 2;
    if (g.s.layout < 2) return g.s.layout;
    return g.pad_kind == PAD_KIND_XINPUT ? 1 : g.pad_kind == PAD_KIND_SWITCH ? 2 : 0;
}

/* The Xbox button that plays a PS3 role. Xbox icons come with the Xbox 360
 * layout (pad_phys_360_layout, set from set_icon_env): the L1/R1 roles sit on
 * the triggers and Select/Start on Start/Back, so they are drawn and named so. */
int xbox_button(int pb)
{
    switch (pb) {
    case PB_L1: return PB_L2;  case PB_L2: return PB_L1;
    case PB_R1: return PB_R2;  case PB_R2: return PB_R1;
    case PB_SELECT: return PB_START;  case PB_START: return PB_SELECT;
    default: return pb;
    }
}
int shown_button(int pb) { return icon_layout() == 1 ? xbox_button(pb) : pb; }

RectF srt_slider_rect(int id);
void srt_slider(Graphics& gr, int id, RectF r, int value, int minimum, int maximum, const Font& body, bool enabled = true);
RectF g_rumble_rect;   /* the upright vibration slider on the Controles page (page coordinates) */
void rumble_vslider(Graphics& gr, RectF r, int value)
{
    const float cx = r.X + r.Width / 2, top = r.Y + 10, bot = r.Y + r.Height - 10;
    const float thumb = bot - (bot - top) * cv_launcher_controls::slider_fraction(value, 0, 200);
    Pen track(C_FIELD_BD, 5); track.SetStartCap(LineCapRound); track.SetEndCap(LineCapRound);
    gr.DrawLine(&track, cx, top, cx, bot);
    Pen progress(C_RED, 5); progress.SetStartCap(LineCapRound); progress.SetEndCap(LineCapRound);
    if (thumb < bot) gr.DrawLine(&progress, cx, bot, cx, thumb);
    { Pen mark(Color(90, 225, 214, 200), 1); const float mid = bot - (bot - top) * .5f; gr.DrawLine(&mark, cx + 12, mid, cx + 18, mid); gr.DrawLine(&mark, cx - 18, mid, cx - 12, mid); }   /* 100% */
    if (g.srt_drag == ID_RUMBLE || g.hover == ID_RUMBLE) { SolidBrush glow(Color(45, 230, 50, 50)); gr.FillEllipse(&glow, cx - 11, thumb - 11, 22.f, 22.f); }
    SolidBrush fill(C_TEXT); Pen border(C_RED, 2);
    gr.FillEllipse(&fill, cx - 7, thumb - 7, 14.f, 14.f); gr.DrawEllipse(&border, cx - 7, thumb - 7, 14.f, 14.f);
}

void draw_controles(Graphics& gr, const Font& head, const Font& body, const Font& fsm, const Font& col)
{
    float x = SIDE + 32.0f, y = 22;
    section(gr, T(S_CONTROLS_TITLE), x, y, W - SIDE - 64.0f, head);
    text(gr, T(S_CONTROLS_HINT), x, y + 32, fsm, C_DIM, StringAlignmentNear, 820, 20);
    y += 72;
    text(gr, T(S_ICONS), x, y, body, C_TEXT, StringAlignmentNear, 160, 28);
    float card_x = 0;
    /* Each choice takes its label's measured width, so four fit beside the
     * controller card in every language. */
    {
        const struct { std::wstring t; int layout, id; } opts[] = {
            { T(S_ICONS_AUTO), 2, ID_LAYOUT_AUTO }, { L"PlayStation", 0, ID_LAYOUT_PS },
            { L"Xbox", 1, ID_LAYOUT_XB }, { L"Nintendo Switch", 4, ID_LAYOUT_SW }, { T(S_ICONS_KB), 3, ID_LAYOUT_KB } };
        StringFormat sf(StringFormat::GenericTypographic());
        float rx = x + 160;
        for (const auto& o : opts) {
            RectF m; gr.MeasureString(o.t.c_str(), -1, &body, PointF(0, 0), &sf, &m);
            draw_radio(gr, rx, y, o.t, g.s.layout == o.layout, o.id, body);
            rx += 24 + m.Width + 16;
        }
        draw_pad_card(gr, rx, y - 14, x + W - SIDE - 64.0f - rx, 56, body, fsm);
        card_x = rx;
    }
    /* What the choice does, in one short line under it. */
    text(gr, T(S_ICONS_HINT), x, y + 24, fsm, C_DIM, StringAlignmentNear, card_x - x - 12, 18);
    y += 54;
    /* 28 px rows: with 16 of them the Restore row ends above the bottom bar
     * (Jogar / Voltar ao jogo at H - 78); 31 px ran the two into each other. */
    /* Keyboard: PAD_KEY_SLOTS keys per action; controller: PAD_BTN_SLOTS
     * buttons. Each box has a cross to empty it; the first is what the
     * game's icons show. */
    const float c1 = x, c2 = x + 168, c3 = x + 578, rowh = 28;
    const float kw = 130, kgap = 5, bw = 144, bgap = 6;
    const float kcol = PAD_KEY_SLOTS * kw + (PAD_KEY_SLOTS - 1) * kgap, bcol = PAD_BTN_SLOTS * bw + (PAD_BTN_SLOTS - 1) * bgap;
    /* The column whose icons the game shows is marked (red, underlined);
     * the other is dimmed. Automatic marks both. */
    const bool kb_on = g.s.layout == 2 || g.s.layout == 3, pad_on = g.s.layout != 3;
    /* the table sits in a panel; the vibration panel takes the room on its right */
    const float tpx = x - 10, tpy = y - 8, tpw = (c3 + bcol - x) + 20, tph = 8 + 30 + NROWS * rowh + 8;
    panel(gr, RectF(tpx, tpy, tpw, tph));
    /* headers like section(): condensed, spaced, ivory (dim when that column is off); a 30 px red segment, then a hairline */
    draw_label(gr, T(S_COL_GAME), c1, y, 168, 22, *g_uf.sec, col, C_TEXT, StringAlignmentNear, 3.0f);
    draw_label(gr, T(S_COL_KB), c2, y, kcol, 22, *g_uf.sec, col, kb_on ? C_TEXT : C_DIM, StringAlignmentNear, 3.0f);
    draw_label(gr, T(S_COL_PAD), c3, y, bcol, 22, *g_uf.sec, col, pad_on ? C_TEXT : C_DIM, StringAlignmentNear, 3.0f);
    { SolidBrush hair(C_LINE), red(C_RED);
      const struct { float x, w; bool on; } cols_[3] = { { c1, 168, true }, { c2, kcol, kb_on }, { c3, bcol, pad_on } };
      for (const auto& c : cols_) { gr.FillRectangle(&hair, c.x, y + 25, c.w, 1.f); if (c.on) gr.FillRectangle(&red, c.x, y + 24, 30.f, 2.f); } }
    y += 30;
    /* a box: the glyph, the name, and the cross when it holds something */
    auto slot_box = [&](RectF r, int id, int clear_id, bool active, bool empty, auto glyph, const std::wstring& name,
                        const std::wstring& prompt) {
        field(gr, r, g.hover == id, active, true);
        if (active) {
            text(gr, prompt, r.X + 6, r.Y, fsm, C_RED_HI, StringAlignmentNear, r.Width - 8, r.Height);
        } else if (!empty) {
            glyph(r.X + 3, r.Y + 1, 24.0f);
            {   /* the name shrinks (to 80%) rather than lose its end */
                const float avail = r.Width - 30 - 13;
                RectF m; gr.MeasureString(name.c_str(), -1, &fsm, PointF(0, 0), &m);
                std::unique_ptr<Font> fit;
                if (m.Width > avail && m.Width > 0)
                    fit = std::make_unique<Font>(&family_of(fsm), fsm.GetSize() * std::max(0.8f, avail / m.Width), fsm.GetStyle(), fsm.GetUnit());
                text(gr, name, r.X + 30, r.Y, fit ? *fit : fsm, C_TEXT, StringAlignmentNear, avail + 2, r.Height);
            }
            const float cx = r.X + r.Width - 9, cy = r.Y + r.Height / 2;
            Pen xp(g.hover == clear_id ? C_RED_HI : C_DIM, 1.5f);
            gr.DrawLine(&xp, cx - 3.5f, cy - 3.5f, cx + 3.5f, cy + 3.5f);
            gr.DrawLine(&xp, cx - 3.5f, cy + 3.5f, cx + 3.5f, cy - 3.5f);
        } else {
            text(gr, L"+", r.X, r.Y, body, C_DIM, StringAlignmentCenter, r.Width, r.Height);
        }
        hit(r.X, r.Y, r.Width - (empty ? 0 : 18), r.Height, id);
        if (!empty && !active) hit(r.X + r.Width - 18, r.Y, 18, r.Height, clear_id);
    };
    for (int i = 0; i < NROWS; i++) {
        int a = k_rows[i];
        float ry = y + i * rowh;
        btn_glyph(gr, 0, k_pad_default_btn[a], c1, ry + 1, 26.0f);
        text(gr, action_name(a), c1 + 38, ry, body, C_TEXT, StringAlignmentNear, c2 - c1 - 44, 28);
        for (int k = 0; k < PAD_KEY_SLOTS; k++) {
            const int vk = g.s.key[a][k], n = a * PAD_KEY_SLOTS + k;
            slot_box(RectF(c2 + k * (kw + kgap), ry + 1, kw, 26), ID_KEY + n, ID_KEY_CLEAR + n,
                     g.cap == CAP_KEY && g.cap_action == a && g.cap_slot == k, vk <= 0,
                     [&](float gx, float gy, float sz) { key_glyph(gr, vk, gx, gy, sz); }, key_name(vk), T(S_PRESS_KEY));
        }
        for (int k = 0; k < PAD_BTN_SLOTS; k++) {
            const int pb = g.s.btn[a][k], n = a * PAD_BTN_SLOTS + k;
            slot_box(RectF(c3 + k * (bw + bgap), ry + 1, bw, 26), ID_BTN + n, ID_BTN_CLEAR + n,
                     g.cap == CAP_BTN && g.cap_action == a && g.cap_slot == k, pb < 0,
                     [&](float gx, float gy, float sz) { btn_glyph(gr, icon_layout(), shown_button(pb), gx, gy, sz); },
                     pb_name(icon_layout(), shown_button(pb)), T(S_PRESS_BTN));
        }
        { SolidBrush sep(Color(22, 225, 214, 200)); gr.FillRectangle(&sep, c1, ry + rowh - 1, c3 + bcol - c1, 1.f); }
    }
    float by = y + NROWS * rowh + 20;
    button(gr, RectF(x, by, 160, 32), T(S_RESTORE), ID_RESTORE, body);
    if (g.hk_error.empty()) text(gr, T(S_CONTROLS_FOOT), x + 175, by, fsm, C_DIM, StringAlignmentNear, W - 280.0f - (x + 175), 32);
    else text(gr, g.hk_error, x + 175, by, fsm, C_RED_HI, StringAlignmentNear, W - 280.0f - (x + 175), 32);   /* a refused key */
    /* Vibration strength: applied at once (PAD_RUMBLE_SCALE); letting go of the slider gives a short test
     * pulse. A compact panel to the right of the table, the slider upright (drag and wheel as before). */
    {
        const float px = tpx + tpw + 10, pw = x + (W - SIDE - 64.0f) - px, py = tpy;
        panel(gr, RectF(px, py, pw, tph));
        draw_label(gr, sx(cv_launcher_stats::VIBRATION), px + 14, py + 12, pw - 28, 22, *g_uf.sec, col, C_TEXT, StringAlignmentNear, 3.0f);
        { SolidBrush hair(C_LINE), red(C_RED); gr.FillRectangle(&hair, px + 14, py + 37, pw - 28, 1.f); gr.FillRectangle(&red, px + 14, py + 36, 30.f, 2.f); }
        g_rumble_rect = RectF(px + pw / 2 - 18, py + 52, 36, 170);
        rumble_vslider(gr, g_rumble_rect, g.s.rumble);
        hit(px + 6, py + 46, pw - 12, 182, ID_RUMBLE);
        text(gr, std::to_wstring(g.s.rumble) + L"%", px + 8, py + 228, body, C_TEXT, StringAlignmentCenter, pw - 16, 26);
    }
    {
        StringFormat asf; asf.SetLineAlignment(StringAlignmentNear);
        if (g_lang == LANG_AR) asf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
        SolidBrush aink(C_DIM);
        gr.DrawString(cv_axis_hints[g_lang], -1, &fsm, RectF(x, by + 46, W - SIDE - 64.0f, 52), &asf, &aink);
    }
    g_page_end = std::max(g_page_end, by + 100);
}

/* Resolve the port independently of how a shortcut/editor launched it.
 * The same root is used for the runtime's existing relative shader_cache. */
fs::path port_directory()
{
    static const fs::path dir=[] {
        wchar_t executable[32768];
        const DWORD n=GetModuleFileNameW(nullptr,executable,32768);
        return cv_launcher_cache::port_directory(fs::path(std::wstring(executable,n)));
    }();
    return dir;
}
fs::path cache_dir(){return port_directory()/L"shader_cache";}
// Cache files are enumerated only when the user explicitly clears them.
// Merely opening/painting Advanced must never scan the shader directory.
int cache_clear(){return cv_launcher_cache::clear(cache_dir());}

std::wstring lang_choice_name()
{
    if (g_lang_pick >= 0) return k_lang_name[g_lang_pick];
    return std::wstring(T(S_LANG_SYSTEM)) + L" (" + k_lang_name[g_lang] + L")";
}

/* ---------------------------------------------------------------- Log tab (live run-log.txt viewer) */
struct LogViewerState {
    uint64_t last_size = ~0ull;
    uint64_t skip_bytes = 0;
    ULONGLONG last_poll_ms = 0;
    ULONGLONG copied_until_ms = 0;
    int scroll = 0;
    int max_scroll = 0;
    bool follow_bottom = true;
    bool dragging = false;
    float track_y = 0.f, track_h = 1.f, thumb_h = 28.f;
    std::vector<std::wstring> lines;
    std::wstring raw_text;
};
static LogViewerState g_logv;
static void log_viewer_drag_to(float my) {
    if (g_logv.max_scroll <= 0) return;
    const float span = std::max(1.f, g_logv.track_h - g_logv.thumb_h);
    const float t = std::clamp((my - g_logv.track_y - g_logv.thumb_h * 0.5f) / span, 0.f, 1.f);
    g_logv.scroll = std::clamp(int(std::lround(t * g_logv.max_scroll)), 0, g_logv.max_scroll);
    g_logv.follow_bottom = (g_logv.scroll >= g_logv.max_scroll);
}

static fs::path run_log_path() {
    wchar_t mod[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, mod, MAX_PATH);
    return fs::path(mod).parent_path() / L"run-log.txt";
}
static void log_viewer_refresh(bool force = false) {
    const ULONGLONG now = GetTickCount64();
    if (!force && now - g_logv.last_poll_ms < 450) return;
    g_logv.last_poll_ms = now;
    std::error_code ec;
    const fs::path p = run_log_path();
    const uint64_t sz = fs::exists(p, ec) ? fs::file_size(p, ec) : 0;
    if (sz < g_logv.skip_bytes) g_logv.skip_bytes = 0; /* file was truncated on new launch */
    if (!force && sz == g_logv.last_size) return;
    g_logv.last_size = sz;
    g_logv.lines.clear();
    g_logv.raw_text.clear();
    if (sz <= g_logv.skip_bytes) return;
    FILE* f = _wfopen(p.c_str(), L"rb");
    if (!f) return;
    constexpr uint64_t MAX_TAIL = 48 * 1024;
    uint64_t start = g_logv.skip_bytes;
    if (sz - start > MAX_TAIL) start = sz - MAX_TAIL;
    _fseeki64(f, (long long)start, SEEK_SET);
    std::string buf(size_t(sz - start), '\0');
    size_t got = std::fread(buf.data(), 1, buf.size(), f);
    std::fclose(f);
    buf.resize(got);
    if (start > g_logv.skip_bytes) {
        size_t nl = buf.find('\n');
        if (nl != std::string::npos) buf.erase(0, nl + 1);
    }
    /* Convert UTF-8/ACP to UTF-16 and split lines */
    int wlen = MultiByteToWideChar(CP_UTF8, 0, buf.data(), int(buf.size()), nullptr, 0);
    if (wlen > 0) {
        g_logv.raw_text.resize(size_t(wlen));
        MultiByteToWideChar(CP_UTF8, 0, buf.data(), int(buf.size()), g_logv.raw_text.data(), wlen);
    }
    std::wstring cur;
    for (wchar_t ch : g_logv.raw_text) {
        if (ch == L'\r') continue;
        if (ch == L'\n') {
            g_logv.lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) g_logv.lines.push_back(cur);
}
static const wchar_t* log_ui_text(int lang, int idx) {
    /* 0=subtitle, 1=copy, 2=copied, 3=clear, 4=open, 5=empty, 6=lines */
    static const wchar_t* const k[LANG_COUNT][7] = {
        { L"Sa\u00edda da sess\u00e3o atual (run-log.txt) atualizada em tempo real enquanto esta aba est\u00e1 aberta.", L"Copiar", L"Copiado!", L"Limpar", L"Abrir run-log.txt", L"Nenhuma linha no log ainda. Inicie o jogo para visualizar a sa\u00edda em tempo real.", L"linhas" },
        { L"Current session output (run-log.txt), updated live while this tab is open.", L"Copy", L"Copied!", L"Clear", L"Open run-log.txt", L"No log lines yet. Start the game to view live output.", L"lines" },
        { L"Salida de la sesi\u00f3n actual (run-log.txt), actualizada en tiempo real mientras esta pesta\u00f1a est\u00e1 abierta.", L"Copiar", L"\u00a1Copiado!", L"Limpiar", L"Abrir run-log.txt", L"A\u00fan no hay l\u00edneas de registro. Inicia el juego para ver la salida en vivo.", L"l\u00edneas" },
        { L"\u73fe\u5728\u306e\u30bb\u30c3\u30b7\u30e7\u30f3\u51fa\u529b (run-log.txt)\u3002\u3053\u306e\u30bf\u30d6\u3092\u958b\u3044\u3066\u3044\u308b\u9593\u30ea\u30a2\u30eb\u30bf\u30a4\u30e0\u66f4\u65b0\u3055\u308c\u307e\u3059\u3002", L"\u30b3\u30d4\u30fc", L"\u30b3\u30d4\u30fc\u6e08\u307f", L"\u30af\u30ea\u30a2", L"run-log.txt \u3092\u958b\u304f", L"\u30ed\u30b0\u306f\u307e\u3060\u3042\u308a\u307e\u305b\u3093\u3002\u30b2\u30fc\u30e0\u3092\u8d77\u52d5\u3059\u308b\u3068\u8868\u793a\u3055\u308c\u307e\u3059\u3002", L"\u884c" },
        { L"Sortie de la session en cours (run-log.txt), mise \u00e0 jour en direct tant que cet onglet est ouvert.", L"Copier", L"Copi\u00e9 !", L"Effacer", L"Ouvrir run-log.txt", L"Aucune ligne de journal pour le moment. Lancez le jeu pour voir la sortie en direct.", L"lignes" },
        { L"Ausgabe der aktuellen Sitzung (run-log.txt), wird live aktualisiert, solange dieser Tab ge\u00f6ffnet ist.", L"Kopieren", L"Kopiert!", L"Leeren", L"run-log.txt \u00f6ffnen", L"Noch keine Log-Zeilen. Starte das Spiel f\u00fcr die Live-Ausgabe.", L"Zeilen" },
        { L"Output della sessione corrente (run-log.txt), aggiornato in tempo reale mentre questa scheda \u00e8 aperta.", L"Copia", L"Copiato!", L"Pulisci", L"Apri run-log.txt", L"Nessuna riga di log al momento. Avvia il gioco per vedere l'output live.", L"righe" },
        { L"Dane wyj\u015bciowe bie\u017c\u0105cej sesji (run-log.txt), aktualizowane na \u017cywo przy otwartej zak\u0142adce.", L"Kopiuj", L"Skopiowano!", L"Wyczy\u015b\u0107", L"Otw\u00f3rz run-log.txt", L"Brak wpis\u00f3w w logu. Uruchom gr\u0119, aby zobaczy\u0107 wyj\u015bcie na \u017cywo.", L"wierszy" },
        { L"Ge\u00e7erli oturum \u00e7\u0131kt\u0131s\u0131 (run-log.txt), bu sekme a\u00e7\u0131kken canl\u0131 g\u00fcncellenir.", L"Kopyala", L"Kopyaland\u0131!", L"Temizle", L"run-log.txt a\u00e7", L"Hen\u00fcz g\u00fcnl\u00fck sat\u0131r\u0131 yok. Canl\u0131 \u00e7\u0131kt\u0131 i\u00e7in oyunu ba\u015flat\u0131n.", L"sat\u0131r" },
        { L"\u0645\u062e\u0631\u062c\u0627\u062a \u0627\u0644\u062c\u0644\u0633\u0629 \u0627\u0644\u062d\u0627\u0644\u064a\u0629 (run-log.txt)\u060c \u062a\u062a\u062d\u062f\u062b \u0645\u0628\u0627\u0634\u0631\u0629 \u0623\u062b\u0646\u0627\u0621 \u0641\u062a\u062d \u0647\u0630\u0627 \u0627\u0644\u062a\u0628\u0648\u064a\u0628.", L"\u0646\u0633\u062e", L"\u062a\u0645 \u0627\u0644\u0646\u0633\u062e!", L"\u0645\u0633\u062d", L"\u0641\u062a\u062d run-log.txt", L"\u0644\u0627 \u062a\u0648\u062c\u062f \u0633\u0637\u0648\u0631 \u0633\u062c\u0644 \u0628\u0639\u062f.", L"\u0633\u0637\u0631" },
        { L"\u5f53\u524d\u4f1a\u8bdd\u8f93\u51fa (run-log.txt)\uff0c\u6253\u5f00\u6b64\u6807\u7b7e\u9875\u65f6\u5b9e\u65f6\u66f4\u65b0\u3002", L"\u590d\u5236", L"\u5df2\u590d\u5236\uff01", L"\u6e05\u7a7a", L"\u6253\u5f00 run-log.txt", L"\u6682\u65e0\u65e5\u5fd7\u3002\u542f\u52a8\u6e38\u620f\u5373\u53ef\u5b9e\u65f6\u67e5\u770b\u8f93\u51fa\u3002", L"\u884c" },
        { L"\ud604\uc7ac \uc138\uc158 \ucd9c\ub825 (run-log.txt) \u2014 \uc774 \ud0ed\uc774 \uc5f4\ub824 \uc788\ub294 \ub3d9\uc548 \uc2e4\uc2dc\uac04 \uac31\uc2e0\ub429\ub2c8\ub2e4.", L"\ubcf5\uc0ac", L"\ubcf5\uc0ac\ub428!", L"\uc9c0\uc6b0\uae30", L"run-log.txt \uc5f4\uae30", L"\uc544\uc9c1 \ub85c\uadf8\uac00 \uc5c6\uc2b5\ub2c8\ub2e4. \uac8c\uc784\uc744 \uc2dc\uc791\ud558\uba74 \uc2e4\uc2dc\uac04 \ucd9c\ub825\uc774 \ud45c\uc2dc\ub429\ub2c8\ub2e4.", L"\uc904" },
        { L"\u0412\u044b\u0432\u043e\u0434 \u0442\u0435\u043a\u0443\u0449\u0435\u0439 \u0441\u0435\u0441\u0441\u0438\u0438 (run-log.txt), \u043e\u0431\u043d\u043e\u0432\u043b\u044f\u0435\u0442\u0441\u044f \u0432 \u0440\u0435\u0430\u043b\u044c\u043d\u043e\u043c \u0432\u0440\u0435\u043c\u0435\u043d\u0438, \u043f\u043e\u043a\u0430 \u043e\u0442\u043a\u0440\u044b\u0442\u0430 \u044d\u0442\u0430 \u0432\u043a\u043b\u0430\u0434\u043a\u0430.", L"\u041a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u0442\u044c", L"\u0421\u043a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u043d\u043e!", L"\u041e\u0447\u0438\u0441\u0442\u0438\u0442\u044c", L"\u041e\u0442\u043a\u0440\u044b\u0442\u044c run-log.txt", L"\u0417\u0430\u043f\u0438\u0441\u0435\u0439 \u043f\u043e\u043a\u0430 \u043d\u0435\u0442. \u0417\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u0435 \u0438\u0433\u0440\u0443 \u0434\u043b\u044f \u043f\u0440\u043e\u0441\u043c\u043e\u0442\u0440\u0430 \u0432\u044b\u0432\u043e\u0434\u0430.", L"\u0441\u0442\u0440\u043e\u043a" }
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN][idx];
}
static const wchar_t* log_folder_label(int lang) {
    static const wchar_t* const k[LANG_COUNT] = {
        L"Abrir pasta", L"Open folder", L"Abrir carpeta", L"\u30d5\u30a9\u30eb\u30c0\u3092\u958b\u304f",
        L"Ouvrir le dossier", L"Ordner \u00f6ffnen", L"Apri cartella", L"Otw\u00f3rz folder",
        L"Klas\u00f6r\u00fc a\u00e7", L"\u0641\u062a\u062d \u0627\u0644\u0645\u062c\u0644\u062f",
        L"\u6253\u5f00\u6587\u4ef6\u5939", L"\ud3f4\ub354 \uc5f4\uae30", L"\u041e\u0442\u043a\u0440\u044b\u0442\u044c \u043f\u0430\u043f\u043a\u0443"
    };
    return k[lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN];
}
void draw_log(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    log_viewer_refresh(false);
    const float x = SIDE + 32.0f, w = W - SIDE - 64.0f;
    float y = 34.f;
    section(gr, log_nav_label(g_lang), x, y, w, head);
    text(gr, log_ui_text(g_lang, 0), x, y + 32, fsm, C_DIM, StringAlignmentNear, w, 20);
    y += 62.f;
    const bool just_copied = GetTickCount64() < g_logv.copied_until_ms;
    button(gr, RectF(x, y, 102, 30), log_ui_text(g_lang, just_copied ? 2 : 1), ID_LOGTAB_COPY, fsm, false, !g_logv.raw_text.empty());
    button(gr, RectF(x + 110, y, 96, 30), log_ui_text(g_lang, 3), ID_LOGTAB_CLEAR, fsm, false, !g_logv.lines.empty());
    button(gr, RectF(x + 214, y, 162, 30), log_ui_text(g_lang, 4), ID_LOGTAB_OPEN, fsm, false, true);
    button(gr, RectF(x + 384, y, 134, 30), log_folder_label(g_lang), ID_LOGTAB_FOLDER, fsm, false, true);
    std::wstring cnt = std::to_wstring(g_logv.lines.size()) + L" " + log_ui_text(g_lang, 6);
    text(gr, cnt, x + 530, y, fsm, C_DIM, StringAlignmentNear, w - 530, 30);
    y += 42.f;
    const float line_h = 18.f;
    const float box_h = std::max(320.f, PAGE_BOTTOM - y - 16.f);
    const RectF box(x, y, w, box_h);
    {
        /* Solid dark backdrop for crisp ClearType monospace text */
        SolidBrush bg(Color(255, 14, 12, 13));
        Pen bd(C_FIELD_BD, 1.f);
        gr.FillRectangle(&bg, box);
        gr.DrawRectangle(&bd, box);
    }
    const int vis_rows = std::max(1, int((box_h - 20.f) / line_h));
    const int total = int(g_logv.lines.size());
    g_logv.max_scroll = std::max(0, total - vis_rows);
    if (g_logv.follow_bottom) g_logv.scroll = g_logv.max_scroll;
    g_logv.scroll = std::clamp(g_logv.scroll, 0, g_logv.max_scroll);
    const float sb_w = 10.f;
    const float text_w = w - 28.f - (g_logv.max_scroll > 0 ? sb_w + 8.f : 0.f);
    if (g_logv.lines.empty()) {
        text(gr, log_ui_text(g_lang, 5), x + 16, y + 16, body, C_DIM, StringAlignmentNear, w - 32, 30);
    } else {
        GraphicsState saved = gr.Save();
        gr.SetClip(RectF(x + 8.f, y + 8.f, text_w + 8.f, box_h - 16.f), CombineModeIntersect);
        gr.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        Font mono(L"Consolas", 12.5f, FontStyleRegular, UnitPixel);
        StringFormat sf(StringFormat::GenericTypographic());
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        sf.SetTrimming(StringTrimmingEllipsisCharacter);
        const int end_i = std::min(total, g_logv.scroll + vis_rows + 1);
        for (int i = g_logv.scroll; i < end_i; ++i) {
            const float ly = y + 10.f + float(i - g_logv.scroll) * line_h;
            const auto& ln = g_logv.lines[size_t(i)];
            Color col(255, 214, 208, 202);
            if (ln.find(L"ERROR") != std::wstring::npos || ln.find(L"FAIL") != std::wstring::npos || ln.find(L"REJECT") != std::wstring::npos || ln.find(L"HANG") != std::wstring::npos)
                col = Color(255, 245, 110, 110);
            else if (ln.find(L"=== SESSAO") != std::wstring::npos || ln.find(L"[FRAME-PACING]") != std::wstring::npos || ln.find(L"[BENCH]") != std::wstring::npos || ln.find(L"[SPU-") != std::wstring::npos)
                col = Color(255, 130, 220, 155);
            SolidBrush br(col);
            gr.DrawString(ln.c_str(), -1, &mono, RectF(x + 12.f, ly, text_w, line_h), &sf, &br);
        }
        gr.Restore(saved);
    }
    /* Internal scrollbar inside the log box (clickable + draggable) */
    if (g_logv.max_scroll > 0) {
        const float tx = x + w - sb_w - 6.f, ty = y + 8.f, th = box_h - 16.f;
        SolidBrush track(Color(255, 28, 23, 24));
        gr.FillRectangle(&track, tx, ty, sb_w, th);
        const float thumb_h = std::max(28.f, th * float(vis_rows) / float(total));
        const float thumb_y = ty + (th - thumb_h) * (float(g_logv.scroll) / float(g_logv.max_scroll));
        SolidBrush thumb((g_logv.dragging || g.hover == ID_LOGTAB_SCROLL) ? C_RED_HI : (g_logv.follow_bottom ? C_RED : Color(255, 110, 96, 94)));
        gr.FillRectangle(&thumb, tx + 1.f, thumb_y, sb_w - 2.f, thumb_h);
        g_logv.track_y = ty; g_logv.track_h = th; g_logv.thumb_h = thumb_h;
        hit(tx - 4.f, ty, sb_w + 8.f, th, ID_LOGTAB_SCROLL);
    }
    g_page_end = PAGE_BOTTOM;
}

void draw_avancado(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    float x = SIDE + 32.0f, y = 34;
    const float w = W - SIDE - 64.0f;
    section(gr, T(S_ADV_LAUNCHER), x, y, w, head);
    text(gr, T(S_ADV_HINT), x, y + 32, fsm, C_DIM, StringAlignmentNear, w, 20);
    y += 60;
    /* Updates from the GitHub releases (cv_updater.h) */
    option_card(gr, x, y, w, 56, g.s.check_updates, ID_UPD_TOGGLE, ux(upd_text::OPTION), ux(upd_text::OPTION_DESC), body, fsm);
    y += 62;
    {
        const bool busy = g_upd.step != UPD_NONE;
        panel(gr, RectF(x, y, w, 52));
        button(gr, RectF(x + 14, y + 10, 230, 32), ux(upd_text::CHECK_NOW), ID_UPD_CHECK, body, false, !g.running && !busy);
        const std::wstring st = g_upd.step == UPD_CHECKING && g_upd.manual ? ux(upd_text::CHECKING) : g_upd.status;
        text(gr, st, x + 262, y + 10, body, C_DIM, StringAlignmentNear, w - 276, 32);
    }
    y += 64;
    /* "Playing ..." on Discord (cv_discord.cpp) */
    option_card(gr, x, y, w, 56, g.s.discord, ID_DISCORD, cv_discord_text::texts[g_lang][cv_discord_text::OPTION],
                cv_discord_text::texts[g_lang][cv_discord_text::OPTION_DESC], body, fsm);
    y += 62;
    /* The background's drifting letters (launcher only) */
    option_card(gr, x, y, w, 56, g.s.anim_bg, ID_ANIM_BG, sx(cv_launcher_stats::ANIM_BG), sx(cv_launcher_stats::ANIM_BG_DESC), body, fsm);
    y += 62;
    {   /* Custom mouse cursor (launcher + game window only, never Windows) */
        panel(gr, RectF(x, y, w, 76));
        text(gr, cv_custom_cursor::title(g_lang), x + 14, y + 10, body, C_LABEL, StringAlignmentNear, 226, 32);
        dropdown(gr, RectF(x + 250, y + 10, 270, 32), cv_custom_cursor::option_name(g_lang, g.s.custom_cursor), ID_DD_CURSOR, body);
        text(gr, cv_custom_cursor::desc(g_lang), x + 14, y + 48, fsm, C_DIM, StringAlignmentNear, w - 28, 20);
        y += 88;
    }
    draw_enhancement(gr,x,y,w,E_HIDE,body,fsm);
    section(gr, T(S_ADV_FILES), x, y, w, head);
    y += 40;
    {   /* the shader cache: two buttons, its state, its folder and what it does */
        panel(gr, RectF(x, y, w, 124));
        button(gr, RectF(x + 14, y + 12, 290, 32), T(S_CLEAR_CACHE), ID_CACHE_CLEAR, body, false, !g.running);
        button(gr, RectF(x + 316, y + 12, 170, 32), T(S_OPEN_FOLDER), ID_CACHE_OPEN, body);
        std::wstring st = g.cache_msg;
        if (g.running) st = T(S_CACHE_RUNNING);
        else if (st.empty()) st = L"shader_cache"; // stable folder name, no automatic count
        text(gr, st, x + 14, y + 52, body, g.running ? C_RED_HI : C_TEXT, StringAlignmentNear, w - 28, 24);
        text(gr, cache_dir().wstring(), x + 14, y + 76, fsm, C_DIM, StringAlignmentNear, w - 28, 20);
        text(gr, T(S_CACHE_HINT), x + 14, y + 96, fsm, C_DIM, StringAlignmentNear, w - 28, 22);
    }
    y += 140;
    g_page_end = std::max(g_page_end, y + 16);
}

void draw_overlay(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    float x = SIDE + 32.0f, y = 34;
    const float w = W - SIDE - 64.0f;
    /* The performance overlay: a switch, then what it shows */
    section(gr, T(S_OV_TITLE), x, y, w, head);
    y += 40;
    {
        const bool on = g.s.overlay, hot = g.hover == ID_OVERLAY;
        RectF card(x, y, w, 56);
        panel(gr, card, on, hot);
        RectF sw(x + w - 56, y + 17, 40, 22);
        GraphicsPath* sp = round_rect(sw, 11);
        SolidBrush sb(on ? C_RED : Color(255, 60, 52, 52)); gr.FillPath(&sb, sp); delete sp;
        SolidBrush knob(C_TEXT);
        gr.FillEllipse(&knob, on ? sw.X + sw.Width - 19 : sw.X + 3, sw.Y + 3, 16.0f, 16.0f);
        text(gr, T(S_OV_SHOW), x + 14, y + 6, body, C_TEXT, StringAlignmentNear, w - 90, 22);
        text(gr, T(S_OV_DESC), x + 14, y + 29, fsm, C_DIM, StringAlignmentNear, w - 90, 20);
        hit(x, y, w, 56, ID_OVERLAY);
    }
    y += 68;
    /* what it shows (one box per item, dimmed while the overlay is off), where it sits and how, in one panel */
    panel(gr, RectF(x, y, w, 152));
    StringFormat sf(StringFormat::GenericTypographic());
    float cx = x + 16;
    for (int i = 0; i < NOVERLAY; i++) {
        if (!k_overlay_items[i].name) continue;   /* ms: shown with FPS */
        const std::wstring name = overlay_item_label(i);
        const bool ticked = (g.s.overlay_items >> i) & 1, hot = g.hover == ID_OVERLAY_ITEM + i;
        const bool live = g.s.overlay;
        const Color ink = !live ? C_DIM : C_TEXT;
        const float ty = y + 10;
        RectF box(floorf(cx), floorf(ty + 6), 18, 18);
        if (ticked) {   /* on: red, ivory check; off: a hairline square */
            SolidBrush bb(live ? C_RED : Color(110, 214, 8, 46)); gr.FillRectangle(&bb, box);
            Pen tick(live ? C_TEXT : C_DIM, 2); tick.SetLineJoin(LineJoinRound); tick.SetStartCap(LineCapRound); tick.SetEndCap(LineCapRound);
            PointF pts[3] = { PointF(box.X + 4.f, box.Y + 9.5f), PointF(box.X + 7.5f, box.Y + 13.f), PointF(box.X + 14.f, box.Y + 5.5f) };
            gr.DrawLines(&tick, pts, 3);
        } else {
            SolidBrush bb(Color(56, 0, 0, 0)); gr.FillRectangle(&bb, box);
            Pen bp(hot && live ? C_TEXT : Color(120, 225, 214, 200), 1); gr.DrawRectangle(&bp, box.X + .5f, box.Y + .5f, box.Width - 1, box.Height - 1);
        }
        RectF m; gr.MeasureString(name.c_str(), -1, &body, PointF(0, 0), &sf, &m);
        text(gr, name, cx + 26, ty, body, ink, StringAlignmentNear, m.Width + 8, 30);
        hit(cx, ty, 26 + m.Width + 8, 30, ID_OVERLAY_ITEM + i);
        cx += 26 + m.Width + 16;
    }
    y += 52;
    /* position, size and background (column layout is always used) */
    {
        const float col = (w - 28 - 24) / 2;
        const design::Id sizes[] = { design::OV_SMALL, design::OV_MEDIUM, design::OV_LARGE };
        const std::wstring names[] = { T(S_OV_POSITION), lx(design::OV_SIZE), lx(design::OV_BG) };
        const std::wstring values[] = { T(S_SRT_TL + g.s.overlay_corner),
                                        lx(sizes[g.s.overlay_size]), lx(g.s.overlay_text_only ? design::OV_BG_TEXT : design::OV_BG_BOX) };
        const int ids[] = { ID_DD_OV_CORNER, ID_DD_OV_SIZE, ID_DD_OV_BG };
        float label_width[2]={};
        for(int i=0;i<3;i++){
            RectF measured;gr.MeasureString(names[i].c_str(),-1,&body,PointF(0,0),&sf,&measured);
            label_width[i%2]=std::max(label_width[i%2],std::min(measured.Width+14,col*0.55f));
        }
        for (int i = 0; i < 3; i++) {
            const float cx0 = x + 14 + (i % 2) * (col + 24), ry = y + (i / 2) * 46;
            const float lw=label_width[i%2];
            text(gr, names[i], cx0, ry, body, C_LABEL, StringAlignmentNear, lw, 34);
            dropdown(gr, RectF(cx0 + lw, ry, col - lw, 34), values[i], ids[i], body);
        }
    }
    g_page_end = std::max(g_page_end, y + 120);
}

/* A switch card whose description wraps (the options' texts run to two
 * lines): the patch cards' look. */
void option_card(Graphics& gr, float x, float y, float w, float h, bool on, int id,
                 const std::wstring& title, const std::wstring& desc, const Font& body, const Font& fsm)
{
    const bool hot = g.hover == id;
    RectF card(x, y, w, h);
    if (h < 40) {   /* a switch inside a panel of its own page: no panel of its own */
        SolidBrush nb(hot ? Color(26, 255, 255, 255) : Color(12, 255, 255, 255)); gr.FillRectangle(&nb, card);
        if (on) { SolidBrush bar(C_RED); gr.FillRectangle(&bar, card.X, card.Y, 2.f, card.Height); }
    } else panel(gr, card, on, hot);
    RectF sw(x + w - 56, y + (h - 22) / 2, 40, 22);
    GraphicsPath* sp = round_rect(sw, 11);
    SolidBrush sb(on ? C_RED : Color(255, 60, 52, 52)); gr.FillPath(&sb, sp); delete sp;
    SolidBrush knob(C_TEXT);
    gr.FillEllipse(&knob, on ? sw.X + sw.Width - 19 : sw.X + 3, sw.Y + 3, 16.0f, 16.0f);
    if (desc.empty()) {
        text(gr, title, x + 14, y, body, C_TEXT, StringAlignmentNear, w - 90, h);
    } else {
        text(gr, title, x + 14, y + 5, body, C_TEXT, StringAlignmentNear, w - 90, 22);
        const std::wstring t = g_lang == LANG_AR ? L"\u202B" + desc + L"\u202C" : desc;
        StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
        sf.SetTrimming(StringTrimmingEllipsisWord);
        SolidBrush db(C_DIM);
        /* The description must fit the card whole: if its wrapped lines are taller than the room
         * under the title, the same face is drawn a little smaller (down to 11 px) instead of
         * being cut at the bottom. */
        const RectF room(x + 14, y + 27, w - 90, h - 29);
        const FontFamily& ff = family_of(fsm);
        float size = fsm.GetSize();
        for (; size > 11.f; size -= 0.5f) {
            Font f(&ff, size, fsm.GetStyle(), UnitPixel); RectF need;
            gr.MeasureString(t.c_str(), -1, &f, RectF(0, 0, room.Width, 10000.f), &sf, &need);
            if (need.Height <= room.Height + 1.f) break;
        }
        Font df(&ff, size, fsm.GetStyle(), UnitPixel);
        gr.DrawString(t.c_str(), -1, &df, room, &sf, &db);
    }
    hit(x, y, w, h, id);
}

#include "launcher_trophies.inc"

std::wstring srt_enemy_value(int n) {return n==0?T(S_AA_OFF):n==99?T(S_SRT_ALL):std::to_wstring(n);}
std::wstring srt_language_value() {return g.s.srt_language?k_lang_name[cv_srt_i18n::selection(g.s.srt_language,g_lang)]:T(S_SRT_FOLLOW);}
/* Where draw_srt last put its sliders and the panel preview, in page coordinates. */
RectF g_srt_slider[6];
int srt_slider_slot(int id) {   /* -1: not a slider of the SRT page */
    const int ids[]={ID_SRT_SCALE,ID_SRT_OPACITY,ID_SRT_INV_SCALE,ID_GHOST_OPACITY,ID_GHOST_PANEL_SCALE,ID_GHOST_PANEL_OPACITY};
    for(int i=0;i<int(std::size(ids));i++)if(ids[i]==id)return i;
    return -1;
}
RectF g_srt_preview_rect(SIDE + 32.f, 0.f, 440.f, 248.f);
RectF srt_slider_rect(int id) {
    if(is_audio_slider(id))return g_audio_slider[audio_slider_slot(id)];
    if(id==ID_RUMBLE)return g_rumble_rect;
    return g_srt_slider[srt_slider_slot(id)];
}
/* Draws the slider in r (the value goes in the last 54 pixels); a disabled
 * one is dimmed and takes no clicks. */
void srt_slider(Graphics& gr,int id,RectF r,int value,int minimum,int maximum,const Font& body,bool enabled) {
    const float val_w = is_audio_slider(id) ? 72.f : 56.f;
    if(is_audio_slider(id)){r.Width-=val_w;g_audio_slider[audio_slider_slot(id)]=r;}
    else if(id!=ID_RUMBLE){r.Width-=val_w;g_srt_slider[srt_slider_slot(id)]=r;}
    const float left=r.X+8,span=r.Width-16,cy=r.Y+16;
    const float thumb=left+span*cv_launcher_controls::slider_fraction(value,minimum,maximum);
    Pen track(C_FIELD_BD,5);track.SetStartCap(LineCapRound);track.SetEndCap(LineCapRound);
    gr.DrawLine(&track,left,cy,left+span,cy);
    Pen progress(enabled?C_RED:C_FIELD_BD,5);progress.SetStartCap(LineCapRound);progress.SetEndCap(LineCapRound);
    if(thumb>left)gr.DrawLine(&progress,left,cy,thumb,cy);
    if(enabled&&(g.srt_drag==id||g.hover==id)) {SolidBrush glow(Color(45,230,50,50));gr.FillEllipse(&glow,thumb-11,cy-11,22.f,22.f);}
    SolidBrush fill(enabled?C_TEXT:C_DIM);Pen border(enabled?C_RED:C_FIELD_BD,2);
    gr.FillEllipse(&fill,thumb-7,cy-7,14.f,14.f);gr.DrawEllipse(&border,thumb-7,cy-7,14.f,14.f);
    text(gr,std::to_wstring(value)+L"%",r.X+r.Width+4,r.Y,body,enabled?C_TEXT:C_DIM,StringAlignmentFar,val_w-6,32);
    if(enabled)hit(r.X,r.Y,r.Width,r.Height,id);
}
const wchar_t* slt(cv_srt_layout_text::Id id){return cv_srt_layout_text::texts[g_lang][id];}
RectF srt_layout_preview(){return g_srt_preview_rect;}
float srt_main_logical_h(){
    const bool any_main=g.s.srt_parts[0]||g.s.srt_parts[1]||g.s.srt_parts[2]||g.s.srt_parts[3]||g.s.srt_parts[5]||g.s.srt_hits||g.s.srt_enemies>0;
    if(!any_main)return 0.f;
    int h=16+(g.s.srt_parts[0]?28:0)+(g.s.srt_parts[1]?104:0)+(g.s.srt_parts[2]?(g.s.srt_parts[5]?36:40):0)+(g.s.srt_parts[5]?40:0)+(g.s.srt_parts[3]?45:0)+(g.s.srt_hits?44:0);
    if(g.s.srt_enemies>0){
        const int ec=(g.s.srt_enemies==99)?5:g.s.srt_enemies;
        h+=28+ec*39+(g.s.srt_boss_bar==0?68:0);
    }
    h+=26;
    return float(h);
}
RectF srt_layout_panel(int which){
    const auto area=srt_layout_preview();
    if(which==2){
        const float full=cv_ghost_i18n::panel_height(g.s.ghost_key_toggle,g.s.ghost_key_mode,g.s.ghost_key_rerec,g.s.ghost_key_power,g.s.ghost_rows);
        const float size=cv_ghost_i18n::panel_scale(g.s.ghost_panel_scale,full);
        const float pw=std::min(area.Width,cv_ghost_i18n::PANEL_W*size*area.Width/1920.f);
        const float ph=std::min(area.Height,full*size*area.Height/1080.f);
        return RectF(area.X+cv_srt_layout::position(area.Width,pw,g.s.ghost_panel_x),
                     area.Y+cv_srt_layout::position(area.Height,ph,g.s.ghost_panel_y),pw,ph);
    }
    const bool split=g.s.srt_separate;
    const bool side=g.s.srt_parts[4]&&!split&&!g.s.srt_inventory_below;
    const float scale=(which?g.s.srt_inventory_scale:g.s.srt_scale)/100.f;
    const float main_h=srt_main_logical_h();
    const float pw=std::min(area.Width,(which||!side?340.f:640.f)*area.Width/1600.f*scale);
    const float base_h=which?380.f:(main_h>0.f?main_h:120.f);
    const float ph=std::min(area.Height,(base_h+(which?0.f:(g.s.srt_parts[4]&&!split&&g.s.srt_inventory_below?380.f:0.f)))*area.Height/900.f*scale);
    const int nx=which?g.s.srt_inv_x:g.s.srt_main_x,ny=which?g.s.srt_inv_y:g.s.srt_main_y;
    return RectF(area.X+cv_srt_layout::position(area.Width,pw,nx),area.Y+cv_srt_layout::position(area.Height,ph,ny),pw,ph);
}
void set_env(const char* k, const std::string& v);
static int g_ghost_pos_gen=0;
void move_srt_preview(int mouse_x,int mouse_y){
    const int which=g.srt_layout_drag;const auto area=srt_layout_preview(),panel=srt_layout_panel(which);
    int& x=(which==2)?g.s.ghost_panel_x:(which?g.s.srt_inv_x:g.s.srt_main_x);
    int& y=(which==2)?g.s.ghost_panel_y:(which?g.s.srt_inv_y:g.s.srt_main_y);
    x=cv_srt_layout::normalized(mouse_x-g.srt_grab_x-area.X,area.Width,panel.Width);
    y=cv_srt_layout::normalized(mouse_y+g.page_scroll[P_SRT]-g.srt_grab_y-area.Y,area.Height,panel.Height);
    if(which==2){
        set_env("CV_GHOST_POS_X",std::to_string(g.s.ghost_panel_x));
        set_env("CV_GHOST_POS_Y",std::to_string(g.s.ghost_panel_y));
        set_env("CV_GHOST_POS_GEN",std::to_string(++g_ghost_pos_gen));
    }
    g.srt_layout_dirty=true;InvalidateRect(g.hwnd,NULL,FALSE);
}
std::vector<int> quick_item_choices(){return {0,-1,55,8,9,131,10,5,33,4,32,6,7,3,2,34,142,1,11};}
std::wstring quick_item_label(int id){if(id==0)return quick_text::get(g_lang,quick_text::Auto);if(id<0)return quick_text::get(g_lang,quick_text::Empty);return cv_srt_i18n::item(id,cv_srt_i18n::Language(g_lang));}
void draw_hud_page(Graphics& gr,const Font& head,const Font& body,const Font& fsm){
 using namespace cv_enhanced_text;const float x=SIDE+32.f,w=W-SIDE-64.f,gap=20;
 section(gr,L"HUD",x,24,w,head);text(gr,get(g_lang,HUDPageHint),x,58,fsm,C_DIM,StringAlignmentNear,w,24);
 const float lw=430,rx=x+lw+gap,rw=w-lw-gap;
 static int s_hud_prev=0;   /* 0 combat HUD, 1 manual reload, 2 quick: the last option hovered */
 if(g.hover==ID_HUD_ENABLED)s_hud_prev=0;else if(g.hover==ID_HUD_RELOAD)s_hud_prev=1;else if(g.hover==ID_QUICK_ON)s_hud_prev=2;
 const std::wstring titles[3]={get(g_lang,CombatHUD),get(g_lang,ManualReload),quick_text::get(g_lang,quick_text::Title)};
 option_card(gr,x,90,lw,66,g.s.combat_hud,ID_HUD_ENABLED,titles[0],get(g_lang,HUDHelp),body,fsm);
 option_card(gr,x,164,lw,66,g.s.manual_reload,ID_HUD_RELOAD,titles[1],get(g_lang,ReloadHelp),body,fsm);
 option_card(gr,x,238,lw,66,g.s.quick.on,ID_QUICK_ON,titles[2],quick_text::get(g_lang,quick_text::Help),body,fsm);
 {Pen sel(C_RED,1.f);gr.DrawRectangle(&sel,x+0.5f,90.5f+74.f*s_hud_prev,lw-1.f,65.f);}   /* the card the preview shows */
 float ph=0;
 if(g_hud_prev){
  const float IMG_W=1100.f,IMG_H=730.f;
  const float ix=rx+16,iy=90+40,iw=rw-32,ih=iw*IMG_H/IMG_W;ph=40+ih+16;
  panel(gr,RectF(rx,90,rw,ph),false,false);
  text(gr,sx(cv_launcher_stats::HUD_PREVIEW),rx+16,90+12,fsm,C_TEXT,StringAlignmentNear,rw-32,20);
  text(gr,sx(cv_launcher_stats::HUD_PREVIEW_HINT),rx+16,90+12,fsm,C_DIM,StringAlignmentFar,rw-32,20);
  const InterpolationMode oldim=gr.GetInterpolationMode();
  gr.SetInterpolationMode(InterpolationModeHighQualityBicubic);
  gr.DrawImage(g_hud_prev,RectF(ix,iy,iw,ih));
  gr.SetInterpolationMode(oldim);
  static const float zr[3][4]={{908,578,165,134},{908,578,165,134},{642,482,267,178}};
  const float k=iw/IMG_W;
  const RectF r(ix+zr[s_hud_prev][0]*k,iy+zr[s_hud_prev][1]*k,zr[s_hud_prev][2]*k,zr[s_hud_prev][3]*k);
  {SolidBrush dim(Color(115,0,0,0));
   gr.FillRectangle(&dim,ix,iy,iw,r.Y-iy);
   gr.FillRectangle(&dim,ix,r.GetBottom(),iw,iy+ih-r.GetBottom());
   gr.FillRectangle(&dim,ix,r.Y,r.X-ix,r.Height);
   gr.FillRectangle(&dim,r.GetRight(),r.Y,ix+iw-r.GetRight(),r.Height);}
  {Pen ol(C_RED,2.f);gr.DrawRectangle(&ol,r.X,r.Y,r.Width,r.Height);}
  {RectF tw;StringFormat tf;tf.SetFormatFlags(StringFormatFlagsNoWrap);
   gr.MeasureString(titles[s_hud_prev].c_str(),-1,&fsm,PointF(0,0),&tf,&tw);
   /* The tag sits flush on the outline's outer edge (the 2 px pen reaches 1 px outside r):
    * as wide as the frame, or centred over it when the title is wider, kept inside the image. */
   const float ox=r.X-1.f,ow=r.Width+2.f,th=20;
   const float tg=std::max(tw.Width+16.f,ow);
   float tx=ox+(ow-tg)*.5f,ty=r.Y-1.f-th;
   if(ty<iy)ty=r.Y+1.f;
   tx=std::clamp(tx,ix,std::max(ix,ix+iw-tg));
   SolidBrush tb(C_RED);gr.FillRectangle(&tb,tx,ty,tg,th);
   text(gr,titles[s_hud_prev],tx,ty,fsm,Color(255,255,255,255),StringAlignmentCenter,tg,th);}
 }
 float y=std::max(238.f+66.f,90.f+ph)+20;
 auto capture=[&](float bx,float by,float width,int id,int clear,bool active,int value,bool pad){
  RectF r(bx,by,width-34,32);field(gr,r,g.hover==id,active);const bool has=pad?value>=0:value>0;
  if(has&&!active){if(pad)btn_glyph(gr,icon_layout(),shown_button(value),r.X+7,r.Y+4,24);else key_glyph(gr,value,r.X+7,r.Y+4,24);}
  const auto label=active?T(pad?S_PRESS_BTN:S_PRESS_KEY):has?(pad?pb_name(icon_layout(),shown_button(value)):key_name(value)):std::wstring(L"—");
  text(gr,label,r.X+(has&&!active?39:9),r.Y,body,active?C_RED_HI:C_TEXT,StringAlignmentNear,r.Width-47,r.Height);hit(r.X,r.Y,r.Width,r.Height,id);button(gr,RectF(bx+width-30,by,30,32),L"×",clear,body);
 };
 const float px=x+16.f,pw=w-32.f,pcw=(pw-gap)/2.f;
 const Color gold(255,196,168,118),line_c(255,68,54,42);
 auto hud_head=[&](const std::wstring& title,float yy,int reset_id=-1){
  std::wstring s=title;CharUpperBuffW(s.data(),(DWORD)s.size());
  RectF tb;gr.MeasureString(s.c_str(),-1,&fsm,PointF(0,0),&tb);
  const float ty=reset_id>=0?yy+3.f:yy;
  text(gr,s,px,ty,fsm,gold,StringAlignmentNear,pw-(reset_id>=0?176.f:0.f),20);
  Pen lp(line_c,1);
  const float lx=px+tb.Width+10.f,rx2=px+pw-(reset_id>=0?168.f:0.f);
  if(lx<rx2-8.f)gr.DrawLine(&lp,lx,ty+10.f,rx2,ty+10.f);
  if(reset_id>=0)button(gr,RectF(px+pw-158.f,yy,158.f,26.f),T(S_RESTORE),reset_id,fsm);
 };
 if(g.s.manual_reload){
  panel(gr,RectF(x,y,w,138.f),true);
  float iy=y+12.f;
  hud_head(get(g_lang,ReloadBindings),iy,ID_HUD_RELOAD_RESET);iy+=30.f;
  text(gr,get(g_lang,ReloadBindingsHint),px,iy,fsm,C_DIM,StringAlignmentNear,pw,22);iy+=26.f;
  draw_label(gr,T(S_COL_KB),px,iy,pcw,18,*g_uf.idx,fsm,C_DIM,StringAlignmentNear,1.5f);draw_label(gr,T(S_COL_PAD),px+pcw+gap,iy,pcw,18,*g_uf.idx,fsm,C_DIM,StringAlignmentNear,1.5f);iy+=20.f;
  capture(px,iy,pcw,ID_HUD_RELOAD_KEY,ID_HUD_RELOAD_KEY_CLEAR,g.cap==CAP_RELOAD_KEY,g.s.reload_key,false);
  capture(px+pcw+gap,iy,pcw,ID_HUD_RELOAD_BUTTON,ID_HUD_RELOAD_BUTTON_CLEAR,g.cap==CAP_RELOAD_BTN,g.s.reload_button,true);
  y+=150.f;
 }
 if(g.s.quick.on){
  /* Card 1: Quick Menu Controls (compact Action | Keyboard | Gamepad table + 4 keyboard direction keys) */
  panel(gr,RectF(x,y,w,310.f),true);
  float iy=y+12.f;
  hud_head(quick_text::get(g_lang,quick_text::Title),iy,ID_QUICK_RESET);iy+=30.f;
  const float act_w=200.f,col_w=(pw-act_w-24.f)/2.f,kx=px+act_w+10.f,gx=kx+col_w+14.f;
  draw_label(gr,T(S_COL_KB),kx,iy,col_w,18,*g_uf.idx,fsm,C_DIM,StringAlignmentNear,1.5f);
  draw_label(gr,T(S_COL_PAD),gx,iy,col_w,18,*g_uf.idx,fsm,C_DIM,StringAlignmentNear,1.5f);iy+=22.f;
  auto bind_row=[&](const std::wstring& lbl,int kid,int kcl,bool kact,int kval,int gid,int gcl,bool gact,int gval){
   text(gr,lbl,px,iy,body,C_TEXT,StringAlignmentNear,act_w,32);
   capture(kx,iy,col_w,kid,kcl,kact,kval,false);
   capture(gx,iy,col_w,gid,gcl,gact,gval,true);
   iy+=38.f;
  };
  bind_row(quick_text::get(g_lang,quick_text::Open),ID_QUICK_KEY,ID_QUICK_KEY_CLEAR,g.cap==CAP_QUICK_KEY,g.s.quick.key,ID_QUICK_BUTTON,ID_QUICK_BUTTON_CLEAR,g.cap==CAP_QUICK_BTN,g.s.quick.button);
  bind_row(quick_edit_text::get(g_lang,quick_edit_text::Edit),ID_QUICK_EDIT_KEY,ID_QUICK_EDIT_KEY_CLEAR,g.cap==CAP_QUICK_EDIT_KEY,g.s.quick.edit_key,ID_QUICK_EDIT_BUTTON,ID_QUICK_EDIT_BUTTON_CLEAR,g.cap==CAP_QUICK_EDIT_BTN,g.s.quick.edit_button);
  bind_row(quick_edit_text::get(g_lang,quick_edit_text::Confirm),ID_QUICK_CONFIRM_KEY,ID_QUICK_CONFIRM_KEY_CLEAR,g.cap==CAP_QUICK_CONFIRM_KEY,g.s.quick.confirm_key,ID_QUICK_CONFIRM_BUTTON,ID_QUICK_CONFIRM_BUTTON_CLEAR,g.cap==CAP_QUICK_CONFIRM_BTN,g.s.quick.confirm_button);
  text(gr,std::wstring(quick_edit_text::get(g_lang,quick_edit_text::ChooseHelp))+L"  "+quick_edit_text::get(g_lang,quick_edit_text::SwapHelp),px,iy,fsm,C_DIM,StringAlignmentNear,pw,20);iy+=26.f;
  {Pen sep(line_c,1);gr.DrawLine(&sep,px,iy,px+pw,iy);}iy+=10.f;
  text(gr,quick_text::get(g_lang,quick_text::Select),px,iy,fsm,gold,StringAlignmentNear,210,18);
  text(gr,quick_text::get(g_lang,quick_text::SelectHelp),px+214,iy,fsm,C_DIM,StringAlignmentNear,pw-214,18);iy+=24.f;
  const float qw=(pw-3*12.f)/4.f;
  for(int d=0;d<4;d++){float bx=px+d*(qw+12.f);text(gr,quick_text::get(g_lang,quick_text::Up+d),bx,iy,fsm,C_DIM,StringAlignmentNear,qw,18);capture(bx,iy+20,qw,ID_QUICK_DIR+d,ID_QUICK_DIR_CLEAR+d,g.cap==CAP_QUICK_DIR&&g.cap_slot==d,g.s.quick.keys[d],false);}
  y+=322.f;

  /* Card 2: Equipment by direction (compact 2x2 grid) */
  panel(gr,RectF(x,y,w,156.f),true);
  iy=y+12.f;
  hud_head(quick_text::get(g_lang,quick_text::Slots),iy);iy+=24.f;
  text(gr,quick_text::get(g_lang,quick_text::SlotHelp),px,iy,fsm,C_DIM,StringAlignmentNear,pw,22);iy+=26.f;
  for(int d=0;d<4;d++){
   const float sx=px+(d%2)*(pcw+gap),sy=iy+(d/2)*42.f;
   text(gr,quick_text::get(g_lang,quick_text::Up+d),sx,sy,body,C_TEXT,StringAlignmentNear,86,32);
   dropdown(gr,RectF(sx+92,sy,pcw-92,32),quick_item_label(g.s.quick.items[d]),ID_QUICK_SLOT+d,body);
  }
  y+=168.f;
 }
 g_page_end=y+24;
}


void draw_srt(Graphics& gr,const Font& head,const Font& body,const Font& fsm)
{
    namespace st=cv_srt_layout_text;
    const float x=SIDE+32.f,w=W-SIDE-64.f;
    const Color gold(255,196,168,118);
    const Color line_c(255,68,54,42);
    StringFormat sf;sf.SetLineAlignment(StringAlignmentNear);SolidBrush brush(C_DIM);
    auto note=[&](const wchar_t* t,RectF r){const std::wstring s=g_lang==LANG_AR?L"\u202B"+std::wstring(t)+L"\u202C":std::wstring(t);gr.DrawString(s.c_str(),-1,&fsm,r,&sf,&brush);};
    auto cat_bar=[&](const wchar_t* t,float& yy,bool with_reset=false){
        std::wstring s=t;CharUpperBuffW(s.data(),(DWORD)s.size());
        RectF tb;gr.MeasureString(s.c_str(),-1,&fsm,PointF(0,0),&tb);
        const float ty=with_reset?yy+3.f:yy;
        text(gr,s,x,ty,fsm,gold,StringAlignmentNear,w-(with_reset?190.f:0.f),20);
        Pen lp(line_c,1);
        const float lx=x+tb.Width+10.f,rx=x+w-(with_reset?182.f:0.f);
        if(lx<rx-8.f)gr.DrawLine(&lp,lx,ty+10.f,rx,ty+10.f);
        if(with_reset)button(gr,RectF(x+w-170.f,yy,170.f,26.f),slt(st::RESET),ID_SRT_RESET,fsm);
        yy+=with_reset?36.f:24.f;
    };
    auto draw_box=[&](float bx,float by,float bw,float bh){
        panel(gr,RectF(bx,by,bw,bh));
    };

    section(gr,L"SRT \u2014 Speedrun Tool",x,22,w,head);
    text(gr,T(S_SRT_INTRO),x,54,fsm,C_DIM,StringAlignmentNear,w,22);
    option_card(gr,x,82,w,48,g.s.srt,ID_SRT,T(S_SRT_ENABLE),L"",body,fsm);

    float y=140.f;
    y+=shortcut_block(gr,x,y,w,sx(cv_launcher_stats::SHORTCUT_INGAME),T(S_SC_SRT),
                      hk_key(cv_port_hotkeys::SRT).c_str(),L"R1+R2+L1+L2+✕",L"RB+RT+LB+LT+A",L"R+ZR+L+ZL+B",body,fsm)+12.f;

    /* 1. Game info: 3x2 switches + Area enemies & Boss bar side by side */
    static const wchar_t* const k_srt_sec_info[LANG_COUNT] = {
        L"INFORMA\u00c7\u00d5ES DO JOGO", L"GAME INFO", L"INFORMACI\u00d3N DEL JUEGO", L"\u30b2\u30fc\u30e0\u60c5\u5831",
        L"INFOS DU JEU", L"SPIELINFOS", L"INFO DI GIOCO", L"INFORMACJE O GRZE", L"OYUN B\u0130LG\u0130S\u0130",
        L"\u0645\u0639\u0644\u0648\u0645\u0627\u062a \u0627\u0644\u0644\u0639\u0628\u0629", L"\u6e38\u620f\u4fe1\u606f",
        L"\uac8c\uc784 \uc815\ubcf4", L"\u0418\u041d\u0424\u041e\u0420\u041c\u0410\u0426\u0418\u042f \u041e\u0411 \u0418\u0413\u0420\u0415"
    };
    static const wchar_t* const k_srt_char_hp[LANG_COUNT] = {
        L"Vida do personagem", L"Character health", L"Salud del personaje", L"\u30ad\u30e3\u30e9\u30af\u30bf\u30fc\u306eHP",
        L"Sant\u00e9 du personnage", L"Charakter-Gesundheit", L"Salute personaggio", L"Zdrowie postaci", L"Karakter can\u0131",
        L"\u0635\u062d\u0629 \u0627\u0644\u0634\u062e\u0635\u064a\u0629", L"\u89d2\u8272\u751f\u547d\u503c",
        L"\uce90\ub9ad\ud130 \uccb4\ub825", L"\u0417\u0434\u043e\u0440\u043e\u0432\u044c\u0435 \u043f\u0435\u0440\u0441\u043e\u043d\u0430\u0436\u0430"
    };
    static const wchar_t* const k_srt_area_enemies[LANG_COUNT] = {
        L"Inimigos do cen\u00e1rio", L"Area enemies", L"Enemigos del escenario", L"\u30a8\u30ea\u30a2\u306e\u6575",
        L"Ennemis de la zone", L"Gegner im Bereich", L"Nemici nell\u2019area", L"Wrogowie w lokacji", L"B\u00f6lge d\u00fc\u015fmanlar\u0131",
        L"\u0623\u0639\u062f\u0627\u0621 \u0627\u0644\u0645\u0646\u0637\u0642\u0629", L"\u573a\u666f\u654c\u4eba",
        L"\uad6c\uc5ed \uc801", L"\u0412\u0440\u0430\u0433\u0438 \u0432 \u043b\u043e\u043a\u0430\u0446\u0438\u0438"
    };
    static const wchar_t* const k_srt_hits_lbl[LANG_COUNT] = {
        L"Contador de dano (No-Damage)", L"Damage / Hit counter (No-Damage)", L"Contador de da\u00f1o (No-Damage)",
        L"\u88ab\u30c0\u30e1\u30fc\u30b8\u30ab\u30a6\u30f3\u30bf\u30fc (No-Damage)", L"Compteur de d\u00e9g\u00e2ts (No-Damage)",
        L"Schadensz\u00e4hler (No-Damage)", L"Contatore danni (No-Damage)", L"Licznik obra\u017ce\u0144 (No-Damage)",
        L"Hasar sayac\u0131 (No-Damage)", L"\u0639\u062f\u0627\u062f \u0627\u0644\u0636\u0631\u0631 (No-Damage)",
        L"\u53d7\u51fb\u8ba1\u6570\u5668 (No-Damage)", L"\ud53c\uaca9 \uce74\uc6b4\ud130 (No-Damage)", L"\u0421\u0447\u0451\u0442\u0447\u0438\u043a \u0443\u0440\u043e\u043d\u0430 (No-Damage)"
    };
    const int lg_srt = (g_lang >= 0 && g_lang < LANG_COUNT) ? g_lang : LANG_EN;
    cat_bar(k_srt_sec_info[lg_srt],y);
    draw_box(x,y,w,206.f);
    const float ix=x+14.f,iw=w-28.f;
    const float c3=(iw-20.f)/3.f,half=(iw-16.f)/2.f;
    const int names[]={S_SRT_NAME,S_SRT_HEALTH,S_SRT_TIME,S_SRT_STATS,S_SRT_INVENTORY,S_SRT_LRT};
    const int order[]={0,1,2,5,3,4};
    for(int k=0;k<6;k++){
        int i=order[k];
        const std::wstring lbl = (i == 1) ? std::wstring(k_srt_char_hp[lg_srt]) : T(names[i]);
        option_card(gr,ix+(k%3)*(c3+10.f),y+12.f+(k/3)*40.f,c3,34.f,g.s.srt_parts[i],ID_SRT_PART+i,lbl,L"",body,fsm);
    }
    option_card(gr,ix,y+92.f,iw,34.f,g.s.srt_hits,ID_SRT_HITS,k_srt_hits_lbl[lg_srt],L"",body,fsm);
    { Pen sep(line_c,1); gr.DrawLine(&sep,ix,y+134.f,ix+iw,y+134.f); }
    text(gr,k_srt_area_enemies[lg_srt],ix,y+142.f,fsm,C_DIM,StringAlignmentNear,half,18);
    dropdown(gr,RectF(ix,y+162.f,half,30.f),srt_enemy_value(g.s.srt_enemies),ID_DD_SRT_ENEMIES,body);
    text(gr,T(S_SRT_BOSS_BAR),ix+half+16.f,y+142.f,fsm,C_DIM,StringAlignmentNear,half,18);
    dropdown(gr,RectF(ix+half+16.f,y+162.f,half,30.f),T(S_SRT_BOSS_PANEL+g.s.srt_boss_bar),ID_DD_SRT_BOSSBAR,body);
    y+=218.f;

    /* 2. Appearance & Sizes: Language + Border (full width, no clipping) + all 3 sliders together */
    cat_bar(slt(st::SEC_LOOK),y);
    draw_box(x,y,w,138.f);
    text(gr,T(S_SRT_LANGUAGE),ix,y+10.f,fsm,C_DIM,StringAlignmentNear,half,18);
    dropdown(gr,RectF(ix,y+29.f,half,32.f),srt_language_value(),ID_DD_SRT_LANGUAGE,body);
    text(gr,T(S_SRT_BORDER),ix+half+16.f,y+10.f,fsm,C_DIM,StringAlignmentNear,half,18);
    option_card(gr,ix+half+16.f,y+29.f,half,32.f,g.s.srt_border,ID_SRT_BORDER,slt(st::BORDER_DESC),L"",fsm,fsm);
    { Pen sep(line_c,1); gr.DrawLine(&sep,ix,y+72.f,ix+iw,y+72.f); }
    const float s3=(iw-24.f)/3.f;
    const bool inv_on=g.s.srt_parts[4]!=0;
    text(gr,slt(st::MAIN_SIZE),ix,y+80.f,fsm,C_DIM,StringAlignmentNear,s3,18);
    srt_slider(gr,ID_SRT_SCALE,RectF(ix,y+99.f,s3,32.f),g.s.srt_scale,50,200,fsm);
    text(gr,slt(st::INV_SIZE),ix+s3+12.f,y+80.f,fsm,inv_on?C_DIM:Color(255,95,90,90),StringAlignmentNear,s3,18);
    srt_slider(gr,ID_SRT_INV_SCALE,RectF(ix+s3+12.f,y+99.f,s3,32.f),g.s.srt_inventory_scale,50,200,fsm,inv_on);
    text(gr,T(S_SRT_OPACITY),ix+2*(s3+12.f),y+80.f,fsm,C_DIM,StringAlignmentNear,s3,18);
    srt_slider(gr,ID_SRT_OPACITY,RectF(ix+2*(s3+12.f),y+99.f,s3,32.f),g.s.srt_opacity,0,100,fsm);
    y+=154.f;

    /* 3. Positioning & Interactive Preview side by side (always free & separated) */
    cat_bar(slt(st::SEC_PLACE),y,true);
    const float lw=iw*0.30f,rx=ix+lw+18.f,rw=iw-lw-18.f;
    float win_note_h=0.f;
    if(g.s.srt_window){
        RectF used;gr.MeasureString(T(S_SRT_WINDOW_HINT),-1,&fsm,RectF(0,0,lw,80),&sf,&used);
        win_note_h=used.Height+10.f;
    }
    float hint_h=0.f;
    {
        RectF used;gr.MeasureString(slt(st::HINT),-1,&fsm,RectF(0,0,lw,100),&sf,&used);
        hint_h=used.Height+10.f;
    }
    const float prev_h=std::round(rw*9.f/16.f);
    const float left_h=72.f+win_note_h+hint_h+16.f;
    const float right_h=32.f+prev_h+16.f;
    const float box_h=std::max(left_h,right_h);
    draw_box(x,y,w,box_h);

    /* Left column: Where to show SRT + drag hint */
    float ly=y+12.f;
    text(gr,T(S_SRT_SHOW_IN),ix,ly,fsm,C_DIM,StringAlignmentNear,lw,18);
    dropdown(gr,RectF(ix,ly+19.f,lw,30.f),T(g.s.srt_window?S_SRT_IN_WINDOW:S_SRT_IN_GAME),ID_DD_SRT_WINDOW,body);
    ly+=58.f;
    if(g.s.srt_window){
        note(T(S_SRT_WINDOW_HINT),RectF(ix,ly,lw,win_note_h));
        ly+=win_note_h;
    }
    note(slt(st::HINT),RectF(ix,ly,lw,hint_h));

    /* Right column: big 16:9 interactive screen preview */
    text(gr,slt(st::PREVIEW),rx,y+12.f,fsm,C_DIM,StringAlignmentNear,rw,18);
    g_srt_preview_rect=RectF(rx,y+32.f,rw,prev_h);
    {
        const auto area=srt_layout_preview();
        SolidBrush bg(Color(255,14,13,16));Pen edge(C_FIELD_BD);
        gr.FillRectangle(&bg,area);gr.DrawRectangle(&edge,area);
        Pen grid(Color(255,30,27,31),1);
        for(int gx=1;gx<4;gx++)gr.DrawLine(&grid,area.X+area.Width*gx/4.f,area.Y+1.f,area.X+area.Width*gx/4.f,area.Y+area.Height-1.f);
        for(int gy=1;gy<3;gy++)gr.DrawLine(&grid,area.X+1.f,area.Y+area.Height*gy/3.f,area.X+area.Width-1.f,area.Y+area.Height*gy/3.f);
        {
            std::wstring scr=lx(design::DISPLAY);CharUpperBuffW(scr.data(),(DWORD)scr.size());
            text(gr,scr,area.X,area.Y,head,Color(72,225,214,200),StringAlignmentCenter,area.Width,area.Height);
        }
        /* Show Boss Health Bar preview strip at top-center or bottom-center when enabled */
        if(g.s.srt_boss_bar==1||g.s.srt_boss_bar==2){
            const float bw=area.Width*0.44f, bh=std::max(14.f, area.Height*0.075f);
            const float bx=area.X+(area.Width-bw)*0.5f;
            const float by=(g.s.srt_boss_bar==1)?(area.Y+5.f):(area.Y+area.Height-bh-5.f);
            SolidBrush bf(Color(210,72,18,26)); Pen bb(Color(220,214,68,84),1.f);
            gr.FillRectangle(&bf,bx,by,bw,bh); gr.DrawRectangle(&bb,bx,by,bw,bh);
            Font tiny(L"Segoe UI",9.f,FontStyleRegular,UnitPixel);
            text(gr,T(S_SRT_BOSS_BAR),bx+4.f,by,tiny,Color(235,235,220,220),StringAlignmentCenter,bw-8.f,bh);
        }
        const bool main_on=srt_main_logical_h()>0.f;
        for(int i=0;i<2;i++){
            if(i==0&&!main_on)continue;
            if(i==1&&!inv_on)continue;
            const auto pbox=srt_layout_panel(i);
            SolidBrush fill(i?Color(235,58,47,24):Color(235,48,22,28));
            Pen border(i?gold:C_RED_HI,1.5f);
            gr.FillRectangle(&fill,pbox);gr.DrawRectangle(&border,pbox);
            if(i==1){
                text(gr,T(S_SRT_INVENTORY),pbox.X+5,pbox.Y+5,fsm,C_TEXT,StringAlignmentNear,pbox.Width-10,22);
            } else {
                /* Draw proportional stacked layers matching the exact enabled SRT sections */
                struct Layer { std::wstring label; float h; };
                std::vector<Layer> layers;
                if(g.s.srt_parts[0])layers.push_back({T(S_SRT_NAME),28.f});
                if(g.s.srt_parts[1])layers.push_back({T(S_SRT_HEALTH),104.f});
                if(g.s.srt_parts[2])layers.push_back({T(S_SRT_TIME),g.s.srt_parts[5]?36.f:40.f});
                if(g.s.srt_parts[5])layers.push_back({T(S_SRT_LRT),40.f});
                if(g.s.srt_parts[3])layers.push_back({T(S_SRT_STATS),45.f});
                if(g.s.srt_hits)layers.push_back({L"Hits / No-Damage",44.f});
                if(g.s.srt_enemies>0){
                    const int ec=(g.s.srt_enemies==99)?5:g.s.srt_enemies;
                    std::wstring el=std::wstring(T(S_SRT_ENEMIES))+L" ("+srt_enemy_value(g.s.srt_enemies)+L")";
                    if(g.s.srt_boss_bar==0)layers.push_back({T(S_SRT_BOSS),68.f});
                    layers.push_back({el,float(28+ec*39)});
                }
                float sum_h=0.f; for(const auto& l:layers)sum_h+=l.h;
                const float inner_h=std::max(1.f,pbox.Height-6.f);
                float cur_y=pbox.Y+3.f;
                Pen div(Color(115,225,180,185),1.f);
                Font mini(L"Segoe UI",8.8f,FontStyleRegular,UnitPixel);
                for(size_t li=0;li<layers.size();li++){
                    const float lh=(sum_h>0.f)?(inner_h*layers[li].h/sum_h):inner_h;
                    if(li>0)gr.DrawLine(&div,pbox.X+3.f,cur_y,pbox.X+pbox.Width-3.f,cur_y);
                    if(lh>=9.f)text(gr,layers[li].label,pbox.X+4.f,cur_y,mini,C_TEXT,StringAlignmentNear,pbox.Width-8.f,lh);
                    cur_y+=lh;
                }
            }
            hit(pbox.X,pbox.Y,pbox.Width,pbox.Height,i?ID_SRT_INV_MOVE:ID_SRT_MAIN_MOVE);
        }
        /* Ghost Timing Panel (LRT) inside the interactive preview when enabled */
        if(g.s.ghost&&g.s.ghost_panel){
            if(g.srt_layout_drag!=2){
                static FILETIME s_last_gft={};
                WIN32_FILE_ATTRIBUTE_DATA fad={};
                const fs::path gpp=port_directory()/L"ghosts"/L"panel_pos.txt";
                if(GetFileAttributesExW(gpp.c_str(),GetFileExInfoStandard,&fad)){
                    if(CompareFileTime(&fad.ftLastWriteTime,&s_last_gft)!=0){
                        s_last_gft=fad.ftLastWriteTime;
                        if(FILE* pf=_wfopen(gpp.c_str(),L"r")){
                            int nx=g.s.ghost_panel_x,ny=g.s.ghost_panel_y;
                            if(std::fscanf(pf,"%d %d",&nx,&ny)==2){
                                g.s.ghost_panel_x=std::clamp(nx,0,1000);
                                g.s.ghost_panel_y=std::clamp(ny,0,1000);
                            }
                            std::fclose(pf);
                        }
                    }
                }
            }
            const auto gbox=srt_layout_panel(2);
            SolidBrush gfill(Color(235,34,20,24));
            Pen gbd(Color(255,168,126,76),1.5f);
            SolidBrush gtop(Color(255,188,54,48));
            gr.FillRectangle(&gfill,gbox);
            gr.FillRectangle(&gtop,gbox.X,gbox.Y,gbox.Width,2.f);
            gr.DrawRectangle(&gbd,gbox);
            Font gmini(L"Segoe UI",8.8f,FontStyleRegular,UnitPixel);
            text(gr,L"Ghost LRT",gbox.X+4.f,gbox.Y+4.f,gmini,gold,StringAlignmentNear,gbox.Width-8.f,12.f);
            if(gbox.Height>=28.f)
                text(gr,L"RM-0010",gbox.X+4.f,gbox.Y+17.f,gmini,C_TEXT,StringAlignmentNear,gbox.Width-8.f,11.f);
            hit(gbox.X,gbox.Y,gbox.Width,gbox.Height,ID_GHOST_PANEL_MOVE);
        }
    }
    y+=box_h+14.f;

    /* 4. Speedrun Ghost (3D silhouette + route trail + optional LiveSplit-style panel) */
    namespace gi = cv_ghost_i18n;
    auto gt = [&](gi::Id id) { return gi::get(g_lang, id); };
    cat_bar(gt(gi::GH_SECTION),y);
    const float gbox_h=529.f;
    draw_box(x,y,w,gbox_h);
    {
        float gy=y+12.f;
        const float half_g=(iw-16.f)*0.5f;
        option_card(gr,ix,gy,half_g,46.f,g.s.ghost,ID_GHOST,
                    gt(gi::GH_ENABLE),gt(gi::GH_ENABLE_DESC),body,fsm);
        option_card(gr,ix+half_g+16.f,gy,half_g,46.f,g.s.ghost_panel,ID_GHOST_PANEL,
                    gt(gi::GH_PANEL),gt(gi::GH_PANEL_DESC),body,fsm);
        gy+=58.f;

        text(gr,gt(gi::GH_MODE_LBL),ix,gy,fsm,C_DIM,StringAlignmentNear,half_g,18);
        dropdown(gr,RectF(ix,gy+19.f,half_g,30.f),
                 g.s.ghost_practice?gt(gi::GH_MODE_PRAC):gt(gi::GH_MODE_RUN),
                 ID_DD_GHOST_MODE,body);
        text(gr,gt(gi::GH_ROWS_LBL),ix+half_g+16.f,gy,fsm,C_DIM,StringAlignmentNear,half_g,18);
        const std::wstring rows_lbl=g.s.ghost_rows==0?std::wstring(gt(gi::GH_ROWS_NONE)):std::to_wstring(g.s.ghost_rows);
        dropdown(gr,RectF(ix+half_g+16.f,gy+19.f,half_g,30.f),rows_lbl,ID_DD_GHOST_ROWS,body);
        gy+=60.f;

        /* Look of the ghost: figure, line on the floor and opacity, all live */
        const float tw3=(iw-24.f)/3.f;
        text(gr,gt(gi::GH_FIG_LBL),ix,gy,fsm,C_DIM,StringAlignmentNear,tw3,18);
        dropdown(gr,RectF(ix,gy+19.f,tw3,30.f),gt(gi::Id(gi::GH_FIG_LINES+g.s.ghost_figure)),ID_DD_GHOST_FIGURE,body);
        text(gr,gt(gi::GH_TRAIL_LBL),ix+tw3+12.f,gy,fsm,C_DIM,StringAlignmentNear,tw3,18);
        dropdown(gr,RectF(ix+tw3+12.f,gy+19.f,tw3,30.f),gt(gi::Id(gi::GH_TRAIL_THIN+g.s.ghost_trail)),ID_DD_GHOST_TRAIL,body);
        text(gr,gt(gi::GH_OPACITY),ix+2*(tw3+12.f),gy,fsm,C_DIM,StringAlignmentNear,tw3,18);
        srt_slider(gr,ID_GHOST_OPACITY,RectF(ix+2*(tw3+12.f),gy+18.f,tw3,32.f),g.s.ghost_opacity,10,100,fsm);
        gy+=60.f;

        /* Size and background of the timing panel: the preview above follows the size */
        const bool panel_on=g.s.ghost&&g.s.ghost_panel;
        text(gr,gt(gi::GH_PANEL_SIZE),ix,gy,fsm,C_DIM,StringAlignmentNear,half_g,18);
        srt_slider(gr,ID_GHOST_PANEL_SCALE,RectF(ix,gy+18.f,half_g,32.f),g.s.ghost_panel_scale,50,200,fsm,panel_on);
        text(gr,gt(gi::GH_PANEL_OPACITY),ix+half_g+16.f,gy,fsm,C_DIM,StringAlignmentNear,half_g,18);
        srt_slider(gr,ID_GHOST_PANEL_OPACITY,RectF(ix+half_g+16.f,gy+18.f,half_g,32.f),g.s.ghost_panel_opacity,0,100,fsm,panel_on);
        gy+=60.f;

        /* 4 configurable keyboard shortcuts */
        const float kw=(iw-36.f)/4.f;
        auto gcap=[&](float bx,float by,float cw,const wchar_t* title,int id,int clr,bool active,int vk){
            text(gr,title,bx,by,fsm,C_DIM,StringAlignmentNear,cw,18);
            RectF r(bx,by+19.f,cw-28.f,30.f);
            field(gr,r,g.hover==id,active);
            const bool has=vk>0;
            if(has&&!active) key_glyph(gr,vk,r.X+5.f,r.Y+3.f,24.f);
            const auto lbl=active?T(S_PRESS_KEY):(has?key_name(vk):std::wstring(L"—"));
            text(gr,lbl,r.X+(has&&!active?34.f:8.f),r.Y,fsm,active?C_RED_HI:C_TEXT,StringAlignmentNear,r.Width-(has&&!active?38.f:12.f),r.Height);
            hit(r.X,r.Y,r.Width,r.Height,id);
            button(gr,RectF(bx+cw-26.f,by+19.f,26.f,30.f),L"×",clr,body);
        };
        gcap(ix,gy,kw,gt(gi::GH_KEY_TOGGLE),ID_GHOST_KEY_TOGGLE,ID_GHOST_KEY_TOGGLE_CLR,g.cap==CAP_GHOST_TOGGLE,g.s.ghost_key_toggle);
        gcap(ix+kw+12.f,gy,kw,gt(gi::GH_KEY_MODE),ID_GHOST_KEY_MODE,ID_GHOST_KEY_MODE_CLR,g.cap==CAP_GHOST_MODE,g.s.ghost_key_mode);
        gcap(ix+2*(kw+12.f),gy,kw,gt(gi::GH_KEY_REREC),ID_GHOST_KEY_REREC,ID_GHOST_KEY_REREC_CLR,g.cap==CAP_GHOST_REREC,g.s.ghost_key_rerec);
        gcap(ix+3*(kw+12.f),gy,kw,gt(gi::GH_KEY_POWER),ID_GHOST_KEY_POWER,ID_GHOST_KEY_POWER_CLR,g.cap==CAP_GHOST_POWER,g.s.ghost_key_power);
        gy+=60.f;

        const float bw3=(iw-24.f)/3.f;
        button(gr,RectF(ix,gy,bw3,30.f),gt(gi::GH_BTN_OPEN),ID_GHOST_OPEN,fsm);
        button(gr,RectF(ix+bw3+12.f,gy,bw3,30.f),gt(gi::GH_BTN_RESET_POS),ID_GHOST_RESET_POS,fsm);
        button(gr,RectF(ix+2*(bw3+12.f),gy,bw3,30.f),gt(gi::GH_BTN_CLEAR),ID_GHOST_CLEAR,fsm);
        gy+=40.f;
        { Pen sep(line_c,1); gr.DrawLine(&sep,ix,gy,ix+iw,gy); }
        gy+=8.f;
        text(gr,gt(gi::GH_TIP_HOW),floorf(ix),floorf(gy),fsm,C_DIM,StringAlignmentNear,floorf(iw),20);
        gy+=21.f;
        text(gr,gt(gi::GH_TIP_HOW2),floorf(ix),floorf(gy),fsm,C_DIM,StringAlignmentNear,floorf(iw),20);
        gy+=21.f;
        text(gr,gt(gi::GH_TIP_AUTO),floorf(ix),floorf(gy),fsm,C_DIM,StringAlignmentNear,floorf(iw),20);
        gy+=22.f;
        auto key_tip=[&](const std::wstring& prefix,int vk,const std::wstring& suffix){
            const float lx=floorf(ix), ly=floorf(gy);
            StringFormat mf; mf.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);
            RectF pm; gr.MeasureString(prefix.c_str(),-1,&fsm,PointF(0,0),&mf,&pm);
            const float pw=ceilf(pm.Width);
            text(gr,prefix,lx,ly,fsm,C_DIM,StringAlignmentNear,pw+24.f,20);
            float cx=lx+pw+2.f;
            if(vk>0){
                const std::wstring kl=cv_key_cap_label(vk);
                const float ks=17.f;
                const float kw_cap=kl.size()<=1?ks:(kl.size()==2?ks*1.25f:ks*(0.45f*float(kl.size())+0.45f));
                cv_keycap::draw(gr,kl,cx,ly+1.f,kw_cap,ks);
                cx+=kw_cap+4.f;
            }
            text(gr,suffix,cx,ly,fsm,C_DIM,StringAlignmentNear,std::max(10.f,floorf(ix+iw)-cx),20);
            gy+=22.f;
        };
        key_tip(gt(gi::GH_TIP_MODE_PRE),g.s.ghost_key_mode,gt(gi::GH_TIP_MODE_SUF));
        key_tip(gt(gi::GH_TIP_REREC_PRE),g.s.ghost_key_rerec,gt(gi::GH_TIP_REREC_SUF));
        key_tip(gt(gi::GH_TIP_HIDE_PRE),g.s.ghost_key_toggle,gt(gi::GH_TIP_HIDE_SUF));
        key_tip(gt(gi::GH_TIP_OFF_PRE),g.s.ghost_key_power,gt(gi::GH_TIP_OFF_SUF));
    }
    y+=gbox_h+14.f;
    g_page_end=std::max(g_page_end,y);
}

/* Keep map selection at the top of Cheats, visible before any scrolling.
 * Toggle, destination action and keyboard/controller hints have separate roles. */
/* Button combos as the port's own icons. A line of text is split into plain
 * text, controller buttons (btn_glyph) and keycaps (cv_keycap), joined by a
 * small "+". `layout`: -1 finds combos inside a sentence (they start with the
 * shoulder buttons: R1+R2..., RB+RT..., R+ZR...) and F1-F12; 0 PlayStation,
 * 1 Xbox, 2 Switch or 3 keyboard read the whole cell as that pad's (or the
 * keyboard's) buttons. "{dpad}" is the whole d-pad; "\n" starts a new line.
 * Left-aligned, centred in the box; it shrinks (to 75%) to fit the width.
 * Arabic sentences stay plain text, written right to left. */
namespace combo {
struct Tok { int kind; std::wstring s; int pb; int layout; };   /* kind 0 text, 1 button, 2 key, 3 plus, 4 newline */
struct Name { const wchar_t* n; int pb; };
const Name k_ps[] = { {L"Select",PB_SELECT},{L"Start",PB_START},{L"R1",PB_R1},{L"R2",PB_R2},{L"L1",PB_L1},{L"L2",PB_L2},
    {L"R3",PB_R3},{L"L3",PB_L3},{L"△",PB_NORTH},{L"○",PB_EAST},{L"✕",PB_SOUTH},{L"×",PB_SOUTH},
    {L"□",PB_WEST},{L"◻",PB_WEST} };
const Name k_xb[] = { {L"Back",PB_SELECT},{L"View",PB_SELECT},{L"Start",PB_START},{L"Menu",PB_START},{L"RB",PB_R1},{L"RT",PB_R2},
    {L"LB",PB_L1},{L"LT",PB_L2},{L"RS",PB_R3},{L"LS",PB_L3},{L"A",PB_SOUTH},{L"B",PB_EAST},{L"X",PB_WEST},{L"Y",PB_NORTH} };
const Name k_sw[] = { {L"Minus",PB_SELECT},{L"Plus",PB_START},{L"ZR",PB_R2},{L"ZL",PB_L2},{L"RS",PB_R3},{L"LS",PB_L3},
    {L"R",PB_R1},{L"L",PB_L1},{L"A",PB_EAST},{L"B",PB_SOUTH},{L"X",PB_NORTH},{L"Y",PB_WEST} };
inline bool word(wchar_t c) { return iswalnum(c) != 0; }
/* the button name at t[i] in this layout (whole word), its length in n */
int button_at(const std::wstring& t, size_t i, int layout, size_t& n)
{
    const Name* tab = layout == 0 ? k_ps : layout == 1 ? k_xb : k_sw;
    const size_t cnt = layout == 0 ? std::size(k_ps) : layout == 1 ? std::size(k_xb) : std::size(k_sw);
    for (size_t k = 0; k < cnt; k++) {
        const size_t len = wcslen(tab[k].n);
        if (t.compare(i, len, tab[k].n) != 0) continue;
        if (word(tab[k].n[0]) && i + len < t.size() && word(t[i + len])) continue;
        n = len; return tab[k].pb;
    }
    return -1;
}
/* a key name at t[i] (whole word): F1-F12, Esc, Enter, Insert, Tab, arrows, single letters (keyboard cells only) */
int key_at(const std::wstring& t, size_t i, bool letters, size_t& n)
{
    if (t[i] == HK_MARK && i + 1 < t.size()) { n = 2; return int(t[i + 1]) - 0xE100; }   /* hk_key(): any key the player chose */
    if (i > 0 && word(t[i - 1])) return 0;
    auto whole = [&](size_t len) { return i + len >= t.size() || !word(t[i + len]); };
    if (t[i] == L'F' && i + 1 < t.size() && iswdigit(t[i + 1])) {
        size_t len = 2; int v = t[i + 1] - L'0';
        if (i + 2 < t.size() && iswdigit(t[i + 2])) { v = v * 10 + (t[i + 2] - L'0'); len = 3; }
        if (v >= 1 && v <= 12 && whole(len)) { n = len; return VK_F1 + v - 1; }
        return 0;
    }
    static const Name named[] = { {L"Insert",VK_INSERT},{L"Enter",VK_RETURN},{L"Esc",VK_ESCAPE},{L"Tab",VK_TAB},
        {L"↑",VK_UP},{L"↓",VK_DOWN},{L"←",VK_LEFT},{L"→",VK_RIGHT} };
    if (!letters) return 0;
    for (const Name& k : named) {
        const size_t len = wcslen(k.n);
        if (t.compare(i, len, k.n) == 0 && (!word(k.n[0]) || whole(len))) { n = len; return k.pb; }
    }
    if (t[i] >= L'A' && t[i] <= L'Z' && whole(1)) { n = 1; return t[i]; }
    return 0;
}
/* a "+"-joined run of buttons at t[i]; with need_shoulder it must open on R1/RB/R (the in-game chords) */
bool chord_at(const std::wstring& t, size_t i, int layout, bool need_shoulder, std::vector<Tok>& out, size_t& end)
{
    if (i > 0 && word(t[i - 1])) return false;
    std::vector<Tok> got; size_t j = i; bool plus = false;
    for (;;) {
        size_t n = 0; const int pb = button_at(t, j, layout, n);
        if (pb < 0) break;
        if (plus) got.push_back({3, L"", 0, 0});
        got.push_back({1, L"", pb, layout}); j += n; plus = false;
        size_t k = j; while (k < t.size() && t[k] == L' ') k++;
        if (k < t.size() && t[k] == L'+') {
            k++; while (k < t.size() && t[k] == L' ') k++;
            if (k < t.size() && t[k] == L'\n') { got.push_back({3, L"", 0, 0}); got.push_back({4, L"", 0, 0}); k++; }
            else plus = true;
            j = k; continue;
        }
        break;
    }
    if (got.empty()) return false;
    if (need_shoulder && (got.size() < 3 || got[0].pb != PB_R1)) return false;
    while (!got.empty() && got.back().kind != 1) got.pop_back();
    out.insert(out.end(), got.begin(), got.end()); end = j; return true;
}
std::vector<Tok> parse(const std::wstring& t, int layout)
{
    std::vector<Tok> out; std::wstring run;
    auto flush = [&] { if (!run.empty()) { out.push_back({0, run, 0, 0}); run.clear(); } };
    for (size_t i = 0; i < t.size(); ) {
        if (t[i] == L'\n') { flush(); out.push_back({4, L"", 0, 0}); i++; continue; }
        if (t.compare(i, 6, L"{dpad}") == 0) { flush(); out.push_back({1, L"", cv_port_glyphs::BTN_DPAD_NEUTRAL, layout < 0 ? 0 : layout}); i += 6; continue; }
        size_t end = 0, n = 0;
        if (layout == 3) {
            if (const int vk = key_at(t, i, true, n)) { flush(); out.push_back({2, cv_key_cap_label(vk), 0, 0}); i += n; continue; }
        } else if (layout >= 0) {
            std::vector<Tok> c; if (chord_at(t, i, layout, false, c, end)) { flush(); out.insert(out.end(), c.begin(), c.end()); i = end; continue; }
        } else {
            bool hit = false;
            for (int l = 0; l < 3 && !hit; l++) {
                std::vector<Tok> c; if (chord_at(t, i, l, true, c, end)) { flush(); out.insert(out.end(), c.begin(), c.end()); i = end; hit = true; }
            }
            if (hit) continue;
            if (const int vk = key_at(t, i, false, n)) { flush(); out.push_back({2, cv_key_cap_label(vk), 0, 0}); i += n; continue; }
        }
        run += t[i++];
    }
    flush();
    return out;
}
float cap_w(const std::wstring& label, float gs) { const float n = float(label.size()); return n <= 1 ? gs : std::max(gs, gs * (0.5f + 0.37f * n)); }
}

float combo_line(Graphics& gr, const std::wstring& t, float x, float y, float w, float h, const Font& f, const Color& c,
                 float gs, int layout)
{
    if (layout < 0 && g_lang == LANG_AR) {   /* right to left: plain text, wrapped */
        const std::wstring rtl = L"‫" + t + L"‬";
        StringFormat sf; sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
        RectF m; gr.MeasureString(rtl.c_str(), -1, &f, RectF(0, 0, w, 400), &sf, &m);
        SolidBrush b(c); gr.DrawString(rtl.c_str(), -1, &f, RectF(x, y, w, m.Height + 4), &sf, &b);
        if (g_in_page) g_page_end = std::max(g_page_end, y + m.Height);
        return std::max(h, m.Height + 4);
    }
    const auto toks = combo::parse(t, layout);
    StringFormat tf(StringFormat::GenericTypographic());
    tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    tf.SetLineAlignment(StringAlignmentCenter);
    /* units: a word of text, or a whole run of icons (never split), or a line break */
    struct Unit { std::vector<combo::Tok> toks; bool brk = false; };
    std::vector<Unit> units;
    for (const auto& k : toks) {
        if (k.kind == 4) { units.push_back({}); units.back().brk = true; continue; }
        if (k.kind == 0) {
            size_t i = 0;
            while (i < k.s.size()) {
                size_t j = k.s.find(L' ', i); j = j == std::wstring::npos ? k.s.size() : j + 1;
                units.push_back({}); units.back().toks.push_back({0, k.s.substr(i, j - i), 0, 0}); i = j;
            }
            continue;
        }
        if (units.empty() || units.back().brk || units.back().toks.empty() || units.back().toks.back().kind == 0) units.push_back({});
        units.back().toks.push_back(k);
    }
    auto tok_w = [&](const combo::Tok& k, const Font& ft, float g) {
        const float p = 2.0f * g / 22;
        if (k.kind == 0) { RectF m; gr.MeasureString(k.s.c_str(), -1, &ft, PointF(0, 0), &tf, &m); return m.Width; }
        if (k.kind == 1) return g + 2 * p;
        if (k.kind == 2) return combo::cap_w(k.s, g) + 2 * p;
        return g * 0.34f;
    };
    auto unit_w = [&](const Unit& u, const Font& ft, float g) { float a = 0; for (const auto& k : u.toks) a += tok_w(k, ft, g); return a; };
    /* lay the units out: cells shrink to fit (to 75%), sentences wrap */
    float sc = 1.0f;
    if (layout >= 0) {
        float line = 0, widest = 0;
        for (const auto& u : units) { if (u.brk) { widest = std::max(widest, line); line = 0; } else line += unit_w(u, f, gs); }
        widest = std::max(widest, line);
        if (widest > w && widest > 0) sc = std::max(0.75f, w / widest);
    }
    std::unique_ptr<Font> shrunk;
    if (sc < 1.0f) shrunk = std::make_unique<Font>(&family_of(f), f.GetSize() * sc, f.GetStyle(), f.GetUnit());
    const Font& ft = shrunk ? *shrunk : f;
    const float g = gs * sc, p = 2.0f * g / 22, lh = std::max(g + 6, ft.GetHeight(&gr) + 6);
    /* a label ("Switch:") and a "·" stay with what follows them: a line never
     * ends on "Switch:" with its buttons on the next, and a "·" that would
     * open a line is dropped */
    auto trimmed = [&](size_t i) {
        if (units[i].brk || units[i].toks.size() != 1 || units[i].toks[0].kind != 0) return std::wstring(L"#");
        std::wstring v = units[i].toks[0].s; while (!v.empty() && v.back() == L' ') v.pop_back(); return v;
    };
    auto glued = [&](size_t i) {
        if (i + 1 >= units.size() || units[i + 1].brk) return false;
        const std::wstring v = trimmed(i);
        if (v.empty() || v == L"·" || v.back() == L':' || v.back() == L'(' || v.back() == L'（') return true;
        const std::wstring nxt = trimmed(i + 1);
        if (!nxt.empty() && (nxt[0] == L')' || nxt[0] == L'）' || nxt[0] == L',' || nxt[0] == L'.')) return true;
        return false;
    };
    std::vector<int> line_of(units.size(), 0);
    std::vector<char> skip(units.size(), 0);
    {
        int line = 0; float cx = 0;
        for (size_t i = 0; i < units.size(); i++) {
            if (units[i].brk) { line++; cx = 0; line_of[i] = line; continue; }
            if (layout < 0 && cx > 0 && (i == 0 || !glued(i - 1))) {
                float run = 0; size_t j = i;
                for (;; j++) { run += unit_w(units[j], ft, g); if (!glued(j)) break; }
                if (cx + run > w) { line++; cx = 0; }
            }
            if (cx == 0 && (trimmed(i) == L"·" || trimmed(i).empty())) { skip[i] = 1; line_of[i] = line; continue; }
            line_of[i] = line; cx += unit_w(units[i], ft, g);
        }
    }
    const int nlines = units.empty() ? 1 : line_of.back() + 1;
    const float total = lh * nlines;
    const float top = total <= h ? y + (h - total) * 0.5f : y;
    if (g_in_page) g_page_end = std::max(g_page_end, top + total);
    SolidBrush ink(c), dim(C_DIM);
    float cx = x; int cur = 0;
    for (size_t i = 0; i < units.size(); i++) {
        if (line_of[i] != cur) { cur = line_of[i]; cx = x; }
        if (units[i].brk || skip[i]) continue;
        const float ly = top + lh * cur;
        for (const auto& k : units[i].toks) {
            if (k.kind == 0) {
                const float tw = tok_w(k, ft, g);
                gr.DrawString(k.s.c_str(), -1, &ft, RectF(cx, ly + font_opt(ft).dy, tw + 2, lh), &tf, &ink);
                cx += tw;
            } else if (k.kind == 1) { btn_glyph(gr, k.layout, k.pb, cx + p, ly + (lh - g) * 0.5f, g); cx += g + 2 * p; }
            else if (k.kind == 2) { const float kw = combo::cap_w(k.s, g); cv_keycap::draw(gr, k.s, cx + p, ly + (lh - g) * 0.5f, kw, g); cx += kw + 2 * p; }
            else {
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                gr.DrawString(L"+", -1, &ft, RectF(cx - 3, ly, g * 0.34f + 6, lh), &cf, &dim);
                cx += g * 0.34f;
            }
        }
    }
    return std::max(h, total);
}

/* A shortcut on its own block: an optional "Title: what it does" line, then
 * one row per device (Teclado / PlayStation / Xbox / Switch) with its icons.
 * Returns the height it takes. */
float shortcut_block(Graphics& gr, float x, float y, float w, const std::wstring& title, const std::wstring& desc,
                     const wchar_t* key, const wchar_t* ps, const wchar_t* xb, const wchar_t* sw, const Font& body, const Font& fsm)
{
    float cy = y;
    if (!title.empty()) {
        const std::wstring t = title + L":";
        StringFormat tf(StringFormat::GenericTypographic());
        RectF m; gr.MeasureString(t.c_str(), -1, &body, PointF(0, 0), &tf, &m);
        /* the box is roomy: text() lays out wider than the typographic measure, and trims with "..." */
        text(gr, t, x, cy, body, C_TEXT, StringAlignmentNear, m.Width + 60, 26);
        if (!desc.empty()) text(gr, desc, x + m.Width + 14, cy, fsm, C_DIM, StringAlignmentNear, w - m.Width - 14, 26);
        cy += 30;
    }
    const std::wstring labels[4] = { std::wstring(T(S_SC_COL_KEY)) + L":", L"PlayStation:", L"Xbox:", L"Switch:" };
    const wchar_t* vals[4] = { key, ps, xb, sw };
    const float lw = 118, rh = 34;
    for (int i = 0; i < 4; i++) {
        text(gr, labels[i], x + 14, cy, fsm, C_DIM, StringAlignmentNear, lw - 18, rh);
        combo_line(gr, vals[i], x + lw, cy, w - lw, rh, body, C_TEXT, 26, i == 0 ? 3 : i - 1);
        cy += rh;
    }
    if (g_in_page) g_page_end = std::max(g_page_end, cy);
    return cy - y;
}

float draw_map_selection(Graphics& gr,const Font& head,const Font& body,const Font& fsm)
{
    namespace mt=cv_launcher_maps;
    auto tr=[](mt::Id id){return mt::get(g_lang,id);};
    const float x=SIDE+32.f,w=W-SIDE-64.f,y=88,h=196;
    std::wstring title=tr(mt::Title);CharUpperBuffW(title.data(),DWORD(title.size()));
    section(gr,title,x,24,w,head);
    text(gr,tr(mt::Intro),x,58,fsm,C_DIM,StringAlignmentNear,w,24);
    RectF card(x,y,w,h);panel(gr,card);Pen border(C_LINE,1);
    const float rowY=y+10,rowW=w-36;
    RectF row(x+18,rowY,rowW,44);
    SolidBrush rb(g.hover==ID_TEST_ENABLE?Color(26,255,255,255):Color(12,255,255,255));gr.FillRectangle(&rb,row);
    text(gr,tr(mt::Enable),row.X+16,row.Y,body,C_TEXT,StringAlignmentNear,rowW-230,44);
    text(gr,tr(g.s.test_tools?mt::On:mt::Off),row.X+rowW-170,row.Y,fsm,C_DIM,StringAlignmentFar,110,44);
    RectF sw(row.X+rowW-54,row.Y+11,40,22);GraphicsPath* sp=round_rect(sw,11);
    SolidBrush sb(g.s.test_tools?C_RED:Color(255,60,52,52));gr.FillPath(&sb,sp);delete sp;
    SolidBrush knob(C_TEXT);gr.FillEllipse(&knob,g.s.test_tools?sw.X+21:sw.X+3,sw.Y+3,16.f,16.f);
    hit(row.X,row.Y,row.Width,row.Height,ID_TEST_ENABLE);
    text(gr,tr(g.running?mt::RunningHint:mt::StartHint),x+18,y+62,fsm,C_DIM,StringAlignmentNear,w-36,22);
    gr.DrawLine(&border,x+18,y+90,x+w-18,y+90);
    text(gr,tr(mt::Shortcuts),x+18,y+98,fsm,C_DIM,StringAlignmentNear,w-36,22);
    const float col=(w-36)/4;
    const wchar_t* labels[]={T(S_SC_COL_KEY),L"PlayStation",L"Xbox",L"Switch"};
    const wchar_t* keys[]={L"F7",L"R1 + R2 + L1 + L2 + ○",L"RB + RT + LB + LT + B",L"R + ZR + L + ZL + A"};
    for(int i=0;i<4;i++){
        const float cx=x+18+i*col;
        text(gr,labels[i],cx,y+124,fsm,C_DIM,StringAlignmentNear,col-16,20);
        if(!i){const std::wstring l=cv_key_cap_label(g.s.hotkey[cv_port_hotkeys::MAPS]);cv_keycap::draw(gr,l,cx,y+144,combo::cap_w(l,32),32);}
        else combo_line(gr,keys[i],cx,y+142,col-16,36,body,C_TEXT,30,i-1);
        if(i)gr.DrawLine(&border,cx-10,y+128,cx-10,y+174);
    }
    return y+h;
}

/* The F6 item menu: the switch and how to use it (cv_item_menu.cpp). */
void draw_inventario(Graphics& gr,const Font& head,const Font& body,const Font& fsm)
{
    const float x=SIDE+32.f,w=W-SIDE-64.f;
    const float top=draw_map_selection(gr,head,body,fsm)+20;
    section(gr,T(S_ITEMS_TITLE),x,top,w,head);
    text(gr,T(S_ITEMS_INTRO),x,top+32,fsm,C_DIM,StringAlignmentNear,w,24);
    option_card(gr,x,top+60,w,52,g.s.items_menu,ID_ITEMS_ENABLE,T(S_ITEMS_ENABLE_T),T(S_ITEMS_ENABLE_D),body,fsm);
    /* How to use it: one row per action, keyboard / PlayStation / Xbox / Switch side by side. */
    const float y=top+122;
    RectF card(x,y,w,246);panel(gr,card);
    text(gr,T(S_ITEMS_HOW_T),x+20,y+8,head,C_RED_HI,StringAlignmentNear,w-40,26);
    {
        const float ax=x+20,kx=x+200,px=x+362,xx=x+572,sx=x+782,hy=y+38;
        text(gr,T(S_SC_COL_ACTION),ax,hy,fsm,C_DIM,StringAlignmentNear,170,20);
        text(gr,T(S_SC_COL_KEY),kx,hy,fsm,C_DIM,StringAlignmentNear,150,20);
        text(gr,L"PlayStation",px,hy,fsm,C_DIM,StringAlignmentNear,192,20);
        text(gr,L"Xbox",xx,hy,fsm,C_DIM,StringAlignmentNear,192,20);
        text(gr,L"Nintendo Switch",sx,hy,fsm,C_DIM,StringAlignmentNear,w-(sx-x)-20,20);
        struct Row{const wchar_t* what;const wchar_t* key;const wchar_t* ps;const wchar_t* xb;const wchar_t* sw;};
        const Row rows[]={
            {lx(design::ITEM_OPEN),L"F6  /  Esc",L"R1+R2+L1+L2+\u25B3",L"RB+RT+LB+LT+Y",L"R+ZR+L+ZL+X"},
            {lx(design::ITEM_CATEGORY),L"Q  /  E",L"L1  /  R1",L"LB  /  RB",L"L  /  R"},
            {lx(design::ITEM_CHOOSE),L"\u2191 \u2193 \u2190 \u2192",L"{dpad}",L"{dpad}",L"{dpad}"},
            {lx(design::ITEM_PUT),L"Enter",L"\u2715",L"A",L"B"},
            {lx(design::ITEM_TAKE),L"R",L"\u25A1",L"X",L"Y"},
        };
        SolidBrush line(Color(255,46,38,38));float ry=hy+24;
        for(const Row& r:rows){
            gr.FillRectangle(&line,x+20,ry-3,w-40,1.f);
            {   /* the action wraps to two lines in other languages */
                StringFormat wf; wf.SetLineAlignment(StringAlignmentCenter); wf.SetTrimming(StringTrimmingEllipsisWord);
                if(g_lang==LANG_AR)wf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
                SolidBrush tb(C_TEXT);gr.DrawString(r.what,-1,&body,RectF(ax,ry-1,170,36),&wf,&tb);
            }
            {SolidBrush div(Color(40,225,214,200));for(float dx:{kx-12,px-12,xx-12,sx-12})gr.FillRectangle(&div,dx,ry+3,1.f,28.f);}
            combo_line(gr,r.key,kx,ry,150,36,body,C_TEXT,26,3);
            combo_line(gr,r.ps,px,ry,192,36,body,C_TEXT,26,0);
            combo_line(gr,r.xb,xx,ry,192,36,body,C_TEXT,26,1);
            combo_line(gr,r.sw,sx,ry,w-(sx-x)-20,36,body,C_TEXT,26,2);
            ry+=36;
        }
    }
    /* The warning, short, in the SRT's amber. */
    RectF warn(x,y+254,w,40);
    SolidBrush wb(Color(235,38,30,22));gr.FillRectangle(&wb,warn);
    SolidBrush bar(Color(255,226,172,82));gr.FillRectangle(&bar,warn.X,warn.Y,3.f,warn.Height);
    {
        const std::wstring t=g_lang==LANG_AR?L"\u202B"+std::wstring(lx(design::ITEM_WARN))+L"\u202C":lx(design::ITEM_WARN);
        StringFormat sf;sf.SetAlignment(StringAlignmentNear);sf.SetLineAlignment(StringAlignmentCenter);
        SolidBrush tb(Color(255,226,190,130));gr.DrawString(t.c_str(),-1,&fsm,RectF(warn.X+18,warn.Y+3,warn.Width-32,warn.Height-6),&sf,&tb);
    }
    /* Infinite health and ammunition (cv_cheats.cpp), moved here from Patches. */
    float cy=warn.Y+warn.Height;
    bool any=false;for(int i=0;i<NPATCHES;i++)any=any||is_cheat(i);
    if(any){cy+=18;section(gr,T(S_ITEMS_CHEATS),x,cy,w,head);cy+=34;}
    for(int i=0;i<NPATCHES;i++) {
        if(!is_cheat(i))continue;
        patch_card(gr,x,cy,w,50,g.s.patch[i],true,ID_PATCH+i,T(k_patches[i].title),T(k_patches[i].desc),
                   T(k_patches[i].credit),false,body,fsm);
        cy+=56;
    }
    cy+=4;
    option_card(gr,x,cy,w,52,g.s.battle_unlocked,ID_BATTLE,
                cv_enhanced_text::get(g_lang,cv_enhanced_text::Battle),
                cv_enhanced_text::get(g_lang,cv_enhanced_text::BattleHelp),body,fsm);
    cy+=62;
    g_page_end=std::max(g_page_end,cy);
}

void draw_desempenho(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    float x = SIDE + 32.0f, y = 24;
    const float w = W - SIDE - 64.0f;
    section(gr, T(S_SH_TITLE), x, y, w, head);
    text(gr, T(S_SH_HINT), x, y + 34, fsm, C_DIM, StringAlignmentNear, w, 20);
    y += 66;
    text(gr,cv_shader_text::get(g_lang,cv_shader_text::Title),x,y,body,C_TEXT,StringAlignmentNear,260,30);
    dropdown(gr,RectF(x+270,y,w-270,30),cv_shader_text::get(g_lang,g.s.shader_compiler?cv_shader_text::FXC:cv_shader_text::DXC),ID_SHADER_COMPILER,body);
    {
        const std::wstring h = cv_shader_text::get(g_lang, cv_shader_text::Help);
        const std::wstring ht = g_lang == LANG_AR ? L"\u202B" + h + L"\u202C" : h;
        StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
        sf.SetTrimming(StringTrimmingEllipsisWord);
        if (g_lang == LANG_AR) sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
        SolidBrush db(C_DIM);
        gr.DrawString(ht.c_str(), -1, &fsm, RectF(x, y + 36, w, 38), &sf, &db);
    }
    y += 80;
    for (int i = 0; i < NSHADER_OPTS; i++) {
        option_card(gr, x, y, w, 66, g.s.shader_opt[i], ID_SHADER_OPT + i,
                    T(k_shader_opts[i].title), T(k_shader_opts[i].desc), body, fsm);
        y += 72;
    }
    g_page_end=std::max(g_page_end,y+16);
}

/* Mod input and extraction output are independent, using the selected region. */
fs::path texture_executable_directory() {
    wchar_t exe[MAX_PATH];GetModuleFileNameW(nullptr,exe,MAX_PATH);
    return fs::path(exe).parent_path();
}
std::wstring texture_game_code() {
    if(g.running)return GAME_CODE;
    const auto selected=folder_code();return version_of(selected)?selected:GAME_CODE;
}
fs::path tex_folder() {
    return cv_texture_paths::mod_folder(texture_executable_directory(),g.s.tex_dir);
}
fs::path tex_dump_folder() {
    return cv_texture_paths::dump_folder(texture_executable_directory(),g.s.tex_dump_dir,texture_game_code());
}
fs::path skin_folder() {
    return g.s.skin_dir.empty()?texture_executable_directory()/L"mods"/L"skins":fs::path(g.s.skin_dir);
}
int count_skins() {
    std::error_code ec;int n=0;
    for(const auto& e:fs::directory_iterator(skin_folder(),ec)){
        std::error_code e2;if(e.is_directory(e2)&&fs::is_regular_file(e.path()/L"skin.ini",e2))++n;
    }
    return n;
}
/* Ready-made skins ship as plain files in assets/skins-incluidas/<name>/ (skin.ini is stored as skin.cvskin so
 * that updaters of older versions, which skip .ini files and the mods folder, still deliver them). The
 * launcher copies each one into the skins folder once: never over a folder that exists, and not again after
 * the player deletes it (the names already copied are listed in .incluidas.txt). */
void install_included_skins() {
    if(!g.s.skin_dir.empty())return;
    std::error_code ec;
    const fs::path src=texture_executable_directory().parent_path()/L"assets"/L"skins-incluidas";
    if(!fs::is_directory(src,ec))return;
    const fs::path dst=skin_folder(),marker=dst/L".incluidas.txt",revision_file=dst/L".incluidas-rev.txt";
    fs::create_directories(dst,ec);if(ec)return;
    cv_retired_skins::remove_retired(src,dst);   /* skins that left the package */
    /* Each time the package improves the ready-made skins (lighter models, fixed textures) kRevision goes up and
     * the launcher replaces its own copies of them, so older installs get the new versions too. Only the folders
     * that ship in assets/skins-incluidas are replaced; every other skin and texture mod is left alone. */
    const int kRevision=6;
    int saved_revision=0;
    {std::ifstream in(revision_file,std::ios::binary);if(in)in>>saved_revision;}
    const bool refresh=saved_revision<kRevision;
    std::set<std::string> done;
    {std::ifstream in(marker,std::ios::binary);std::string line;while(std::getline(in,line)){while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();if(!line.empty())done.insert(line);}}
    std::vector<std::string> added;
    bool all_ok=true;
    for(const auto& e:fs::directory_iterator(src,ec)){
        std::error_code e2;if(!e.is_directory(e2)||cv_retired_skins::is_retired(e.path().filename()))continue;
        const std::string key=save_utf8(e.path().filename());
        if(!refresh&&done.count(key))continue;
        const fs::path target=dst/e.path().filename();
        if(refresh||!fs::exists(target,e2)){
            /* Copy to a side folder first, then swap, so a failure never leaves a half-written skin. */
            const fs::path side=dst/(e.path().filename().wstring()+L".novo");
            fs::remove_all(side,e2);
            bool ok=true;
            for(auto it=fs::recursive_directory_iterator(e.path(),e2);!e2&&it!=fs::recursive_directory_iterator();it.increment(e2)){
                std::error_code e3;if(!it->is_regular_file(e3))continue;
                fs::path rel=fs::relative(it->path(),e.path(),e3);if(e3)continue;
                if(rel.filename()==L"skin.cvskin")rel.replace_filename(L"skin.ini");
                fs::create_directories((side/rel).parent_path(),e3);
                fs::copy_file(it->path(),side/rel,fs::copy_options::overwrite_existing,e3);
                if(e3)ok=false;
            }
            if(e2||!ok){fs::remove_all(side,e2);all_ok=false;continue;}   /* try again next time */
            if(fs::exists(target,e2)){fs::remove_all(target,e2);if(e2){fs::remove_all(side,e2);all_ok=false;continue;}}
            fs::rename(side,target,e2);
            if(e2){fs::remove_all(side,e2);all_ok=false;continue;}
        }
        if(!done.count(key))added.push_back(key);
    }
    if(!added.empty()){std::ofstream out(marker,std::ios::binary|std::ios::app);for(const auto& n:added)out<<n<<"\n";}
    if(refresh&&all_ok){std::ofstream out(revision_file,std::ios::binary|std::ios::trunc);out<<kRevision<<"\n";}
}
fs::path tex_replacement_folder() {
    return cv_texture_paths::replacement_folder(tex_folder(),texture_game_code());
}
bool texture_folders_distinct(const fs::path& input,const fs::path& output) {
    if(!cv_texture_paths::same_folder(input,output))return true;
    MessageBoxW(g.hwnd,T(S_TEX_PATH_CONFLICT),L"Code: Veronica",MB_OK|MB_ICONINFORMATION);return false;
}
int count_png(const fs::path& dir, bool recurse, const fs::path& excluded = {})
{
    int n = 0; std::error_code ec;
    if (!recurse) {
        for (auto& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file(ec) && (_wcsicmp(e.path().extension().c_str(), L".png") == 0||_wcsicmp(e.path().extension().c_str(), L".dds") == 0)) n++;
        return n;
    }
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_directory(ec)) { if (_wcsicmp(it->path().filename().c_str(), L"dump") == 0 || (!excluded.empty() && cv_texture_paths::same_folder(it->path(),excluded))) it.disable_recursion_pending(); continue; }
        if ((_wcsicmp(it->path().extension().c_str(), L".png") == 0||_wcsicmp(it->path().extension().c_str(), L".dds") == 0)) n++;
    }
    return n;
}
ULONGLONG g_tex_scan_tick = 0;   /* when the texture folders were last counted */
void scan_tex_dir()
{
    std::error_code ec;
    g_tex_scan_tick = GetTickCount64();
    const auto root = tex_replacement_folder();
    g.tex_root_name = texture_game_code();
    g.tex_rep = count_png(root, true, tex_dump_folder());
    g.tex_dumped = count_png(tex_dump_folder(), false);
    g.skin_count = count_skins();
}

/* Player shortcuts in the game (not the developer captures F9/F12): the keys
 * from key_hook / the renderer, the controller chords from cv_launcher_controls. */
void draw_atalhos(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    float x = SIDE + 32.0f, y = 34;
    const float w = W - SIDE - 64.0f;
    section(gr, T(S_SC_TITLE), x, y, w, head);
    const float restore_y = y + 31;   /* "Restore keys", at the end of the hint's line */
    text(gr, T(S_SC_HINT), x, y + 32, fsm, C_DIM, StringAlignmentNear, w - 184, 20);
    y += 74;
    /* keyboard, PlayStation, Xbox and Switch side by side, whatever is connected */
    const float kx = x, px = x + 118, xx = x + 324, sx = x + 530, ax = x + 738, aw = w - 738;
    draw_label(gr, T(S_SC_COL_KEY), kx, y, 100, 20, *g_uf.idx, fsm, C_DIM, StringAlignmentNear, 1.5f);
    draw_label(gr, L"PlayStation", px, y, 190, 20, *g_uf.idx, fsm, C_DIM, StringAlignmentNear, 1.5f);
    draw_label(gr, L"Xbox", xx, y, 190, 20, *g_uf.idx, fsm, C_DIM, StringAlignmentNear, 1.5f);
    draw_label(gr, L"Nintendo Switch", sx, y, 190, 20, *g_uf.idx, fsm, C_DIM, StringAlignmentNear, 1.5f);
    draw_label(gr, T(S_SC_COL_ACTION), ax, y, aw, 20, *g_uf.idx, fsm, C_DIM, StringAlignmentNear, 1.5f);
    y += 26;
    wchar_t items[300], maps[300];
    swprintf(items, 300, T(S_SC_ITEMS), T(S_NAV_ITEMS));
    swprintf(maps, 300, T(S_SC_MAPS), T(S_NAV_ITEMS));
    namespace hk = cv_port_hotkeys;
    struct Row { int hotkey; const wchar_t* ps; const wchar_t* xb; const wchar_t* sw; const wchar_t* what; };   /* hotkey -1: Insert / F5, fixed */
    const Row rows[] = {
        { hk::TITLE, L"\nSelect+Start", L"\nBack+Start", L"\nMinus+Plus", T(S_SC_TITLE_RET) },
        { hk::MENU, L"L3", L"LS", L"LS", T(S_SC_MENU) },
        { hk::ITEMS, L"△", L"Y", L"X", items },
        { hk::MAPS, L"○", L"B", L"A", maps },
        { hk::SRT, L"✕", L"A", L"B", T(S_SC_SRT) },
        { hk::TEXTURES, L"□", L"X", L"Y", T(S_SC_TEX) },
        { hk::SHOT, L"R3", L"RS", L"RS", T(S_SC_SHOT) },
    };
    /* the keyboard keys are the player's: a click on one waits for the new key (Controls' capture), a moved key
     * gets a small button back to its default, and "Restore keys" puts them all back; controller chords never change */
    {
        bool moved = false; for (int i = 0; i < hk::COUNT; i++) moved |= g.s.hotkey[i] != hk::k_default[i];
        moved |= (g.s.ghost_key_toggle != VK_F3) || (g.s.ghost_key_mode != VK_F4) || (g.s.ghost_key_rerec != VK_F11) || (g.s.ghost_key_power != VK_OEM_PLUS);
        const float bw = 168;
        button(gr, RectF(x + w - bw, restore_y, bw, 26), hotkey_text::get(g_lang, hotkey_text::RestoreAll), ID_HOTKEY_RESTORE, fsm, false, moved);
    }
    struct Tip { RectF at; std::wstring t; } tip{};
    SolidBrush line(Color(255, 46, 38, 38));
    for (const Row& r : rows) {
        const float rh = (&r == rows) ? 72.0f : 56.0f;   /* F2 takes two lines of icons */
        gr.FillRectangle(&line, x, y - 4, w, 1.0f);
        if (r.hotkey < 0) combo_line(gr, L"Insert / F5", kx, y, 112, rh - 8, body, C_TEXT, 28, 3);
        else {
            const int id = r.hotkey, vk = g.s.hotkey[id];
            const float gs = 28, p = 2.0f * gs / 22, cy = y + (rh - 8 - gs) * 0.5f;
            if (g.cap == CAP_HOTKEY && g.cap_slot == id) {   /* waiting for the key */
                const RectF f(kx, cy - 3, 106, gs + 6);
                field(gr, f, false, true);
                text(gr, hotkey_text::get(g_lang, hotkey_text::Press), f.X + 8, f.Y, fsm, C_RED_HI, StringAlignmentNear, f.Width - 12, f.Height);
                hit(f.X, f.Y, f.Width, f.Height, ID_HOTKEY + id);
            } else {
                const std::wstring label = cv_key_cap_label(vk);
                const float cw = combo::cap_w(label, gs);
                const RectF cap(kx + p, cy, cw, gs);
                const bool hot = g.hover == ID_HOTKEY + id;
                if (hot) {   /* the key lifts: a warm wash and the red frame of the launcher's fields */
                    SolidBrush wash(Color(38, 214, 8, 46)); gr.FillRectangle(&wash, cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8);
                    Pen frame(C_RED, 1.5f); gr.DrawRectangle(&frame, cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8);
                    tip = { RectF(cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8), hotkey_text::get(g_lang, hotkey_text::ClickHint) };
                }
                cv_keycap::draw(gr, label, cap.X, cap.Y, cap.Width, cap.Height);
                hit(cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8, ID_HOTKEY + id);
                if (vk != hk::k_default[id]) {   /* moved: back to the default */
                    const RectF rb(cap.GetRight() + 10, cy + 2, 24, 24);
                    const bool rhot = g.hover == ID_HOTKEY_RESET + id;
                    button(gr, rb, L"", ID_HOTKEY_RESET + id, fsm);
                    Pen ap(rhot ? C_TEXT : C_DIM, 1.5f); ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound);
                    const float ccx = rb.X + 12, ccy = rb.Y + 12.5f, rr = 5.5f;
                    gr.DrawArc(&ap, ccx - rr, ccy - rr, 2 * rr, 2 * rr, -50.f, 280.f);
                    SolidBrush ah(rhot ? C_TEXT : C_DIM);
                    const PointF head[3] = { PointF(ccx + 1.5f, ccy - rr - 3.2f), PointF(ccx + 1.5f, ccy - rr + 3.2f), PointF(ccx - 3.0f, ccy - rr) };
                    gr.FillPolygon(&ah, head, 3);
                    if (rhot) {
                        wchar_t back[96]; swprintf(back, 96, hotkey_text::get(g_lang, hotkey_text::ResetOne), cv_key_cap_label(hk::k_default[id]).c_str());
                        tip = { rb, back };
                    }
                }
            }
        }
        combo_line(gr, std::wstring(L"R1+R2+L1+L2+") + r.ps, px, y, 186, rh - 8, body, C_TEXT, 25, 0);
        combo_line(gr, std::wstring(L"RB+RT+LB+LT+") + r.xb, xx, y, 186, rh - 8, body, C_TEXT, 25, 1);
        combo_line(gr, std::wstring(L"R+ZR+L+ZL+") + r.sw, sx, y, 186, rh - 8, body, C_TEXT, 25, 2);
        {   /* faint dividers between the keyboard, the three pads and the action */
            SolidBrush div(Color(40, 225, 214, 200));
            for (float dx : { px - 10, xx - 10, sx - 10, ax - 12 }) gr.FillRectangle(&div, dx, y + 2, 1.0f, rh - 12);
        }
        {   /* the action may take two lines in the narrower column */
            const std::wstring what = g_lang == LANG_AR ? L"\u202B" + std::wstring(r.what) + L"\u202C" : std::wstring(r.what);
            StringFormat sf; sf.SetLineAlignment(StringAlignmentCenter); sf.SetTrimming(StringTrimmingEllipsisWord);
            if (g_lang == LANG_AR) sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
            SolidBrush tb(C_TEXT); gr.DrawString(what.c_str(), -1, &fsm, RectF(ax, y - 4, aw, rh - 4), &sf, &tb);
        }
        y += rh;
    }
    /* Speedrun Ghost keyboard shortcuts (editable here and synced with Speedrun Tools tab) */
    {
        namespace gi = cv_ghost_i18n;
        struct GRow { int vk; int def_vk; int id; int rst_id; int cap_id; const wchar_t* what; };
        const GRow grows[] = {
            { g.s.ghost_key_toggle, VK_F3,  ID_GHOST_KEY_TOGGLE, ID_GHOST_KEY_TOGGLE_RST, CAP_GHOST_TOGGLE, gi::get(g_lang, gi::SC_GH_TOGGLE) },
            { g.s.ghost_key_mode,   VK_F4,  ID_GHOST_KEY_MODE,   ID_GHOST_KEY_MODE_RST,   CAP_GHOST_MODE,   gi::get(g_lang, gi::SC_GH_MODE)   },
            { g.s.ghost_key_rerec,  VK_F11, ID_GHOST_KEY_REREC,  ID_GHOST_KEY_REREC_RST,  CAP_GHOST_REREC,  gi::get(g_lang, gi::SC_GH_REREC)  },
            { g.s.ghost_key_power,  VK_OEM_PLUS, ID_GHOST_KEY_POWER, ID_GHOST_KEY_POWER_RST, CAP_GHOST_POWER, gi::get(g_lang, gi::SC_GH_POWER) },
        };
        for (const GRow& grw : grows) {
            const float rh = 52.0f;
            gr.FillRectangle(&line, x, y - 4, w, 1.0f);
            const float gs = 28, p = 2.0f * gs / 22, cy = y + (rh - 8 - gs) * 0.5f;
            if (g.cap == grw.cap_id) {
                const RectF f(kx, cy - 3, 106, gs + 6);
                field(gr, f, false, true);
                text(gr, hotkey_text::get(g_lang, hotkey_text::Press), f.X + 8, f.Y, fsm, C_RED_HI, StringAlignmentNear, f.Width - 12, f.Height);
                hit(f.X, f.Y, f.Width, f.Height, grw.id);
            } else {
                const std::wstring label = grw.vk > 0 ? cv_key_cap_label(grw.vk) : std::wstring(L"—");
                const float cw = grw.vk > 0 ? combo::cap_w(label, gs) : 42.f;
                const RectF cap(kx + p, cy, cw, gs);
                const bool hot = g.hover == grw.id;
                if (hot) {
                    SolidBrush wash(Color(38, 214, 8, 46)); gr.FillRectangle(&wash, cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8);
                    Pen frame(C_RED, 1.5f); gr.DrawRectangle(&frame, cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8);
                    tip = { RectF(cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8), hotkey_text::get(g_lang, hotkey_text::ClickHint) };
                }
                if (grw.vk > 0) cv_keycap::draw(gr, label, cap.X, cap.Y, cap.Width, cap.Height);
                else text(gr, L"—", cap.X, cap.Y, body, C_DIM, StringAlignmentCenter, cap.Width, cap.Height);
                hit(cap.X - 4, cap.Y - 4, cap.Width + 8, cap.Height + 8, grw.id);
                if (grw.vk != grw.def_vk) {
                    const RectF rb(cap.GetRight() + 10, cy + 2, 24, 24);
                    const bool rhot = g.hover == grw.rst_id;
                    button(gr, rb, L"", grw.rst_id, fsm);
                    Pen ap(rhot ? C_TEXT : C_DIM, 1.5f); ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound);
                    const float ccx = rb.X + 12, ccy = rb.Y + 12.5f, rr = 5.5f;
                    gr.DrawArc(&ap, ccx - rr, ccy - rr, 2 * rr, 2 * rr, -50.f, 280.f);
                    SolidBrush ah(rhot ? C_TEXT : C_DIM);
                    const PointF head[3] = { PointF(ccx + 1.5f, ccy - rr - 3.2f), PointF(ccx + 1.5f, ccy - rr + 3.2f), PointF(ccx - 3.0f, ccy - rr) };
                    gr.FillPolygon(&ah, head, 3);
                    if (rhot) {
                        wchar_t back[96]; swprintf(back, 96, hotkey_text::get(g_lang, hotkey_text::ResetOne), cv_key_cap_label(grw.def_vk).c_str());
                        tip = { rb, back };
                    }
                }
            }
            text(gr, L"—", px, y, fsm, C_DIM, StringAlignmentNear, 186, rh - 8);
            text(gr, L"—", xx, y, fsm, C_DIM, StringAlignmentNear, 186, rh - 8);
            text(gr, L"—", sx, y, fsm, C_DIM, StringAlignmentNear, 186, rh - 8);
            {
                SolidBrush div(Color(40, 225, 214, 200));
                for (float dx : { px - 10, xx - 10, sx - 10, ax - 12 }) gr.FillRectangle(&div, dx, y + 2, 1.0f, rh - 12);
            }
            {
                StringFormat sf; sf.SetLineAlignment(StringAlignmentCenter); sf.SetTrimming(StringTrimmingEllipsisWord);
                SolidBrush tb(C_TEXT); gr.DrawString(grw.what, -1, &fsm, RectF(ax, y - 4, aw, rh - 4), &sf, &tb);
            }
            y += rh;
        }
    }
    gr.FillRectangle(&line, x, y - 4, w, 1.0f);
    text(gr, T(S_SC_PAD_NOTE), x, y + 6, fsm, C_DIM, StringAlignmentNear, w, 22);
    text(gr, hotkey_text::get(g_lang, hotkey_text::KbNote), x, y + 28, fsm, C_DIM, StringAlignmentNear, w, 22);
    y += 56;
    if (!g.hk_error.empty()) {   /* the refused key, in the launcher's red */
        const RectF box(x, y, w, 34);
        SolidBrush bg(Color(40, 214, 8, 46)); gr.FillRectangle(&bg, box);
        SolidBrush bar(C_RED); gr.FillRectangle(&bar, box.X, box.Y, 3.f, box.Height);
        text(gr, g.hk_error, box.X + 14, box.Y, fsm, C_RED_HI, StringAlignmentNear, box.Width - 24, box.Height);
        y += 44;
    }
    g_page_end = std::max(g_page_end, y);
    if (!tip.t.empty()) {   /* over the row, beside what the pointer is on */
        StringFormat tf; tf.SetFormatFlags(StringFormatFlagsNoWrap);
        RectF m; gr.MeasureString(tip.t.c_str(), -1, &fsm, PointF(0, 0), &tf, &m);
        const RectF b(floorf(tip.at.GetRight() + 8), floorf(tip.at.Y + tip.at.Height * 0.5f - 13), ceilf(m.Width) + 28, 26);
        SolidBrush bg(Color(248, 14, 10, 11)); gr.FillRectangle(&bg, b);
        Pen bd(C_RED, 1); gr.DrawRectangle(&bd, b.X + .5f, b.Y + .5f, b.Width - 1, b.Height - 1);
        text(gr, tip.t, b.X, b.Y, fsm, C_TEXT, StringAlignmentCenter, b.Width, b.Height);
    }
}

void draw_mods(Graphics& gr, const Font& head, const Font& body, const Font& fsm)
{
    float x = SIDE + 32.0f, y = 24;
    const float w = W - SIDE - 64.0f;
    section(gr, T(S_MODS_TITLE), x, y, w, head);
    text(gr, T(S_MODS_HINT), x, y + 34, fsm, C_DIM, StringAlignmentNear, w, 20);
    y += 66;
    const auto extraction=cv_texture_export_status();
    if (g.tex_rep < 0 || g.tex_root_name != texture_game_code()) scan_tex_dir();
    wchar_t note[512];
    swprintf(note, 512, T(S_TEX_COUNT_FMT), g.tex_rep, g.tex_root_name.c_str());
    path_row(gr, x, y, T(S_TEX_FOLDER), tex_folder().wstring(), note, true, ID_TEX_BROWSE, ID_TEX_OPEN, body, fsm, 220);
    if(g.running)text(gr,T(S_TEX_MOD_RESTART),x+225,y+57,fsm,C_DIM,StringAlignmentNear,w-225,20);
    y += g.running?76:60;
    swprintf(note, 512, T(S_TEX_DUMP_COUNT_FMT), g.tex_dumped);
    path_row(gr, x, y, T(S_TEX_DUMP_FOLDER), tex_dump_folder().wstring(), note, true, extraction.running?-1:ID_TEX_DUMP_BROWSE, ID_TEX_DUMP_OPEN, body, fsm, 220);
    y += 60;
    {
        const wchar_t* skin_label[LANG_COUNT]={L"Pasta das skins",L"Skins folder",L"Carpeta de skins",L"スキンのフォルダー",L"Dossier des skins",L"Skin-Ordner",L"Cartella delle skin",L"Folder skinów",L"Skin klasörü",L"مجلد المظاهر",L"皮肤文件夹",L"스킨 폴더",L"Папка скинов"};
        const wchar_t* skin_count_fmt[LANG_COUNT]={L"%d skins encontradas",L"%d skins found",L"%d skins encontradas",L"%d 個のスキンが見つかりました",L"%d skins trouvés",L"%d Skins gefunden",L"%d skin trovate",L"Znaleziono skinów: %d",L"%d skin bulundu",L"تم العثور على %d من المظاهر",L"找到 %d 个皮肤",L"스킨 %d개 찾음",L"Найдено скинов: %d"};
        const wchar_t* skin_default[LANG_COUNT]={L"Usar a pasta padrão",L"Use default folder",L"Usar la carpeta predeterminada",L"既定のフォルダーを使う",L"Utiliser le dossier par défaut",L"Standardordner verwenden",L"Usa la cartella predefinita",L"Użyj folderu domyślnego",L"Varsayılan klasörü kullan",L"استخدام المجلد الافتراضي",L"使用默认文件夹",L"기본 폴더 사용",L"Папка по умолчанию"};
        swprintf(note, 512, skin_count_fmt[g_lang], g.skin_count);
        path_row(gr, x, y, skin_label[g_lang], skin_folder().wstring(), note, true, ID_SKIN_BROWSE, ID_SKIN_OPEN, body, fsm, 220);
        if(!g.s.skin_dir.empty())button(gr,RectF(x+655,y+34,198,26),skin_default[g_lang],ID_SKIN_DEFAULT,fsm,false,true);
        const wchar_t* skin_note[LANG_COUNT]={L"As skins mudam só a jogabilidade, não as cutscenes.",L"Skins change gameplay only, not cutscenes.",L"Las skins solo cambian el juego, no las cinemáticas.",L"スキンはゲームプレイ中のみ変わり、ムービーでは変わりません。",L"Les skins ne changent que le gameplay, pas les cinématiques.",L"Skins ändern nur das Gameplay, nicht die Zwischensequenzen.",L"Le skin cambiano solo il gameplay, non i filmati.",L"Skiny zmieniają tylko rozgrywkę, nie przerywniki filmowe.",L"Skin'ler yalnızca oynanışı değiştirir, ara sahneleri değil.",L"المظاهر تغيّر اللعب فقط، وليس المشاهد السينمائية.",L"皮肤只改变游戏过程，不影响过场动画。",L"스킨은 게임 플레이에만 적용되며 컷신에는 적용되지 않습니다.",L"Скины меняются только в игре, не в роликах."};
        text(gr,skin_note[g_lang],x+225,y+62,fsm,C_DIM,StringAlignmentNear,w-225,20);
        y += 88;
    }
    const wchar_t* format_labels[LANG_COUNT]={L"Formato de exportação",L"Export format",L"Formato de exportación",L"書き出し形式",L"Format d’exportation",L"Exportformat",L"Formato di esportazione",L"Format eksportu",L"Dışa aktarma biçimi",L"صيغة التصدير",L"导出格式",L"내보내기 형식",L"Формат экспорта"};
    text(gr,format_labels[g_lang],x,y+7,body,C_TEXT,StringAlignmentNear,230,28);
    button(gr,RectF(x+250,y,100,32),L"PNG",ID_TEX_FORMAT_PNG,body,!g.s.tex_dds,!extraction.running);
    button(gr,RectF(x+362,y,100,32),L"DDS",ID_TEX_FORMAT_DDS,body,g.s.tex_dds,!extraction.running);
    y+=44;
    option_card(gr, x, y, w, 68, g.s.tex_replace, ID_TEX_REPLACE, T(S_TEX_REPLACE_T), T(S_TEX_REPLACE_D), body, fsm);
    y += 74;
    option_card(gr, x, y, w, 68, g.s.tex_dump, ID_TEX_DUMP, T(S_TEX_DUMP_T), T(S_TEX_DUMP_D), body, fsm);
    y += 74;
    option_card(gr, x, y, w, 68, g.s.tex_dump_all, ID_TEX_ALL, T(S_TEX_ALL_T), T(S_TEX_ALL_D), body, fsm);
    y += 74;
    button(gr, RectF(x, y, 260, 30), T(extraction.running?S_TEX_ALL_CANCEL:S_TEX_ALL_START), ID_TEX_ALL_RUN,
           body, false, extraction.running||g.s.tex_dump_all);
    if(extraction.running||extraction.finished){
        wchar_t progress[300];swprintf(progress,300,T(S_TEX_ALL_PROGRESS),extraction.files,extraction.total,
            extraction.written,extraction.existing,extraction.unsupported,extraction.errors);
        text(gr,progress,x+276,y,fsm,C_DIM,StringAlignmentNear,w-276,36);
        y+=42;
        if(extraction.finished)text(gr,T(extraction.failed?S_TEX_ALL_FAILED:extraction.canceled?S_TEX_ALL_CANCELED:S_TEX_ALL_DONE),x,y,fsm,
            extraction.failed||extraction.errors?C_RED_HI:C_OK,StringAlignmentNear,w,40);
    }
    y += 40;
    y += shortcut_block(gr, x, y - 2, w, sx(cv_launcher_stats::SHORTCUT_INGAME), T(S_SC_TEX),
                        hk_key(cv_port_hotkeys::TEXTURES).c_str(), L"R1+R2+L1+L2+□", L"RB+RT+LB+LT+X", L"R+ZR+L+ZL+Y", body, fsm) + 8;
    const std::wstring howto = g_lang == LANG_AR ? L"\u202B" + std::wstring(T(S_TEX_HOWTO)) + L"\u202C" : T(S_TEX_HOWTO);
    StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
    SolidBrush hb(C_DIM);
    gr.DrawString(howto.c_str(), -1, &fsm, RectF(x, y, w, 170), &sf, &hb);   /* help + PS2 texture pack tip */
    g_page_end=std::max(g_page_end,y+170);
}

/* The page's scroll bar, at the window's right edge, and a fade above the
 * Jogar bar while more of the page is below. The Patches page keeps its own
 * list scrolling and always fits. */
void draw_page_scroll(Graphics& gr, int pi)
{
    const float max = std::max(0.0f, g_page_end + 24 - PAGE_BOTTOM);
    g.page_scroll_max[pi] = max;
    if (g.page_scroll[pi] > max) { g.page_scroll[pi] = std::floor(max); InvalidateRect(g.hwnd, NULL, FALSE); }
    g.page_track = g.page_thumb = RectF();
    if (max <= 0) return;
    const float sc = g.page_scroll[pi];
    if (sc < max) {
        LinearGradientBrush fade(PointF(0, PAGE_BOTTOM - 28), PointF(0, PAGE_BOTTOM + 1), Color(0, 8, 6, 7), Color(235, 8, 6, 7));
        gr.FillRectangle(&fade, (float)SIDE, PAGE_BOTTOM - 28, (float)(W - SIDE) - 22, 28.0f);
    }
    const float top = 8, track = PAGE_BOTTOM - 16, view = PAGE_BOTTOM;
    const float bar = std::max(40.0f, track * view / (view + max));
    /* 14 wide, and the clicks reach from the page's margin to the window's edge */
    g.page_track = RectF(W - 24.0f, top, 24.0f, track);
    g.page_thumb = RectF(W - 24.0f, top + (track - bar) * sc / max, 24.0f, bar);
    SolidBrush tb(Color(255, 36, 30, 30)); gr.FillRectangle(&tb, W - 18.0f, top, 14.0f, track);
    const bool hot = g.page_drag || g.hover == ID_PAGE_THUMB;
    SolidBrush th(hot ? C_RED : Color(255, 150, 134, 128));
    gr.FillRectangle(&th, W - 18.0f, g.page_thumb.Y, 14.0f, bar);
    hit(g.page_track.X, g.page_track.Y, g.page_track.Width, g.page_track.Height, ID_PAGE_TRACK);
    hit(g.page_thumb.X, g.page_thumb.Y, g.page_thumb.Width, g.page_thumb.Height, ID_PAGE_THUMB);
}

void page_scroll_to(float v)
{
    const int pi = g.page;
    v = std::round(std::clamp(v, 0.0f, g.page_scroll_max[pi]));   /* whole pixels: cached art copies 1:1 */
    if (v != g.page_scroll[pi]) { g.page_scroll[pi] = v; g.open_dd = -1; InvalidateRect(g.hwnd, NULL, FALSE); }
}
void page_drag_to(int mouse_y)
{
    const float room = g.page_track.Height - g.page_thumb.Height;
    if (room > 0) page_scroll_to((mouse_y - g.page_grab - g.page_track.Y) / room * g.page_scroll_max[g.page]);
}

/* ---------------------------------------------------------------- layers, letters and the frame
 * The window is composed from layers, all W x H, 32-bit, top-down:
 *   g_px_bg      the opaque plate (cover-fitted JPEG, or the castle), made once
 *   g_px_ui      the whole UI, drawn by paint() with GDI+ on a transparent layer (premultiplied)
 *   g_px_static  plate + UI, composed once per paint()
 *   frame        the DIB section the window shows: static + the drifting letters (+ PLAY's face)
 * The letters sit between plate and UI. A timer tick that only moves them does not touch GDI+ or
 * the UI: it copies g_px_static into the frame, blends ~125 small precomputed alpha masks
 * (22 letters x 4 sub-pixel phases, 24 x 24) under the UI's alpha, and blits. The PLAY wipe
 * redraws just that button's rectangle (280 x 50). Nothing is drawn while the window is hidden
 * or minimised, the game runs, or "Animated background" is off (the letters then stay as they were). */
const int MS = 24;   /* letter mask cell; the origin is column 12, the baseline row 18 */
struct Letter { float bx, y, A, P, ph, fs, fph; int c; bool bright; float lastK; };
std::vector<uint32_t> g_px_bg, g_px_ui, g_px_static, g_px_play;
Bitmap* g_bm_ui = nullptr;
HDC g_mem_dc = nullptr; HBITMAP g_dib = nullptr, g_dib_old = nullptr; uint32_t* g_px_frame = nullptr;
bool g_bg_dirty = true, g_static_ok = false;
std::vector<Letter> g_letters;
uint8_t g_masks[22][4][MS * MS];
uint32_t g_lcg = 5;
double g_letter_t = 3.0;
ULONGLONG g_anim_last = 0;
float g_wipe_drawn = -1; bool g_wipe_drawn_gray = false;
const char k_letter_set[] = "ABCDEFGHIKLMNOPRSTUVWY";

double lcg_next() { g_lcg = g_lcg * 1664525u + 1013904223u; return g_lcg / 4294967296.0; }
int lcg_pick() { return int(std::floor(lcg_next() * 22)); }

void letters_build()
{
    g_letters.clear(); g_lcg = 5;
    for (int row = 0; row < 9; row++) {
        double x = 20 + lcg_next() * 40;
        while (x < W + 20) {
            Letter o{};
            o.bx = float(x); o.y = float(38 + row * 97 + (lcg_next() - .5) * 6); o.c = lcg_pick();
            o.A = float(8 + lcg_next() * 26); o.P = float(18 + lcg_next() * 24); o.ph = float(lcg_next() * 6.28);
            o.fs = float(.08 + lcg_next() * .12); o.fph = float(lcg_next() * 6.28); o.bright = lcg_next() < .07; o.lastK = 1;
            g_letters.push_back(o);
            x += 70 + lcg_next() * 75;
        }
    }
    const wchar_t* cn_ = cond_family_name();
    const wchar_t* const cands[] = { L"Bahnschrift Light SemiCondensed", L"Bahnschrift Light", cn_ ? cn_ : family(false, LANG_EN) };
    const wchar_t* pick_name = cands[2];
    for (const wchar_t* c : { cands[0], cands[1] }) { FontFamily t(c); if (t.IsAvailable()) { pick_name = c; break; } }
    FontFamily fam(pick_name, ui_fc(pick_name));
    const int style = fam.IsStyleAvailable(FontStyleRegular) ? FontStyleRegular : FontStyleBold;
    Font f(&fam, 15, style, UnitPixel);
    const float asc = f.GetSize() * fam.GetCellAscent(style) / fam.GetEmHeight(style);
    StringFormat tf(StringFormat::GenericTypographic()); tf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    SolidBrush white(Color(255, 255, 255, 255));
    memset(g_masks, 0, sizeof g_masks);
    for (int li = 0; li < 22; li++) for (int ph = 0; ph < 4; ph++) {
        Bitmap bm(MS, MS, PixelFormat32bppPARGB);
        Graphics g2(&bm); g2.Clear(Color(0, 0, 0, 0)); g2.SetTextRenderingHint(TextRenderingHintAntiAlias);
        const wchar_t ch = wchar_t(k_letter_set[li]); RectF m;
        g2.MeasureString(&ch, 1, &f, PointF(0, 0), &tf, &m);
        g2.DrawString(&ch, 1, &f, PointF(12 + ph / 4.f - m.Width / 2, 18 - asc), &tf, &white);
        BitmapData bd{}; Rect lr(0, 0, MS, MS);
        if (bm.LockBits(&lr, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok) {
            for (int j = 0; j < MS; j++) { const uint32_t* row = (const uint32_t*)((const BYTE*)bd.Scan0 + j * bd.Stride); for (int i = 0; i < MS; i++) g_masks[li][ph][j * MS + i] = uint8_t(row[i] >> 24); }
            bm.UnlockBits(&bd);
        }
    }
}

bool ensure_surfaces()
{
    if (g_bm_ui && g_mem_dc && g_dib) return true;
    const size_t n = size_t(W) * H;
    g_px_bg.assign(n, 0xFF000000u); g_px_ui.assign(n, 0); g_px_static.assign(n, 0xFF000000u);
    delete g_bm_ui; g_bm_ui = new Bitmap(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)g_px_ui.data());
    if (g_bm_ui->GetLastStatus() != Ok) { delete g_bm_ui; g_bm_ui = nullptr; return false; }
    HDC sdc = GetDC(NULL);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    g_dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    g_mem_dc = CreateCompatibleDC(sdc);
    ReleaseDC(NULL, sdc);
    if (!g_dib || !g_mem_dc || !bits) return false;
    g_px_frame = (uint32_t*)bits; g_dib_old = (HBITMAP)SelectObject(g_mem_dc, g_dib);
    letters_build();
    g_bg_dirty = true;
    return true;
}
void release_surfaces()
{
    if (g_mem_dc) { if (g_dib_old) SelectObject(g_mem_dc, g_dib_old); DeleteDC(g_mem_dc); g_mem_dc = nullptr; }
    if (g_dib) { DeleteObject(g_dib); g_dib = nullptr; }
    g_px_frame = nullptr; delete g_bm_ui; g_bm_ui = nullptr;
    delete g_plate; g_plate = nullptr;
}

/* The plate, scaled to cover the whole window (cropped, centred); the castle when the plate is missing. */
void render_bg()
{
    if (!g_bg_dirty) return;
    g_bg_dirty = false;
    Bitmap bm(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)g_px_bg.data());
    Graphics gr(&bm);
    gr.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    gr.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush base(C_BG); gr.FillRectangle(&base, 0, 0, W, H);
    if (g_plate && g_plate->GetWidth() && g_plate->GetHeight()) {
        const float pw = float(g_plate->GetWidth()), ph = float(g_plate->GetHeight());
        const float sc = std::max(W / pw, H / ph), dw = pw * sc, dh = ph * sc;
        ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY);
        gr.DrawImage(g_plate, RectF((W - dw) / 2, (H - dh) / 2, dw, dh), 0, 0, pw, ph, UnitPixel, &ia);
    } else if (g.castle) {
        image_fit(gr, g.castle, RectF(float(SIDE), 0, float(W - SIDE), PAGE_BOTTOM), true);
        SolidBrush shade(Color(195, 12, 13, 16)); gr.FillRectangle(&shade, float(SIDE), 0.f, float(W - SIDE), PAGE_BOTTOM);
    }
    {   /* a dark veil over the page area keeps text readable over the rock */
        SolidBrush veil(Color(89, 8, 6, 7)); gr.FillRectangle(&veil, float(SIDE), 0.f, float(W - SIDE), float(H));
    }
    for (auto& p : g_px_bg) p |= 0xFF000000u;
}

/* plate + UI (premultiplied) -> g_px_static; every pixel opaque */
void compose_static()
{
    const size_t n = size_t(W) * H;
    const uint32_t* bg = g_px_bg.data(); const uint32_t* ui = g_px_ui.data(); uint32_t* out = g_px_static.data();
    for (size_t i = 0; i < n; i++) {
        const uint32_t u = ui[i], a = u >> 24;
        if (a == 0) { out[i] = bg[i]; continue; }
        if (a == 255) { out[i] = u; continue; }
        const uint32_t b = bg[i], inv = 255 - a;
        const uint32_t r = std::min(255u, (((b >> 16) & 255) * inv + 127) / 255 + ((u >> 16) & 255));
        const uint32_t gg = std::min(255u, (((b >> 8) & 255) * inv + 127) / 255 + ((u >> 8) & 255));
        const uint32_t bl = std::min(255u, ((b & 255) * inv + 127) / 255 + (u & 255));
        out[i] = 0xFF000000u | (r << 16) | (gg << 8) | bl;
    }
    g_static_ok = true;
}

/* The letters over the frame (which holds the static composite), under the UI's alpha. */
void letters_blend(bool advance)
{
    for (Letter& o : g_letters) {
        const double Ts = g_letter_t;
        const float k = float((std::sin(Ts * o.fs * 6.28 + o.fph) + 1) / 2);
        if (advance) { if (k < .03f && o.lastK >= .03f) o.c = lcg_pick(); o.lastK = k; }
        const float a = (o.bright ? .25f + .4f * k : .06f + .2f * k) * .7f;   /* calmer: 30% less than the first look */
        const int A8 = int(a * 255 + .5f);
        const float xs = o.bx + o.A * float(std::sin(Ts * 6.28 / o.P + o.ph));
        const int ix = int(std::floor(xs)), phase = std::min(3, int((xs - ix) * 4)), yr = int(std::floor(o.y + .5f));
        const int cr = o.bright ? 225 : 175, cg = o.bright ? 215 : 165, cb = o.bright ? 210 : 165;
        const uint8_t* mask = g_masks[o.c][phase];
        const int x0 = ix - 12, y0 = yr - 18;
        for (int j = 0; j < MS; j++) {
            const int py = y0 + j; if (py < 0 || py >= H) continue;
            for (int i = 0; i < MS; i++) {
                const int m = mask[j * MS + i]; if (!m) continue;
                const int px = x0 + i; if (px < 0 || px >= W) continue;
                const size_t at = size_t(py) * W + px;
                const uint32_t u = g_px_ui[at], ua = u >> 24;
                if (ua == 255) continue;
                const int ea = (m * A8 + 127) / 255;
                const uint32_t b = g_px_bg[at];
                const int br = (b >> 16) & 255, bgc = (b >> 8) & 255, bb = b & 255;
                const int lr = br + ((cr - br) * ea) / 255, lg = bgc + ((cg - bgc) * ea) / 255, lb = bb + ((cb - bb) * ea) / 255;
                const uint32_t inv = 255 - ua;
                const uint32_t r = std::min(255u, (lr * inv + 127) / 255 + ((u >> 16) & 255));
                const uint32_t gg = std::min(255u, (lg * inv + 127) / 255 + ((u >> 8) & 255));
                const uint32_t bl = std::min(255u, (lb * inv + 127) / 255 + (u & 255));
                g_px_frame[at] = 0xFF000000u | (r << 16) | (gg << 8) | bl;
            }
        }
    }
}

bool play_rect(RECT* rc)
{
    if (!g_play.valid || !g_play.dynamic) return false;
    rc->left = std::max(0, int(floorf(g_play.r.X + .5f))); rc->top = std::max(0, int(floorf(g_play.r.Y + .5f)));
    rc->right = std::min<int>(W, int(floorf(g_play.r.X + g_play.r.Width + .5f))); rc->bottom = std::min<int>(H, int(floorf(g_play.r.Y + g_play.r.Height + .5f)));
    return rc->right > rc->left && rc->bottom > rc->top;
}
/* PLAY's face (opaque) at the current wipe position, drawn small and copied over the frame. */
void play_blit()
{
    RECT rc;
    if (!play_rect(&rc)) return;
    const int w = rc.right - rc.left, h = rc.bottom - rc.top;
    g_px_play.assign(size_t(w) * h, 0);
    {
        Bitmap bm(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)g_px_play.data());
        Graphics gr(&bm);
        gr.SetSmoothingMode(SmoothingModeAntiAlias); gr.SetTextRenderingHint(TextRenderingHintAntiAlias);
        gr.TranslateTransform(float(-rc.left), float(-rc.top));
        play_face_draw(gr, g_play.r, g_play.label, true);
    }
    for (int j = 0; j < h; j++) {
        const uint32_t* s = &g_px_play[size_t(j) * w]; uint32_t* d = &g_px_frame[size_t(rc.top + j) * W + rc.left];
        for (int i = 0; i < w; i++) {
            const uint32_t u = s[i], a = u >> 24;
            if (a == 255) { d[i] = u; continue; }
            if (a == 0) continue;
            const uint32_t inv = 255 - a, b = d[i];
            const uint32_t r = std::min(255u, (((b >> 16) & 255) * inv + 127) / 255 + ((u >> 16) & 255));
            const uint32_t gg = std::min(255u, (((b >> 8) & 255) * inv + 127) / 255 + ((u >> 8) & 255));
            const uint32_t bl = std::min(255u, ((b & 255) * inv + 127) / 255 + (u & 255));
            d[i] = 0xFF000000u | (r << 16) | (gg << 8) | bl;
        }
    }
    g_wipe_drawn = g_wipe.q; g_wipe_drawn_gray = g_wipe.gray;
}
/* only == null: the whole frame (static + letters + PLAY); else just that rectangle (the PLAY wipe). */
void compose_frame(const RECT* only, bool advance)
{
    if (!g_static_ok || !g_px_frame) return;
    if (!only) { memcpy(g_px_frame, g_px_static.data(), size_t(W) * H * 4); letters_blend(advance); }
    else for (int y = only->top; y < only->bottom; y++) memcpy(&g_px_frame[size_t(y) * W + only->left], &g_px_static[size_t(y) * W + only->left], size_t(only->right - only->left) * 4);
    play_blit();
}
void present(HDC hdc, const RECT* only)
{
    if (!g_mem_dc || !g_static_ok) return;
    RECT cl{}; GetClientRect(g.hwnd, &cl);
    if (cl.right == W && cl.bottom == H) {   /* 1:1, no resampling */
        if (only) BitBlt(hdc, only->left, only->top, only->right - only->left, only->bottom - only->top, g_mem_dc, only->left, only->top, SRCCOPY);
        else BitBlt(hdc, 0, 0, W, H, g_mem_dc, 0, 0, SRCCOPY);
    } else if (cl.right > 0 && cl.bottom > 0) {
        SetStretchBltMode(hdc, HALFTONE); SetBrushOrgEx(hdc, 0, 0, NULL);
        StretchBlt(hdc, 0, 0, cl.right, cl.bottom, g_mem_dc, 0, 0, W, H, SRCCOPY);
    }
}
/* The 30 ms timer: moves the letters (about 30 fps) and the PLAY wipe, straight to the window. */
void anim_tick()
{
    if (!g.hwnd || !g_static_ok) return;
    const bool visible = IsWindowVisible(g.hwnd) && !IsIconic(g.hwnd);
    if (!visible) { g_anim_last = 0; return; }
    const ULONGLONG now = GetTickCount64();
    wipe_sync(now);
    bool letters = false;
    if (g.s.anim_bg && !g.running && !g_letters.empty()) {
        if (!g_anim_last) g_anim_last = now;
        if (now - g_anim_last >= 33) { g_letter_t += double(std::min<ULONGLONG>(now - g_anim_last, 100)) / 1000.0; g_anim_last = now; letters = true; }
    } else g_anim_last = 0;
    RECT rc;
    const bool wipe = play_rect(&rc) && (g_wipe.q != g_wipe_drawn || g_wipe.gray != g_wipe_drawn_gray);
    if (!letters && !wipe) return;
    HDC dc = GetDC(g.hwnd);
    if (!dc) return;
    if (letters) { compose_frame(nullptr, true); present(dc, nullptr); }
    else { compose_frame(&rc, false); present(dc, &rc); }
    ReleaseDC(g.hwnd, dc);
}

void paint(HDC hdc)
{
    if (!ensure_surfaces()) return;
    ui_fonts_build();
    render_bg();
    g_play.valid = false; g_play_static = upd_modal() || g.open_dd >= 0;
    Graphics gr(g_bm_ui);
    gr.Clear(Color(0, 0, 0, 0));   /* the UI layer is transparent: the plate and the letters show through */
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    gr.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);   /* crisp ClearType text across the opaque launcher backbuffer */
    gr.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.hits.clear();

    const wchar_t* sans_name = family(false, g_lang);
    FontFamily serif(family(true, g_lang)), sans(sans_name, ui_fc(sans_name));
    Font fTitle(&serif, 22, FontStyleBold, UnitPixel), fTitle2(&serif, 17, FontStyleBold, UnitPixel);
    Font fNav(&sans, 16, FontStyleRegular, UnitPixel), fHead(&serif, 18, FontStyleRegular, UnitPixel);
    Font fBody(&sans, 15, FontStyleRegular, UnitPixel), fSmall(&sans, 13, FontStyleRegular, UnitPixel);
    Font fCode(&serif, 18, FontStyleBold, UnitPixel), fBig(&serif, 22, FontStyleBold, UnitPixel);
    Font fCol(&serif, 15, FontStyleBold, UnitPixel);

    const int pi = g.page;
    g_in_page = true; g_page_dy = g.page_scroll[pi]; g_page_end = 0;
    gr.SetClip(RectF((float)SIDE, 0.0f, (float)(W - SIDE), PAGE_BOTTOM));
    gr.TranslateTransform(0, -g_page_dy);
    if (g.page == P_INICIO) draw_inicio(gr, fHead, fBody, fCode, fSmall);
    else if (g.page == P_HUD) draw_hud_page(gr,fHead,fBody,fSmall);
    else if (g.page == P_JOGO) draw_jogo(gr, fHead, fBody, fSmall);
    else if (g.page == P_SAVES) draw_saves(gr, fHead, fBody, fSmall);
    else if (g.page == P_CONTROLES) draw_controles(gr, fHead, fBody, fSmall, fCol);
    else if (g.page == P_ATALHOS) draw_atalhos(gr, fHead, fBody, fSmall);
    else if (g.page == P_PATCHES) draw_patches(gr, fHead, fBody, fSmall);
    else if (g.page == P_DESEMPENHO) draw_desempenho(gr, fHead, fBody, fSmall);
    else if (g.page == P_MODS) draw_mods(gr, fHead, fBody, fSmall);
    else if (g.page == P_TROPHIES) draw_trophies(gr,fHead,fBody,fSmall);
    else if (g.page == P_SRT) draw_srt(gr, fHead, fBody, fSmall);
    else if (g.page == P_INVENTARIO) draw_inventario(gr, fHead, fBody, fSmall);
    else if (g.page == P_PERF_OV) draw_overlay(gr, fHead, fBody, fSmall);
    else if (g.page == P_LOG) draw_log(gr, fHead, fBody, fSmall);
    else draw_avancado(gr, fHead, fBody, fSmall);
    gr.ResetTransform(); gr.ResetClip();
    g_in_page = false; g_page_dy = 0;
    draw_page_scroll(gr, pi);
    draw_sidebar(gr, fTitle, fTitle2, fNav, fSmall);
    draw_play(gr, fBig, fSmall);
    draw_update_card(gr, fBody, fSmall);
    if (upd_modal()) { g.open_dd = -1; draw_update_dialog(gr, fTitle, fBody, fSmall); }

    /* open dropdown list on top */
    if (g.open_dd >= 0) {
        std::vector<std::wstring> items; std::vector<int> item_lang; int sel = 0;
        const float x=g_dd_anchor.X,bw=g_dd_anchor.Width;float y=g_dd_anchor.Y+g_dd_anchor.Height;
        if (g.open_dd == ID_DD_MODE) { for (int i = 0; i < 3; i++) items.push_back(mode_name(i)); sel = g.s.mode; }
        else if (g.open_dd == ID_DD_MONITOR) {
            auto mons = list_monitors();
            sel = 0;
            for (int i = 0; i < int(mons.size()); i++) {
                items.push_back(mons[i].label);
                if (!g.s.monitor.empty() && _wcsicmp(mons[i].device.c_str(), g.s.monitor.c_str()) == 0) sel = i;
            }
        }
        else if(g.open_dd==ID_DD_TROPHY_CORNER){for(int i=0;i<4;i++)items.push_back(T(S_SRT_TL+i));sel=g.s.trophy_corner;}
        else if(g.open_dd==ID_DD_TROPHY_FILTER){items={trophy_text(tt::All),trophy_text(tt::Unlocked),trophy_text(tt::Locked)};sel=trophy_filter;}
        else if (g.open_dd == ID_DD_RES) { for (int i = 0; i < 5; i++) items.push_back(res_name(i)); sel = g.s.res; }
        else if (g.open_dd == ID_DD_AA) { for (int i = 0; i < 3; i++) items.push_back(aa_name(i)); sel = g.s.aa; }
        else if (g.open_dd == ID_DD_RENDERER) { for (int i = 0; i < 2; i++) items.push_back(renderer_name(i)); sel = g.s.renderer; }
        else if(g.open_dd==ID_DD_POSE_DEVICE){for(int i=0;i<2;i++)items.push_back(pose_device_name(i));sel=g.s.pose_device;}
        else if (g.open_dd == ID_DD_FPS) {
            const int start_i = (g.running && g.applied_fps >= 1) ? 1 : 0;
            for (int i = start_i; i < FPS_COUNT; i++) items.push_back(fps_name(i));
            sel = std::clamp(g.s.fps, start_i, FPS_COUNT - 1) - start_i;
        }
        else if (g.open_dd == ID_DD_GAME_TEXT) {items=game_text_choices(g.s.region_selected!=2);sel=cv_original_language::text_entry(g.s.original_language,g.s.game_text_ptbr,g.s.region_selected!=2);}
        else if (g.open_dd == ID_DD_ORIGINAL_LANGUAGE) {items={k_original_language_text[g_lang][1],k_lang_name[LANG_DE],k_original_language_text[g_lang][3]};sel=g.s.original_language;}
        else if(g.open_dd==ID_DD_MANUAL_RELOAD){items={cv_enhanced_text::get(g_lang,cv_enhanced_text::Off),cv_enhanced_text::get(g_lang,cv_enhanced_text::On)};sel=g.s.manual_reload?1:0;}
        else if(g.open_dd>=ID_QUICK_SLOT&&g.open_dd<ID_QUICK_SLOT+4){const auto choices=quick_item_choices();sel=0;for(int i=0;i<int(choices.size());i++){items.push_back(quick_item_label(choices[i]));if(choices[i]==g.s.quick.items[g.open_dd-ID_QUICK_SLOT])sel=i;}}
        else if(g.open_dd==ID_SHADER_COMPILER){items={cv_shader_text::get(g_lang,cv_shader_text::DXC),cv_shader_text::get(g_lang,cv_shader_text::FXC)};sel=g.s.shader_compiler;}
        else if(g.open_dd==ID_DD_COMBAT_HUD){items={cv_enhanced_text::get(g_lang,cv_enhanced_text::Off),cv_enhanced_text::get(g_lang,cv_enhanced_text::On)};sel=g.s.combat_hud?1:0;}
        else if (g.open_dd == ID_DD_SHARP) { for (int i = 0; i <= 10; i++) items.push_back(sharp_name(i)); sel = g.s.sharpness / 10; }
        else if (g.open_dd == ID_DD_SRT_ENEMIES) { for(int i=0;i<=5;i++)items.push_back(srt_enemy_value(i));items.push_back(T(S_SRT_ALL));sel=g.s.srt_enemies==99?6:g.s.srt_enemies; }
        else if (g.open_dd == ID_DD_SRT_CORNER) {for(int i=0;i<4;i++)items.push_back(T(S_SRT_TL+i));sel=g.s.srt_corner;}
        else if (g.open_dd == ID_DD_SRT_INVPOS) { items = { T(S_SRT_INV_SIDE), T(S_SRT_INV_BELOW) }; sel = g.s.srt_inventory_below; }
        else if (g.open_dd == ID_DD_SRT_WINDOW) { items = { T(S_SRT_IN_GAME), T(S_SRT_IN_WINDOW) }; sel = g.s.srt_window; }
        else if (g.open_dd == ID_DD_SRT_BOSSBAR) { items = { T(S_SRT_BOSS_PANEL), T(S_SRT_BOSS_TOP), T(S_SRT_BOSS_BOTTOM) }; sel = g.s.srt_boss_bar; }
        else if (g.open_dd == ID_DD_GHOST_MODE) {
            items = { cv_ghost_i18n::get(g_lang, cv_ghost_i18n::GH_MODE_RUN),
                      cv_ghost_i18n::get(g_lang, cv_ghost_i18n::GH_MODE_PRAC) };
            sel = g.s.ghost_practice ? 1 : 0;
        }
        else if (g.open_dd == ID_DD_GHOST_CORNER) { for (int i = 0; i < 4; i++) items.push_back(T(S_SRT_TL + i)); sel = g.s.ghost_corner; }
        else if (g.open_dd == ID_DD_GHOST_FIGURE || g.open_dd == ID_DD_GHOST_TRAIL) {
            const bool fig = g.open_dd == ID_DD_GHOST_FIGURE;
            for (int i = 0; i < 3; i++) items.push_back(cv_ghost_i18n::get(g_lang, cv_ghost_i18n::Id((fig ? cv_ghost_i18n::GH_FIG_LINES : cv_ghost_i18n::GH_TRAIL_THIN) + i)));
            sel = fig ? g.s.ghost_figure : g.s.ghost_trail;
        }
        else if (g.open_dd == ID_DD_GHOST_ROWS) {
            items = { cv_ghost_i18n::get(g_lang, cv_ghost_i18n::GH_ROWS_NONE), L"2", L"4", L"6", L"8" };
            static constexpr int rv[] = { 0, 2, 4, 6, 8 };
            sel = 2; for (int i = 0; i < 5; i++) if (rv[i] == g.s.ghost_rows) sel = i;
        }
        else if (g.open_dd == ID_DD_OV_CORNER) { for (int i = 0; i < 4; i++) items.push_back(T(S_SRT_TL + i)); sel = g.s.overlay_corner; }
        else if (g.open_dd == ID_DD_OV_LAYOUT) { items = { T(S_OV_ROW), T(S_OV_COLUMN) }; sel = g.s.overlay_layout; }
        else if (g.open_dd == ID_DD_OV_SIZE) { items = { lx(design::OV_SMALL), lx(design::OV_MEDIUM), lx(design::OV_LARGE) }; sel = g.s.overlay_size; }
        else if (g.open_dd == ID_DD_OV_BG) { items = { lx(design::OV_BG_BOX), lx(design::OV_BG_TEXT) }; sel = g.s.overlay_text_only; }
        else if (g.open_dd == ID_DD_CURSOR) { for (int i = 0; i < cv_custom_cursor::STYLE_COUNT; i++) items.push_back(cv_custom_cursor::option_name(g_lang, i)); sel = cv_custom_cursor::clamp_style(g.s.custom_cursor); }
        else if (g.open_dd == ID_DD_SRT_LANGUAGE) {
            items={T(S_SRT_FOLLOW),k_lang_name[LANG_EN],k_lang_name[LANG_PT]};item_lang={g_lang,LANG_EN,LANG_PT};
            for(int lang=2;lang<LANG_COUNT;lang++) {items.push_back(k_lang_name[lang]);item_lang.push_back(lang);}
            sel=g.s.srt_language;
        }
        else {   /* Sistema, then each language in its own name and script */
            items.push_back(T(S_LANG_SYSTEM)); item_lang.push_back(g_lang);
            for (int i = 0; i < LANG_COUNT; i++) {
                items.push_back(k_lang_name[k_lang_order[i]]); item_lang.push_back(k_lang_order[i]);
                if (k_lang_order[i] == g_lang_pick) sel = i + 1;
            }
        }
        const int n = (int)items.size(), vis = std::min(n, DD_VISIBLE);
        if(y+vis*28>H-12)y=std::max(12.f,g_dd_anchor.Y-vis*28.f);
        g.dd_scroll = std::max(0, std::min(g.dd_scroll, n - vis));
        const bool scroll = n > vis;
        const float iw = scroll ? bw - 16 : bw;
        RectF box(x, y, bw, vis * 28.0f);
        SolidBrush lb(Color(250, 17, 13, 14)); gr.FillRectangle(&lb, box);
        /* remove underlying hits so clicks land on the list */
        g.hits.clear();
        hit(box.X, box.Y, box.Width, box.Height, ID_DD_LIST);
        for (int r = 0; r < vis; r++) {
            const int i = g.dd_scroll + r;
            RectF ir(x, y + r * 28.0f, iw, 28);
            bool hot = g.hover == ID_DD_ITEM + i;
            if (hot || i == sel) {
                SolidBrush hb(hot ? Color(96, 214, 8, 46) : Color(52, 214, 8, 46)); gr.FillRectangle(&hb, ir);
                SolidBrush rb(C_RED); gr.FillRectangle(&rb, ir.X, ir.Y, 2.f, ir.Height);
            }
            if (!item_lang.empty()) {
                const wchar_t* in_ = family(false, item_lang[i]); FontFamily ff(in_, ui_fc(in_)); Font f(&ff, 15, FontStyleRegular, UnitPixel);
                text(gr, items[i], ir.X + 8, ir.Y, f, C_TEXT, StringAlignmentNear, ir.Width - 12, ir.Height);
            } else
                text(gr, items[i], ir.X + 8, ir.Y, fBody, C_TEXT, StringAlignmentNear, ir.Width - 12, ir.Height);
            hit(ir.X, ir.Y, ir.Width, ir.Height, ID_DD_ITEM + i);
        }
        if (scroll) {   /* scroll bar: arrows at the ends, a thumb between */
            const float sx = x + bw - 16, top = y, bot = y + vis * 28.0f;
            SolidBrush tb(Color(255, 26, 22, 22)); gr.FillRectangle(&tb, sx, top, 16.0f, bot - top);
            SolidBrush ab(C_DIM), ah(C_TEXT);
            PointF up[3] = { PointF(sx + 4, top + 11), PointF(sx + 12, top + 11), PointF(sx + 8, top + 5) };
            PointF dn[3] = { PointF(sx + 4, bot - 11), PointF(sx + 12, bot - 11), PointF(sx + 8, bot - 5) };
            gr.FillPolygon(g.hover == ID_DD_UP ? &ah : &ab, up, 3);
            gr.FillPolygon(g.hover == ID_DD_DOWN ? &ah : &ab, dn, 3);
            hit(sx, top, 16, 16, ID_DD_UP);
            hit(sx, bot - 16, 16, 16, ID_DD_DOWN);
            const float track = (bot - top) - 32, th = std::max(20.0f, track * vis / n);
            const float ty = top + 16 + (track - th) * g.dd_scroll / (float)(n - vis);
            g.dd_track = RectF(sx, top + 16, 16.0f, track);
            g.dd_thumb = RectF(sx, ty, 16.0f, th);
            g.dd_scroll_max = n - vis;
            const bool dd_hot = g.dd_drag || g.hover == ID_DD_THUMB;
            SolidBrush thumb(dd_hot ? Color(255, 138, 124, 120) : Color(255, 90, 80, 78));
            gr.FillRectangle(&thumb, sx + 4, ty, 8.0f, th);
            hit(sx, top + 16, 16, track, ID_DD_TRACK);
            hit(sx, ty, 16, th, ID_DD_THUMB);
        } else {
            g.dd_scroll_max = 0;
            g.dd_drag = false;
        }
        Pen lp(Color(110, 225, 214, 200), 1); gr.DrawRectangle(&lp, box.X, box.Y, box.Width - 1, box.Height - 1);
    }

    wipe_sync(GetTickCount64());
    compose_static();
    compose_frame(nullptr, false);
    present(hdc, nullptr);
}

int hit_at(int x, int y)
{
    for (auto it = g.hits.rbegin(); it != g.hits.rend(); ++it)
        if (it->r.Contains((REAL)x, (REAL)y)) return it->id;
    return -1;
}

std::wstring pick(bool folder, const std::wstring& start, const wchar_t* filter_name, const wchar_t* filter)
{
    std::wstring out;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
    DWORD opts = 0; dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    if (!folder && filter) { COMDLG_FILTERSPEC fs_[2] = { { filter_name, filter }, { T(S_ALL_FILES), L"*.*" } }; dlg->SetFileTypes(2, fs_); }
    if (!start.empty()) {
        IShellItem* si = nullptr;
        std::wstring d = folder ? start : fs::path(start).parent_path().wstring();
        if (SUCCEEDED(SHCreateItemFromParsingName(d.c_str(), NULL, IID_PPV_ARGS(&si)))) { dlg->SetFolder(si); si->Release(); }
    }
    if (SUCCEEDED(dlg->Show(g.hwnd))) {
        IShellItem* r = nullptr;
        if (SUCCEEDED(dlg->GetResult(&r))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; CoTaskMemFree(p); }
            r->Release();
        }
    }
    dlg->Release();
    return out;
}

/* Where to save a copy of the log: a Save dialog, a dated name to start from. */
std::wstring pick_log_save(HWND owner)
{
    std::wstring out;
    IFileSaveDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t name[64];
    swprintf(name, 64, L"code_veronica_log_%04d-%02d-%02d_%02d%02d.txt", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    dlg->SetFileName(name);
    dlg->SetDefaultExtension(L"txt");
    COMDLG_FILTERSPEC f[2] = { { L"Log (*.txt)", L"*.txt" }, { T(S_ALL_FILES), L"*.*" } };
    dlg->SetFileTypes(2, f);
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* r = nullptr;
        if (SUCCEEDED(dlg->GetResult(&r))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(r->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; CoTaskMemFree(p); }
            r->Release();
        }
    }
    dlg->Release();
    return out;
}

LogViewerText log_viewer_text()
{
    return { T(S_LOG_WINDOW), T(S_LOG_COPY_ALL), T(S_LOG_SAVE), T(S_OPEN_FOLDER), T(S_LOG_FOLLOW), T(S_LOG_CUT),
             T(S_LOG_NONE), T(S_LOG_CONSOLE), T(S_LOG_COPIED_FMT), T(S_LOG_SAVED) };
}

void open_in_explorer(const std::wstring& p)
{
    if (p.empty()) return;
    std::error_code ec;
    if (fs::is_directory(p, ec)) ShellExecuteW(g.hwnd, L"open", p.c_str(), NULL, NULL, SW_SHOWNORMAL);
    else { std::wstring a = L"/select,\"" + p + L"\""; ShellExecuteW(g.hwnd, L"open", L"explorer.exe", a.c_str(), NULL, SW_SHOWNORMAL); }
}

/* While the game runs: display mode, resolution and controls apply at once. */
void set_map_env();
void set_overlay_env();
void set_srt_env();
void set_env(const char* k, const std::string& v);
void set_texture_env();
void set_note_text_env();
void toggle_textures(const char* by);
void changed();
void finish_srt_drag();
void sync_srt_positions();

/* The vibration strength, read by pad_phys_rumble on every call. */
void set_rumble_env() { _putenv_s("PAD_RUMBLE_SCALE", std::to_string(g.s.rumble).c_str()); }
/* the port's keyboard shortcuts, to the game's handlers and the game window's screenshot key */
void apply_hotkeys() {
    for (int i = 0; i < cv_port_hotkeys::COUNT; i++) cv_port_hotkeys::set(i, g.s.hotkey[i]);
    g_rsx_shot_key = cv_port_hotkeys::get(cv_port_hotkeys::SHOT);
    g_hk_gen++;
}
/* A short pulse at the chosen strength on every controller (timer 7 stops it). */
void rumble_test()
{
    for (int i = 0; i < PAD_PHYS_MAX; i++) pad_phys_rumble(i, 128, 64);
    SetTimer(g.hwnd, 7, 400, NULL);
}

/* The port-added RECOMP SETTINGS remain Portuguese with PT-BR enabled and
 * English otherwise. Original PS3 text uses its separate system language. */
void refresh_game_menu_language() { cv_enhanced_language_set(g.s.game_text_ptbr ? 0 : 1); }

std::atomic<int> g_pause_key_live{VK_F1};
void apply_live(bool restore_menu = true)
{
    refresh_game_menu_language();
    set_rumble_env();
    cv_trophies::options(g.s.trophies,g.s.trophy_notifications,g_lang);
    cv_trophy_popup::corner(g.s.trophy_corner);
    cv_test_tools_enable(g.s.test_tools);
    cv_item_menu_enable(g.s.items_menu);
    cv_cheats_set(g.s.patch[2],g.s.patch[3],g.s.patch[4]);
    cv_enhanced_set(8,g.s.music_volume);cv_enhanced_set(9,g.s.sfx_volume);cv_enhanced_set(15,g.s.voice_volume);cv_enhanced_set(10,g.s.battle_unlocked);cv_enhanced_set(11,g.s.film_filter);cv_enhanced_set(12,g.s.dynamic_shadows);cv_enhanced_set(13,g.s.combat_hud);cv_enhanced_set(14,g.s.manual_reload);cv_manual_reload_bindings_set(g.s.reload_key,g.s.reload_button);cv_quick::configure(g.s.quick);apply_hotkeys();
    cv_focus_pause_enable(0);
    g_pause_key_live.store(g.s.pause_key, std::memory_order_relaxed);
    cv_focus_pause_label(T(S_PAUSED));
    if (!g.running) return;
    if (g.s.mode != g.applied_mode) {
        g.applied_mode = g.s.mode;
        rsx_win_set_window_mode(g.s.mode);
        if (restore_menu) SetTimer(g.hwnd, 2, 200, NULL);   /* then put the menu back on top */
    }
    if (g.s.monitor != g.applied_monitor) {
        g.applied_monitor = g.s.monitor;
        std::string dev; dev.reserve(g.s.monitor.size());
        for (wchar_t ch : g.s.monitor) dev.push_back(ch < 128 ? char(ch) : '?');
        rsx_win_set_monitor(dev.c_str());
        if (restore_menu) SetTimer(g.hwnd, 2, 200, NULL);
    }
    if (g.s.res != g.applied_res) {
        g.applied_res = g.s.res;
        rsx_win_set_res_scale((float)atof(k_res[g.s.res].scale));
    }
    if (g.s.aa != g.applied_aa) {
        g.applied_aa = g.s.aa;
        rsx_win_set_aa(g.s.aa);
    }
    rsx_win_set_color_adjust(g.s.brightness, g.s.contrast);
    rsx_win_set_saturation(g.s.saturation);
    rsx_win_set_sharpness(g.s.sharpness);
    if (g.applied_fps >= 1 && g.s.fps >= 1 && g.s.fps != g.applied_fps && !opt30_comparison()) {
        g.applied_fps = g.s.fps;
        const int cap_hz = k_fps_caps[std::clamp(g.s.fps, 1, FPS_COUNT - 1)];
        cv_set_fps_cap(float(cap_hz));
        /* Keep VBLANK_HZ at 1000 for >60 FPS so main.cpp's 1ms timer never
         * under-clocks the exact RTSS-style Present() limiter (e.g. 116 vs 120). */
        cv_set_vblank_hz(cap_hz == 60 ? 60.0 : 1000.0);
        rsx_win_set_vblank_target(cap_hz);
        rsx_win_set_fps_cap(cap_hz);
    }
    if(!opt30_comparison()&&!(g.s.fps>=1&&g.s.frame_generation&&frame_generation_allowed()))rsx_win_set_vsync(g.s.vsync);
    rsx_win_set_frame_pace(frame_pace_target(g.s));
    g_pad_shortcut_chords=1;
    cellpad_set_map(&g.s.btn[0][0], &g.s.key[0][0]);
    set_map_env();
    g.s.patch[0] = (g.s.door_skip_mode > 0);
    for (int i = 0; i < NPATCHES; i++) ps3_patch_set(k_patches[i].id, g.s.patch[i]);
    ps3_patch_set("cv_door_fast",    g.s.door_skip_mode >= 2 ? 1 : 0);
    ps3_patch_set("cv_door_supreme", g.s.door_skip_mode >= 3 ? 1 : 0);
}

void show_menu()
{
    sync_srt_positions();
    ShowWindow(g.hwnd, SW_RESTORE);
    SetWindowPos(g.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(g.hwnd);
}
void hide_menu()
{
    finish_srt_drag();
    g.cap = CAP_NONE; g.open_dd = -1;
    SetWindowPos(g.hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if(g.s.enhancements[E_HIDE])ShowWindow(g.hwnd, SW_HIDE);
    if (HWND gw = (HWND)rsx_win_window()) {
        if(!g.s.enhancements[E_HIDE]&&g.s.mode!=0)ShowWindow(g.hwnd,SW_MINIMIZE);
        if (const char* lab = getenv("CV_LAB"); !(lab && *lab == '1')) SetForegroundWindow(gw);
    }
}
void toggle_menu() { if (GetForegroundWindow() == g.hwnd) hide_menu(); else show_menu(); }
const UINT WM_TOGGLE_MENU = WM_APP + 1;
const UINT WM_PC_SETTINGS_READ = WM_APP + 2;
const UINT WM_PC_SETTINGS_CHANGE = WM_APP + 3;
const UINT WM_PC_SETTINGS_READ_SATURATION = WM_APP + 4;
const UINT WM_PC_SETTINGS_READ_EFFECTS = WM_APP + 7;
void menu_hook() { PostMessageW(g.hwnd, WM_TOGGLE_MENU, 0, 0); }   /* game window thread */
const UINT WM_TOGGLE_TEXTURES = WM_APP + 5;
const UINT WM_TOGGLE_SRT = WM_APP + 6;
const UINT WM_SRT_POSITIONS = WM_APP + 8;
void sync_srt_positions() {
    if(!cv_srt_take_positions(&g.s.srt_main_x,&g.s.srt_main_y,&g.s.srt_inv_x,&g.s.srt_inv_y))return;
    ini_set(L"srt",L"painel_x",std::to_wstring(g.s.srt_main_x));ini_set(L"srt",L"painel_y",std::to_wstring(g.s.srt_main_y));
    ini_set(L"srt",L"inventario_x",std::to_wstring(g.s.srt_inv_x));ini_set(L"srt",L"inventario_y",std::to_wstring(g.s.srt_inv_y));
    InvalidateRect(g.hwnd,NULL,FALSE);
}
const UINT WM_TEST_MAPS = WM_APP + 20;
const UINT WM_ITEM_MENU = WM_APP + 21;
const UINT WM_TITLE_RETURN = WM_APP + 22;   /* F2 / L1+L2+R1+R2+Start+Select: the return-to-title box (cv_title_return.cpp) */
static_assert(WM_PC_SETTINGS_READ_EFFECTS!=WM_TOGGLE_TEXTURES && WM_PC_SETTINGS_READ_EFFECTS!=WM_TOGGLE_SRT &&
              WM_PC_SETTINGS_READ_EFFECTS!=WM_TEST_MAPS && WM_PC_SETTINGS_READ_EFFECTS!=WM_ITEM_MENU && WM_PC_SETTINGS_READ_EFFECTS!=WM_TITLE_RETURN,
              "Native settings message must not consume launcher shortcuts");
/* F2 (return to the title) and F5..F10 in the game window: the options menu (Insert as well), the item
 * menu, the maps, the SRT and the texture mods; F10 (a screenshot) is the
 * game window's own. */
void key_hook(unsigned vk) {   /* game window thread; the keys are the player's (cv_port_hotkeys.h), F5 is fixed */
    namespace hk=cv_port_hotkeys;
    const int pk = g_pause_key_live.load(std::memory_order_relaxed);
    if (pk > 0 && int(vk) == pk) { cv_focus_pause_toggle(); return; }
    if (hk::is(hk::TEXTURES, vk)) PostMessageW(g.hwnd, WM_TOGGLE_TEXTURES, 0, 0);
    else if(hk::is(hk::MENU,vk))menu_hook();
    else if(hk::is(hk::ITEMS,vk))PostMessageW(g.hwnd,WM_ITEM_MENU,0,0);
    else if(hk::is(hk::TITLE,vk))PostMessageW(g.hwnd,WM_TITLE_RETURN,PAD_INPUT_KEYBOARD,0);
    else if(hk::is(hk::SRT,vk))PostMessageW(g.hwnd,WM_TOGGLE_SRT,0,0);
    else if(hk::is(hk::MAPS,vk))PostMessageW(g.hwnd,WM_TEST_MAPS,PAD_INPUT_KEYBOARD,0); }
/* F9 in the game or R1+R2+L1+L2+square on a controller: texture mods on or off at once,
 * with a notice in the game's corner. The replacements stay loaded while
 * off, so going back and forth to compare is immediate. */
void toggle_textures(const char* by)
{
    g.s.tex_replace = !g.s.tex_replace;
    set_texture_env();
    texpack_flags_changed();
    if (g.running) perf_overlay_toast(T(g.s.tex_replace ? S_TEX_TOAST_ON : S_TEX_TOAST_OFF), g.s.tex_replace);
    changed();
    fprintf(stderr, "[launcher] texture mods %s (%s)%c", g.s.tex_replace ? "on" : "off", by, 10);
}
void toggle_srt()
{
    g.s.srt=!g.s.srt;set_srt_env();
    if(g.running)perf_overlay_toast(T(g.s.srt?S_SRT_ON:S_SRT_OFF),g.s.srt);
    changed();
}
/* Closing the game window brings the launcher back (cv_launcher_relaunch);
 * closing the launcher itself while the game runs quits everything. */
volatile LONG g_quit_all = 0;
void quit_game()
{
    cv_focus_pause_set_manual(0);
    InterlockedExchange(&g_quit_all, 1);
    if (rsx_win_window()) rsx_win_close();
    else { stats_stop(); ExitProcess(0); }   /* still booting: nothing to close yet */
}
void start_game();
int prepare_eboot();
void start_other_version();
void set_icon_env();

/* CV_LAUNCHER_PERF=1: print the paints and settings saves that take long. */
bool launcher_perf() { static const bool on = [] { const char* e = getenv("CV_LAUNCHER_PERF"); return e && e[0] == '1'; }(); return on; }
double launcher_perf_ms() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return 1000.0 * (double)c.QuadPart / (double)f.QuadPart; }
void changed()
{
    const bool perf = launcher_perf(); const double t0 = perf ? launcher_perf_ms() : 0.0;
    save_settings(g.s);
    const double t1 = perf ? launcher_perf_ms() : 0.0;
    g.play_msg.clear(); apply_live(); InvalidateRect(g.hwnd, NULL, FALSE);
    if (perf) fprintf(stderr, "[launcher-perf] changed: save %.1f ms, apply %.1f ms%c", t1 - t0, launcher_perf_ms() - t1, 10);
}

/* The SRT's size and opacity, and the vibration strength (Controles). */
void update_srt_slider(int id,int x,int y) {
    const RectF r=srt_slider_rect(id);
    const bool audio=is_audio_slider(id);
    int& value=id==ID_AUDIO_MUSIC?g.s.music_volume:id==ID_AUDIO_SFX?g.s.sfx_volume:id==ID_AUDIO_VOICE?g.s.voice_volume:id==ID_RUMBLE?g.s.rumble:id==ID_SRT_SCALE?g.s.srt_scale:id==ID_SRT_INV_SCALE?g.s.srt_inventory_scale:id==ID_GHOST_OPACITY?g.s.ghost_opacity:id==ID_GHOST_PANEL_SCALE?g.s.ghost_panel_scale:id==ID_GHOST_PANEL_OPACITY?g.s.ghost_panel_opacity:g.s.srt_opacity;
    int next;
    if(id==ID_RUMBLE){   /* upright: the bottom is 0%, the top 200% (y in window coordinates, the slider in page coordinates) */
        const float top=r.Y+10,len=r.Height-20,py=float(y)+g.page_scroll[g.page];
        next=cv_launcher_controls::slider_value(top+len-py,0,len,0,200);
    } else next=cv_launcher_controls::slider_value(float(x),r.X+8,r.Width-16,(id==ID_SRT_SCALE||id==ID_SRT_INV_SCALE||id==ID_GHOST_PANEL_SCALE)?50:id==ID_GHOST_OPACITY?10:0,(audio||id==ID_SRT_OPACITY||id==ID_GHOST_OPACITY||id==ID_GHOST_PANEL_OPACITY)?100:200);
    if(next==value)return;
    value=next;g.srt_drag_dirty=true;
    if(audio)cv_enhanced_set(id==ID_AUDIO_MUSIC?8:id==ID_AUDIO_VOICE?15:9,value);else if(id==ID_RUMBLE)set_rumble_env();else set_srt_env();
    InvalidateRect(g.hwnd,NULL,FALSE);
}
void finish_srt_drag() {
    if(g.srt_layout_drag>=0){
        const bool was_ghost=(g.srt_layout_drag==2);
        g.srt_layout_drag=-1;const bool dirty=g.srt_layout_dirty;g.srt_layout_dirty=false;
        if(GetCapture()==g.hwnd)ReleaseCapture();
        if(dirty){
            if(was_ghost){ std::error_code ec; fs::remove(port_directory()/L"ghosts"/L"panel_pos.txt",ec); }
            set_env("SRT_RESET_WINDOWS","1");set_srt_env();set_env("SRT_RESET_WINDOWS","");changed();
        }
    }
    if(g.srt_drag<0)return;
    const bool dirty=g.srt_drag_dirty,rumble=g.srt_drag==ID_RUMBLE;g.srt_drag=-1;g.srt_drag_dirty=false;
    if(GetCapture()==g.hwnd)ReleaseCapture();
    if(rumble)rumble_test();
    if(dirty)changed();else InvalidateRect(g.hwnd,NULL,FALSE);
}

void click(int id)
{
    if (upd_modal()) {   /* the update dialog is modal */
        if (id == ID_UPD_INSTALL && g_upd.step == UPD_OFFER) upd_start_install();
        else if (id == ID_UPD_LATER && g_upd.step == UPD_OFFER) g_upd.step = UPD_NONE;
        else if (id == ID_UPD_CLOSE && g_upd.step == UPD_FAILED) g_upd.step = UPD_NONE;
        InvalidateRect(g.hwnd, NULL, FALSE); return;
    }
    if (id == ID_UPD_CANCEL && g_upd.step == UPD_DOWNLOADING) { g_upd.prog.cancel = true; return; }
    /* the game must not start while its files are being downloaded or replaced */
    if (id == ID_PLAY && upd_busy()) return;
    if(id==ID_LOGTAB_COPY&&!g_logv.raw_text.empty()){
        if(OpenClipboard(g.hwnd)){
            EmptyClipboard();
            const size_t bytes=(g_logv.raw_text.size()+1)*sizeof(wchar_t);
            HGLOBAL hg=GlobalAlloc(GMEM_MOVEABLE,bytes);
            if(hg){std::memcpy(GlobalLock(hg),g_logv.raw_text.c_str(),bytes);GlobalUnlock(hg);SetClipboardData(CF_UNICODETEXT,hg);}
            CloseClipboard();
        }
        g_logv.copied_until_ms=GetTickCount64()+1600;
        InvalidateRect(g.hwnd,NULL,FALSE);return;
    }
    if(id==ID_LOGTAB_CLEAR){
        std::error_code ec;const fs::path p=run_log_path();
        g_logv.skip_bytes=fs::exists(p,ec)?fs::file_size(p,ec):0;
        g_logv.last_size=g_logv.skip_bytes;g_logv.lines.clear();g_logv.raw_text.clear();
        g_logv.scroll=0;g_logv.max_scroll=0;g_logv.follow_bottom=true;
        InvalidateRect(g.hwnd,NULL,FALSE);return;
    }
    if(id==ID_LOGTAB_OPEN){
        const fs::path p=run_log_path();
        ShellExecuteW(NULL,L"open",p.c_str(),NULL,NULL,SW_SHOWNORMAL);return;
    }
    if(id==ID_LOGTAB_FOLDER){
        const fs::path p=run_log_path();
        std::wstring arg=L"/select,\""+p.wstring()+L"\"";
        ShellExecuteW(NULL,L"open",L"explorer.exe",arg.c_str(),NULL,SW_SHOWNORMAL);return;
    }
    if(id==ID_SOCIAL_GITHUB||id==ID_SOCIAL_YOUTUBE){
        const auto url=social_url(id-ID_SOCIAL_GITHUB);
        if(!url.empty())ShellExecuteW(g.hwnd,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        return;
    }
    if((id>=2700&&id<2703)&&!g.running){
        g_version_picked=true;
        g.s.region_selected=id-2700;g.s.game=g.s.region_game[id-2700];g.s.rap=g.s.region_rap[id-2700];changed();return;
    }
    if(g.running&&(id==2710||id==ID_GAME_BROWSE||id==ID_RAP_BROWSE||(id>=2720&&id<2723)||(id>=2740&&id<2743)))return;
    if(id>=2720&&id<2723){   /* a version's RAP license, from its card */
        const int i=id-2720;auto path=pick(false,g.s.region_rap[i],T(S_RAP_FILTER),L"*.rap");
        if(!path.empty()){g.s.region_rap[i]=path;if(g.s.region_selected==i)g.s.rap=path;changed();}
        return;
    }
    if(id>=2730&&id<2733){open_in_explorer(g.s.region_game[id-2730]);return;}
    if(id>=2740&&id<2743){   /* forget the version; its files stay on disk */
        const int i=id-2740;g.s.region_game[i].clear();g.s.region_rap[i].clear();
        if(g.s.region_selected==i){
            g.s.game.clear();g.s.rap.clear();
            for(int r:region_order)if(!g.s.region_game[r].empty()){g.s.region_selected=r;g.s.game=g.s.region_game[r];g.s.rap=g.s.region_rap[r];break;}
        }
        changed();return;
    }

    if(id==ID_TROPHY_ENABLE){g.s.trophies=!g.s.trophies;changed();return;}
    if(id==ID_TROPHY_NOTIFY){g.s.trophy_notifications=!g.s.trophy_notifications;changed();return;}
    if(id==ID_TROPHY_REFRESH){trophy_view(true);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_TROPHY_RESET){
        auto snapshot=trophy_view(true);if(g.running||!snapshot.catalog||!snapshot.error.empty())return;
        if(!cv_trophies::has_unlocked())MessageBoxW(g.hwnd,trophy_text(tt::ResetNone),trophy_text(tt::Title),MB_OK|MB_ICONINFORMATION);
        else if(MessageBoxW(g.hwnd,trophy_text(tt::ResetConfirm),trophy_text(tt::Title),MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES){
            if(!cv_trophies::reset())MessageBoxW(g.hwnd,trophy_text(tt::Error),trophy_text(tt::Title),MB_OK|MB_ICONERROR);
        }
        InvalidateRect(g.hwnd,nullptr,FALSE);return;
    }
    if (g.open_dd >= 0) {
        if (id == ID_DD_UP || id == ID_DD_DOWN) { g.dd_scroll += id == ID_DD_UP ? -1 : 1; InvalidateRect(g.hwnd, NULL, FALSE); return; }
        if (id == ID_DD_LIST) return;
        if (id >= ID_DD_ITEM && id < ID_DD_ITEM + 64) {
            int i = id - ID_DD_ITEM;
            if(g.open_dd>=ID_QUICK_SLOT&&g.open_dd<ID_QUICK_SLOT+4){const auto choices=quick_item_choices();if(i>=0&&i<int(choices.size()))g.s.quick.items[g.open_dd-ID_QUICK_SLOT]=choices[i];}
            else if (g.open_dd == ID_DD_MODE) g.s.mode = i;
            else if (g.open_dd == ID_DD_MONITOR) {
                auto mons = list_monitors();
                if (i >= 0 && i < int(mons.size())) g.s.monitor = mons[i].device;
            }
            else if(g.open_dd==ID_DD_TROPHY_CORNER)g.s.trophy_corner=i;
            else if(g.open_dd==ID_DD_TROPHY_FILTER)trophy_filter=i;
            else if(g.open_dd==ID_SHADER_COMPILER)g.s.shader_compiler=i!=0;
            else if (g.open_dd == ID_DD_RES) g.s.res = i;
            else if (g.open_dd == ID_DD_RENDERER) { if (!g.running) g.s.renderer = i != 0 ? 1 : 0; }
            else if (g.open_dd == ID_DD_AA) g.s.aa = i;
            else if (g.open_dd == ID_DD_FPS && !opt30_comparison()) {
                const int start_i = (g.running && g.applied_fps >= 1) ? 1 : 0;
                g.s.fps = std::clamp(start_i + i, 0, FPS_COUNT - 1);
            }
            else if(g.open_dd==ID_DD_POSE_DEVICE)g.s.pose_device=i;
            else if (g.open_dd == ID_DD_GAME_TEXT) {
                if(!g.running&&g.s.region_selected!=2){bool ptbr=g.s.game_text_ptbr!=0;
                    if(cv_original_language::apply_text_entry(i,g.s.region_selected!=2,g.s.original_language,ptbr))g.s.game_text_ptbr=ptbr;
                }
            }
            else if (g.open_dd == ID_DD_ORIGINAL_LANGUAGE) {
                if (!g.running && g.s.region_selected!=2 && !g.s.game_text_ptbr && i < cv_original_language::count)
                    g.s.original_language=i;
            }
            else if(g.open_dd==ID_DD_MANUAL_RELOAD)g.s.manual_reload=i!=0;
            else if(g.open_dd==ID_DD_COMBAT_HUD)g.s.combat_hud=i!=0;
            else if (g.open_dd == ID_DD_SHARP) g.s.sharpness = i * 10;
            else if(g.open_dd==ID_DD_SRT_ENEMIES)g.s.srt_enemies=i==6?99:i;
            else if(g.open_dd==ID_DD_SRT_CORNER)g.s.srt_corner=i;
            else if(g.open_dd==ID_DD_SRT_LANGUAGE)g.s.srt_language=i;
            else if (g.open_dd == ID_DD_SRT_INVPOS) g.s.srt_inventory_below = i;
            else if (g.open_dd == ID_DD_SRT_WINDOW) g.s.srt_window = i;
            else if (g.open_dd == ID_DD_SRT_BOSSBAR) g.s.srt_boss_bar = i;
            else if (g.open_dd == ID_DD_GHOST_MODE) g.s.ghost_practice = (i != 0);
            else if (g.open_dd == ID_DD_GHOST_CORNER) g.s.ghost_corner = i;
            else if (g.open_dd == ID_DD_GHOST_FIGURE) g.s.ghost_figure = std::clamp(i, 0, 2);
            else if (g.open_dd == ID_DD_GHOST_TRAIL) g.s.ghost_trail = std::clamp(i, 0, 2);
            else if (g.open_dd == ID_DD_GHOST_ROWS) { static constexpr int rv[] = { 0, 2, 4, 6, 8 }; if (i >= 0 && i < 5) g.s.ghost_rows = rv[i]; }
            else if (g.open_dd == ID_DD_OV_CORNER) { g.s.overlay_corner = i; set_overlay_env(); }
            else if (g.open_dd == ID_DD_OV_LAYOUT) { g.s.overlay_layout = i; set_overlay_env(); }
            else if (g.open_dd == ID_DD_OV_SIZE) { g.s.overlay_size = i; set_overlay_env(); }
            else if (g.open_dd == ID_DD_OV_BG) { g.s.overlay_text_only = i; set_overlay_env(); }
            else if (g.open_dd == ID_DD_CURSOR) {
                g.s.custom_cursor = cv_custom_cursor::clamp_style(i);
                cv_custom_cursor::apply_to_game(g.s.custom_cursor);
                HCURSOR hc = cv_custom_cursor::get(g.s.custom_cursor, g.hover >= 0);
                SetCursor(hc ? hc : LoadCursor(NULL, g.hover >= 0 ? IDC_HAND : IDC_ARROW));
            }
            else { set_lang_pick(i == 0 ? -1 : k_lang_order[i - 1]); set_note_text_env(); }
            set_srt_env();
            g.open_dd = -1; changed(); return;
        }
        g.open_dd = -1; InvalidateRect(g.hwnd, NULL, FALSE); return;
    }
    const int hk_was = g.cap == CAP_HOTKEY ? g.cap_slot : -1;   /* a second click on the waiting key cancels */
    if (g.cap != CAP_NONE) { g.cap = CAP_NONE; g.cap_action = -1; }
    g.hk_error.clear();
    if (id >= ID_HOTKEY && id < ID_HOTKEY + int(cv_port_hotkeys::COUNT)) {
        if (hk_was != id - ID_HOTKEY) { g.cap = CAP_HOTKEY; g.cap_slot = id - ID_HOTKEY; g.cap_since = GetTickCount64(); SetFocus(g.hwnd); }
        InvalidateRect(g.hwnd, nullptr, FALSE); return;
    }
    if (id >= ID_HOTKEY_RESET && id < ID_HOTKEY_RESET + int(cv_port_hotkeys::COUNT)) {   /* back to its default; a shortcut holding that key takes this one's */
        const int i = id - ID_HOTKEY_RESET, def = cv_port_hotkeys::k_default[i];
        for (int j = 0; j < cv_port_hotkeys::COUNT; j++) if (j != i && g.s.hotkey[j] == def) g.s.hotkey[j] = g.s.hotkey[i];
        g.s.hotkey[i] = def; changed(); return;
    }
    if (id == ID_HOTKEY_RESTORE) {   /* only the port's shortcuts: the game's keys (Controls) stay as they are */
        for (int i = 0; i < cv_port_hotkeys::COUNT; i++) g.s.hotkey[i] = cv_port_hotkeys::k_default[i];
        g.s.ghost_key_toggle = VK_F3; g.s.ghost_key_mode = VK_F4; g.s.ghost_key_rerec = VK_F11; g.s.ghost_key_power = VK_OEM_PLUS;
        set_srt_env(); changed(); return;
    }
    if (id == ID_GHOST_KEY_TOGGLE_RST) { g.s.ghost_key_toggle = VK_F3; set_srt_env(); changed(); return; }
    if (id == ID_GHOST_KEY_MODE_RST)   { g.s.ghost_key_mode   = VK_F4; set_srt_env(); changed(); return; }
    if (id == ID_GHOST_KEY_REREC_RST)  { g.s.ghost_key_rerec  = VK_F11; set_srt_env(); changed(); return; }
    if (id == ID_GHOST_KEY_POWER_RST)  { g.s.ghost_key_power  = VK_OEM_PLUS; set_srt_env(); changed(); return; }
    if(id==ID_QUICK_EDIT_KEY||id==ID_QUICK_EDIT_BUTTON||id==ID_QUICK_CONFIRM_KEY||id==ID_QUICK_CONFIRM_BUTTON){g.cap=id==ID_QUICK_EDIT_KEY?CAP_QUICK_EDIT_KEY:id==ID_QUICK_EDIT_BUTTON?CAP_QUICK_EDIT_BTN:id==ID_QUICK_CONFIRM_KEY?CAP_QUICK_CONFIRM_KEY:CAP_QUICK_CONFIRM_BTN;g.cap_since=GetTickCount64();SetFocus(g.hwnd);for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);g.pad_prev[i]=p.buttons;}InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_QUICK_EDIT_KEY_CLEAR){g.s.quick.edit_key=0;changed();return;}if(id==ID_QUICK_EDIT_BUTTON_CLEAR){g.s.quick.edit_button=-1;changed();return;}
    if(id==ID_QUICK_CONFIRM_KEY_CLEAR){g.s.quick.confirm_key=0;changed();return;}if(id==ID_QUICK_CONFIRM_BUTTON_CLEAR){g.s.quick.confirm_button=-1;changed();return;}
    if(id==ID_SHADER_COMPILER){g.open_dd=id;g.dd_scroll=0;InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_DD_RENDERER&&!g.running){g.open_dd=id;g.dd_scroll=0;InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_QUICK_ON){g.s.quick.on=!g.s.quick.on;changed();return;}
    if(id>=ID_QUICK_SLOT&&id<ID_QUICK_SLOT+4){g.open_dd=id;g.dd_scroll=0;InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_QUICK_KEY||id==ID_QUICK_BUTTON||(id>=ID_QUICK_DIR&&id<ID_QUICK_DIR+4)){g.cap=id==ID_QUICK_KEY?CAP_QUICK_KEY:id==ID_QUICK_BUTTON?CAP_QUICK_BTN:CAP_QUICK_DIR;g.cap_slot=id-ID_QUICK_DIR;g.cap_since=GetTickCount64();SetFocus(g.hwnd);for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);g.pad_prev[i]=p.buttons;}InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_QUICK_KEY_CLEAR){g.s.quick.key=0;changed();return;}if(id==ID_QUICK_BUTTON_CLEAR){g.s.quick.button=-1;changed();return;}
    if(id>=ID_QUICK_DIR_CLEAR&&id<ID_QUICK_DIR_CLEAR+4){g.s.quick.keys[id-ID_QUICK_DIR_CLEAR]=0;changed();return;}
    if(id==ID_QUICK_RESET){const auto on=g.s.quick.on;g.s.quick={};g.s.quick.on=on;changed();return;}
    if(id==ID_HUD_ENABLED){g.s.combat_hud=!g.s.combat_hud;changed();return;}
    if(id==ID_HUD_RELOAD){g.s.manual_reload=!g.s.manual_reload;changed();return;}
    if(id==ID_HUD_RELOAD_KEY){g.cap=CAP_RELOAD_KEY;g.cap_since=GetTickCount64();SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_HUD_RELOAD_BUTTON){g.cap=CAP_RELOAD_BTN;g.cap_since=GetTickCount64();for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);g.pad_prev[i]=p.buttons;}InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    if(id==ID_HUD_RELOAD_KEY_CLEAR){g.s.reload_key=0;changed();return;}
    if(id==ID_HUD_RELOAD_BUTTON_CLEAR){g.s.reload_button=-1;changed();return;}
    if(id==ID_HUD_RELOAD_RESET){g.s.reload_key='R';g.s.reload_button=g.s.region_selected==2?PB_L3:PB_EAST;changed();return;}
    if (id >= ID_NAV && id < ID_NAV + static_cast<int>(P_COUNT)) {
        g.page = (Page)(id - ID_NAV); g.cache_msg.clear(); g.log_msg.clear();
        if (g.page == P_PATCHES) scan_patch_dir();   /* the folder may have new files */
        /* Count the textures again, but not on every visit: a large pack means
         * walking thousands of files on the paint path. Changing a folder or
         * the format still recounts at once. */
        if (g.page == P_MODS && GetTickCount64() - g_tex_scan_tick > 15000) g.tex_rep = -1;
    }
    else if(id==ID_GRAPHICS_FILM){g.s.film_filter=!g.s.film_filter;changed();}
    else if(id==ID_GRAPHICS_SHADOWS){g.s.dynamic_shadows=!g.s.dynamic_shadows;changed();}
    else if(id==ID_GRAPHICS_LETTERBOX){g.s.no_letterbox=!g.s.no_letterbox;changed();}
    else if(id==ID_GRAPHICS_DOF&&!g.running){g.s.enhancements[E_DOF]=!g.s.enhancements[E_DOF];changed();}
    else if(id==ID_GRAPHICS_FRAME_GEN&&!g.running&&frame_generation_allowed()){g.s.frame_generation=!g.s.frame_generation;if(g.s.frame_generation){g.s.vsync=0;g.s.frame_pace=0;}changed();}
    else if(id==ID_GRAPHICS_VSYNC&&!(g.running&&g.s.fps>=1&&g.s.frame_generation&&frame_generation_allowed())){g.s.vsync=!g.s.vsync;if(g.s.vsync&&!g.running)g.s.frame_generation=0;changed();}
    else if(id==ID_GRAPHICS_FRAME_PACE&&!(g.running&&g.s.fps>=1&&g.s.frame_generation&&frame_generation_allowed())){g.s.frame_pace=!g.s.frame_pace;if(g.s.frame_pace&&!g.running)g.s.frame_generation=0;changed();}
    else if(id>=ID_ENHANCEMENT&&id<ID_ENHANCEMENT+int(E_COUNT)&&id!=ID_ENHANCEMENT+int(E_SMOOTH)&&(!g.running||enhancement_is_live(id-ID_ENHANCEMENT))){
        const int opt=id-ID_ENHANCEMENT;
        g.s.enhancements[opt]^=true;
        if(g.running&&enhancement_is_live(opt))set_env(enhancement_env[opt],g.s.enhancements[opt]?"1":"0");
        changed();
    }
    else if (id >= ID_DOOR_MODE && id < ID_DOOR_MODE + 4) {
        g.s.door_skip_mode = id - ID_DOOR_MODE;
        g.s.patch[0] = (g.s.door_skip_mode > 0);
        changed();
    }
    else if (id >= ID_PATCH && id < ID_PATCH + NPATCHES) { g.s.patch[id - ID_PATCH] ^= true; changed(); }
    else if (id == ID_DD_ORIGINAL_LANGUAGE || id == ID_DD_MANUAL_RELOAD || id == ID_DD_COMBAT_HUD || id == ID_DD_GAME_TEXT || id == ID_DD_TROPHY_CORNER || id == ID_DD_TROPHY_FILTER || id == ID_DD_MODE || id == ID_DD_MONITOR || id == ID_DD_RES || id == ID_DD_RENDERER || id == ID_DD_AA || id == ID_DD_FPS || id == ID_DD_POSE_DEVICE || id == ID_DD_SHARP || id == ID_DD_LANG || id == ID_DD_CURSOR || id==ID_DD_SRT_ENEMIES || id==ID_DD_SRT_CORNER || id==ID_DD_SRT_LANGUAGE || id == ID_DD_OV_CORNER || id == ID_DD_OV_LAYOUT || id == ID_DD_OV_SIZE || id == ID_DD_OV_BG || id == ID_DD_SRT_INVPOS || id == ID_DD_SRT_WINDOW || id == ID_DD_SRT_BOSSBAR || id == ID_DD_GHOST_MODE || id == ID_DD_GHOST_CORNER || id == ID_DD_GHOST_ROWS || id == ID_DD_GHOST_FIGURE || id == ID_DD_GHOST_TRAIL) {
        g.open_dd = id; g.dd_scroll = 0;
        if (id == ID_DD_LANG && g_lang_pick >= 0)   /* open with the chosen language in view */
            for (int i = 0; i < LANG_COUNT; i++)
                if (k_lang_order[i] == g_lang_pick) g.dd_scroll = std::max(0, i + 1 - DD_VISIBLE / 2);
        if(id==ID_DD_SRT_LANGUAGE)g.dd_scroll=std::max(0,g.s.srt_language-DD_VISIBLE/2);
    }
    else if (id == ID_CACHE_CLEAR && !g.running) g.cache_msg = Tf(S_CACHE_CLEARED_FMT, cache_clear());
    else if (id == ID_CACHE_OPEN) { std::error_code ec; fs::create_directories(cache_dir(), ec); open_in_explorer(cache_dir().wstring()); }
    else if(id==ID_TEST_ENABLE){g.s.test_tools=!g.s.test_tools;cv_test_tools_enable(g.s.test_tools);changed();}
    else if(id==ID_TEST_OPEN&&g.running&&g.s.test_tools)cv_test_tools_show(g.hwnd,g.s.game,g_lang,PAD_INPUT_KEYBOARD);
    else if(id==ID_BATTLE){g.s.battle_unlocked=!g.s.battle_unlocked;changed();}
    else if(id==ID_PAUSE_KEY){g.cap=CAP_PAUSE_KEY;g.cap_since=GetTickCount64();SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    else if(id==ID_PAUSE_BTN){g.cap=CAP_PAUSE_BTN;g.cap_since=GetTickCount64();for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);g.pad_prev[i]=p.buttons;}SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    else if(id==ID_PAUSE_KEY_CLEAR){g.s.pause_key=0;changed();return;}
    else if(id==ID_PAUSE_BTN_CLEAR){g.s.pause_button=-1;changed();return;}
    else if(id==ID_UPD_TOGGLE){g.s.check_updates=!g.s.check_updates;changed();}
    else if(id==ID_DISCORD){g.s.discord=!g.s.discord;changed();}
    else if(id==ID_ANIM_BG){g.s.anim_bg=!g.s.anim_bg;changed();}
    else if(id==ID_UPD_CHECK&&!g.running)upd_check(true);
    else if(id==ID_ITEMS_ENABLE){g.s.items_menu=!g.s.items_menu;cv_item_menu_enable(g.s.items_menu);changed();}
    else if(id==ID_SHOT_OPEN){const fs::path d=fs::path(ini_path()).parent_path()/L"screenshots";std::error_code ec;fs::create_directories(d,ec);open_in_explorer(d.wstring());}
    else if (id == ID_GAME_BROWSE||id==2710) {
        auto path=pick(true,g.s.game,nullptr,nullptr);if(!path.empty()){
            const int region=region_index(widen(sfo_field(fs::path(path)/L"PARAM.SFO","TITLE_ID").c_str()));
            bool valid=false;const auto note=check_game(path,&valid);
            if(region<0||!valid){g.play_msg=note;InvalidateRect(g.hwnd,nullptr,FALSE);return;}
            // Detect the chosen folder by TITLE_ID, not by its directory name.
            // The player picks the license themselves; no searching for one.
            std::wstring license=region==2?std::wstring():g.s.region_rap[region];
            g.s.region_selected=region;g.s.region_game[region]=path;g.s.region_rap[region]=license;g.s.game=path;g.s.rap=license;g_version_picked=true;
            changed();
        }
    }
    else if (id == ID_RAP_BROWSE) { auto path=pick(false,g.s.rap,T(S_RAP_FILTER),L"*.rap");if(!path.empty()){g.s.rap=path;g.s.region_rap[g.s.region_selected]=path;changed();} }
    else if (id == ID_SAVE_BROWSE) { auto p = pick(true, save_folder().wstring(), nullptr, nullptr); if (!p.empty()) { g.s.saves = p; changed(); } }
    else if (id == ID_SAVE_DEFAULT) { g.s.saves.clear(); changed(); }
    else if (id == ID_SAVE_OPEN) { std::error_code ec; fs::create_directories(save_folder(), ec); open_in_explorer(save_folder().wstring()); }
    else if (id == ID_GAME_OPEN) open_in_explorer(g.s.game);
    else if (id == ID_RAP_OPEN) open_in_explorer(g.s.rap);
    else if (id == ID_LAYOUT_PS || id == ID_LAYOUT_XB || id == ID_LAYOUT_AUTO || id == ID_LAYOUT_KB || id == ID_LAYOUT_SW) {
        g.s.layout = id == ID_LAYOUT_AUTO ? 2 : id == ID_LAYOUT_KB ? 3 : id == ID_LAYOUT_SW ? 4 : id - ID_LAYOUT_PS;
        set_icon_env();   /* the game reads it when it next loads a screen with icons */
        changed();
    }
    else if (id >= ID_KEY && id < ID_KEY + PA_COUNT * PAD_KEY_SLOTS) {
        g.cap = CAP_KEY; g.cap_action = (id - ID_KEY) / PAD_KEY_SLOTS; g.cap_slot = (id - ID_KEY) % PAD_KEY_SLOTS;
        g.cap_since = GetTickCount64(); SetFocus(g.hwnd);
    }
    else if (id >= ID_KEY_CLEAR && id < ID_KEY_CLEAR + PA_COUNT * PAD_KEY_SLOTS) {
        g.s.key[(id - ID_KEY_CLEAR) / PAD_KEY_SLOTS][(id - ID_KEY_CLEAR) % PAD_KEY_SLOTS] = 0; changed();
    }
    else if (id >= ID_BTN_CLEAR && id < ID_BTN_CLEAR + PA_COUNT * PAD_BTN_SLOTS) {
        g.s.btn[(id - ID_BTN_CLEAR) / PAD_BTN_SLOTS][(id - ID_BTN_CLEAR) % PAD_BTN_SLOTS] = -1; changed();
    }
    else if (id >= ID_BTN && id < ID_BTN + PA_COUNT * PAD_BTN_SLOTS) {
        g.cap = CAP_BTN; g.cap_action = (id - ID_BTN) / PAD_BTN_SLOTS; g.cap_slot = (id - ID_BTN) % PAD_BTN_SLOTS;
        g.cap_since = GetTickCount64();
        for (int i = 0; i < PAD_PHYS_MAX; i++) { PadPhys p; pad_phys_poll(i, &p); g.pad_prev[i] = cv_binding_mask(&p); }
    }
    else if (id == ID_LOG_VIEW) { g.log_msg.clear(); log_viewer_open(g.hwnd, log_viewer_text(), pick_log_save); }
    else if (id == ID_LOG_COPY) {
        const unsigned long long n = log_copy_to_clipboard(g.hwnd);
        if (n) { wchar_t b[200]; swprintf(b, 200, T(S_LOG_COPIED_FMT), n / 1048576.0); g.log_msg = b; }
    }
    else if (id == ID_LOG_SAVE) {
        const std::wstring d = pick_log_save(g.hwnd);
        if (!d.empty() && log_save_copy(d)) g.log_msg = T(S_LOG_SAVED);
    }
    else if (id == ID_LOG_FOLDER) open_in_explorer(log_file_path());
    else if (id == ID_PATCH_DIR_BROWSE) {
        auto p = pick(true, g.s.patch_dir, nullptr, nullptr);
        if (!p.empty()) { g.s.patch_dir = p; scan_patch_dir(); changed(); }
    }
    else if (id == ID_PATCH_DIR_OPEN && !g.s.patch_dir.empty()) open_in_explorer(g.s.patch_dir);
    else if (id == ID_PATCH_DIR_CLEAR && !g.s.patch_dir.empty()) {
        // Unlink custom patches from settings only. Never delete their files.
        g.s.patch_dir.clear();
        g.s.patch_files_on.clear();
        scan_patch_dir();
        changed();
    }
    else if (id == ID_TEX_BROWSE) {
        auto p = pick(true, tex_folder().wstring(), nullptr, nullptr);
        if (!p.empty() && texture_folders_distinct(cv_texture_paths::replacement_folder(p,texture_game_code()),tex_dump_folder())) { g.s.tex_dir = p; g.tex_rep = -1; set_texture_env(); changed(); }
    }
    else if (id == ID_TEX_OPEN) {
        std::error_code ec;
        const auto root=tex_replacement_folder();
        fs::create_directories(root, ec);
        open_in_explorer(root.wstring());
        g.tex_rep = -1;
    }
    else if (id == ID_TEX_DUMP_BROWSE && !cv_texture_export_status().running) {
        auto p = pick(true, tex_dump_folder().wstring(), nullptr, nullptr);
        if (!p.empty() && texture_folders_distinct(tex_replacement_folder(),p)) { g.s.tex_dump_dir = p; g.tex_rep = -1; set_texture_env(); changed(); }
    }
    else if (id == ID_TEX_DUMP_OPEN) {
        std::error_code ec;
        fs::create_directories(tex_dump_folder(), ec);
        open_in_explorer(tex_dump_folder().wstring());
        g.tex_rep = -1;
    }
    else if (id == ID_SKIN_BROWSE) {
        auto p = pick(true, skin_folder().wstring(), nullptr, nullptr);
        if (!p.empty()) { g.s.skin_dir = p; g.tex_rep = -1; set_texture_env(); changed(); }
    }
    else if (id == ID_SKIN_OPEN) {
        std::error_code ec;
        fs::create_directories(skin_folder(), ec);
        open_in_explorer(skin_folder().wstring());
        g.tex_rep = -1;
    }
    else if (id == ID_SKIN_DEFAULT) { g.s.skin_dir.clear(); g.tex_rep = -1; set_texture_env(); changed(); }
    else if (id == ID_TEX_REPLACE) toggle_textures("switch");
    else if (id == ID_TEX_DUMP && !cv_texture_export_status().running) {
        g.s.tex_dump = !g.s.tex_dump;if(g.s.tex_dump)g.s.tex_dump_all=false;set_texture_env();changed();
    }
    else if (id == ID_TEX_ALL && !cv_texture_export_status().running) {
        g.s.tex_dump_all=!g.s.tex_dump_all;if(g.s.tex_dump_all)g.s.tex_dump=false;set_texture_env();changed();
    }
    else if((id==ID_TEX_FORMAT_PNG||id==ID_TEX_FORMAT_DDS)&&!cv_texture_export_status().running){
        g.s.tex_dds=id==ID_TEX_FORMAT_DDS;set_texture_env();g.tex_rep=-1;changed();
    }
    else if (id == ID_TEX_ALL_RUN) {
        if(cv_texture_export_status().running)cv_texture_export_cancel();
        else if(g.s.tex_dump_all){
            g.s.tex_dump=false;set_texture_env();changed();
            const fs::path source=fs::path(g.s.game)/L"USRDIR"/L"BHCV"/L"nativePS3"/L"biocv_disc";
            if(!cv_texture_export_start(source,tex_dump_folder(),g.s.tex_dds))g.play_msg=T(S_TEX_ALL_FAILED);
            else g.play_msg.clear();
        }
    }
    else if (id >= ID_FPATCH && id < ID_FPATCH + (int)g.fpatches.size()) {
        const FilePatch& p = g.fpatches[(size_t)(id - ID_FPATCH)];
        auto& on = g.s.patch_files_on;
        const auto it = std::find(on.begin(), on.end(), p.id);
        const bool now = it == on.end();
        if (now) on.push_back(p.id); else on.erase(it);
        if (g.running) ps3_patch_writes(p.id.c_str(), p.spec.c_str(), now);   /* at once, in the running game */
        changed();
    }
    else if(id==ID_SRT)toggle_srt();
    else if(id>=ID_SRT_PART&&id<ID_SRT_PART+6) {g.s.srt_parts[id-ID_SRT_PART]^=true;set_srt_env();changed();}
    else if(id==ID_SRT_HITS) {g.s.srt_hits=!g.s.srt_hits;set_srt_env();changed();}
    else if(id==ID_SRT_FREE){g.s.srt_free=!g.s.srt_free;if(!g.s.srt_free)g.s.srt_separate=false;set_srt_env();changed();}
    else if(id==ID_SRT_SEPARATE){g.s.srt_separate=!g.s.srt_separate;if(g.s.srt_separate){g.s.srt_free=true;g.s.srt_parts[4]=true;}set_srt_env();changed();}
    else if(id==ID_SRT_RESET){g.s.srt_main_x=0;g.s.srt_main_y=0;g.s.srt_inv_x=1000;g.s.srt_inv_y=0;g.s.ghost_panel_x=980;g.s.ghost_panel_y=780;set_env("CV_GHOST_POS_X","980");set_env("CV_GHOST_POS_Y","780");set_env("CV_GHOST_POS_GEN",std::to_string(++g_ghost_pos_gen));std::error_code ec;fs::remove(port_directory()/L"ghosts"/L"panel_pos.txt",ec);set_env("SRT_RESET_WINDOWS","1");set_srt_env();set_env("SRT_RESET_WINDOWS","");changed();}
    else if(id==ID_SRT_BORDER) {g.s.srt_border=!g.s.srt_border;set_srt_env();changed();}
    else if(id==ID_GHOST) {g.s.ghost=!g.s.ghost;set_srt_env();changed();}
    else if(id==ID_GHOST_PANEL) {g.s.ghost_panel=!g.s.ghost_panel;set_srt_env();changed();}
    else if(id==ID_GHOST_KEY_TOGGLE){g.cap=CAP_GHOST_TOGGLE;g.cap_since=GetTickCount64();SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    else if(id==ID_GHOST_KEY_TOGGLE_CLR){g.s.ghost_key_toggle=0;set_srt_env();changed();return;}
    else if(id==ID_GHOST_KEY_MODE){g.cap=CAP_GHOST_MODE;g.cap_since=GetTickCount64();SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    else if(id==ID_GHOST_KEY_MODE_CLR){g.s.ghost_key_mode=0;set_srt_env();changed();return;}
    else if(id==ID_GHOST_KEY_REREC){g.cap=CAP_GHOST_REREC;g.cap_since=GetTickCount64();SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    else if(id==ID_GHOST_KEY_REREC_CLR){g.s.ghost_key_rerec=0;set_srt_env();changed();return;}
    else if(id==ID_GHOST_KEY_POWER){g.cap=CAP_GHOST_POWER;g.cap_since=GetTickCount64();SetFocus(g.hwnd);InvalidateRect(g.hwnd,nullptr,FALSE);return;}
    else if(id==ID_GHOST_KEY_POWER_CLR){g.s.ghost_key_power=0;set_srt_env();changed();return;}
    else if(id==ID_GHOST_OPEN){
        std::error_code ec; const fs::path gd=port_directory()/L"ghosts";
        fs::create_directories(gd,ec);
        ShellExecuteW(g.hwnd,L"open",gd.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        return;
    }
    else if(id==ID_GHOST_CLEAR){
        namespace gi = cv_ghost_i18n;
        if(MessageBoxW(g.hwnd, gi::get(g_lang, gi::GH_CLEAR_BODY), gi::get(g_lang, gi::GH_CLEAR_TITLE),
            MB_YESNO|MB_ICONWARNING)!=IDYES) return;
        std::error_code ec;
        const fs::path dirs[2]={ port_directory()/L"ghosts", fs::current_path()/L"ghosts" };
        for(const auto& gd:dirs){
            if(!fs::exists(gd,ec)) continue;
            std::vector<fs::path> to_del;
            for(const auto& ent:fs::directory_iterator(gd,ec)){
                if(ent.is_regular_file(ec)&&(ent.path().extension()==L".cvghost"||ent.path().filename()==L"times.txt")) to_del.push_back(ent.path());
                else if(ent.is_directory(ec)&&ent.path().filename().wstring().rfind(L"t_",0)==0) {   /* stretches: their own files only */
                    for(const auto& f:fs::directory_iterator(ent.path(),ec)){
                        const auto n=f.path().filename();
                        if(n.extension()==L".cvghost"||n==L"best.txt"||n==L"last.txt"||n==L"now.txt"||n==L"part.txt"||n==L"parent.txt"||n==L"from.txt"||n==L"times.txt") to_del.push_back(f.path());
                    }
                    to_del.push_back(ent.path());   /* goes only if nothing else is left in it */
                }
            }
            for(const auto& p:to_del) fs::remove(p,ec);
        }
        static int s_clear_gen=0;
        set_env("CV_GHOST_CLEAR_GEN",std::to_string(++s_clear_gen));
        if(g.running) perf_overlay_toast(gi::get(g_lang, gi::GH_TOAST_CLEARED),1);
        return;
    }
    else if(id==ID_GHOST_RESET_POS){
        g.s.ghost_panel_x=980;g.s.ghost_panel_y=780;
        static int s_pos_reset=0;
        set_env("CV_GHOST_POS_X","980");
        set_env("CV_GHOST_POS_Y","780");
        set_env("CV_GHOST_POS_RESET",std::to_string(++s_pos_reset));
        std::error_code ec; fs::remove(port_directory()/L"ghosts"/L"panel_pos.txt",ec);
        changed();
        if(g.running) perf_overlay_toast(cv_ghost_i18n::get(g_lang, cv_ghost_i18n::GH_TOAST_POS_RESET),1);
        return;
    }
    else if (id == ID_OVERLAY) { g.s.overlay = !g.s.overlay; set_overlay_env(); changed(); }
    else if (id >= ID_SHADER_OPT && id < ID_SHADER_OPT + NSHADER_OPTS) {
        if (id - ID_SHADER_OPT == 5 && g.running) return;   /* fixed once the game runs */
        g.s.shader_opt[id - ID_SHADER_OPT] ^= true;
        set_env("SHADER_PRELOAD_NOTE", g.s.shader_opt[4] ? "1" : "0");   /* the note, at once */
        changed();
    }
    else if (id >= ID_OVERLAY_ITEM && id < ID_OVERLAY_ITEM + NOVERLAY) {
        g.s.overlay_items ^= 1 << (id - ID_OVERLAY_ITEM); set_overlay_env(); changed();
    }
    else if (id == ID_RESTORE) {
        for (int a = 0; a < PA_COUNT; a++) {
            for (int k = 0; k < PAD_KEY_SLOTS; k++) g.s.key[a][k] = k ? 0 : k_pad_default_key[a];
            for (int k = 0; k < PAD_BTN_SLOTS; k++) g.s.btn[a][k] = k ? -1 : k_pad_default_btn[a];
        }
        changed();
    }
    else if (id == ID_PLAY) {
        /* One ready version plays at once; with more, the player picks one first. */
        const int ready=ready_count();
        if(ready==1&&!region_ready(g.s.region_selected))
            for(int i=0;i<3;i++)if(region_ready(i)){g.s.region_selected=i;g.s.game=g.s.region_game[i];g.s.rap=g.s.region_rap[i];break;}
        if(ready>1&&!g_version_picked){g.page=P_JOGO;g.play_msg=lx(design::PICK_VERSION);InvalidateRect(g.hwnd,NULL,FALSE);return;}
        {   /* US/EU need the license the player chose, even if an old decrypted EBOOT is still there */
            const int r=g.s.region_selected;std::error_code ec;
            if(region_needs_rap(r)&&!g.s.region_game[r].empty()&&(g.s.region_rap[r].empty()||!fs::is_regular_file(g.s.region_rap[r],ec))){
                g.page=P_JOGO;g.play_msg=lx(design::RAP_REQUIRED);InvalidateRect(g.hwnd,NULL,FALSE);return;}
        }
        bool ok; check_game(g.s.game, &ok);
        if (!ok) { g.page = P_JOGO; g.play_msg = T(S_SET_FOLDER_FIRST); }
        else if (folder_code() != GAME_CODE) { save_settings(g.s); start_other_version(); }
        else if (!prepare_save_folder()) { g.page = P_SAVES; g.play_msg = T(S_SAVE_ERROR); }
        else if (int e = prepare_eboot()) { g.page = P_JOGO; g.play_msg = with_code(T(e), GAME_CODE); }
        else { save_settings(g.s); start_game(); }
    }
    else if (id == ID_RESUME) { hide_menu(); return; }
    else if (id == ID_QUIT) { quit_game(); return; }
    InvalidateRect(g.hwnd, NULL, FALSE);
}

int vk_from_msg(WPARAM wp, LPARAM lp)
{
    UINT sc = (lp >> 16) & 0xFF; bool ext = (lp >> 24) & 1;
    switch (wp) {
    case VK_SHIFT:   return (int)MapVirtualKeyW(sc, MAPVK_VSC_TO_VK_EX);
    case VK_CONTROL: return ext ? VK_RCONTROL : VK_LCONTROL;
    case VK_MENU:    return ext ? VK_RMENU : VK_LMENU;
    default:         return (int)wp;
    }
}

/* Why the Shortcuts page refuses vk for shortcut slot ("" = taken): keys the game or the port's menus use
 * (fixed keys, the player's game keys from Controls, the port's own options) and the other shortcuts' keys. */
std::wstring hotkey_refusal(int vk, int slot)
{
    auto fmt = [&](int field, const std::wstring& extra = L"") {
        wchar_t b[400]; swprintf(b, 400, hotkey_text::get(g_lang, field), key_name(vk).c_str(), extra.c_str()); return std::wstring(b);
    };
    static const int fixed[] = { VK_ESCAPE, VK_RETURN, VK_SPACE, VK_TAB, VK_BACK, VK_DELETE,
        VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_PRIOR, VK_NEXT, VK_HOME, VK_END,
        VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_MENU, VK_LMENU, VK_RMENU,
        VK_LWIN, VK_RWIN, VK_APPS, VK_CAPITAL, VK_NUMLOCK, VK_SNAPSHOT,
        'W', 'A', 'S', 'D', 'Q', 'E', 'R', 'F', 'O', 'N' };   /* the item, maps and title boxes' own keys */
    for (int f : fixed) if (vk == f) return fmt(hotkey_text::ErrReserved);
    for (int a = 0; a < PA_COUNT; a++) for (int k = 0; k < PAD_KEY_SLOTS; k++) if (g.s.key[a][k] == vk) return fmt(hotkey_text::ErrGame, action_name(a));
    if ((g.s.manual_reload && g.s.reload_key == vk) ||
        (g.s.quick.on && (g.s.quick.key == vk || g.s.quick.edit_key == vk || g.s.quick.confirm_key == vk ||
                          g.s.quick.keys[0] == vk || g.s.quick.keys[1] == vk || g.s.quick.keys[2] == vk || g.s.quick.keys[3] == vk)))
        return fmt(hotkey_text::ErrOption);
    for (int j = 0; j < cv_port_hotkeys::COUNT; j++) if (j != slot && g.s.hotkey[j] == vk) return fmt(hotkey_text::ErrDup);
    return L"";
}

int logical_x(int x){RECT c{};GetClientRect(g.hwnd,&c);return int(double(x)*W/std::max(1L,c.right));}
int logical_y(int y){RECT c{};GetClientRect(g.hwnd,&c);return int(double(y)*H/std::max(1L,c.bottom));}
LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_APP+450:{int pins[4];for(int d=0;d<4;d++){pins[d]=int((uint32_t(wp)>>(d*8))&255)-1;if(pins[d]!=-1&&!cv_quick::equipable(pins[d]))return 0;}for(int d=0;d<4;d++)g.s.quick.items[d]=pins[d];save_settings(g.s);InvalidateRect(h,nullptr,FALSE);return 0;}
    case WM_PC_SETTINGS_READ: return g.s.mode | (g.s.res << 4) | (g.s.aa << 8) | ((g.s.brightness + 80) << 10) | ((g.s.contrast - 50) << 18);
    case WM_PC_SETTINGS_READ_SATURATION: return g.s.saturation;
    case WM_PC_SETTINGS_READ_EFFECTS: return g.s.sharpness;
    case WM_PC_SETTINGS_CHANGE:
        if (wp == 0 && lp >= 0 && lp <= 4) g.s.res = int(lp);
        else if (wp == 1 && lp >= 0 && lp <= 2) g.s.aa = int(lp);
        else if (wp == 2 && lp >= 0 && lp <= 2) g.s.mode = int(lp);
        else if (wp == 3 && lp >= 0 && lp <= 160) g.s.brightness = -80 + int(lp);
        else if (wp == 4 && lp >= 0 && lp <= 130) g.s.contrast = 50 + int(lp);
        else if (wp == 5 && lp >= 0 && lp <= 200) g.s.saturation = int(lp);
        else if (wp == 6 && lp >= 0 && lp <= 100 && lp % 10 == 0) g.s.sharpness = int(lp);
        else if (wp == 7) return 0; // Retired anisotropy bridge ID.
        else if(wp==8&&lp>=0&&lp<=100)g.s.music_volume=int(lp);
        else if(wp==9&&lp>=0&&lp<=100)g.s.sfx_volume=int(lp);
        else if(wp==15&&lp>=0&&lp<=100)g.s.voice_volume=int(lp);
        else if(wp==10&&lp>=0&&lp<=1)g.s.battle_unlocked=lp!=0;
        else if(wp==11&&lp>=0&&lp<=1)g.s.film_filter=lp!=0;
        else if(wp==14&&lp>=0&&lp<=1)g.s.manual_reload=lp!=0;
        else if(wp==13&&lp>=0&&lp<=1)g.s.combat_hud=lp!=0;
        else if(wp==12&&lp>=0&&lp<=1)g.s.dynamic_shadows=lp!=0;
        else return 0;
        save_settings(g.s); KillTimer(h, 2); apply_live(false);
        InvalidateRect(h, NULL, FALSE); return 1;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        const bool perf = launcher_perf(); const double t0 = perf ? launcher_perf_ms() : 0.0;
        paint(dc); EndPaint(h, &ps);
        if (perf) { const double dt = launcher_perf_ms() - t0; if (dt > 16.0) fprintf(stderr, "[launcher-perf] paint %.1f ms (page %d)%c", dt, (int)g.page, 10); }
        return 0; }
    case WM_MOUSEMOVE: {
        if(g_logv.dragging){log_viewer_drag_to(float(logical_y(GET_Y_LPARAM(lp))));InvalidateRect(h,NULL,FALSE);return 0;}
        if(g_upd.notes_drag){upd_notes_drag_to(float(logical_y(GET_Y_LPARAM(lp))));return 0;}
        if(g.srt_layout_drag>=0){move_srt_preview(logical_x(GET_X_LPARAM(lp)),logical_y(GET_Y_LPARAM(lp)));return 0;}
        if(g.srt_drag>=0) {update_srt_slider(g.srt_drag,logical_x(GET_X_LPARAM(lp)),logical_y(GET_Y_LPARAM(lp)));HCURSOR hc=cv_custom_cursor::get(g.s.custom_cursor,true);SetCursor(hc?hc:LoadCursor(NULL,IDC_HAND));return 0;}
        if (g.dd_drag) {
            const float room = g.dd_track.Height - g.dd_thumb.Height;
            if (room > 0 && g.dd_scroll_max > 0) {
                const float ratio = std::clamp((logical_y(GET_Y_LPARAM(lp)) - g.dd_grab - g.dd_track.Y) / room, 0.0f, 1.0f);
                const int next = std::clamp((int)std::lround(ratio * g.dd_scroll_max), 0, g.dd_scroll_max);
                if (next != g.dd_scroll) { g.dd_scroll = next; InvalidateRect(h, NULL, FALSE); }
            }
            return 0;
        }
        if (g.page_drag) { page_drag_to(logical_y(GET_Y_LPARAM(lp))); return 0; }
        int id = hit_at(logical_x(GET_X_LPARAM(lp)), logical_y(GET_Y_LPARAM(lp)));
        if (id != g.hover) { g.hover = id; InvalidateRect(h, NULL, FALSE); }
        { HCURSOR hc = cv_custom_cursor::get(g.s.custom_cursor, id >= 0); SetCursor(hc ? hc : LoadCursor(NULL, id >= 0 ? IDC_HAND : IDC_ARROW)); }
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t);
        return 0; }
    case WM_MOUSEWHEEL:
        if (upd_modal()) {
            POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&point);
            if(g_upd.step==UPD_OFFER&&g_upd.notes_box.Contains(float(logical_x(point.x)),float(logical_y(point.y))))
                upd_notes_scroll_to(g_upd.notes_scroll-float(GET_WHEEL_DELTA_WPARAM(wp))*48.f/WHEEL_DELTA);
            return 0;
        }
        if (g.open_dd >= 0) {
            g.dd_scroll += GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1;
            InvalidateRect(h, NULL, FALSE);
        } else if (g.page == P_LOG && g_logv.max_scroll > 0) {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -4 : 4;
            g_logv.scroll = std::clamp(g_logv.scroll + delta, 0, g_logv.max_scroll);
            g_logv.follow_bottom = (g_logv.scroll >= g_logv.max_scroll);
            InvalidateRect(h, NULL, FALSE);
        } else if (g.page == P_PATCHES && g.patch_scroll_max > 0) {
            g.patch_scroll += GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -60.0f : 60.0f;
            InvalidateRect(h, NULL, FALSE);
        } else if (g.page_scroll_max[g.page] > 0) {
            page_scroll_to(g.page_scroll[g.page] + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -60.0f : 60.0f));
        }
        return 0;
    case WM_MOUSELEAVE: g.hover = -1; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT) { HCURSOR hc = cv_custom_cursor::get(g.s.custom_cursor, g.hover >= 0 || g.srt_drag >= 0); SetCursor(hc ? hc : LoadCursor(NULL, (g.hover >= 0 || g.srt_drag >= 0) ? IDC_HAND : IDC_ARROW)); return TRUE; } break;
    case WM_LBUTTONDOWN: {
        const int id=hit_at(logical_x(GET_X_LPARAM(lp)),logical_y(GET_Y_LPARAM(lp)));
        if(id==ID_LOGTAB_SCROLL&&g.page==P_LOG&&g_logv.max_scroll>0){
            g_logv.dragging=true;log_viewer_drag_to(float(logical_y(GET_Y_LPARAM(lp))));
            SetCapture(h);InvalidateRect(h,NULL,FALSE);return 0;
        }
        if(upd_modal()){
            if(id==ID_UPD_NOTES_THUMB){g_upd.notes_drag=true;g_upd.notes_grab=logical_y(GET_Y_LPARAM(lp))-g_upd.notes_thumb.Y;SetCapture(h);return 0;}
            if(id==ID_UPD_NOTES_TRACK){upd_notes_scroll_to(g_upd.notes_scroll+(logical_y(GET_Y_LPARAM(lp))<g_upd.notes_thumb.Y?-1.f:1.f)*g_upd.notes_view.Height);return 0;}
            click(id);return 0;
        }
        if(g.page==P_SRT&&g.open_dd<0&&(id==ID_SRT_MAIN_MOVE||id==ID_SRT_INV_MOVE||id==ID_GHOST_PANEL_MOVE)){
            g.srt_layout_drag=(id==ID_GHOST_PANEL_MOVE)?2:(id==ID_SRT_INV_MOVE?1:0);const auto panel=srt_layout_panel(g.srt_layout_drag);
            g.srt_grab_x=logical_x(GET_X_LPARAM(lp))-panel.X;g.srt_grab_y=logical_y(GET_Y_LPARAM(lp))+g.page_scroll[P_SRT]-panel.Y;
            g.srt_layout_dirty=false;SetCapture(h);return 0;
        }
        if(g.open_dd<0&&((g.page==P_SRT&&srt_slider_slot(id)>=0)||(g.page==P_CONTROLES&&id==ID_RUMBLE)||(g.page==P_JOGO&&is_audio_slider(id)))) {
            g.srt_drag=id;g.srt_drag_dirty=false;SetCapture(h);
            update_srt_slider(id,logical_x(GET_X_LPARAM(lp)),logical_y(GET_Y_LPARAM(lp)));InvalidateRect(h,NULL,FALSE);return 0;
        }
        if (id == ID_DD_THUMB && g.open_dd >= 0 && g.dd_scroll_max > 0) {
            g.dd_drag = true; g.dd_grab = logical_y(GET_Y_LPARAM(lp)) - g.dd_thumb.Y; SetCapture(h);
            InvalidateRect(h, NULL, FALSE); return 0;
        }
        if (id == ID_DD_TRACK && g.open_dd >= 0 && g.dd_scroll_max > 0) {
            const float my = (float)logical_y(GET_Y_LPARAM(lp));
            const float room = g.dd_track.Height - g.dd_thumb.Height;
            if (room > 0) {
                const float ratio = std::clamp((my - g.dd_thumb.Height * 0.5f - g.dd_track.Y) / room, 0.0f, 1.0f);
                g.dd_scroll = std::clamp((int)std::lround(ratio * g.dd_scroll_max), 0, g.dd_scroll_max);
                g.dd_drag = true; g.dd_grab = g.dd_thumb.Height * 0.5f; SetCapture(h);
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        }
        if (id == ID_PAGE_THUMB) {
            g.page_drag = true; g.page_grab = logical_y(GET_Y_LPARAM(lp)) - g.page_thumb.Y; SetCapture(h);
            InvalidateRect(h, NULL, FALSE); return 0;
        }
        if (id == ID_PAGE_TRACK) {   /* a page up or down, towards the click */
            const float step = PAGE_BOTTOM - 80;
            page_scroll_to(g.page_scroll[g.page] + (logical_y(GET_Y_LPARAM(lp)) < g.page_thumb.Y ? -step : step));
            return 0;
        }
        click(id);return 0;
    }
    case WM_LBUTTONUP:
        if(g_logv.dragging){g_logv.dragging=false;ReleaseCapture();InvalidateRect(h,NULL,FALSE);return 0;}
        if(g_upd.notes_drag){g_upd.notes_drag=false;ReleaseCapture();InvalidateRect(h,nullptr,FALSE);return 0;}
        if(g.srt_layout_drag>=0){finish_srt_drag();return 0;}
        if (g.dd_drag) { g.dd_drag = false; ReleaseCapture(); InvalidateRect(h, NULL, FALSE); return 0; }
        if (g.page_drag) { g.page_drag = false; ReleaseCapture(); InvalidateRect(h, NULL, FALSE); return 0; }
        if(g.srt_drag>=0) {update_srt_slider(g.srt_drag,logical_x(GET_X_LPARAM(lp)),logical_y(GET_Y_LPARAM(lp)));finish_srt_drag();return 0;}break;
    case WM_CAPTURECHANGED: case WM_CANCELMODE: g_upd.notes_drag=false;g.dd_drag=false;g.page_drag = false; finish_srt_drag();return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (upd_modal() && m == WM_KEYDOWN) {   /* Esc: Agora nao / Fechar; Enter: Instalar */
            if(g_upd.step==UPD_OFFER){
                if(wp==VK_HOME){upd_notes_scroll_to(0);return 0;}
                if(wp==VK_END){upd_notes_scroll_to(g_upd.notes_max);return 0;}
                if(wp==VK_NEXT||wp==VK_PRIOR){upd_notes_scroll_to(g_upd.notes_scroll+(wp==VK_NEXT?1.f:-1.f)*(g_upd.notes_view.Height-20));return 0;}
                if(wp==VK_DOWN||wp==VK_UP){upd_notes_scroll_to(g_upd.notes_scroll+(wp==VK_DOWN?24.f:-24.f));return 0;}
            }
            if (wp == VK_ESCAPE) click(g_upd.step == UPD_OFFER ? ID_UPD_LATER : ID_UPD_CLOSE);
            else if (wp == VK_RETURN && g_upd.step == UPD_OFFER) click(ID_UPD_INSTALL);
            return 0;
        }
        if (g.cap == CAP_HOTKEY) {   /* the Shortcuts page: the new key, unless the game or another shortcut has it */
            if (wp == VK_ESCAPE) { g.cap = CAP_NONE; InvalidateRect(h, nullptr, FALSE); return 0; }
            const int vk = vk_from_msg(wp, lp), slot = std::clamp(g.cap_slot, 0, cv_port_hotkeys::COUNT - 1);
            g.cap = CAP_NONE; g.hk_error = hotkey_refusal(vk, slot);
            if (g.hk_error.empty() && g.s.hotkey[slot] != vk) { g.s.hotkey[slot] = vk; changed(); }
            else InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        if(g.cap==CAP_QUICK_EDIT_KEY||g.cap==CAP_QUICK_CONFIRM_KEY){if(wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}const int vk=vk_from_msg(wp,lp);if(g.cap==CAP_QUICK_EDIT_KEY)g.s.quick.edit_key=vk;else g.s.quick.confirm_key=vk;g.cap=CAP_NONE;changed();return 0;}
        if((g.cap==CAP_QUICK_EDIT_BTN||g.cap==CAP_QUICK_CONFIRM_BTN)&&wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}
        if(g.cap==CAP_QUICK_KEY||g.cap==CAP_QUICK_DIR){if(wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}const int vk=vk_from_msg(wp,lp);if(g.cap==CAP_QUICK_KEY)g.s.quick.key=vk;else if(g.cap_slot>=0&&g.cap_slot<4)g.s.quick.keys[g.cap_slot]=vk;g.cap=CAP_NONE;changed();return 0;}
        if(g.cap==CAP_QUICK_BTN&&wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}
        if(g.cap==CAP_RELOAD_KEY){if(wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}g.s.reload_key=vk_from_msg(wp,lp);g.cap=CAP_NONE;changed();return 0;}
        if(g.cap==CAP_RELOAD_BTN&&wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}
        if(g.cap==CAP_PAUSE_KEY){if(wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}g.s.pause_key=vk_from_msg(wp,lp);g.cap=CAP_NONE;changed();return 0;}
        if(g.cap==CAP_GHOST_TOGGLE||g.cap==CAP_GHOST_MODE||g.cap==CAP_GHOST_REREC||g.cap==CAP_GHOST_POWER){
            if(wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}
            const int vk=vk_from_msg(wp,lp);
            if(g.cap==CAP_GHOST_TOGGLE) g.s.ghost_key_toggle=vk;
            else if(g.cap==CAP_GHOST_MODE) g.s.ghost_key_mode=vk;
            else if(g.cap==CAP_GHOST_POWER) g.s.ghost_key_power=vk;
            else g.s.ghost_key_rerec=vk;
            g.cap=CAP_NONE;set_srt_env();changed();return 0;
        }
        if(g.cap==CAP_PAUSE_BTN&&wp==VK_ESCAPE){g.cap=CAP_NONE;InvalidateRect(h,nullptr,FALSE);return 0;}
        if (g.cap == CAP_KEY) {
            if (wp == VK_ESCAPE) { g.cap = CAP_NONE; InvalidateRect(h, NULL, FALSE); return 0; }
            int vk = vk_from_msg(wp, lp);
            if (cv_port_hotkeys::find(unsigned(vk)) >= 0) {   /* a port shortcut (Shortcuts page) would do both */
                wchar_t b[400]; swprintf(b, 400, hotkey_text::get(g_lang, hotkey_text::ErrControls), key_name(vk).c_str());
                g.hk_error = b; g.cap = CAP_NONE; InvalidateRect(h, NULL, FALSE); return 0;
            }
            int* keys = g.s.key[g.cap_action];
            for (int k = 0; k < PAD_KEY_SLOTS; k++) if (keys[k] == vk) keys[k] = 0;   /* once per action */
            keys[g.cap_slot] = vk; g.cap = CAP_NONE; changed(); return 0;
        }
        if (g.cap == CAP_BTN && wp == VK_ESCAPE) { g.cap = CAP_NONE; InvalidateRect(h, NULL, FALSE); return 0; }
        if (wp == VK_ESCAPE && g.open_dd >= 0) { g.open_dd = -1; InvalidateRect(h, NULL, FALSE); return 0; }
        if (g.running && (cv_port_hotkeys::is(cv_port_hotkeys::MENU, (unsigned)wp) || wp == VK_ESCAPE)) { hide_menu(); return 0; }
        if(!g.running&&wp==VK_RETURN&&g.open_dd<0&&(g.page==P_JOGO||g.page==P_INICIO)){click(ID_PLAY);return 0;}
        if (m == WM_SYSKEYDOWN) break;
        return 0;
    case WM_SRT_POSITIONS:sync_srt_positions();return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)!=WA_INACTIVE)sync_srt_positions();
        if(LOWORD(wp)==WA_INACTIVE)finish_srt_drag();
        cv_port_modal::set_launcher(g.running && LOWORD(wp) != WA_INACTIVE);   /* the game ignores input under the menu (one owner: cv_port_modal) */
        /* However it was activated (taskbar, Alt+Tab, a click), come above a
         * fullscreen game, which is topmost; give that up when the game
         * takes the focus back. */
        if (g.running)
            SetWindowPos(h, LOWORD(wp) != WA_INACTIVE ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    case WM_CLOSE:
        finish_srt_drag();
        if(g_upd.step==UPD_DOWNLOADING){g_upd.prog.cancel=true;return 0;}
        if (g_upd.step == UPD_INSTALLING) return 0;   /* half-copied files would be left behind */
        if (g.running) { ShowWindow(h, SW_HIDE); quit_game(); return 0; }
        break;
    case WM_TIMER: {
        if (wp == 7) { KillTimer(h, 7); pad_phys_rumble_off(); return 0; }   /* rumble_test's pulse ends */
        if (wp == 2) {
            KillTimer(h, 2);
            if (GetForegroundWindow() == h || IsWindowVisible(h)) show_menu();
            return 0;
        }
        if (wp == 1) {
            stats_tick(); anim_tick();
            if (const int on = g_cv_ghost_switched.exchange(-1); on >= 0 && g.s.ghost != (on != 0)) {   /* the ghost's own key, in the game */
                g.s.ghost = on != 0; set_srt_env(); changed();
            }
            if (g.page == P_LOG && IsWindowVisible(h)) {
                const uint64_t prev_sz = g_logv.last_size;
                log_viewer_refresh(false);
                if (g_logv.last_size != prev_sz) InvalidateRect(h, NULL, FALSE);
            }
        }
        if (g.running) {   /* L2+R3+R1, all on the same controller, toggles the menu. */
            uint32_t test_combo=0;int test_input=PAD_KIND_NONE;
            for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};if(pad_phys_poll(i,&p)&&cv_launcher_controls::chord_active(p.buttons,cv_launcher_controls::test_chord)){test_combo|=1u<<i;if(!(g.test_combo_prev&(1u<<i)))test_input=p.kind;}}
            if(test_combo&~g.test_combo_prev)PostMessageW(g.hwnd,WM_TEST_MAPS,WPARAM(test_input),0);
            g.test_combo_prev=test_combo;
            uint32_t items_combo=0;   /* R1+R2+L1+L2+triangle: the F6 item menu, as the key (cv_launcher_controls.h) */
            for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};if(pad_phys_poll(i,&p)&&cv_launcher_controls::chord_active(p.buttons,cv_launcher_controls::items_chord))items_combo|=1u<<i;}
            if(items_combo&~g.items_combo_prev)PostMessageW(g.hwnd,WM_ITEM_MENU,0,0);
            g.items_combo_prev=items_combo;
            {   /* R1+R2+L1+L2 held, then Start+Select: return to the title screen, as F2 (cv_launcher_controls.h title_chord_rising) */
                int title_input=PAD_KIND_NONE;bool title_fire=false;
                for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};if(!pad_phys_poll(i,&p)){g.title_pad_prev[i]=0;continue;}
                    if(cv_launcher_controls::title_chord_rising(g.title_pad_prev[i],p.buttons)){title_fire=true;title_input=p.kind;}
                    g.title_pad_prev[i]=p.buttons;}
                if(title_fire)PostMessageW(g.hwnd,WM_TITLE_RETURN,WPARAM(title_input),0);
            }
            uint32_t combo = 0;
            for (int i = 0; i < PAD_PHYS_MAX; i++) {
                PadPhys p; if (!pad_phys_poll(i, &p)) continue;
                if (cv_launcher_controls::chord_active(p.buttons,cv_launcher_controls::menu_chord)) combo |= 1u << i;
            }
            if (combo & ~g.combo_prev) toggle_menu();
            g.combo_prev = combo;
            uint32_t tcombo = 0;   /* R1+R2+L1+L2+square: texture mods on or off */
            for (int i = 0; i < PAD_PHYS_MAX; i++) {
                PadPhys p; if (!pad_phys_poll(i, &p)) continue;
                if (cv_launcher_controls::chord_active(p.buttons, cv_launcher_controls::tex_chord)) tcombo |= 1u << i;
            }
            if (tcombo & ~g.tex_combo_prev) toggle_textures("R1+R2+L1+L2+square");
            g.tex_combo_prev = tcombo;
            uint32_t scombo=0;
            for(int i=0;i<PAD_PHYS_MAX;i++) {PadPhys p;if(!pad_phys_poll(i,&p))continue;
                if(cv_launcher_controls::chord_active(p.buttons,cv_launcher_controls::srt_chord))scombo|=1u<<i;}
            if(scombo&~g.srt_combo_prev)toggle_srt();g.srt_combo_prev=scombo;
            uint32_t shot=0;   /* R1+R2+L1+L2+R3: a screenshot, as F10 */
            for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};if(pad_phys_poll(i,&p)&&cv_launcher_controls::chord_active(p.buttons,cv_launcher_controls::shot_chord))shot|=1u<<i;}
            if(shot&~g.shot_combo_prev)rsx_win_request_screenshot();g.shot_combo_prev=shot;
            if(g.s.pause_button>=0&&g.s.pause_button<PB_COUNT&&g.cap!=CAP_PAUSE_BTN){
                uint32_t pb=0;const uint32_t bit=1u<<g.s.pause_button;
                for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};if(pad_phys_poll(i,&p)&&(p.buttons&bit))pb|=1u<<i;}
                if(pb&~g.pause_btn_prev)cv_focus_pause_toggle();
                g.pause_btn_prev=pb;
            } else g.pause_btn_prev=0;
        }
        /* controller status + button capture */
        std::wstring st; int cnt = 0;
        for (int i = 0; i < PAD_PHYS_MAX; i++) {
            PadPhys p; if (!pad_phys_poll(i, &p)) continue;
            if (cnt++ == 0)
                st = (p.kind == PAD_KIND_XINPUT) ? L"Xbox" : (p.kind == PAD_KIND_SWITCH) ? L"Nintendo Switch"
                   : (p.kind == PAD_KIND_DS4) ? L"DualShock 4" : L"DualSense";
        }
        int kind = 0;
        for (int i = 0; i < PAD_PHYS_MAX && !kind; i++) { PadPhys p; if (pad_phys_poll(i, &p)) kind = p.kind; }
        if (const char* pv = getenv("CV_PAD_PREVIEW")) {   /* show a model without that controller (1..4) */
            kind = atoi(pv); cnt = kind ? 1 : 0;
            st = kind == PAD_KIND_XINPUT ? L"Xbox" : kind == PAD_KIND_DS4 ? L"DualShock 4" : kind == PAD_KIND_SWITCH ? L"Nintendo Switch"
               : kind ? L"DualSense" : L"";
        }
        bool redraw = st != g.pad_status || cnt != g.pad_count || kind != g.pad_kind;
        if(g.page==P_MODS && IsWindowVisible(h) && g.s.tex_dump) {
            static ULONGLONG last_dump_scan=0;const auto now=GetTickCount64();
            if(now-last_dump_scan>=1000) {
                last_dump_scan=now;const int count=count_png(tex_dump_folder(),false);
                if(count!=g.tex_dumped){g.tex_dumped=count;redraw=true;}
            }
        }
        {
            static uint64_t previous=~uint64_t(0);static bool was_exporting=false;
            const auto e=cv_texture_export_status();
            const uint64_t key=uint64_t(e.files)<<32|uint64_t(e.written)<<4|uint64_t(e.running)<<3|uint64_t(e.finished)<<2|uint64_t(e.failed)<<1|e.canceled;
            if(key!=previous){previous=key;if(g.page==P_MODS)redraw=true;}
            if(was_exporting&&!e.running){g.tex_rep=-1;if(g.page==P_MODS)redraw=true;}
            was_exporting=e.running;
        }
        g.pad_status = st; g.pad_count = cnt; g.pad_kind = kind;
        if((g.cap==CAP_QUICK_EDIT_KEY||g.cap==CAP_QUICK_CONFIRM_KEY)&&GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}
        if(g.cap==CAP_HOTKEY&&GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}
        if(g.cap==CAP_QUICK_EDIT_BTN||g.cap==CAP_QUICK_CONFIRM_BTN){for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);uint32_t pressed=p.buttons&~g.pad_prev[i];g.pad_prev[i]=p.buttons;for(int b=0;b<PB_COUNT;b++)if(pressed&(1u<<b)){if(g.cap==CAP_QUICK_EDIT_BTN)g.s.quick.edit_button=b;else g.s.quick.confirm_button=b;g.cap=CAP_NONE;changed();return 0;}}if(GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}}
        if((g.cap==CAP_QUICK_KEY||g.cap==CAP_QUICK_DIR)&&GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}
        if(g.cap==CAP_QUICK_BTN){for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);uint32_t pressed=p.buttons&~g.pad_prev[i];g.pad_prev[i]=p.buttons;for(int b=0;b<PB_COUNT;b++)if(pressed&(1u<<b)){g.s.quick.button=b;g.cap=CAP_NONE;changed();return 0;}}if(GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}}
        if(g.cap==CAP_RELOAD_KEY&&GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}
        if(g.cap==CAP_RELOAD_BTN){for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);uint32_t pressed=p.buttons&~g.pad_prev[i];g.pad_prev[i]=p.buttons;for(int b=0;b<PB_COUNT;b++)if(pressed&(1u<<b)){g.s.reload_button=b;g.cap=CAP_NONE;changed();return 0;}}if(GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}}
        if(g.cap==CAP_PAUSE_KEY&&GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}
        if(g.cap==CAP_PAUSE_BTN){for(int i=0;i<PAD_PHYS_MAX;i++){PadPhys p{};pad_phys_poll(i,&p);uint32_t pressed=p.buttons&~g.pad_prev[i];g.pad_prev[i]=p.buttons;for(int b=0;b<PB_COUNT;b++)if(pressed&(1u<<b)){g.s.pause_button=b;g.cap=CAP_NONE;changed();return 0;}}if(GetTickCount64()-g.cap_since>10000){g.cap=CAP_NONE;redraw=true;}}
        if (g.cap == CAP_BTN) {
            for (int i = 0; i < PAD_PHYS_MAX; i++) {
                PadPhys p; pad_phys_poll(i, &p);
                uint32_t mask=cv_binding_mask(&p),pressed = mask & ~g.pad_prev[i];
                g.pad_prev[i] = mask;
                for (int b = 0; b < CV_BINDING_COUNT && pressed; b++)
                    if (pressed & (1u << b)) {
                        int* btns = g.s.btn[g.cap_action];
                        for (int k = 0; k < PAD_BTN_SLOTS; k++) if (btns[k] == b) btns[k] = -1;   /* once per action */
                        btns[g.cap_slot] = b; g.cap = CAP_NONE; changed(); return 0;
                    }
            }
            if (GetTickCount64() - g.cap_since > 10000) { g.cap = CAP_NONE; redraw = true; }
        }
        if (redraw) InvalidateRect(h, NULL, FALSE);
        return 0; }
    case WM_DESTROY: cv_texture_export_cancel(); PostQuitMessage(0); return 0;
    }
    if (m == WM_TOGGLE_MENU) { toggle_menu(); return 0; }
    if (m == WM_TOGGLE_TEXTURES) { toggle_textures("F9"); return 0; }
    if(m==WM_TOGGLE_SRT) {toggle_srt();return 0;}
    if(m==WM_UPDATE) {upd_message(wp,lp);return 0;}
    if(m==WM_TEST_MAPS) {if(g.running)cv_test_tools_show(g.hwnd,g.s.game,g_lang,int(wp));return 0;}
    if(m==WM_ITEM_MENU) {if(g.running&&g.s.items_menu)cv_item_menu_toggle(g.s.game,g_lang);return 0;}   /* off: F6 does nothing */
    if(m==WM_TITLE_RETURN) {if(g.running)cv_title_return_toggle(g_lang,int(wp));return 0;}
    return DefWindowProcW(h, m, wp, lp);
}

void set_env(const char* k, const std::string& v) { _putenv_s(k, v.c_str()); }

/* In-game icons (button_icons.cpp): auto follows the first controller. */
void set_icon_env()
{
    const char* v = g.s.layout == 4 ? "switch" : g.s.layout == 3 ? "keyboard" : g.s.layout == 2 ? "auto" : g.s.layout == 1 ? "xbox" : "ps";
    set_env("CV_BUTTON_ICONS", v);
    /* The controls follow the icons, so the 360 manual shown is what the pad
     * does: Xbox icons, 360 layout (on any controller); auto, Xbox pads only.
     * Switch icons go with the PlayStation layout (ZL/ZR are L2/R2). */
    set_env("PAD_360_LAYOUT", g.s.layout == 2 || g.s.layout == 3 ? "auto" : g.s.layout == 1 ? "on" : "off");
}
void set_env_default(const char* k, const char* v) { if (!getenv(k)) _putenv_s(k, v); }

/* The shader loading note's words, in the launcher's language. The game
 * reads them as it draws, so a language picked while it runs shows too. */
void set_note_text_env()
{
    set_env("SHADER_NOTE_TEXT", save_utf8(fs::path(std::wstring(T(S_SH_NOTE_LOADING)) + L"|" + T(S_SH_NOTE_LOADED))));
    /* The first-start shader screen (cv_loading_screen.cpp): title|subtitle. */
    { static const wchar_t* const screen[LANG_COUNT]={
        L"COMPILANDO SHADERS|Só na primeira vez após instalar ou atualizar. O jogo começa assim que terminar.",
        L"COMPILING SHADERS|Only on the first start after an install or update. The game starts when this is done.",
        L"COMPILANDO SHADERS|Solo la primera vez tras instalar o actualizar. El juego empieza al terminar.",
        L"シェーダーをコンパイル中|インストールまたは更新後の初回のみです。完了するとゲームが始まります。",
        L"COMPILATION DES SHADERS|Uniquement au premier lancement après une installation ou une mise à jour. Le jeu démarre ensuite.",
        L"SHADER WERDEN KOMPILIERT|Nur beim ersten Start nach Installation oder Update. Danach startet das Spiel.",
        L"COMPILAZIONE SHADER|Solo al primo avvio dopo l'installazione o un aggiornamento. Il gioco parte al termine.",
        L"KOMPILACJA SHADEROW|Tylko przy pierwszym uruchomieniu po instalacji lub aktualizacji. Gra ruszy po zakończeniu.",
        L"SHADER DERLENIYOR|Yalnızca kurulum veya güncellemeden sonraki ilk açılışta. Bitince oyun başlar.",
        L"جارٍ تجميع المظللات|فقط عند أول تشغيل بعد التثبيت أو التحديث. تبدأ اللعبة عند الانتهاء.",
        L"正在编译着色器|仅在安装或更新后首次启动时进行。完成后游戏将开始。",
        L"셰이더 컴파일 중|설치 또는 업데이트 후 처음 실행할 때만 진행됩니다. 완료되면 게임이 시작됩니다.",
        L"КОМПИЛЯЦИЯ ШЕЙДЕРОВ|Только при первом запуске после установки или обновления. Игра начнётся по завершении."};
      set_env("SHADER_SCREEN_TEXT", save_utf8(fs::path(std::wstring(screen[g_lang>=0&&g_lang<LANG_COUNT?g_lang:1])))); }
    set_env("SCREENSHOT_TEXT", save_utf8(fs::path(std::wstring(T(S_SHOT_SAVED)) + L"|" + T(S_SHOT_FAILED))));
}

/* Texture mods (rsx_texture_pack.h). The game reads the switches again as it
 * runs, so turning them on or off here acts at once. */
void set_srt_env()
{
    const int lang=cv_srt_i18n::selection(g.s.srt_language,g_lang);
    set_env("SRT",g.s.srt?"1":"0");
    const char* keys[]={"SRT_NAME","SRT_HEALTH","SRT_TIME","SRT_STATS","SRT_INVENTORY","SRT_LRT"};
    for(int i=0;i<6;i++)set_env(keys[i],g.s.srt_parts[i]?"1":"0");
    set_env("SRT_HITS",g.s.srt_hits?"1":"0");
    set_env("SRT_OPACITY",std::to_string(g.s.srt_opacity));
    set_env("SRT_INVENTORY_POS",g.s.srt_inventory_below?"below":"side");
    set_env("SRT_WINDOW",g.s.srt_window?"1":"0");
    set_env("SRT_FREE",g.s.srt_free?"1":"0");set_env("SRT_SEPARATE",g.s.srt_separate?"1":"0");
    set_env("SRT_INVENTORY_SCALE",std::to_string(g.s.srt_inventory_scale));
    set_env("SRT_MAIN_X",std::to_string(g.s.srt_main_x));set_env("SRT_MAIN_Y",std::to_string(g.s.srt_main_y));
    set_env("SRT_INV_X",std::to_string(g.s.srt_inv_x));set_env("SRT_INV_Y",std::to_string(g.s.srt_inv_y));
    set_env("SRT_BORDER",g.s.srt_border?"1":"0");
    set_env("SRT_BOSS_BAR",g.s.srt_boss_bar==1?"top":g.s.srt_boss_bar==2?"bottom":"panel");
    set_env("SRT_ENEMIES",std::to_string(g.s.srt_enemies));set_env("SRT_SCALE",std::to_string(g.s.srt_scale));
    const char* corners[]={"tl","tr","bl","br"};set_env("SRT_CORNER",corners[g.s.srt_corner]);
    set_env("SRT_LANGUAGE",k_lang_id[lang]);
    const std::wstring credit=srt_credit_text(lang);
    set_env("SRT_CREDIT",save_utf8(fs::path(credit)));
    const int ids[]={S_SRT_HEALTH,S_SRT_TIME,S_SRT_SAVE,S_SRT_RETRY,S_SRT_ENEMIES,S_SRT_INVENTORY,S_SRT_EQUIPPED,
        S_SRT_FINE,S_SRT_CAUTION,S_SRT_DANGER,S_SRT_POISON,S_SRT_GAS,S_SRT_DEAD,S_SRT_WAIT,S_SRT_EMPTY,S_SRT_BOSS,S_SRT_PHASE,S_SRT_LRT};
    std::wstring words;for(int id:ids) {if(!words.empty())words+=L"|";words+=k_str[lang][id];}
    set_env("SRT_TEXT",save_utf8(fs::path(words)));cv_srt_configure_env();
    set_env("CV_GHOST",g.s.ghost?"1":"0");
    set_env("CV_GHOST_PRACTICE",g.s.ghost_practice?"1":"0");
    set_env("CV_GHOST_PANEL",g.s.ghost_panel?"1":"0");
    set_env("CV_GHOST_CORNER",std::to_string(g.s.ghost_corner));
    set_env("CV_GHOST_ROWS",std::to_string(g.s.ghost_rows));
    set_env("CV_GHOST_POS_X",std::to_string(g.s.ghost_panel_x));
    set_env("CV_GHOST_POS_Y",std::to_string(g.s.ghost_panel_y));
    set_env("CV_GHOST_FIGURE",std::to_string(g.s.ghost_figure));
    set_env("CV_GHOST_TRAIL",std::to_string(g.s.ghost_trail));
    set_env("CV_GHOST_OPACITY",std::to_string(g.s.ghost_opacity));
    set_env("CV_GHOST_PANEL_SCALE",std::to_string(g.s.ghost_panel_scale));
    set_env("CV_GHOST_PANEL_OPACITY",std::to_string(g.s.ghost_panel_opacity));
    set_env("CV_GHOST_KEY_TOGGLE",std::to_string(g.s.ghost_key_toggle));
    set_env("CV_GHOST_KEY_MODE",std::to_string(g.s.ghost_key_mode));
    set_env("CV_GHOST_KEY_REREC",std::to_string(g.s.ghost_key_rerec));
    set_env("CV_GHOST_KEY_POWER",std::to_string(g.s.ghost_key_power));
    set_env("CV_GHOST_LANG",std::to_string(g_lang));
}

void set_texture_env()
{
    if(g.s.tex_dir.empty()){
        std::error_code ec;fs::create_directories(tex_folder()/texture_game_code(),ec);
    }
    {
        std::error_code ec;if(g.s.skin_dir.empty())fs::create_directories(skin_folder(),ec);
        set_env("CV_SKIN_DIR", save_utf8(skin_folder()));
    }
    set_env("TEXTURE_DIR", save_utf8(tex_folder()));
    set_env("TEXTURE_GAME", save_utf8(fs::path(texture_game_code())));
    set_env("TEXTURE_DUMP_DIR", save_utf8(tex_dump_folder()));
    texpack_set_dump_directory(tex_dump_folder().c_str());
    texpack_set_dump_format(g.s.tex_dds);
    // Built-in game localization is independent of optional user texture mods.
    const auto translation=texture_executable_directory().parent_path()/L"assets"/L"ptbr-textures"/GAME_CODE;
    const bool translated=g.s.game_text_ptbr && std::wcscmp(GAME_CODE,L"NPJB00135")!=0;
    set_env("CV_PTBR_TEXTURE_DIR",translated?save_utf8(translation):"");
    set_env("TEXTURE_REPLACE", g.s.tex_replace ? "1" : "0");
    set_env("TEXTURE_DUMP", g.s.tex_dump && !g.s.tex_dump_all ? "1" : "0");
    texpack_flags_changed();
}

/* PERF_OVERLAY from the settings: empty while the overlay is off. The game
 * reads it again twice a second, so a change shows at once. */
void set_overlay_env()
{
    std::string items;
    if (g.s.overlay)
        for (int i = 0; i < NOVERLAY; i++)
            if ((g.s.overlay_items >> i) & 1) items += (items.empty() ? "" : ",") + std::string(k_overlay_items[i].id);
    set_env("PERF_OVERLAY", items);
    const char* corners[] = { "tl", "tr", "bl", "br" };
    set_env("PERF_OVERLAY_CORNER", corners[g.s.overlay_corner]);
    set_env("PERF_OVERLAY_LAYOUT", "column");
    const char* scales[] = { "0.75", "1", "1.35" };
    set_env("PERF_OVERLAY_SCALE", scales[g.s.overlay_size]);
    set_env("PERF_OVERLAY_BG", g.s.overlay_text_only ? "0" : "1");
}

/* PAD_BTNMAP / PAD_KEYMAP from the settings: read by the pad at start, and by
 * the button icons whenever they change (the keys drawn in the game). */
void set_map_env()
{
    std::string bm, km;
    for (int a = 0; a < PA_COUNT; a++) {
        bm += std::string(k_pad_action_id[a]) + "=";
        km += std::string(k_pad_action_id[a]) + "=";
        for (int k = 0; k < PAD_BTN_SLOTS; k++) bm += std::string(k ? "+" : "") + cv_binding_id(g.s.btn[a][k]);
        for (int k = 0; k < PAD_KEY_SLOTS; k++) km += (k ? "+" : "") + std::to_string(g.s.key[a][k]);
        if (a + 1 < PA_COUNT) { bm += ","; km += ","; }
    }
    set_env("PAD_BTNMAP", bm);
    set_env("PAD_KEYMAP", km);
}
std::string narrow(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, NULL, 0, NULL, NULL);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, NULL, NULL);
    return s;
}

HANDLE s_play_ev;

extern "C" int npdrm_self_decrypt(const char* self_path, const char* rap_path, const char* out_path);
extern "C" int edat_sha1_file(const char* path, unsigned char out[20]);

/* The SHA-1 of a file as 40 lowercase hex digits, or "" if it cannot be read. */
std::string file_sha1_hex(const std::string& path)
{
    unsigned char h[20];
    if (edat_sha1_file(path.c_str(), h) != 0) return "";
    char hex[41];
    for (int i = 0; i < 20; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
    return hex;
}

/* True if the ELF is the exact one the recompiled code came from (or, for the
 * Japanese version, the other edition with the same code: elf_sha1_alt). */
bool eboot_matches(const std::string& elf)
{
    const std::string hex = file_sha1_hex(elf);
    if (hex.empty()) return false;
    const char* alt = own_version().elf_sha1_alt;
    return hex == GAME_ELF_SHA1 || (alt && hex == alt);
}

/* The game runs from the plain ELF. A PSN copy only has the encrypted
 * EBOOT.BIN, so it is decrypted once with the .rap (the same steps RPCS3
 * takes) into eboot_cache beside the shader cache, and reused while it is
 * newer than the EBOOT.BIN and was made from this same EBOOT.BIN (its SHA-1
 * is kept in EBOOT.src beside it): two folders of one version, such as the
 * two Japanese editions, share the cache path, and an ELF decrypted from one
 * must not be run with the other's files. A folder that already holds a
 * decrypted USRDIR/EBOOT.elf and no EBOOT.BIN is used as it is. */
int prepare_eboot()
{
    std::error_code ec;
    const fs::path usr = fs::path(g.s.game) / L"USRDIR", bin = usr / L"EBOOT.BIN";
    if (!fs::exists(bin, ec)) {
        g.eboot = narrow((usr / L"EBOOT.elf").wstring());
        return eboot_matches(g.eboot) ? 0 : S_EBOOT_MISMATCH;
    }
    /* A decrypted EBOOT.elf beside the EBOOT.BIN, if it is the right one. */
    if (fs::exists(usr / L"EBOOT.elf", ec) && eboot_matches(narrow((usr / L"EBOOT.elf").wstring()))) {
        g.eboot = narrow((usr / L"EBOOT.elf").wstring());
        return 0;
    }
    /* The licence is per version: the one chosen may be the other version's,
     * so take this version's from the same folder when the name says so. */
    const std::wstring rap = rap_for_game(g.s, GAME_CODE);
    wchar_t cwd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, cwd);
    const fs::path out = fs::path(cwd) / L"eboot_cache" / GAME_CODE / L"EBOOT.elf";
    const fs::path src = out.parent_path() / L"EBOOT.src";
    g.eboot = narrow(out.wstring());
    const std::string bin_sha1 = file_sha1_hex(narrow(bin.wstring()));
    std::string cached_from;
    { std::ifstream f(src); std::getline(f, cached_from); }
    if (!fs::exists(out, ec) || fs::last_write_time(out, ec) < fs::last_write_time(bin, ec) ||
        bin_sha1.empty() || cached_from != bin_sha1) {
        /* An empty licence is tried too: a free-licence EBOOT needs none. */
        fs::create_directories(out.parent_path(), ec);
        fs::remove(src, ec);
        if (npdrm_self_decrypt(narrow(bin.wstring()).c_str(), narrow(rap).c_str(), g.eboot.c_str()) != 0)
            return S_DECRYPT_FAIL;
        std::ofstream(src) << bin_sha1 << '\n';
    }
    if (eboot_matches(g.eboot)) return 0;
    fs::remove(out, ec);            /* not this version: do not keep it as a cache */
    fs::remove(src, ec);
    return S_EBOOT_MISMATCH;
}

/* The title of the chosen folder (its PARAM.SFO), or "" if it has none. */
std::wstring folder_code()
{
    return widen(sfo_field(fs::path(g.s.game) / L"PARAM.SFO", "TITLE_ID").c_str());
}

/* The chosen folder is the other version: start its executable, which reads
 * the settings just saved and plays at once (CV_LAUNCHER_AUTOPLAY), and leave. */
void start_other_version()
{
    /* The comparison build is deployed only to JP. Do not silently hand off
     * to a sibling executable that does not implement the comparison policy. */
    if(opt30_comparison()) { g.page=P_JOGO; g.play_msg=T(S_EBOOT_MISMATCH); return; }
    const GameVersion* v = version_of(folder_code());
    const std::wstring exe = v ? sibling_exe(*v) : L"";
    if (exe.empty()) { g.page = P_JOGO; g.play_msg = T(S_SET_FOLDER_FIRST); return; }
    set_env("CV_LAUNCHER_AUTOPLAY", "1");
    wchar_t cwd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, cwd);
    std::wstring cmd = L"\"" + exe + L"\"";
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe.c_str(), &cmd[0], NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi)) {
        set_env("CV_LAUNCHER_AUTOPLAY", "");
        g.page = P_JOGO; g.play_msg = T(S_SET_FOLDER_FIRST); return;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    ExitProcess(0);
}

void start_game()
{
    Settings s = g.s;
    if(std::wcscmp(GAME_CODE,L"NPJB00135")==0){s.game_text_ptbr=0;s.original_language=0;}
    wchar_t text_exe[MAX_PATH]={};GetModuleFileNameW(nullptr,text_exe,MAX_PATH);
    const fs::path text_root=fs::path(text_exe).parent_path().parent_path()/L"assets"/GAME_CODE;
    if(s.game_text_ptbr && !fs::is_regular_file(text_root/L"rm_0000.arc") && !fs::is_regular_file(text_root/L"rdx_lnk/rm_0000.arc.cvp")) {
        MessageBoxW(g.hwnd,L"PT-BR translation files missing: rdx_lnk/rm_0000.arc.cvp",ptbr_ui(0),MB_OK|MB_ICONERROR);return;
    }
    set_env("CV_PTBR_ASSET_ROOT",s.game_text_ptbr?narrow(text_root.wstring()):"");
    set_env("CV_NATIVE_LANGUAGE_ROOT","");
    if(!std::strcmp(CV_TITLE_ID,"NPUB30467")&&!s.game_text_ptbr&&s.original_language!=0&&s.original_language!=2){
        const auto base=fs::path(s.region_game[0]);fs::path locale;
        for(const auto& prefix:{base,base/L"PS3_GAME"}){
            const auto candidate=prefix/L"USRDIR/BHCV/nativePS3/biocv_disc"/cv_native_language::folder(s.original_language);
            if(fs::is_regular_file(candidate/L"system/sysmes.msb")){locale=candidate;break;}
        }
        if(locale.empty()){
            MessageBoxW(g.hwnd,g_lang==LANG_PT?L"Para usar este idioma na versão americana, adicione sua instalação europeia à biblioteca. Os arquivos originais serão apenas lidos.":L"To use this language with the US version, add your European game installation to the library. Original files are read only.",ptbr_ui(0),MB_OK|MB_ICONINFORMATION);return;
        }
        set_env("CV_NATIVE_LANGUAGE_ROOT",narrow(locale.wstring()));
        std::fprintf(stderr,"[LANGUAGE-US] using original EU resources: %s; read only\n",narrow(locale.wstring()).c_str());
    }

    const bool smooth=s.fps>=1&&!opt30_comparison();
    /* "Improved confirmation" is no longer a choice: it keeps short presses that
     * fall between the 30 Hz logic ticks at 60 FPS (menus, inventory), and the
     * game stays as it was at 30 FPS. */
    for(int i=0;i<E_COUNT;i++)set_env(enhancement_env[i],(i==E_SMOOTH?smooth:i==E_INPUT?s.fps>=1:s.enhancements[i])?"1":"0");
    set_env("CV_INVENTORY_UI_SMOOTH",smooth?"1":"0");
    set_env("CV_NO_LETTERBOX",s.no_letterbox?"1":"0");
    set_env("CV_DEPTH_OF_FIELD",s.enhancements[E_DOF]?"0":"1");
    if(smooth){set_env("CV_POSE_REPLAY","0");set_env("CV_FIFO_NOTIFY","1");set_env("GCM_PARK_GRACE_MS","5000");set_env("SPU_TASK_POOL","1");}
    const int system_language=cv_original_language::system_language(s.original_language,CV_TITLE_ID,s.game_text_ptbr);
    set_env("PS3_SYSTEM_LANGUAGE",std::to_string(system_language));
    std::fprintf(stderr,"[LANGUAGE] original=%ls title=%s PS3=%d PT-BR=%d\n",
                 cv_original_language::keys[s.original_language],CV_TITLE_ID,system_language,s.game_text_ptbr);
    /* Match the tested normal CMD when opening the executable directly.
     * An explicit compiler override remains available to diagnostic launchers. */
    set_env("SHADER_COMPILER",s.shader_compiler?"fxc":"dxc");
    if(!getenv("CV_RENDERER"))set_env("CV_RENDERER",s.renderer?"dx11":"dx12");
    std::fprintf(stderr,"[RENDERER] requested=%s (default=dx12)\n",s.renderer?"dx11":"dx12");
    std::fprintf(stderr,"[SUPPORT-SHADERS] requested=%s; change requires restart; separate compiler caches\n",s.shader_compiler?"fxc":"dxc");
    /* SPU task threads are reused instead of one CreateThread per task
     * (~2000 tasks/s in the heavy JP room): ~50 -> ~53 real FPS uncapped.
     * An explicit SPU_TASK_POOL=0 still selects the old detached threads. */
    const char* pool_env=std::getenv("SPU_TASK_POOL");
    if(!pool_env||!*pool_env)set_env("SPU_TASK_POOL","1");
    // Preserve the normal runner's port-root cache even when launched by an
    // editor, shortcut, or Explorer with a different working directory.
    SetCurrentDirectoryW(port_directory().c_str());
    set_env("PS3_VFS_ROOT", narrow(s.game));
    set_env("CV_TROPHIES",s.trophies?"1":"0");
    set_env("CV_TROPHY_NOTIFICATIONS",s.trophy_notifications?"1":"0");
    set_env("CV_TROPHY_CORNER",std::to_string(s.trophy_corner));
    cv_trophy_popup::corner(s.trophy_corner);
    set_env("CV_TROPHY_LANGUAGE",std::to_string(g_lang));
    set_env("PS3_SAVE_ROOT", s.saves.empty() ? "" : save_utf8(save_folder()));
    const auto rap = rap_for_game(s, GAME_CODE);
    if (!rap.empty()) set_env("PS3_RAP_DIR", narrow(fs::path(rap).parent_path().wstring()));
    if (!s.fw.empty()) set_env("PS3_DEV_FLASH", narrow(s.fw));
    const char* bench_res = std::getenv("CV_BENCH_RES_SCALE");
    set_env("RES_SCALE", (bench_res && *bench_res) ? bench_res : k_res[s.res].scale);
    set_env("WINDOW_MODE", k_mode_env[s.mode]);
    set_env("DISPLAY_MONITOR", narrow(s.monitor));
    set_env("AA_MODE", std::to_string(s.aa));
    set_env("CV_DISCORD", s.discord ? "1" : "0");
    set_env("RSX_ANISO", "0");
    /* Opt-in 60 FPS: preserve native 30 Hz gameplay, blend render poses.
     * The accelerated RAW benchmark remains a separate diagnostic shortcut. */
    const char* diagnostic_env=std::getenv("CV_FPS_DIAGNOSTIC");
    const bool fps_diagnostic=diagnostic_env&&std::strcmp(diagnostic_env,"1")==0;
    const char* native_env=std::getenv("CV_SMOOTH_ANIMATION");
    const bool native_camera=native_env&&std::strcmp(native_env,"1")==0;
    /* Uncapped benchmark (its own shortcut only): vblank at 1000 Hz and no
     * frame generation, so the counter shows the real ceiling. */
    const char* unlocked_env=std::getenv("CV_FPS_UNLOCKED");
    const int fps_idx=std::clamp(s.fps,0,FPS_COUNT-1);
    const int cap_hz=k_fps_caps[fps_idx];
    const bool fps_unlocked=(!opt30_comparison()&&fps_idx>=FPS_UNLIMITED_IDX)||(fps_diagnostic&&unlocked_env&&std::strcmp(unlocked_env,"1")==0);
    set_env("CV_FPS_UNLOCKED", fps_unlocked?"1":"");
    if(opt30_comparison() || (!fps_diagnostic && fps_idx==0)) {
        set_env("CV_FPS_TEST_60", "");set_env("CV_FPS_BENCHMARK_RAW", "");set_env("CV_FPS_CAP", "");
        set_env("CV_RENDER_INTERPOLATION", "");set_env("VBLANK_HZ", "60");set_env("CV_POSE_COMPUTE","");set_env("CV_FSR_FRAME_GENERATION","");
    } else if (fps_idx >= 1 || fps_diagnostic) {
        const int target_hz=fps_unlocked?1000:(fps_diagnostic?60:cap_hz);
        set_env("CV_FPS_TEST_60", "1");
        set_env("CV_FPS_CAP", std::to_string(target_hz));
        if(!fps_diagnostic)set_env("CV_FPS_BENCHMARK_RAW", "");
        if(!fps_diagnostic)set_env("CV_RENDER_INTERPOLATION", native_camera?"0":"1");
        set_env("VBLANK_HZ", target_hz == 60 ? "60" : "1000");
        if(!fps_diagnostic){set_env("CV_POSE_CPU_BLEND","1");set_env("CV_POSE_CPU","");set_env("CV_POSE_COMPUTE",s.pose_device?"1":"");}
    }
    if(!opt30_comparison()&&(fps_idx>=1||fps_diagnostic)){
        /* Existing CPU/GPU benchmarks remain comparable after saving FSR on. */
        set_env("CV_FSR_FRAME_GENERATION",!fps_diagnostic&&s.frame_generation&&frame_generation_allowed()?"1":"");
    }
    const bool fg_on=!fps_diagnostic&&fps_idx>=1&&s.frame_generation&&frame_generation_allowed();
    const bool vsync_on=!opt30_comparison()&&!fps_diagnostic&&s.vsync&&!fg_on;
    const int pace_hz=fps_diagnostic?0:frame_pace_target(s);
    std::fprintf(stderr,"[FRAME-PACING] region=%s smooth=%d fps_cap=%d unlocked=%d fg_requested=%d legacy_pose_interpolation=%s vsync=%d pace_hz=%d\n",CV_TITLE_ID,int(native_camera),fps_idx==0?30:(fps_unlocked?1000:cap_hz),int(fps_unlocked),int(s.frame_generation),native_camera?"off":"on",int(vsync_on),pace_hz);
    set_env("CV_FRAME_PACE",pace_hz?"1":"");
    set_env("CV_FRAME_PACE_HZ",pace_hz==60?"60":pace_hz==30?"30":"");
    set_env("VSYNC",vsync_on?"1":"");
    if(!fps_diagnostic) {
        for(const char* name:{"CV_POSE_PROFILE","CV_POSE_SEARCH_PROFILE","CV_FRAME_PROFILE",
                             "CV_FRAME_DETAIL","CV_PRODUCER_PROFILE"})set_env(name,"");
    }
    set_env("CV_BRIGHTNESS", std::to_string(s.brightness));
    set_env("CV_CONTRAST", std::to_string(s.contrast));
    set_env("CV_SATURATION", std::to_string(s.saturation));
    rsx_win_set_color_adjust(s.brightness, s.contrast);
    rsx_win_set_saturation(s.saturation);
    set_env("CV_SHARPNESS", std::to_string(s.sharpness));
    rsx_win_set_sharpness(s.sharpness);
    set_icon_env();
    set_rumble_env();
    s.patch[0] = (s.door_skip_mode > 0);
    std::string pl;
    for (int i = 0; i < NPATCHES; i++)
        if (s.patch[i]) pl += (pl.empty() ? "" : ",") + std::string(k_patches[i].id);
    if (s.door_skip_mode >= 2) pl += (pl.empty() ? "" : ",") + std::string("cv_door_fast");
    if (s.door_skip_mode >= 3) pl += (pl.empty() ? "" : ",") + std::string("cv_door_supreme");
    set_env("PS3_PATCHES", pl);
    cv_cheats_set(s.patch[2],s.patch[3],s.patch[4]);
    cv_item_menu_enable(s.items_menu);
    cv_focus_pause_enable(s.focus_pause);   /* also when nothing changed before Jogar */
    cv_focus_pause_label(T(S_PAUSED));
    set_map_env();
    set_overlay_env();
    set_env("PSO_LIBRARY", s.shader_opt[0] ? "1" : "0");
    set_env("SHADER_PRELOAD", s.shader_opt[1] ? "bg" : "wait");
    set_env("FP_ASYNC", s.shader_opt[2] ? "1" : "0");
    set_env("SHADER_PRELOAD_PARALLEL", s.shader_opt[3] ? "1" : "0");
    set_env("SHADER_PRELOAD_NOTE", s.shader_opt[4] ? "1" : "0");
    if (s.shader_opt[5]) set_env("RSX_GPU_VFETCH", "1");   /* off: as before (a shortcut may still set it) */
    set_texture_env();
    set_srt_env();
    set_note_text_env();
    {   /* file patches: applied by the runtime once the game is loaded */
        if (g.fpatches.empty()) scan_patch_dir();
        std::string w;
        for (const FilePatch& p : g.fpatches)
            if (file_patch_on(p)) w += (w.empty() ? "" : ";") + p.id + "=" + p.spec;
        set_env("PS3_PATCH_WRITES", w);
    }
    /* Sound effects decode through the runtime's own ATRAC3 plug-in, so no
     * PS3 firmware is needed even when a dev_flash path is configured. */
    set_env_default("PS3_ATRAC_STANDIN", "1");
    /* The tuning the launcher script carries, for a direct start. */
    set_env_default("SPU_INTERP_UNLIFTED", "1");
    {   /* SPU tasks running at once: what the main, video and audio threads
         * leave free. More only fight over the same lock lines and starve the
         * thread that waits for them (measured with 4, 8 and 12 logical
         * processors: 2, 4 and 6 were best). */
        DWORD_PTR mine = 0, sys = 0; int n = 0;
        if (GetProcessAffinityMask(GetCurrentProcess(), &mine, &sys)) for (; mine; mine &= mine - 1) n++;
        set_env_default("SPU_MAX_RUNNING", std::to_string(std::clamp(n - 4, 2, 6)).c_str());
        set_env_default("SPU_GATE_SPIN_US", n >= 8 ? "60" : "0");
        /* The tasks of a frame hand their turn to each other, and the main
         * thread waits for the last: look for that long before sleeping. */
        set_env_default("CV_POLL_SPIN_US", n >= 6 ? "100" : "0");
        set_env_default("CV_POLL_SPINNERS", "6");
        set_env_default("CV_JOIN_SPIN_US", n >= 6 ? "50" : "0");
    }
    set_env_default("PPU_BOOST_NAMES", "snddrv,nativeFiber");
    set_env_default("CV_AV_CONTINUOUS_PTS", "1");
    set_env_default("PS3_VERBOSE", "0");
    set_env_default("SCREEN_AS_TEX", "0");
    set_env_default("VP_NOFIXPROJ", "1");
    set_env_default("GCM_PARK_GRACE_MS", "5000");
    set_env_default("PS3_TITLE", "Resident Evil Code: Veronica X");
    refresh_game_menu_language();
    g.running = true; stats_start();
    g.applied_mode = s.mode; g.applied_monitor = s.monitor; g.applied_res = s.res; g.applied_aa = s.aa; g.applied_fps = std::clamp(s.fps, 0, FPS_COUNT - 1);
    g_rsx_menu_hook = menu_hook;
    g_rsx_key_hook = key_hook;
    g.page = P_JOGO;   /* the first tab */
    InvalidateRect(g.hwnd, NULL, FALSE);
    if(s.enhancements[E_HIDE])hide_menu();
    SetEvent(s_play_ev);
}

DWORD WINAPI launcher_thread(void*)
{
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    GdiplusStartupInput gsi; ULONG_PTR gtok;
    GdiplusStartup(&gtok, &gsi, NULL);
    g.s = load_settings();
    install_included_skins();
    refresh_game_menu_language();
    cv_enhanced_set(8,g.s.music_volume);cv_enhanced_set(9,g.s.sfx_volume);cv_enhanced_set(15,g.s.voice_volume);cv_enhanced_set(10,g.s.battle_unlocked);cv_enhanced_set(11,g.s.film_filter);cv_enhanced_set(12,g.s.dynamic_shadows);cv_enhanced_set(13,g.s.combat_hud);cv_enhanced_set(14,g.s.manual_reload);cv_manual_reload_bindings_set(g.s.reload_key,g.s.reload_button);cv_quick::configure(g.s.quick);apply_hotkeys();
    init_social_links();
    for(int i=0;i<2;i++)g.social_urls[i]=social_url(i);
    cv_test_tools_enable(g.s.test_tools);
    cv_item_menu_enable(g.s.items_menu);   /* the saved choice, before any change */
    set_icon_env();   /* the button capture below reads the layout it implies */
    set_rumble_env();
    g.banner = load_png("BANNER");
    if (!g.banner) g.banner = load_png("CV_LOADING_ART");
    g.castle=load_png("LAUNCHER_CASTLE");
    g_plate=load_png("LAUNCHER_BG");
    g_hud_prev=load_png("HUD_PREVIEW");
    stats_load();
    cv_custom_cursor::apply_to_game(g.s.custom_cursor);
    if(Bitmap* full=load_png("LAUNCHER_LOGO")){
        // Remove only the exported transparent padding in the UI's bitmap;
        // the approved source PNG is kept byte-for-byte in launcher_art.
        if(full->GetWidth()==1630&&full->GetHeight()==965){
            g.brand_logo=full->Clone(Rect(40,148,1570,774),PixelFormat32bppPARGB);
            if(g.brand_logo&&g.brand_logo->GetLastStatus()==Ok){delete full;full=nullptr;}
            else{delete g.brand_logo;g.brand_logo=nullptr;}
        }
        if(full)g.brand_logo=full;
    }

    WNDCLASSEXW wc = {}; wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"cv_launcher";
    wc.hIcon = LoadIcon(GetModuleHandleW(NULL), MAKEINTRESOURCE(1));
    RegisterClassExW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = { 0, 0, W, H }; AdjustWindowRect(&r, style, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int frame_w=ww-W,frame_h=wh-H;
    const double scale=std::min({1.0,double(wa.right-wa.left-frame_w-24)/W,double(wa.bottom-wa.top-frame_h-24)/H});
    ww=int(W*scale)+frame_w;wh=int(H*scale)+frame_h;
    g.hwnd = CreateWindowExW(0, L"cv_launcher", L"Resident Evil Code: Veronica X (PC)", style,
                             wa.left + ((wa.right - wa.left) - ww) / 2, wa.top + ((wa.bottom - wa.top) - wh) / 2,
                             ww, wh, NULL, NULL, wc.hInstance, NULL);
    cv_srt_set_position_notify([](){if(g.hwnd)PostMessageW(g.hwnd,WM_SRT_POSITIONS,0,0);});
    BOOL dark = TRUE; DwmSetWindowAttribute(g.hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    if (const char* lab = getenv("CV_LAB"); !(lab && *lab == '1')) {   /* the lab runs without showing itself */
    ShowWindow(g.hwnd, SW_SHOW);
    SetForegroundWindow(g.hwnd);
    }
    SetTimer(g.hwnd, 1, 30, NULL);
    {   /* Updates: delete what an install replaced, say it happened, look for a newer release. */
        wchar_t self[MAX_PATH]; GetModuleFileNameW(NULL, self, MAX_PATH);
        fs::path dir = fs::path(self).parent_path();
#ifdef CV_DISTRIBUTION
        if(dir.filename()==L"bin" && fs::is_regular_file(dir.parent_path()/L"Code Veronica.exe"))
            dir=dir.parent_path();
#endif
        if (const char* d = getenv("CV_UPDATE_DONE"); d && *d)
            g.play_msg = g_upd.status = upd_fill(ux(upd_text::UPDATED), k_launcher_version);
        std::thread([dir] { cv_update::cleanup(dir); }).detach();
        const char* autoplay = getenv("CV_LAUNCHER_AUTOPLAY");
        const char* off = getenv("CV_UPDATE_DISABLE");
        if (g.s.check_updates && !(autoplay && *autoplay) && !(off && *off == '1')) upd_check(false);
    }
    /* Started by the other version's launcher for this version's folder:
     * play at once with the settings it saved. Once only. */
    if (const char* a = getenv("CV_LAUNCHER_AUTOPLAY"); a && *a) {
        _putenv_s("CV_LAUNCHER_AUTOPLAY", "");
        g_version_picked = true;   /* the other launcher already chose this version */
        click(ID_PLAY);
    }
    /* CV_UPDATE_PREVIEW=download|install: show the update card, for screenshots. */
    if (const char* u = getenv("CV_UPDATE_PREVIEW"); u && *u) {
        g_upd.step = strcmp(u, "install") == 0 ? UPD_INSTALLING : UPD_DOWNLOADING;
        g_upd.prog.total = 48u << 20; g_upd.prog.done = 21u << 20;
    }
    /* CV_LAUNCHER_PAGE=<n>: open on page n (Page order), for screenshots. */
    if (const char* p = getenv("CV_LAUNCHER_PAGE"); p && atoi(p) > 0 && atoi(p) < P_COUNT)
        click(ID_NAV + atoi(p));
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { if(cv_test_tools_message(&msg))continue;TranslateMessage(&msg); DispatchMessageW(&msg); }
    cv_test_tools_close();
    cv_item_menu_close();
    /* closed before Jogar: the main thread sees this thread end */
    delete g.banner; g.banner = nullptr;
    image_fit_forget();
    delete g.brand_logo;g.brand_logo=nullptr;
    delete g.castle;g.castle=nullptr;for(int i=0;i<3;i++){delete g.cover[i];delete g.cover_bg[i];g.cover[i]=g.cover_bg[i]=nullptr;}
    release_surfaces(); g_uf = UiFonts{}; g_adv_cache.clear();   /* GDI+ objects go before GDI+ does */
    cv_item_menu::release();cv_archives_release();cv_title_return_release();   /* the menus' images and embedded fonts go before GDI+ does */
    /* GDI+ is left running (no GdiplusShutdown): several function-static
     * caches (font families, keycaps, ...) still hold GDI+ objects and are
     * destroyed at process exit; shutting GDI+ down here made those destructors
     * read freed memory (0xC0000005 on close, issues #68/#69). The game's own
     * modules never shut it down either; Windows cleans up when the process ends. */
    (void)gtok;
    return 0;
}

}  /* namespace */

/* Settings bridge used only by the native in-game PC SETTINGS row. */
static int cv_pc_fallback_settings = -1;
extern "C" int cv_pc_settings_read(void)
{
    if (g.hwnd && IsWindow(g.hwnd)) return int(SendMessageW(g.hwnd, WM_PC_SETTINGS_READ, 0, 0));
    if (cv_pc_fallback_settings < 0) {
        int mode=0, res=1, aa=0;
        if (const char* v=getenv("WINDOW_MODE")) {
            if (!_stricmp(v,"borderless") || !strcmp(v,"1")) mode=1;
            else if (!_stricmp(v,"fullscreen") || !strcmp(v,"2")) mode=2;
        }
        if (const char* v=getenv("RES_SCALE")) {
            const float scale=float(atof(v)); const float scales[]={.6667f,1.f,1.5f,2.f,3.f};
            float best=100.f;
            for(int i=0;i<5;i++) { const float delta=scale>scales[i]?scale-scales[i]:scales[i]-scale;
                if(delta<best) {best=delta;res=i;} }
        }
        if (const char* v=getenv("AA_MODE")) aa=std::clamp(atoi(v),0,2);
        int bri=0,con=100;
        if (const char* v=getenv("CV_BRIGHTNESS")) bri=std::clamp(atoi(v),-80,80);
        if (const char* v=getenv("CV_CONTRAST")) con=std::clamp(atoi(v),50,180);
        cv_pc_fallback_settings=mode|(res<<4)|(aa<<8)|((bri+80)<<10)|((con-50)<<18);
    }
    return cv_pc_fallback_settings;
}
static int cv_pc_fallback_saturation = -1;
extern "C" int cv_pc_settings_saturation_read(void)
{
    if (g.hwnd && IsWindow(g.hwnd)) return int(SendMessageW(g.hwnd, WM_PC_SETTINGS_READ_SATURATION, 0, 0));
    if (cv_pc_fallback_saturation < 0) {
        const char* value=getenv("CV_SATURATION");
        cv_pc_fallback_saturation=std::clamp(value?atoi(value):_wtoi(ini_get(L"tela",L"saturacao",L"100").c_str()),0,200);
    }
    return cv_pc_fallback_saturation;
}
// Effects are separate from the original packed display/color settings.
// Retired anisotropy bits are never returned, including without a launcher window.
static int cv_pc_fallback_effects = -1;
extern "C" int cv_pc_settings_effects_read(void)
{
    if (g.hwnd && IsWindow(g.hwnd)) return int(SendMessageW(g.hwnd, WM_PC_SETTINGS_READ_EFFECTS, 0, 0));
    if (cv_pc_fallback_effects < 0) {
        const char* sharp=getenv("CV_SHARPNESS");
        const int sharpness=std::clamp(sharp?atoi(sharp):_wtoi(ini_get(L"tela",L"nitidez",L"0").c_str()),0,100)/10*10;
        cv_pc_fallback_effects=sharpness;
    }
    return cv_pc_fallback_effects;
}
extern "C" void cv_quick_pins_save(uint32_t packed){
 if(g.hwnd&&PostMessageW(g.hwnd,WM_APP+450,WPARAM(packed),0))return;
 for(int d=0;d<4;d++){auto key=L"atalhos_item_"+std::to_wstring(d);const int id=int((packed>>(d*8))&255)-1;ini_set(L"jogo",key.c_str(),std::to_wstring(id));}
}
extern "C" void cv_pc_settings_quick_read(void){auto settings=load_settings();cv_quick::configure(settings.quick);}
extern "C" void cv_pc_settings_reload_bindings_read(void){
 const int key=std::clamp(_wtoi(ini_get(L"jogo",L"recarga_tecla",L"82").c_str()),0,255);
#ifdef CV_REGION_JP
 const wchar_t* fallback=L"8";
#else
 const wchar_t* fallback=L"1";
#endif
 const int button=std::clamp(_wtoi(ini_get(L"jogo",L"recarga_botao",fallback).c_str()),-1,PB_COUNT-1);cv_manual_reload_bindings_set(key,button);
}
extern "C" int cv_pc_settings_reload_read(void){return _wtoi(ini_get(L"jogo",L"recarga_manual",L"0").c_str())!=0;}
extern "C" int cv_pc_settings_hud_read(void){return _wtoi(ini_get(L"jogo",L"hud_combate",L"0").c_str())!=0;}
extern "C" int cv_pc_settings_shadows_read(void){
 if(g.hwnd&&IsWindow(g.hwnd))return cv_enhanced_get(12);
 return _wtoi(ini_get(L"tela",L"sombras_dinamicas",L"1").c_str())!=0;
}
extern "C" int cv_pc_settings_film_read(void){
 if(g.hwnd&&IsWindow(g.hwnd))return cv_enhanced_get(11);
 const char* override_value=getenv("CV_FILM_FILTER");
 return override_value&&*override_value?atoi(override_value)!=0:_wtoi(ini_get(L"tela",L"filtro_filme",L"1").c_str())!=0;
}
extern "C" void cv_pc_settings_change(int which,int value)
{
    static const int maximum[]={4,2,2,160,130,200,100,4,100,100,1,1,1,1,1,100};
    if(which==7)return; // Prevent stale callers from re-enabling retired anisotropy.
    if (which<0 || which>=16 || value<0 || value>maximum[which] || (which==6 && value%10!=0)) return;
    if (g.hwnd && IsWindow(g.hwnd)) { SendMessageW(g.hwnd,WM_PC_SETTINGS_CHANGE,WPARAM(which),LPARAM(value)); return; }
    if(which==14){cv_enhanced_set(14,value);ini_set(L"jogo",L"recarga_manual",std::to_wstring(value));return;}
    if(which==13){cv_enhanced_set(13,value);ini_set(L"jogo",L"hud_combate",std::to_wstring(value));return;}
    if(which==12){cv_enhanced_set(12,value);ini_set(L"tela",L"sombras_dinamicas",std::to_wstring(value));return;}
    if(which==11){cv_enhanced_set(11,value);ini_set(L"tela",L"filtro_filme",std::to_wstring(value));return;}
    if(which>=8){cv_enhanced_set(which,value);ini_set(which==10?L"extras":L"audio",which==8?L"musica":which==9?L"efeitos":which==15?L"vozes":L"battle_game",std::to_wstring(value));return;}
    int packed=cv_pc_settings_read();
    if(which==0) {
        packed=(packed&~0x70)|(value<<4);
        ini_set(L"tela",L"resolucao",std::to_wstring(value));
        rsx_win_set_res_scale(float(atof(k_res[value].scale)));
    } else if(which==1) {
        packed=(packed&~0x300)|(value<<8);
        ini_set(L"tela",L"antialias",std::to_wstring(value)); rsx_win_set_aa(value);
    } else if(which==2) {
        packed=(packed&~3)|value;
        ini_set(L"tela",L"modo",std::to_wstring(value)); rsx_win_set_window_mode(value);
    } else if(which==3) {
        const int brightness=-80+value;
        packed=(packed&~(255<<10))|(value<<10);
        ini_set(L"tela",L"brilho",std::to_wstring(brightness));
        rsx_win_set_color_adjust(brightness,50+((packed>>18)&255));
    } else if(which==4) {
        const int contrast=50+value;
        packed=(packed&~(255<<18))|(value<<18);
        ini_set(L"tela",L"contraste",std::to_wstring(contrast));
        rsx_win_set_color_adjust(-80+((packed>>10)&255),contrast);
    } else if(which==5) {
        ini_set(L"tela",L"saturacao",std::to_wstring(value));
        cv_pc_fallback_saturation=value;
        rsx_win_set_saturation(value);
    } else if(which==6) {
        cv_pc_fallback_effects=(cv_pc_settings_effects_read()&~127)|value;
        ini_set(L"tela",L"nitidez",std::to_wstring(value));rsx_win_set_sharpness(value);
    }
    cv_pc_fallback_settings=packed;
}

/* Opens the launcher on its own thread and returns 1 with the EBOOT.elf path
 * once the player pressed Jogar, or 0 if the window was closed first. After
 * Jogar the window is hidden until the options menu is requested. */
/* The environment this process started with (before any set_env of the
 * settings), for the launcher that replaces it after the game window closes. */
static std::vector<wchar_t> g_start_env;
static std::wstring g_start_cwd;
static void snapshot_start_env()
{
    if (!g_start_env.empty()) return;
    if (wchar_t* block = GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p; p += wcslen(p) + 1) {
            /* one-shot switches must not repeat in the new launcher */
            if (!_wcsnicmp(p, L"CV_LAUNCHER_AUTOPLAY=", 21) || !_wcsnicmp(p, L"CV_UPDATE_DONE=", 15)) continue;
            g_start_env.insert(g_start_env.end(), p, p + wcslen(p) + 1);
        }
        g_start_env.push_back(0);   /* the block ends with an empty string */
        FreeEnvironmentStringsW(block);
    }
    wchar_t cwd[MAX_PATH];
    if (GetCurrentDirectoryW(MAX_PATH, cwd)) g_start_cwd = cwd;
}

/* The game window was closed: start a fresh launcher (the running game cannot
 * be restarted inside this process) so the settings can be changed. The caller
 * ends this process. Not when the launcher itself was closed: that quits all. */
extern "C" void cv_launcher_relaunch(void)
{
    stats_stop();   /* the new launcher reads the file: the session must be in it first */
    if (g_quit_all || g_start_env.size() < 2) return;
    wchar_t self[MAX_PATH];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH)) return;
    std::wstring cmd = L"\"" + std::wstring(self) + L"\"";
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
    if (CreateProcessW(self, &cmd[0], NULL, NULL, FALSE, CREATE_UNICODE_ENVIRONMENT, g_start_env.data(),
                       g_start_cwd.empty() ? NULL : g_start_cwd.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
}

/* A return to the title screen was confirmed in the launcher's box (cv_title_return.cpp): one "reset". */
extern "C" void cv_stats_reset_confirmed(void)
{
    std::lock_guard<std::mutex> lock(g_stats_mx);
    g_stats.resets = sat_add(g_stats.resets, 1);
    stats_save_locked();
}

extern "C" int cv_launcher_run(char* eboot_out, size_t cap)
{
    snapshot_start_env();
    s_play_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE th = CreateThread(NULL, 0, launcher_thread, NULL, 0, NULL);
    if (!th) return 0;
    HANDLE hs[2] = { s_play_ev, th };
    DWORD w = WaitForMultipleObjects(2, hs, FALSE, INFINITE);
    if (w != WAIT_OBJECT_0) return 0;
    snprintf(eboot_out, cap, "%s", g.eboot.c_str());
    return 1;
}
#endif
