#pragma once
/*
 * Custom themed 32-bit ARGB mouse cursors for the Launcher and Game window.
 * Scoped strictly to WM_SETCURSOR inside our own windows — never touches
 * Windows system cursors or the registry.
 *
 * Styles:
 *   0 = Off (Windows default)
 *   1 = Ashford Spear (default)
 *   2 = Umbrella Bio-Steel
 *   3 = Classic RE Ruby
 *   4 = Veronica Glass
 */

#include <windows.h>
#include <gdiplus.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>

extern "C" void rsx_d3d12_set_custom_cursor(void* hcursor);
void cv_cursor_fx_set_style(int style);   /* cv_cursor_fx.cpp: the click ring */

namespace cv_custom_cursor {

enum Style {
    STYLE_OFF      = 0,
    STYLE_ASHFORD  = 1,
    STYLE_UMBRELLA = 2,
    STYLE_RUBY     = 3,
    STYLE_VERONICA = 4,
    STYLE_COUNT    = 5
};

/* Order: PT, EN, ES, JA, FR, DE, IT, PL, TR, AR, ZH, KO, RU (LANG_COUNT = 13). */
static const wchar_t* const k_title[13] = {
    L"Cursor personalizado",
    L"Custom mouse cursor",
    L"Cursor personalizado",
    L"カスタムマウスカーソル",
    L"Curseur personnalisé",
    L"Benutzerdefinierter Mauszeiger",
    L"Cursore personalizzato",
    L"Własny kursor myszy",
    L"Özel fare imleci",
    L"مؤشر ماوس مخصص",
    L"自定义鼠标光标",
    L"사용자 지정 마우스 커서",
    L"Пользовательский курсор",
};

static const wchar_t* const k_desc[13] = {
    L"Usa um cursor temático apenas nas janelas do launcher e do jogo, sem alterar o Windows.",
    L"Uses a themed cursor only inside the launcher and game windows, without changing Windows.",
    L"Usa un cursor temático solo en las ventanas del launcher y del juego, sin cambiar Windows.",
    L"ランチャーとゲームのウィンドウ内のみ専用カーソルを表示します（Windows設定は変更しません）。",
    L"Utilise un curseur thématique uniquement dans le lanceur et le jeu, sans modifier Windows.",
    L"Verwendet einen eigenen Zeiger nur im Launcher und Spielfenster, ohne Windows zu ändern.",
    L"Usa un cursore a tema solo nelle finestre del launcher e del gioco, senza modificare Windows.",
    L"Używa tematycznego kursora tylko w oknach launchera i gry, bez zmian w systemie Windows.",
    L"Windows ayarlarını değiştirmeden yalnızca başlatıcı ve oyun penceresinde temalı imleç kullanır.",
    L"يستخدم مؤشرًا مخصصًا داخل نافذة المشغّل واللعبة فقط دون تعديل إعدادات Windows.",
    L"仅在启动器和游戏窗口内使用主题光标，不会更改 Windows 系统光标。",
    L"Windows 설정을 변경하지 않고 런처 및 게임 창 내부에서만 테마 커서를 사용합니다.",
    L"Использует тематический курсор только в окнах лаунчера и игры, не меняя настройки Windows.",
};

static const wchar_t* const k_off[13] = {
    L"Desativado (Padrão do Windows)",
    L"Off (Windows default)",
    L"Desactivado (Predeterminado de Windows)",
    L"オフ（Windows標準）",
    L"Désactivé (Par défaut Windows)",
    L"Aus (Windows-Standard)",
    L"Disattivato (Predefinito Windows)",
    L"Wyłączony (Domyślny Windows)",
    L"Kapalı (Windows varsayılanı)",
    L"معطّل (افتراضي Windows)",
    L"关闭（Windows 默认）",
    L"끄기 (Windows 기본값)",
    L"Откл. (Стандартный Windows)",
};

inline int clamp_lang(int lang) { return (lang >= 0 && lang < 13) ? lang : 1; }
inline int clamp_style(int style) { return (style >= 0 && style < STYLE_COUNT) ? style : STYLE_ASHFORD; }

inline const wchar_t* title(int lang) { return k_title[clamp_lang(lang)]; }
inline const wchar_t* desc(int lang)  { return k_desc[clamp_lang(lang)]; }

inline const wchar_t* option_name(int lang, int style) {
    switch (clamp_style(style)) {
    case STYLE_OFF:      return k_off[clamp_lang(lang)];
    case STYLE_ASHFORD:  return L"Ashford Spear";
    case STYLE_UMBRELLA: return L"Umbrella Bio-Steel";
    case STYLE_RUBY:     return L"Classic RE Ruby";
    case STYLE_VERONICA: return L"Veronica Glass";
    default:             return k_off[clamp_lang(lang)];
    }
}

inline const wchar_t* resource_name(int style, bool hover) {
    switch (style) {
    case STYLE_ASHFORD:  return hover ? L"CURSOR_ASHFORD_HOVER"  : L"CURSOR_ASHFORD_NORMAL";
    case STYLE_UMBRELLA: return hover ? L"CURSOR_UMBRELLA_HOVER" : L"CURSOR_UMBRELLA_NORMAL";
    case STYLE_RUBY:     return hover ? L"CURSOR_RUBY_HOVER"     : L"CURSOR_RUBY_NORMAL";
    case STYLE_VERONICA: return hover ? L"CURSOR_VERONICA_HOVER" : L"CURSOR_VERONICA_NORMAL";
    default:             return nullptr;
    }
}

inline HCURSOR load_from_rcdata(const wchar_t* res_name) {
    if (!res_name) return nullptr;
    HMODULE mod = GetModuleHandleW(nullptr);
    HRSRC hr = FindResourceW(mod, res_name, MAKEINTRESOURCEW(10) /* RT_RCDATA */);
    if (!hr) return nullptr;
    DWORD cb = SizeofResource(mod, hr);
    HGLOBAL hg = LoadResource(mod, hr);
    if (!hg || !cb) return nullptr;
    const void* data = LockResource(hg);
    if (!data) return nullptr;

    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, cb);
    if (!mem) return nullptr;
    void* dst = GlobalLock(mem);
    if (!dst) { GlobalFree(mem); return nullptr; }
    std::memcpy(dst, data, cb);
    GlobalUnlock(mem);

    IStream* st = nullptr;
    if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &st))) {
        GlobalFree(mem);
        return nullptr;
    }
    Gdiplus::Bitmap* src = Gdiplus::Bitmap::FromStream(st);
    st->Release();
    if (!src || src->GetLastStatus() != Gdiplus::Ok) {
        delete src;
        return nullptr;
    }

    /* Scale the 48x48 asset (with 4px glow margin around a 38px core) so the solid
     * arrow matches the native Windows cursor height at any DPI (40px at 100%, 60px at 150%). */
    int sys_sz = GetSystemMetrics(SM_CXCURSOR);
    if (sys_sz < 32) sys_sz = 32;
    int sz = (int)std::lround(sys_sz * 1.25);
    sz = std::clamp(sz, 36, 64);
    int hot = (int)std::lround(4.0 * sz / 48.0);
    if (hot < 0) hot = 0;

    Gdiplus::Bitmap scaled(sz, sz, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(&scaled);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        g.DrawImage(src, Gdiplus::Rect(0, 0, sz, sz));
    }
    delete src;

    BITMAPV5HEADER bi{};
    bi.bV5Size        = sizeof(bi);
    bi.bV5Width       = sz;
    bi.bV5Height      = -sz; /* top-down */
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;

    void* bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);
    if (!hColor || !bits) {
        if (hColor) DeleteObject(hColor);
        return nullptr;
    }

    Gdiplus::BitmapData bd{};
    Gdiplus::Rect rc(0, 0, sz, sz);
    if (scaled.LockBits(&rc, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bd) == Gdiplus::Ok) {
        for (int y = 0; y < sz; ++y) {
            std::memcpy(
                static_cast<unsigned char*>(bits) + (size_t)y * (size_t)sz * 4,
                static_cast<const unsigned char*>(bd.Scan0) + (size_t)y * (size_t)bd.Stride,
                (size_t)sz * 4);
        }
        scaled.UnlockBits(&bd);
    }

    HBITMAP hMask = CreateBitmap(sz, sz, 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon    = FALSE;
    ii.xHotspot = (DWORD)hot;
    ii.yHotspot = (DWORD)hot;
    ii.hbmMask  = hMask;
    ii.hbmColor = hColor;
    HCURSOR hc = CreateIconIndirect(&ii);

    DeleteObject(hColor);
    if (hMask) DeleteObject(hMask);
    return hc;
}

inline HCURSOR get(int style, bool hover) {
    if (style <= STYLE_OFF || style >= STYLE_COUNT) return nullptr;
    static HCURSOR cache[STYLE_COUNT][2] = {};
    static bool tried[STYLE_COUNT][2] = {};
    int h = hover ? 1 : 0;
    if (!tried[style][h]) {
        tried[style][h] = true;
        cache[style][h] = load_from_rcdata(resource_name(style, hover));
    }
    return cache[style][h];
}

/* The launcher's choice, for the port's own windows (F6, F7, title box...): set by apply_to_game. */
inline std::atomic<int> g_style{STYLE_OFF};

/* WM_SETCURSOR of a port window: the themed cursor (hover = over something clickable) in the client
 * area, except over a text field (keeps its I-beam). False: not handled, let DefWindowProc pick. */
inline bool on_setcursor(HWND window, WPARAM wp, LPARAM lp, bool hover) {
    const WORD where = LOWORD(lp);
    if (where != HTCLIENT && where != HTVSCROLL && where != HTHSCROLL) return false;   /* a list's own scroll bar too */
    HCURSOR hc = get(g_style.load(), hover);
    if (!hc) return false;
    HWND over = reinterpret_cast<HWND>(wp);
    if (over && over != window) {
        wchar_t cls[16] = {};
        GetClassNameW(over, cls, 16);
        if (_wcsicmp(cls, L"Edit") == 0) return false;
    }
    SetCursor(hc);
    return true;
}
/* Re-applies the cursor at once (after the hover state changed, without waiting for a mouse move). */
inline void refresh(HWND window, bool hover) {
    POINT p{};
    if (!GetCursorPos(&p) || WindowFromPoint(p) != window) return;
    if (HCURSOR hc = get(g_style.load(), hover)) SetCursor(hc);
}

inline void apply_to_game(int style) {
    g_style = clamp_style(style);
    rsx_d3d12_set_custom_cursor(get(style, false));
    cv_cursor_fx_set_style(clamp_style(style));
}

} // namespace cv_custom_cursor
