/* rsx_perf_overlay.c -- see rsx_perf_overlay.h.
 *
 * Twice a second the numbers are taken and the panel is drawn on the CPU (GDI
 * lettering, a gradient panel with corner ticks) into a small image at the back
 * buffer's own pixels, on a thread of its own: it takes 8 ms or more, and on the
 * render thread that was a late frame twice a second. The image goes to the GPU as runs of equal pixels, the
 * same flat quads the UI batch draws. GPU load comes from the "GPU Engine"
 * performance counters, read on a thread of its own since a read can take
 * tens of milliseconds.
 */
#include "rsx_perf_overlay.h"
#include "rsx_fsr31.h"
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <dxgi1_4.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "psapi.lib")

enum { OV_FPS = 1, OV_MS = 2, OV_CPU = 4, OV_GPU = 8, OV_RAM = 16, OV_VRAM = 32, OV_SPU = 64, OV_RSX = 128, OV_PPU = 256, OV_GRAPH = 512 };

static unsigned overlay_items(void)
{
    const char* e = getenv("PERF_OVERLAY");
    static const struct { const char* id; unsigned bit; } k[] = {
        { "fps", OV_FPS }, { "ms", OV_MS }, { "cpu", OV_CPU }, { "gpu", OV_GPU }, { "ram", OV_RAM }, { "vram", OV_VRAM },
        { "spu", OV_SPU }, { "rsx", OV_RSX }, { "ppu", OV_PPU }, { "graph", OV_GRAPH } };
    unsigned items = 0;
    while (e && *e) {
        const char* end = strchr(e, ',');
        const size_t n = end ? (size_t)(end - e) : strlen(e);
        for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
            if (strlen(k[i].id) == n && !_strnicmp(e, k[i].id, n)) items |= k[i].bit;
        e = end ? end + 1 : NULL;
    }
    return items;
}

/* ---- the numbers -------------------------------------------------------- */
static LARGE_INTEGER s_qpf, s_win_start, s_last_ft;
static unsigned s_win_frames;
static unsigned s_present_start;
static int s_present_valid;
enum { FT_N = 240 };
static float s_ft_ring[FT_N];
static int s_ft_head, s_ft_count;

void perf_overlay_frame(void)
{
    LARGE_INTEGER now;
    if (!s_qpf.QuadPart) {
        QueryPerformanceFrequency(&s_qpf); QueryPerformanceCounter(&s_win_start);
        s_last_ft = s_win_start;
        s_present_valid = rsx_fsr31_present_count(&s_present_start) == 1;
    } else {
        QueryPerformanceCounter(&now);
        const double dt_ms = (double)(now.QuadPart - s_last_ft.QuadPart) * 1000.0 / (double)s_qpf.QuadPart;
        s_last_ft = now;
        if (dt_ms > 0.0 && dt_ms < 1000.0) {
            s_ft_ring[s_ft_head] = (float)dt_ms;
            s_ft_head = (s_ft_head + 1) % FT_N;
            if (s_ft_count < FT_N) s_ft_count++;
        }
    }
    s_win_frames++;
}

/* GPU: the 3D engines' utilization over every process, once a second. */
static volatile LONG s_gpu_pct = -1;
static DWORD WINAPI gpu_thread(LPVOID unused)
{
    (void)unused;
    for (;;) {
        PDH_HQUERY q = NULL; PDH_HCOUNTER c = NULL;
        if (PdhOpenQueryW(NULL, 0, &q) != ERROR_SUCCESS) { Sleep(5000); continue; }
        if (PdhAddEnglishCounterW(q, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &c) != ERROR_SUCCESS) {
            PdhCloseQuery(q); Sleep(10000); continue;
        }
        PdhCollectQueryData(q);
        /* the instances (one per process and engine) are expanded when the
         * counter is added: start over now and then to see new ones */
        for (int i = 0; i < 10; i++) {
            Sleep(1000);
            if (PdhCollectQueryData(q) != ERROR_SUCCESS) break;
            DWORD size = 0, n = 0;
            if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, NULL) != PDH_MORE_DATA) continue;
            PDH_FMT_COUNTERVALUE_ITEM_W* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)malloc(size);
            if (!items) continue;
            if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, items) == ERROR_SUCCESS) {
                double sum = 0;
                for (DWORD k = 0; k < n; k++)
                    if (items[k].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || items[k].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)
                        sum += items[k].FmtValue.doubleValue;
                InterlockedExchange(&s_gpu_pct, (LONG)(sum > 100 ? 100 : sum + 0.5));
            }
            free(items);
        }
        PdhCloseQuery(q);
    }
}

/* SPU and RSX: how busy the threads emulating them are, as a share of one
 * core. SPU is its busiest thread ("spu:*" / "spurs:*", named by the runtime),
 * RSX the renderer ("rsx_render"): at 100% that side is what holds the frame
 * rate back. Sampled once a second on a thread of its own, since walking the
 * process's threads takes a millisecond or two. */
static volatile LONG s_ppu_pct = -1, s_spu_pct = -1, s_rsx_pct = -1;
static DWORD WINAPI threads_thread(LPVOID unused)
{
    (void)unused;
    typedef HRESULT (WINAPI *get_desc_fn)(HANDLE, PWSTR*);
    HMODULE k = GetModuleHandleA("kernel32.dll");
    get_desc_fn get_desc = k ? (get_desc_fn)(void*)GetProcAddress(k, "GetThreadDescription") : NULL;
    if (!get_desc) return 0;
    enum { MAXT = 512 };
    static DWORD prev_tid[MAXT]; static unsigned long long prev_t[MAXT]; static int nprev;
    static DWORD tid[MAXT]; static unsigned long long tot[MAXT];
    LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    const DWORD pid = GetCurrentProcessId();
    for (;;) {
        Sleep(1000);
        QueryPerformanceCounter(&t1);
        const double wall = (double)(t1.QuadPart - t0.QuadPart) / (double)f.QuadPart; t0 = t1;
        double ppu = 0, spu = 0, rsx = 0; int n = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) continue;
        THREADENTRY32 te; te.dwSize = sizeof te;
        for (BOOL ok = Thread32First(snap, &te); ok && n < MAXT; ok = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != pid) continue;
            HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
            if (!h) continue;
            FILETIME c, e, kt, ut; PWSTR name = NULL;
            if (GetThreadTimes(h, &c, &e, &kt, &ut)) {
                const unsigned long long cpu = ((unsigned long long)kt.dwHighDateTime << 32 | kt.dwLowDateTime)
                                             + ((unsigned long long)ut.dwHighDateTime << 32 | ut.dwLowDateTime);
                unsigned long long before = cpu;   /* a new thread counts from its next sample */
                for (int i = 0; i < nprev; i++) if (prev_tid[i] == te.th32ThreadID) { before = prev_t[i]; break; }
                tid[n] = te.th32ThreadID; tot[n] = cpu; n++;
                const double share = wall > 0 ? (double)(cpu - before) / 1e7 / wall : 0;
                if (SUCCEEDED(get_desc(h, &name)) && name) {
                    if (!wcsncmp(name, L"ppu:", 4)) { if (share > ppu) ppu = share; }
                    else if (!wcsncmp(name, L"spu:", 4) || !wcsncmp(name, L"spurs:", 6)) { if (share > spu) spu = share; }
                    else if (!wcscmp(name, L"rsx_render")) { if (share > rsx) rsx = share; }
                    LocalFree(name);
                }
            }
            CloseHandle(h);
        }
        CloseHandle(snap);
        for (int i = 0; i < n; i++) { prev_tid[i] = tid[i]; prev_t[i] = tot[i]; }
        const int first = nprev == 0; nprev = n;
        if (first) continue;
        InterlockedExchange(&s_ppu_pct, (LONG)(ppu > 1 ? 100 : ppu * 100 + 0.5));
        InterlockedExchange(&s_spu_pct, (LONG)(spu > 1 ? 100 : spu * 100 + 0.5));
        InterlockedExchange(&s_rsx_pct, (LONG)(rsx > 1 ? 100 : rsx * 100 + 0.5));
    }
}

/* VRAM: this process's use of each hardware adapter's local memory. */
static const GUID k_iid_factory1 = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };
static const GUID k_iid_adapter3 = { 0x645967a4, 0x1392, 0x4310, { 0xa7, 0x98, 0x80, 0x53, 0xce, 0x3e, 0x93, 0xfd } };
static unsigned long long vram_used(void)
{
    static IDXGIAdapter3* adapters[8];
    static int n = -1;
    if (n < 0) {
        n = 0;
        IDXGIFactory1* f = NULL;
        if (SUCCEEDED(CreateDXGIFactory1(&k_iid_factory1, (void**)&f))) {
            IDXGIAdapter1* a = NULL;
            for (UINT i = 0; n < 8 && f->lpVtbl->EnumAdapters1(f, i, &a) != DXGI_ERROR_NOT_FOUND; i++) {
                DXGI_ADAPTER_DESC1 d;
                if (SUCCEEDED(a->lpVtbl->GetDesc1(a, &d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                    if (SUCCEEDED(a->lpVtbl->QueryInterface(a, &k_iid_adapter3, (void**)&adapters[n]))) n++;
                    else adapters[n] = NULL;
                }
                a->lpVtbl->Release(a);
            }
            f->lpVtbl->Release(f);
        }
    }
    unsigned long long used = 0;
    for (int i = 0; i < n; i++) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info;
        if (SUCCEEDED(adapters[i]->lpVtbl->QueryVideoMemoryInfo(adapters[i], 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
            used += info.CurrentUsage;
    }
    return used;
}

/* CPU: the whole system's busy share since the last call. */
static int cpu_pct(void)
{
    static unsigned long long last_idle, last_total;
    FILETIME fi, fk, fu;
    if (!GetSystemTimes(&fi, &fk, &fu)) return -1;
    const unsigned long long idle = ((unsigned long long)fi.dwHighDateTime << 32) | fi.dwLowDateTime;
    const unsigned long long total = (((unsigned long long)fk.dwHighDateTime << 32) | fk.dwLowDateTime)
                                   + (((unsigned long long)fu.dwHighDateTime << 32) | fu.dwLowDateTime);   /* kernel includes idle */
    const unsigned long long di = idle - last_idle, dt = total - last_total;
    const int first = last_total == 0;
    last_idle = idle; last_total = total;
    if (first || !dt) return -1;
    return (int)((dt - di) * 100 / dt);
}

/* ---- the panel ---------------------------------------------------------- */
typedef struct { float r, g, b, a; } Px;   /* premultiplied */

typedef struct { rsx_ui_quad* q; uint32_t n, cap; } QuadList;
static QuadList s_panel, s_note, s_both, s_ft_label;
static void put_quad(QuadList* l, float x, float y, float w, float h, uint32_t argb)
{
    if (l->n == l->cap) {
        uint32_t cap = l->cap ? l->cap * 2 : 2048;
        rsx_ui_quad* q = (rsx_ui_quad*)realloc(l->q, cap * sizeof *q);
        if (!q) return;
        l->q = q; l->cap = cap;
    }
    rsx_ui_quad* q = &l->q[l->n++];
    q->x = x; q->y = y; q->w = w; q->h = h; q->argb = argb; q->corner_a = 0;
}

typedef struct { wchar_t label[16], value[24], extra[24]; } Seg;   /* extra: grey, after the value */

static uint32_t px_argb(const Px* p)
{
    if (p->a <= 0.002f) return 0;
    const long a = lroundf(p->a * 255), r = lroundf(p->r / p->a), g = lroundf(p->g / p->a), b = lroundf(p->b / p->a);
    return (uint32_t)(a > 255 ? 255 : a) << 24 | (uint32_t)(r > 255 ? 255 : r) << 16
         | (uint32_t)(g > 255 ? 255 : g) << 8 | (uint32_t)(b > 255 ? 255 : b);
}

/* An image at (ox, oy) as runs of equal pixels; a run the row above also has
 * extends its quad. */
static void emit_image(QuadList* l, const Px* img, int W, int H, float ox, float oy)
{
    uint32_t* open_prev = (uint32_t*)malloc((size_t)W * sizeof(uint32_t));
    uint32_t* open_cur = (uint32_t*)malloc((size_t)W * sizeof(uint32_t));
    uint32_t* line = (uint32_t*)malloc((size_t)W * sizeof(uint32_t));
    int nprev = 0;
    for (int y = 0; y < H && open_prev && open_cur && line; y++) {
        int ncur = 0, o = 0;   /* both rows go left to right, so one pass over the row above is enough */
        for (int x = 0; x < W; x++) line[x] = px_argb(&img[(size_t)y * W + x]);
        for (int x = 0; x < W; ) {
            const uint32_t argb = line[x];
            int end = x + 1;
            while (end < W && line[end] == argb) end++;
            if (argb) {
                uint32_t k = UINT32_MAX;
                while (o < nprev && l->q[open_prev[o]].x < ox + x) o++;
                if (o < nprev) {
                    const rsx_ui_quad* u = &l->q[open_prev[o]];
                    if (u->x == ox + x && u->w == (float)(end - x) && u->argb == argb) k = open_prev[o];
                }
                if (k != UINT32_MAX) l->q[k].h += 1;
                else { put_quad(l, ox + x, oy + y, (float)(end - x), 1, argb); k = l->n - 1; }
                open_cur[ncur++] = k;
            }
            x = end;
        }
        uint32_t* t = open_prev; open_prev = open_cur; open_cur = t; nprev = ncur;
    }
    free(open_prev); free(open_cur); free(line);
}

/* PERF_OVERLAY_CORNER: tl, tr (default), bl or br. PERF_OVERLAY_LAYOUT: row
 * (default, side by side) or column (one under the other). Read every refresh. */
static int overlay_corner(void)
{
    const char* e = getenv("PERF_OVERLAY_CORNER");
    if (!e) return 1;
    return !_stricmp(e, "tl") ? 0 : !_stricmp(e, "bl") ? 2 : !_stricmp(e, "br") ? 3 : 1;
}
static int overlay_column(void)
{
    return 1;
}
/* PERF_OVERLAY_SCALE: size against the default (0.5 to 2, 1 when unset).
 * PERF_OVERLAY_BG=0: the numbers alone, outlined, without the dark box. */
static float overlay_scale(void)
{
    const char* e = getenv("PERF_OVERLAY_SCALE");
    const float v = e ? (float)atof(e) : 1.0f;
    return v >= 0.5f && v <= 2.0f ? v : 1.0f;
}
static int overlay_box(void)
{
    const char* e = getenv("PERF_OVERLAY_BG");
    return !(e && e[0] == '0');
}

static int s_panel_h, s_panel_w, s_panel_H;   /* panel geometry in pixels, 0 when none */
static float s_panel_y;
static void over(Px* p, float r, float g, float b, float a);

/* ---- fonts ---------------------------------------------------------------
 * Roboto is embedded in the exe (RCDATA "ROBOTO_REGULAR" / "ROBOTO_BOLD") and
 * registered for GDI on first use; numbers use Bahnschrift. */
static int s_roboto_ok;
static void load_embedded_fonts(void)
{
    static int done;
    static const char* const names[2] = { "ROBOTO_REGULAR", "ROBOTO_BOLD" };
    if (done) return;
    done = 1;
    for (int i = 0; i < 2; i++) {
        HRSRC r = FindResourceA(NULL, names[i], MAKEINTRESOURCEA(10));   /* RT_RCDATA */
        HGLOBAL g = r ? LoadResource(NULL, r) : NULL;
        const void* p = g ? LockResource(g) : NULL;
        const DWORD sz = r ? SizeofResource(NULL, r) : 0;
        DWORD n = 0;
        if (p && sz && AddFontMemResourceEx((PVOID)p, sz, NULL, &n) && n) s_roboto_ok = 1;
    }
}

/* The first candidate (NULL-terminated) GDI really gives; the last one is
 * taken whatever it resolves to. The caller deletes the font. */
static HFONT make_font(int px, int weight, const wchar_t* const* candidates)
{
    HDC dc = CreateCompatibleDC(NULL);
    HFONT best = NULL;
    for (int i = 0; candidates[i]; i++) {
        HFONT f = CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, candidates[i]);
        if (!f) continue;
        int ok = !dc;
        if (dc) {
            wchar_t face[LF_FACESIZE];
            HGDIOBJ old = SelectObject(dc, f);
            face[0] = 0;
            if (GetTextFaceW(dc, LF_FACESIZE, face) > 0) ok = !_wcsicmp(face, candidates[i]);
            SelectObject(dc, old);
        }
        if (ok || !candidates[i + 1]) { best = f; break; }
        DeleteObject(f);
    }
    if (dc) DeleteDC(dc);
    return best;
}
static HFONT font_label(int px)   /* labels and running text: Roboto regular */
{
    static const wchar_t* const with_roboto[] = { L"Roboto", L"Segoe UI", NULL };
    static const wchar_t* const without[] = { L"Segoe UI", NULL };
    load_embedded_fonts();
    return make_font(px, FW_NORMAL, s_roboto_ok ? with_roboto : without);
}
static HFONT font_menu(int px)   /* the notices: the letters of the port's menus */
{
    static const wchar_t* const names[] = { L"Barlow Semi Condensed SemiBold", L"Roboto", L"Segoe UI", NULL };
    static int done;
    if (!done) {
        done = 1;
        HRSRC r = FindResourceW(NULL, L"CV_FONT_BARLOW_600", MAKEINTRESOURCEW(10));
        HGLOBAL m = r ? LoadResource(NULL, r) : NULL;
        void* p = m ? LockResource(m) : NULL;
        DWORD n = 0;
        if (p) AddFontMemResourceEx(p, SizeofResource(NULL, r), NULL, &n);
    }
    load_embedded_fonts();
    return make_font(px, FW_SEMIBOLD, names);
}
static HFONT font_num(int px)   /* numbers: Bahnschrift semibold */
{
    static const wchar_t* const faces[] = { L"Bahnschrift SemiCondensed", L"Bahnschrift", L"Segoe UI", NULL };
    return make_font(px, FW_SEMIBOLD, faces);
}
static int text_w(HDC dc, const wchar_t* t)
{
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, t, (int)wcslen(t), &sz);
    return sz.cx;
}

/* Style A: a sharp rectangle with a horizontal gradient (wine red to charcoal
 * by u = x/(W-1)) and a 1 px L-shaped tick on each corner. */
static void style_panel(Px* img, int W, int H, float s)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const float u = W > 1 ? (float)x / (float)(W - 1) : 0.0f;
            const float t = u >= 0.45f ? 1.0f : u / 0.45f;
            const float a = 0.84f + (0.88f - 0.84f) * t;
            Px* p = &img[(size_t)y * W + x];
            p->r = (90.0f + (34.0f - 90.0f) * t) * a;
            p->g = (20.0f + (28.0f - 20.0f) * t) * a;
            p->b = (30.0f + (30.0f - 30.0f) * t) * a;
            p->a = a;
        }
    int tick = (int)lroundf(9 * s);
    if (tick < 6) tick = 6;
    if (tick > W) tick = W;
    if (tick > H) tick = H;
    for (int i = 0; i < tick; i++) {   /* the corner pixel belongs to the horizontal arm only */
        over(&img[i], 225, 214, 200, 0.8f);
        over(&img[(size_t)(H - 1) * W + i], 225, 214, 200, 0.8f);
        over(&img[W - 1 - i], 225, 214, 200, 0.8f);
        over(&img[(size_t)(H - 1) * W + (W - 1 - i)], 225, 214, 200, 0.8f);
        if (i > 0 && i < H - 1) {
            over(&img[(size_t)i * W], 225, 214, 200, 0.8f);
            over(&img[(size_t)i * W + (W - 1)], 225, 214, 200, 0.8f);
            over(&img[(size_t)(H - 1 - i) * W], 225, 214, 200, 0.8f);
            over(&img[(size_t)(H - 1 - i) * W + (W - 1)], 225, 214, 200, 0.8f);
        }
    }
}

/* Drawn into `out` by the panel's thread; the render thread takes it when done. */
typedef struct { QuadList quads; int h, w, H; float y; } Panel;
static void build(Panel* out, uint32_t bw, uint32_t bh, int corner, int column, float scale, int box, const Seg* segs, int nseg)
{
    out->quads.n = 0; out->h = 0; out->w = 0;
    const float s = (bh / 720.0f < 0.75f ? 0.75f : bh / 720.0f) * scale;
    const int font_px = (int)lroundf(16 * s), gap = (int)lroundf(16 * s), lgap = (int)lroundf(5 * s);
    const int pad = (int)lroundf((box ? 14 : 12) * s), vpad = (int)lroundf((box ? 8 : 6) * s);
    const int row_h = (int)lroundf(24 * s), margin = (int)lroundf(14 * s);
    const int fps_px = (int)lroundf(font_px * 1.15f);
    const int H = column ? 2 * vpad + nseg * row_h : (int)lroundf(32 * s);

    HDC dc = CreateCompatibleDC(NULL);
    HFONT font_l = font_label(font_px);   /* labels and the grey extras */
    HFONT font_v = font_num(font_px);     /* values */
    HFONT font_f = font_num(fps_px);      /* the FPS value */
    HGDIOBJ old_font = SelectObject(dc, font_l);
    TEXTMETRICW tm_l, tm_v, tm_f;
    memset(&tm_l, 0, sizeof tm_l); memset(&tm_v, 0, sizeof tm_v); memset(&tm_f, 0, sizeof tm_f);
    GetTextMetricsW(dc, &tm_l);
    SelectObject(dc, font_v); GetTextMetricsW(dc, &tm_v);
    SelectObject(dc, font_f); GetTextMetricsW(dc, &tm_f);
    /* where each piece goes: a row of label/value pairs, or a column with the
     * names on the left and the numbers lined up on the right */
    int lx[10], vx[10], ex[10], ly[10], W = pad;
    int vws[10], ews[10], is_fps[10];
    for (int i = 0; i < nseg; i++) {
        is_fps[i] = !wcscmp(segs[i].label, L"FPS");
        SelectObject(dc, is_fps[i] ? font_f : font_v);
        vws[i] = text_w(dc, segs[i].value);
        ews[i] = 0;
        if (segs[i].extra[0]) { SelectObject(dc, font_l); ews[i] = lgap + text_w(dc, segs[i].extra); }
    }
    SelectObject(dc, font_l);
    if (column) {
        int lw = 0, vw = 0;
        for (int i = 0; i < nseg; i++) {
            SIZE sz;
            GetTextExtentPoint32W(dc, segs[i].label, (int)wcslen(segs[i].label), &sz); if (sz.cx > lw) lw = sz.cx;
            if (vws[i] + ews[i] > vw) vw = vws[i] + ews[i];
        }
        W = pad + lw + gap + vw + pad;
        for (int i = 0; i < nseg; i++) { lx[i] = pad; vx[i] = W - pad - vws[i] - ews[i]; ex[i] = vx[i] + vws[i] + lgap; ly[i] = vpad + i * row_h; }
    } else {
        for (int i = 0; i < nseg; i++) {
            SIZE sz;
            if (i) W += gap;
            if (segs[i].label[0]) { lx[i] = W; GetTextExtentPoint32W(dc, segs[i].label, (int)wcslen(segs[i].label), &sz); W += sz.cx + lgap; }
            else lx[i] = -1;
            vx[i] = W; W += vws[i]; ex[i] = W + lgap; W += ews[i];
            ly[i] = 0;
        }
        W += pad;
    }
    const int line_h = column ? row_h : H;

    /* four masks, each its own colour: names, numbers, the grey extras, the
     * FPS number */
    enum { P_LABEL, P_VALUE, P_EXTRA, P_FPS, NPASS };
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } };
    Px* img = (Px*)calloc((size_t)W * H, sizeof(Px));
    float* cover[NPASS];
    for (int pass = 0; pass < NPASS; pass++) cover[pass] = (float*)calloc((size_t)W * H, sizeof(float));
    for (int pass = 0; pass < NPASS; pass++) if (!cover[pass]) { free(img); img = NULL; break; }
    if (img && box) style_panel(img, W, H, s);   /* the panel first: gradient and corner ticks */
    for (int pass = 0; pass < NPASS && img; pass++) {
        void* bits = NULL;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (!bmp) continue;
        HGDIOBJ old_bmp = SelectObject(dc, bmp);
        memset(bits, 0, (size_t)W * H * 4);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        for (int i = 0; i < nseg; i++) {
            /* the label and extra sit on the value's baseline */
            const TEXTMETRICW* tv = is_fps[i] ? &tm_f : &tm_v;
            const int vtop = (line_h - tv->tmHeight) / 2, ltop = vtop + tv->tmAscent - tm_l.tmAscent;
            if (pass == P_LABEL && lx[i] >= 0) {
                SelectObject(dc, font_l); TextOutW(dc, lx[i], ly[i] + ltop, segs[i].label, (int)wcslen(segs[i].label));
            }
            if (pass == P_EXTRA && segs[i].extra[0]) {
                SelectObject(dc, font_l); TextOutW(dc, ex[i], ly[i] + ltop, segs[i].extra, (int)wcslen(segs[i].extra));
            }
            if (pass == (is_fps[i] ? P_FPS : P_VALUE)) {
                SelectObject(dc, is_fps[i] ? font_f : font_v);
                TextOutW(dc, vx[i], ly[i] + vtop, segs[i].value, (int)wcslen(segs[i].value));
            }
        }
        GdiFlush();
        const unsigned char* m = (const unsigned char*)bits;
        for (int i = 0; i < W * H; i++) cover[pass][i] = m[i * 4 + 1] / 255.0f;   /* grey text: any channel is the coverage */
        SelectObject(dc, old_bmp);
        DeleteObject(bmp);
    }
    if (img) {
        /* Without the box, a dark outline (the text grown by a pixel or two)
         * keeps the numbers readable over any scene. */
        if (!box) {
            const int rad = s > 1.4f ? 2 : 1;
            /* the strongest text around each pixel: across, then down */
            float* wide = (float*)calloc((size_t)W * H, sizeof(float));
            for (int y = 0; y < H && wide; y++)
                for (int x = 0; x < W; x++) {
                    const size_t j = (size_t)y * W + x;
                    float a = 0;
                    for (int pass = 0; pass < NPASS; pass++) a = fmaxf(a, cover[pass][j]);
                    if (a <= 0) continue;
                    for (int xx = x - rad < 0 ? 0 : x - rad; xx <= x + rad && xx < W; xx++)
                        if (wide[(size_t)y * W + xx] < a) wide[(size_t)y * W + xx] = a;
                }
            for (int y = 0; y < H && wide; y++)
                for (int x = 0; x < W; x++) {
                    float a = 0;
                    for (int yy = y - rad < 0 ? 0 : y - rad; yy <= y + rad && yy < H; yy++) a = fmaxf(a, wide[(size_t)yy * W + x]);
                    if (a > 0) over(&img[(size_t)y * W + x], 0, 0, 0, a * 0.85f);
                }
            free(wide);
        }
        const float col[NPASS][3] = { { 194, 184, 171 }, { 236, 229, 216 }, { 154, 145, 132 }, { 159, 211, 164 } };
        for (int pass = 0; pass < NPASS; pass++)
            for (int i = 0; i < W * H; i++)
                if (cover[pass][i] > 0) over(&img[i], col[pass][0], col[pass][1], col[pass][2], cover[pass][i]);
    }
    for (int pass = 0; pass < NPASS; pass++) free(cover[pass]);
    SelectObject(dc, old_font);
    DeleteObject(font_l); DeleteObject(font_v); DeleteObject(font_f);
    DeleteDC(dc);
    if (!img) return;

    const float ox = (corner & 1) ? (float)bw - margin - W : (float)margin;
    const float oy = (corner & 2) ? (float)bh - margin - H : (float)margin;
    emit_image(&out->quads, img, W, H, ox, oy);
    out->h = H + margin;
    out->w = W; out->H = H; out->y = oy;
    free(img);
}

/* Cached "FRAME TIME" header quads (rebuilt only when layout/scale/box changes). */
static void ensure_ft_label(float lx, float ly, float s, int box)
{
    static float c_lx = -1.0f, c_ly = -1.0f, c_s = -1.0f;
    static int c_box = -1;
    if (s_ft_label.n && c_lx == lx && c_ly == ly && c_s == s && c_box == box) return;
    s_ft_label.n = 0;
    c_lx = lx; c_ly = ly; c_s = s; c_box = box;

    const int font_px = (int)lroundf(12.0f * s);
    const int H = (int)lroundf(16.0f * s);
    if (font_px < 6 || H < 8) return;
    HDC dc = CreateCompatibleDC(NULL);
    HFONT font = font_label(font_px);
    HGDIOBJ old_font = SelectObject(dc, font);
    const wchar_t* lbl = L"FRAME TIME";
    const int len = (int)wcslen(lbl);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, lbl, len, &sz);
    const int pad = box ? 1 : 2;
    const int W = sz.cx + pad * 2;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } };
    void* bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bmp && bits) {
        HGDIOBJ old_bmp = SelectObject(dc, bmp);
        memset(bits, 0, (size_t)W * H * 4);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        TEXTMETRICW tm; memset(&tm, 0, sizeof tm);
        GetTextMetricsW(dc, &tm);
        TextOutW(dc, pad, (H - tm.tmHeight) / 2, lbl, len);
        GdiFlush();
        Px* img = (Px*)calloc((size_t)W * H, sizeof(Px));
        const unsigned char* m = (const unsigned char*)bits;
        if (img) {
            if (!box) {
                const int rad = s > 1.4f ? 2 : 1;
                for (int y = 0; y < H; y++)
                    for (int x = 0; x < W; x++) {
                        float a = 0;
                        for (int dy = -rad; dy <= rad; dy++)
                            for (int dx = -rad; dx <= rad; dx++) {
                                const int xx = x + dx, yy = y + dy;
                                if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                                const float c = m[((size_t)yy * W + xx) * 4 + 1] / 255.0f;
                                if (c > a) a = c;
                            }
                        if (a > 0) over(&img[(size_t)y * W + x], 0, 0, 0, a * 0.85f);
                    }
            }
            for (int i = 0; i < W * H; i++) {
                const float c = m[i * 4 + 1] / 255.0f;
                if (c > 0) over(&img[i], 194, 184, 171, c);
            }
            emit_image(&s_ft_label, img, W, H, floorf(lx), floorf(ly));
            free(img);
        }
        SelectObject(dc, old_bmp);
        DeleteObject(bmp);
    }
    SelectObject(dc, old_font);
    DeleteObject(font);
    DeleteDC(dc);
}

/* Lightweight frame-time line graph emitted directly as flat GPU quads
 * (~125 quads/frame, zero GDI / bitmap rasterization). Returns extra height
 * reserved above the bottom-right corner when corner == 3. */
static int emit_graph(QuadList* dst, uint32_t bw, uint32_t bh, int corner, int column, float scale, int box)
{
    const float s = (bh / 720.0f < 0.75f ? 0.75f : bh / 720.0f) * scale;
    const float margin = floorf(14.0f * s + 0.5f);
    const float gap_y = floorf(4.0f * s + 0.5f);
    const float label_h = floorf(16.0f * s + 0.5f);
    const float gh = floorf(56.0f * s + 0.5f);
    float gw = floorf(200.0f * s + 0.5f);
    if (s_panel.n && s_panel_w > 0) {
        if (column) {
            gw = (float)s_panel_w;
            if (gw < floorf(150.0f * s + 0.5f)) gw = floorf(150.0f * s + 0.5f);
        } else {
            gw = fminf((float)s_panel_w, floorf(220.0f * s + 0.5f));
            if (gw < floorf(160.0f * s + 0.5f)) gw = floorf(160.0f * s + 0.5f);
        }
    }
    const float gx = (corner & 1) ? (float)bw - margin - gw : margin;
    float gy;
    if (corner & 2)
        gy = s_panel.n ? (s_panel_y - gap_y - gh) : ((float)bh - margin - gh);
    else
        gy = s_panel.n ? (s_panel_y + (float)s_panel_H + gap_y) : margin;

    if (box) {
        put_quad(dst, gx, gy, gw, gh, 0xDC221C1Eu);
        const float tick = fmaxf(6.0f, floorf(9.0f * s + 0.5f));
        const uint32_t tc = 0xCCE1D6C8u;
        put_quad(dst, gx, gy, tick, 1.0f, tc);
        put_quad(dst, gx, gy + 1.0f, 1.0f, tick - 1.0f, tc);
        put_quad(dst, gx + gw - tick, gy, tick, 1.0f, tc);
        put_quad(dst, gx + gw - 1.0f, gy + 1.0f, 1.0f, tick - 1.0f, tc);
        put_quad(dst, gx, gy + gh - 1.0f, tick, 1.0f, tc);
        put_quad(dst, gx, gy + gh - tick, 1.0f, tick - 1.0f, tc);
        put_quad(dst, gx + gw - tick, gy + gh - 1.0f, tick, 1.0f, tc);
        put_quad(dst, gx + gw - 1.0f, gy + gh - tick, 1.0f, tick - 1.0f, tc);
    }

    const float pad = floorf(5.0f * s + 0.5f);
    ensure_ft_label(gx + pad, gy + floorf(3.0f * s + 0.5f), s, box);
    for (uint32_t i = 0; i < s_ft_label.n; i++) {
        const rsx_ui_quad* q = &s_ft_label.q[i];
        put_quad(dst, q->x, q->y, q->w, q->h, q->argb);
    }

    const float px = gx + pad, py = gy + label_h + floorf(3.0f * s + 0.5f);
    const float pw = gw - 2.0f * pad, ph = gh - label_h - floorf(3.0f * s + 0.5f) - pad;
    if (pw < 8.0f || ph < 6.0f) return (int)(gh + gap_y);

    /* MSI Afterburner-style 0..50 ms fixed scale: razor-flat when smooth,
     * crisp 1 px needle spikes on stutters. */
    float avg_ms = 16.67f;
    if (s_ft_count > 0) {
        const int take = s_ft_count < 30 ? s_ft_count : 30;
        float sum = 0.0f;
        for (int i = 0; i < take; i++) {
            const int idx = (s_ft_head - 1 - i + FT_N) % FT_N;
            sum += s_ft_ring[idx];
        }
        avg_ms = sum / (float)take;
    }
    const float max_ms = 50.0f;
    const float ref_ms = 16.67f;
    const float thick = s >= 2.5f ? 1.5f : 1.0f;

    /* Reference line (16.7 ms = 60 FPS) and subtle baseline */
    const float ref_y = floorf(py + ph - thick - (ref_ms / max_ms) * (ph - thick));
    put_quad(dst, px, ref_y, pw, 1.0f, 0x22FFFFFFu);
    put_quad(dst, px, floorf(py + ph - 1.0f), pw, 1.0f, 0x1AFFFFFFu);

    if (s_ft_count > 1) {
        const int cnt = s_ft_count;
        const int oldest = (s_ft_head - cnt + FT_N) % FT_N;
        float prev_y = 0.0f;
        for (int i = 0; i < cnt; i++) {
            const float ms = s_ft_ring[(oldest + i) % FT_N];
            float norm = ms / max_ms;
            if (norm < 0.0f) norm = 0.0f;
            if (norm > 1.0f) norm = 1.0f;
            const float y = floorf(py + ph - thick - norm * (ph - thick) + 0.5f);
            const float x0 = floorf(px + ((float)(FT_N - cnt + i) * pw) / (float)FT_N);
            const float x1 = floorf(px + ((float)(FT_N - cnt + i + 1) * pw) / (float)FT_N);
            const float seg_w = fmaxf(1.0f, x1 - x0);
            uint32_t col = 0xFF9FD3A4u;   /* mint green matching FPS */
            if (ms > 33.3f) col = 0xFFD6082Eu;
            else if (ms > 20.0f && ms > avg_ms * 1.6f) col = 0xFFE6B450u;
            if (i > 0 && fabsf(y - prev_y) > 0.5f) {
                const float y_top = fminf(y, prev_y);
                const float y_bot = fmaxf(y, prev_y) + thick;
                put_quad(dst, x0, y_top, thick, y_bot - y_top, col);
            }
            put_quad(dst, x0, y, seg_w, thick, col);
            prev_y = y;
        }
    }
    return s_panel.n ? (int)(gh + gap_y) : (int)(gh + margin);
}

/* ---- the shader loading note ---------------------------------------------
 * Bottom right, while the shaders saved by earlier sessions load: a spinning
 * ring, "Loading shaders" and the share done; then the ring closes, "Shaders
 * loaded", and the note fades out. Loading usually takes a fraction of a
 * second, so each phase is held long enough to be read. SHADER_PRELOAD_NOTE=0
 * hides it (read every frame: the launcher's switch acts at once);
 * SHADER_NOTE_TEXT="<loading>|<loaded>" (UTF-8) gives the launcher's
 * language. Redrawn every frame while it shows: it moves. */
extern int rsx_shader_preload_state(int* done, int* total, unsigned long long* finished_ms);

typedef struct { wchar_t text[96]; int font_px, h, w, kind; float* a; } TextMask;

/* GDI lettering as coverage, kept until the text, size or font changes.
 * kind: 0 Roboto regular, 1 Bahnschrift semibold, 2 the letters of a keycap. */
static void text_mask(TextMask* m, const wchar_t* t, int font_px, int h, int kind)
{
    if (m->a && m->font_px == font_px && m->h == h && m->kind == kind && !wcscmp(m->text, t)) return;
    free(m->a); m->a = NULL; m->w = 0;
    wcsncpy(m->text, t, 95); m->text[95] = 0;
    m->font_px = font_px; m->h = h; m->kind = kind;
    const int len = (int)wcslen(m->text);
    HDC dc = CreateCompatibleDC(NULL);
    HFONT font = kind == 2 ? CreateFontW(-font_px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI")
               : kind == 1 ? font_num(font_px) : kind == 3 ? font_menu(font_px) : font_label(font_px);
    HGDIOBJ old_font = SelectObject(dc, font);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, m->text, len, &sz);
    const int w = sz.cx + 2;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB } };
    void* bits = NULL;
    HBITMAP bmp = len ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (bmp) {
        HGDIOBJ old_bmp = SelectObject(dc, bmp);
        memset(bits, 0, (size_t)w * h * 4);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
        TextOutW(dc, 1, (h - tm.tmHeight) / 2, m->text, len);
        GdiFlush();
        if ((m->a = (float*)malloc((size_t)w * h * sizeof(float))) != NULL) {
            const unsigned char* px = (const unsigned char*)bits;
            for (int i = 0; i < w * h; i++) m->a[i] = px[i * 4 + 1] / 255.0f;
            m->w = w;
        }
        SelectObject(dc, old_bmp);
        DeleteObject(bmp);
    }
    SelectObject(dc, old_font);
    DeleteObject(font);
    DeleteDC(dc);
}

static void over(Px* p, float r, float g, float b, float a)
{
    p->r = r * a + p->r * (1 - a); p->g = g * a + p->g * (1 - a);
    p->b = b * a + p->b * (1 - a); p->a = a + p->a * (1 - a);
}
static void put_mask(Px* img, int W, int H, const TextMask* m, int x0, int y0, float r, float g, float b)
{
    if (!m->a) return;
    for (int y = 0; y0 + y < H && y < m->h; y++)
        for (int x = 0; x < m->w && x0 + x < W; x++) {
            const float t = m->a[(size_t)y * m->w + x];
            if (t > 0) over(&img[(size_t)(y0 + y) * W + x0 + x], r, g, b, t);
        }
}

/* A rounded box with soft edges, for the keycap. */
static void put_round(Px* img, int W, int H, float x0, float y0, float w, float h, float rad, float r, float g, float b)
{
    for (int y = (int)y0; y <= (int)(y0 + h) && y < H; y++)
        for (int x = (int)x0; x <= (int)(x0 + w) && x < W; x++) {
            const float qx = fabsf(x + 0.5f - x0 - w * 0.5f) - w * 0.5f + rad, qy = fabsf(y + 0.5f - y0 - h * 0.5f) - h * 0.5f + rad;
            const float ox = fmaxf(qx, 0.0f), oy = fmaxf(qy, 0.0f);
            const float dist = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0.0f) - rad;
            const float cov = fminf(1.0f, fmaxf(0.0f, 0.5f - dist));
            if (cov > 0) over(&img[(size_t)y * W + x], r, g, b, cov);
        }
}

/* A key of the keyboard after the label, and what it does. */
typedef struct { TextMask *cap, *tail; const wchar_t *key, *does; } PillKey;

static void note_texts(wchar_t* loading, wchar_t* loaded)
{
    wcscpy(loading, L"Loading shaders"); wcscpy(loaded, L"Shaders loaded");
    const char* e = getenv("SHADER_NOTE_TEXT");
    const char* bar = e ? strchr(e, '|') : NULL;
    if (!bar) return;
    wchar_t a[80], b[80];
    const int na = MultiByteToWideChar(CP_UTF8, 0, e, (int)(bar - e), a, 79);
    const int nb = MultiByteToWideChar(CP_UTF8, 0, bar + 1, (int)strlen(bar + 1), b, 79);
    if (na <= 0 || nb <= 0) return;
    a[na] = 0; b[nb] = 0;
    wcscpy(loading, a); wcscpy(loaded, b);
}

/* ---- the notices ---------------------------------------------------------
 * One card, bottom right, raised by `up` pixels: the navy box and gold frame of
 * the port's menus, a cell with the icon, a label, an optional value (with
 * a progress bar when pct >= 0) and an optional key. Returns its height. */
enum { ICON_SPIN, ICON_DONE, ICON_ON, ICON_OFF, ICON_CAMERA, ICON_FAIL, ICON_CLOCK };
static float sd_box(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    const float qx = fabsf(x - cx) - hw + r, qy = fabsf(y - cy) - hh + r;
    const float ox = fmaxf(qx, 0.0f), oy = fmaxf(qy, 0.0f);
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0.0f) - r;
}
static float sd_line(float x, float y, float ax, float ay, float bx, float by)
{
    const float ex = bx - ax, ey = by - ay, px = x - ax, py = y - ay;
    const float t = fminf(1.0f, fmaxf(0.0f, (px * ex + py * ey) / (ex * ex + ey * ey)));
    const float qx = px - ex * t, qy = py - ey * t;
    return sqrtf(qx * qx + qy * qy);
}
/* Distance (in units of the 24x24 icon grid, centre 0,0) to the icon's strokes. */
static float icon_dist(int icon, float x, float y)
{
    const float half = 0.95f;   /* half of the stroke */
    if (icon == ICON_CAMERA) {
        const float body = sd_box(x, y, 0, 1.2f, 8.6f, 6.2f, 2.2f), hump = sd_box(x, y, 0, -4.8f, 3.6f, 2.0f, 1.2f);
        const float lens = fabsf(sqrtf(x * x + (y - 1.4f) * (y - 1.4f)) - 3.1f);
        return fminf(fabsf(fminf(body, hump)), lens) - half;
    }
    if (icon == ICON_FAIL) return fminf(sd_line(x, y, -4.6f, -4.6f, 4.6f, 4.6f), sd_line(x, y, 4.6f, -4.6f, -4.6f, 4.6f)) - half * 1.15f;
    if (icon == ICON_CLOCK) return fminf(fabsf(sqrtf(x * x + y * y) - 7.6f), fminf(sd_line(x, y, 0, -4.4f, 0, 0), sd_line(x, y, 0, 0, 3.2f, 1.9f))) - half;
    if (icon == ICON_OFF) return fminf(fabsf(sqrtf(x * x + y * y) - 7.0f), sd_line(x, y, -4.95f, -4.95f, 4.95f, 4.95f)) - half;
    return fminf(sd_line(x, y, -5.8f, 0.4f, -1.9f, 4.3f), sd_line(x, y, -1.9f, 4.3f, 6.0f, -4.4f)) - half * 1.15f;
}
/* The finished picture of a card, kept while it does not change. */
typedef struct { QuadList q; wchar_t key[300]; uint32_t bw, bh; int up, H; } PillCache;
static int draw_pill(QuadList* l, PillCache* pc, uint32_t bw, uint32_t bh, int up, int icon, TextMask* ml, const wchar_t* label,
                     TextMask* mv, const wchar_t* value, int pct, const PillKey* pk, float alpha, ULONGLONG now)
{
    const float base_s = bh / 720.0f < 0.75f ? 0.75f : bh / 720.0f;
    const float s = icon < 0 ? base_s * 0.72f : base_s;
    const int a255 = (int)lroundf(alpha * 255), step = icon == ICON_SPIN ? (int)(now / 16 % 100000) : 0;
    wchar_t key[300];
    swprintf(key, 300, L"%d|%d|%d|%d|%ls|%ls|%ls|%ls", icon, a255, step, pct, label, value ? value : L"", pk ? pk->key : L"", pk ? pk->does : L"");
    if (pc->bw != bw || pc->bh != bh || pc->up != up || wcscmp(pc->key, key)) {
        const int font_px = (int)lroundf(17 * s), H = (int)lroundf(42 * s), pad = 0;
        const int d = icon < 0 ? 0 : H, end_pad = (int)lroundf(16 * s);
        const int gap = icon < 0 ? end_pad : (int)lroundf(12 * s), space = (int)lroundf(9 * s);
        const int margin = (int)lroundf(18 * s);
        const float edge = fmaxf(1.0f, s);
        text_mask(ml, label, font_px, H, 3);
        if (value) text_mask(mv, value, font_px, H, 3);
        const int lx = pad + d + gap, vx = lx + ml->w + space;
        const int kh = (int)lroundf(22 * s), kx = lx + ml->w + (int)lroundf(12 * s);
        int kw = 0, tx = 0, end = value ? vx + mv->w : lx + ml->w;
        if (pk) {
            text_mask(pk->cap, pk->key, (int)lroundf(13 * s), kh, 2);
            text_mask(pk->tail, pk->does, font_px, H, 3);
            kw = pk->cap->w + (int)lroundf(12 * s);
            if (kw < kh + (int)lroundf(2 * s)) kw = kh + (int)lroundf(2 * s);
            tx = kx + kw + (int)lroundf(7 * s);
            end = tx + pk->tail->w;
        }
        const int W = end + end_pad;
        pc->q.n = 0; pc->bw = bw; pc->bh = bh; pc->up = up; pc->H = H; wcscpy(pc->key, key);
        Px* img = (Px*)calloc((size_t)W * H, sizeof(Px));
        if (!img) { pc->key[0] = 0; return H; }
        float cr = 143, cg = 209, cb = 138;   /* green: done, on, the picture saved */
        if (icon == ICON_FAIL) { cr = 255; cg = 107; cb = 107; }
        if (icon == ICON_SPIN || icon == ICON_CLOCK) { cr = 255; cg = 216; cb = 106; }
        if (icon == ICON_OFF) { cr = 159; cg = 168; cb = 192; }
        /* the box: the menus' navy, going down, in a gold frame; the icon's cell on the left */
        const float cx = d * 0.5f, cy = H * 0.5f, unit = H / 42.0f * 1.12f;
        const int fr = edge < 1.5f ? 1 : (int)lroundf(1.4f * s);
        for (int y = 0; y < H; y++) {
            const float t = H > 1 ? (float)y / (H - 1) : 0.0f, k = t < 0.45f ? t / 0.45f : (t - 0.45f) / 0.55f;
            const float fr_r = t < 0.45f ? 246 + (201 - 246) * k : 201 + (110 - 201) * k;
            const float fr_g = t < 0.45f ? 231 + (161 - 231) * k : 161 + (80 - 161) * k;
            const float fr_b = t < 0.45f ? 168 + (62 - 168) * k : 62 + (20 - 62) * k;
            for (int x = 0; x < W; x++) {
                Px* p = &img[(size_t)y * W + x];
                if (x < fr || y < fr || x >= W - fr || y >= H - fr) { over(p, fr_r, fr_g, fr_b, 1.0f); continue; }
                if (d > 0 && x < d) over(p, 23 - 10 * t, 32 - 12 * t, 61 - 21 * t, 0.96f);
                else over(p, 16 - 9 * t, 23 - 13 * t, 45 - 25 * t, 0.95f);
                if (d > 0 && x >= d - fr && x < d) over(p, 110, 80, 20, 1.0f);
            }
        }
        if (d > 0) for (int y = 0; y < H; y++)   /* the tile and the icon */
            for (int x = 0; x < pad + d + 1 && x < W; x++) {
                Px* p = &img[(size_t)y * W + x];
                const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
                if (icon != ICON_SPIN) {
                    const float cov = fminf(1.0f, fmaxf(0.0f, 0.5f - icon_dist(icon, dx / unit, dy / unit) * unit));
                    if (cov > 0) over(p, cr, cg, cb, cov);
                    continue;
                }
                /* loading: a faint ring and an arc running round it */
                const float ring = fminf(1.0f, fmaxf(0.0f, 0.5f - (fabsf(sqrtf(dx * dx + dy * dy) - 7.2f * unit) - 1.15f * unit)));
                if (ring <= 0) continue;
                over(p, 255, 255, 255, ring * 0.14f);
                float delta = fmodf((float)fmod((double)now * 0.0069, 6.283185307) - atan2f(dy, dx), 6.283185307f);
                if (delta < 0) delta += 6.283185307f;
                if (delta < 4.2f) over(p, cr, cg, cb, ring * (1.0f - delta / 4.2f));
            }
        if (value && pct >= 0) {   /* the progress bar, under the words */
            const int bar_h = (int)lroundf(3 * s), y0 = H - fr - bar_h, x0 = fr, w = W - 2 * fr, fill = w * (pct > 100 ? 100 : pct) / 100;
            for (int y = y0; y < y0 + bar_h; y++)
                for (int x = x0; x < x0 + fill; x++) over(&img[(size_t)y * W + x], 227, 184, 78, 1.0f);
        }
        const int lift = value && pct >= 0 ? -(int)lroundf(1 * s) : 0;
        put_mask(img, W, H, ml, lx, lift, 230, 236, 248);
        if (value) put_mask(img, W, H, mv, vx, lift, 255, 216, 106);
        if (pk) {   /* the same key as in the ghost's box */
            const int ky = (H - kh) / 2;
            put_round(img, W, H, (float)kx, (float)ky, (float)kw, (float)kh, 4.0f * s, 88, 98, 112);
            put_round(img, W, H, kx + 1.2f * s, ky + 1.2f * s, kw - 2.4f * s, kh - 3.8f * s, 3.0f * s, 234, 238, 243);
            put_mask(img, W, H, pk->cap, kx + (kw - pk->cap->w) / 2, ky - (int)lroundf(1.0f * s), 28, 34, 42);
            put_mask(img, W, H, pk->tail, tx, 0, 159, 168, 192);
        }
        if (alpha < 1.0f)
            for (int i = 0; i < W * H; i++) { img[i].r *= alpha; img[i].g *= alpha; img[i].b *= alpha; img[i].a *= alpha; }
        emit_image(&pc->q, img, W, H, (float)bw - margin - W, (float)bh - margin - H - up);
        free(img);
    }
    for (uint32_t i = 0; i < pc->q.n; i++) { const rsx_ui_quad* q = &pc->q.q[i]; put_quad(l, q->x, q->y, q->w, q->h, q->argb); }
    return pc->H + (int)lroundf(8 * s);
}

/* The shader loading note. Returns the height it takes (0 when hidden). */
static int shader_note(uint32_t bw, uint32_t bh, int up, ULONGLONG now)
{
    enum { MIN_LOADING = 1500, LOADED_HOLD = 1600, FADE = 700, FADE_IN = 200 };
    static ULONGLONG t0;
    static int over_for_good;
    static TextMask m_label, m_pct;
    static PillCache cache;
    int done = 0, total = 0;
    unsigned long long fin = 0;
    const int st = rsx_shader_preload_state(&done, &total, &fin);
    if (over_for_good || !st || !total) return 0;
    const char* e = getenv("SHADER_PRELOAD_NOTE");
    if (e && e[0] == '0') return 0;
    if (!t0) t0 = now;
    float alpha = fminf(1.0f, (float)(now - t0) / FADE_IN);
    int loaded = 0;
    if (st == 2) {
        const ULONGLONG end = fin > t0 + MIN_LOADING ? fin : t0 + MIN_LOADING;
        if (now >= end) {
            const ULONGLONG since = now - end;
            if (since >= LOADED_HOLD + FADE) { over_for_good = 1; return 0; }
            loaded = 1;
            if (since > LOADED_HOLD) alpha = fminf(alpha, 1.0f - (float)(since - LOADED_HOLD) / FADE);
        }
    }
    /* The count climbs over the time the loading phase is held, never ahead of
     * the real progress: done in 0.1 s, it would otherwise sit on 100%. */
    int pct = st == 2 ? 100 : (int)((long long)done * 100 / total);
    { const int shown = (int)((now - t0) * 100 / MIN_LOADING); if (shown < pct) pct = shown; }
    wchar_t loading_t[80], loaded_t[80], pct_t[16];
    note_texts(loading_t, loaded_t);
    swprintf(pct_t, 16, L"%d%%", pct);
    return draw_pill(&s_note, &cache, bw, bh, up, loaded ? ICON_DONE : ICON_SPIN, &m_label, loaded ? loaded_t : loading_t,
                     &m_pct, loaded ? NULL : pct_t, loaded ? -1 : pct, NULL, alpha, now);
}

/* A short notice (perf_overlay_toast): above the shader note when both show.
 * "text \x01 key \x02 what it does" (no spaces around the marks) draws the key as a keycap. */
static SRWLOCK s_toast_lock = SRWLOCK_INIT;
static wchar_t s_toast_text[96];
static int s_toast_on;
static ULONGLONG s_toast_t0;
void perf_overlay_toast(const wchar_t* text, int on)
{
    AcquireSRWLockExclusive(&s_toast_lock);
    wcsncpy(s_toast_text, text ? text : L"", 95); s_toast_text[95] = 0;
    s_toast_on = on; s_toast_t0 = GetTickCount64();
    ReleaseSRWLockExclusive(&s_toast_lock);
}
static void toast_note(uint32_t bw, uint32_t bh, int up, ULONGLONG now)
{
    enum { FADE_IN = 150, HOLD = 1800, FADE = 500 };
    static TextMask m_label, m_cap, m_tail;
    static PillCache cache;
    wchar_t text[96]; int on; ULONGLONG t0;
    AcquireSRWLockShared(&s_toast_lock);
    wcscpy(text, s_toast_text); on = s_toast_on; t0 = s_toast_t0;
    ReleaseSRWLockShared(&s_toast_lock);
    if (!t0 || !text[0] || now - t0 >= FADE_IN + HOLD + FADE) return;
    const ULONGLONG t = now - t0;
    float alpha = fminf(1.0f, (float)t / FADE_IN);
    if (t > FADE_IN + HOLD) alpha = 1.0f - (float)(t - FADE_IN - HOLD) / FADE;
    PillKey pk = { &m_cap, &m_tail, NULL, NULL };
    wchar_t *key = wcschr(text, 1), *does = key ? wcschr(key, 2) : NULL;
    if (does) { *key = 0; *does = 0; pk.key = key + 1; pk.does = does + 1; }
    draw_pill(&s_note, &cache, bw, bh, up, on == 2 ? ICON_CAMERA : on == 3 ? ICON_CLOCK : on < 0 ? ICON_FAIL : on ? ICON_ON : ICON_OFF, &m_label, text, NULL, NULL, -1, does ? &pk : NULL, alpha, now);
}

static SRWLOCK s_skip_lock = SRWLOCK_INIT;
static wchar_t s_skip_text[96];
static int s_skip_vis;
static ULONGLONG s_skip_t0;
void perf_overlay_skip_hint(const wchar_t* text, int visible)
{
    const int vis = visible ? 1 : 0;
    AcquireSRWLockExclusive(&s_skip_lock);
    if (vis) {
        const wchar_t* src = text ? text : L"";
        if (!s_skip_vis || wcscmp(s_skip_text, src) != 0) {
            wcsncpy(s_skip_text, src, 95); s_skip_text[95] = 0;
            if (!s_skip_vis) s_skip_t0 = GetTickCount64();
            s_skip_vis = 1;
        }
    } else if (s_skip_vis) {
        s_skip_vis = 0;
        s_skip_t0 = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&s_skip_lock);
}
static int skip_hint_note(uint32_t bw, uint32_t bh, int up, ULONGLONG now)
{
    enum { FADE = 120 };
    static TextMask m_label, m_cap, m_tail;
    static PillCache cache;
    wchar_t text[96]; int vis; ULONGLONG t0;
    AcquireSRWLockShared(&s_skip_lock);
    wcscpy(text, s_skip_text); vis = s_skip_vis; t0 = s_skip_t0;
    ReleaseSRWLockShared(&s_skip_lock);
    if (!t0 || !text[0]) return 0;
    const ULONGLONG dt = now >= t0 ? now - t0 : 0;
    float alpha = 1.0f;
    if (vis) {
        alpha = fminf(1.0f, (float)dt / FADE);
    } else {
        if (dt >= FADE) return 0;
        alpha = 1.0f - (float)dt / FADE;
    }
    PillKey pk = { &m_cap, &m_tail, NULL, NULL };
    wchar_t *key = wcschr(text, 1), *does = key ? wcschr(key, 2) : NULL;
    if (does) { *key = 0; *does = 0; pk.key = key + 1; pk.does = does + 1; }
    return draw_pill(&s_note, &cache, bw, bh, up, -1, &m_label, text, NULL, NULL, -1, does ? &pk : NULL, alpha, now);
}

static const rsx_ui_quad* note_quads(uint32_t bw, uint32_t bh, int base, uint32_t* count)
{
    const ULONGLONG now = GetTickCount64();
    s_note.n = 0;
    int up = base + shader_note(bw, bh, base, now);
    up += skip_hint_note(bw, bh, up, now);
    toast_note(bw, bh, up, now);
    *count = s_note.n;
    return s_note.n ? s_note.q : NULL;
}

/* The panel's thread. The job is the render thread's until `state` says 1
 * (asked) and again from 2 (drawn); in between it is this thread's. */
static struct {
    volatile LONG state;   /* 0 idle, 1 asked, 2 drawn */
    HANDLE wake;
    unsigned items; int corner, column, box; float scale; uint32_t w, h;
    double fps, ms, total_fps; int fsr, total_valid;
    Panel panel;
} s_job;
static void panel_draw(void)
{
    const unsigned items = s_job.items;
    static int cpu = -1;
    const int c = cpu_pct();
    if (c >= 0) cpu = c;
    Seg segs[10]; int n = 0;
    memset(segs, 0, sizeof segs);
    /* Left: real renders. Right: measured real+generated Presents. Frame
     * time remains the real render interval, never the generated one. */
    if (items & OV_FPS) { wcscpy(segs[n].label, L"FPS");
                          if (s_job.fsr == 1 && s_job.total_valid) swprintf(segs[n].value, 24, L"%.0f / %.0f", s_job.fps, s_job.total_fps);
                          else if (s_job.fsr) swprintf(segs[n].value, 24, L"%.0f / --", s_job.fps);
                          else swprintf(segs[n].value, 24, L"%.0f", s_job.fps);
                          swprintf(segs[n].extra, 24, L"%.1f ms", s_job.ms); n++; }
    if (items & OV_CPU) { wcscpy(segs[n].label, L"CPU"); if (cpu >= 0) swprintf(segs[n].value, 24, L"%d%%", cpu); else wcscpy(segs[n].value, L"-"); n++; }
    if (items & OV_GPU) { const LONG g = s_gpu_pct; wcscpy(segs[n].label, L"GPU");
                          if (g >= 0) swprintf(segs[n].value, 24, L"%ld%%", g); else wcscpy(segs[n].value, L"-"); n++; }
    if (items & OV_RAM) { PROCESS_MEMORY_COUNTERS pmc; wcscpy(segs[n].label, L"RAM");
                          if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc))
                              swprintf(segs[n].value, 24, L"%.0f MB", pmc.WorkingSetSize / 1048576.0);
                          else wcscpy(segs[n].value, L"-");
                          n++; }
    if (items & OV_VRAM) { wcscpy(segs[n].label, L"VRAM"); swprintf(segs[n].value, 24, L"%.0f MB", vram_used() / 1048576.0); n++; }
    if (items & OV_PPU) { const LONG v = s_ppu_pct; wcscpy(segs[n].label, L"PPU");
                          if (v >= 0) swprintf(segs[n].value, 24, L"%ld%%", v); else wcscpy(segs[n].value, L"-"); n++; }
    if (items & OV_SPU) { const LONG v = s_spu_pct; wcscpy(segs[n].label, L"SPU");
                          if (v >= 0) swprintf(segs[n].value, 24, L"%ld%%", v); else wcscpy(segs[n].value, L"-"); n++; }
    if (items & OV_RSX) { const LONG v = s_rsx_pct; wcscpy(segs[n].label, L"RSX");
                          if (v >= 0) swprintf(segs[n].value, 24, L"%ld%%", v); else wcscpy(segs[n].value, L"-"); n++; }
    if (n) build(&s_job.panel, s_job.w, s_job.h, s_job.corner, s_job.column, s_job.scale, s_job.box, segs, n);
    else { s_job.panel.quads.n = 0; s_job.panel.h = 0; s_job.panel.w = 0; }   /* "ms" alone shows nothing */
}
static void panel_take(void)   /* render thread; the old panel's list goes back for the next one */
{
    const QuadList old = s_panel;
    s_panel = s_job.panel.quads; s_job.panel.quads = old;
    s_panel_h = s_job.panel.h; s_panel_w = s_job.panel.w; s_panel_H = s_job.panel.H; s_panel_y = s_job.panel.y;
}
static DWORD WINAPI panel_thread(LPVOID unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(s_job.wake, INFINITE);
        if (InterlockedCompareExchange(&s_job.state, 1, 1) != 1) continue;
        panel_draw();
        InterlockedExchange(&s_job.state, 2);
    }
}

const rsx_ui_quad* perf_overlay_quads(uint32_t w, uint32_t h, uint32_t* count)
{
    static unsigned last_items;
    static int last_corner = -1, last_column = -1, last_box = -1;
    static float last_scale;
    static uint32_t last_w, last_h;
    static ULONGLONG last_build;
    static HANDLE gpu;
    *count = 0;
    const unsigned items = overlay_items();
    const int corner = overlay_corner(), column = overlay_column(), box = overlay_box();
    const float scale = overlay_scale();
    if (!items || !s_qpf.QuadPart) { last_items = 0; s_panel.n = 0; s_panel_h = 0; }
    else {
        if ((items & OV_GPU) && !gpu) gpu = CreateThread(NULL, 0, gpu_thread, NULL, 0, NULL);
        static HANDLE threads;
        if ((items & (OV_PPU | OV_SPU | OV_RSX)) && !threads) threads = CreateThread(NULL, 0, threads_thread, NULL, 0, NULL);
        const ULONGLONG now = GetTickCount64();
        const LONG job = InterlockedCompareExchange(&s_job.state, 0, 2);
        if (job == 2 && last_items) panel_take();
        if (job != 1 && (items != last_items || corner != last_corner || column != last_column || box != last_box || scale != last_scale
            || w != last_w || h != last_h || now - last_build >= 500)) {
            LARGE_INTEGER t; QueryPerformanceCounter(&t);
            const double secs = (double)(t.QuadPart - s_win_start.QuadPart) / (double)s_qpf.QuadPart;
            static double fps, ms, total_fps;
            static int total_valid;
            unsigned presents = 0;
            const int fsr = rsx_fsr31_present_count(&presents);
            if (s_win_frames && secs > 0.2) {
                fps = s_win_frames / secs; ms = secs * 1000.0 / s_win_frames;
                const unsigned delta = presents - s_present_start;
                // Discard a discontinuity (e.g. a DXGI counter reset). The
                // next window starts from the new baseline; never fake 2x.
                total_valid = fsr == 1 && s_present_valid && delta <= s_win_frames * 4ull + 8;
                if (total_valid) total_fps = delta / secs;
                s_present_start = presents; s_present_valid = fsr == 1;
                s_win_frames = 0; s_win_start = t;
            }
            s_job.items = items; s_job.corner = corner; s_job.column = column; s_job.box = box; s_job.scale = scale; s_job.w = w; s_job.h = h;
            s_job.fps = fps; s_job.ms = ms; s_job.total_fps = total_fps; s_job.fsr = fsr; s_job.total_valid = total_valid;
            static HANDLE panel;
            if (items != last_items || corner != last_corner || column != last_column || box != last_box || scale != last_scale || w != last_w || h != last_h) {
                panel_draw(); panel_take();   /* just turned on or moved: at once, once */
            } else {
                if (!panel) {
                    s_job.wake = CreateEventA(NULL, FALSE, FALSE, NULL);
                    panel = s_job.wake ? CreateThread(NULL, 0, panel_thread, NULL, 0, NULL) : NULL;
                }
                if (panel) { InterlockedExchange(&s_job.state, 1); SetEvent(s_job.wake); }
                else { panel_draw(); panel_take(); }
            }
            last_items = items; last_corner = corner; last_column = column; last_box = box; last_scale = scale;
            last_w = w; last_h = h; last_build = now;
        }
    }
    const int show_graph = (items & OV_GRAPH) && s_qpf.QuadPart;
    if (!show_graph) {
        /* the notes sit bottom right: above the panel when it is there too */
        uint32_t nn = 0;
        const rsx_ui_quad* nq = note_quads(w, h, s_panel.n && corner == 3 ? s_panel_h : 0, &nn);
        if (!s_panel.n) { *count = nn; return nq; }
        if (!nn) { *count = s_panel.n; return s_panel.q; }
        /* both: the panel, then the note */
        s_both.n = 0;
        for (uint32_t i = 0; i < s_panel.n; i++) { const rsx_ui_quad* q = &s_panel.q[i]; put_quad(&s_both, q->x, q->y, q->w, q->h, q->argb); }
        for (uint32_t i = 0; i < nn; i++) { const rsx_ui_quad* q = &nq[i]; put_quad(&s_both, q->x, q->y, q->w, q->h, q->argb); }
        *count = s_both.n;
        return s_both.q;
    }
    /* Panel + live frame-time graph + optional notes */
    s_both.n = 0;
    for (uint32_t i = 0; i < s_panel.n; i++) { const rsx_ui_quad* q = &s_panel.q[i]; put_quad(&s_both, q->x, q->y, q->w, q->h, q->argb); }
    const int graph_h = emit_graph(&s_both, w, h, corner, column, scale, box);
    uint32_t nn = 0;
    const int note_base = (corner == 3) ? ((s_panel.n ? s_panel_h : 0) + graph_h) : 0;
    const rsx_ui_quad* nq = note_quads(w, h, note_base, &nn);
    for (uint32_t i = 0; i < nn; i++) { const rsx_ui_quad* q = &nq[i]; put_quad(&s_both, q->x, q->y, q->w, q->h, q->argb); }
    *count = s_both.n;
    return s_both.q;
}
