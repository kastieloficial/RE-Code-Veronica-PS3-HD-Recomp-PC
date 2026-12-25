#pragma once
/* Speedrun Ghost: the small timing box (room, clock, difference, progress bar,
 * shortcuts, recent rooms) and the difference over the ghost's head.
 * The texts that rarely change are rasterised once and kept; the numbers come
 * from glyphs drawn once per size, so a running clock costs no GDI+ work. */
#include "cv_ghost.h"
#include "cv_ghost_i18n.h"
#include "cv_keycap_style.h"
#include "cv_port_ui.h"
#include "cv_ui_raster.h"
#include <memory>
#include <string>

std::wstring cv_key_cap_label(int vk);
extern "C" void* rsx_d3d12_window(void);
extern "C" int rsx_d3d12_take_wheel(void);
#include "cv_free_camera.h"

namespace cv_ghost_panel {
using namespace Gdiplus;
namespace gi = cv_ghost_i18n;

inline void init_gdiplus() {
    static ULONG_PTR token = 0;
    if (!token) { GdiplusStartupInput input; GdiplusStartup(&token, &input, nullptr); }
}

/* ---- Numbers --------------------------------------------------------------- */
struct Glyphs {
    static constexpr int kCount = 14;
    float size = 0.f, digit = 0.f, narrow = 0.f, wide = 0.f, middle = 0.f, half = 0.f;
    std::vector<rsx_ui_quad> q[kCount];

    static int index(wchar_t c) {
        static const wchar_t kChars[] = L"0123456789+-.:";
        const wchar_t* p = c ? std::wcschr(kChars, c) : nullptr;
        return p ? int(p - kChars) : -1;
    }
    float advance(int i) const { return i < 10 ? digit : i < 12 ? wide : narrow; }

    void build(float px, size_t budget) {
        if (px == size) return;
        size = px;
        init_gdiplus();
        const int side = int(std::ceil(px * 1.5f));
        Bitmap image(side, side, PixelFormat32bppARGB);
        Graphics g(&image);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        const auto face = cv_port_ui::font(1, cv_port_ui::Role::BODY600, px * 1.1f);   /* the menus' own letters */
        const Font& font = *face;
        StringFormat format(StringFormat::GenericTypographic());
        SolidBrush white(Color(255, 255, 255, 255));
        RectF box;
        g.MeasureString(L"0", 1, &font, PointF(0, 0), &format, &box); digit = box.Width;
        g.MeasureString(L"+", 1, &font, PointF(0, 0), &format, &box); wide = box.Width;
        g.MeasureString(L".", 1, &font, PointF(0, 0), &format, &box); narrow = box.Width;
        static const wchar_t kChars[] = L"0123456789+-.:";
        for (int i = 0; i < kCount; ++i) {
            const wchar_t one[2] = { kChars[i], 0 };
            g.Clear(Color(0, 0, 0, 0));
            g.MeasureString(one, 1, &font, PointF(0, 0), &format, &box);
            const float shift = (advance(i) - box.Width) * .5f + 2.f;   /* centred in a fixed width: the digits do not dance */
            g.DrawString(one, 1, &font, PointF(shift, 0), &format, &white);
            cv_ui_raster::raster(image, q[i], budget);
            for (auto& r : q[i]) r.x -= 2.f;
        }
        float top = 1e9f, bottom = 0.f;
        for (const auto& r : q[0]) { top = std::min(top, r.y); bottom = std::max(bottom, r.y + r.h); }
        middle = (top + bottom) * .5f; half = (bottom - top) * .5f;
    }
    float width(const wchar_t* s) const {
        float w = 0.f;
        for (; *s; ++s) if (const int i = index(*s); i >= 0) w += advance(i);
        return w;
    }
    /* `x` is the left edge, `y` the middle of the digits. */
    void put(std::vector<rsx_ui_quad>& out, const wchar_t* s, float x, float y, uint32_t rgb, float alpha) const {
        x = std::round(x); y = std::round(y - middle);
        for (; *s; ++s) {
            const int i = index(*s);
            if (i < 0) continue;
            for (auto r : q[i]) {
                r.x += x; r.y += y;
                r.argb = cv_ghost::with_alpha(rgb, float(r.argb >> 24) / 255.f * alpha);
                out.push_back(r);
            }
            x += advance(i);
        }
    }
};

inline void time_text(wchar_t (&t)[32], float ms) {
    const float sec = std::max(0.f, ms) * .001f;
    if (sec >= 60.f) { const int m = int(sec) / 60; std::swprintf(t, 32, L"%d:%05.2f", m, sec - m * 60.f); }
    else std::swprintf(t, 32, L"%.2f", sec);
}

constexpr uint32_t kWhite = 0xF2F2F2u, kGreen = 0x8FD18Au, kRed = 0xFF6B6Bu, kCream = 0xE6ECF8u;
struct Difference { wchar_t text[32]; uint32_t rgb; };
/* + and red: the ghost is ahead. - and green: the player is. White: level. */
inline Difference difference(float ms) {
    Difference d{};
    if (std::fabs(ms) < 50.f) { std::wcscpy(d.text, L"0.00"); d.rgb = kWhite; return d; }
    wchar_t t[32]; time_text(t, std::fabs(ms));
    std::swprintf(d.text, 32, L"%ls%ls", ms > 0.f ? L"+" : L"-", t);
    d.rgb = ms > 0.f ? kRed : kGreen;
    return d;
}
/* Both places show the same number, refreshed 11 times a second so it can be read. */
inline Difference shown_difference(bool valid, float ms) {
    static float held = 0.f; static ULONGLONG at = 0; static bool had = false;
    const ULONGLONG now = GetTickCount64();
    if (valid && (!had || now - at >= 90)) { held = ms; at = now; }
    had = valid;
    return difference(held);
}

inline float ui_scale(uint32_t height) { return std::clamp(float(height) / 1080.f, .65f, 2.f); }

/* The difference over the ghost's head, above the arrow. */
inline void head_tag(uint32_t width, uint32_t height, std::vector<rsx_ui_quad>& out) {
    const auto& st = cv_ghost::state();
    if (!st.enabled || !st.tag_on) return;
    static Glyphs glyphs;
    const float u = ui_scale(height);
    glyphs.build(24.f * u, 170);
    const Difference d = shown_difference(true, st.live.delta_ms);
    const float w = glyphs.width(d.text) + 20.f * u, h = 34.f * u;
    const float x = std::round(std::clamp(st.tag_x - w * .5f, 0.f, float(width) - w));
    const float y = std::round(std::clamp(st.tag_y - h, 4.f * u, float(height) - h));
    const float op = std::max(.6f, st.opacity);   /* the number stays readable on a faint ghost */
    const uint32_t bg = cv_ghost::with_alpha(0x0C0C0Eu, .74f * op);
    const float c = 2.f * u;
    cv_ghost::push_rect(out, x + c, y, w - 2 * c, c, bg);
    cv_ghost::push_rect(out, x, y + c, w, h - 2 * c, bg);
    cv_ghost::push_rect(out, x + c, y + h - c, w - 2 * c, c, bg);
    glyphs.put(out, d.text, x + (w - glyphs.width(d.text)) * .5f, y + h * .5f, d.rgb, op);
}

/* ---- The box --------------------------------------------------------------- */
struct Action { std::wstring key; const wchar_t* label; bool on; };   /* off: greyed, there is nothing for it to do now */

inline std::vector<Action> actions(const cv_ghost::State& st, const cv_ghost::HudSnapshot& s, int lang) {
    std::vector<Action> a;
    if (st.key_best_last > 0) a.push_back({ cv_key_cap_label(st.key_best_last), gi::get(lang, s.ref_best || !s.has_ref ? gi::HUD_KEY_SEE_LAST : gi::HUD_KEY_SEE_BEST), s.two_ghosts });
    if (st.key_rerec > 0) a.push_back({ cv_key_cap_label(st.key_rerec), gi::get(lang, s.rerec || s.rerec_next ? gi::HUD_KEY_CANCEL : s.practice_mode ? gi::HUD_KEY_REREC : gi::HUD_KEY_REREC_ALL), s.can_rerec });
    if (st.key_toggle > 0) a.push_back({ cv_key_cap_label(st.key_toggle), gi::get(lang, gi::HUD_KEY_OFF), true });
    if (st.key_power > 0) a.push_back({ cv_key_cap_label(st.key_power), gi::get(lang, gi::HUD_KEY_DISABLE), true });
    return a;
}


/* Everything but the numbers that run: background, texts, keys, recent rooms. */
inline void draw_static(Graphics& g, const cv_ghost::State& st, const cv_ghost::HudSnapshot& s, int lang, int rows, int first, float ph) {
    const float pw = gi::PANEL_W;
    int back = 88;   /* the background only: the texts stay readable */
    if (const char* e = std::getenv("CV_GHOST_PANEL_OPACITY"); e && *e) back = std::clamp(std::atoi(e), 0, 100);
    else if (const char* e = std::getenv("SRT_OPACITY")) back = std::clamp(std::atoi(e), 0, 100);
    const char* border = std::getenv("CV_GHOST_PANEL_BORDER");   /* its own switch; the SRT's for an older launcher */
    if (!border || !*border) border = std::getenv("SRT_BORDER");
    const float op = float(back) / 100.f;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    {
        /* The look of the port's menus: navy, a header band, a gold frame. Every gradient runs down: rows stay one rectangle each. */
        const BYTE alpha = BYTE(std::lround(245.f * op));
        g.SetSmoothingMode(SmoothingModeNone);
        LinearGradientBrush body(RectF(0, -1.f, pw, ph + 2.f), Color(alpha, 16, 23, 45), Color(alpha, 7, 10, 20), LinearGradientModeVertical);
        g.FillRectangle(&body, RectF(0, 0, pw, ph));
        LinearGradientBrush band(RectF(0, -1.f, pw, 33.f), Color(alpha, 26, 36, 68), Color(alpha, 13, 20, 40), LinearGradientModeVertical);
        g.SetCompositingMode(CompositingModeSourceCopy);
        g.FillRectangle(&band, RectF(0, 0, pw, 31.f));
        g.SetCompositingMode(CompositingModeSourceOver);
        if (!border || std::atoi(border) != 0) {
            LinearGradientBrush ring(RectF(0, -1.f, pw, ph + 2.f), Color(255, 246, 231, 168), Color(255, 110, 80, 20), LinearGradientModeVertical);
            const Color stops[3] = { Color(255, 246, 231, 168), Color(255, 201, 161, 62), Color(255, 110, 80, 20) };
            const REAL at[3] = { 0.f, .45f, 1.f };
            ring.SetInterpolationColors(stops, at, 3);
            const float t = 1.4f;
            g.FillRectangle(&ring, RectF(0, 0, pw, t)); g.FillRectangle(&ring, RectF(0, ph - t, pw, t));
            g.FillRectangle(&ring, RectF(0, 0, t, ph)); g.FillRectangle(&ring, RectF(pw - t, 0, t, ph));
        }
        SolidBrush under(Color(255, 110, 80, 20));
        g.FillRectangle(&under, RectF(1.4f, 31.f, pw - 2.8f, 1.f));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
    }
    using cv_port_ui::Role;
    const float grow = cv_port_ui::native_fonts(lang) ? 1.14f : 1.f;   /* the menus' letters are narrow: a little larger */
    auto make = [&](float px, bool heavy) { return cv_port_ui::font(lang, heavy ? Role::BODY600 : Role::BODY500, px * grow); };
    const auto bold_p = make(11.5f, true), text_p = make(11.f, false);
    const auto row_num_p = cv_port_ui::font(1, Role::BODY600, 14.f), room_p = cv_port_ui::font(1, Role::BODY600, 13.5f);
    const Font &bold = *bold_p, &text = *text_p, &row_num = *row_num_p, &room_font = *room_p;
    const bool shade = op < .35f;   /* hardly any background: the letters carry their own shadow */
    const Color dim = shade ? Color(255, 198, 205, 223) : Color(255, 159, 168, 192);
    const Color cream(255, 230, 236, 248), gold(255, 255, 216, 106), green(255, 143, 209, 138), red(255, 255, 107, 107);
    StringFormat left(StringFormat::GenericTypographic()), right(StringFormat::GenericTypographic());
    left.SetFormatFlags(StringFormatFlagsNoWrap); right.SetFormatFlags(StringFormatFlagsNoWrap);
    left.SetTrimming(StringTrimmingEllipsisCharacter); right.SetTrimming(StringTrimmingEllipsisCharacter);
    left.SetLineAlignment(StringAlignmentCenter); right.SetLineAlignment(StringAlignmentCenter);
    right.SetAlignment(StringAlignmentFar);
    auto put = [&](const wchar_t* t, const Font& f, float x, float y, float w, bool to_right, Color c) {
        if (shade) { SolidBrush dark(Color(BYTE(c.GetA() * 4 / 5), 0, 0, 0)); for (float o : { -.8f, .8f }) g.DrawString(t, -1, &f, RectF(x + o, y - 8.2f, w, 18.f), to_right ? &right : &left, &dark); }
        SolidBrush ink(c); g.DrawString(t, -1, &f, RectF(x, y - 9.f, w, 18.f), to_right ? &right : &left, &ink);
    };
    /* Two fonts side by side stand on the same line: `base` is where the digits rest. How far
     * that is from the top is measured on the pixels, each font rounds it its own way. */
    Matrix now_m; g.GetTransform(&now_m);
    REAL mv[6]{}; now_m.GetElements(mv);
    const float u = mv[0] > 0.f ? mv[0] : 1.f;
    std::vector<std::pair<const Font*, int>> ups;
    auto up_of = [&](const Font& f) {
        for (const auto& k : ups) if (k.first == &f) return k.second;
        const int w = int(std::ceil(f.GetSize() * u)) + 4, h = int(std::ceil(f.GetSize() * 2.f * u)) + 4;
        int up = 0;
        Bitmap one(w, h, PixelFormat32bppARGB);
        {
            Graphics go(&one);
            go.Clear(Color(255, 0, 0, 0));
            go.SetTextRenderingHint(g.GetTextRenderingHint());
            go.ScaleTransform(u, u);
            SolidBrush white(Color(255, 255, 255, 255));
            StringFormat at(&left); at.SetLineAlignment(StringAlignmentNear);
            go.DrawString(L"1", 1, &f, RectF(0, 0, f.GetSize() * 2.f, f.GetSize() * 2.f), &at, &white);
        }
        for (int y = h - 1; y >= 0 && !up; --y)
            for (int x = 0; x < w; ++x) { Color c; one.GetPixel(x, y, &c); if (c.GetG() > 100) { up = y + 1; break; } }
        ups.push_back({ &f, up });
        return up;
    };
    auto stand = [&](const wchar_t* t, const Font& f, float x, float base, float w, bool to_right, Color c) {
        StringFormat at(to_right ? &right : &left);
        at.SetLineAlignment(StringAlignmentNear);
        const float y = (std::round(base * u) - float(up_of(f))) / u;
        if (shade) { SolidBrush dark(Color(BYTE(c.GetA() * 4 / 5), 0, 0, 0)); for (float o : { -.8f, .8f }) g.DrawString(t, -1, &f, RectF(x + o, y + .8f, w, f.GetSize() * 2.f), &at, &dark); }
        SolidBrush ink(c); g.DrawString(t, -1, &f, RectF(x, y, w, f.GetSize() * 2.f), &at, &ink);
    };
    auto rule = [&](float y) { Pen p(Color(170, 110, 80, 20), 1.f); g.DrawLine(&p, PointF(12.f, y), PointF(pw - 12.f, y)); };

    /* A long heading in another language gets smaller instead of being cut. */
    auto heading = [&](const wchar_t* t, float size, float x, float y, float w, bool to_right, Color c) {
        for (float px = size;; px -= .5f) {
            const auto f_p = make(px, false); const Font& f = *f_p;
            RectF m; g.MeasureString(t, -1, &f, PointF(0, 0), &left, &m);
            if (m.Width <= w || px <= 7.5f) { put(t, f, x, y, w, to_right, c); return std::min(m.Width, w); }
        }
    };
    /* What the big clock counts, over it. */
    if (!s.wait_door) heading(gi::get(lang, s.practice_mode ? gi::HUD_COL_ROOM_TIME : gi::HUD_COL_TIME), 10.5f, 16.f, 43.5f, 130.f, false, dim);

    /* The room in a gold plate, as the menus' badges. */
    {
        wchar_t code[16], visit[16] = L"";
        cv_ghost::room_name(code, s.key);
        if (s.key.visit > 1) std::swprintf(visit, 16, L"#%u", unsigned(s.key.visit));
        RectF m; g.MeasureString(gi::get(lang, gi::HUD_COL_ROOM), -1, &bold, PointF(0, 0), &left, &m);
        const float label_w = std::min(m.Width, 60.f);
        put(gi::get(lang, gi::HUD_COL_ROOM), bold, 16.f, 16.f, label_w + 4.f, false, cream);
        g.MeasureString(code, -1, &room_font, PointF(0, 0), &left, &m);
        const float x = 16.f + label_w + 7.f, w = m.Width + 11.f;
        LinearGradientBrush plate(RectF(x, 7.f, w, 18.f), Color(255, 255, 240, 180), Color(255, 190, 143, 50), LinearGradientModeVertical);
        GraphicsPath badge; cv_keycap::rounded(badge, x, 8.f, w, 16.f, 1.5f);
        g.FillPath(&plate, &badge);
        StringFormat mid(&left); mid.SetAlignment(StringAlignmentCenter);
        SolidBrush ink(Color(255, 26, 18, 6));
        g.DrawString(code, -1, &room_font, RectF(x, 7.4f, w + 1.f, 18.f), &mid, &ink);
        if (visit[0]) put(visit, text, x + w + 5.f, 16.f, 34.f, false, dim);
    }
    /* What goes on, with the red light of a recorder while something is being recorded for the ghost.
     * With a ghost it goes to the corner; without one, to the place of the bar. */
    const bool recording = !s.wait_door && !s.rerec_next && (s.rerec || !s.has_ref);
    if (recording || s.wait_door || s.rerec_next) {
        const wchar_t* status = gi::get(lang, s.wait_door ? gi::HUD_WAIT_DOOR : s.rerec_next ? gi::HUD_RERECORD_NEXT
                                            : !s.rerec ? gi::HUD_REC_FIRST : s.practice_mode ? gi::HUD_RERECORDING : gi::HUD_RERECORDING_ALL);
        const Color ink = s.rerec_next ? gold : cream;
        const float light = recording ? 12.f : 0.f;
        float x = 16.f, y = s.wait_door ? 64.f : 16.f;
        if (!s.wait_door) x = pw - 14.f - heading(status, 11.f, 132.f + light, y, pw - 146.f - light, true, ink) - light;
        else heading(status, 11.f, x + light, y, pw - 28.f - light, false, ink);
        if (recording) { SolidBrush b(red); g.FillEllipse(&b, RectF(x, y - 3.5f, 7.f, 7.f)); }
    }

    /* The time to beat: in the header; beside the clock while something is recorded for the first time. */
    if (!s.wait_door) {
        const wchar_t* name = gi::get(lang, s.has_ref && !s.ref_best ? gi::HUD_LAST : gi::HUD_BEST);
        if (!s.has_ref) {
            heading(name, 10.5f, 190.f, 58.f, pw - 206.f, true, dim);
            put(L"\u2014", row_num, 190.f, 74.f, pw - 206.f, true, gold);
        } else if (!recording && !s.rerec_next) {
            const auto big_p = cv_port_ui::font(1, Role::BODY600, 15.f);
            wchar_t t[32]; time_text(t, s.ref_ms);
            RectF m; g.MeasureString(t, -1, big_p.get(), PointF(0, 0), &left, &m);
            put(t, *big_p, pw - 18.f - m.Width, 16.f, m.Width + 4.f, false, gold);
            heading(name, 10.5f, 142.f, 16.f, pw - 166.f - m.Width, true, dim);
        }
    }

    /* A key of the keyboard, whichever the player chose; its width comes back. A long name gets smaller letters. */
    auto key_cap = [&](const std::wstring& key, float x, float y, float h, float size, BYTE ink_a, bool draw) {
        RectF m; float w = 0.f;
        for (;; size -= .5f) {
            const auto f_p = make(size, true); const Font& f = *f_p;
            g.MeasureString(key.c_str(), -1, &f, PointF(0, 0), &left, &m);
            w = std::clamp(m.Width + 10.f, h + 2.f, 62.f);
            if (m.Width <= w - 6.f || size <= 7.f) break;
        }
        if (!draw) return w;
        const auto cap_p = make(size, true); const Font& cap = *cap_p;
        GraphicsPath under, face;
        cv_keycap::rounded(under, x, y, w, h, 3.5f); cv_keycap::rounded(face, x + 1.f, y + 1.f, w - 2.f, h - 3.2f, 2.6f);
        SolidBrush dark(Color(ink_a, 98, 106, 124)), light(Color(ink_a, 234, 238, 246)), ink(Color(255, 28, 34, 42));
        g.FillPath(&dark, &under); g.FillPath(&light, &face);
        StringFormat mid(StringFormat::GenericTypographic());
        mid.SetAlignment(StringAlignmentCenter); mid.SetLineAlignment(StringAlignmentCenter); mid.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(key.c_str(), -1, &cap, RectF(x, y - .6f, w, h - 1.f), &mid, &ink);
        return w;
    };

    const auto list = actions(st, s, lang);
    const float keys_y = gi::PANEL_TIMES + gi::panel_rows_height(rows);   /* the times first, then the keys, then the tip */
    if (!list.empty()) rule(keys_y);
    for (size_t i = 0; i < list.size(); ++i) {
        float x = (i & 1) ? 164.f : 14.f;
        const float end = (i & 1) ? pw - 10.f : 158.f, y = keys_y + 9.f + float(i / 2) * 27.f, h = 18.f;
        const BYTE ink_a = list[i].on ? 255 : 95;
        x += key_cap(list[i].key, x, y, h, 10.5f, ink_a, true);
        x += 6.f;
        float px = 11.5f;   /* a long word in another language gets smaller instead of being cut */
        for (; px > 8.5f; px -= .5f) {
            const auto f_p = make(px, false); const Font& f = *f_p; RectF m;
            g.MeasureString(list[i].label, -1, &f, PointF(0, 0), &left, &m);
            if (m.Width <= end - x) break;
        }
        const auto f_p = make(px, false); const Font& f = *f_p;
        put(list[i].label, f, x, y + h * .5f - .5f, end - x + 2.f, false, Color(ink_a, 230, 236, 248));
    }

    /* While recording: from where to where, and when it counts. Else when the best changes by itself, and how to record again. */
    if (st.key_rerec > 0 && !s.wait_door && !s.rerec_next) {
        const bool recording = s.rerec || !s.has_ref;
        std::wstring above = gi::get(lang, recording ? gi::HINT_ROOM : gi::HINT_AUTO);
        if (lang == 9) above = L"\u202B" + above + L"\u202C";
        heading(above.c_str(), 10.5f, 16.f, ph - 32.f, pw - 30.f, false, dim);
        const std::wstring tip = gi::get(lang, recording ? gi::HINT_DOOR : s.practice_mode ? gi::HINT_REREC_ROOM : gi::HINT_REREC);
        const size_t k = tip.find(L"{k}");
        const float y = ph - 14.f;
        if (k == std::wstring::npos) heading((lang == 9 ? L"\u202B" + tip + L"\u202C" : tip).c_str(), 10.5f, 16.f, y, pw - 30.f, false, dim);
        else {
            /* The key itself goes in the middle of the sentence. */
            std::wstring one = tip.substr(0, k), two = tip.substr(k + 3);
            while (!one.empty() && one.back() == L' ') one.pop_back();
            while (!two.empty() && two.front() == L' ') two.erase(two.begin());
            const float gap_one = one.empty() ? 0.f : 5.f, gap_two = !two.empty() && (two[0] == L',' || two[0] == L'\uFF0C') ? 2.f : 5.f;
            if (lang == 9) {   /* Arabic reads from the right */
                std::swap(one, two);
                one = L"\u202B" + one + L"\u202C"; two = L"\u202B" + two + L"\u202C";
            }
            const std::wstring key = cv_key_cap_label(st.key_rerec);
            const float kw = key_cap(key, 0.f, 0.f, 16.f, 9.5f, 255, false);
            /* Where the ink of a text ends, seen on the pixels: the measured width is off by some at each size. */
            auto ink_end = [&](const std::wstring& t, const Font& f, float w) {
                Bitmap line(std::max(1, int(std::ceil((w + 12.f) * u))), std::max(1, int(std::ceil(18.f * u))), PixelFormat32bppARGB);
                {
                    Graphics gl(&line);
                    gl.Clear(Color(255, 0, 0, 0));
                    gl.SetTextRenderingHint(g.GetTextRenderingHint());
                    gl.ScaleTransform(u, u);
                    SolidBrush white(Color(255, 255, 255, 255));
                    gl.DrawString(t.c_str(), -1, &f, RectF(0, 0, w + 12.f, 18.f), &left, &white);
                }
                for (int x = int(line.GetWidth()) - 1; x >= 0; --x)
                    for (int y = 0; y < int(line.GetHeight()); ++y) { Color c; line.GetPixel(x, y, &c); if (c.GetG() > 60) return float(x + 1) / u; }
                return 0.f;
            };
            for (float px = 10.5f;; px -= .5f) {
                const auto f_p = make(px, false); const Font& f = *f_p;
                RectF a, b;
                g.MeasureString(one.c_str(), -1, &f, PointF(0, 0), &left, &a); g.MeasureString(two.c_str(), -1, &f, PointF(0, 0), &left, &b);
                a.Width = one.empty() ? 0.f : ink_end(one, f, a.Width);
                if (a.Width + gap_one + kw + gap_two + b.Width > pw - 30.f && px > 7.5f) continue;
                float x = 16.f;
                put(one.c_str(), f, x, y, a.Width + 12.f, false, dim); x += a.Width + gap_one;
                key_cap(key, x, y - 8.f, 16.f, 9.5f, 255, true); x += kw + gap_two;
                put(two.c_str(), f, x, y, pw - 12.f - x, false, dim);
                break;
            }
        }
    }

    if (rows > 0) {
        const float y0 = gi::PANEL_TIMES;
        rule(y0);
        put(gi::get(lang, gi::HUD_COL_ROOM), text, 16.f, y0 + 13.f, 60.f, false, dim);
        heading(gi::get(lang, gi::HUD_COL_ROOM_TIME), 11.f, 62.f, y0 + 13.f, 92.f, true, dim);
        put(L"+/-", text, 150.f, y0 + 13.f, 58.f, true, dim);
        heading(gi::get(lang, gi::HUD_COL_TIME), 11.f, 212.f, y0 + 13.f, pw - 228.f, true, dim);
        /* The rooms played, the one being played, and the ones to come in the recording: from `first` on. */
        const int played = int(s.recent->size()), cur = s.wait_door ? 0 : 1;
        for (int i = 0; i < rows; ++i) {
            const int n = first + i;
            const float y = y0 + 37.5f + float(i) * 21.f;
            wchar_t name[32], code[16], t[32];
            auto named = [&](const cv_ghost::RoomKey& k) {
                cv_ghost::room_name(code, k);
                if (k.visit > 1) std::swprintf(name, 32, L"%ls #%u", code, unsigned(k.visit));
                else std::wcscpy(name, code);
            };
            if (n < played) {
                const auto& e = (*s.recent)[size_t(n)];
                named(e.key);
                stand(name, row_num, 16.f, y, 88.f, false, cream);
                time_text(t, e.room_ms);
                stand(t, row_num, 78.f, y, 76.f, true, cream);
                if (e.has_best) {
                    const Difference d = difference(e.delta_ms);
                    stand(d.text, row_num, 150.f, y, 58.f, true, e.is_new_best ? gold : d.rgb == kGreen ? green : d.rgb == kRed ? red : cream);
                } else stand(gi::new_row(lang), bold, 150.f, y, 58.f, true, gold);
                time_text(t, e.total_ms);
                stand(t, row_num, 212.f, y, pw - 228.f, true, dim);
            } else if (cur && n == played) {
                const float row_top = y - 14.5f;
                SolidBrush hi_bg(Color(56, 255, 216, 106));
                SolidBrush hi_bar(Color(255, 255, 216, 106));
                g.FillRectangle(&hi_bg, RectF(6.f, row_top, pw - 12.f, 20.f));
                g.FillRectangle(&hi_bar, RectF(6.f, row_top, 2.5f, 20.f));
                const Color bright(255, 255, 243, 200);
                named(s.key);
                stand(name, row_num, 16.f, y, 88.f, false, bright);
                if (s.has_ref) {
                    time_text(t, s.ref_room_ms);
                    stand(t, row_num, 78.f, y, 76.f, true, cream);
                    time_text(t, s.ref_ms);
                    stand(t, row_num, 212.f, y, pw - 228.f, true, bright);
                } else {
                    stand(L"\u2014", text, 78.f, y, 76.f, true, dim);
                    stand(L"\u2014", text, 212.f, y, pw - 228.f, true, dim);
                }
            } else if (const size_t k = size_t(n - played - cur); k < s.ahead->size()) {
                const auto& e = (*s.ahead)[k];
                named(e.key);
                stand(name, row_num, 16.f, y, 88.f, false, dim);
                time_text(t, e.room_ms);
                stand(t, row_num, 78.f, y, 76.f, true, dim);
                time_text(t, e.total_ms);
                stand(t, row_num, 212.f, y, pw - 228.f, true, dim);
            }
        }
    }
}

/* Who is winning, over the difference. */
inline void draw_side(Gdiplus::Graphics& g, const wchar_t* name, float w, uint32_t rgb, bool bold, int lang) {
    using namespace Gdiplus;
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    StringFormat f(StringFormat::GenericTypographic());
    f.SetFormatFlags(StringFormatFlagsNoWrap); f.SetAlignment(StringAlignmentFar); f.SetLineAlignment(StringAlignmentCenter);
    SolidBrush ink(Color(255, BYTE(rgb >> 16), BYTE(rgb >> 8), BYTE(rgb)));
    for (float px = 10.5f;; px -= .5f) {
        const auto font_p = cv_port_ui::font(lang, bold ? cv_port_ui::Role::BODY600 : cv_port_ui::Role::BODY500, px * (cv_port_ui::native_fonts(lang) ? 1.14f : 1.f));
        const Font& font = *font_p;
        RectF m; g.MeasureString(name, -1, &font, PointF(0, 0), &f, &m);
        if (m.Width > w - 4.f && px > 7.5f) continue;
        g.DrawString(name, -1, &font, RectF(0, 0, w, 18.f), &f, &ink);
        return;
    }
}

inline void box_quads(uint32_t width, uint32_t height, std::vector<rsx_ui_quad>& out) {
    const auto& st = cv_ghost::state();
    if (!st.enabled || !st.show_panel || width < 480 || height < 320) return;
    const auto snap = cv_ghost::get_hud_snapshot();
    const int wheel = cv_free_camera::flying ? 0 : rsx_d3d12_take_wheel();   /* asked for in every picture: what was turned with the box away is forgotten */
    if (!snap.active) return;

    /* Free mouse-draggable position (normalized 0..1000, persisted in ghosts\panel_pos.txt). */
    static bool pos_loaded = false;
    static int pos_nx = 980, pos_ny = 780; /* default: lower-right above weapon HUD */
    static int last_reset_gen = 0, last_pos_gen = 0;
    static bool dragging = false, prev_down = false;
    static float grab_x = 0.f, grab_y = 0.f;
    if (!pos_loaded) {
        pos_loaded = true;
        const char* ex = std::getenv("CV_GHOST_POS_X");
        const char* ey = std::getenv("CV_GHOST_POS_Y");
        if (ex && ey && *ex && *ey) {
            pos_nx = std::clamp(std::atoi(ex), 0, 1000);
            pos_ny = std::clamp(std::atoi(ey), 0, 1000);
        }
        if (FILE* pf = std::fopen("ghosts\\panel_pos.txt", "r")) {
            int nx = pos_nx, ny = pos_ny;
            if (std::fscanf(pf, "%d %d", &nx, &ny) == 2) {
                pos_nx = std::clamp(nx, 0, 1000);
                pos_ny = std::clamp(ny, 0, 1000);
            }
            std::fclose(pf);
        }
    }
    if (const char* pg = std::getenv("CV_GHOST_POS_GEN")) {
        const int g = std::atoi(pg);
        if (g > last_pos_gen) {
            last_pos_gen = g;
            if (const char* ex = std::getenv("CV_GHOST_POS_X")) pos_nx = std::clamp(std::atoi(ex), 0, 1000);
            if (const char* ey = std::getenv("CV_GHOST_POS_Y")) pos_ny = std::clamp(std::atoi(ey), 0, 1000);
        }
    }
    if (const char* rg = std::getenv("CV_GHOST_POS_RESET")) {
        const int g = std::atoi(rg);
        if (g > last_reset_gen) {
            last_reset_gen = g;
            pos_nx = 980; pos_ny = 780;
            DeleteFileA("ghosts\\panel_pos.txt");
        }
    }

    int lang = 1; /* default EN */
    if (const char* el = std::getenv("CV_GHOST_LANG")) lang = gi::clamp_lang(std::atoi(el));
    else if (const char* sl = std::getenv("SRT_LANG")) lang = gi::clamp_lang(std::atoi(sl));

    const int max_rows = std::clamp(st.panel_rows, 0, 10);
    const bool show_cur = !snap.wait_door && max_rows > 0;
    /* The list: normally its last rooms, down to the one being played. The mouse wheel over the box goes up to the
     * first room and down to the ones still to come in the recording; crossing a door brings it back. */
    const int played = int(snap.recent->size()), cur = show_cur ? 1 : 0, all = max_rows > 0 ? played + cur + (cur ? int(snap.ahead->size()) : 0) : 0;
    const int live_rows = std::min(max_rows, played + cur), live_first = played + cur - live_rows;
    static int first_row = -1, seen_played = -1, wheel_left = 0;   /* -1: not scrolled */
    static cv_ghost::RoomKey seen_room{};
    static bool over_box = false;
    static bool bar_held = false, over_bar = false;   /* the scroll bar, dragged by itself: the rest of the box moves the box */
    static float bar_grab = 0.f;
    if (seen_played != played || !cv_ghost::same_key(seen_room, snap.key)) { seen_played = played; seen_room = snap.key; first_row = -1; }
    if (wheel && over_box && all > live_rows) {
        static ULONGLONG last_turn = 0; static int speed = 1;
        const ULONGLONG t = GetTickCount64();
        speed = t - last_turn < 120 ? std::min(speed + 1, 12) : 1;   /* turned fast, it runs: a whole game has over 300 rooms */
        last_turn = t;
        wheel_left += wheel;
        const int turns = wheel_left / WHEEL_DELTA;
        wheel_left -= turns * WHEEL_DELTA;
        if (turns) {
            first_row = std::clamp((first_row < 0 ? live_first : first_row) - turns * speed, 0, all - std::min(max_rows, all));
            if (first_row == live_first && std::min(max_rows, all) == live_rows) first_row = -1;
        }
    }
    const int rows = first_row < 0 ? live_rows : std::min(max_rows, all);
    const int first = first_row < 0 ? live_first : std::min(first_row, all - rows);
    const float ph = gi::panel_height(st.key_toggle, st.key_best_last, st.key_rerec, st.key_power, rows);
    int percent = 100;
    if (const char* e = std::getenv("CV_GHOST_PANEL_SCALE"); e && *e) percent = std::atoi(e);
    const float u = std::min({std::clamp(float(height) / 1080.f, .65f, 1.5f) * gi::panel_scale(percent, ph), float(height) / ph, float(width) / gi::PANEL_W});
    const float box_w = gi::PANEL_W * u, box_h = ph * u;

    /* The still part, drawn again only when something in it changes. */
    static std::vector<rsx_ui_quad> still, side[2];   /* and the name of the difference: ahead, behind */
    static std::string drawn;
    {
        const char *eo = std::getenv("SRT_OPACITY"), *eb = std::getenv("CV_GHOST_PANEL_BORDER") ? std::getenv("CV_GHOST_PANEL_BORDER") : std::getenv("SRT_BORDER"), *ep = std::getenv("CV_GHOST_PANEL_OPACITY");
        const auto last = snap.recent->empty() ? cv_ghost::SplitHistoryEntry{} : snap.recent->back();
        char now[256];
        std::snprintf(now, sizeof now, "%u %u %d %d %d%d%d%d%d%d%d%d %u %u.%u %u %.2f %d %d %d %d %s %s %u%u%u %.3f %u %s %.3f %d %u",
                      width, height, lang, rows, snap.two_ghosts, snap.practice_mode, snap.has_ref, snap.ref_best, snap.wait_door, snap.rerec, snap.rerec_next, snap.can_rerec,
                      unsigned(snap.key.stage), unsigned(snap.key.room), unsigned(snap.key.variant), unsigned(snap.key.visit), snap.ref_ms,
                      st.key_toggle, st.key_best_last, st.key_rerec, st.key_power, eo ? eo : "", eb ? eb : "",
                      unsigned(last.key.stage), unsigned(last.key.room), unsigned(last.key.visit), last.time_ms, unsigned(snap.recent->size()), ep ? ep : "", u, first, unsigned(snap.ahead->size()));
        if (drawn != now) {
            drawn = now;
            init_gdiplus();
            Bitmap image(int(std::ceil(box_w)), int(std::ceil(box_h)), PixelFormat32bppARGB);
            Graphics g(&image);
            g.Clear(Color(0, 0, 0, 0));
            g.ScaleTransform(u, u);
            draw_static(g, st, snap, lang, rows, first, ph);
            g.Flush();
            cv_ui_raster::raster(image, still, size_t(std::clamp(9500.f * u * u, 6500.f, 19000.f)));
            for (int i = 0; i < 2; ++i) {
                Bitmap name(int(std::ceil(146.f * u)), int(std::ceil(18.f * u)), PixelFormat32bppARGB);
                Graphics gs(&name);
                gs.Clear(Color(0, 0, 0, 0));
                gs.ScaleTransform(u, u);
                draw_side(gs, gi::get(lang, i ? gi::HUD_BEHIND : gi::HUD_AHEAD), 146.f, i ? kRed : kGreen, lang != 3 && lang != 10 && lang != 11, lang);   /* small bold kanji and hangul smear */
                gs.Flush();
                side[i].clear();
                cv_ui_raster::raster(name, side[i], 2500);
            }
        }
    }

    const float max_x = std::max(0.f, float(width) - box_w);
    const float max_y = std::max(0.f, float(height) - box_h);
    float cur_px = std::round(max_x * (float(pos_nx) / 1000.f));
    float cur_py = std::round(max_y * (float(pos_ny) / 1000.f));

    /* Free drag directly on the game window (just like SRT free placement). */
    HWND gw = (HWND)rsx_d3d12_window();
    bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool in_reach = false;
    /* The scroll bar: where it is and how tall its knob, in the panel's own units. */
    const bool scrolls = rows > 0 && all > rows;
    const float bar_top = gi::PANEL_TIMES + 24.f, bar_tall = float(rows) * 21.f - 2.f;
    const float knob = scrolls ? std::max(std::min(22.f, bar_tall * .6f), bar_tall * float(rows) / float(all)) : 0.f;
    const float knob_at = scrolls ? (bar_tall - knob) * float(first) / float(all - rows) : 0.f;
    bool mouse = false;
    float mx = 0.f, my = 0.f;
    if (gw && IsWindow(gw) && GetForegroundWindow() == gw) {
        RECT cr{}; POINT pt{};
        if (GetClientRect(gw, &cr) && cr.right > 0 && cr.bottom > 0 && GetCursorPos(&pt) && ScreenToClient(gw, &pt)) {
            mx = float(pt.x) * float(width) / float(cr.right);
            my = float(pt.y) * float(height) / float(cr.bottom);
            mouse = true;
        }
    }
#ifndef CV_DISTRIBUTION
    /* The laboratory's mouse, with the window out of sight: "x y button", from the box's corner when last released, in its own units. */
    if (static const char* hand = std::getenv("CV_GHOST_TEST_MOUSE"); hand) {
        static float x0 = 0.f, y0 = 0.f;
        static float hx = -99.f, hy = -99.f; static int hd = 0;
        if (FILE* f = std::fopen(hand, "r")) { float a, b; int c; if (std::fscanf(f, "%f %f %d", &a, &b, &c) == 3) { hx = a; hy = b; hd = c; } std::fclose(f); }
        if (!prev_down) { x0 = cur_px; y0 = cur_py; }
        mx = x0 + hx * u; my = y0 + hy * u; down = hd != 0; mouse = true;
    }
#endif
    {
        if (mouse) {
            in_reach = true;
            over_box = mx >= cur_px && mx <= cur_px + box_w && my >= cur_py && my <= cur_py + box_h;
            const float bx = (mx - cur_px) / u, by = (my - cur_py) / u - bar_top;
            over_bar = scrolls && bx >= gi::PANEL_W - 15.f && bx <= gi::PANEL_W && by >= -4.f && by <= bar_tall + 4.f;
            if (!down) bar_held = false;
            if (down && !prev_down && over_bar && !cv_free_camera::flying) {
                bar_held = true;
                bar_grab = by >= knob_at && by <= knob_at + knob ? by - knob_at : knob * .5f;   /* off the knob: it comes to the mouse */
            } else if (down && !prev_down) {
                if (mx >= cur_px && mx <= cur_px + box_w && my >= cur_py && my <= cur_py + box_h) {
                    dragging = true;
                    grab_x = mx - cur_px;
                    grab_y = my - cur_py;
                }
            }
            if (bar_held && scrolls) {
                const int to = std::clamp(int(std::lround((by - bar_grab) / std::max(1.f, bar_tall - knob) * float(all - rows))), 0, all - rows);
                if (to != first) first_row = to == live_first && rows == live_rows ? -1 : to;
            }
            if (dragging) {
                if (down) {
                    cur_px = std::round(std::clamp(mx - grab_x, 0.f, max_x));
                    cur_py = std::round(std::clamp(my - grab_y, 0.f, max_y));
                    pos_nx = (max_x > 1.f) ? std::clamp(int(std::lround(cur_px * 1000.f / max_x)), 0, 1000) : 0;
                    pos_ny = (max_y > 1.f) ? std::clamp(int(std::lround(cur_py * 1000.f / max_y)), 0, 1000) : 0;
                } else {
                    dragging = false;
                    CreateDirectoryA("ghosts", NULL);
                    if (FILE* pf = std::fopen("ghosts\\panel_pos.txt", "w")) {
                        std::fprintf(pf, "%d %d\n", pos_nx, pos_ny);
                        std::fclose(pf);
                    }
                }
            }
        }
    }
    if (!in_reach) dragging = bar_held = over_bar = over_box = false;
    prev_down = down;
#ifndef CV_DISTRIBUTION
    static const bool robot = std::getenv("CV_GHOST_TEST_WHEEL") != nullptr;   /* the laboratory turns the wheel with the window out of sight */
    if (robot) over_box = true;
#endif

    out.reserve(out.size() + still.size() + 4096);
    for (auto q : still) { q.x += cur_px; q.y += cur_py; out.push_back(q); }

    /* The numbers and the bar. */
    static Glyphs clock, diff;
    clock.build(34.f * u, 260); diff.build(25.f * u, 190);
    auto rect = [&](float x, float y, float w, float h, uint32_t rgb) {
        cv_ghost::push_rect(out, cur_px + x * u, cur_py + y * u, w * u, h * u, 0xFF000000u | rgb);
    };
    /* Where the list stands, while the mouse is over the box or it is scrolled. */
    if (rows > 0 && all > rows && (over_box || bar_held || first_row >= 0)) {
        rect(gi::PANEL_W - 10.f, bar_top, 6.f, bar_tall, 0x2A3146u);
        rect(gi::PANEL_W - 10.f, bar_top + knob_at, 6.f, knob, bar_held || over_bar ? 0xFFDC7Au : 0xE3B84Eu);
    }
    wchar_t t[32]; time_text(t, snap.lrt_ms);
    if (snap.wait_door) return;
    int back = 88;
    if (const char* e = std::getenv("CV_GHOST_PANEL_OPACITY"); e && *e) back = std::atoi(e);
    else if (const char* e = std::getenv("SRT_OPACITY")) back = std::atoi(e);
    const bool shade = back < 35;   /* hardly any background: a shadow under the numbers */
    if (shade) clock.put(out, t, cur_px + 16.f * u, cur_py + 68.f * u, 0x000000u, .8f);
    clock.put(out, t, cur_px + 15.f * u, cur_py + 66.5f * u, kCream, 1.f);
    if (!snap.has_ref) return;
    const float len = gi::PANEL_W - 32.f;
    rect(16.f, 87.f, len, 3.5f, 0x2A3146u);
    if (snap.has_delta) {
        const Difference d = shown_difference(true, snap.delta_ms);
        const float dx = cur_px + (gi::PANEL_W - 15.f) * u - diff.width(d.text), dy = cur_py + 66.5f * u + clock.half - diff.half;
        if (shade) diff.put(out, d.text, dx + u, dy + 1.5f * u, 0x000000u, .8f);
        diff.put(out, d.text, dx, dy, d.rgb, 1.f);
        if (d.rgb != kWhite)
            for (auto q : side[d.rgb == kRed]) { q.x += cur_px + std::round((gi::PANEL_W - 162.f) * u); q.y += cur_py + std::round(34.5f * u); out.push_back(q); }
    }
    if (snap.on_route) rect(16.f, 87.f, len * std::clamp(snap.player_part, 0.f, 1.f), 3.5f, 0xE3B84Eu);
    rect(16.f + len * std::clamp(snap.ghost_part, 0.f, 1.f) - 1.5f, 83.5f, 3.f, 10.f, 0xE6ECF8u);
    /* LiveSplit-style live +delay on the highlighted current split once past the ghost's door time. */
    if (show_cur && played >= first && played < first + rows && snap.lrt_ms > snap.ref_ms + 50.f) {
        static Glyphs row_diff;
        row_diff.build(12.5f * u, 110);
        const Difference d = difference(snap.lrt_ms - snap.ref_ms);
        const float ry = gi::PANEL_TIMES + 37.5f + float(played - first) * 21.f - 5.3f;
        row_diff.put(out, d.text, cur_px + 208.f * u - row_diff.width(d.text), cur_py + ry * u, d.rgb, 1.f);
    }
}

} // namespace cv_ghost_panel
