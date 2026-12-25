/*
 * ps3recomp - Native Direct3D 11 RSX Backend (Experimental)
 *
 * Standalone, zero-D3D12-dependency RSX renderer targeting Direct3D 11
 * (Feature Levels 10_0 through 11_1). Designed for maximum compatibility
 * and low CPU/GPU overhead on both legacy integrated GPUs (e.g. Intel HD 4600
 * Haswell) and modern discrete GPUs.
 *
 * Reuses all shared RSX modules:
 *   - rsx_vp_decompiler.c / rsx_fp_decompiler.c (HLSL vs_5_0 / ps_5_0)
 *   - rsx_vertex_fetch.c (guest big-endian vertex decoding)
 *   - rsx_texture_layout.c (swizzle, mip chains, cubemaps, component remap)
 *   - rsx_texture_pack.c (PNG/DDS texture mods)
 *   - rsx_primitives.h (topology & expansion classification)
 */

#ifdef _WIN32

#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dxgi1_5.h>
#include <d3dcompiler.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "winmm.lib")

#include "rsx_d3d11_backend.h"
#include "rsx_packed16_filter.h"
#include "rsx_commands.h"
#include "rsx_primitives.h"
#include "rsx_vp_decompiler.h"
#include "rsx_fp_decompiler.h"
#include "rsx_vertex_fetch.h"
#include "rsx_texture_layout.h"
#include "rsx_texture_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* ---------------------------------------------------------------------------
 * External runtime symbols (shared with rsx_d3d12_backend.c & cellGcmSys.c)
 * -----------------------------------------------------------------------*/
extern uint8_t* vm_base;
extern u32      cellGcmResolveOffset(u32 offset);
extern u32      cellGcmResolveLocated(int local, u32 offset);
extern u32      cellGcmResolveIO(u32 offset);
extern int      cellGcmOffsetIsDisplay(u32 offset);
extern unsigned cellGcm_flip_request_count(void);
extern volatile u32 g_gcm_drain_epoch;

extern char          g_rsx_title_base[128];
extern volatile LONG g_rsx_watch_frames;
extern volatile LONG g_rsx_watch_draws;
extern void (*g_rsx_menu_hook)(void);
extern void (*g_rsx_key_hook)(unsigned vk);
extern const rsx_ui_sprite* (*g_rsx_trophy_hook)(uint32_t, uint32_t, const uint32_t**, uint32_t*, uint32_t*, uint64_t*);
extern const rsx_ui_sprite* (*g_rsx_loading_hook)(uint32_t, uint32_t, const uint32_t**, uint32_t*, uint32_t*, uint64_t*);
extern const rsx_ui_sprite* (*g_rsx_modal_hook)(uint32_t, uint32_t, const uint32_t**, uint32_t*, uint32_t*, uint64_t*);
extern const rsx_ui_quad*   (*g_rsx_srt_hook)(uint32_t, uint32_t, uint32_t*);
extern const rsx_ui_sprite* (*g_rsx_srt_sprites_hook)(uint32_t*, const uint32_t**, uint32_t*, uint32_t*, uint64_t*);

/* ---------------------------------------------------------------------------
 * Constants & Limits
 * -----------------------------------------------------------------------*/
#define DX11_MAX_DRAWS         24576u  /* as in D3D12 */
#define DX11_MAX_VERTICES      262144u
#define DX11_FP_TEX_UNITS      16u
#define DX11_VP_TEX_UNITS      4u
#define DX11_VB_BYTES          (192u * 1024u * 1024u) /* dynamic vertex arena per frame: room 36 needs more than 48 MB, and what does not fit is lost */
#define DX11_VP_VERTEX_STRIDE  (16u * 16u)           /* 16 x float4 = 256 bytes */
#define DX11_VP_CB_FLOATS      ((RSX_MAX_VERTEX_CONSTANTS + 2u) * 4u)
#define DX11_VP_CB_BYTES       (DX11_VP_CB_FLOATS * sizeof(float))
#define DX11_FP_ARENA_BYTES    (8u * 1024u * 1024u)
#define DX11_MAX_FP_SNAPS      512u
#define DX11_MAX_VS_CACHE      512u
#define DX11_MAX_PS_CACHE      1024u
#define DX11_MAX_TEX_CACHE     1024u
#define DX11_MAX_OFF_RTS       64u
#define DX11_MAX_OFF_DS        16u
#define DX11_MAX_RS_CACHE      32u
#define DX11_MAX_DS_CACHE      64u
#define DX11_MAX_BS_CACHE      128u
#define DX11_MAX_SAMP_CACHE    64u
#define DX11_MAX_VCB_POOL      4096u
#define DX11_MAX_UI_QUADS      262144u   /* as the D3D12 backend: one page of menu text is over 4096 */

/* ---------------------------------------------------------------------------
 * Data Structures
 * -----------------------------------------------------------------------*/
typedef struct DX11TexBind {
    int set;
    u32 ea;        /* resolved guest EA */
    u32 raw;       /* raw RSX offset (for RTT matching) */
    u32 w, h;
    u32 fmt;       /* full NV4097 format byte (including LN/UN) */
    u32 ctrl1;     /* component remap crossbar */
    u32 addr;      /* wrap S/T/R */
    u32 filter;    /* min/mag filter */
    u32 mips;
    u32 pitch;
    int cube;
} DX11TexBind;

typedef struct DX11DrawRecord {
    u8  is_clear;
    u8  is_copy;
    u8  blend;
    u8  cmask;
    u8  fp_exp32;
    u8  topology;      /* rsx_topology */
    u16 vp_x, vp_y, vp_w, vp_h;

    u32 vb_byte_offset;
    u32 vertex_count;
    u32 vcb_idx;       /* index into s_vcb_pool */
    int vs_idx;        /* index into s_vs_cache */

    u32 fp_addr;
    u32 fp_snap;       /* 1-based offset into s_fp_arena */
    u32 fp_bytes;

    u32 cull_key;
    u32 depth_key;
    u32 blend_key;
    u32 alpha_ctl;     /* bit16=enable, [15:8]=func, [7:0]=ref */

    u32 rt_off;        /* 0 = display/scene RT, else offscreen raw offset */
    u32 rt_mrt[3];
    u32 rt_w, rt_h;
    u32 rt_fmt;
    u32 zeta_off;

    /* Clear parameters */
    float cc[4];
    u32   clr_flags;
    float clr_depth;
    u8    clr_stencil;

    /* Blit/copy parameters */
    u32 copy_src;
    u32 copy_sx, copy_sy, copy_dx, copy_dy, copy_w, copy_h;

    /* Bound textures */
    DX11TexBind tex[DX11_FP_TEX_UNITS];
    u32         vtex_mask;
    u8          vtex[DX11_VP_TEX_UNITS];   /* 1-based index into s_d11_vtex_snaps */
} DX11DrawRecord;

typedef struct DX11FPSnap {
    u32 addr;
    u32 ea;
    u32 snap;
    u32 len;
    u32 epoch;
} DX11FPSnap;

typedef struct DX11VSEntry {
    u64                 hash;
    u32                 vtex_mask;
    int                 uses_c03;
    int                 uses_vid;   /* input signature has SV_VertexID: never merged (see dx11_merge_pair) */
    ID3D11VertexShader* vs;
} DX11VSEntry;

typedef struct DX11PSEntry {
    u64                hash;
    u32                cube_mask;
    u32                alpha_func; /* 0 = no alpha test, else 0x200..0x207 */
    u8                 exp32;
    u8                 mrt_count;
    u32                const_count;
    ID3D11PixelShader* ps;
    u64                disk_hash;
    char*              body;       /* program text without the preamble; made on the first specialisation */
    u32                units;      /* texture units the text samples */
} DX11PSEntry;

typedef struct DX11TexEntry {
    u32                       ea;
    u32                       raw;
    u32                       w, h;
    u32                       fmt;
    u32                       mips;
    u32                       pitch;
    int                       cube;
    u64                       content_hash;
    u64                       last_used_frame;
    u32                       texpack_gen;
    int                       replaced;
    ID3D11Texture2D*          tex;
    ID3D11ShaderResourceView* srv;
} DX11TexEntry;

typedef struct DX11OffRT {
    u32                       off;
    u32                       w, h;        /* guest size */
    u32                       pw, ph;      /* real size: guest size x sc */
    float                     sc;
    DXGI_FORMAT               dxgi;
    ID3D11Texture2D*          tex;
    ID3D11RenderTargetView*   rtv;
    ID3D11ShaderResourceView* srv;
    u64                       last_used;   /* LRU clock: most recent bind/lookup */
    ID3D11Texture2D*          fb_tex;      /* snapshot sampled while this surface is also the bound target */
    ID3D11ShaderResourceView* fb_srv;
    ID3D11Texture2D*          pair_tex;    /* the byte pairs decoded to R16G16_UNORM (dx11_pair_decode) */
    ID3D11RenderTargetView*   pair_rtv;
    ID3D11ShaderResourceView* pair_srv;
    int                       pair_ok;     /* pair_tex holds the current contents */
    u64                       written;     /* s_d11_write_clock of the last draw/clear/copy into it */
} DX11OffRT;

typedef struct DX11OffDS {
    u32                       off;
    u32                       w, h;
    ID3D11Texture2D*          tex;
    ID3D11DepthStencilView*   dsv;
    ID3D11ShaderResourceView* srv;
    u32                       pw, ph;
    ID3D11Texture2D*          bytes_tex;   /* depth as the A8R8G8B8 bytes the guest reads (dx11_depth_bytes) */
    ID3D11RenderTargetView*   bytes_rtv;
    ID3D11ShaderResourceView* bytes_srv;
    int                       bytes_ok;
    u64                       written;
    u64                       last_used;
} DX11OffDS;

typedef struct DX11RSEntry { u32 key; ID3D11RasterizerState* state; } DX11RSEntry;
typedef struct DX11DSEntry { u32 key; ID3D11DepthStencilState* state; } DX11DSEntry;
typedef struct DX11BSEntry { u64 key; ID3D11BlendState* state; } DX11BSEntry;
typedef struct DX11SampEntry { u32 key; ID3D11SamplerState* state; } DX11SampEntry;

typedef struct DX11OverlayTex {
    u64                       gen;
    u32                       w, h;
    ID3D11Texture2D*          tex;
    ID3D11ShaderResourceView* srv;
} DX11OverlayTex;

typedef struct DX11UIVert {
    float x, y;
    float u, v;
    float r, g, b, a;
} DX11UIVert;

typedef struct DX11PresentCB {
    float brightness;
    float contrast;
    float saturation;
    float sharpness;
    float inv_w;
    float inv_h;
    float pad0;
    float pad1;
} DX11PresentCB;

typedef struct DX11TexMetaCB {
    u32   remap[16][4];
    float uv_scale[16][4];
} DX11TexMetaCB;

/* ---------------------------------------------------------------------------
 * Global Backend State
 * -----------------------------------------------------------------------*/
typedef struct DX11State {
    int       initialized;
    HWND      hwnd;
    int       window_closed;
    u32       guest_w, guest_h;     /* guest resolution (1280x720) */
    u32       scene_w, scene_h;     /* internal scaled RT resolution */
    u32       disp_w, disp_h;       /* swapchain backbuffer resolution */
    float     res_scale;
    int       allow_tearing;
    int       flip_model;
    int       no_forced_aniso;
    D3D_FEATURE_LEVEL feature_level;

    /* Core D3D11 objects */
    ID3D11Device*           device;
    ID3D11DeviceContext*    ctx;
    IDXGISwapChain*         swap_chain;
    ID3D11RenderTargetView* backbuffer_rtv;

    /* Internal scene RT + Depth */
    ID3D11Texture2D*          scene_tex;
    ID3D11RenderTargetView*   scene_rtv;
    ID3D11ShaderResourceView* scene_srv;
    ID3D11Texture2D*          scene_ds_tex;
    ID3D11DepthStencilView*   scene_dsv;
    ID3D11ShaderResourceView* scene_ds_srv;

    /* Shared input layout & dynamic GPU buffers */
    ID3D11InputLayout* vp_input_layout;
    ID3D11Buffer*      gpu_vb;
    u32                gpu_vb_size;
    ID3D11Buffer*      cb_vp;       /* b0: VPConst */
    ID3D11Buffer*      cb_ps;       /* b1: PSConstants */
    u32                cb_ps_size;
    ID3D11Buffer*      cb_texmeta;  /* b2: DX11TexMeta */

    /* Dummy 1x1 white/black textures for unbound units */
    ID3D11Texture2D*          dummy_2d_tex;
    ID3D11ShaderResourceView* dummy_2d_srv;
    ID3D11Texture2D*          dummy_cube_tex;
    ID3D11ShaderResourceView* dummy_cube_srv;

    /* Present & UI overlay pipelines */
    ID3D11VertexShader* present_vs;
    ID3D11PixelShader*  present_ps;
    ID3D11Buffer*       present_cb;
    ID3D11SamplerState* present_samp;
    ID3D11RasterizerState*   nocull_rs;
    ID3D11DepthStencilState* nodst_ds;
    ID3D11BlendState*        noblend_bs;
    ID3D11BlendState*        uiblend_bs;

    ID3D11VertexShader* ui_vs;
    ID3D11PixelShader*  ui_ps_color;
    ID3D11PixelShader*  ui_ps_tex;
    ID3D11InputLayout*  ui_layout;
    ID3D11Buffer*       ui_vb;
    u32                 ui_vb_cap;

    DX11OverlayTex ov_srt;
    DX11OverlayTex ov_trophy;
    DX11OverlayTex ov_loading;
    DX11OverlayTex ov_modal;

    /* CPU staging buffers for current frame */
    u8*             cpu_vb;
    u32             cpu_vb_offset;
    DX11DrawRecord* draws;
    u32             draw_count;

    float*          vcb_pool;       /* DX11_MAX_VCB_POOL * DX11_VP_CB_FLOATS */
    u32             vcb_count;
    u32             vcb_last_gen;
    float           vcb_last_vpx[8];
    u32             vcb_last_idx;
    int             vcb_last_valid;

    u8*             fp_arena;
    u32             fp_arena_used;
    DX11FPSnap      fp_snaps[DX11_MAX_FP_SNAPS];
    u32             fp_nsnap;
    u32             fp_last_snap_idx;

    /* Current RSX state mirror */
    const rsx_state* current_rsx_state;
    DX11TexBind      cur_texs[DX11_FP_TEX_UNITS];
    float            clear_color[4];

    /* Caches */
    DX11VSEntry   vs_cache[DX11_MAX_VS_CACHE];
    u32           vs_count;
    DX11PSEntry   ps_cache[DX11_MAX_PS_CACHE];
    u32           ps_count;
    DX11TexEntry  tex_cache[DX11_MAX_TEX_CACHE];
    u32           tex_count;
    DX11OffRT     off_rts[DX11_MAX_OFF_RTS];
    u32           off_rt_count;
    DX11OffDS     off_ds[DX11_MAX_OFF_DS];
    u32           off_ds_count;

    DX11RSEntry   rs_cache[DX11_MAX_RS_CACHE];
    u32           rs_count;
    DX11DSEntry   ds_cache[DX11_MAX_DS_CACHE];
    u32           ds_count;
    DX11BSEntry   bs_cache[DX11_MAX_BS_CACHE];
    u32           bs_count;
    DX11SampEntry samp_cache[DX11_MAX_SAMP_CACHE];
    u32           samp_count;

    /* Counters & timing */
    u64           frame_num;
    u32           clear_presents;
    u32           frame_draws_max;
    unsigned      last_present_flip;
    int           seen_content;
    ULONGLONG     last_fps_time;
    u32           fps_frames;
    double        cur_fps;
    LARGE_INTEGER qpc_freq;
    LARGE_INTEGER last_present_qpc;

    /* DRAW_ARRAYS stream joining (see d11_draw_arrays): the vertex index one
     * past the previous entry, its primitive, and for a strip/fan the first
     * vertex of the whole run. */
    u32           merge_first_end;
    u32           merge_prim;       /* 0 = nothing to join */
    u32           merge_strip_first;
    u32           merge_epoch;

    /* Window mode state */
    int           win_mode;         /* 0=windowed, 1=borderless, 2=fullscreen */
    WINDOWPLACEMENT saved_wp;
    DWORD         saved_style;
    int           saved_wp_valid;
} DX11State;

static DX11State s_d11;
static rsx_backend s_d3d11_backend;

/* Live atomic controls (safe from launcher/menu thread) */
static volatile LONG s_d11_vsync      = 0;   /* the launcher leaves VSYNC unset for "off" */
static volatile LONG s_d11_pace_hz    = 0;
static volatile LONG s_d11_win_mode   = -1;
static volatile LONG s_d11_res_dirty  = 0;
static float         s_d11_res_want   = 1.0f;
static volatile LONG s_d11_aa_mode    = 0;
static volatile LONG s_d11_bright     = 0;
static volatile LONG s_d11_contrast   = 100;
static volatile LONG s_d11_saturation = 100;
static volatile LONG s_d11_sharpness  = 0;
static volatile LONG s_d11_shot_req   = 0;

/* Title update lock */
static SRWLOCK s_d11_title_lock = SRWLOCK_INIT;
static char    s_d11_title_buf[256];
static volatile LONG s_d11_title_dirty = 0;

/* UI batch lock */
static SRWLOCK      s_d11_ui_lock = SRWLOCK_INIT;
static rsx_ui_quad  s_d11_ui_quads[DX11_MAX_UI_QUADS];
static u32          s_d11_ui_count = 0;
static int          s_d11_ui_retained = 0;
static ULONGLONG    s_d11_ui_time = 0;

/* Thumbnail request lock */
static SRWLOCK            s_d11_thumb_lock = SRWLOCK_INIT;
static rsx_d3d11_thumb_cb s_d11_thumb_cb   = NULL;
static void*              s_d11_thumb_ctx  = NULL;

/* ---------------------------------------------------------------------------
 * Diagnostic log: dx11-log.txt beside the executable (always on with DX11).
 * Written so a frame with no image can be explained afterwards from the file
 * alone: device/adapter, every shader compile failure, refused copies, and
 * every 5 s a summary of what the frames held (draws by target, display
 * copies, skipped draws by reason) plus a sampled brightness of the frame
 * that was presented, with a plain-language guess when it was black.
 * -----------------------------------------------------------------------*/
#include <stdarg.h>
#include <share.h>
static FILE*   s_d11_log;
static int     s_d11_log_dead;
static SRWLOCK s_d11_log_lock = SRWLOCK_INIT;
static void dx11_log(const char* fmt, ...)
{
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    fputs(line, stderr);
    AcquireSRWLockExclusive(&s_d11_log_lock);
    if (!s_d11_log && !s_d11_log_dead) {
        wchar_t path[MAX_PATH];
        DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
        while (n > 0 && path[n - 1] != L'\\' && path[n - 1] != L'/') n--;
        if (n > 0 && n + 16 < MAX_PATH) {
            wcscpy(path + n, L"dx11-log.txt");
            s_d11_log = _wfsopen(path, L"w", _SH_DENYWR);   /* readable while the game runs */
        }
        if (!s_d11_log) s_d11_log_dead = 1;
        else {
            SYSTEMTIME t; GetLocalTime(&t);
            fprintf(s_d11_log, "=== DirectX 11 renderer log %04u-%02u-%02u %02u:%02u:%02u ===\n"
                               "Every 5 s: [STATS] what the frames held, [IMAGE] how bright the presented frame was.\n",
                    t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        }
    }
    if (s_d11_log) {
        fprintf(s_d11_log, "[%9.1fs] %s", (double)GetTickCount64() / 1000.0, line);
        fflush(s_d11_log);
    }
    ReleaseSRWLockExclusive(&s_d11_log_lock);
}

/* Counters for the 5-second summary (render thread). */
static struct {
    u32 frames, presents, empty_frames;
    u64 records, draws_disp, draws_off, clears_off, copies, disp_copies, disp_copy_miss, draw_calls, merged;
    u64 skip_novs, skip_nofp, skip_ps, skip_zero;
    u32 vs_fail, ps_fail, blit_refused, present_fail;
    u32 max_records;
    ULONGLONG last;
} s_d11_diag;
static ULONGLONG s_d11_last_render;   /* bumped by every render_frame (held-flip detector in d11_present) */

/* ---------------------------------------------------------------------------
 * Hash & Utility Helpers
 * -----------------------------------------------------------------------*/
static u64 fnv1a_64(const void* data, size_t len, u64 seed)
{
    const u8* p = (const u8*)data;
    u64 h = seed ? seed : 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (u64)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static u32 dx11_rs_dim(u32 base, float scale)
{
    u32 d = (u32)(base * scale + 0.5f);
    if (d < 64u) d = 64u;
    if (d > 4096u) d = 4096u;
    return (d + 1u) & ~1u;
}

static void dx11_ensure_cache_dir(void)
{
    static int created = 0;
    if (created) return;
    created = 1;
    CreateDirectoryA("shader_cache", NULL);
    CreateDirectoryA("shader_cache\\dx11", NULL);
}

static ID3DBlob* dx11_cache_load(const char* prefix, u64 hash)
{
    char path[128];
    snprintf(path, sizeof(path), "shader_cache\\dx11\\%s_%016llx.cso",
             prefix, (unsigned long long)hash);
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return NULL; }
    ID3DBlob* blob = NULL;
    if (FAILED(D3DCreateBlob((SIZE_T)sz, &blob)) || !blob) { fclose(f); return NULL; }
    size_t got = fread(ID3D10Blob_GetBufferPointer(blob), 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { ID3D10Blob_Release(blob); return NULL; }
    return blob;
}

static void dx11_cache_save(const char* prefix, u64 hash, ID3DBlob* blob)
{
    if (!blob) return;
    dx11_ensure_cache_dir();
    char path[128];
    snprintf(path, sizeof(path), "shader_cache\\dx11\\%s_%016llx.cso",
             prefix, (unsigned long long)hash);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fwrite(ID3D10Blob_GetBufferPointer(blob), 1, ID3D10Blob_GetBufferSize(blob), f);
    fclose(f);
}

#include "rsx_d3d11_post.h"

/* ---------------------------------------------------------------------------
 * Win32 Window Management
 * -----------------------------------------------------------------------*/
static void dx11_apply_window_mode(int mode)
{
    HWND hwnd = s_d11.hwnd;
    if (!hwnd) return;
    if (mode < 0 || mode > 2) mode = 0;
    if (mode == s_d11.win_mode) return;
    { const char* lab = getenv("CV_LAB"); if (lab && *lab == '1') { s_d11.win_mode = mode; return; } }

    if (s_d11.win_mode == 0) {
        s_d11.saved_style = (DWORD)GetWindowLongPtrA(hwnd, GWL_STYLE);
        s_d11.saved_wp.length = sizeof(WINDOWPLACEMENT);
        s_d11.saved_wp_valid = GetWindowPlacement(hwnd, &s_d11.saved_wp) ? 1 : 0;
    }

    if (mode == 0) {
        DWORD st = s_d11.saved_style ? s_d11.saved_style : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowLongPtrA(hwnd, GWL_STYLE, (LONG_PTR)st);
        if (s_d11.saved_wp_valid) {
            SetWindowPlacement(hwnd, &s_d11.saved_wp);
        } else {
            RECT r = { 0, 0, (LONG)s_d11.guest_w, (LONG)s_d11.guest_h };
            AdjustWindowRect(&r, st, FALSE);
            SetWindowPos(hwnd, HWND_NOTOPMOST, 100, 100,
                         r.right - r.left, r.bottom - r.top,
                         SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        }
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        /* Borderless & Fullscreen both use borderless monitor-sized window in DX11
         * for instant Alt+Tab and zero mode-switch glitches on Haswell/Win10+. */
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        memset(&mi, 0, sizeof(mi));
        mi.cbSize = sizeof(mi);
        GetMonitorInfoA(mon, &mi);
        SetWindowLongPtrA(hwnd, GWL_STYLE, (LONG_PTR)(WS_POPUP | WS_VISIBLE));
        SetWindowPos(hwnd, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    s_d11.win_mode = mode;
}

static LRESULT CALLBACK dx11_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CLOSE:
        s_d11.window_closed = 1;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        s_d11.window_closed = 1;
        PostQuitMessage(0);
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN && (lp & (1 << 29)) && !(lp & (1 << 30))) {
            int next = (s_d11.win_mode == 0) ? 1 : 0;
            InterlockedExchange(&s_d11_win_mode, next);
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (wp == VK_INSERT && !(lp & (1 << 30)) && g_rsx_menu_hook) {
            g_rsx_menu_hook();
            return 0;
        } else if (!(lp & (1 << 30)) && g_rsx_key_hook) {
            g_rsx_key_hook((unsigned)wp);
        }
        break;
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HWND dx11_create_window(u32 w, u32 h, const char* title)
{
    WNDCLASSEXA wc = {0};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = dx11_wndproc;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "ps3recomp_d3d11_wnd";
    RegisterClassExA(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = { 0, 0, (LONG)w, (LONG)h };
    AdjustWindowRect(&rc, style, FALSE);

    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName, title ? title : "ps3recomp (D3D11)",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, wc.hInstance, NULL);
    if (!hwnd) return NULL;

    { const char* lab = getenv("CV_LAB");   /* lab: outside every monitor, never activated */
      if (lab && *lab == '1') {
          SetWindowLongPtrA(hwnd, GWL_EXSTYLE, WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
          SetWindowPos(hwnd, HWND_BOTTOM, -20000, -20000, rc.right - rc.left, rc.bottom - rc.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
          return hwnd;
      } }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    return hwnd;
}

/* ---------------------------------------------------------------------------
 * Built-in Shaders (Present + UI Overlays)
 * -----------------------------------------------------------------------*/
static const char* k_present_vs_hlsl =
    "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
    "VSOut main(uint vid : SV_VertexID) {\n"
    "    VSOut o;\n"
    "    float2 uv = float2((vid << 1) & 2, vid & 2);\n"
    "    o.uv  = uv;\n"
    "    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);\n"
    "    return o;\n"
    "}\n";

static const char* k_present_ps_hlsl =
    "Texture2D src_tex : register(t0);\n"
    "SamplerState src_samp : register(s0);\n"
    "cbuffer PresentCB : register(b0) {\n"
    "    float brightness;\n"
    "    float contrast;\n"
    "    float saturation;\n"
    "    float sharpness;\n"
    "    float inv_w;\n"
    "    float inv_h;\n"
    "    float pad0;\n"
    "    float pad1;\n"
    "};\n"
    "float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {\n"
    "    float3 c = src_tex.Sample(src_samp, uv).rgb;\n"
    "    if (sharpness > 0.001) {\n"
    "        float3 n = src_tex.Sample(src_samp, uv + float2(0, -inv_h)).rgb;\n"
    "        float3 s = src_tex.Sample(src_samp, uv + float2(0,  inv_h)).rgb;\n"
    "        float3 e = src_tex.Sample(src_samp, uv + float2( inv_w, 0)).rgb;\n"
    "        float3 w = src_tex.Sample(src_samp, uv + float2(-inv_w, 0)).rgb;\n"
    "        float3 blur = (n + s + e + w) * 0.25;\n"
    "        c = saturate(c + (c - blur) * (sharpness * 1.4));\n"
    "    }\n"
    "    c = saturate((c - 0.5) * contrast + 0.5 + brightness);\n"
    "    float luma = dot(c, float3(0.299, 0.587, 0.114));\n"
    "    c = lerp(float3(luma, luma, luma), c, saturation);\n"
    "    return float4(saturate(c), 1.0);\n"
    "}\n";

static const char* k_ui_vs_hlsl =
    "struct VSIn  { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "VSOut main(VSIn i) {\n"
    "    VSOut o;\n"
    "    o.pos = float4(i.pos, 0.0, 1.0);\n"
    "    o.uv  = i.uv;\n"
    "    o.col = i.col;\n"
    "    return o;\n"
    "}\n";

static const char* k_ui_ps_color_hlsl =
    "struct PSIn { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "float4 main(PSIn i) : SV_TARGET { return i.col; }\n";

static const char* k_ui_ps_tex_hlsl =
    "Texture2D ui_tex : register(t0);\n"
    "SamplerState ui_samp : register(s0);\n"
    "struct PSIn { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "float4 main(PSIn i) : SV_TARGET { return ui_tex.Sample(ui_samp, i.uv) * i.col; }\n";

/* Preamble prepended to every decompiled RSX fragment program so D3D11 gets
 * full NV4097 TEXTURE_CONTROL1 component remap + UNNORM texel scaling with
 * zero shader recompilations. */
/* What a texture unit needs (channel order, gamma bits) comes from the constant
 * buffer in the general program and is written into the text of the specialised
 * ones (dx11_spec_ps), where the compiler removes every decision. */
static const char* k_fp_generic_hlsl =
    "cbuffer DX11TexMeta : register(b2) {\n"
    "    uint4  dx11_remap[16];\n"
    "    float4 dx11_uv_scale[16];\n"
    "};\n"
    "#define DX11_FLAGS(u) ((uint)dx11_uv_scale[u].z)\n";
static const char* k_fp_preamble_hlsl =
    "float dx11_pick(float4 v, uint s) {\n"
    "    return s == 0u ? v.x : (s == 1u ? v.y : (s == 2u ? v.z : (s == 3u ? v.w : (s == 5u ? 1.0 : 0.0))));\n"
    "}\n"
    "float4 dx11_texout(uint u, float4 v) {\n"
    "    if (DX11_FLAGS(u) & 192u) return v;\n"   /* dx11_s2d already decoded it */
    "    uint4 m = dx11_remap[u];\n"
    "    float4 r = float4(dx11_pick(v, m.x), dx11_pick(v, m.y), dx11_pick(v, m.z), dx11_pick(v, m.w));\n"
    /* TEXTURE_ADDRESS gamma bits (uv_scale.z): the unit's channels are sRGB and the
     * hardware linearises them on fetch; the D3D12 backend does the same (rsx_texgamma). */
    "    uint g = DX11_FLAGS(u);\n"
    "    [branch] if (g != 0u) {\n"
    "        float3 s = saturate(r.rgb);\n"
    "        float3 l = s <= 0.04045 ? s / 12.92 : pow((s + 0.055) / 1.055, 2.4);\n"
    "        if (g & 1u) r.r = l.r;\n"
    "        if (g & 2u) r.g = l.g;\n"
    "        if (g & 4u) r.b = l.b;\n"
    "    }\n"
    "    return r;\n"
    "}\n"
    /* Y16_X16 read of a colour target: the 16-bit pairs are decoded before
     * filtering, filtering the bytes breaks at every carry (as in D3D12). */
    RSX_PACKED16_FILTER_HLSL
    "float4 dx11_s2d(Texture2D t, SamplerState s, uint u, float2 c) {\n"
    "    [branch] if (DX11_FLAGS(u) & 128u) return float4(rsx_filter_pair16(t, c), 0.0, 1.0);\n"
    "    return t.Sample(s, c);\n"
    "}\n"
    "#define RSX_ADDR(u, c) ((c) * dx11_uv_scale[u].xy)\n"
    "#define RSX_TEXOUT(u, x) dx11_texout(u, x)\n";

/* ---------------------------------------------------------------------------
 * Scene RT & Backbuffer Management
 * -----------------------------------------------------------------------*/
static int dx11_create_backbuffer_rtv(void)
{
    if (s_d11.backbuffer_rtv) {
        ID3D11RenderTargetView_Release(s_d11.backbuffer_rtv);
        s_d11.backbuffer_rtv = NULL;
    }
    ID3D11Texture2D* bb = NULL;
    HRESULT hr = IDXGISwapChain_GetBuffer(s_d11.swap_chain, 0, &IID_ID3D11Texture2D, (void**)&bb);
    if (FAILED(hr) || !bb) return -1;
    hr = ID3D11Device_CreateRenderTargetView(s_d11.device, (ID3D11Resource*)bb, NULL, &s_d11.backbuffer_rtv);
    ID3D11Texture2D_Release(bb);
    return SUCCEEDED(hr) ? 0 : -1;
}

static void dx11_resize_swapchain(u32 w, u32 h)
{
    if (!s_d11.swap_chain || w < 16 || h < 16) return;
    if (w == s_d11.disp_w && h == s_d11.disp_h && s_d11.backbuffer_rtv) return;

    ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 0, NULL, NULL);
    if (s_d11.backbuffer_rtv) {
        ID3D11RenderTargetView_Release(s_d11.backbuffer_rtv);
        s_d11.backbuffer_rtv = NULL;
    }
    UINT flags = s_d11.allow_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    HRESULT hr = IDXGISwapChain_ResizeBuffers(s_d11.swap_chain, 0, w, h, DXGI_FORMAT_UNKNOWN, flags);
    if (SUCCEEDED(hr) && dx11_create_backbuffer_rtv() == 0) {
        s_d11.disp_w = w;
        s_d11.disp_h = h;
    }
}

static int dx11_create_scene_targets(u32 w, u32 h)
{
    if (s_d11.scene_rtv)    { ID3D11RenderTargetView_Release(s_d11.scene_rtv);    s_d11.scene_rtv = NULL; }
    if (s_d11.scene_srv)    { ID3D11ShaderResourceView_Release(s_d11.scene_srv);  s_d11.scene_srv = NULL; }
    if (s_d11.scene_tex)    { ID3D11Texture2D_Release(s_d11.scene_tex);           s_d11.scene_tex = NULL; }
    if (s_d11.scene_dsv)    { ID3D11DepthStencilView_Release(s_d11.scene_dsv);    s_d11.scene_dsv = NULL; }
    if (s_d11.scene_ds_srv) { ID3D11ShaderResourceView_Release(s_d11.scene_ds_srv); s_d11.scene_ds_srv = NULL; }
    if (s_d11.scene_ds_tex) { ID3D11Texture2D_Release(s_d11.scene_ds_tex);        s_d11.scene_ds_tex = NULL; }

    D3D11_TEXTURE2D_DESC td = {0};
    td.Width              = w;
    td.Height             = h;
    td.MipLevels          = 1;
    td.ArraySize          = 1;
    td.Format             = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count   = 1;
    td.Usage              = D3D11_USAGE_DEFAULT;
    td.BindFlags          = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &s_d11.scene_tex))) return -1;
    if (FAILED(ID3D11Device_CreateRenderTargetView(s_d11.device, (ID3D11Resource*)s_d11.scene_tex, NULL, &s_d11.scene_rtv))) return -1;
    if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)s_d11.scene_tex, NULL, &s_d11.scene_srv))) return -1;

    D3D11_TEXTURE2D_DESC dd = {0};
    dd.Width              = w;
    dd.Height             = h;
    dd.MipLevels          = 1;
    dd.ArraySize          = 1;
    dd.Format             = DXGI_FORMAT_R24G8_TYPELESS;
    dd.SampleDesc.Count   = 1;
    dd.Usage              = D3D11_USAGE_DEFAULT;
    dd.BindFlags          = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &dd, NULL, &s_d11.scene_ds_tex))) return -1;

    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {0};
    dsvd.Format        = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(ID3D11Device_CreateDepthStencilView(s_d11.device, (ID3D11Resource*)s_d11.scene_ds_tex, &dsvd, &s_d11.scene_dsv))) return -1;

    D3D11_SHADER_RESOURCE_VIEW_DESC dsrvd = {0};
    dsrvd.Format                    = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    dsrvd.ViewDimension             = D3D11_SRV_DIMENSION_TEXTURE2D;
    dsrvd.Texture2D.MipLevels       = 1;
    ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)s_d11.scene_ds_tex, &dsrvd, &s_d11.scene_ds_srv);

    s_d11.scene_w = w;
    s_d11.scene_h = h;
    return 0;
}

/* ---------------------------------------------------------------------------
 * RSX -> D3D11 State Key Mapping & Object Caches
 * -----------------------------------------------------------------------*/
static D3D11_BLEND dx11_gl_blend_factor(u32 f, int is_alpha)
{
    switch (f & 0xFFFFu) {
    case 0x0000: return D3D11_BLEND_ZERO;
    case 0x0001: return D3D11_BLEND_ONE;
    case 0x0300: return is_alpha ? D3D11_BLEND_SRC_ALPHA     : D3D11_BLEND_SRC_COLOR;
    case 0x0301: return is_alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
    case 0x0302: return D3D11_BLEND_SRC_ALPHA;
    case 0x0303: return D3D11_BLEND_INV_SRC_ALPHA;
    case 0x0304: return D3D11_BLEND_DEST_ALPHA;
    case 0x0305: return D3D11_BLEND_INV_DEST_ALPHA;
    case 0x0306: return is_alpha ? D3D11_BLEND_DEST_ALPHA     : D3D11_BLEND_DEST_COLOR;
    case 0x0307: return is_alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
    case 0x0308: return D3D11_BLEND_SRC_ALPHA_SAT;
    case 0x8001: return D3D11_BLEND_BLEND_FACTOR;
    case 0x8002: return D3D11_BLEND_INV_BLEND_FACTOR;
    case 0x8003: return D3D11_BLEND_BLEND_FACTOR;
    case 0x8004: return D3D11_BLEND_INV_BLEND_FACTOR;
    default:     return D3D11_BLEND_ONE;
    }
}

static D3D11_BLEND_OP dx11_gl_blend_op(u32 eq)
{
    switch (eq & 0xFFFFu) {
    case 0x8006: return D3D11_BLEND_OP_ADD;
    case 0x8007: return D3D11_BLEND_OP_MIN;
    case 0x8008: return D3D11_BLEND_OP_MAX;
    case 0x800A: return D3D11_BLEND_OP_SUBTRACT;
    case 0x800B: return D3D11_BLEND_OP_REV_SUBTRACT;
    default:     return D3D11_BLEND_OP_ADD;
    }
}

static D3D11_COMPARISON_FUNC dx11_gl_cmp(u32 f)
{
    switch (f & 7u) {
    case 0: return D3D11_COMPARISON_NEVER;
    case 1: return D3D11_COMPARISON_LESS;
    case 2: return D3D11_COMPARISON_EQUAL;
    case 3: return D3D11_COMPARISON_LESS_EQUAL;
    case 4: return D3D11_COMPARISON_GREATER;
    case 5: return D3D11_COMPARISON_NOT_EQUAL;
    case 6: return D3D11_COMPARISON_GREATER_EQUAL;
    default: return D3D11_COMPARISON_ALWAYS;
    }
}

static u32 dx11_make_cull_key(const rsx_state* st)
{
    if (!st) return 0;
    u32 k = (st->front_face == 0x0901u) ? 4u : 0u; /* CCW */
    if (!st->cull_face_enable) return k;
    k |= 1u;
    if (st->cull_face == 0x0404u || st->cull_face == 0x0408u) k |= 2u; /* FRONT */
    return k;
}

static u32 dx11_make_depth_key(const rsx_state* st)
{
    if (!st) return 0x7000u | (3u << 16);
    u32 f = (st->depth_func >= 0x200u && st->depth_func <= 0x207u) ? (st->depth_func - 0x200u) : 3u;
    return 0x1000u | (st->depth_test_enable ? 0x2000u : 0u) |
           (st->depth_mask ? 0x4000u : 0u) | (f << 16);
}

static u32 dx11_make_blend_key(const rsx_state* st, int enable)
{
    if (!enable) return 0;
    if (!st || (st->blend_sfactor == 0 && st->blend_dfactor == 0)) {
        return 1u
             | ((u32)D3D11_BLEND_SRC_ALPHA     << 1)
             | ((u32)D3D11_BLEND_INV_SRC_ALPHA << 6)
             | ((u32)D3D11_BLEND_ONE           << 11)
             | ((u32)D3D11_BLEND_INV_SRC_ALPHA << 16)
             | ((u32)D3D11_BLEND_OP_ADD        << 21)
             | ((u32)D3D11_BLEND_OP_ADD        << 24);
    }
    return 1u
         | ((u32)dx11_gl_blend_factor(st->blend_sfactor,       0) << 1)
         | ((u32)dx11_gl_blend_factor(st->blend_dfactor,       0) << 6)
         | ((u32)dx11_gl_blend_factor(st->blend_sfactor >> 16, 1) << 11)
         | ((u32)dx11_gl_blend_factor(st->blend_dfactor >> 16, 1) << 16)
         | ((u32)dx11_gl_blend_op(st->blend_equation)             << 21)
         | ((u32)dx11_gl_blend_op(st->blend_equation >> 16)       << 24);
}

static ID3D11RasterizerState* dx11_get_rs(u32 cull_key)
{
    for (u32 i = 0; i < s_d11.rs_count; i++)
        if (s_d11.rs_cache[i].key == cull_key) return s_d11.rs_cache[i].state;

    D3D11_RASTERIZER_DESC rd = {0};
    rd.FillMode              = D3D11_FILL_SOLID;
    rd.CullMode              = !(cull_key & 1u) ? D3D11_CULL_NONE
                             : ((cull_key & 2u) ? D3D11_CULL_FRONT : D3D11_CULL_BACK);
    /* The guest's winding reaches D3D11 mirrored (see the culled groups of [TRACE-GROUP]:
     * every draw with face culling on wrote 0 pixels). CV_DX11_CULLFLIP=0 turns the flip off. */
    static int cflip = -1;
    if (cflip < 0) { const char* e = getenv("CV_DX11_CULLFLIP"); cflip = (e && e[0] == '1') ? 1 : 0; }   /* off by default: it made things worse */
    rd.FrontCounterClockwise = (((cull_key & 4u) ? 1 : 0) ^ cflip) ? TRUE : FALSE;
    rd.DepthClipEnable       = FALSE; /* VP clips via SV_ClipDistance0 */
    rd.ScissorEnable         = FALSE;
    /* Colour-writing, depth-tested draws are nudged a few 24-bit steps towards the
     * camera: a lit pass drawn after a depth pre-pass with another vertex shader
     * must pass LEQUAL against the pre-pass depth even when the two programs round
     * z differently (this GPU's compiler does not keep position invariant). */
    if (cull_key & 0x100u) rd.DepthBias = -8;

    ID3D11RasterizerState* rs = NULL;
    if (SUCCEEDED(ID3D11Device_CreateRasterizerState(s_d11.device, &rd, &rs)) && rs) {
        if (s_d11.rs_count < DX11_MAX_RS_CACHE) {
            s_d11.rs_cache[s_d11.rs_count].key   = cull_key;
            s_d11.rs_cache[s_d11.rs_count].state = rs;
            s_d11.rs_count++;
        }
        return rs;
    }
    return s_d11.nocull_rs;
}

static ID3D11DepthStencilState* dx11_get_ds(u32 depth_key)
{
    for (u32 i = 0; i < s_d11.ds_count; i++)
        if (s_d11.ds_cache[i].key == depth_key) return s_d11.ds_cache[i].state;

    D3D11_DEPTH_STENCIL_DESC dd = {0};
    dd.DepthEnable    = (depth_key & 0x2000u) ? TRUE : FALSE;
    dd.DepthWriteMask = (depth_key & 0x4000u) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc      = dx11_gl_cmp((depth_key >> 16) & 7u);
    dd.StencilEnable  = FALSE;

    ID3D11DepthStencilState* ds = NULL;
    if (SUCCEEDED(ID3D11Device_CreateDepthStencilState(s_d11.device, &dd, &ds)) && ds) {
        if (s_d11.ds_count < DX11_MAX_DS_CACHE) {
            s_d11.ds_cache[s_d11.ds_count].key   = depth_key;
            s_d11.ds_cache[s_d11.ds_count].state = ds;
            s_d11.ds_count++;
        }
        return ds;
    }
    return s_d11.nodst_ds;
}

static ID3D11BlendState* dx11_get_bs(u32 blend_key, u8 cmask)
{
    u64 full_key = ((u64)cmask << 32) | (u64)blend_key;
    for (u32 i = 0; i < s_d11.bs_count; i++)
        if (s_d11.bs_cache[i].key == full_key) return s_d11.bs_cache[i].state;

    D3D11_BLEND_DESC bd = {0};
    bd.AlphaToCoverageEnable  = FALSE;
    bd.IndependentBlendEnable = FALSE;
    D3D11_RENDER_TARGET_BLEND_DESC* rt = &bd.RenderTarget[0];
    rt->RenderTargetWriteMask = cmask & 0xFu;
    if (blend_key & 1u) {
        rt->BlendEnable    = TRUE;
        rt->SrcBlend       = (D3D11_BLEND)((blend_key >> 1)  & 0x1Fu);
        rt->DestBlend      = (D3D11_BLEND)((blend_key >> 6)  & 0x1Fu);
        rt->SrcBlendAlpha  = (D3D11_BLEND)((blend_key >> 11) & 0x1Fu);
        rt->DestBlendAlpha = (D3D11_BLEND)((blend_key >> 16) & 0x1Fu);
        rt->BlendOp        = (D3D11_BLEND_OP)((blend_key >> 21) & 7u);
        rt->BlendOpAlpha   = (D3D11_BLEND_OP)((blend_key >> 24) & 7u);
        if (rt->SrcBlend == 0)       rt->SrcBlend = D3D11_BLEND_ONE;
        if (rt->DestBlend == 0)      rt->DestBlend = D3D11_BLEND_ZERO;
        if (rt->SrcBlendAlpha == 0)  rt->SrcBlendAlpha = D3D11_BLEND_ONE;
        if (rt->DestBlendAlpha == 0) rt->DestBlendAlpha = D3D11_BLEND_ZERO;
        if (rt->BlendOp == 0)        rt->BlendOp = D3D11_BLEND_OP_ADD;
        if (rt->BlendOpAlpha == 0)   rt->BlendOpAlpha = D3D11_BLEND_OP_ADD;
    } else {
        rt->BlendEnable = FALSE;
    }

    ID3D11BlendState* bs = NULL;
    if (SUCCEEDED(ID3D11Device_CreateBlendState(s_d11.device, &bd, &bs)) && bs) {
        if (s_d11.bs_count < DX11_MAX_BS_CACHE) {
            s_d11.bs_cache[s_d11.bs_count].key   = full_key;
            s_d11.bs_cache[s_d11.bs_count].state = bs;
            s_d11.bs_count++;
        }
        return bs;
    }
    return s_d11.noblend_bs;
}

static D3D11_TEXTURE_ADDRESS_MODE dx11_rsx_wrap(u32 w)
{
    switch (w & 0xFu) {
    case 1: return D3D11_TEXTURE_ADDRESS_WRAP;
    case 2: return D3D11_TEXTURE_ADDRESS_MIRROR;
    case 3: return D3D11_TEXTURE_ADDRESS_CLAMP;
    case 4: return D3D11_TEXTURE_ADDRESS_BORDER;
    case 5: return D3D11_TEXTURE_ADDRESS_CLAMP;
    case 6: return D3D11_TEXTURE_ADDRESS_MIRROR_ONCE;
    default: return D3D11_TEXTURE_ADDRESS_WRAP;
    }
}

static ID3D11SamplerState* dx11_get_sampler(u32 addr, u32 filter)
{
    u32 ws = addr & 0xFu;
    u32 wt = (addr >> 8) & 0xFu;
    u32 wr = (addr >> 16) & 0xFu;
    /* NV4097_SET_TEXTURE_FILTER: mag in bits [27:24] (1=NEAREST, 2=LINEAR),
     * min in bits [19:16] (1=NEAREST, 2=LINEAR, 3..6=mipmap). */
    u32 mag_lin = (((filter >> 24) & 0xFu) == 1u) ? 0u : 1u;
    u32 min_lin = (((filter >> 16) & 0xFu) == 1u || ((filter >> 16) & 0xFu) == 3u) ? 0u : 1u;
    u32 key = ws | (wt << 4) | (wr << 8) | (mag_lin << 12) | (min_lin << 13);

    for (u32 i = 0; i < s_d11.samp_count; i++)
        if (s_d11.samp_cache[i].key == key) return s_d11.samp_cache[i].state;

    D3D11_SAMPLER_DESC sd = {0};
    if (mag_lin && min_lin && !s_d11.no_forced_aniso) {
        sd.Filter        = D3D11_FILTER_ANISOTROPIC;
        sd.MaxAnisotropy = 8;
    } else if (mag_lin && min_lin) {
        sd.Filter        = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.MaxAnisotropy = 1;
    } else if (!mag_lin && !min_lin) {
        sd.Filter        = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.MaxAnisotropy = 1;
    } else if (mag_lin) {
        sd.Filter        = D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT;
        sd.MaxAnisotropy = 1;
    } else {
        sd.Filter        = D3D11_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
        sd.MaxAnisotropy = 1;
    }
    sd.AddressU       = dx11_rsx_wrap(ws);
    sd.AddressV       = dx11_rsx_wrap(wt);
    sd.AddressW       = dx11_rsx_wrap(wr);
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MinLOD         = 0.0f;
    sd.MaxLOD         = D3D11_FLOAT32_MAX;

    ID3D11SamplerState* samp = NULL;
    if (SUCCEEDED(ID3D11Device_CreateSamplerState(s_d11.device, &sd, &samp)) && samp) {
        if (s_d11.samp_count < DX11_MAX_SAMP_CACHE) {
            s_d11.samp_cache[s_d11.samp_count].key   = key;
            s_d11.samp_cache[s_d11.samp_count].state = samp;
            s_d11.samp_count++;
        }
        return samp;
    }
    return s_d11.present_samp;
}

/* ---------------------------------------------------------------------------
 * Shader Compilation & Caching (VS / PS)
 * -----------------------------------------------------------------------*/
static int dx11_vf_on(void);
static int dx11_ensure_vp_input_layout(ID3DBlob* vs_blob)
{
    if (s_d11.vp_input_layout || !vs_blob) return s_d11.vp_input_layout ? 0 : -1;
    D3D11_INPUT_ELEMENT_DESC elems[16];
    for (u32 i = 0; i < 16; i++) {
        elems[i].SemanticName         = "ATTR";
        elems[i].SemanticIndex        = i;
        elems[i].Format               = DXGI_FORMAT_R32G32B32A32_FLOAT;
        elems[i].InputSlot            = 0;
        elems[i].AlignedByteOffset    = i * 16u;
        elems[i].InputSlotClass       = D3D11_INPUT_PER_VERTEX_DATA;
        elems[i].InstanceDataStepRate = 0;
    }
    if (dx11_vf_on()) elems[0].Format = DXGI_FORMAT_R32G32_UINT;   /* one 8-byte record per vertex */
    HRESULT hr = ID3D11Device_CreateInputLayout(
        s_d11.device, elems, dx11_vf_on() ? 1u : 16u,
        ID3D10Blob_GetBufferPointer(vs_blob),
        ID3D10Blob_GetBufferSize(vs_blob),
        &s_d11.vp_input_layout);
    return SUCCEEDED(hr) ? 0 : -1;
}

static int dx11_get_vs_slow(const rsx_state* st, u32 vtex_mask);

/* GPU vertex fetch (CV_DX11_VFETCH, default on). The vertex buffer carries only
 * 8 bytes per vertex (guest vertex index, descriptor) and the vertex program
 * decodes the raw guest arrays, copied once per draw, instead of the CPU
 * expanding every vertex to 256 bytes. Same scheme and same decoding as the
 * D3D12 backend's RSX_GPU_VFETCH; t24 = descriptors, t25 = guest bytes. */
static int dx11_vf_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("CV_DX11_VFETCH"); on = !(e && e[0] == '0' && !e[1]); }
    return on;
}
static int dx11_vf_wrap_vs(char* hlsl, size_t cap)
{
    static const char entry[]   = "VSOutput main(VSInput input) {";
    static const char renamed[] = "VSOutput vf_main(VSInput input) {";
    static const char pull[] =
        "ByteAddressBuffer vf_dsc : register(t24);\n"
        "ByteAddressBuffer vf_buf : register(t25);\n"
        "uint vf_ld(uint a) { uint b = a & ~3u; uint s = (a & 3u) * 8u; uint w = vf_buf.Load(b);\n"
        "    if (s != 0u) w = (w >> s) | (vf_buf.Load(b + 4u) << (32u - s)); return w; }\n"
        "uint vf_bs32(uint w) { return (w >> 24) | ((w >> 8) & 0xFF00u) | ((w << 8) & 0xFF0000u) | (w << 24); }\n"
        "uint vf_bs16(uint w) { return ((w & 0xFFu) << 8) | ((w >> 8) & 0xFFu); }\n"
        "float vf_comp(uint t, uint a, uint k) {\n"
        "    if (t == 3u) return f16tof32(vf_bs16(vf_ld(a + 2u * k)));\n"
        "    if (t == 4u) return float(vf_ld(a + k) & 0xFFu) / 255.0;\n"
        "    if (t == 7u) return float(vf_ld(a + k) & 0xFFu);\n"
        "    if (t == 1u) return float(asint(vf_bs16(vf_ld(a + 2u * k)) << 16) >> 16) / 32767.0;\n"
        "    if (t == 5u) return float(asint(vf_bs16(vf_ld(a + 2u * k)) << 16) >> 16);\n"
        "    if (t == 15u) return asfloat(vf_ld(a + 4u * k));\n"
        "    return asfloat(vf_bs32(vf_ld(a + 4u * k)));\n"
        "}\n"
        "float4 vf_fetch(uint d, uint i, uint vi) {\n"
        "    uint da = d * 512u + i * 32u;\n"
        "    uint4 h = vf_dsc.Load4(da); float4 o = asfloat(vf_dsc.Load4(da + 16u));\n"
        "    [branch] if ((h.z & 0x80000000u) != 0u) {\n"
        "        uint t = h.z & 15u, n = (h.z >> 4) & 7u, ei = vi;\n"
        "        [branch] if (h.w != 0u) ei = ((h.z >> 7) & 1u) != 0u ? vi % h.w : vi / h.w;\n"
        "        uint a = h.x + ei * h.y;\n"
        "        [branch] if (t == 2u && (a & 3u) == 0u) {\n"   /* plain floats: one load */
        "            uint4 w = vf_buf.Load4(a);\n"
        "            w = (w >> 24) | ((w >> 8) & 0xFF00u) | ((w << 8) & 0xFF0000u) | (w << 24);\n"
        "            o = uint4(0u, 1u, 2u, 3u) < n ? asfloat(w) : o;\n"
        "        } else if (t == 6u) { uint v = vf_bs32(vf_ld(a));\n"
        "            o = float4(float(asint(v << 21) >> 21) / 1023.0, float(asint(v << 10) >> 21) / 1023.0,\n"
        "                       float(asint(v) >> 22) / 511.0, 1.0);\n"
        "        } else {\n"
        "            [unroll] for (uint k = 0u; k < 4u; k++) if (k < n) o[k] = vf_comp(t, a, k);\n"
        "        }\n"
        "    }\n"
        "    return o;\n"
        "}\n";
    char* at = strstr(hlsl, entry);
    if (!at || strstr(at + 1, entry)) return 0;
    /* Only the attributes the program reads are fetched. */
    u32 used = 0;
    for (const char* p = at + sizeof entry - 1; (p = strstr(p, "input.a")) != NULL; ) {
        p += 7;
        if (*p < '0' || *p > '9') continue;
        u32 k = (u32)(*p++ - '0');
        if (*p >= '0' && *p <= '9') k = k * 10u + (u32)(*p++ - '0');
        if (k < 16u) used |= 1u << k;
    }
    char tail[1400];
    int n = snprintf(tail, sizeof tail, "VSOutput main(uint2 rec : ATTR0) {\n    VSInput input;\n");
    for (u32 i = 0; i < 16u; i++)
        n += snprintf(tail + n, sizeof tail - (size_t)n,
                      (used >> i) & 1u ? "    input.a%u = vf_fetch(rec.y, %uu, rec.x);\n" : "    input.a%u = (float4)0;\n", i, i);
    n += snprintf(tail + n, sizeof tail - (size_t)n, "    return vf_main(input);\n}\n");
    const size_t len = strlen(hlsl), head = (size_t)(at - hlsl), rest = len - head - (sizeof entry - 1);
    const size_t need = len + sizeof pull + sizeof renamed + (size_t)n + 1u;
    if (need > cap) return 0;
    char* out = (char*)malloc(need);
    if (!out) return 0;
    size_t o = 0;
    memcpy(out + o, hlsl, head); o += head;
    memcpy(out + o, pull, sizeof pull - 1); o += sizeof pull - 1;
    memcpy(out + o, renamed, sizeof renamed - 1); o += sizeof renamed - 1;
    memcpy(out + o, at + sizeof entry - 1, rest); o += rest;
    memcpy(out + o, tail, (size_t)n + 1u); o += (size_t)n;
    memcpy(hlsl, out, o + 1u);
    free(out);
    return 1;
}
/* 8-entry MRU keyed by (state, vp_ucode_gen, start slot, vtex mask), as the
 * D3D12 backend's vp_get_vs: vp_ucode_gen changes only when a microcode byte
 * does, so a frame of thousands of draws hashes each program once. */
static int dx11_get_vs(const rsx_state* st, u32 vtex_mask)
{
    typedef struct { const rsx_state* st; u32 gen, start, mask; int idx; } VsMru;
    static VsMru mru[8];
    static u32 next;
    if (!st || st->vp_ucode_bytes < 16) return -1;
    for (u32 k = 0; k < 8; k++) {
        const VsMru* m = &mru[k];
        if (m->st == st && m->gen == st->vp_ucode_gen && m->start == st->transform_program_start &&
            m->mask == vtex_mask && m->idx >= 0 && (u32)m->idx < s_d11.vs_count)
            return m->idx;
    }
    int idx = dx11_get_vs_slow(st, vtex_mask);
    if (idx >= 0) {
        VsMru* m = &mru[next++ & 7u];
        m->st = st; m->gen = st->vp_ucode_gen; m->start = st->transform_program_start;
        m->mask = vtex_mask; m->idx = idx;
    }
    return idx;
}

static int dx11_get_vs_slow(const rsx_state* st, u32 vtex_mask)
{
    if (!st || st->vp_ucode_bytes < 16) return -1;
    u32 start_slot = st->transform_program_start;
    u32 byte_off   = start_slot * 16u;
    if (byte_off >= st->vp_ucode_bytes) byte_off = 0;
    const u8* ucode = st->vp_ucode + byte_off;
    u32 max_bytes   = st->vp_ucode_bytes - byte_off;
    u32 n_instrs    = rsx_vp_program_size_instrs(ucode, max_bytes);
    if (n_instrs == 0) return -1;
    u32 prog_bytes  = n_instrs * 16u;

    u64 hash = fnv1a_64(ucode, prog_bytes, 0x56503131ULL ^ ((u64)start_slot << 32) ^ vtex_mask);
    for (u32 i = 0; i < s_d11.vs_count; i++) {
        if (s_d11.vs_cache[i].hash == hash && s_d11.vs_cache[i].vtex_mask == vtex_mask)
            return (int)i;
    }
    if (s_d11.vs_count >= DX11_MAX_VS_CACHE) return -1;

    const char* const cache_tag = dx11_vf_on() ? "vf" : "vs";
    ID3DBlob* blob = dx11_cache_load(cache_tag, hash);
    int uses_c03 = 0;
    if (!blob) {
        char* hlsl = (char*)malloc(262144);
        if (!hlsl) return -1;
        rsx_vp_set_branch_base(start_slot);
        int ni = rsx_vp_decompile_ex(ucode, prog_bytes, vtex_mask, hlsl, 262144);
        if (ni <= 0) { free(hlsl); return -1; }
        if (dx11_vf_on() && !dx11_vf_wrap_vs(hlsl, 262144)) { dx11_log("[D3D11] vertex fetch: program text not recognised\n"); free(hlsl); return -1; }
        uses_c03 = (strstr(hlsl, "vp_c[0]") != NULL || strstr(hlsl, "vp_c[1]") != NULL) ? 1 : 0;

        ID3DBlob* err = NULL;
        HRESULT hr = D3DCompile(hlsl, strlen(hlsl), "rsx_vp.hlsl", NULL, NULL,
                                "main", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &blob, &err);
        if (FAILED(hr) || !blob) {
            static int vs_err_logs = 0;
            s_d11_diag.vs_fail++;
            if (vs_err_logs++ < 8) {
                dx11_log("[D3D11] VP compile failed (hr=0x%08lX): %s\n",
                        (unsigned long)hr, err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?");
            }
            if (err) ID3D10Blob_Release(err);
            free(hlsl);
            return -1;
        }
        if (err) ID3D10Blob_Release(err);
        free(hlsl);
        dx11_cache_save(cache_tag, hash, blob);
    }

    dx11_ensure_vp_input_layout(blob);
    /* The DXBC input signature names its system values in ASCII: a program
     * with no vertex attributes reads SV_VertexID, which a merged draw would
     * renumber, so such a program is never merged. */
    int uses_vid = 0;
    {
        const char* b = (const char*)ID3D10Blob_GetBufferPointer(blob);
        size_t n = ID3D10Blob_GetBufferSize(blob);
        static const char k_vid[] = "SV_VertexID";
        for (size_t k = 0; k + sizeof(k_vid) - 1 <= n; k++)
            if (b[k] == 'S' && !memcmp(b + k, k_vid, sizeof(k_vid) - 1)) { uses_vid = 1; break; }
    }
    ID3D11VertexShader* vs = NULL;
    HRESULT hr = ID3D11Device_CreateVertexShader(
        s_d11.device,
        ID3D10Blob_GetBufferPointer(blob),
        ID3D10Blob_GetBufferSize(blob),
        NULL, &vs);
    ID3D10Blob_Release(blob);
    if (FAILED(hr) || !vs) return -1;

    u32 idx = s_d11.vs_count++;
    s_d11.vs_cache[idx].hash      = hash;
    s_d11.vs_cache[idx].vtex_mask = vtex_mask;
    s_d11.vs_cache[idx].uses_c03  = uses_c03;
    s_d11.vs_cache[idx].uses_vid  = uses_vid;
    s_d11.vs_cache[idx].vs        = vs;
    return (int)idx;
}

/* Every `a` in the malloc'd text replaced by `b`; frees the old text. */
static char* dx11_text_replace(char* text, const char* a, const char* b)
{
    const size_t la = strlen(a), lb = strlen(b);
    size_t hits = 0;
    for (char* q = text; (q = strstr(q, a)) != NULL; q += la) hits++;
    if (!hits) return text;
    char* o = (char*)malloc(strlen(text) + hits * (lb > la ? lb - la : 0u) + 1u);
    if (!o) return text;
    char *w = o, *q = text, *hit;
    while ((hit = strstr(q, a)) != NULL) {
        memcpy(w, q, (size_t)(hit - q)); w += hit - q;
        memcpy(w, b, lb); w += lb; q = hit + la;
    }
    strcpy(w, q); free(text);
    return o;
}

/* SET_SHADER_PACKER: colour writes are sRGB-encoded. Encoded in the program, like
 * the D3D12 backend, so blending works on the same values. Without it the whole
 * scene comes out almost black. Returns the new text (frees the old one). */
static char* dx11_fp_srgb_out(char* body)
{
    static const char k_fn[] = "float3 rsx_srgb(float3 c) { c = saturate(c); return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }\n";
    const size_t n = strlen(body);
    char* o = (char*)malloc(n + sizeof k_fn + 1024u);
    if (!o) return body;
    char* mn = strstr(body, "PSOutput main(PSInput input)");
    if (!mn) mn = strstr(body, "float4 main(PSInput input)");
    char* rt = NULL;
    for (char* q = body; (q = strstr(q, "return _out;")) != NULL; q++) rt = q;   /* the last one */
    const int single = !rt;
    static const char k_ret[] = "return (_o == _o) ? _o : (float4)0;";
    if (single) for (char* q = body; (q = strstr(q, k_ret)) != NULL; q++) rt = q;
    if (!mn || !rt || rt < mn) { free(o); dx11_log("[D3D11] sRGB output: program text not recognised\n"); return body; }
    size_t k = (size_t)(mn - body);
    memcpy(o, body, k);
    memcpy(o + k, k_fn, sizeof k_fn - 1u); k += sizeof k_fn - 1u;
    memcpy(o + k, mn, (size_t)(rt - mn)); k += (size_t)(rt - mn);
    if (!single) {
        for (u32 t = 0; t < 4u; t++) {
            char d[24]; snprintf(d, sizeof d, "_out.t%u = ", t);
            if (strstr(mn, d)) k += (size_t)sprintf(o + k, "_out.t%u.rgb = rsx_srgb(_out.t%u.rgb); ", t, t);
        }
    } else {
        k += (size_t)sprintf(o + k, "_o = (_o == _o) ? _o : (float4)0; _o.rgb = rsx_srgb(_o.rgb); return _o;");
        rt += sizeof k_ret - 1u;
    }
    memcpy(o + k, rt, n - (size_t)(rt - body) + 1u);
    free(body);
    return o;
}

/* HLSL of a fragment program, without the preamble. */
static char* dx11_ps_body(const u8* ucode, u32 bytes, u8 exp32, u32 cube_mask, u32 alpha_func, u32* const_count)
{
    char* body = NULL;
    u32 cap = 0;
    u32 cc = 0;
    int n = rsx_fp_decompile_alloc(ucode, bytes, (exp32 & 1u) ? 0x40u : 0u, cube_mask, 1, &body, &cap, &cc);
    if (n <= 0 || !body) { free(body); return NULL; }
    *const_count = cc;

    body = dx11_text_replace(body, "float4(input.position.xyz, 1.0 / input.position.w)",
                             "float4(input.position.xy * dx11_uv_scale[0].w, input.position.z, 1.0 / input.position.w)");
    cap = (u32)strlen(body) + 1u;
    if (exp32 & 2u) { body = dx11_fp_srgb_out(body); cap = (u32)strlen(body) + 1u; }
    if (alpha_func >= 0x200u && alpha_func <= 0x206u) {
        /* Grow buffer slightly so alpha test insertion always fits */
        u32 need = (u32)strlen(body) + 1024u;
        if (need > cap) {
            char* nb = (char*)realloc(body, need);
            if (nb) { body = nb; cap = need; }
        }
        rsx_fp_apply_alpha_test_buffered(body, cap, alpha_func);
    }

    for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++) for (u32 f = 0; f < 2u; f++) {   /* plain 2D fetches go through dx11_s2d */
        char a[80], b[80];
        if (f) snprintf(a, sizeof a, "rsx_tex%u.Sample(rsx_samp[%u], RSX_ADDR(", u, u);
        else   snprintf(a, sizeof a, "rsx_tex[%u].Sample(rsx_samp[%u], RSX_ADDR(", u, u);
        if (f) snprintf(b, sizeof b, "dx11_s2d(rsx_tex%u, rsx_samp[%u], %u, RSX_ADDR(", u, u, u);
        else   snprintf(b, sizeof b, "dx11_s2d(rsx_tex[%u], rsx_samp[%u], %u, RSX_ADDR(", u, u, u);
        body = dx11_text_replace(body, a, b);
    }
    return body;
}

static int dx11_get_ps(const u8* ucode, u32 bytes, u8 exp32, u32 cube_mask, u32 alpha_func)
{
    if (!ucode || bytes < 16) return -1;
    u64 sh = rsx_fp_structural_hash(ucode, bytes, 0x46503131ULL);
    if (sh == 0) return -1;

    for (u32 i = 0; i < s_d11.ps_count; i++) {
        DX11PSEntry* e = &s_d11.ps_cache[i];
        if (e->hash == sh && e->exp32 == exp32 && e->cube_mask == cube_mask && e->alpha_func == alpha_func)
            return (int)i;
    }
    if (s_d11.ps_count >= DX11_MAX_PS_CACHE) return -1;

    u64 disk_hash = sh ^ ((u64)exp32 << 56) ^ ((u64)cube_mask << 32) ^ ((u64)alpha_func << 16) ^ 0x5B02u; /* last term: version of the generated text */
    u32 const_count = 0;
    rsx_fp_program_info(ucode, bytes, &const_count);

    ID3DBlob* blob = dx11_cache_load("ps", disk_hash);
    if (!blob) {
        char* body = dx11_ps_body(ucode, bytes, exp32, cube_mask, alpha_func, &const_count);
        if (!body) return -1;
        const size_t gen_len = strlen(k_fp_generic_hlsl), pre_len = gen_len + strlen(k_fp_preamble_hlsl);
        size_t body_len = strlen(body);
        char* full = (char*)malloc(pre_len + body_len + 1);
        if (!full) { free(body); return -1; }
        memcpy(full, k_fp_generic_hlsl, gen_len);
        memcpy(full + gen_len, k_fp_preamble_hlsl, pre_len - gen_len);
        memcpy(full + pre_len, body, body_len + 1);
        free(body);

        if (getenv("CV_DX11_DUMP")) {   /* write each program's HLSL */
            char dn[96]; snprintf(dn, sizeof dn, "shader_cache/dx11/ps_%u_%016llx.hlsl", bytes, (unsigned long long)disk_hash);
            FILE* df = fopen(dn, "wb"); if (df) { fwrite(full, 1, pre_len + body_len, df); fclose(df); }
        }
        ID3DBlob* err = NULL;
        HRESULT hr = D3DCompile(full, pre_len + body_len, "rsx_fp.hlsl", NULL, NULL,
                                "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &blob, &err);
        if (FAILED(hr) || !blob) {
            static int ps_err_logs = 0;
            s_d11_diag.ps_fail++;
            if (ps_err_logs++ < 8) {
                dx11_log("[D3D11] FP compile failed (hr=0x%08lX): %s\n",
                        (unsigned long)hr, err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?");
            }
            if (err) ID3D10Blob_Release(err);
            free(full);
            return -1;
        }
        if (err) ID3D10Blob_Release(err);
        free(full);
        dx11_cache_save("ps", disk_hash, blob);
    }

    ID3D11PixelShader* ps = NULL;
    HRESULT hr = ID3D11Device_CreatePixelShader(
        s_d11.device,
        ID3D10Blob_GetBufferPointer(blob),
        ID3D10Blob_GetBufferSize(blob),
        NULL, &ps);
    ID3D10Blob_Release(blob);
    if (FAILED(hr) || !ps) return -1;

    u32 idx = s_d11.ps_count++;
    s_d11.ps_cache[idx].hash        = sh;
    s_d11.ps_cache[idx].cube_mask   = cube_mask;
    s_d11.ps_cache[idx].alpha_func  = alpha_func;
    s_d11.ps_cache[idx].exp32       = exp32;
    s_d11.ps_cache[idx].const_count = const_count;
    s_d11.ps_cache[idx].ps          = ps;
    s_d11.ps_cache[idx].disk_hash   = disk_hash;
    return (int)idx;
}

/* Specialised pixel programs: the same text with the texture units' channel
 * order and gamma written in as constants. Made by a low-priority thread and
 * kept in the shader cache; until one is ready the general program draws the
 * same picture. CV_DX11_SPEC=0 turns them off. */
#define DX11_SPEC_MAX 4096u
typedef struct DX11Spec { u64 key; char* text; ID3D11PixelShader* volatile ps; } DX11Spec;
static DX11Spec      s_spec[DX11_SPEC_MAX];
static u32           s_spec_count, s_spec_q[DX11_SPEC_MAX];
static volatile LONG s_spec_put, s_spec_done, s_spec_stop;
static HANDLE        s_spec_sem, s_spec_thread;

static DWORD WINAPI dx11_spec_worker(LPVOID arg)
{
    (void)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        WaitForSingleObject(s_spec_sem, INFINITE);
        if (s_spec_stop) return 0;
        DX11Spec* e = &s_spec[s_spec_q[s_spec_done]];
        ID3DBlob* blob = dx11_cache_load("psx", e->key);
        if (!blob) {
            ID3DBlob* err = NULL;
            if (FAILED(D3DCompile(e->text, strlen(e->text), "rsx_fpx.hlsl", NULL, NULL, "main", "ps_5_0",
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err))) {
                static int n = 0;
                if (n++ < 4) dx11_log("[D3D11] specialised FP failed: %s\n", err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?");
                blob = NULL;
            }
            if (err) ID3D10Blob_Release(err);
            dx11_cache_save("psx", e->key, blob);
        }
        if (blob) {
            ID3D11PixelShader* ps = NULL;
            if (SUCCEEDED(ID3D11Device_CreatePixelShader(s_d11.device, ID3D10Blob_GetBufferPointer(blob),
                                                         ID3D10Blob_GetBufferSize(blob), NULL, &ps)))
                InterlockedExchangePointer((PVOID volatile*)&e->ps, ps);
            ID3D10Blob_Release(blob);
        }
        free(e->text); e->text = NULL;
        InterlockedIncrement(&s_spec_done);
    }
}

/* The program for this draw: specialised when ready, else the general one. */
static ID3D11PixelShader* dx11_spec_ps(int ps_idx, const DX11TexMetaCB* m, const u8* ucode, u32 bytes)
{
    DX11PSEntry* p = &s_d11.ps_cache[ps_idx];
    static int on = -1;
    if (on < 0) { const char* e = getenv("CV_DX11_SPEC"); on = !(e && *e == '0'); }
    if (!on) return p->ps;
    if (!p->body) {
        u32 cc = 0;
        p->body = dx11_ps_body(ucode, bytes, p->exp32, p->cube_mask, p->alpha_func, &cc);
        if (!p->body) return p->ps;
        for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++) {
            char t[24]; snprintf(t, sizeof t, "RSX_TEXOUT(%u,", u);
            if (strstr(p->body, t)) p->units |= 1u << u;
        }
    }
    if (!p->units) return p->ps;
    u64 key = p->disk_hash;
    for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++) if (p->units >> u & 1u) {
        const u32 v = m->remap[u][0] | m->remap[u][1] << 4 | m->remap[u][2] << 8 | m->remap[u][3] << 12 | (u32)m->uv_scale[u][2] << 16 | u << 24;
        key = (key ^ v) * 0x9E3779B97F4A7C15ull; key ^= key >> 29;
    }
    u32 h = (u32)key & (DX11_SPEC_MAX - 1u);
    while (s_spec[h].key && s_spec[h].key != key) h = (h + 1u) & (DX11_SPEC_MAX - 1u);
    if (s_spec[h].key) { ID3D11PixelShader* ps = s_spec[h].ps; return ps ? ps : p->ps; }
    if (s_spec_count >= DX11_SPEC_MAX * 3u / 4u) return p->ps;
    if (!s_spec_thread) {
        s_spec_sem = CreateSemaphoreA(NULL, 0, 0x7FFFFFFF, NULL);
        s_spec_thread = CreateThread(NULL, 0, dx11_spec_worker, NULL, 0, NULL);
        if (!s_spec_thread) { on = 0; return p->ps; }
    }
    const size_t cap = 2600u + strlen(k_fp_preamble_hlsl) + strlen(p->body);
    char* t = (char*)malloc(cap);
    if (!t) return p->ps;
    size_t o = (size_t)snprintf(t, cap, "cbuffer DX11TexMeta : register(b2) {\n    uint4  dx11_remap_cb[16];\n    float4 dx11_uv_scale[16];\n};\n"
                                        "static const uint4 dx11_remap[16] = {");
    for (u32 u = 0; u < 16u; u++) {
        const int used = u < DX11_FP_TEX_UNITS && (p->units >> u & 1u);
        o += (size_t)snprintf(t + o, cap - o, "%suint4(%u,%u,%u,%u)", u ? "," : "", used ? m->remap[u][0] : 0u, used ? m->remap[u][1] : 1u,
                              used ? m->remap[u][2] : 2u, used ? m->remap[u][3] : 3u);
    }
    o += (size_t)snprintf(t + o, cap - o, "};\nstatic const uint dx11_flags[16] = {");
    for (u32 u = 0; u < 16u; u++)
        o += (size_t)snprintf(t + o, cap - o, "%s%u", u ? "," : "", u < DX11_FP_TEX_UNITS && (p->units >> u & 1u) ? (u32)m->uv_scale[u][2] : 0u);
    snprintf(t + o, cap - o, "};\n#define DX11_FLAGS(u) dx11_flags[u]\n%s%s", k_fp_preamble_hlsl, p->body);
    s_spec[h].text = t; s_spec[h].key = key; s_spec_count++;
    s_spec_q[s_spec_put++] = h;
    ReleaseSemaphore(s_spec_sem, 1, NULL);
    return p->ps;
}

/* ---------------------------------------------------------------------------
 * Offscreen Render Targets & Depth Pool
 * -----------------------------------------------------------------------*/
static DXGI_FORMAT dx11_surface_dxgi(u32 surface_format)
{
    switch (surface_format & 0x1Fu) {
    case 0x05: /* R5G6B5 */
    case 0x08: /* A8R8G8B8 */
    case 0x07: /* X8R8G8B8_O8R8G8B8 */
    case 0x09: /* B8 */
    case 0x0A: /* G8B8 */
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    case 0x0B: /* F_W16Z16Y16X16 */
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case 0x0C: /* F_W32Z32Y32X32 */
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case 0x0D: /* F_X32 */
        return DXGI_FORMAT_R32_FLOAT;
    default:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    }
}

/* Offscreen surfaces are keyed on address AND size (like the D3D12 backend):
 * Code Veronica binds one address at several sizes in a frame (1280x720 depth,
 * then 640x360 / 320x180 bloom passes on it). One surface per address was
 * destroyed and recreated at every size change, so each pass lost the image
 * the previous one had drawn. */
static u64 s_d11_rt_clock;
static u64 s_d11_write_clock;   /* which of a colour and a depth surface at one address is newer */

/* The slot for this address at exactly w x h, else the most recently used slot
 * at the address (w/h 0 = any size). */
static DX11OffRT* dx11_find_off_rt_sz(u32 off, u32 w, u32 h)
{
    if (!off) return NULL;
    DX11OffRT* best = NULL;
    for (u32 i = 0; i < s_d11.off_rt_count; i++) {
        DX11OffRT* r = &s_d11.off_rts[i];
        if (r->off != off || !r->tex) continue;
        if (w && h && r->w == w && r->h == h) { r->last_used = ++s_d11_rt_clock; return r; }
        if (!best || r->last_used > best->last_used) best = r;
    }
    return best;
}

static DX11OffRT* dx11_find_off_rt(u32 off)
{
    return dx11_find_off_rt_sz(off, 0, 0);
}

static void dx11_release_off_rt(DX11OffRT* slot)
{
    if (slot->rtv)    { ID3D11RenderTargetView_Release(slot->rtv); slot->rtv = NULL; }
    if (slot->srv)    { ID3D11ShaderResourceView_Release(slot->srv); slot->srv = NULL; }
    if (slot->tex)    { ID3D11Texture2D_Release(slot->tex); slot->tex = NULL; }
    if (slot->fb_srv) { ID3D11ShaderResourceView_Release(slot->fb_srv); slot->fb_srv = NULL; }
    if (slot->fb_tex) { ID3D11Texture2D_Release(slot->fb_tex); slot->fb_tex = NULL; }
    if (slot->pair_srv) { ID3D11ShaderResourceView_Release(slot->pair_srv); slot->pair_srv = NULL; }
    if (slot->pair_rtv) { ID3D11RenderTargetView_Release(slot->pair_rtv); slot->pair_rtv = NULL; }
    if (slot->pair_tex) { ID3D11Texture2D_Release(slot->pair_tex); slot->pair_tex = NULL; }
    slot->pair_ok = 0; slot->written = 0;
}

/* Internal resolution of an offscreen surface, the D3D12 backend's rs_for: the
 * scene follows the resolution setting, the small surfaces (exposure, bloom
 * tail) keep the guest's size. Everything recorded stays in guest pixels. */
static float dx11_rs_for(u32 w, u32 h) { return (u64)w * h > 16384u ? s_d11.res_scale : 1.0f; }
static u32   dx11_rs_px(u32 v, float sc) { return sc == 1.0f ? v : (u32)((float)v * sc + 0.5f); }

static DX11OffRT* dx11_get_off_rt(u32 off, u32 w, u32 h, u32 surface_format)
{
    if (!off) return NULL;
    if (w < 1) w = s_d11.guest_w;
    if (h < 1) h = s_d11.guest_h;
    if (w > 2048) w = 2048;
    if (h > 2048) h = 2048;
    DXGI_FORMAT fmt = dx11_surface_dxgi(surface_format);

    DX11OffRT* slot = NULL;
    for (u32 i = 0; i < s_d11.off_rt_count; i++) {
        DX11OffRT* r = &s_d11.off_rts[i];
        if (r->off == off && r->tex && r->w == w && r->h == h && r->dxgi == fmt) {
            r->last_used = ++s_d11_rt_clock;
            return r;
        }
    }
    if (s_d11.off_rt_count < DX11_MAX_OFF_RTS) {
        slot = &s_d11.off_rts[s_d11.off_rt_count++];
    } else {
        /* Table full: recycle the least recently used surface. */
        slot = &s_d11.off_rts[0];
        for (u32 i = 1; i < s_d11.off_rt_count; i++)
            if (s_d11.off_rts[i].last_used < slot->last_used) slot = &s_d11.off_rts[i];
    }

    dx11_release_off_rt(slot);
    slot->last_used = ++s_d11_rt_clock;

    slot->sc = dx11_rs_for(w, h);
    slot->pw = dx11_rs_px(w, slot->sc);
    slot->ph = dx11_rs_px(h, slot->sc);
    D3D11_TEXTURE2D_DESC td = {0};
    td.Width            = slot->pw;
    td.Height           = slot->ph;
    td.MipLevels        = 1;
    td.ArraySize        = 1;
    td.Format           = fmt;
    td.SampleDesc.Count = 1;
    td.Usage            = D3D11_USAGE_DEFAULT;
    td.BindFlags        = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &slot->tex))) return NULL;
    if (FAILED(ID3D11Device_CreateRenderTargetView(s_d11.device, (ID3D11Resource*)slot->tex, NULL, &slot->rtv))) return NULL;
    if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)slot->tex, NULL, &slot->srv))) return NULL;
    slot->off  = off;
    slot->w    = w;
    slot->h    = h;
    slot->dxgi = fmt;
    return slot;
}

static DX11OffDS* dx11_find_off_ds(u32 off)
{
    if (!off) return NULL;
    DX11OffDS* best = NULL;
    for (u32 i = 0; i < s_d11.off_ds_count; i++) {
        DX11OffDS* z = &s_d11.off_ds[i];
        if (z->off == off && z->tex && (!best || z->written > best->written)) best = z;
    }
    return best;
}

static void dx11_release_off_ds(DX11OffDS* z)
{
    if (z->dsv) ID3D11DepthStencilView_Release(z->dsv);
    if (z->srv) ID3D11ShaderResourceView_Release(z->srv);
    if (z->tex) ID3D11Texture2D_Release(z->tex);
    if (z->bytes_srv) ID3D11ShaderResourceView_Release(z->bytes_srv);
    if (z->bytes_rtv) ID3D11RenderTargetView_Release(z->bytes_rtv);
    if (z->bytes_tex) ID3D11Texture2D_Release(z->bytes_tex);
    memset(z, 0, sizeof *z);
}

static DX11OffDS* dx11_get_off_ds(u32 off, u32 w, u32 h)
{
    if (!off) return NULL;
    if (w < 1) w = s_d11.guest_w;
    if (h < 1) h = s_d11.guest_h;
    if (w > 2048) w = 2048;
    if (h > 2048) h = 2048;

    /* Keyed on address and size, like the colour surfaces: the half-size bloom
     * passes bind the scene's depth address and must not throw its depth away. */
    DX11OffDS* slot = NULL;
    for (u32 i = 0; i < s_d11.off_ds_count; i++) {
        DX11OffDS* z = &s_d11.off_ds[i];
        if (z->off == off && z->tex && z->w == w && z->h == h) { z->last_used = ++s_d11_rt_clock; return z; }
    }
    if (s_d11.off_ds_count < DX11_MAX_OFF_DS) slot = &s_d11.off_ds[s_d11.off_ds_count++];
    else {
        slot = &s_d11.off_ds[0];
        for (u32 i = 1; i < s_d11.off_ds_count; i++) if (s_d11.off_ds[i].last_used < slot->last_used) slot = &s_d11.off_ds[i];
    }
    dx11_release_off_ds(slot);
    slot->last_used = ++s_d11_rt_clock;

    D3D11_TEXTURE2D_DESC dd = {0};
    slot->pw = dx11_rs_px(w, dx11_rs_for(w, h));
    slot->ph = dx11_rs_px(h, dx11_rs_for(w, h));
    dd.Width            = slot->pw;
    dd.Height           = slot->ph;
    dd.MipLevels        = 1;
    dd.ArraySize        = 1;
    dd.Format           = DXGI_FORMAT_R24G8_TYPELESS;
    dd.SampleDesc.Count = 1;
    dd.Usage            = D3D11_USAGE_DEFAULT;
    dd.BindFlags        = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &dd, NULL, &slot->tex))) return NULL;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {0};
    dsvd.Format        = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(ID3D11Device_CreateDepthStencilView(s_d11.device, (ID3D11Resource*)slot->tex, &dsvd, &slot->dsv))) return NULL;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {0};
    srvd.Format              = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    srvd.ViewDimension       = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)slot->tex, &srvd, &slot->srv);

    slot->off = off;
    slot->w   = w;
    slot->h   = h;
    return slot;
}

/* ---------------------------------------------------------------------------
 * Texture Upload & Caching
 * -----------------------------------------------------------------------*/
static DXGI_FORMAT dx11_texfmt_to_dxgi(rsx_texfmt f)
{
    switch (f) {
    case RSX_TEXFMT_R8:            return DXGI_FORMAT_R8_UNORM;
    case RSX_TEXFMT_R8G8:          return DXGI_FORMAT_R8G8_UNORM;
    case RSX_TEXFMT_R8G8B8A8:      return DXGI_FORMAT_R8G8B8A8_UNORM;
    case RSX_TEXFMT_BC1:           return DXGI_FORMAT_BC1_UNORM;
    case RSX_TEXFMT_BC2:           return DXGI_FORMAT_BC2_UNORM;
    case RSX_TEXFMT_BC3:           return DXGI_FORMAT_BC3_UNORM;
    case RSX_TEXFMT_R16:           return DXGI_FORMAT_R16_UNORM;
    case RSX_TEXFMT_R16G16:        return DXGI_FORMAT_R16G16_UNORM;
    case RSX_TEXFMT_R16G16F:       return DXGI_FORMAT_R16G16_FLOAT;
    case RSX_TEXFMT_R16G16B16A16F: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case RSX_TEXFMT_R32F:          return DXGI_FORMAT_R32_FLOAT;
    case RSX_TEXFMT_R32G32B32A32F: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    default:                       return DXGI_FORMAT_R8G8B8A8_UNORM;
    }
}

static u64 dx11_sample_tex_hash(const u8* src, u32 bytes)
{
    if (!src || !bytes) return 0;
    u64 h = 14695981039346656037ULL ^ bytes;
    if (bytes <= 512u) {
        return fnv1a_64(src, bytes, h);
    }
    /* Fast strided sample (first 64B, middle 64B, last 64B, + 16 probes) to detect
     * dynamic textures like Bink FMV planes and fonts without hashing megabytes. */
    h = fnv1a_64(src, 64, h);
    h = fnv1a_64(src + (bytes >> 1) - 32, 64, h);
    h = fnv1a_64(src + bytes - 64, 64, h);
    u32 step = bytes / 16u;
    for (u32 i = 1; i < 16; i++) {
        u32 w = 0;
        memcpy(&w, src + i * step, 4);
        h ^= w;
        h *= 1099511628211ULL;
    }
    return h;
}

/* The colour surface the render loop currently has bound (NULL = scene target),
 * and whether the last texture lookup had to answer with a snapshot of it. */
static DX11OffRT* s_d11_bound_rt0;
static int        s_d11_fb_hit;

/* A draw that samples the surface it is also rendering to (a post-process pass
 * reading the previous image): D3D11 forbids the same texture as SRV and RTV, so
 * sample a snapshot taken now (the D3D12 backend does the same: "feedback copy"). */
static ID3D11ShaderResourceView* dx11_feedback_srv(DX11OffRT* ort)
{
    if (!ort->fb_tex) {
        D3D11_TEXTURE2D_DESC td = {0};
        td.Width = ort->pw; td.Height = ort->ph; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = ort->dxgi; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &ort->fb_tex)) || !ort->fb_tex) return NULL;
        if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)ort->fb_tex, NULL, &ort->fb_srv))) {
            ID3D11Texture2D_Release(ort->fb_tex); ort->fb_tex = NULL;
            return NULL;
        }
    }
    ID3D11DeviceContext_CopyResource(s_d11.ctx, (ID3D11Resource*)ort->fb_tex, (ID3D11Resource*)ort->tex);
    s_d11_fb_hit = 1;
    return ort->fb_srv;
}

/* The offscreen surface behind a Y16_X16 read of a colour target, if that is what this unit does. */
static DX11OffRT* dx11_pair_source(const DX11TexBind* tb)
{
    if (!tb->set || tb->cube || !tb->raw || (tb->fmt & 0x9Fu) != 0x95u) return NULL;
    DX11OffRT* r = dx11_find_off_rt_sz(tb->raw, tb->w, tb->h);
    if (r && tb->h <= 4 && r->h > 4) r = NULL;
    return r && r->srv ? r : NULL;
}

/* Whole-surface conversions, texel for texel: 0 = byte pairs to R16G16_UNORM,
 * 1 = depth to the guest's bytes. Changes the bound state. */
static int dx11_convert(int kind, ID3D11ShaderResourceView* src, ID3D11RenderTargetView* dst, u32 w, u32 h)
{
    static ID3D11VertexShader* vs; static ID3D11PixelShader* ps[2]; static int state;
    if (!state) {
        state = -1;
        static const char* v = "float4 main(uint i : SV_VertexID) : SV_Position { return float4(i == 1u ? 3.0 : -1.0, i == 2u ? -3.0 : 1.0, 0.0, 1.0); }";
        static const char* f[2] = {
            "Texture2D t : register(t0); float4 main(float4 p : SV_Position) : SV_Target {"
            " float4 b = round(t.Load(int3(p.xy, 0)) * 255.0);"
            " return float4(float2(b.a * 256.0 + b.r, b.g * 256.0 + b.b) / 65535.0, 0.0, 1.0); }",
            /* D24S8 bytes high,mid,low,stencil are the texture's A,R,G,B (the D3D12 backend's zconv) */
            "Texture2D<float> t : register(t0); float4 main(float4 p : SV_Position) : SV_Target {"
            " uint d = (uint)round(saturate(t.Load(int3(p.xy, 0))) * 16777215.0);"
            " return float4((d >> 8) & 255u, d & 255u, 0u, (d >> 16) & 255u) / 255.0; }" };
        ID3DBlob* b = NULL;
        if (SUCCEEDED(D3DCompile(v, strlen(v), "conv_vs", NULL, NULL, "main", "vs_5_0", 0, 0, &b, NULL))) {
            ID3D11Device_CreateVertexShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &vs);
            ID3D10Blob_Release(b); b = NULL;
        }
        for (int i = 0; i < 2; i++) if (SUCCEEDED(D3DCompile(f[i], strlen(f[i]), "conv_ps", NULL, NULL, "main", "ps_5_0", 0, 0, &b, NULL))) {
            ID3D11Device_CreatePixelShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &ps[i]);
            ID3D10Blob_Release(b); b = NULL;
        }
        if (vs && ps[0] && ps[1]) state = 1;
    }
    if (state < 0 || !src || !dst) return 0;
    static ID3D11ShaderResourceView* none[16];
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 16, none);
    ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &dst, NULL);
    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, &vp);
    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_d11.ctx, vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_d11.ctx, ps[kind], NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, &src);
    ID3D11DeviceContext_RSSetState(s_d11.ctx, s_d11.nocull_rs);
    ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, s_d11.nodst_ds, 0);
    ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, s_d11.noblend_bs, NULL, 0xFFFFFFFFu);
    ID3D11DeviceContext_Draw(s_d11.ctx, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, none);
    return 1;
}

/* The depth surface behind a texture read, when its depth is what was written
 * last at that address. */
static DX11OffDS* dx11_depth_source(const DX11TexBind* tb)
{
    if (!tb->set || tb->cube || !tb->raw || tb->h <= 4) return NULL;
    DX11OffDS* z = dx11_find_off_ds(tb->raw);
    if (!z || !z->written) return NULL;
    for (u32 i = 0; i < s_d11.off_rt_count; i++)
        if (s_d11.off_rts[i].off == tb->raw && s_d11.off_rts[i].tex && s_d11.off_rts[i].written > z->written) return NULL;
    return z;
}

/* Code Veronica binds its depth buffer as an A8R8G8B8 texture and rebuilds the
 * distance from the bytes (fog, water, depth of field). Reading the depth view
 * itself put the depth in red alone: the distance came out wrong and the depth
 * of field blurred the whole picture. */
static int dx11_depth_bytes(DX11OffDS* z)
{
    if (!z->bytes_tex) {
        D3D11_TEXTURE2D_DESC td = {0};
        td.Width = z->pw; td.Height = z->ph; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &z->bytes_tex))) { z->bytes_tex = NULL; return 0; }
        ID3D11Device_CreateRenderTargetView(s_d11.device, (ID3D11Resource*)z->bytes_tex, NULL, &z->bytes_rtv);
        ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)z->bytes_tex, NULL, &z->bytes_srv);
    }
    if (!z->bytes_srv || !dx11_convert(1, z->srv, z->bytes_rtv, z->pw, z->ph)) return 0;
    z->bytes_ok = 1;
    { static int n = 0; if (n++ < 3) dx11_log("[D3D11] depth %08X %ux%u read as a texture: converted to bytes\n", z->off, z->w, z->h); }
    return 1;
}

/* Decode a surface's byte pairs once into a real R16G16_UNORM texture, which the
 * hardware filters in one fetch; decoding inside every fetch takes four loads.
 * Code Veronica's shadow blur and lighter do this over whole 1024x1024 maps.
 * Changes the bound state: the caller rebinds everything. CV_DX11_PAIR=0: off. */
static int dx11_pair_decode(DX11OffRT* r)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("CV_DX11_PAIR"); on = !(e && *e == '0'); }
    if (!on || r->dxgi != DXGI_FORMAT_R8G8B8A8_UNORM) return 0;
    if (!r->pair_tex) {
        D3D11_TEXTURE2D_DESC td = {0};
        td.Width = r->pw; td.Height = r->ph; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R16G16_UNORM; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &r->pair_tex))) { r->pair_tex = NULL; return 0; }
        ID3D11Device_CreateRenderTargetView(s_d11.device, (ID3D11Resource*)r->pair_tex, NULL, &r->pair_rtv);
        ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)r->pair_tex, NULL, &r->pair_srv);
    }
    if (!r->pair_rtv || !r->pair_srv) return 0;
    if (!dx11_convert(0, r->srv, r->pair_rtv, r->pw, r->ph)) return 0;
    r->pair_ok = 1;
    return 1;
}

static ID3D11ShaderResourceView* dx11_get_texture_srv(const DX11TexBind* tb, u32 bound_rt_off)
{
    if (!tb || !tb->set || tb->w == 0 || tb->h == 0)
        return (tb && tb->cube) ? s_d11.dummy_cube_srv : s_d11.dummy_2d_srv;

    /* 1. Check if this texture offset matches an Offscreen RT or Depth surface */
    if (tb->raw != 0) {
        DX11OffDS* zs = dx11_depth_source(tb);
        if (zs && zs->bytes_ok) return zs->bytes_srv;
        DX11OffRT* ort = dx11_find_off_rt_sz(tb->raw, tb->w, tb->h);
        /* A strip-shaped texture (a 1024x1 colour-grade table the CPU writes) over a
         * full-size surface is not that surface: read it from guest memory. */
        if (ort && tb->h <= 4 && ort->h > 4) ort = NULL;
        if (ort && ort->srv) {
            if (ort == s_d11_bound_rt0) {
                ID3D11ShaderResourceView* fb = dx11_feedback_srv(ort);
                if (fb) return fb;
                return s_d11.dummy_2d_srv;
            }
            return ort->srv;
        }
    }
    if (tb->raw != 0 && tb->raw != bound_rt_off) {
        DX11OffDS* ods = dx11_find_off_ds(tb->raw);
        if (ods && ods->srv) return ods->srv;
    }

    if (!vm_base || tb->ea == 0 || tb->ea == 0xFFFFFFFFu || tb->ea >= 0xF0000000u)
        return tb->cube ? s_d11.dummy_cube_srv : s_d11.dummy_2d_srv;

    rsx_tex_level levels[RSX_MAX_TEXTURE_LEVELS];
    /* The guest's mip chain follows the D3D12 backend's rule: RSX_TEX_MIPS=1, and
     * only 2D swizzled or compressed textures. Using every chain made faces and
     * slanted walls softer than the other renderer. */
    static int mips_on = -1;
    if (mips_on < 0) { const char* e = getenv("RSX_TEX_MIPS"); mips_on = e && *e == '1'; e = getenv("CV_DX11_MIPS"); if (e && *e) mips_on = *e == '1'; }
    const u32 mbase = tb->fmt & 0x9Fu;
    const int chain = mips_on && !tb->cube && tb->mips > 1u && (!(tb->fmt & 0x20u) || (mbase >= 0x86u && mbase <= 0x88u));
    u32 nlevels = rsx_texture_mip_chain(tb->fmt, tb->w, tb->h, chain ? tb->mips : 1u, tb->pitch, levels);
    if (nlevels == 0) return tb->cube ? s_d11.dummy_cube_srv : s_d11.dummy_2d_srv;

    const u8* src = vm_base + tb->ea;
    u64 chash = dx11_sample_tex_hash(src, levels[0].tl.face_bytes);

    /* 2. Lookup in texture cache */
    DX11TexEntry* slot = NULL;
    DX11TexEntry* oldest = NULL;
    for (u32 i = 0; i < s_d11.tex_count; i++) {
        DX11TexEntry* e = &s_d11.tex_cache[i];
        if (e->ea == tb->ea && e->w == tb->w && e->h == tb->h &&
            e->fmt == tb->fmt && e->cube == tb->cube && e->mips == nlevels) {
            if (e->content_hash == chash && e->srv) {
                e->last_used_frame = s_d11.frame_num;
                return e->srv;
            }
            slot = e;
            break;
        }
        if (!oldest || e->last_used_frame < oldest->last_used_frame)
            oldest = e;
    }

    if (!slot) {
        if (s_d11.tex_count < DX11_MAX_TEX_CACHE) {
            slot = &s_d11.tex_cache[s_d11.tex_count++];
            memset(slot, 0, sizeof(*slot));
        } else {
            slot = oldest ? oldest : &s_d11.tex_cache[0];
        }
    }

    DXGI_FORMAT dxgi = dx11_texfmt_to_dxgi(levels[0].tl.fmt);
    u32 faces = tb->cube ? 6u : 1u;
    u32 face_stride = tb->cube
        ? rsx_texture_cube_face_stride(tb->fmt, tb->w, tb->h, tb->mips ? tb->mips : 1u, tb->pitch)   /* all the guest's levels, not only those used */
        : 0u;

    /* For BC formats, D3D11 requires width/height of mip 0 to be >= 4 (or multiples of 4) */
    u32 tex_w = tb->w;
    u32 tex_h = tb->h;
    if (levels[0].tl.compressed) {
        if (tex_w < 4) tex_w = 4;
        if (tex_h < 4) tex_h = 4;
        tex_w = (tex_w + 3u) & ~3u;
        tex_h = (tex_h + 3u) & ~3u;
        /* Cap mip chain if non-power-of-two compressed dims would misalign */
        if ((tb->w & 3u) || (tb->h & 3u)) nlevels = 1;
    }

    int can_reuse = (slot->tex != NULL && slot->srv != NULL &&
                     slot->w == tb->w && slot->h == tb->h &&
                     slot->fmt == tb->fmt && slot->cube == tb->cube &&
                     slot->mips == nlevels);

    if (!can_reuse) {
        if (slot->srv) { ID3D11ShaderResourceView_Release(slot->srv); slot->srv = NULL; }
        if (slot->tex) { ID3D11Texture2D_Release(slot->tex); slot->tex = NULL; }

        D3D11_TEXTURE2D_DESC td = {0};
        td.Width            = tex_w;
        td.Height           = tex_h;
        td.MipLevels        = nlevels;
        td.ArraySize        = faces;
        td.Format           = dxgi;
        td.SampleDesc.Count = 1;
        td.Usage            = D3D11_USAGE_DEFAULT;
        td.BindFlags        = D3D11_BIND_SHADER_RESOURCE;
        td.MiscFlags        = tb->cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;

        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &slot->tex)) || !slot->tex)
            return tb->cube ? s_d11.dummy_cube_srv : s_d11.dummy_2d_srv;

        D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {0};
        srvd.Format = dxgi;
        if (tb->cube) {
            srvd.ViewDimension               = D3D11_SRV_DIMENSION_TEXTURECUBE;
            srvd.TextureCube.MostDetailedMip = 0;
            srvd.TextureCube.MipLevels       = nlevels;
        } else {
            srvd.ViewDimension             = D3D11_SRV_DIMENSION_TEXTURE2D;
            srvd.Texture2D.MostDetailedMip = 0;
            srvd.Texture2D.MipLevels       = nlevels;
        }
        if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)slot->tex, &srvd, &slot->srv)) || !slot->srv) {
            ID3D11Texture2D_Release(slot->tex);
            slot->tex = NULL;
            return tb->cube ? s_d11.dummy_cube_srv : s_d11.dummy_2d_srv;
        }
    }

    int argb_rgba = rsx_texture_argb_is_rgba();
    /* Reusable scratch buffer for decoding each mip level */
    static u8* s_tex_scratch = NULL;
    static u32 s_tex_scratch_cap = 0;

    for (u32 f = 0; f < faces; f++) {
        const u8* face_src = src + (size_t)f * face_stride;
        for (u32 m = 0; m < nlevels; m++) {
            const rsx_tex_level* lv = &levels[m];
            u32 row_pitch = lv->tl.dst_row_bytes;
            u32 need = row_pitch * lv->tl.rows;
            if (need == 0) continue;
            if (need > s_tex_scratch_cap) {
                u8* nb = (u8*)realloc(s_tex_scratch, need);
                if (!nb) continue;
                s_tex_scratch = nb;
                s_tex_scratch_cap = need;
            }
            rsx_texture_decode(s_tex_scratch, row_pitch, face_src + lv->offset,
                               lv->w, lv->h, &lv->tl, argb_rgba);
            UINT sub = m + f * nlevels;
            ID3D11DeviceContext_UpdateSubresource(s_d11.ctx, (ID3D11Resource*)slot->tex, sub,
                                                  NULL, s_tex_scratch, row_pitch, need);
        }
    }

    slot->ea              = tb->ea;
    slot->raw             = tb->raw;
    slot->w               = tb->w;
    slot->h               = tb->h;
    slot->fmt             = tb->fmt;
    slot->mips            = nlevels;
    slot->pitch           = tb->pitch;
    slot->cube            = tb->cube;
    slot->content_hash    = chash;
    slot->last_used_frame = s_d11.frame_num;
    return slot->srv;
}

/* ---------------------------------------------------------------------------
 * Frame Recording Helpers (FP snapshot, VCB pool, RT detection, Vertex fetch)
 * -----------------------------------------------------------------------*/
static void dx11_fp_snapshot(DX11DrawRecord* dr)
{
    dr->fp_snap  = 0;
    dr->fp_bytes = 0;
    if (!dr->fp_addr || !vm_base) return;

    if (s_d11.fp_nsnap && s_d11.fp_last_snap_idx < s_d11.fp_nsnap) {
        DX11FPSnap* q = &s_d11.fp_snaps[s_d11.fp_last_snap_idx];
        if (q->addr == dr->fp_addr &&
            (q->epoch == g_gcm_drain_epoch ||
             !memcmp(s_d11.fp_arena + q->snap - 1, vm_base + q->ea, q->len))) {
            q->epoch = g_gcm_drain_epoch;
            dr->fp_bytes = q->len;
            dr->fp_snap  = q->snap;
            return;
        }
    }

    u32 ea = cellGcmResolveLocated((dr->fp_addr & 0x3u) == 1, dr->fp_addr & ~0x3u);
    if (ea == 0xFFFFFFFFu || ea >= 0xF0000000u) return;
    const u8* src = vm_base + ea;

    for (u32 i = 0; i < s_d11.fp_nsnap; i++) {
        DX11FPSnap* q = &s_d11.fp_snaps[i];
        if (q->addr == dr->fp_addr &&
            (q->epoch == g_gcm_drain_epoch ||
             !memcmp(s_d11.fp_arena + q->snap - 1, src, q->len))) {
            q->epoch = g_gcm_drain_epoch;
            s_d11.fp_last_snap_idx = i;
            dr->fp_bytes = q->len;
            dr->fp_snap  = q->snap;
            return;
        }
    }

    u32 len = rsx_fp_program_size(src, 65536u);
    if (len == 0 || s_d11.fp_arena_used + len > DX11_FP_ARENA_BYTES) return;

    u32 off = s_d11.fp_arena_used;
    memcpy(s_d11.fp_arena + off, src, len);
    s_d11.fp_arena_used += len;
    dr->fp_snap  = off + 1u;
    dr->fp_bytes = len;

    if (s_d11.fp_nsnap < DX11_MAX_FP_SNAPS) {
        u32 idx = s_d11.fp_nsnap++;
        s_d11.fp_snaps[idx].addr  = dr->fp_addr;
        s_d11.fp_snaps[idx].ea    = ea;
        s_d11.fp_snaps[idx].snap  = dr->fp_snap;
        s_d11.fp_snaps[idx].len   = len;
        s_d11.fp_snaps[idx].epoch = g_gcm_drain_epoch;
        s_d11.fp_last_snap_idx    = idx;
    }
}

static u32 dx11_record_vcb(const rsx_state* st, int vs_idx)
{
    if (!st) return 0;
    float vpx[8];
    const float* vs_ = st->viewport_scale;
    const float* vo_ = st->viewport_offset;
    vpx[0] = vpx[1] = vpx[3] = 1.0f;
    vpx[4] = vpx[5] = vpx[7] = 0.0f;
    if (vs_[2] != 0.0f) { vpx[2] = vs_[2]; vpx[6] = vo_[2]; }
    else                { vpx[2] = 1.0f;   vpx[6] = 0.0f;   }

    if (s_d11.vcb_last_valid && st->vc_gen == s_d11.vcb_last_gen &&
        !memcmp(vpx, s_d11.vcb_last_vpx, sizeof(vpx))) {
        return s_d11.vcb_last_idx;
    }

    u32 idx = s_d11.vcb_count;
    if (idx >= DX11_MAX_VCB_POOL) idx = DX11_MAX_VCB_POOL - 1u;
    else s_d11.vcb_count++;

    float* dst = s_d11.vcb_pool + (size_t)idx * DX11_VP_CB_FLOATS;
    memcpy(dst, st->vertex_constants, RSX_MAX_VERTEX_CONSTANTS * 16u);
    memcpy(dst + RSX_MAX_VERTEX_CONSTANTS * 4u, vpx, sizeof(vpx));
    (void)vs_idx;

    s_d11.vcb_last_valid = 1;
    s_d11.vcb_last_gen   = st->vc_gen;
    s_d11.vcb_last_idx   = idx;
    memcpy(s_d11.vcb_last_vpx, vpx, sizeof(vpx));
    return idx;
}

static u32 dx11_current_rt_off(u32* out_w, u32* out_h, u32 out_mrt[3])
{
    const rsx_state* st = s_d11.current_rsx_state;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (out_mrt) out_mrt[0] = out_mrt[1] = out_mrt[2] = 0;
    if (!st) return 0;

    int sel = (st->color_target == 2) ? 1 : 0;
    u32 raw = st->surface_color_offset[sel];
    if (out_mrt) {
        if (st->color_target >= 0x13) out_mrt[0] = st->surface_color_offset[1];
        if (st->color_target >= 0x17) out_mrt[1] = st->surface_color_offset[2];
        if (st->color_target >= 0x1F) out_mrt[2] = st->surface_color_offset[3];
    }
    if (cellGcmOffsetIsDisplay(raw)) return 0;
    if (out_w && out_h) {
        u32 w = st->surface_clip_w, h = st->surface_clip_h;
        if (w >= 1 && w <= 2048 && h >= 1 && h <= 2048) { *out_w = w; *out_h = h; }
    }
    return raw;
}

static u32 s_d11_tex_gen;               /* bumped when a bound texture changes */
static u32 s_em_base;                   /* vertices the last record had before its latest draw */
#define DX11_DM_CAP_VERTS 0x40000u
static int dx11_draw_merge_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("CV_DRAW_MERGE"); on = !(e && e[0] == '0' && !e[1]); }
    return on;
}

/* Record side of the GPU vertex fetch. Vertex offsets keep the old 256-byte
 * stride as their unit, so merging and strip re-expansion are unchanged. A
 * descriptor is opened by the first vertex that needs it and closed by
 * dx11_vf_flush, which copies the guest range it covers once. Non-indexed draws
 * whose arrays only advanced by whole vertices share one descriptor. */
#define DX11_VF_DESC_MAX  (2u * DX11_MAX_DRAWS)
#define DX11_VF_ARENA_MAX (48u << 20)
#define DX11_VF_RANGE_MAX (4u << 20)     /* wider ranges are converted here instead */
#define DX11_VF_VERTS     (DX11_VB_BYTES / DX11_VP_VERTEX_STRIDE)
static u32* s_vf_rec;
static u32* s_vf_desc;
static u8*  s_vf_arena;
static u32  s_vf_ndesc, s_vf_used;
static int  s_vf_cur = -1;
static u32  s_vf_epoch, s_vf_vmin, s_vf_vmax, s_vf_rmin, s_vf_rmax;
static u32  s_vf_off[16];
static int  s_vf_main[16];
static rsx_fetch_plan   s_vf_plan;
static const rsx_state* s_vf_st;
static u32  s_vf_gen, s_vf_off_gen;
static s32  s_vf_delta;                  /* added to this call's vertex indices */

static int dx11_vf_alloc(void)
{
    if (!dx11_vf_on()) return 1;
    s_vf_rec   = (u32*)malloc((size_t)DX11_VF_VERTS * 8u);
    s_vf_desc  = (u32*)malloc((size_t)DX11_VF_DESC_MAX * 512u);
    s_vf_arena = (u8*)malloc((size_t)DX11_VF_ARENA_MAX + 64u);
    return s_vf_rec && s_vf_desc && s_vf_arena;
}

static void dx11_vf_copy_guest(u8* dst, int main_mem, u32 off, u32 len)
{
    if (!main_mem) { memcpy(dst, vm_base + cellGcmResolveLocated(1, off), len); return; }
    while (len) {   /* IO pages need not be contiguous */
        const u32 in = off & 0xFFFFFu; u32 n = 0x100000u - in; if (n > len) n = len;
        memcpy(dst, vm_base + cellGcmResolveLocated(0, off & ~0xFFFFFu) + in, n);
        dst += n; off += n; len -= n;
    }
}

/* Few vertices spread over a wide range (or no room): convert them here. */
static void dx11_vf_convert(rsx_fetch_plan* plan, int cur, u32* desc)
{
    enum { HN = 1 << 18 };
    static u32 hkey[HN], hval[HN], hgen[HN], gen;
    if (++gen == 0) { memset(hgen, 0, sizeof hgen); gen = 1; }
    const u32 start = (s_vf_used + 255u) & ~255u;
    u32 n = 0;
    for (u32 r = s_vf_rmin; r <= s_vf_rmax; r++) {
        u32* rec = s_vf_rec + (size_t)r * 2u;
        if (rec[1] != (u32)cur) continue;
        const u32 vi = rec[0];
        u32 h = (vi * 2654435761u) & (HN - 1);
        while (hgen[h] == gen && hkey[h] != vi) h = (h + 1) & (HN - 1);
        if (hgen[h] != gen) {
            if (start + (n + 1u) * 256u > DX11_VF_ARENA_MAX || n >= HN - 1) {
                static int w = 0; if (w++ < 4) dx11_log("[D3D11] vertex arena full\n");
                break;
            }
            hgen[h] = gen; hkey[h] = vi; hval[h] = n;
            rsx_fetch_vertex_planned(plan, vi, (float (*)[4])(s_vf_arena + start + (size_t)n * 256u));
            n++;
        }
        rec[0] = hval[h];
    }
    s_vf_used = start + n * 256u;
    for (u32 i = 0; i < 16u; i++) {
        desc[i * 8u + 0] = start + 16u * i;
        desc[i * 8u + 1] = 256u;
        desc[i * 8u + 2] = 0x80000000u | 15u | (4u << 4);
        desc[i * 8u + 3] = 0;
    }
}

static void dx11_vf_flush(void)
{
    if (s_vf_cur < 0) return;
    const int cur = s_vf_cur; s_vf_cur = -1;
    rsx_fetch_plan* plan = &s_vf_plan;
    u32* desc = s_vf_desc + (size_t)cur * 128u;
    memcpy(desc, plan->desc_template, 512);
    if (s_vf_vmin > s_vf_vmax) return;
    struct { int main_mem; u64 s, e; u32 at; } seg[16];
    int nseg = 0, segof[16];
    for (int ai = 0; ai < plan->n_active; ai++) {
        const int i = plan->active_idx[ai];
        const rsx_attr_plan* a = &plan->a[i];
        u32 e0 = s_vf_vmin, e1 = s_vf_vmax;
        if (a->freq) { if (a->modulo) { e0 = 0; e1 = a->freq - 1; } else { e0 /= a->freq; e1 /= a->freq; } }
        const u64 rs = (u64)s_vf_off[ai] + (u64)e0 * a->stride;
        const u64 re = (u64)s_vf_off[ai] + (u64)e1 * a->stride + plan->elem_bytes[i];
        int k = 0;
        for (; k < nseg; k++)   /* interleaved arrays share one copy */
            if (seg[k].main_mem == s_vf_main[ai] && rs <= seg[k].e + 4096 && seg[k].s <= re + 4096) {
                if (rs < seg[k].s) seg[k].s = rs;
                if (re > seg[k].e) seg[k].e = re;
                break;
            }
        if (k == nseg) { seg[k].main_mem = s_vf_main[ai]; seg[k].s = rs; seg[k].e = re; nseg++; }
        segof[ai] = k;
    }
    u64 total = 0;
    for (int k = 0; k < nseg; k++) { seg[k].s &= ~(u64)3; total += seg[k].e - seg[k].s + 48u; }
    if (total > DX11_VF_RANGE_MAX || s_vf_used + total > DX11_VF_ARENA_MAX) {
        rsx_fetch_plan local = *plan;
        for (int ai = 0; ai < local.n_active; ai++) {
            rsx_attr_plan* a = &local.a[local.active_idx[ai]];
            a->off0 = s_vf_off[ai]; a->main_mem = s_vf_main[ai]; a->page = ~0u;
        }
        dx11_vf_convert(&local, cur, desc);
        return;
    }
    for (int k = 0; k < nseg; k++) {
        const u32 at = (s_vf_used + 15u) & ~15u, len = (u32)(seg[k].e - seg[k].s);
        dx11_vf_copy_guest(s_vf_arena + at, seg[k].main_mem, (u32)seg[k].s, len);
        seg[k].at = at;
        s_vf_used = at + len + 16u;   /* the shader may read a few bytes past the end */
    }
    for (int ai = 0; ai < plan->n_active; ai++) {
        const int i = plan->active_idx[ai];
        desc[i * 8 + 0] = seg[segof[ai]].at + (u32)((s64)s_vf_off[ai] - (s64)seg[segof[ai]].s);
        desc[i * 8 + 1] = plan->a[i].stride;
        desc[i * 8 + 2] = plan->ctrl_word[i];
        desc[i * 8 + 3] = plan->a[i].freq;
    }
}

/* Start of an upload call covering vertices [lo, hi] (lo > hi: not known yet). */
static void dx11_vf_begin(const rsx_state* st, u32 lo, u32 hi)
{
    if (s_vf_st != st || s_vf_gen != st->va_gen) {
        dx11_vf_flush();
        rsx_fetch_plan_build(st, &s_vf_plan);
        s_vf_st = st; s_vf_gen = st->va_gen; s_vf_off_gen = st->va_off_gen;
    } else if (s_vf_off_gen != st->va_off_gen) {
        for (int ai = 0; ai < s_vf_plan.n_active; ai++) {
            const int i = s_vf_plan.active_idx[ai];
            const u32 raw = st->vertex_attribs[i].offset;
            s_vf_plan.a[i].off0 = raw & 0x7FFFFFFFu;
            s_vf_plan.a[i].main_mem = (raw & 0x80000000u) ? 1 : 0;
        }
        s_vf_off_gen = st->va_off_gen;
    }
    s_vf_delta = 0;
    if (s_vf_cur >= 0) {
        int ok = lo <= hi && s_vf_epoch == g_gcm_drain_epoch, have = 0;
        s64 d = 0;
        for (int ai = 0; ai < s_vf_plan.n_active && ok; ai++) {
            const rsx_attr_plan* a = &s_vf_plan.a[s_vf_plan.active_idx[ai]];
            const s64 diff = (s64)a->off0 - (s64)s_vf_off[ai];
            if (a->main_mem != s_vf_main[ai]) ok = 0;
            else if (a->freq) ok = diff == 0;
            else if (!have) { if (diff % (s64)a->stride) ok = 0; else { d = diff / (s64)a->stride; have = 1; } }
            else ok = diff == d * (s64)a->stride;
        }
        if (ok && d) for (int ai = 0; ai < s_vf_plan.n_active; ai++) if (s_vf_plan.a[s_vf_plan.active_idx[ai]].freq) ok = 0;
        if (ok) {
            const s64 l = (s64)lo + d, h = (s64)hi + d;
            if (l < 0 || h > 0x7FFFFFFFll || l > (s64)s_vf_vmax + 64 || (s64)s_vf_vmin > h + 64) ok = 0;
            else {
                const s64 mn = l < (s64)s_vf_vmin ? l : (s64)s_vf_vmin, mx = h > (s64)s_vf_vmax ? h : (s64)s_vf_vmax;
                if (mn != (s64)s_vf_vmin || mx != (s64)s_vf_vmax) ok = mx - mn <= 4096;
            }
        }
        if (ok) { s_vf_delta = (s32)d; return; }
        dx11_vf_flush();
    }
    if (s_vf_ndesc >= DX11_VF_DESC_MAX) {
        static int w = 0; if (w++ < 4) dx11_log("[D3D11] vertex descriptor table full\n");
        s_vf_ndesc = DX11_VF_DESC_MAX - 1u;
    }
    s_vf_cur = (int)s_vf_ndesc++;
    s_vf_epoch = g_gcm_drain_epoch;
    s_vf_vmin = s_vf_rmin = ~0u; s_vf_vmax = s_vf_rmax = 0;
    for (int ai = 0; ai < s_vf_plan.n_active; ai++) {
        const rsx_attr_plan* a = &s_vf_plan.a[s_vf_plan.active_idx[ai]];
        s_vf_off[ai] = a->off0; s_vf_main[ai] = a->main_mem;
    }
}

/* Consecutive vertices of a triangle/line/point list. */
static u32 dx11_vf_emit_run(u32 first, u32 count)
{
    const u32 r0 = s_d11.cpu_vb_offset / DX11_VP_VERTEX_STRIDE;
    if (r0 + count > DX11_VF_VERTS) count = DX11_VF_VERTS - r0;
    if (!count) return 0;
    const u32 b = (u32)((s64)first + s_vf_delta), c = (u32)s_vf_cur;
    u32* rec = s_vf_rec + (size_t)r0 * 2u;
    for (u32 k = 0; k < count; k++) { rec[k * 2u] = b + k; rec[k * 2u + 1u] = c; }
    if (b < s_vf_vmin) s_vf_vmin = b;
    if (b + count - 1u > s_vf_vmax) s_vf_vmax = b + count - 1u;
    if (r0 < s_vf_rmin) s_vf_rmin = r0;
    if (r0 + count - 1u > s_vf_rmax) s_vf_rmax = r0 + count - 1u;
    s_d11.cpu_vb_offset += count * DX11_VP_VERTEX_STRIDE;
    return count;
}

static u32 dx11_emit_vertex(rsx_fetch_plan* plan, u32 vi)
{
    if (s_d11.cpu_vb_offset + DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) return 0;
    if (s_vf_rec) {
        const u32 r = s_d11.cpu_vb_offset / DX11_VP_VERTEX_STRIDE, v = (u32)((s64)vi + s_vf_delta);
        s_vf_rec[(size_t)r * 2u] = v; s_vf_rec[(size_t)r * 2u + 1u] = (u32)s_vf_cur;
        if (v < s_vf_vmin) s_vf_vmin = v;
        if (v > s_vf_vmax) s_vf_vmax = v;
        if (r < s_vf_rmin) s_vf_rmin = r;
        if (r > s_vf_rmax) s_vf_rmax = r;
        s_d11.cpu_vb_offset += DX11_VP_VERTEX_STRIDE;
        return 1;
    }
    float* dst = (float*)(s_d11.cpu_vb + s_d11.cpu_vb_offset);
    rsx_fetch_vertex_planned(plan, vi, (float(*)[4])dst);
    s_d11.cpu_vb_offset += DX11_VP_VERTEX_STRIDE;
    return 1;
}

static u32 dx11_upload_arrays(const rsx_state* st, u32 primitive, u32 first, u32 count, u8* out_topo)
{
    rsx_topology topo = rsx_primitive_topology(primitive);
    if (topo == RSX_TOPOLOGY_UNSUPPORTED || count == 0) return 0;
    *out_topo = (u8)topo;

    rsx_fetch_plan plan;
    if (s_vf_rec) dx11_vf_begin(st, first, first + count - 1u);
    else rsx_fetch_plan_build(st, &plan);
    u32 emitted = 0;

    if (primitive == RSX_PRIMITIVE_QUADS) {
        u32 nq = count / 4u;
        for (u32 q = 0; q < nq; q++) {
            u32 b = first + q * 4u;
            if (s_d11.cpu_vb_offset + 6u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
            emitted += dx11_emit_vertex(&plan, b + 0);
            emitted += dx11_emit_vertex(&plan, b + 1);
            emitted += dx11_emit_vertex(&plan, b + 2);
            emitted += dx11_emit_vertex(&plan, b + 0);
            emitted += dx11_emit_vertex(&plan, b + 2);
            emitted += dx11_emit_vertex(&plan, b + 3);
        }
    } else if (primitive == RSX_PRIMITIVE_QUAD_STRIP) {
        for (u32 i = 0; i + 3u < count; i += 2u) {
            u32 b = first + i;
            if (s_d11.cpu_vb_offset + 6u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
            emitted += dx11_emit_vertex(&plan, b + 0);
            emitted += dx11_emit_vertex(&plan, b + 1);
            emitted += dx11_emit_vertex(&plan, b + 2);
            emitted += dx11_emit_vertex(&plan, b + 2);
            emitted += dx11_emit_vertex(&plan, b + 1);
            emitted += dx11_emit_vertex(&plan, b + 3);
        }
    } else if (primitive == RSX_PRIMITIVE_TRIANGLE_FAN || primitive == RSX_PRIMITIVE_POLYGON) {
        for (u32 i = 1; i + 1u < count; i++) {
            if (s_d11.cpu_vb_offset + 3u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
            emitted += dx11_emit_vertex(&plan, first);
            emitted += dx11_emit_vertex(&plan, first + i);
            emitted += dx11_emit_vertex(&plan, first + i + 1u);
        }
    } else if (primitive == RSX_PRIMITIVE_LINE_STRIP) {
        *out_topo = (u8)RSX_TOPOLOGY_LINES;
        for (u32 i = 0; i + 1u < count; i++) {
            if (s_d11.cpu_vb_offset + 2u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
            emitted += dx11_emit_vertex(&plan, first + i);
            emitted += dx11_emit_vertex(&plan, first + i + 1u);
        }
    } else if (s_vf_rec) {
        emitted = dx11_vf_emit_run(first, count);
    } else {
        for (u32 i = 0; i < count; i++) {
            if (!dx11_emit_vertex(&plan, first + i)) break;
            emitted++;
        }
    }
    return emitted;
}

/* A non-indexed strip or fan expanded to a triangle list (winding kept: odd
 * strip triangles swap their last two vertices), as the D3D12 backend's
 * upload_strip_vp does, so a run split over several DRAW_ARRAYS entries can be
 * re-expanded whole and the result can join a merged draw. */
static u32 dx11_upload_strip_list(const rsx_state* st, u32 first, u32 count, int fan)
{
    if (count < 3) return 0;
    rsx_fetch_plan plan;
    if (s_vf_rec) dx11_vf_begin(st, first, first + count - 1u);
    else rsx_fetch_plan_build(st, &plan);
    u32 emitted = 0;
    for (u32 t = 0; t + 2u < count; t++) {
        if (s_d11.cpu_vb_offset + 3u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
        u32 i0 = fan ? 0u : t, i1 = t + 1u, i2 = t + 2u;
        if (!fan && (t & 1u)) { u32 tmp = i1; i1 = i2; i2 = tmp; }
        emitted += dx11_emit_vertex(&plan, first + i0);
        emitted += dx11_emit_vertex(&plan, first + i1);
        emitted += dx11_emit_vertex(&plan, first + i2);
    }
    return emitted;
}

static u32 dx11_read_index(const u8* base, u32 idx_type, u32 pos)
{
    if (idx_type == 1u) { /* u16 big-endian */
        const u8* p = base + pos * 2u;
        return ((u32)p[0] << 8) | (u32)p[1];
    } else { /* u32 big-endian */
        const u8* p = base + pos * 4u;
        return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
    }
}

static u32 dx11_upload_indexed(const rsx_state* st, u32 primitive, u32 first, u32 count, u8* out_topo)
{
    if (!st || !vm_base || count == 0) return 0;
    rsx_topology topo = rsx_primitive_topology(primitive);
    if (topo == RSX_TOPOLOGY_UNSUPPORTED) return 0;

    u32 dma_loc  = (st->index_array_dma & 0xFu);
    u32 idx_type = (st->index_array_dma >> 4) & 0xFu;
    u32 idx_ea   = cellGcmResolveLocated(dma_loc == 0, st->index_array_offset);
    if (idx_ea == 0xFFFFFFFFu || idx_ea >= 0xF0000000u) return 0;
    const u8* ib = vm_base + idx_ea;

    /* 16-bit indices ignore a restart value that does not fit, as the D3D12 backend. */
    u32 restart_val  = st->restart_index;
    int restart_on   = st->restart_index_enable != 0 && !(idx_type == 1u && restart_val > 0xFFFFu);

    /* One BEGIN/END is one stream even when it arrives as several
     * DRAW_INDEX_ARRAY entries (at most 256 indices each): a strip, fan or line
     * strip open at the end of an entry goes on in the next one. Without this a
     * quad across the boundary lost one of its two triangles (menu text and
     * inventory panels that blinked with missing halves). */
    static struct { u32 epoch, prim, next, run, a, b; } s_carry;
    const int cont = s_carry.epoch == st->begin_epoch && s_carry.prim == primitive && s_carry.next == first;
    const u32 c_run = cont ? s_carry.run : 0u, c_a = cont ? s_carry.a : 0u, c_b = cont ? s_carry.b : 0u;
    s_carry.epoch = st->begin_epoch; s_carry.prim = primitive; s_carry.next = first + count; s_carry.run = 0;

    rsx_fetch_plan plan;
    if (s_vf_rec) dx11_vf_begin(st, 1u, 0u);
    else rsx_fetch_plan_build(st, &plan);
    u32 emitted = 0;

    if (primitive == RSX_PRIMITIVE_TRIANGLE_STRIP) {
        /* Expand indexed triangle strips to triangle list so primitive restart
         * indices split cleanly without needing a separate index buffer. */
        *out_topo = (u8)RSX_TOPOLOGY_TRIANGLES;
        u32 run = c_run;
        u32 prev0 = c_a, prev1 = c_b;
        for (u32 i = 0; i < count; i++) {
            u32 vi = dx11_read_index(ib, idx_type, first + i);
            if (restart_on && vi == restart_val) { run = 0; continue; }
            if (run >= 2u) {
                if (s_d11.cpu_vb_offset + 3u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
                if ((run & 1u) == 0) {
                    emitted += dx11_emit_vertex(&plan, prev0);
                    emitted += dx11_emit_vertex(&plan, prev1);
                    emitted += dx11_emit_vertex(&plan, vi);
                } else {
                    emitted += dx11_emit_vertex(&plan, prev1);
                    emitted += dx11_emit_vertex(&plan, prev0);
                    emitted += dx11_emit_vertex(&plan, vi);
                }
            }
            prev0 = prev1;
            prev1 = vi;
            run++;
        }
        s_carry.run = run; s_carry.a = prev0; s_carry.b = prev1;
    } else if (primitive == RSX_PRIMITIVE_QUADS) {
        *out_topo = (u8)RSX_TOPOLOGY_TRIANGLES;
        for (u32 i = 0; i + 3u < count; i += 4u) {
            u32 v0 = dx11_read_index(ib, idx_type, first + i + 0);
            u32 v1 = dx11_read_index(ib, idx_type, first + i + 1);
            u32 v2 = dx11_read_index(ib, idx_type, first + i + 2);
            u32 v3 = dx11_read_index(ib, idx_type, first + i + 3);
            if (s_d11.cpu_vb_offset + 6u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
            emitted += dx11_emit_vertex(&plan, v0);
            emitted += dx11_emit_vertex(&plan, v1);
            emitted += dx11_emit_vertex(&plan, v2);
            emitted += dx11_emit_vertex(&plan, v0);
            emitted += dx11_emit_vertex(&plan, v2);
            emitted += dx11_emit_vertex(&plan, v3);
        }
    } else if (primitive == RSX_PRIMITIVE_TRIANGLE_FAN || primitive == RSX_PRIMITIVE_POLYGON) {
        *out_topo = (u8)RSX_TOPOLOGY_TRIANGLES;
        u32 anchor = c_a, prev = c_b, run = c_run;
        for (u32 i = 0; i < count; i++) {
            u32 vi = dx11_read_index(ib, idx_type, first + i);
            if (restart_on && vi == restart_val) { run = 0; continue; }
            if (run == 0) anchor = vi;
            else if (run >= 2u) {
                if (s_d11.cpu_vb_offset + 3u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
                emitted += dx11_emit_vertex(&plan, anchor);
                emitted += dx11_emit_vertex(&plan, prev);
                emitted += dx11_emit_vertex(&plan, vi);
            }
            prev = vi;
            run++;
        }
        s_carry.run = run; s_carry.a = anchor; s_carry.b = prev;
    } else if (primitive == RSX_PRIMITIVE_LINE_STRIP) {
        /* Code Veronica's rain: one strip per drop, split by restart indices.
         * As a list, so that no segment joins two drops. */
        *out_topo = (u8)RSX_TOPOLOGY_LINES;
        u32 prev = c_b; int have = c_run != 0;
        for (u32 i = 0; i < count; i++) {
            u32 vi = dx11_read_index(ib, idx_type, first + i);
            if (restart_on && vi == restart_val) { have = 0; continue; }
            if (have) {
                if (s_d11.cpu_vb_offset + 2u * DX11_VP_VERTEX_STRIDE > DX11_VB_BYTES) break;
                emitted += dx11_emit_vertex(&plan, prev);
                emitted += dx11_emit_vertex(&plan, vi);
            }
            prev = vi; have = 1;
        }
        s_carry.run = (u32)have; s_carry.b = prev;
    } else {
        *out_topo = (u8)topo;
        for (u32 i = 0; i < count; i++) {
            u32 vi = dx11_read_index(ib, idx_type, first + i);
            if (restart_on && vi == restart_val) continue;
            if (!dx11_emit_vertex(&plan, vi)) break;
            emitted++;
        }
    }
    return emitted;
}

/* ---------------------------------------------------------------------------
 * Vertex textures. Code Veronica keeps the bone matrices of every character in
 * a float texture that the vertex program samples; without it each skinned
 * mesh collapses to a point. The texels are copied when the draw is recorded
 * (the title rewrites them for the next object), as the D3D12 backend does.
 * -----------------------------------------------------------------------*/
#define DX11_MAX_VTEX_SNAPS 64u
#define DX11_VTEX_POOL      16u
typedef struct { u32 ea, len, span, off, w, h, row, fmt, epoch; u64 hash; } DX11VTexSnap;
typedef struct { ID3D11Texture2D* tex; ID3D11ShaderResourceView* srv; u32 w, h, fmt; u64 hash; u32 used; } DX11VTexSlot;
static DX11VTexSnap s_d11_vtex_snaps[DX11_MAX_VTEX_SNAPS];
static u32          s_d11_vtex_nsnap;
static u8*          s_d11_vtex_arena;
static u32          s_d11_vtex_used, s_d11_vtex_cap;
static DX11VTexSlot s_d11_vtex_pool[DX11_VTEX_POOL];
static ID3D11SamplerState* s_d11_vtex_samp;

static int dx11_vtex_format(u32 fmt, DXGI_FORMAT* d, u32* bpt)
{
    switch (fmt & 0x9Fu) {
    case 0x9A: *d = DXGI_FORMAT_R16G16B16A16_FLOAT; *bpt = 8;  return 2;
    case 0x9B: *d = DXGI_FORMAT_R32G32B32A32_FLOAT; *bpt = 16; return 4;
    case 0x9C: *d = DXGI_FORMAT_R32_FLOAT;          *bpt = 4;  return 4;
    case 0x9F: *d = DXGI_FORMAT_R16G16_FLOAT;       *bpt = 4;  return 2;
    default:   return 0;
    }
}

static void dx11_vtex_record(DX11DrawRecord* dr, const rsx_state* st)
{
    if (!st || !st->vtex_any || !vm_base) return;
    for (u32 u = 0; u < DX11_VP_TEX_UNITS; u++) {
        const rsx_texture_state* t = &st->vertex_textures[u];
        if (!(t->control0 >> 31) || ((t->format >> 4) & 0xFu) != 2u || ((t->format >> 2) & 1u)) continue;
        DXGI_FORMAT d; u32 bpt;
        const u32 fmt = (t->format >> 8) & 0xFFu, w = t->image_rect >> 16, h = t->image_rect & 0xFFFFu;
        if (!dx11_vtex_format(fmt, &d, &bpt) || !w || !h || w > 4096u || h > 4096u) continue;
        const u32 row = w * bpt;
        u32 pitch = t->control3 & 0xFFFFFu; if (!pitch) pitch = row;
        if (pitch < row) continue;
        const u32 ea = cellGcmResolveLocated((t->format & 3u) != 2u, t->offset);
        if (ea == 0xFFFFFFFFu) continue;
        const u32 len = row * h;
        const u8* src = vm_base + ea;
        int hit = -1;
        for (int i = (int)s_d11_vtex_nsnap - 1; i >= 0; i--) {   /* only the latest copy of the range counts */
            DX11VTexSnap* q = &s_d11_vtex_snaps[i];
            if (q->ea != ea || q->len != len || q->fmt != fmt || q->w != w) continue;
            if (q->epoch != g_gcm_drain_epoch) {
                int same = 1;
                for (u32 y = 0; y < h && same; y++)
                    same = !memcmp(s_d11_vtex_arena + q->off + (size_t)y * row, src + (size_t)y * pitch, row);
                if (!same) break;
                q->epoch = g_gcm_drain_epoch;
            }
            hit = i; break;
        }
        if (hit < 0) {
            if (s_d11_vtex_nsnap >= DX11_MAX_VTEX_SNAPS) continue;
            if (s_d11_vtex_used + len > s_d11_vtex_cap) {
                u32 cap = s_d11_vtex_cap ? s_d11_vtex_cap : (4u << 20);
                while (cap < s_d11_vtex_used + len) cap *= 2u;
                u8* n = (u8*)realloc(s_d11_vtex_arena, cap);
                if (!n) continue;
                s_d11_vtex_arena = n; s_d11_vtex_cap = cap;
            }
            u8* dst = s_d11_vtex_arena + s_d11_vtex_used;
            for (u32 y = 0; y < h; y++) memcpy(dst + (size_t)y * row, src + (size_t)y * pitch, row);
            u64 a = 0x9E3779B97F4A7C15ull, b = 0xC2B2AE3D27D4EB4Full;
            for (u32 i = 0; i + 16u <= len; i += 16u) {
                u64 p, q; memcpy(&p, dst + i, 8); memcpy(&q, dst + i + 8, 8);
                a = (a ^ p) * 0xFF51AFD7ED558CCDull; b = (b ^ q) * 0xC4CEB9FE1A85EC53ull;
                a ^= a >> 32; b ^= b >> 29;
            }
            hit = (int)s_d11_vtex_nsnap++;
            DX11VTexSnap* q = &s_d11_vtex_snaps[hit];
            q->ea = ea; q->len = len; q->off = s_d11_vtex_used; q->w = w; q->h = h; q->row = row; q->fmt = fmt;
            q->epoch = g_gcm_drain_epoch; q->hash = a ^ (b << 1);
            s_d11_vtex_used += (len + 15u) & ~15u;
        }
        dr->vtex[u] = (u8)(hit + 1);
        dr->vtex_mask |= 1u << u;
    }
}

/* Texture holding snapshot `idx` (1-based), uploaded on first use. RSX float
 * textures are big-endian: swap on upload. */
static ID3D11ShaderResourceView* dx11_vtex_srv(u32 idx)
{
    if (!idx || idx > s_d11_vtex_nsnap) return NULL;
    const DX11VTexSnap* q = &s_d11_vtex_snaps[idx - 1u];
    DX11VTexSlot* best = NULL;
    for (u32 i = 0; i < DX11_VTEX_POOL; i++) {
        DX11VTexSlot* p = &s_d11_vtex_pool[i];
        if (p->tex && p->hash == q->hash && p->w == q->w && p->h == q->h && p->fmt == q->fmt) { p->used = s_d11.frame_num; return p->srv; }
        if (p->tex && (p->w != q->w || p->h != q->h || p->fmt != q->fmt)) { if (!best) best = p; continue; }
        if (!best || !best->tex || best->w != q->w || best->h != q->h || best->fmt != q->fmt) { if (!best || p->tex) best = p; else if (best->tex) best = p; }
        else if (p->tex && p->used < best->used) best = p;
    }
    DXGI_FORMAT d; u32 bpt; const u32 comp = (u32)dx11_vtex_format(q->fmt, &d, &bpt);
    if (best->tex && (best->w != q->w || best->h != q->h || best->fmt != q->fmt)) {
        if (best->srv) ID3D11ShaderResourceView_Release(best->srv);
        ID3D11Texture2D_Release(best->tex);
        memset(best, 0, sizeof *best);
    }
    if (!best->tex) {
        D3D11_TEXTURE2D_DESC td = {0};
        td.Width = q->w; td.Height = q->h; td.MipLevels = 1; td.ArraySize = 1; td.Format = d; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DYNAMIC; td.BindFlags = D3D11_BIND_SHADER_RESOURCE; td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &best->tex))) { best->tex = NULL; return NULL; }
        if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)best->tex, NULL, &best->srv))) {
            ID3D11Texture2D_Release(best->tex); memset(best, 0, sizeof *best); return NULL;
        }
        best->w = q->w; best->h = q->h; best->fmt = q->fmt;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)best->tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return NULL;
    for (u32 y = 0; y < q->h; y++) {
        const u8* a = s_d11_vtex_arena + q->off + (size_t)y * q->row;
        u8* o = (u8*)m.pData + (size_t)y * m.RowPitch;
        if (comp == 4u) for (u32 x = 0; x < q->row; x += 4u) { u32 v; memcpy(&v, a + x, 4); v = _byteswap_ulong(v); memcpy(o + x, &v, 4); }
        else            for (u32 x = 0; x < q->row; x += 2u) { u16 v; memcpy(&v, a + x, 2); v = _byteswap_ushort(v); memcpy(o + x, &v, 2); }
    }
    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)best->tex, 0);
    best->hash = q->hash; best->used = s_d11.frame_num;
    return best->srv;
}

static void dx11_vtex_bind(const DX11DrawRecord* dr)
{
    if (!s_d11_vtex_samp) {
        D3D11_SAMPLER_DESC sd = {0};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER; sd.MaxLOD = D3D11_FLOAT32_MAX;
        ID3D11Device_CreateSamplerState(s_d11.device, &sd, &s_d11_vtex_samp);
    }
    ID3D11ShaderResourceView* v[DX11_VP_TEX_UNITS] = {0};
    ID3D11SamplerState* sm[DX11_VP_TEX_UNITS];
    for (u32 u = 0; u < DX11_VP_TEX_UNITS; u++) { sm[u] = s_d11_vtex_samp; if ((dr->vtex_mask >> u) & 1u) v[u] = dx11_vtex_srv(dr->vtex[u]); }
    ID3D11DeviceContext_VSSetShaderResources(s_d11.ctx, 16, DX11_VP_TEX_UNITS, v);
    ID3D11DeviceContext_VSSetSamplers(s_d11.ctx, 0, DX11_VP_TEX_UNITS, sm);
}

static void dx11_fill_draw_record(DX11DrawRecord* dr, const rsx_state* st,
                                  u32 vb_off, u32 vcount, u8 topo)
{
    memset(dr, 0, sizeof(*dr));
    dr->vb_byte_offset = vb_off;
    dr->vertex_count   = vcount;
    dr->topology       = topo;
    dr->fp_addr        = st ? st->shader_program : 0;
    dr->fp_exp32       = st ? ((st->shader_control & 0x40u) != 0 ? 1u : 0u) : 1u;
    if (st && st->shader_packer) dr->fp_exp32 |= 2u;   /* sRGB colour output, see dx11_fp_srgb_out */
    dx11_fp_snapshot(dr);

    dr->cull_key  = dx11_make_cull_key(st);
    dr->depth_key = dx11_make_depth_key(st);
    dr->blend     = st ? (st->blend_enable ? 1u : 0u) : 0u;
    dr->blend_key = dx11_make_blend_key(st, dr->blend);
    dr->cmask     = 0xFu;
    if (st) {
        u32 cm = st->color_mask;
        dr->cmask = (u8)(((cm & 0x00010000u) ? 1u : 0u)
                       | ((cm & 0x00000100u) ? 2u : 0u)
                       | ((cm & 0x00000001u) ? 4u : 0u)
                       | ((cm & 0x01000000u) ? 8u : 0u));
        dr->alpha_ctl = ((st->alpha_test_enable ? 1u : 0u) << 16)
                      | ((st->alpha_func & 0xFFu) << 8)
                      | (st->alpha_ref & 0xFFu);
        dr->vp_x = (u16)st->viewport_x;
        dr->vp_y = (u16)st->viewport_y;
        dr->vp_w = (u16)st->viewport_w;
        dr->vp_h = (u16)st->viewport_h;
        dr->rt_fmt   = st->surface_format;
        dr->zeta_off = st->surface_zeta_offset;
    }

    memcpy(dr->tex, s_d11.cur_texs, sizeof(dr->tex));
    dr->rt_off  = dx11_current_rt_off(&dr->rt_w, &dr->rt_h, dr->rt_mrt);
    dx11_vtex_record(dr, st);
    dr->vs_idx  = dx11_get_vs(st, dr->vtex_mask);
    dr->vcb_idx = dx11_record_vcb(st, dr->vs_idx);
}

/* ---------------------------------------------------------------------------
 * UI Overlays & Sprite Rendering
 * -----------------------------------------------------------------------*/
static void dx11_ensure_ui_vb(u32 needed_verts)
{
    if (needed_verts <= s_d11.ui_vb_cap && s_d11.ui_vb) return;
    if (s_d11.ui_vb) { ID3D11Buffer_Release(s_d11.ui_vb); s_d11.ui_vb = NULL; }
    u32 cap = needed_verts < 4096u ? 4096u : needed_verts;
    D3D11_BUFFER_DESC bd = {0};
    bd.ByteWidth      = cap * sizeof(DX11UIVert);
    bd.Usage          = D3D11_USAGE_DYNAMIC;
    bd.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_d11.ui_vb)))
        s_d11.ui_vb_cap = cap;
}

static ID3D11ShaderResourceView* dx11_upload_overlay_tex(DX11OverlayTex* ov,
                                                         const u32* rgba, u32 w, u32 h, u64 gen)
{
    if (!rgba || !w || !h) return NULL;
    if (ov->tex && ov->srv && ov->gen == gen && ov->w == w && ov->h == h)
        return ov->srv;

    if (!ov->tex || ov->w != w || ov->h != h) {
        if (ov->srv) { ID3D11ShaderResourceView_Release(ov->srv); ov->srv = NULL; }
        if (ov->tex) { ID3D11Texture2D_Release(ov->tex); ov->tex = NULL; }
        D3D11_TEXTURE2D_DESC td = {0};
        td.Width            = w;
        td.Height           = h;
        td.MipLevels        = 1;
        td.ArraySize        = 1;
        td.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage            = D3D11_USAGE_DEFAULT;
        td.BindFlags        = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, NULL, &ov->tex))) return NULL;
        if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)ov->tex, NULL, &ov->srv))) {
            ID3D11Texture2D_Release(ov->tex); ov->tex = NULL; return NULL;
        }
        ov->w = w; ov->h = h;
    }
    ID3D11DeviceContext_UpdateSubresource(s_d11.ctx, (ID3D11Resource*)ov->tex, 0, NULL, rgba, w * 4u, w * h * 4u);
    ov->gen = gen;
    return ov->srv;
}

/* Flat quads in a vertex buffer of their own, refilled only when the list
 * changed: a menu page or the SRT is tens of thousands of quads and stays the
 * same for many frames. dx11_ui_geom_draw draws any part of it, so images can
 * go between the quads. */
typedef struct DX11UIGeom { ID3D11Buffer* vb; u32 cap, count; u64 hash; } DX11UIGeom;
static DX11UIGeom s_ui_geom_menu, s_ui_geom_srt;

static u32 dx11_ui_geom_fill(DX11UIGeom* g, const rsx_ui_quad* quads, u32 count, u32 view_w, u32 view_h, int logical_640)
{
    if (!quads || !count || !view_w || !view_h) return 0;
    if (count > DX11_MAX_UI_QUADS) count = DX11_MAX_UI_QUADS;
    u64 hash = 14695981039346656037ull ^ count ^ ((u64)view_w << 32) ^ ((u64)view_h << 48);
    {
        const u8* bp = (const u8*)quads;
        for (size_t k = 0; k + 8u <= (size_t)count * sizeof *quads; k += 8u) { u64 w; memcpy(&w, bp + k, 8); hash = (hash ^ w) * 1099511628211ull; }
    }
    if (g->vb && g->count == count && g->hash == hash) return count;
    if (!g->vb || g->cap < count) {
        if (g->vb) { ID3D11Buffer_Release(g->vb); g->vb = NULL; }
        u32 cap = count + count / 2u; if (cap < 1024u) cap = 1024u;
        D3D11_BUFFER_DESC bd = {0};
        bd.ByteWidth = cap * 6u * (u32)sizeof(DX11UIVert); bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &g->vb))) { g->vb = NULL; g->cap = 0; return 0; }
        g->cap = cap;
    }
    g->count = 0;

    float sx = 1.0f, sy = 1.0f, ox = 0.0f, oy = 0.0f;
    if (logical_640) {   /* 640x480 centred at 4:3 over the full height, as the D3D12 backend */
        sx = sy = (float)view_h / 480.0f;
        ox = ((float)view_w - 640.0f * sx) * 0.5f;
    }
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)g->vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) return 0;
    DX11UIVert* v = (DX11UIVert*)map.pData;
    const float inv_w = 2.0f / (float)view_w, inv_h = 2.0f / (float)view_h, k255 = 1.0f / 255.0f;
    for (u32 i = 0; i < count; i++) {
        const rsx_ui_quad* q = &quads[i];
        const float x0 = (ox + q->x * sx) * inv_w - 1.0f, x1 = (ox + (q->x + q->w) * sx) * inv_w - 1.0f;
        const float y0 = 1.0f - (oy + q->y * sy) * inv_h, y1 = 1.0f - (oy + (q->y + q->h) * sy) * inv_h;
        const float r = (float)((q->argb >> 16) & 0xFFu) * k255, g_ = (float)((q->argb >> 8) & 0xFFu) * k255;
        const float b = (float)(q->argb & 0xFFu) * k255, a = (float)(q->argb >> 24) * k255;
        const u32 ca = q->corner_a ? q->corner_a : 0xFFFFFFFFu;
        const int c0 = (int)(ca & 0xFFu), c1 = (int)((ca >> 8) & 0xFFu), c2 = (int)((ca >> 16) & 0xFFu), c3 = (int)(ca >> 24);
        const DX11UIVert tl = { x0, y0, 0, 0, r, g_, b, a * (float)c0 * k255 }, bl = { x0, y1, 0, 1, r, g_, b, a * (float)c1 * k255 };
        const DX11UIVert tr = { x1, y0, 1, 0, r, g_, b, a * (float)c2 * k255 }, br = { x1, y1, 1, 1, r, g_, b, a * (float)c3 * k255 };
        /* split along the diagonal whose corners agree best */
        if (abs(c0 - c3) < abs(c1 - c2)) { v[0] = tl; v[1] = bl; v[2] = br; v[3] = tl; v[4] = br; v[5] = tr; }
        else                             { v[0] = tl; v[1] = bl; v[2] = tr; v[3] = tr; v[4] = bl; v[5] = br; }
        v += 6;
    }
    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)g->vb, 0);
    g->count = count; g->hash = hash;
    return count;
}

static void dx11_ui_geom_draw(DX11UIGeom* g, u32 first, u32 n)
{
    if (!g->vb || !n) return;
    UINT stride = sizeof(DX11UIVert), offset = 0;
    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, s_d11.ui_layout);
    ID3D11DeviceContext_IASetVertexBuffers(s_d11.ctx, 0, 1, &g->vb, &stride, &offset);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_d11.ctx, s_d11.ui_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_d11.ctx, s_d11.ui_ps_color, NULL, 0);
    ID3D11DeviceContext_RSSetState(s_d11.ctx, s_d11.nocull_rs);
    ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, s_d11.nodst_ds, 0);
    ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, s_d11.uiblend_bs, NULL, 0xFFFFFFFFu);
    ID3D11DeviceContext_Draw(s_d11.ctx, n * 6u, first * 6u);
}

static void dx11_draw_ui_sprites(const rsx_ui_sprite* sp, u32 count,
                                 ID3D11ShaderResourceView* srv, u32 view_w, u32 view_h)
{
    if (!sp || !count || !srv || !view_w || !view_h) return;
    dx11_ensure_ui_vb(count * 6u);
    if (!s_d11.ui_vb) return;

    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.ui_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map)))
        return;

    DX11UIVert* v = (DX11UIVert*)map.pData;
    float inv_w = 2.0f / (float)view_w;
    float inv_h = 2.0f / (float)view_h;
    for (u32 i = 0; i < count; i++) {
        float x0 = sp[i].x * inv_w - 1.0f;
        float y0 = 1.0f - sp[i].y * inv_h;
        float x1 = (sp[i].x + sp[i].w) * inv_w - 1.0f;
        float y1 = 1.0f - (sp[i].y + sp[i].h) * inv_h;
        float r  = ((sp[i].argb >> 16) & 0xFFu) / 255.0f;
        float g  = ((sp[i].argb >>  8) & 0xFFu) / 255.0f;
        float b  = ( sp[i].argb        & 0xFFu) / 255.0f;
        float a  = ((sp[i].argb >> 24) & 0xFFu) / 255.0f;
        DX11UIVert tl = { x0, y0, sp[i].u0, sp[i].v0, r, g, b, a };
        DX11UIVert bl = { x0, y1, sp[i].u0, sp[i].v1, r, g, b, a };
        DX11UIVert tr = { x1, y0, sp[i].u1, sp[i].v0, r, g, b, a };
        DX11UIVert br = { x1, y1, sp[i].u1, sp[i].v1, r, g, b, a };
        *v++ = tl; *v++ = tr; *v++ = br;
        *v++ = tl; *v++ = br; *v++ = bl;
    }
    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.ui_vb, 0);

    UINT stride = sizeof(DX11UIVert), offset = 0;
    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, s_d11.ui_layout);
    ID3D11DeviceContext_IASetVertexBuffers(s_d11.ctx, 0, 1, &s_d11.ui_vb, &stride, &offset);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_d11.ctx, s_d11.ui_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_d11.ctx, s_d11.ui_ps_tex, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, &srv);
    ID3D11DeviceContext_PSSetSamplers(s_d11.ctx, 0, 1, &s_d11.present_samp);
    ID3D11DeviceContext_RSSetState(s_d11.ctx, s_d11.nocull_rs);
    ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, s_d11.nodst_ds, 0);
    ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, s_d11.uiblend_bs, NULL, 0xFFFFFFFFu);
    ID3D11DeviceContext_Draw(s_d11.ctx, count * 6u, 0);
    ID3D11ShaderResourceView* null_srv = NULL;
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, &null_srv);
}

/* CV_LAB_SHOT_BB=1: a requested screenshot is the finished window image, overlays included. */
static void dx11_lab_shot(void)
{
    static int on = -1; static u32 serial;
    if (on < 0) { const char* e = getenv("CV_LAB_SHOT_BB"); on = e && *e == '1'; }
    if (!on || !InterlockedExchange(&s_d11_shot_req, 0)) return;
    ID3D11Resource* bb = NULL; ID3D11Texture2D* st = NULL; D3D11_TEXTURE2D_DESC d; D3D11_MAPPED_SUBRESOURCE m;
    ID3D11RenderTargetView_GetResource(s_d11.backbuffer_rtv, &bb);
    if (!bb) return;
    ID3D11Texture2D_GetDesc((ID3D11Texture2D*)bb, &d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (SUCCEEDED(ID3D11Device_CreateTexture2D(s_d11.device, &d, NULL, &st))) {
        ID3D11DeviceContext_CopyResource(s_d11.ctx, (ID3D11Resource*)st, bb);
        if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)st, 0, D3D11_MAP_READ, 0, &m))) {
            char p[64]; snprintf(p, sizeof p, "screenshots\\lab_%03u_%ux%u.raw", serial++, d.Width, d.Height);
            CreateDirectoryA("screenshots", NULL);
            FILE* f = fopen(p, "wb");
            if (f) { for (u32 y = 0; y < d.Height; y++) fwrite((const u8*)m.pData + (size_t)y * m.RowPitch, 4, d.Width, f); fclose(f); }
            ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)st, 0);
        }
        ID3D11Texture2D_Release(st);
    }
    ID3D11Resource_Release(bb);
}

static void dx11_draw_overlays(u32 w, u32 h)
{
    /* 1. Appearance / retained UI quads */
    {
        u32 n = 0;
        AcquireSRWLockShared(&s_d11_ui_lock);
        if (s_d11_ui_count && (GetTickCount64() - s_d11_ui_time < 500 || s_d11_ui_retained))
            n = dx11_ui_geom_fill(&s_ui_geom_menu, s_d11_ui_quads, s_d11_ui_count, w, h, 1);
        ReleaseSRWLockShared(&s_d11_ui_lock);
        dx11_ui_geom_draw(&s_ui_geom_menu, 0, n);
    }

    /* 2. SRT overlay: each image right after the first `after` quads. */
    if (g_rsx_srt_hook) {
        u32 cnt = 0;
        const rsx_ui_quad* srt = g_rsx_srt_hook(w, h, &cnt);
        const u32 nq = srt ? dx11_ui_geom_fill(&s_ui_geom_srt, srt, cnt, w, h, 0) : 0;
        u32 done = 0;
        if (g_rsx_srt_sprites_hook) {
            u32 ns = 0, aw = 0, ah = 0;
            const u32* atlas = NULL;
            u64 gen = 0;
            const rsx_ui_sprite* sp = g_rsx_srt_sprites_hook(&ns, &atlas, &aw, &ah, &gen);
            ID3D11ShaderResourceView* srv = (sp && ns && atlas && aw && ah) ? dx11_upload_overlay_tex(&s_d11.ov_srt, atlas, aw, ah, gen) : NULL;
            for (u32 i = 0; srv && i < ns;) {
                const u32 upto = sp[i].after < nq ? sp[i].after : nq;
                if (upto > done) { dx11_ui_geom_draw(&s_ui_geom_srt, done, upto - done); done = upto; }
                u32 j = i; while (j < ns && sp[j].after == sp[i].after) j++;
                dx11_draw_ui_sprites(sp + i, j - i, srv, w, h);
                i = j;
            }
        }
        if (nq > done) dx11_ui_geom_draw(&s_ui_geom_srt, done, nq - done);
    }

    /* 3. Trophy popup */
    if (g_rsx_trophy_hook) {
        const u32* rgba = NULL; u32 aw = 0, ah = 0; u64 gen = 0;
        const rsx_ui_sprite* sp = g_rsx_trophy_hook(w, h, &rgba, &aw, &ah, &gen);
        if (sp && rgba && aw && ah) {
            u32 n = sp[0].after ? sp[0].after : 1u;
            if (n > 2u) n = 2u;
            ID3D11ShaderResourceView* srv = dx11_upload_overlay_tex(&s_d11.ov_trophy, rgba, aw, ah, gen);
            if (srv) dx11_draw_ui_sprites(sp, n, srv, w, h);
        }
    }

    /* 4. Loading screen */
    if (g_rsx_loading_hook) {
        const u32* rgba = NULL; u32 aw = 0, ah = 0; u64 gen = 0;
        const rsx_ui_sprite* sp = g_rsx_loading_hook(w, h, &rgba, &aw, &ah, &gen);
        if (sp && rgba && aw && ah) {
            ID3D11ShaderResourceView* srv = dx11_upload_overlay_tex(&s_d11.ov_loading, rgba, aw, ah, gen);
            if (srv) dx11_draw_ui_sprites(sp, 1, srv, w, h);
        }
    }

    /* 5. Port modal (F2/F6/F7) */
    if (g_rsx_modal_hook) {
        const u32* rgba = NULL; u32 aw = 0, ah = 0; u64 gen = 0;
        const rsx_ui_sprite* sp = g_rsx_modal_hook(w, h, &rgba, &aw, &ah, &gen);
        if (sp && rgba && aw && ah) {
            ID3D11ShaderResourceView* srv = dx11_upload_overlay_tex(&s_d11.ov_modal, rgba, aw, ah, gen);
            if (srv) dx11_draw_ui_sprites(sp, 1, srv, w, h);
        }
    }
}

/* ---------------------------------------------------------------------------
 * Thumbnail & Screenshot Readback
 * -----------------------------------------------------------------------*/
static void dx11_service_readbacks(void)
{
    const char* bb = getenv("CV_LAB_SHOT_BB");   /* those are taken in dx11_lab_shot */
    int want_shot = (bb && *bb == '1') ? 0 : InterlockedExchange(&s_d11_shot_req, 0);
    rsx_d3d11_thumb_cb tcb = NULL;
    void* tctx = NULL;
    AcquireSRWLockExclusive(&s_d11_thumb_lock);
    tcb = s_d11_thumb_cb; tctx = s_d11_thumb_ctx;
    s_d11_thumb_cb = NULL; s_d11_thumb_ctx = NULL;
    ReleaseSRWLockExclusive(&s_d11_thumb_lock);

    if (!want_shot && !tcb) return;
    if (!s_d11.scene_tex) return;

    D3D11_TEXTURE2D_DESC sd = {0};
    sd.Width            = s_d11.scene_w;
    sd.Height           = s_d11.scene_h;
    sd.MipLevels        = 1;
    sd.ArraySize        = 1;
    sd.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.Usage            = D3D11_USAGE_STAGING;
    sd.CPUAccessFlags   = D3D11_CPU_ACCESS_READ;

    ID3D11Texture2D* stage = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &sd, NULL, &stage)) || !stage) return;
    /* the picture as shown: anti-aliased and colour adjusted when those are on */
    dx11_post_scene(s_d11_aa_mode, s_d11_bright, s_d11_contrast, s_d11_saturation);
    ID3D11DeviceContext_CopyResource(s_d11.ctx, (ID3D11Resource*)stage, (ID3D11Resource*)(s_post_active ? s_post_out.tex : s_d11.scene_tex));

    D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)stage, 0, D3D11_MAP_READ, 0, &map))) {
        if (tcb) {
            u32* packed = (u32*)malloc((size_t)sd.Width * sd.Height * 4u);
            if (packed) {
                for (u32 y = 0; y < sd.Height; y++)
                    memcpy(packed + (size_t)y * sd.Width, (const u8*)map.pData + (size_t)y * map.RowPitch, sd.Width * 4u);
                tcb(tctx, packed, sd.Width, sd.Height);
                free(packed);
            }
        }
        if (want_shot) {
            CreateDirectoryA("screenshots", NULL);
            SYSTEMTIME st; GetLocalTime(&st);
            char path[128];
            snprintf(path, sizeof(path), "screenshots\\cv_dx11_%04u%02u%02u_%02u%02u%02u.bmp",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
            FILE* f = fopen(path, "wb");
            if (f) {
                u32 row_bytes = sd.Width * 3u;
                u32 pad = (4u - (row_bytes & 3u)) & 3u;
                u32 img_sz = (row_bytes + pad) * sd.Height;
                u8 hdr[54] = { 'B', 'M' };
                u32 fsz = 54u + img_sz;
                memcpy(hdr + 2, &fsz, 4);
                u32 off = 54u; memcpy(hdr + 10, &off, 4);
                u32 bisz = 40u; memcpy(hdr + 14, &bisz, 4);
                s32 bw = (s32)sd.Width, bh = (s32)sd.Height;
                memcpy(hdr + 18, &bw, 4); memcpy(hdr + 22, &bh, 4);
                u16 planes = 1, bpp = 24;
                memcpy(hdr + 26, &planes, 2); memcpy(hdr + 28, &bpp, 2);
                fwrite(hdr, 1, 54, f);
                u8* row = (u8*)malloc(row_bytes + pad);
                if (row) {
                    memset(row + row_bytes, 0, pad);
                    for (int y = (int)sd.Height - 1; y >= 0; y--) {
                        const u8* s = (const u8*)map.pData + (size_t)y * map.RowPitch;
                        for (u32 x = 0; x < sd.Width; x++) {
                            row[x * 3 + 0] = s[x * 4 + 2]; row[x * 3 + 1] = s[x * 4 + 1]; row[x * 3 + 2] = s[x * 4 + 0];
                        }
                        fwrite(row, 1, row_bytes + pad, f);
                    }
                    free(row);
                }
                fclose(f);
                fprintf(stderr, "[SHOT] %s: saved\n", path);
            }
        }
        ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)stage, 0);
    }
    ID3D11Texture2D_Release(stage);
}

/* ---------------------------------------------------------------------------
 * Core Present & Frame Execution
 * -----------------------------------------------------------------------*/
static void dx11_present_to_backbuffer(int do_present)
{
    if (!s_d11.swap_chain || !s_d11.backbuffer_rtv) return;
    dx11_post_scene(s_d11_aa_mode, s_d11_bright, s_d11_contrast, s_d11_saturation);

    /* Sync window client dimensions with swapchain */
    RECT rc;
    if (s_d11.hwnd && GetClientRect(s_d11.hwnd, &rc)) {
        u32 cw = (u32)(rc.right - rc.left);
        u32 ch = (u32)(rc.bottom - rc.top);
        if (cw >= 16 && ch >= 16 && (cw != s_d11.disp_w || ch != s_d11.disp_h))
            dx11_resize_swapchain(cw, ch);
    }
    if (!s_d11.backbuffer_rtv) return;

    /* Clear backbuffer to black for pillarbox/letterbox bars */
    static const float k_black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &s_d11.backbuffer_rtv, NULL);
    ID3D11DeviceContext_ClearRenderTargetView(s_d11.ctx, s_d11.backbuffer_rtv, k_black);

    /* Aspect-preserving viewport for the 16:9 guest scene */
    float guest_aspect = (float)s_d11.guest_w / (float)s_d11.guest_h;
    float disp_aspect  = (float)s_d11.disp_w / (float)s_d11.disp_h;
    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)s_d11.disp_w, (float)s_d11.disp_h, 0.0f, 1.0f };
    if (disp_aspect > guest_aspect + 0.001f) {
        float vw = (float)s_d11.disp_h * guest_aspect;
        vp.TopLeftX = ((float)s_d11.disp_w - vw) * 0.5f;
        vp.Width    = vw;
    } else if (disp_aspect < guest_aspect - 0.001f) {
        float vh = (float)s_d11.disp_w / guest_aspect;
        vp.TopLeftY = ((float)s_d11.disp_h - vh) * 0.5f;
        vp.Height   = vh;
    }
    ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, &vp);

    /* Update present post-process constants */
    D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.present_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        DX11PresentCB* cb = (DX11PresentCB*)map.pData;
        cb->brightness = (float)s_d11_bright / 200.0f;      /* the launcher's scales, as in D3D12 */
        cb->contrast   = (float)s_d11_contrast / 100.0f;
        cb->saturation = (float)s_d11_saturation / 100.0f;
        cb->sharpness  = 0.0f;   /* RCAS below */
        if (s_post_active) { cb->brightness = 0.0f; cb->contrast = cb->saturation = 1.0f; }
        cb->inv_w      = 1.0f / (float)s_d11.scene_w;
        cb->inv_h      = 1.0f / (float)s_d11.scene_h;
        cb->pad0 = cb->pad1 = 0.0f;
        ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.present_cb, 0);
    }

    /* Sharpening runs at the window's size: directly when the scene has it, else
     * the bilinear scale goes to a texture first (as in D3D12). */
    ID3D11ShaderResourceView* const src = s_post_active ? s_post_out.srv : s_d11.scene_srv;
    const int sharp = (int)s_d11_sharpness;
    const u32 ow = (u32)(vp.Width + 0.5f), oh = (u32)(vp.Height + 0.5f);
    const D3D11_VIEWPORT svp = { floorf(vp.TopLeftX), floorf(vp.TopLeftY), (float)ow, (float)oh, 0.0f, 1.0f };
    if (sharp > 0 && ow == s_d11.scene_w && oh == s_d11.scene_h && dx11_post_sharpen(src, s_d11.backbuffer_rtv, &svp, sharp)) goto image_done;
    const int scaled = sharp > 0 && dx11_post_tex(&s_post_scaled, ow, oh, DXGI_FORMAT_R8G8B8A8_UNORM, NULL, 0);
    if (scaled) {
        const D3D11_VIEWPORT full = { 0.0f, 0.0f, (float)ow, (float)oh, 0.0f, 1.0f };
        ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &s_post_scaled.rtv, NULL);
        ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, &full);
    }
    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_d11.ctx, s_d11.present_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_d11.ctx, s_d11.present_ps, NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(s_d11.ctx, 0, 1, &s_d11.present_cb);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, &src);
    ID3D11DeviceContext_PSSetSamplers(s_d11.ctx, 0, 1, &s_d11.present_samp);
    ID3D11DeviceContext_RSSetState(s_d11.ctx, s_d11.nocull_rs);
    ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, s_d11.nodst_ds, 0);
    ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, s_d11.noblend_bs, NULL, 0xFFFFFFFFu);
    ID3D11DeviceContext_Draw(s_d11.ctx, 3, 0);

    ID3D11ShaderResourceView* null_srv = NULL;
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, &null_srv);
    if (scaled) dx11_post_sharpen(s_post_scaled.srv, s_d11.backbuffer_rtv, &svp, sharp);
image_done:
    ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &s_d11.backbuffer_rtv, NULL);

    /* Full backbuffer viewport for port overlays */
    D3D11_VIEWPORT full_vp = { 0.0f, 0.0f, (float)s_d11.disp_w, (float)s_d11.disp_h, 0.0f, 1.0f };
    ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, &full_vp);
    dx11_draw_overlays(s_d11.disp_w, s_d11.disp_h);
    dx11_lab_shot();

    if (!do_present) return;

    /* Frame pacing (RTSS-style limiter) */
    LONG pace = s_d11_pace_hz;
    if (pace > 0 && s_d11.qpc_freq.QuadPart > 0) {
        double target = 1.0 / (double)pace;
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        double elapsed = (double)(now.QuadPart - s_d11.last_present_qpc.QuadPart) / (double)s_d11.qpc_freq.QuadPart;
        while (elapsed < target) {
            double rem = target - elapsed;
            if (rem > 0.002) Sleep(1);
            else SwitchToThread();
            QueryPerformanceCounter(&now);
            elapsed = (double)(now.QuadPart - s_d11.last_present_qpc.QuadPart) / (double)s_d11.qpc_freq.QuadPart;
        }
        s_d11.last_present_qpc = now;
    } else {
        QueryPerformanceCounter(&s_d11.last_present_qpc);
    }

    UINT vsync = s_d11_vsync ? 1u : 0u;
    /* Full screen here is a borderless window too (never SetFullscreenState), so
     * tearing is legal; without it an unlocked game stops at the monitor rate. */
    UINT flags = (!vsync && s_d11.allow_tearing) ? DXGI_PRESENT_ALLOW_TEARING : 0u;
    HRESULT hr = IDXGISwapChain_Present(s_d11.swap_chain, vsync, flags);
    { extern void (*g_rsx_present_hook)(void); if (g_rsx_present_hook) g_rsx_present_hook(); }   /* performance lab (cv_lab.cpp) */
    if (FAILED(hr)) {
        static int pres_err = 0;
        if (pres_err++ < 8)
            dx11_log("[D3D11] Present failed: hr=0x%08lX (device removed reason 0x%08lX)\n", (unsigned long)hr,
                     (unsigned long)ID3D11Device_GetDeviceRemovedReason(s_d11.device));
        s_d11_diag.present_fail++;
    }
}

/* A record is display content when it draws to the display buffer (rt_off 0)
 * or copies a finished offscreen frame into one: Code Veronica renders its 3D
 * frame offscreen and blits it to the flip target (see rsx_d3d11_record_blit).
 * Counting only rt_off==0 draws left a gameplay frame without HUD unpresented. */
static int dx11_record_is_display(const DX11DrawRecord* r)
{
    if (r->is_clear) return 0;
    if (r->is_copy) return r->rt_off != 0 && cellGcmOffsetIsDisplay(r->rt_off);
    return r->rt_off == 0;
}

/* Copy a region of an offscreen target into the scene target (the display
 * buffer here), scaled to the scene resolution, opaque. Uses the UI pipeline:
 * one textured quad with white vertex colour and no blending. The caller
 * rebinds its draw state afterwards. */
static void dx11_blit_to_scene(const DX11OffRT* src, u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h)
{
    if (!src || !src->srv || !src->w || !src->h || !w || !h || !s_d11.scene_rtv) return;
    dx11_ensure_ui_vb(6u);
    if (!s_d11.ui_vb) return;
    const float scale_x = (float)s_d11.scene_w / (float)s_d11.guest_w;
    const float scale_y = (float)s_d11.scene_h / (float)s_d11.guest_h;
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.ui_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &map)))
        return;
    const float u0 = (float)sx / (float)src->w, v0 = (float)sy / (float)src->h;
    const float u1 = (float)(sx + w) / (float)src->w, v1 = (float)(sy + h) / (float)src->h;
    DX11UIVert* v = (DX11UIVert*)map.pData;
    DX11UIVert tl = { -1.0f,  1.0f, u0, v0, 1, 1, 1, 1 };
    DX11UIVert tr = {  1.0f,  1.0f, u1, v0, 1, 1, 1, 1 };
    DX11UIVert bl = { -1.0f, -1.0f, u0, v1, 1, 1, 1, 1 };
    DX11UIVert br = {  1.0f, -1.0f, u1, v1, 1, 1, 1, 1 };
    v[0] = tl; v[1] = tr; v[2] = br; v[3] = tl; v[4] = br; v[5] = bl;
    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.ui_vb, 0);

    ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &s_d11.scene_rtv, NULL);
    D3D11_VIEWPORT vp = { (float)dx * scale_x, (float)dy * scale_y, (float)w * scale_x, (float)h * scale_y, 0.0f, 1.0f };
    ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, &vp);
    UINT stride = sizeof(DX11UIVert), offset = 0;
    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, s_d11.ui_layout);
    ID3D11DeviceContext_IASetVertexBuffers(s_d11.ctx, 0, 1, &s_d11.ui_vb, &stride, &offset);
    ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(s_d11.ctx, s_d11.ui_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(s_d11.ctx, s_d11.ui_ps_tex, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, (ID3D11ShaderResourceView* const*)&src->srv);
    ID3D11DeviceContext_PSSetSamplers(s_d11.ctx, 0, 1, &s_d11.present_samp);
    ID3D11DeviceContext_RSSetState(s_d11.ctx, s_d11.nocull_rs);
    ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, s_d11.nodst_ds, 0);
    ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, s_d11.noblend_bs, NULL, 0xFFFFFFFFu);
    ID3D11DeviceContext_Draw(s_d11.ctx, 6, 0);
    ID3D11ShaderResourceView* null_srv = NULL;
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 1, &null_srv);
}

/* ---------------------------------------------------------------------------
 * Black-frame trace. When [IMAGE] BLACK is logged, the NEXT frame is
 * instrumented (at most 6 times per run): each of its first draw calls gets a
 * GPU occlusion query, so the log says how many pixels every draw really
 * wrote (0 = the geometry never reached a pixel: wrong transform, culling,
 * depth or scissor; >0 but a black result = shader/texture), and the offscreen
 * targets are sampled for brightness. Costs a GPU stall on that one frame.
 * -----------------------------------------------------------------------*/
#define DX11_TRACE_MAX 256
typedef struct DX11TraceDraw {
    u32 idx, rt, w, h, verts, merged, vs, fpb, blend, depth, cull, zeta;
    u8  topo, cmask, ntex;
    char td[150];   /* the bound textures: unit:fmt WxH [RT|DS] */
} DX11TraceDraw;
static int             s_d11_trace_next;
static int             s_d11_trace_count;
static ID3D11Query*    s_d11_trace_q[DX11_TRACE_MAX];
static DX11TraceDraw   s_d11_trace_info[DX11_TRACE_MAX];

/* Arm the instrumented frame: at most 30 per run, at least 7 s apart. */
static int dx11_arm_trace(void)
{
    static ULONGLONG last;
    const ULONGLONG now = GetTickCount64();
    if (s_d11_trace_count >= 30 || (last && now - last < 7000)) return 0;
    last = now;
    s_d11_trace_next = 1;
    s_d11_trace_count++;
    return 1;
}

/* Save the presented frame as dx11-frame-N.bmp beside the exe (at most 12 per
 * run) so a "too dark / wrong colour" report can be looked at, not guessed. */
static void dx11_dump_frame(const u8* data, u32 pitch, u32 w, u32 h)
{
    static int n;
    if (n >= 12 || !data || !w || !h) return;
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, path, MAX_PATH);
    while (len > 0 && path[len - 1] != L'\\' && path[len - 1] != L'/') len--;
    if (!len || len > MAX_PATH - 32) return;
    wsprintfW(path + len, L"dx11-frame-%02d.bmp", n);
    FILE* f = _wfopen(path, L"wb");
    if (!f) return;
    n++;
    const u32 row = w * 3u, rowp = (row + 3u) & ~3u, size = 54u + rowp * h;
    u8 hd[54] = {0};
    hd[0] = 'B'; hd[1] = 'M';
    memcpy(hd + 2, &size, 4); hd[10] = 54; hd[14] = 40;
    memcpy(hd + 18, &w, 4); memcpy(hd + 22, &h, 4); hd[26] = 1; hd[28] = 24;
    fwrite(hd, 1, 54, f);
    u8* line = (u8*)calloc(1, rowp);
    if (line) {
        for (u32 y = h; y-- > 0;) {   /* BMP is bottom-up */
            const u8* s = data + (size_t)y * pitch;
            for (u32 x = 0; x < w; x++) { line[x * 3] = s[x * 4 + 2]; line[x * 3 + 1] = s[x * 4 + 1]; line[x * 3 + 2] = s[x * 4]; }
            fwrite(line, 1, rowp, f);
        }
        free(line);
    }
    fclose(f);
    dx11_log("[IMAGE] frame saved: dx11-frame-%02d.bmp (%ux%u)\n", n - 1, w, h);
}

static int dx11_rt_brightness(const DX11OffRT* r, double* avg, double* pct)
{
    if (!r || !r->tex || r->dxgi != DXGI_FORMAT_R8G8B8A8_UNORM || !r->pw || !r->ph) return 0;
    D3D11_TEXTURE2D_DESC sd = {0};
    sd.Width = r->pw; sd.Height = r->ph; sd.MipLevels = 1; sd.ArraySize = 1;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* st = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &sd, NULL, &st)) || !st) return 0;
    ID3D11DeviceContext_CopyResource(s_d11.ctx, (ID3D11Resource*)st, (ID3D11Resource*)r->tex);
    D3D11_MAPPED_SUBRESOURCE map;
    int ok = 0;
    if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)st, 0, D3D11_MAP_READ, 0, &map))) {
        u32 lit = 0, n = 0; double sum = 0;
        for (u32 gy = 0; gy < 12; gy++) for (u32 gx = 0; gx < 16; gx++) {
            const u32 x = (gx * 2 + 1) * r->pw / 32, y = (gy * 2 + 1) * r->ph / 24;
            const u8* px = (const u8*)map.pData + (size_t)y * map.RowPitch + (size_t)x * 4;
            const u32 l = (px[0] * 54u + px[1] * 183u + px[2] * 19u) >> 8;
            sum += l; n++; if (l > 12) lit++;
        }
        ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)st, 0);
        *avg = n ? sum / n : 0; *pct = n ? 100.0 * lit / n : 0; ok = 1;
    }
    ID3D11Texture2D_Release(st);
    return ok;
}

/* Brightness of mip 0 of a cached texture (R8G8B8A8 and R8 only; BC formats
 * cannot be sampled on the CPU). Returns the DXGI format, or 0 if unreadable. */
static u32 dx11_tex_brightness(const DX11TexEntry* e, double* avg, double* pct)
{
    if (!e || !e->tex) return 0;
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D_GetDesc(e->tex, &d);
    const u32 bpp = (d.Format == DXGI_FORMAT_R8G8B8A8_UNORM) ? 4u : (d.Format == DXGI_FORMAT_R8_UNORM) ? 1u : 0u;
    if (!bpp || !d.Width || !d.Height) return (u32)d.Format;
    D3D11_TEXTURE2D_DESC sd = d;
    sd.MipLevels = 1; sd.ArraySize = 1; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
    ID3D11Texture2D* st = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &sd, NULL, &st)) || !st) return (u32)d.Format;
    ID3D11DeviceContext_CopySubresourceRegion(s_d11.ctx, (ID3D11Resource*)st, 0, 0, 0, 0, (ID3D11Resource*)e->tex, 0, NULL);
    D3D11_MAPPED_SUBRESOURCE map;
    if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)st, 0, D3D11_MAP_READ, 0, &map))) {
        u32 lit = 0, n = 0; double sum = 0;
        for (u32 gy = 0; gy < 8; gy++) for (u32 gx = 0; gx < 8; gx++) {
            const u32 x = (gx * 2 + 1) * d.Width / 16, y = (gy * 2 + 1) * d.Height / 16;
            const u8* px = (const u8*)map.pData + (size_t)y * map.RowPitch + (size_t)x * bpp;
            const u32 l = (bpp == 4) ? ((px[0] * 54u + px[1] * 183u + px[2] * 19u) >> 8) : px[0];
            sum += l; n++; if (l > 12) lit++;
        }
        ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)st, 0);
        *avg = n ? sum / n : 0; *pct = n ? 100.0 * lit / n : 0;
    } else {
        ID3D11Texture2D_Release(st);
        return 0;
    }
    ID3D11Texture2D_Release(st);
    return (u32)d.Format;
}

static void dx11_trace_textures(void)
{
    u32 shown = 0, used = 0, empty_src = 0;
    for (u32 i = 0; i < s_d11.tex_count; i++) {
        const DX11TexEntry* e = &s_d11.tex_cache[i];
        if (e->last_used_frame != s_d11.frame_num || !e->tex) continue;
        used++;
        u32 nz = 0, probes = 0;
        if (vm_base && e->ea && e->ea < 0xF0000000u) {
            for (u32 k = 0; k < 4096u; k += 16) { probes++; if (vm_base[e->ea + k]) nz++; }
        }
        if (probes && !nz) empty_src++;
        if (shown >= 40) continue;
        double avg = -1, pct = 0;
        const u32 dxgi = dx11_tex_brightness(e, &avg, &pct);
        char bright[64];
        if (avg < 0) snprintf(bright, sizeof bright, "n/a (compressed)");
        else         snprintf(bright, sizeof bright, "%.1f/255, %.0f%% lit", avg, pct);
        dx11_log("[TRACE-TEX] ea=%08X raw=%08X %ux%u fmt=%02X mips=%u cube=%d dxgi=%u | source memory non-zero in %u of %u probes%s | decoded brightness %s\n",
                 e->ea, e->raw, e->w, e->h, e->fmt, e->mips, e->cube, dxgi, nz, probes, (probes && !nz) ? " (EMPTY)" : "", bright);
        shown++;
    }
    dx11_log("[TRACE-TEX] %u textures used this frame, %u of them read from EMPTY (all-zero) guest memory\n", used, empty_src);
}

static void dx11_trace_report(u32 n, u32 total_calls)
{
    ID3D11DeviceContext_Flush(s_d11.ctx);
    u32 zero = 0, some = 0, lost = 0;
    UINT64 total = 0;
    UINT64 samples[DX11_TRACE_MAX];
    for (u32 k = 0; k < n; k++) {
        samples[k] = 0;
        const ULONGLONG t0 = GetTickCount64();
        HRESULT hr;
        while ((hr = ID3D11DeviceContext_GetData(s_d11.ctx, (ID3D11Asynchronous*)s_d11_trace_q[k], &samples[k], sizeof(UINT64), 0)) == S_FALSE
               && GetTickCount64() - t0 < 300) Sleep(0);
        if (hr != S_OK) { lost++; samples[k] = (UINT64)-1; continue; }
        if (samples[k]) { some++; total += samples[k]; } else zero++;
    }
    dx11_log("[TRACE] black-frame trace: first %u of %u draw calls measured | wrote pixels=%u wrote NOTHING=%u unread=%u | total pixels written=%llu\n",
             n, total_calls, some, zero, lost, (unsigned long long)total);
    for (u32 k = 0; k < n; k++) {
        if (k >= 60 && k + 45 < n) continue;   /* the first 40 and the last 24 draws (the final passes) */
        const DX11TraceDraw* t = &s_d11_trace_info[k];
        dx11_log("[TRACE]  #%u rec=%u rt=%08X %ux%u zeta=%08X verts=%u (+%u merged) topo=%u vs=%d fp=%uB tex=%u blend=%08X depth=%08X cull=%08X cmask=%X -> pixels=%lld |%s\n",
                 k, t->idx, t->rt, t->w, t->h, t->zeta, t->verts, t->merged, t->topo, (int)t->vs, t->fpb, t->ntex,
                 t->blend, t->depth, t->cull, t->cmask, (long long)samples[k], t->td);
    }
    /* Every draw, grouped by (target, vertex program, pixel program size, cull, depth, mask):
     * how many draws and how many pixels they wrote in total. */
    {
        u8 done[DX11_TRACE_MAX] = {0};
        for (u32 a = 0; a < n; a++) {
            if (done[a]) continue;
            const DX11TraceDraw* ta = &s_d11_trace_info[a];
            u32 cnt = 0; long long px = 0;
            for (u32 b = a; b < n; b++) {
                const DX11TraceDraw* tb2 = &s_d11_trace_info[b];
                if (!done[b] && tb2->rt == ta->rt && tb2->vs == ta->vs && tb2->fpb == ta->fpb && tb2->cull == ta->cull &&
                    tb2->depth == ta->depth && tb2->cmask == ta->cmask && tb2->zeta == ta->zeta) {
                    done[b] = 1; cnt++; if (samples[b] != (UINT64)-1) px += (long long)samples[b];
                }
            }
            dx11_log("[TRACE-GROUP] first=#%u rt=%08X zeta=%08X vs=%d fp=%uB cull=%X depth=%X cmask=%X : %u draws, %lld pixels\n",
                     a, ta->rt, ta->zeta, (int)ta->vs, ta->fpb, ta->cull, ta->depth, ta->cmask, cnt, px);
        }
    }
    u32 shown = 0;
    for (u32 i = 0; i < s_d11.off_rt_count && shown < 10; i++) {
        double avg, pct;
        if (s_d11.off_rts[i].w >= 64 && dx11_rt_brightness(&s_d11.off_rts[i], &avg, &pct)) {
            dx11_log("[TRACE-RT] offscreen target %08X %ux%u: average brightness %.1f/255, %.0f%% lit\n",
                     s_d11.off_rts[i].off, s_d11.off_rts[i].w, s_d11.off_rts[i].h, avg, pct);
            shown++;
        }
    }
    /* Colour-grade lookup strips (1024x1): the game builds a curve per channel and
     * the last pass maps the whole picture through it -- a wrong curve darkens
     * or tints everything. Print 16 samples. */
    for (u32 i = 0; i < s_d11.off_rt_count; i++) {
        const DX11OffRT* r = &s_d11.off_rts[i];
        if (!r->tex || r->h > 2 || r->w < 256) continue;
        if (r->dxgi != DXGI_FORMAT_R8G8B8A8_UNORM) {
            dx11_log("[TRACE-LUT] %08X %ux%u dxgi=%u (not RGBA8, not dumped)\n", r->off, r->w, r->h, (unsigned)r->dxgi);
            continue;
        }
        D3D11_TEXTURE2D_DESC sd = {0};
        sd.Width = r->w; sd.Height = r->h; sd.MipLevels = 1; sd.ArraySize = 1;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1;
        sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ID3D11Texture2D* st = NULL;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &sd, NULL, &st)) || !st) continue;
        ID3D11DeviceContext_CopyResource(s_d11.ctx, (ID3D11Resource*)st, (ID3D11Resource*)r->tex);
        D3D11_MAPPED_SUBRESOURCE map;
        if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)st, 0, D3D11_MAP_READ, 0, &map))) {
            char buf[700]; int o = snprintf(buf, sizeof buf, "[TRACE-LUT] %08X %ux%u:", r->off, r->w, r->h);
            for (u32 k = 0; k < 16 && o < 640; k++) {
                const u32 x = k * (r->w - 1) / 15;
                const u8* px = (const u8*)map.pData + (size_t)x * 4;
                o += snprintf(buf + o, sizeof buf - o, " %u:(%u,%u,%u,%u)", x, px[0], px[1], px[2], px[3]);
            }
            dx11_log("%s\n", buf);
            ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)st, 0);
        }
        ID3D11Texture2D_Release(st);
    }
    dx11_trace_textures();
}

/* Sample the scene target (the frame about to be or just presented) on a 32x18
 * grid and log its brightness. A black frame gets a plain-language guess built
 * from what the last 5 s of frames held. Costs one small GPU readback per 5 s.
 * Note: the counters are reset after the call, the probe reads the current frame. */
static void dx11_image_probe(u64 draws_disp, u64 draws_off, u64 disp_copies, u64 disp_copy_miss, u64 skipped)
{
    { static int on = -1; if (on < 0) on = getenv("CV_DX11_PROBE") ? 1 : 0; if (!on) return; }   /* stalls the GPU: diagnostic only */
    if (!s_d11.scene_tex || !s_d11.scene_w || !s_d11.scene_h) return;
    D3D11_TEXTURE2D_DESC sd = {0};
    sd.Width = s_d11.scene_w; sd.Height = s_d11.scene_h; sd.MipLevels = 1; sd.ArraySize = 1;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    static ID3D11Texture2D* stage;
    static u32 stage_w, stage_h;
    if (stage && (stage_w != sd.Width || stage_h != sd.Height)) { ID3D11Texture2D_Release(stage); stage = NULL; }
    if (!stage) {
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &sd, NULL, &stage)) || !stage) return;
        stage_w = sd.Width; stage_h = sd.Height;
    }
    ID3D11DeviceContext_CopyResource(s_d11.ctx, (ID3D11Resource*)stage, (ID3D11Resource*)s_d11.scene_tex);
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)stage, 0, D3D11_MAP_READ, 0, &map))) return;
    u32 lit = 0, n = 0; double sum = 0, sum2 = 0;
    u32 mr = 0, mg = 0, mb = 0;   /* mean colour, to say which channels survive */
    for (u32 gy = 0; gy < 18; gy++) for (u32 gx = 0; gx < 32; gx++) {
        const u32 x = (gx * 2 + 1) * sd.Width / 64, y = (gy * 2 + 1) * sd.Height / 36;
        const u8* px = (const u8*)map.pData + (size_t)y * map.RowPitch + (size_t)x * 4;
        const u32 l = (px[0] * 54u + px[1] * 183u + px[2] * 19u) >> 8;
        sum += l; sum2 += (double)l * l; n++; if (l > 12) lit++;
        mr += px[0]; mg += px[1]; mb += px[2];
    }
    const double avg = n ? sum / n : 0;
    const double pct = n ? 100.0 * lit / n : 0;
    const double var = n ? sum2 / n - avg * avg : 0;
    const u32 cr = n ? mr / n : 0, cg = n ? mg / n : 0, cb = n ? mb / n : 0;
    const u32 cmax = cr > cg ? (cr > cb ? cr : cb) : (cg > cb ? cg : cb);
    const u32 csum = cr + cg + cb;
    const int tint = cmax > 24 && cmax * 3u > csum * 2u;   /* one channel carries >2/3 of the colour */
    static int ok_tick;
    int armed = 0, dump = 0;
    if (pct < 2.0 || var < 6.0 || tint) { armed = dx11_arm_trace(); dump = armed; }
    else if (++ok_tick % 4 == 0) dump = 1;                  /* every ~20 s a normal frame too */
    if (dump) dx11_dump_frame((const u8*)map.pData, map.RowPitch, sd.Width, sd.Height);
    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)stage, 0);
    if (pct >= 2.0) {
        dx11_log("[IMAGE] ok: average brightness %.0f/255, %.0f%% of samples lit | mean RGB %u,%u,%u%s\n", avg, pct,
                 cr, cg, cb, tint ? " | TINT: one colour channel dominates" : "");
        if (var < 6.0)   /* one flat colour: a video or a pass that wrote a single value */
            dx11_log("[IMAGE] FLAT: the whole frame is one colour (RGB %u,%u,%u)\n", cr, cg, cb);
        return;
    }
    const char* why;
    if (!draws_disp && !draws_off && !disp_copies) why = "the game drew nothing (loading screen, fade to black, or the game is stuck)";
    else if (disp_copy_miss) why = "the game copies its frame to the screen from a surface this renderer never drew (copy source missing)";
    else if (!draws_disp && !disp_copies) why = "every draw went to offscreen surfaces and nothing reached the screen (no draw or copy to the display buffer)";
    else if (skipped) why = "draws were skipped (shader compile failed or program missing; see [STATS] skipped / compile fails)";
    else why = "draws reached the screen but produced black pixels (shader, texture or depth problem)";
    dx11_log("[IMAGE] BLACK: average brightness %.1f/255, %.1f%% of samples lit. Likely: %s\n", avg, pct, why);
}

/* ---------------------------------------------------------------------------
 * Draw-run merging (CV_DRAW_MERGE, default on; CV_DRAW_MERGE=0 turns it off).
 * The same rules as the D3D12 backend's dm_pair (rsx_d3d12_backend.c, "Draw-run
 * merging"): a run of consecutive draws that bind exactly the same state and
 * whose vertices follow each other in the frame's vertex stream is ONE Draw with
 * the summed vertex count. Same shaders, constants, textures, targets and order,
 * so the rasteriser sees the same triangles in the same order. Never merged:
 * clears/copies, anything but triangle/line LISTS (strips/fans/quads are already
 * expanded to lists at record time, except non-indexed strips), a draw whose
 * primitive count is not whole, any state difference, a vertex program that
 * reads SV_VertexID. This is what brings the 1000-3000 draws of a gameplay
 * frame down to the few hundred the D3D12 backend issues.
 * -----------------------------------------------------------------------*/
/* The launcher's picture options that work by leaving draws out, matched as in
 * the D3D12 backend: 1 = shadow map caster, 2 = depth of field, 3 = the 3D
 * cutscenes' black bars. */
#include "cv_shadow_switch.h"
#include "cv_depth_of_field.h"
extern int cv_dynamic_shadows_get(void);
static int dx11_vf_position(u32 rec_index, float out[2])
{
    if (!s_vf_rec) { memcpy(out, s_d11.cpu_vb + (size_t)rec_index * DX11_VP_VERTEX_STRIDE, 8); return 1; }
    const u32 vi = s_vf_rec[(size_t)rec_index * 2u], *h = s_vf_desc + (size_t)s_vf_rec[(size_t)rec_index * 2u + 1u] * 128u;
    const u32 t = h[2] & 15u, n = (h[2] >> 4) & 7u;
    if (!(h[2] & 0x80000000u) || n < 2u || (t != 2u && t != 15u && t != 5u)) return 0;
    const u32 ei = h[3] ? (((h[2] >> 7) & 1u) ? vi % h[3] : vi / h[3]) : vi;
    const u64 at = (u64)h[0] + (u64)ei * h[1];
    if (at + 8u > s_vf_used) return 0;
    if (t == 5u) { for (int k = 0; k < 2; k++) { u16 v; memcpy(&v, s_vf_arena + at + 2 * k, 2); out[k] = (float)(s16)_byteswap_ushort(v); } return 1; }
    for (int k = 0; k < 2; k++) { u32 v; memcpy(&v, s_vf_arena + at + 4 * k, 4); if (t == 2u) v = _byteswap_ulong(v); memcpy(&out[k], &v, 4); }
    return 1;
}
static int dx11_letterbox_bar(const DX11DrawRecord* d)
{
    static const u8 bars[16] = {0x9E,0x81,0x01,0x40,0xC8,0x01,0x1C,0x9D,0xC8,0x00,0x00,0x01,0xC8,0x00,0x3F,0xE1};
    if (d->fp_bytes != 16u || !d->blend_key || (d->vertex_count != 6u && d->vertex_count != 12u)) return 0;
    if (memcmp(s_d11.fp_arena + d->fp_snap - 1u, bars, 16)) return 0;
    const float W = (float)(d->rt_w ? d->rt_w : 1280u), H = (float)(d->rt_h ? d->rt_h : 720u);
    for (u32 q = 0; q < d->vertex_count; q += 6u) {
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (u32 v = q; v < q + 6u; v++) {
            float a[2];
            if (!dx11_vf_position(d->vb_byte_offset / DX11_VP_VERTEX_STRIDE + v, a) || a[0] != a[0] || a[1] != a[1]) return 0;
            if (a[0] < x0) x0 = a[0];
            if (a[0] > x1) x1 = a[0];
            if (a[1] < y0) y0 = a[1];
            if (a[1] > y1) y1 = a[1];
        }
        if (x0 > 1.f || x1 < W - 1.f || y1 - y0 > H * 0.25f || (y0 > 1.f && y1 < H - 1.f)) return 0;
    }
    return 1;
}
static int dx11_left_out(const DX11DrawRecord* d)
{
    static int no_dof = -1, no_bars;
    if (no_dof < 0) {
        const char* e = getenv("CV_DEPTH_OF_FIELD"); no_dof = e && !strcmp(e, "0");
        e = getenv("CV_NO_LETTERBOX"); no_bars = e && e[0] == '1';
    }
    if (d->is_clear || d->is_copy || !d->fp_snap || !d->rt_off) return (no_bars && !d->is_clear && !d->is_copy && d->fp_snap && dx11_letterbox_bar(d)) ? 3 : 0;
    const u8* fp = s_d11.fp_arena + d->fp_snap - 1u;
    const int rts = 1 + !!d->rt_mrt[0] + !!d->rt_mrt[1] + !!d->rt_mrt[2];
    if (d->fp_bytes == 240u && (d->fp_exp32 & 1u) && !cv_dynamic_shadows_get() &&
        cv_shadow_skip(0, 1, 0, 0, d->rt_off, 1, d->fp_bytes, rsx_fp_code_hash(fp, d->fp_bytes), rts)) return 1;
    /* The composite is the one 6-vertex, untested, colour-only blended draw of this program. */
    if (no_dof && d->fp_bytes == 416u && d->vertex_count == 6u && d->cmask == 7u && d->blend && !(d->depth_key & 0x2000u) &&
        !(d->fp_exp32 & 1u) && rts == 1 && rsx_fp_code_hash(fp, d->fp_bytes) == 0x15F29A80u) return 2;
    if (no_bars && dx11_letterbox_bar(d)) return 3;
    return 0;
}

static int dx11_merge_pair(const DX11DrawRecord* a, const DX11DrawRecord* b, u32 run_verts)
{
    if (a->is_clear || b->is_clear || a->is_copy || b->is_copy) return 0;
    if (a->topology != b->topology) return 0;
    if (a->topology != RSX_TOPOLOGY_TRIANGLES && a->topology != RSX_TOPOLOGY_LINES) return 0;
    if (a->vs_idx != b->vs_idx || a->vs_idx < 0 || (u32)a->vs_idx >= s_d11.vs_count) return 0;
    if (s_d11.vs_cache[a->vs_idx].uses_vid) return 0;
    if (!a->fp_snap || a->fp_snap != b->fp_snap || a->fp_bytes != b->fp_bytes ||
        a->fp_addr != b->fp_addr || a->fp_exp32 != b->fp_exp32) return 0;
    if (a->cull_key != b->cull_key || a->depth_key != b->depth_key || a->blend != b->blend ||
        a->blend_key != b->blend_key || a->cmask != b->cmask || a->alpha_ctl != b->alpha_ctl) return 0;
    if (a->vcb_idx != b->vcb_idx) return 0;
    if (a->rt_off != b->rt_off || memcmp(a->rt_mrt, b->rt_mrt, sizeof a->rt_mrt) ||
        a->rt_w != b->rt_w || a->rt_h != b->rt_h || a->rt_fmt != b->rt_fmt || a->zeta_off != b->zeta_off ||
        a->vp_x != b->vp_x || a->vp_y != b->vp_y || a->vp_w != b->vp_w || a->vp_h != b->vp_h) return 0;
    if (memcmp(a->tex, b->tex, sizeof a->tex)) return 0;
    if (a->vtex_mask != b->vtex_mask || (a->vtex_mask && memcmp(a->vtex, b->vtex, sizeof a->vtex))) return 0;
    if (!a->vertex_count || !b->vertex_count) return 0;
    if ((u64)a->vb_byte_offset + (u64)a->vertex_count * DX11_VP_VERTEX_STRIDE != (u64)b->vb_byte_offset) return 0;
    if (a->vertex_count % (a->topology == RSX_TOPOLOGY_TRIANGLES ? 3u : 2u)) return 0;
    if ((u64)run_verts + (u64)b->vertex_count > DX11_DM_CAP_VERTS) return 0;
    return 1;
}

static D3D11_PRIMITIVE_TOPOLOGY dx11_topo_to_d3d(u8 t)
{
    switch ((rsx_topology)t) {
    case RSX_TOPOLOGY_POINTS:         return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
    case RSX_TOPOLOGY_LINES:          return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
    case RSX_TOPOLOGY_LINE_STRIP:     return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
    case RSX_TOPOLOGY_TRIANGLE_STRIP: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    default:                          return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    }
}

/* Wide lines: one guest pixel thick at any internal scale (rain), with the same
 * geometry shader as the D3D12 backend. b0 of the GS holds the guest size. */
static const char k_d11_wide_line_gs[] =
    "struct VSOutput {\n"
    "    float4 pos:SV_Position; float4 col0:COLOR0; float4 col1:COLOR1;\n"
    "    float4 fog:FOG;\n"
    "    float4 t0:TEXCOORD0; float4 t1:TEXCOORD1; float4 t2:TEXCOORD2; float4 t3:TEXCOORD3;\n"
    "    float4 t4:TEXCOORD4; float4 t5:TEXCOORD5; float4 t6:TEXCOORD6; float4 t7:TEXCOORD7;\n"
    "    float2 zclip:SV_ClipDistance0;\n"
    "};\n"
    "[maxvertexcount(4)]\n"
    "void main(line VSOutput v[2], inout TriangleStream<VSOutput> ts) {\n"
    "    float4 p0 = v[0].pos; float4 p1 = v[1].pos;\n"
    "    if (p0.w <= 0.0 || p1.w <= 0.0) return;\n"
    "    float2 wh = float2(ld_w, ld_h);\n"
    "    float2 d = (p1.xy / p1.w - p0.xy / p0.w) * wh * 0.5;\n"
    "    float l = length(d);\n"
    "    float2 n = l > 1e-5 ? float2(-d.y, d.x) / l : float2(0.0, 1.0);\n"
    "    float2 o = n / wh;\n"
    "    VSOutput a = v[0]; VSOutput b = v[0]; VSOutput c = v[1]; VSOutput e = v[1];\n"
    "    a.pos.xy += o * p0.w; b.pos.xy -= o * p0.w;\n"
    "    c.pos.xy += o * p1.w; e.pos.xy -= o * p1.w;\n"
    "    ts.Append(a); ts.Append(b); ts.Append(c); ts.Append(e);\n"
    "}\n";
static ID3D11GeometryShader* s_wl_gs;
static ID3D11Buffer*         s_wl_cb;
static int dx11_wide_line(const DX11DrawRecord* dr)
{
    static int st = -1;
    const u32 w = dr->rt_off ? dr->rt_w : s_d11.guest_w, h = dr->rt_off ? dr->rt_h : s_d11.guest_h;
    if (dr->topology != RSX_TOPOLOGY_LINES || w < 64u || h < 64u) return 0;   /* the 1024x1 grading table stays a plain line */
    if (st < 0) {
        st = 0;
        const char* e = getenv("CV_WIDE_LINES");
        if (!(e && e[0] == '0')) {
            char src[2560];
            const int n = snprintf(src, sizeof src, "cbuffer WL : register(b0) { float ld_w; float ld_h; float2 ld_pad; };\n%s", k_d11_wide_line_gs);
            ID3DBlob *b = NULL, *er = NULL;
            D3D11_BUFFER_DESC bd = {0};
            bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (n > 0 && n < (int)sizeof src &&
                SUCCEEDED(D3DCompile(src, (SIZE_T)n, "wide_line_gs", NULL, NULL, "main", "gs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &b, &er)) && b &&
                SUCCEEDED(ID3D11Device_CreateGeometryShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_wl_gs)) &&
                SUCCEEDED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_wl_cb))) st = 1;
            else dx11_log("[D3D11] wide-line shader failed, 1 px lines: %s\n", er ? (const char*)ID3D10Blob_GetBufferPointer(er) : "?");
            if (b) ID3D10Blob_Release(b);
            if (er) ID3D10Blob_Release(er);
        }
    }
    if (!st) return 0;
    static u32 cw, ch;
    if (cw != w || ch != h) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_wl_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return 0;
        ((float*)m.pData)[0] = (float)w; ((float*)m.pData)[1] = (float)h;
        ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_wl_cb, 0);
        cw = w; ch = h;
    }
    ID3D11DeviceContext_GSSetShader(s_d11.ctx, s_wl_gs, NULL, 0);
    ID3D11DeviceContext_GSSetConstantBuffers(s_d11.ctx, 0, 1, &s_wl_cb);
    return 1;
}

/* The frame's three streams, each in a dynamic buffer that grows as needed. */
typedef struct { ID3D11Buffer* buf; ID3D11ShaderResourceView* srv; u32 cap; } DX11VfBuf;
static DX11VfBuf s_vf_gdesc, s_vf_garena;
static int dx11_vf_send(ID3D11Buffer** buf, ID3D11ShaderResourceView** srv, u32* cap, const void* src, u32 bytes)
{
    if (!bytes) return 1;
    if (!*buf || *cap < bytes) {
        if (srv && *srv) { ID3D11ShaderResourceView_Release(*srv); *srv = NULL; }
        if (*buf) { ID3D11Buffer_Release(*buf); *buf = NULL; }
        u32 c = bytes + bytes / 2u; if (c < (1u << 20)) c = 1u << 20;
        c = (c + 0xFFFFu) & ~0xFFFFu;
        D3D11_BUFFER_DESC bd = {0};
        bd.ByteWidth = c; bd.Usage = D3D11_USAGE_DYNAMIC; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        bd.BindFlags = srv ? D3D11_BIND_SHADER_RESOURCE : D3D11_BIND_VERTEX_BUFFER;
        bd.MiscFlags = srv ? D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS : 0;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, buf))) { *buf = NULL; *cap = 0; return 0; }
        *cap = c;
        if (srv) {
            D3D11_SHADER_RESOURCE_VIEW_DESC vd = {0};
            vd.Format = DXGI_FORMAT_R32_TYPELESS; vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
            vd.BufferEx.NumElements = c / 4u; vd.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
            if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)*buf, &vd, srv))) { *srv = NULL; return 0; }
        }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)*buf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return 0;
    memcpy(m.pData, src, bytes);
    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)*buf, 0);
    return 1;
}
static void dx11_vf_upload(void)
{
    const int ok = dx11_vf_send(&s_d11.gpu_vb, NULL, &s_d11.gpu_vb_size, s_vf_rec, s_d11.cpu_vb_offset / DX11_VP_VERTEX_STRIDE * 8u)
                 & dx11_vf_send(&s_vf_gdesc.buf, &s_vf_gdesc.srv, &s_vf_gdesc.cap, s_vf_desc, s_vf_ndesc * 512u)
                 & dx11_vf_send(&s_vf_garena.buf, &s_vf_garena.srv, &s_vf_garena.cap, s_vf_arena, s_vf_used);
    if (!ok) { static int w = 0; if (w++ < 4) dx11_log("[D3D11] vertex upload failed\n"); }
    ID3D11ShaderResourceView* v[2] = { s_vf_gdesc.srv, s_vf_garena.srv };
    ID3D11DeviceContext_VSSetShaderResources(s_d11.ctx, 24, 2, v);
    if (getenv("CV_DX11_VFSTAT")) { static u32 n = 0; if (!(n++ % 200u))
        dx11_log("[VF] verts=%u desc=%u arena=%u KB records=%u\n", s_d11.cpu_vb_offset / 256u, s_vf_ndesc, s_vf_used >> 10, s_d11.draw_count); }
}

/* CV_DX11_GPUPROF=1: GPU time of every draw call of one frame in 100, grouped by
 * render target and by pixel program. Diagnostic: stalls on that frame. */
#define DX11_GP_MAX 1024u
static ID3D11Query *s_gp_q[DX11_GP_MAX + 1u], *s_gp_dj;
static struct { u32 rt, w, h, fpb, snap, verts, cmask, depth; } s_gp_i[DX11_GP_MAX];
static u32 s_gp_n; static int s_gp_on;
static void dx11_gp_begin(void)
{
    static int en = -1; static u32 f;
    if (en < 0) en = getenv("CV_DX11_GPUPROF") ? 1 : 0;
    s_gp_on = 0; s_gp_n = 0;
    if (!en || ++f % 100u) return;
    D3D11_QUERY_DESC q = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
    if (!s_gp_dj) {
        if (FAILED(ID3D11Device_CreateQuery(s_d11.device, &q, &s_gp_dj))) return;
        q.Query = D3D11_QUERY_TIMESTAMP;
        for (u32 i = 0; i <= DX11_GP_MAX; i++) ID3D11Device_CreateQuery(s_d11.device, &q, &s_gp_q[i]);
    }
    ID3D11DeviceContext_Begin(s_d11.ctx, (ID3D11Asynchronous*)s_gp_dj);
    s_gp_on = 1;
}
static void dx11_gp_draw(const DX11DrawRecord* dr, u32 verts)
{
    if (!s_gp_on || s_gp_n >= DX11_GP_MAX) return;
    s_gp_i[s_gp_n].rt = dr->rt_off; s_gp_i[s_gp_n].w = dr->rt_w; s_gp_i[s_gp_n].h = dr->rt_h; s_gp_i[s_gp_n].fpb = dr->fp_bytes;
    s_gp_i[s_gp_n].snap = dr->fp_snap; s_gp_i[s_gp_n].verts = verts; s_gp_i[s_gp_n].cmask = dr->cmask; s_gp_i[s_gp_n].depth = dr->depth_key;
    ID3D11DeviceContext_End(s_d11.ctx, (ID3D11Asynchronous*)s_gp_q[s_gp_n++]);
}
static void dx11_gp_end(void)
{
    if (!s_gp_on) return;
    s_gp_on = 0;
    ID3D11DeviceContext_End(s_d11.ctx, (ID3D11Asynchronous*)s_gp_q[s_gp_n]);
    ID3D11DeviceContext_End(s_d11.ctx, (ID3D11Asynchronous*)s_gp_dj);
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
    while (ID3D11DeviceContext_GetData(s_d11.ctx, (ID3D11Asynchronous*)s_gp_dj, &dj, sizeof dj, 0) == S_FALSE) Sleep(0);
    static UINT64 t[DX11_GP_MAX + 1u];
    for (u32 i = 0; i <= s_gp_n; i++) while (ID3D11DeviceContext_GetData(s_d11.ctx, (ID3D11Asynchronous*)s_gp_q[i], &t[i], 8, 0) == S_FALSE) Sleep(0);
    if (dj.Disjoint || !dj.Frequency || !s_gp_n) return;
    const double ms = 1000.0 / (double)dj.Frequency;
    dx11_log("[GPUPROF] total %.2f ms, %u draws\n", (double)(t[s_gp_n] - t[0]) * ms, s_gp_n);
    for (u32 a = 0; a < s_gp_n; ) {   /* passes: consecutive draws on one target */
        u32 b = a, v = 0;
        while (b < s_gp_n && s_gp_i[b].rt == s_gp_i[a].rt && s_gp_i[b].w == s_gp_i[a].w && !s_gp_i[b].cmask == !s_gp_i[a].cmask) v += s_gp_i[b++].verts;
        dx11_log("[GPUPROF] pass %3u-%3u rt=%08X %4ux%-4u cmask=%X verts=%6u  %.2f ms\n", a, b - 1u, s_gp_i[a].rt, s_gp_i[a].w, s_gp_i[a].h, s_gp_i[a].cmask, v, (double)(t[b] - t[a]) * ms);
        a = b;
    }
    for (u32 k = 0; k < 14u; k++) {
        u32 m = 0; UINT64 d = 0;
        for (u32 i = 0; i < s_gp_n; i++) if (t[i + 1u] - t[i] > d && s_gp_i[i].w != 0xFFFFu) { d = t[i + 1u] - t[i]; m = i; }
        if (!d) break;
        dx11_log("[GPUPROF]  top #%u rt=%08X %ux%u fp=%u verts=%u  %.2f ms\n", m, s_gp_i[m].rt, s_gp_i[m].w, s_gp_i[m].h, s_gp_i[m].fpb, s_gp_i[m].verts, (double)d * ms);
        s_gp_i[m].w = 0xFFFFu;
    }
}

static void dx11_render_frame(int do_present)
{
    if (!s_d11.initialized || !s_d11.device || !s_d11.ctx) return;

    /* Apply deferred resolution scale change */
    if (InterlockedExchange(&s_d11_res_dirty, 0)) {
        float want = s_d11_res_want;
        if (want >= 0.5f && want <= 4.0f && fabsf(want - s_d11.res_scale) > 0.01f) {
            s_d11.res_scale = want;
            dx11_create_scene_targets(dx11_rs_dim(s_d11.guest_w, want),
                                      dx11_rs_dim(s_d11.guest_h, want));
            for (u32 k = 0; k < s_d11.off_rt_count; k++) dx11_release_off_rt(&s_d11.off_rts[k]);
            for (u32 k = 0; k < s_d11.off_ds_count; k++) {
                dx11_release_off_ds(&s_d11.off_ds[k]);
            }
            s_d11.off_rt_count = s_d11.off_ds_count = 0;
        }
    }

    s_d11.frame_num++;

    /* Upload the frame's vertex data */
    if (s_vf_rec) {
        dx11_vf_flush();
        dx11_vf_upload();
    } else if (s_d11.cpu_vb_offset > 0 && s_d11.gpu_vb) {
        u32 bytes = s_d11.cpu_vb_offset;
        if (bytes > s_d11.gpu_vb_size) bytes = s_d11.gpu_vb_size;
        D3D11_MAPPED_SUBRESOURCE map;
        if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.gpu_vb, 0,
                                              D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            memcpy(map.pData, s_d11.cpu_vb, bytes);
            ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.gpu_vb, 0);
        }
    }

    /* Clear main scene RT + depth at start of frame */
    ID3D11DeviceContext_ClearRenderTargetView(s_d11.ctx, s_d11.scene_rtv, s_d11.clear_color);
    ID3D11DeviceContext_ClearDepthStencilView(s_d11.ctx, s_d11.scene_dsv,
                                              D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    static DX11TexMetaCB meta;   /* of the textures bound now */
    DX11OffDS* bound_ds = NULL;
    dx11_gp_begin();
    /* Track currently bound D3D11 state to skip redundant API calls */
    ID3D11VertexShader*      cur_vs   = NULL;
    ID3D11PixelShader*       cur_ps   = NULL;
    ID3D11RasterizerState*   cur_rs   = NULL;
    ID3D11DepthStencilState* cur_ds   = NULL;
    ID3D11BlendState*        cur_bs   = NULL;
    u32                      cur_vcb  = 0xFFFFFFFFu;
    u32                      cur_vtex = 0;
    u32                      cur_rt   = 0xFFFFFFFFu;
    u32                      cur_rt_w = 0, cur_rt_h = 0;
    u32                      cur_zeta = 0xFFFFFFFFu;
    u8                       cur_topo = 0xFFu;
    u32                      draws_executed = 0;
    u32                      draws_merged = 0;
    const int                trace = s_d11_trace_next;
    u32                      trace_n = 0;
    if (trace) s_d11_trace_next = 0;
    const int                merge_on = dx11_draw_merge_on();
    u32                      last_ps_snap = 0, last_ps_bytes = 0, last_ps_cube = 0, last_ps_alpha = 0;
    u8                       last_ps_exp = 0xFFu;
    int                      last_ps_idx = -1;
    /* b1 (FP constants) depends only on the frozen program bytes, the alpha
     * reference and the target format; b2 + SRVs only on the bound textures. */
    u32                      cur_cb1_snap = 0, cur_cb1_bytes = 0, cur_cb1_alpha = 0xFFFFFFFFu, cur_cb1_fmt = 0xFFFFFFFFu;
    int                      cur_tex_valid = 0;
    u32                      cur_tex_rt = 0, cur_tex_cube = 0;
    DX11TexBind              cur_tex[DX11_FP_TEX_UNITS];

    static ID3D11ShaderResourceView* k_null_srvs[16] = {0};

    if (s_d11.vp_input_layout) {
        UINT stride = s_vf_rec ? 8u : DX11_VP_VERTEX_STRIDE, off = 0;
        ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, s_d11.vp_input_layout);
        ID3D11DeviceContext_IASetVertexBuffers(s_d11.ctx, 0, 1, &s_d11.gpu_vb, &stride, &off);
    }

    for (u32 i = 0; i < s_d11.draw_count; i++) {
        const DX11DrawRecord* dr = &s_d11.draws[i];

        /* Clears and copies may (re)create targets that a bound SRV points at. */
        if (dr->is_clear || dr->is_copy) cur_tex_valid = 0;
        if (dr->is_clear) s_d11_diag.clears_off++;
        if (dr->is_copy) {
            s_d11_diag.copies++;
            if (cellGcmOffsetIsDisplay(dr->rt_off)) {
                s_d11_diag.disp_copies++;
                if (!dx11_find_off_rt(dr->copy_src)) s_d11_diag.disp_copy_miss++;
            }
        }

        /* 1. Offscreen Clear */
        if (dr->is_clear) {
            if (trace) dx11_log("[TRACE-CLEAR] before draw #%u: rt=%08X %ux%u zeta=%08X flags=%X depth=%.3f stencil=%u\n",
                                trace_n, dr->rt_off, dr->rt_w, dr->rt_h, dr->zeta_off, dr->clr_flags, dr->clr_depth, dr->clr_stencil);
            if (dr->rt_off) {
                DX11OffRT* ort = dx11_get_off_rt(dr->rt_off, dr->rt_w, dr->rt_h, dr->rt_fmt);
                if (ort) { ort->pair_ok = 0; if (dr->clr_flags & 0xF0u) ort->written = ++s_d11_write_clock; }
                if (ort && ort->rtv && (dr->clr_flags & 0xF0u))
                    ID3D11DeviceContext_ClearRenderTargetView(s_d11.ctx, ort->rtv, dr->cc);
                if (dr->zeta_off && (dr->clr_flags & 0x03u)) {
                    DX11OffDS* ods = dx11_get_off_ds(dr->zeta_off, dr->rt_w, dr->rt_h);
                    if (ods && ods->dsv) {
                        ods->written = ++s_d11_write_clock; ods->bytes_ok = 0;
                        UINT cf = ((dr->clr_flags & 1u) ? D3D11_CLEAR_DEPTH : 0u)
                                | ((dr->clr_flags & 2u) ? D3D11_CLEAR_STENCIL : 0u);
                        ID3D11DeviceContext_ClearDepthStencilView(s_d11.ctx, ods->dsv, cf, dr->clr_depth, dr->clr_stencil);
                    }
                }
            }
            continue;
        }

        /* 2. GPU-to-GPU Blit */
        if (dr->is_copy) {
            DX11OffRT* src_rt = dx11_find_off_rt(dr->copy_src);
            if (src_rt && cellGcmOffsetIsDisplay(dr->rt_off)) {
                /* The finished offscreen frame copied into the flip target:
                 * the display buffer is the scene target here (as D3D12's
                 * [DISPCOPY] path does with its backbuffer). */
                ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 16, k_null_srvs);
                dx11_blit_to_scene(src_rt, dr->copy_sx, dr->copy_sy, dr->copy_dx, dr->copy_dy, dr->copy_w, dr->copy_h);
                { static int n = 0; if (n++ < 3) dx11_log("[D3D11-DISPCOPY] %08X -> display %08X (%u,%u %ux%u)\n",
                      dr->copy_src, dr->rt_off, dr->copy_dx, dr->copy_dy, dr->copy_w, dr->copy_h); }
                /* Everything the blit changed is rebound by the next draw. */
                cur_vs = NULL; cur_ps = NULL; cur_rs = NULL; cur_ds = NULL; cur_bs = NULL;
                cur_topo = 0xFFu; cur_rt = 0xFFFFFFFFu; cur_zeta = 0xFFFFFFFFu;
                if (s_d11.vp_input_layout) {
                    UINT stride = s_vf_rec ? 8u : DX11_VP_VERTEX_STRIDE, off = 0;
                    ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, s_d11.vp_input_layout);
                    ID3D11DeviceContext_IASetVertexBuffers(s_d11.ctx, 0, 1, &s_d11.gpu_vb, &stride, &off);
                }
                continue;
            }
            DX11OffRT* dst_rt = dx11_get_off_rt(dr->rt_off, dr->rt_w, dr->rt_h, dr->rt_fmt);
            if (src_rt && dst_rt && src_rt->tex && dst_rt->tex) {
                dst_rt->pair_ok = 0; dst_rt->written = ++s_d11_write_clock;
                const float cs = src_rt->sc;
                D3D11_BOX box = { dx11_rs_px(dr->copy_sx, cs), dx11_rs_px(dr->copy_sy, cs), 0,
                                  dx11_rs_px(dr->copy_sx + dr->copy_w, cs), dx11_rs_px(dr->copy_sy + dr->copy_h, cs), 1 };
                if (cs == dst_rt->sc) ID3D11DeviceContext_CopySubresourceRegion(
                    s_d11.ctx, (ID3D11Resource*)dst_rt->tex, 0, dx11_rs_px(dr->copy_dx, cs), dx11_rs_px(dr->copy_dy, cs), 0,
                    (ID3D11Resource*)src_rt->tex, 0, &box);
                else { static int n = 0; if (n++ < 3) dx11_log("[D3D11] copy %08X -> %08X skipped: scales differ\n", dr->copy_src, dr->rt_off); }
            }
            continue;
        }

        /* 3. Regular Draw */
        if (dr->vertex_count == 0) { s_d11_diag.skip_zero++; continue; }
        if (dr->vs_idx < 0 || (u32)dr->vs_idx >= s_d11.vs_count) { s_d11_diag.skip_novs++; continue; }
        if (!dr->fp_snap || dr->fp_bytes < 16) { s_d11_diag.skip_nofp++; continue; }
        const int left_out = dx11_left_out(dr);
        if (left_out) {
            if (left_out == 1) {   /* the shadow map stays at the far distance, not at an old frame's */
                DX11OffRT* sm = dx11_get_off_rt(dr->rt_off, dr->rt_w, dr->rt_h, dr->rt_fmt);
                static const float far_moments[4] = {1, 1, 1, 1};
                if (sm && sm->rtv) { ID3D11DeviceContext_ClearRenderTargetView(s_d11.ctx, sm->rtv, far_moments); sm->pair_ok = 0; sm->written = ++s_d11_write_clock; }
            }
            { static u32 said; if (!((said >> left_out) & 1u)) { said |= 1u << left_out;
                dx11_log("[D3D11] option: %s left out\n", left_out == 1 ? "dynamic shadows" : left_out == 2 ? "depth of field" : "cutscene bars"); } }
            continue;
        }
        if (dr->rt_off) s_d11_diag.draws_off++; else s_d11_diag.draws_disp++;

        /* Resolve Pixel Shader */
        u32 cube_mask = 0;
        for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++)
            if (dr->tex[u].set && dr->tex[u].cube) cube_mask |= (1u << u);
        u32 alpha_func = 0;
        if ((dr->alpha_ctl >> 16) & 1u) {
            u32 af = (dr->alpha_ctl >> 8) & 0xFFu;
            if (af < 7u) alpha_func = 0x200u + af;
        }
        const u8* fp_ucode = s_d11.fp_arena + (dr->fp_snap - 1u);
        /* The frame's FP snapshots are deduplicated by content, so the same
         * fp_snap with the same key is the same pixel shader. */
        int ps_idx;
        if (dr->fp_snap == last_ps_snap && dr->fp_bytes == last_ps_bytes && dr->fp_exp32 == last_ps_exp &&
            cube_mask == last_ps_cube && alpha_func == last_ps_alpha) {
            ps_idx = last_ps_idx;
        } else {
            ps_idx = dx11_get_ps(fp_ucode, dr->fp_bytes, dr->fp_exp32, cube_mask, alpha_func);
            last_ps_snap = dr->fp_snap; last_ps_bytes = dr->fp_bytes; last_ps_exp = dr->fp_exp32;
            last_ps_cube = cube_mask; last_ps_alpha = alpha_func; last_ps_idx = ps_idx;
        }
        if (ps_idx < 0) { s_d11_diag.skip_ps++; continue; }

        /* Shadow maps and depth this draw reads: converted once after each time they were drawn */
        DX11OffDS* reads_depth = NULL;
        for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++) {
            if (!dr->tex[u].set) continue;
            DX11OffRT* pr = dx11_pair_source(&dr->tex[u]);
            if (pr && (pr->pair_ok || pr->off == dr->rt_off || pr->off == dr->rt_mrt[0] || pr->off == dr->rt_mrt[1] || pr->off == dr->rt_mrt[2])) pr = NULL;
            DX11OffDS* zs = pr ? NULL : dx11_depth_source(&dr->tex[u]);
            if (zs) { reads_depth = zs; if (zs->bytes_ok) zs = NULL; }
            if (!pr && !zs) continue;
            if (pr ? !dx11_pair_decode(pr) : !dx11_depth_bytes(zs)) continue;
            cur_vs = NULL; cur_ps = NULL; cur_rs = NULL; cur_ds = NULL; cur_bs = NULL;
            cur_topo = 0xFFu; cur_rt = 0xFFFFFFFFu; cur_zeta = 0xFFFFFFFFu; cur_tex_valid = 0;
            if (s_d11.vp_input_layout) ID3D11DeviceContext_IASetInputLayout(s_d11.ctx, s_d11.vp_input_layout);
        }

        /* Bind Render Target(s) & Depth */
        u32 target_w = s_d11.scene_w;
        u32 target_h = s_d11.scene_h;
        float scale_x = (float)s_d11.scene_w / (float)s_d11.guest_w;
        float scale_y = (float)s_d11.scene_h / (float)s_d11.guest_h;

        if (dr->rt_off != cur_rt || dr->zeta_off != cur_zeta ||
            (dr->rt_off != 0 && (dr->rt_w != cur_rt_w || dr->rt_h != cur_rt_h))) {
            /* Unbind PS SRVs first to avoid D3D11 RTV/SRV hazard */
            ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 16, k_null_srvs);
            cur_tex_valid = 0;
            s_d11_bound_rt0 = NULL; bound_ds = NULL;
            if (dr->rt_off == 0) {
                ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, 1, &s_d11.scene_rtv, s_d11.scene_dsv);
            } else {
                ID3D11RenderTargetView* rtvs[4] = {0};
                u32 nrt = 0;
                DX11OffRT* rt0 = dx11_get_off_rt(dr->rt_off, dr->rt_w, dr->rt_h, dr->rt_fmt);
                s_d11_bound_rt0 = rt0;
                if (rt0 && rt0->rtv) {
                    rt0->pair_ok = 0;
                    rtvs[nrt++] = rt0->rtv;
                    target_w = rt0->w; target_h = rt0->h;
                }
                for (u32 m = 0; m < 3 && nrt < 4; m++) {
                    if (dr->rt_mrt[m]) {
                        DX11OffRT* rtm = dx11_get_off_rt(dr->rt_mrt[m], dr->rt_w, dr->rt_h, dr->rt_fmt);
                        if (rtm && rtm->rtv) { rtm->pair_ok = 0; rtvs[nrt++] = rtm->rtv; }
                    }
                }
                ID3D11DepthStencilView* dsv = NULL;
                if (dr->zeta_off) {
                    DX11OffDS* ods = dx11_get_off_ds(dr->zeta_off, target_w, target_h);
                    if (ods) { dsv = ods->dsv; bound_ds = ods; }
                }
                ID3D11DeviceContext_OMSetRenderTargets(s_d11.ctx, nrt, rtvs, dsv);
            }
            cur_rt   = dr->rt_off;
            cur_zeta = dr->zeta_off;
            cur_rt_w = dr->rt_w;
            cur_rt_h = dr->rt_h;
        } else if (dr->rt_off != 0) {
            DX11OffRT* rt0 = dx11_find_off_rt_sz(dr->rt_off, dr->rt_w, dr->rt_h);
            if (rt0) { target_w = rt0->w; target_h = rt0->h; }
        }

        if (dr->cmask && s_d11_bound_rt0) s_d11_bound_rt0->written = ++s_d11_write_clock;
        if (bound_ds && (dr->depth_key & 0x6000u) == 0x6000u) {
            bound_ds->written = ++s_d11_write_clock;
            if (bound_ds != reads_depth) bound_ds->bytes_ok = 0;
        }

        /* Viewport */
        D3D11_VIEWPORT vp;
        if (dr->rt_off == 0) {
            float vx = dr->vp_w ? (float)dr->vp_x * scale_x : 0.0f;
            float vy = dr->vp_h ? (float)dr->vp_y * scale_y : 0.0f;
            float vw = dr->vp_w ? (float)dr->vp_w * scale_x : (float)target_w;
            float vh = dr->vp_h ? (float)dr->vp_h * scale_y : (float)target_h;
            vp.TopLeftX = vx; vp.TopLeftY = vy; vp.Width = vw; vp.Height = vh;
        } else {
            const float sc = dx11_rs_for(target_w, target_h);
            vp.TopLeftX = (dr->vp_w ? (float)dr->vp_x : 0.0f) * sc;
            vp.TopLeftY = (dr->vp_h ? (float)dr->vp_y : 0.0f) * sc;
            vp.Width    = (dr->vp_w ? (float)dr->vp_w : (float)target_w) * sc;
            vp.Height   = (dr->vp_h ? (float)dr->vp_h : (float)target_h) * sc;
        }
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        ID3D11DeviceContext_RSSetViewports(s_d11.ctx, 1, &vp);

        /* Bind VS + VP Constants (b0) */
        ID3D11VertexShader* vs = s_d11.vs_cache[dr->vs_idx].vs;
        if (vs != cur_vs) {
            ID3D11DeviceContext_VSSetShader(s_d11.ctx, vs, NULL, 0);
            cur_vs = vs;
        }
        if (dr->vtex_mask) {
            u32 key; memcpy(&key, dr->vtex, 4);
            if (key != cur_vtex) { dx11_vtex_bind(dr); cur_vtex = key; }
        }
        if (dr->vcb_idx != cur_vcb) {
            D3D11_MAPPED_SUBRESOURCE map;
            if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.cb_vp, 0,
                                                  D3D11_MAP_WRITE_DISCARD, 0, &map))) {
                memcpy(map.pData, s_d11.vcb_pool + (size_t)dr->vcb_idx * DX11_VP_CB_FLOATS, DX11_VP_CB_BYTES);
                ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.cb_vp, 0);
            }
            ID3D11DeviceContext_VSSetConstantBuffers(s_d11.ctx, 0, 1, &s_d11.cb_vp);
            cur_vcb = dr->vcb_idx;
        }

        /* Bind PS + PS Constants (b1) */
        if (dr->fp_snap != cur_cb1_snap || dr->fp_bytes != cur_cb1_bytes ||
            dr->alpha_ctl != cur_cb1_alpha || dr->rt_fmt != cur_cb1_fmt) {
            cur_cb1_snap = dr->fp_snap; cur_cb1_bytes = dr->fp_bytes;
            cur_cb1_alpha = dr->alpha_ctl; cur_cb1_fmt = dr->rt_fmt;
            static rsx_fp_constant_block s_fp_cb;
            int nconst = rsx_fp_collect_constants(fp_ucode, dr->fp_bytes, &s_fp_cb);
            if (nconst < 0) nconst = 0;
            u32 slots = nconst ? (u32)nconst : 1u;
            u32 bytes = (slots + 1u) * 16u; /* fp_constants[slots] + fp_alpha */
            if (bytes <= s_d11.cb_ps_size) {
                D3D11_MAPPED_SUBRESOURCE map;
                if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.cb_ps, 0,
                                                      D3D11_MAP_WRITE_DISCARD, 0, &map))) {
                    if (nconst > 0) memcpy(map.pData, s_fp_cb.values, (size_t)nconst * 16u);
                    else            memset(map.pData, 0, 16u);
                    float* fa = (float*)((u8*)map.pData + (size_t)slots * 16u);
                    fa[0] = rsx_fp_alpha_ref(dr->alpha_ctl & 0xFFu, dr->rt_fmt);
                    fa[1] = fa[2] = fa[3] = 0.0f;
                    ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.cb_ps, 0);
                }
                ID3D11DeviceContext_PSSetConstantBuffers(s_d11.ctx, 1, 1, &s_d11.cb_ps);
            }
        }

        /* Bind Textures, Samplers & DX11TexMeta (b2): skipped when this draw
         * binds the same textures as the previous one on the same target. */
        if (cur_tex_valid && dr->rt_off == cur_tex_rt && cube_mask == cur_tex_cube &&
            !memcmp(dr->tex, cur_tex, sizeof cur_tex)) goto textures_bound;
        cur_tex_valid = 1; cur_tex_rt = dr->rt_off; cur_tex_cube = cube_mask;
        memcpy(cur_tex, dr->tex, sizeof cur_tex);
        {
        ID3D11ShaderResourceView* srvs[16];
        ID3D11SamplerState*       samps[16];
        for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++) {
            const DX11TexBind* tb = &dr->tex[u];
            if (tb->set) {
                srvs[u]  = dx11_get_texture_srv(tb, dr->rt_off);
                samps[u] = dx11_get_sampler(tb->addr, tb->filter);
                u8 rm[4];
                rsx_texture_component_remap(tb->ctrl1, tb->fmt, rm);
                /* rm[0]=A, rm[1]=R, rm[2]=G, rm[3]=B -> shader expects .x=R, .y=G, .z=B, .w=A */
                meta.remap[u][0] = rm[1];
                meta.remap[u][1] = rm[2];
                meta.remap[u][2] = rm[3];
                meta.remap[u][3] = rm[0];
                if ((tb->fmt & 0x40u) && tb->w > 0 && tb->h > 0) {
                    meta.uv_scale[u][0] = 1.0f / (float)tb->w;
                    meta.uv_scale[u][1] = 1.0f / (float)tb->h;
                } else {
                    meta.uv_scale[u][0] = 1.0f;
                    meta.uv_scale[u][1] = 1.0f;
                }
                {   /* sRGB decode bits (TEXTURE_ADDRESS[23:20]) on colour formats 0x82..0x88, as in D3D12 */
                    const u32 bfmt = tb->fmt & 0x9Fu;
                    meta.uv_scale[u][2] = (bfmt >= 0x82u && bfmt <= 0x88u) ? (float)((tb->addr >> 20) & 7u) : 0.0f;
                    /* Y16_X16 read of a colour render target: the shader pairs the bytes (bit 128), as D3D12 does.
                     * Code Veronica's lighter keeps a variance shadow map this way; without it every lit pixel
                     * tests as shadowed and the scene stays black. */
                    DX11OffRT* prt = dx11_pair_source(tb);
                    if (prt) meta.uv_scale[u][2] = 128.0f;
                    if (prt && prt->pair_ok && prt != s_d11_bound_rt0) {   /* decoded already: the hardware filters it */
                        meta.uv_scale[u][2] = 64.0f;
                        srvs[u] = prt->pair_srv; samps[u] = s_d11.present_samp;
                    }
                }
                meta.uv_scale[u][3] = 0.0f;
            } else {
                srvs[u]  = ((cube_mask >> u) & 1u) ? s_d11.dummy_cube_srv : s_d11.dummy_2d_srv;
                samps[u] = s_d11.present_samp;
                meta.remap[u][0] = 0; meta.remap[u][1] = 1;
                meta.remap[u][2] = 2; meta.remap[u][3] = 3;
                meta.uv_scale[u][0] = 1.0f; meta.uv_scale[u][1] = 1.0f;
                meta.uv_scale[u][2] = 0.0f; meta.uv_scale[u][3] = 0.0f;
            }
        }
        {
            D3D11_MAPPED_SUBRESOURCE map;
            if (SUCCEEDED(ID3D11DeviceContext_Map(s_d11.ctx, (ID3D11Resource*)s_d11.cb_texmeta, 0,
                                                  D3D11_MAP_WRITE_DISCARD, 0, &map))) {
                meta.uv_scale[0][3] = dr->rt_off ? 1.0f / dx11_rs_for(target_w, target_h) : 1.0f / scale_x;   /* WPOS -> guest pixels */
                memcpy(map.pData, &meta, sizeof(meta));
                ID3D11DeviceContext_Unmap(s_d11.ctx, (ID3D11Resource*)s_d11.cb_texmeta, 0);
            }
            ID3D11DeviceContext_PSSetConstantBuffers(s_d11.ctx, 2, 1, &s_d11.cb_texmeta);
        }
        ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 16, srvs);
        ID3D11DeviceContext_PSSetSamplers(s_d11.ctx, 0, 16, samps);
        }
textures_bound:;
        {   /* needs the textures' meta: a specialised program is made for it */
            ID3D11PixelShader* ps = dx11_spec_ps(ps_idx, &meta, fp_ucode, dr->fp_bytes);
            if (ps != cur_ps) {
                ID3D11DeviceContext_PSSetShader(s_d11.ctx, ps, NULL, 0);
                cur_ps = ps;
            }
        }
        /* A snapshot of the bound target was sampled: it is stale after the next draw. */
        if (s_d11_fb_hit) { cur_tex_valid = 0; s_d11_fb_hit = 0; }

        /* Bind RS / DS / BS / Topology */
        static int zbias_on = -1;
        if (zbias_on < 0) { const char* e = getenv("CV_DX11_ZBIAS"); zbias_on = !(e && e[0] == '0'); }
        /* As in D3D12: lines have no faces, and translucent CULL_FRONT effects that
         * do not write depth (the Albinoid's lightning) are drawn double-sided. */
        u32 cull_key = dr->cull_key;
        if (dr->topology == RSX_TOPOLOGY_LINES || dr->topology == RSX_TOPOLOGY_LINE_STRIP ||
            ((cull_key & 3u) == 3u && dr->blend && !(dr->depth_key & 0x4000u))) cull_key &= ~3u;
        ID3D11RasterizerState* rs = dx11_get_rs(cull_key |
            ((zbias_on && dr->cmask && (dr->depth_key & 0x2000u) && dr->rt_off) ? 0x100u : 0u));
        if (rs != cur_rs) { ID3D11DeviceContext_RSSetState(s_d11.ctx, rs); cur_rs = rs; }

        ID3D11DepthStencilState* ds = dx11_get_ds(dr->depth_key);
        if (ds != cur_ds) { ID3D11DeviceContext_OMSetDepthStencilState(s_d11.ctx, ds, 0); cur_ds = ds; }

        ID3D11BlendState* bs = dx11_get_bs(dr->blend_key, dr->cmask);
        if (bs != cur_bs) { ID3D11DeviceContext_OMSetBlendState(s_d11.ctx, bs, NULL, 0xFFFFFFFFu); cur_bs = bs; }

        if (dr->topology != cur_topo) {
            ID3D11DeviceContext_IASetPrimitiveTopology(s_d11.ctx, dx11_topo_to_d3d(dr->topology));
            cur_topo = dr->topology;
        }

        u32 start_vert = dr->vb_byte_offset / DX11_VP_VERTEX_STRIDE;
        u32 run_verts  = dr->vertex_count;
        const u32 run_first = i;
        if (merge_on) {
            while (i + 1 < s_d11.draw_count &&
                   dx11_merge_pair(&s_d11.draws[i], &s_d11.draws[i + 1], run_verts)) {
                i++;
                run_verts += s_d11.draws[i].vertex_count;
                draws_merged++;
            }
        }
        if (trace && trace_n < DX11_TRACE_MAX) {
            if (!s_d11_trace_q[trace_n]) {
                D3D11_QUERY_DESC qd; qd.Query = D3D11_QUERY_OCCLUSION; qd.MiscFlags = 0;
                ID3D11Device_CreateQuery(s_d11.device, &qd, &s_d11_trace_q[trace_n]);
            }
        }
        if (trace && trace_n < DX11_TRACE_MAX && s_d11_trace_q[trace_n]) {
            DX11TraceDraw* ti = &s_d11_trace_info[trace_n];
            u32 nt = 0;
            for (u32 u = 0; u < DX11_FP_TEX_UNITS; u++) if (dr->tex[u].set) nt++;
            ti->idx = run_first; ti->rt = dr->rt_off; ti->w = dr->rt_w; ti->h = dr->rt_h; ti->zeta = dr->zeta_off;
            ti->verts = run_verts; ti->merged = i - run_first; ti->topo = dr->topology; ti->vs = (u32)dr->vs_idx;
            ti->fpb = dr->fp_bytes; ti->ntex = (u8)nt; ti->blend = dr->blend_key; ti->depth = dr->depth_key;
            ti->cull = dr->cull_key; ti->cmask = dr->cmask;
            {
                int o = 0; ti->td[0] = 0;
                for (u32 u = 0; u < DX11_FP_TEX_UNITS && o < 120; u++) {
                    const DX11TexBind* tb = &dr->tex[u];
                    if (!tb->set) continue;
                    const DX11OffRT* trt = tb->raw ? dx11_find_off_rt_sz(tb->raw, tb->w, tb->h) : NULL;
                    const char* kind = (trt && !(tb->h <= 4 && trt->h > 4)) ? "RT" : (tb->raw && dx11_find_off_ds(tb->raw)) ? "DS" : "";
                    o += snprintf(ti->td + o, sizeof ti->td - o, " %u:%02X %ux%u%s", u, tb->fmt & 0xFFu, tb->w, tb->h, kind);
                }
            }
            ID3D11DeviceContext_Begin(s_d11.ctx, (ID3D11Asynchronous*)s_d11_trace_q[trace_n]);
            ID3D11DeviceContext_Draw(s_d11.ctx, run_verts, start_vert);
            ID3D11DeviceContext_End(s_d11.ctx, (ID3D11Asynchronous*)s_d11_trace_q[trace_n]);
            trace_n++;
        } else {
            dx11_gp_draw(dr, run_verts);
            const int wide = dr->topology == RSX_TOPOLOGY_LINES && dx11_wide_line(dr);
            ID3D11DeviceContext_Draw(s_d11.ctx, run_verts, start_vert);
            if (wide) ID3D11DeviceContext_GSSetShader(s_d11.ctx, NULL, NULL, 0);
        }
        draws_executed++;
    }

    dx11_gp_end();
    /* Unbind all PS SRVs before present */
    ID3D11DeviceContext_PSSetShaderResources(s_d11.ctx, 0, 16, k_null_srvs);

    if (trace_n) dx11_trace_report(trace_n, draws_executed);
    dx11_service_readbacks();
    if (do_present) {
        dx11_present_to_backbuffer(1);
    }

    /* Diagnostics: per-frame counters, and every 5 s a summary + image probe. */
    s_d11_last_render++;
    s_d11_diag.frames++;
    if (do_present) s_d11_diag.presents++;
    s_d11_diag.records += s_d11.draw_count;
    if (s_d11.draw_count > s_d11_diag.max_records) s_d11_diag.max_records = s_d11.draw_count;
    s_d11_diag.draw_calls += draws_executed;
    s_d11_diag.merged += draws_merged;
    if (!s_d11.draw_count) s_d11_diag.empty_frames++;
    {
        ULONGLONG tnow = GetTickCount64();
        if (s_d11_diag.last == 0) s_d11_diag.last = tnow;
        if (tnow - s_d11_diag.last >= 5000 && s_d11_diag.frames) {
            const double fr = (double)s_d11_diag.frames;
            dx11_log("[STATS] %.1f s: frames=%u presents=%u empty=%u | per frame: records=%.0f (max %u) draw_calls=%.0f merged_away=%.0f"
                     " | draws to display=%.0f offscreen=%.0f | offscreen clears=%.1f copies=%.1f display_copies=%.2f (source missing %.2f)"
                     " | skipped: no_vs=%llu no_fp=%llu ps_fail=%llu empty=%llu | compile fails vs=%u ps=%u | refused blits=%u present fails=%u"
                     " | caches vs=%u ps=%u tex=%u offRT=%u offDS=%u\n",
                     (double)(tnow - s_d11_diag.last) / 1000.0, s_d11_diag.frames, s_d11_diag.presents, s_d11_diag.empty_frames,
                     s_d11_diag.records / fr, s_d11_diag.max_records, s_d11_diag.draw_calls / fr, s_d11_diag.merged / fr,
                     s_d11_diag.draws_disp / fr, s_d11_diag.draws_off / fr, s_d11_diag.clears_off / fr, s_d11_diag.copies / fr,
                     s_d11_diag.disp_copies / fr, s_d11_diag.disp_copy_miss / fr,
                     (unsigned long long)s_d11_diag.skip_novs, (unsigned long long)s_d11_diag.skip_nofp,
                     (unsigned long long)s_d11_diag.skip_ps, (unsigned long long)s_d11_diag.skip_zero,
                     s_d11_diag.vs_fail, s_d11_diag.ps_fail, s_d11_diag.blit_refused, s_d11_diag.present_fail,
                     s_d11.vs_count, s_d11.ps_count, s_d11.tex_count, s_d11.off_rt_count, s_d11.off_ds_count);
            dx11_image_probe(s_d11_diag.draws_disp, s_d11_diag.draws_off, s_d11_diag.disp_copies, s_d11_diag.disp_copy_miss,
                             s_d11_diag.skip_novs + s_d11_diag.skip_nofp + s_d11_diag.skip_ps);
            const ULONGLONG keep = tnow;
            memset(&s_d11_diag, 0, sizeof s_d11_diag);
            s_d11_diag.last = keep;
        }
    }

    /* Update hang watchdog & FPS title */
    InterlockedIncrement(&g_rsx_watch_frames);
    InterlockedExchange(&g_rsx_watch_draws, (LONG)draws_executed);

    s_d11.fps_frames++;
    ULONGLONG now = GetTickCount64();
    if (now - s_d11.last_fps_time >= 1000) {
        s_d11.cur_fps = (double)s_d11.fps_frames * 1000.0 / (double)(now - s_d11.last_fps_time);
        s_d11.fps_frames = 0;
        s_d11.last_fps_time = now;
        AcquireSRWLockExclusive(&s_d11_title_lock);
        snprintf(s_d11_title_buf, sizeof(s_d11_title_buf),
                 "%s [DX11 Experimental] | FPS: %.1f | draws: %u | %ux%u",
                 g_rsx_title_base, s_d11.cur_fps, draws_executed, s_d11.scene_w, s_d11.scene_h);
        InterlockedExchange(&s_d11_title_dirty, 1);
        ReleaseSRWLockExclusive(&s_d11_title_lock);
    }
}

static void dx11_reset_frame_recording(void)
{
    s_d11.merge_prim     = 0;
    s_d11.draw_count     = 0;
    s_d11.cpu_vb_offset  = 0;
    s_vf_cur = -1; s_vf_ndesc = 0; s_vf_used = 0;
    s_d11.vcb_count      = 0;
    s_d11.vcb_last_valid = 0;
    s_d11.fp_arena_used  = 0;
    s_d11.fp_nsnap       = 0;
    s_d11.fp_last_snap_idx = 0;
    s_d11_vtex_nsnap = 0; s_d11_vtex_used = 0;
}

/* ---------------------------------------------------------------------------
 * RSX Backend Callbacks
 * -----------------------------------------------------------------------*/
static int  d11_init(void* ud, u32 w, u32 h) { (void)ud; (void)w; (void)h; return 0; }
static void d11_shutdown(void* ud) { (void)ud; }
static void d11_begin_frame(void* ud) { (void)ud; }
static void d11_end_frame(void* ud) { (void)ud; }
static void d11_set_render_target(void* ud, const rsx_state* st) { (void)ud; s_d11.current_rsx_state = st; }
static void d11_set_viewport(void* ud, const rsx_state* st) { (void)ud; s_d11.current_rsx_state = st; }
static void d11_set_blend(void* ud, const rsx_state* st) { (void)ud; s_d11.current_rsx_state = st; }
static void d11_set_depth_stencil(void* ud, const rsx_state* st) { (void)ud; s_d11.current_rsx_state = st; }
static void d11_set_shader(void* ud, const rsx_state* st) { (void)ud; s_d11.current_rsx_state = st; }
static void d11_set_vertex_attribs(void* ud, const rsx_state* st) { (void)ud; s_d11.current_rsx_state = st; }

static void d11_bind_texture(void* ud, u32 unit, const rsx_texture_state* tex)
{
    (void)ud;
    if (!tex || unit >= DX11_FP_TEX_UNITS || !vm_base) return;
    u32 width  = (tex->image_rect >> 16) & 0xFFFFu;
    u32 height = tex->image_rect & 0xFFFFu;
    u32 format = (tex->format >> 8) & 0xFFu;
    u32 offset = tex->offset;
    if (width == 0 || height == 0) return;

    u32 base_fmt = format & 0x9Fu;
    if (base_fmt == 0x81 || base_fmt == 0x85 || base_fmt == 0x8B ||
        (base_fmt >= 0x86 && base_fmt <= 0x88) ||
        base_fmt == 0x9C || base_fmt == 0x9A || base_fmt == 0x95) {
        u32 ea = cellGcmResolveLocated((tex->format & 3u) == 1u, offset);
        DX11TexBind nt, *tb = &nt;
        memset(tb, 0, sizeof *tb);
        tb->set    = 1;
        tb->ea     = ea;
        tb->raw    = offset;
        tb->w      = width;
        tb->h      = height;
        tb->fmt    = format;
        tb->ctrl1  = tex->control1;
        tb->addr   = tex->address;
        tb->filter = tex->filter;
        tb->mips   = (tex->format >> 16) & 0xFFFFu;
        tb->pitch  = tex->control3 & 0xFFFFFu;
        tb->cube   = (tex->format & 4u) ? 1 : 0;
        if (memcmp(tb, &s_d11.cur_texs[unit], sizeof *tb)) { s_d11.cur_texs[unit] = *tb; s_d11_tex_gen++; }
    }
}

/* Record-time joining, as the D3D12 backend's early_merge_try: when no render
 * state, vertex constant, texture or guest memory changed since the previous
 * record and the vertices follow on, that record just grows. Draws the same
 * triangles in the same order; saves building thousands of records a frame. */
static u32 s_em_rs, s_em_vc, s_em_tex, s_em_epoch;
static int dx11_early_merge(const rsx_state* st, u8 topo, u32 vb_off, u32 emitted)
{
    if (!emitted || !s_d11.draw_count || !dx11_draw_merge_on()) return 0;
    if (topo != RSX_TOPOLOGY_TRIANGLES && topo != RSX_TOPOLOGY_LINES) return 0;
    if (st->rs_gen != s_em_rs || st->vc_gen != s_em_vc || s_d11_tex_gen != s_em_tex || g_gcm_drain_epoch != s_em_epoch) return 0;
    DX11DrawRecord* pv = &s_d11.draws[s_d11.draw_count - 1];
    if (pv->is_clear || pv->is_copy || pv->topology != topo || !pv->fp_snap || !pv->vertex_count) return 0;
    if (pv->vs_idx < 0 || (u32)pv->vs_idx >= s_d11.vs_count || s_d11.vs_cache[pv->vs_idx].uses_vid) return 0;
    if ((u64)pv->vb_byte_offset + (u64)pv->vertex_count * DX11_VP_VERTEX_STRIDE != (u64)vb_off) return 0;
    if (pv->vertex_count % (topo == RSX_TOPOLOGY_TRIANGLES ? 3u : 2u)) return 0;
    if ((u64)pv->vertex_count + emitted > DX11_DM_CAP_VERTS) return 0;
    s_em_base = pv->vertex_count;
    pv->vertex_count += emitted;
    return 1;
}
static void dx11_early_note(const rsx_state* st)
{
    s_em_base = 0;
    s_em_rs = st->rs_gen; s_em_vc = st->vc_gen; s_em_tex = s_d11_tex_gen; s_em_epoch = g_gcm_drain_epoch;
}

static void d11_draw_arrays(void* ud, u32 primitive, u32 first, u32 count)
{
    (void)ud;
    if (!s_d11.initialized || !s_d11.current_rsx_state) return;
    if (count == 0 || count > DX11_MAX_VERTICES) return;
    const rsx_state* st = s_d11.current_rsx_state;
    const int strip = (primitive == RSX_PRIMITIVE_TRIANGLE_STRIP || primitive == RSX_PRIMITIVE_TRIANGLE_FAN);

    /* RSX splits one primitive stream across several DRAW_ARRAYS entries of a
     * single BEGIN/END (at most 256 vertices each) and concatenates them before
     * assembling primitives (D3D12 backend: d3d12_draw_arrays). Recording each
     * entry as its own draw regroups the triangles out of phase (spikes) and
     * loses the triangles that join strip pieces (Code Veronica's inventory
     * icons: a 3-vertex strip plus one vertex). Extend the previous record. */
    if (s_d11.merge_prim == primitive && s_d11.draw_count > 0 && s_d11.merge_first_end == first &&
        s_d11.merge_epoch == st->begin_epoch && (primitive == RSX_PRIMITIVE_TRIANGLES || strip)) {
        DX11DrawRecord* pv = &s_d11.draws[s_d11.draw_count - 1];
        if (!pv->is_clear && !pv->is_copy && pv->fp_addr == st->shader_program &&
            pv->topology == RSX_TOPOLOGY_TRIANGLES &&
            pv->vb_byte_offset + pv->vertex_count * DX11_VP_VERTEX_STRIDE == s_d11.cpu_vb_offset) {
            if (primitive == RSX_PRIMITIVE_TRIANGLES) {
                u8 topo = 0;
                pv->vertex_count += dx11_upload_arrays(st, primitive, first, count, &topo);
            } else {
                /* Re-expand the whole strip/fan run in place of the record. */
                s_d11.cpu_vb_offset = pv->vb_byte_offset + s_em_base * DX11_VP_VERTEX_STRIDE;
                pv->vertex_count = s_em_base + dx11_upload_strip_list(st, s_d11.merge_strip_first,
                                                          first + count - s_d11.merge_strip_first,
                                                          primitive == RSX_PRIMITIVE_TRIANGLE_FAN);
            }
            s_d11.merge_first_end = first + count;
            return;
        }
    }

    if (s_d11.draw_count >= DX11_MAX_DRAWS) return;
    u32 vb_off = s_d11.cpu_vb_offset;
    u8  topo = 0;
    u32 emitted;
    if (strip) { emitted = dx11_upload_strip_list(st, first, count, primitive == RSX_PRIMITIVE_TRIANGLE_FAN); topo = (u8)RSX_TOPOLOGY_TRIANGLES; }
    else       emitted = dx11_upload_arrays(st, primitive, first, count, &topo);

    if (primitive == RSX_PRIMITIVE_TRIANGLES || strip) {
        s_d11.merge_prim        = primitive;
        s_d11.merge_first_end   = first + count;
        s_d11.merge_strip_first = first;
        s_d11.merge_epoch       = st->begin_epoch;
    } else {
        s_d11.merge_prim = 0;   /* any other primitive breaks the stream */
    }
    if (!emitted) {
        /* A strip head too short to draw on its own still anchors the run. */
        if (strip && count < 3) {
            DX11DrawRecord* dr = &s_d11.draws[s_d11.draw_count++];
            dx11_fill_draw_record(dr, st, vb_off, 0, (u8)RSX_TOPOLOGY_TRIANGLES);
            dx11_early_note(st);
        } else {
            s_d11.merge_prim = 0;
        }
        return;
    }

    if (dx11_early_merge(st, topo, vb_off, emitted)) return;
    DX11DrawRecord* dr = &s_d11.draws[s_d11.draw_count++];
    dx11_fill_draw_record(dr, st, vb_off, emitted, topo);
    dx11_early_note(st);
}

static void d11_draw_indexed(void* ud, u32 primitive, u32 first, u32 count)
{
    (void)ud;
    if (!s_d11.initialized || !s_d11.current_rsx_state) { s_d11.merge_prim = 0; return; }
    if (count == 0 || count > DX11_MAX_VERTICES) { s_d11.merge_prim = 0; return; }
    const rsx_state* st = s_d11.current_rsx_state;
    const u32 key = 0x100u | primitive;   /* indexed streams never join non-indexed ones */

    /* Same BEGIN/END concatenation as d11_draw_arrays for indexed triangle
     * lists: the fluid arrives as ~3000 DRAW_INDEX_ARRAY batches of 256 (not a
     * multiple of 3), so each batch after the first assembled out of phase. */
    if (primitive == RSX_PRIMITIVE_TRIANGLES && s_d11.merge_prim == key && s_d11.draw_count > 0 &&
        s_d11.merge_first_end == first && s_d11.merge_epoch == st->begin_epoch) {
        DX11DrawRecord* pv = &s_d11.draws[s_d11.draw_count - 1];
        if (!pv->is_clear && !pv->is_copy && pv->fp_addr == st->shader_program &&
            pv->topology == RSX_TOPOLOGY_TRIANGLES &&
            pv->vb_byte_offset + pv->vertex_count * DX11_VP_VERTEX_STRIDE == s_d11.cpu_vb_offset) {
            u8 topo = 0;
            pv->vertex_count += dx11_upload_indexed(st, primitive, first, count, &topo);
            dx11_vf_flush();
            s_d11.merge_first_end = first + count;
            return;
        }
    }
    s_d11.merge_prim = 0;
    if (s_d11.draw_count >= DX11_MAX_DRAWS) return;

    u32 vb_off = s_d11.cpu_vb_offset;
    u8  topo = 0;
    u32 emitted = dx11_upload_indexed(st, primitive, first, count, &topo);
    dx11_vf_flush();
    if (!emitted) return;
    if (primitive == RSX_PRIMITIVE_TRIANGLES) {
        s_d11.merge_prim      = key;
        s_d11.merge_first_end = first + count;
        s_d11.merge_epoch     = st->begin_epoch;
    }

    if (dx11_early_merge(st, topo, vb_off, emitted)) return;
    DX11DrawRecord* dr = &s_d11.draws[s_d11.draw_count++];
    dx11_fill_draw_record(dr, st, vb_off, emitted, topo);
    dx11_early_note(st);
}

static void d11_clear(void* ud, u32 flags, u32 color, float depth, u8 stencil)
{
    (void)ud;
    s_d11.merge_prim = 0;
    float cc[4] = {
        ((color >> 16) & 0xFFu) / 255.0f,
        ((color >>  8) & 0xFFu) / 255.0f,
        ( color        & 0xFFu) / 255.0f,
        ((color >> 24) & 0xFFu) / 255.0f
    };

    u32 rt_w = 0, rt_h = 0, mrt[3] = {0, 0, 0};
    u32 rt = dx11_current_rt_off(&rt_w, &rt_h, mrt);
    if (rt != 0) {
        if (s_d11.draw_count < DX11_MAX_DRAWS) {
            DX11DrawRecord* dr = &s_d11.draws[s_d11.draw_count++];
            memset(dr, 0, sizeof(*dr));
            dr->is_clear    = 1;
            dr->rt_off      = rt;
            memcpy(dr->rt_mrt, mrt, sizeof(mrt));
            dr->rt_w        = rt_w;
            dr->rt_h        = rt_h;
            dr->rt_fmt      = s_d11.current_rsx_state ? s_d11.current_rsx_state->surface_format : 0;
            dr->zeta_off    = s_d11.current_rsx_state ? s_d11.current_rsx_state->surface_zeta_offset : 0;
            memcpy(dr->cc, cc, sizeof(cc));
            dr->clr_flags   = flags;
            dr->clr_depth   = depth;
            dr->clr_stencil = stencil;
        }
        return;
    }

    memcpy(s_d11.clear_color, cc, sizeof(cc));

    int have_display_draws = 0;
    for (u32 i = 0; i < s_d11.draw_count; i++) {
        if (dx11_record_is_display(&s_d11.draws[i])) {
            have_display_draws = 1;
            break;
        }
    }
    if (!have_display_draws) return;

    if (s_d11.draw_count > s_d11.frame_draws_max) s_d11.frame_draws_max = s_d11.draw_count;
    unsigned fc = cellGcm_flip_request_count();
    if (fc != 0) {
        if (fc == s_d11.last_present_flip) return;
        if (s_d11.frame_draws_max > 16 && s_d11.draw_count < s_d11.frame_draws_max / 4 &&
            fc - s_d11.last_present_flip < 2)
            return;
        s_d11.last_present_flip = fc;
        s_d11.frame_draws_max -= s_d11.frame_draws_max / 16;
        if (s_d11.draw_count > s_d11.frame_draws_max) s_d11.frame_draws_max = s_d11.draw_count;
    }

    if (s_d11.initialized) {
        dx11_render_frame(1);
        s_d11.clear_presents++;
    }
    dx11_reset_frame_recording();
}

static void d11_present(void* ud, u32 buffer_id)
{
    (void)ud; (void)buffer_id;
    int flip_has_display = (s_d11.draw_count == 0);
    for (u32 i = 0; i < s_d11.draw_count; i++) {
        if (dx11_record_is_display(&s_d11.draws[i])) {
            flip_has_display = 1;
            break;
        }
    }
    if (s_d11.initialized && flip_has_display) {
        dx11_render_frame(1);
        dx11_reset_frame_recording();
        return;
    }
    /* Held flip: the batch is offscreen work only and keeps accumulating. If
     * that lasts 5 s with no frame rendered at all, say so: this is exactly a
     * "no image" case, and render_frame's own summary never runs. */
    static u32 held;
    static ULONGLONG held_since, last_render_seen;
    const ULONGLONG tnow = GetTickCount64();
    if (s_d11_last_render != last_render_seen) { last_render_seen = s_d11_last_render; held = 0; held_since = tnow; }
    if (!held_since) held_since = tnow;
    held++;
    if (tnow - held_since >= 5000) {
        u32 off = 0, clr = 0, cpy = 0;
        for (u32 i = 0; i < s_d11.draw_count; i++) {
            if (s_d11.draws[i].is_clear) clr++; else if (s_d11.draws[i].is_copy) cpy++; else off++;
        }
        dx11_log("[IMAGE] NO FRAME for %.1f s: %u flips held because no record targets the display buffer"
                 " (pending records=%u: offscreen draws=%u clears=%u copies=%u, vertex arena %u KB of %u KB)\n",
                 (double)(tnow - held_since) / 1000.0, held, s_d11.draw_count, off, clr, cpy,
                 s_d11.cpu_vb_offset / 1024u, DX11_VB_BYTES / 1024u);
        held = 0; held_since = tnow;
    }
}

/* ---------------------------------------------------------------------------
 * D3D11 Device & Built-in Resource Initialization
 * -----------------------------------------------------------------------*/
static int dx11_init_device(u32 width, u32 height)
{
    static const D3D_FEATURE_LEVEL fls[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };

    HRESULT hr = D3D11CreateDevice(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0,
        fls, (UINT)(sizeof(fls) / sizeof(fls[0])), D3D11_SDK_VERSION,
        &s_d11.device, &s_d11.feature_level, &s_d11.ctx);
    if (FAILED(hr)) {
        dx11_log("[D3D11] Hardware device failed (0x%08lX), trying WARP (software, very slow)\n", (unsigned long)hr);
        hr = D3D11CreateDevice(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, 0,
            fls, (UINT)(sizeof(fls) / sizeof(fls[0])), D3D11_SDK_VERSION,
            &s_d11.device, &s_d11.feature_level, &s_d11.ctx);
        if (FAILED(hr)) return -1;
    }

    /* Log adapter info & create SwapChain via DXGI factory */
    IDXGIDevice* dxgi_dev = NULL;
    IDXGIAdapter* adapter = NULL;
    IDXGIFactory* factory = NULL;
    hr = ID3D11Device_QueryInterface(s_d11.device, &IID_IDXGIDevice, (void**)&dxgi_dev);
    if (FAILED(hr) || !dxgi_dev) return -1;
    IDXGIDevice_GetAdapter(dxgi_dev, &adapter);
    if (adapter) {
        DXGI_ADAPTER_DESC ad = {0};
        if (SUCCEEDED(IDXGIAdapter_GetDesc(adapter, &ad))) {
            char name[128] = {0};
            WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, name, sizeof(name) - 1, NULL, NULL);
            dx11_log("[D3D11] Adapter: %s (VRAM=%u MB, Shared=%u MB, FL=0x%X)\n",
                    name,
                    (unsigned)(ad.DedicatedVideoMemory / (1024ULL * 1024ULL)),
                    (unsigned)(ad.SharedSystemMemory / (1024ULL * 1024ULL)),
                    (unsigned)s_d11.feature_level);
            fflush(stderr);
        }
        IDXGIAdapter_GetParent(adapter, &IID_IDXGIFactory, (void**)&factory);
    }

    if (!factory) {
        if (adapter) IDXGIAdapter_Release(adapter);
        IDXGIDevice_Release(dxgi_dev);
        return -1;
    }

    /* Check tearing support on IDXGIFactory5 */
    IDXGIFactory5* f5 = NULL;
    if (SUCCEEDED(IDXGIFactory_QueryInterface(factory, &IID_IDXGIFactory5, (void**)&f5)) && f5) {
        BOOL tear = FALSE;
        if (SUCCEEDED(IDXGIFactory5_CheckFeatureSupport(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tear, sizeof(tear))) && tear)
            s_d11.allow_tearing = 1;
        IDXGIFactory5_Release(f5);
    }

    RECT rc; GetClientRect(s_d11.hwnd, &rc);
    u32 cw = (rc.right > rc.left) ? (u32)(rc.right - rc.left) : width;
    u32 ch = (rc.bottom > rc.top) ? (u32)(rc.bottom - rc.top) : height;
    s_d11.disp_w = cw;
    s_d11.disp_h = ch;

    DXGI_SWAP_CHAIN_DESC scd = {0};
    scd.BufferCount        = 2;
    scd.BufferDesc.Width   = cw;
    scd.BufferDesc.Height  = ch;
    scd.BufferDesc.Format  = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow       = s_d11.hwnd;
    scd.SampleDesc.Count   = 1;
    scd.Windowed           = TRUE;
    scd.SwapEffect         = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scd.Flags              = s_d11.allow_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

    hr = IDXGIFactory_CreateSwapChain(factory, (IUnknown*)s_d11.device, &scd, &s_d11.swap_chain);
    if (SUCCEEDED(hr)) {
        s_d11.flip_model = 1;
    } else {
        /* Fallback for Windows 7 / older drivers without FLIP_DISCARD */
        s_d11.allow_tearing = 0;
        s_d11.flip_model    = 0;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        scd.Flags      = 0;
        hr = IDXGIFactory_CreateSwapChain(factory, (IUnknown*)s_d11.device, &scd, &s_d11.swap_chain);
    }
    IDXGIFactory_MakeWindowAssociation(factory, s_d11.hwnd, DXGI_MWA_NO_ALT_ENTER);
    IDXGIFactory_Release(factory);
    if (adapter) IDXGIAdapter_Release(adapter);
    IDXGIDevice_Release(dxgi_dev);
    if (FAILED(hr) || !s_d11.swap_chain) return -1;

    if (dx11_create_backbuffer_rtv() != 0) return -1;
    if (dx11_create_scene_targets(dx11_rs_dim(width, s_d11.res_scale),
                                  dx11_rs_dim(height, s_d11.res_scale)) != 0) return -1;

    /* Dynamic GPU vertex buffer */
    s_d11.gpu_vb_size = dx11_vf_on() ? 0u : DX11_VB_BYTES;
    if (!dx11_vf_on()) {
        D3D11_BUFFER_DESC bd = {0};
        bd.ByteWidth      = s_d11.gpu_vb_size;
        bd.Usage          = D3D11_USAGE_DYNAMIC;
        bd.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_d11.gpu_vb))) return -1;
    }

    /* Constant buffers: b0 (VPConst), b1 (PSConstants), b2 (DX11TexMeta), present_cb */
    {
        D3D11_BUFFER_DESC bd = {0};
        bd.Usage          = D3D11_USAGE_DYNAMIC;
        bd.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        bd.ByteWidth = (DX11_VP_CB_BYTES + 15u) & ~15u;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_d11.cb_vp))) return -1;

        s_d11.cb_ps_size = (RSX_FP_MAX_INLINE_CONSTANTS + 1u) * 16u;
        bd.ByteWidth = s_d11.cb_ps_size;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_d11.cb_ps))) return -1;

        bd.ByteWidth = (sizeof(DX11TexMetaCB) + 15u) & ~15u;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_d11.cb_texmeta))) return -1;

        bd.ByteWidth = (sizeof(DX11PresentCB) + 15u) & ~15u;
        if (FAILED(ID3D11Device_CreateBuffer(s_d11.device, &bd, NULL, &s_d11.present_cb))) return -1;
    }

    /* Dummy 1x1 white 2D and Cube textures */
    {
        u32 white = 0xFFFFFFFFu;
        D3D11_SUBRESOURCE_DATA init2d = { &white, 4, 4 };
        D3D11_TEXTURE2D_DESC td = {0};
        td.Width = td.Height = td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, &init2d, &s_d11.dummy_2d_tex))) return -1;
        if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)s_d11.dummy_2d_tex, NULL, &s_d11.dummy_2d_srv))) return -1;

        D3D11_SUBRESOURCE_DATA initcube[6];
        for (int f = 0; f < 6; f++) { initcube[f].pSysMem = &white; initcube[f].SysMemPitch = 4; initcube[f].SysMemSlicePitch = 4; }
        td.ArraySize = 6;
        td.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
        if (FAILED(ID3D11Device_CreateTexture2D(s_d11.device, &td, initcube, &s_d11.dummy_cube_tex))) return -1;
        D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {0};
        srvd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
        srvd.TextureCube.MipLevels = 1;
        if (FAILED(ID3D11Device_CreateShaderResourceView(s_d11.device, (ID3D11Resource*)s_d11.dummy_cube_tex, &srvd, &s_d11.dummy_cube_srv))) return -1;
    }

    /* Default present/UI state objects */
    {
        D3D11_SAMPLER_DESC sd = {0};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxAnisotropy = 1; sd.ComparisonFunc = D3D11_COMPARISON_NEVER; sd.MaxLOD = D3D11_FLOAT32_MAX;
        ID3D11Device_CreateSamplerState(s_d11.device, &sd, &s_d11.present_samp);

        D3D11_RASTERIZER_DESC rd = {0};
        rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE;
        ID3D11Device_CreateRasterizerState(s_d11.device, &rd, &s_d11.nocull_rs);

        D3D11_DEPTH_STENCIL_DESC dd = {0};
        dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        ID3D11Device_CreateDepthStencilState(s_d11.device, &dd, &s_d11.nodst_ds);

        D3D11_BLEND_DESC bd = {0};
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        ID3D11Device_CreateBlendState(s_d11.device, &bd, &s_d11.noblend_bs);

        bd.RenderTarget[0].BlendEnable    = TRUE;
        bd.RenderTarget[0].SrcBlend       = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend      = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp        = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha  = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOpAlpha   = D3D11_BLEND_OP_ADD;
        ID3D11Device_CreateBlendState(s_d11.device, &bd, &s_d11.uiblend_bs);
    }

    /* Compile built-in Present & UI shaders */
    {
        ID3DBlob* b = NULL;
        if (FAILED(D3DCompile(k_present_vs_hlsl, strlen(k_present_vs_hlsl), "present_vs", NULL, NULL, "main", "vs_5_0", 0, 0, &b, NULL))) return -1;
        ID3D11Device_CreateVertexShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_d11.present_vs);
        ID3D10Blob_Release(b); b = NULL;

        if (FAILED(D3DCompile(k_present_ps_hlsl, strlen(k_present_ps_hlsl), "present_ps", NULL, NULL, "main", "ps_5_0", 0, 0, &b, NULL))) return -1;
        ID3D11Device_CreatePixelShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_d11.present_ps);
        ID3D10Blob_Release(b); b = NULL;

        if (FAILED(D3DCompile(k_ui_vs_hlsl, strlen(k_ui_vs_hlsl), "ui_vs", NULL, NULL, "main", "vs_5_0", 0, 0, &b, NULL))) return -1;
        ID3D11Device_CreateVertexShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_d11.ui_vs);
        D3D11_INPUT_ELEMENT_DESC uie[3] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0,  8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 }
        };
        ID3D11Device_CreateInputLayout(s_d11.device, uie, 3, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), &s_d11.ui_layout);
        ID3D10Blob_Release(b); b = NULL;

        if (FAILED(D3DCompile(k_ui_ps_color_hlsl, strlen(k_ui_ps_color_hlsl), "ui_ps_c", NULL, NULL, "main", "ps_5_0", 0, 0, &b, NULL))) return -1;
        ID3D11Device_CreatePixelShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_d11.ui_ps_color);
        ID3D10Blob_Release(b); b = NULL;

        if (FAILED(D3DCompile(k_ui_ps_tex_hlsl, strlen(k_ui_ps_tex_hlsl), "ui_ps_t", NULL, NULL, "main", "ps_5_0", 0, 0, &b, NULL))) return -1;
        ID3D11Device_CreatePixelShader(s_d11.device, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &s_d11.ui_ps_tex);
        ID3D10Blob_Release(b); b = NULL;
    }

    return 0;
}

/* ---------------------------------------------------------------------------
 * Public API
 * -----------------------------------------------------------------------*/
int rsx_d3d11_backend_init(u32 width, u32 height, const char* title)
{
    const int no_aniso = s_d11.no_forced_aniso;   /* set by the title before this runs */
    memset(&s_d11, 0, sizeof(s_d11));
    s_d11.no_forced_aniso = no_aniso;
    s_d11.guest_w   = width ? width : 1280u;
    s_d11.guest_h   = height ? height : 720u;
    s_d11.res_scale = 1.0f;
    s_d11.clear_color[3] = 1.0f;
    QueryPerformanceFrequency(&s_d11.qpc_freq);
    QueryPerformanceCounter(&s_d11.last_present_qpc);
    timeBeginPeriod(1);

    snprintf(g_rsx_title_base, sizeof(g_rsx_title_base), "%s", title ? title : "ps3recomp");

    {
        const char* e = getenv("RES_SCALE");
        float f = e ? (float)atof(e) : 1.0f;
        if (f >= 0.5f && f <= 4.0f) s_d11.res_scale = f;
    }
    {
        const char* e = getenv("VSYNC");
        if (e) InterlockedExchange(&s_d11_vsync, atoi(e) ? 1 : 0);
    }
    {
        const char* e = getenv("CV_SHARPNESS");
        if (e) rsx_d3d11_set_sharpness(atoi(e));
        e = getenv("AA_MODE");
        if (e) rsx_d3d11_set_aa(!_stricmp(e, "fxaa") ? 1 : !_stricmp(e, "smaa") ? 2 : atoi(e));
    }
    {
        const char* e = getenv("CV_BRIGHTNESS");
        const char* c = getenv("CV_CONTRAST");
        if (e || c) rsx_d3d11_set_color_adjust(e ? atoi(e) : 0, c ? atoi(c) : 100);
    }
    {
        const char* e = getenv("CV_SATURATION");
        if (e) rsx_d3d11_set_saturation(atoi(e));
    }

    s_d11.cpu_vb   = (u8*)malloc(dx11_vf_on() ? 16u : DX11_VB_BYTES);
    s_d11.draws    = (DX11DrawRecord*)calloc(DX11_MAX_DRAWS, sizeof(DX11DrawRecord));
    s_d11.vcb_pool = (float*)calloc((size_t)DX11_MAX_VCB_POOL * DX11_VP_CB_FLOATS, sizeof(float));
    s_d11.fp_arena = (u8*)malloc(DX11_FP_ARENA_BYTES);
    if (!dx11_vf_alloc() || !s_d11.cpu_vb || !s_d11.draws || !s_d11.vcb_pool || !s_d11.fp_arena) {
        dx11_log("[D3D11] ERROR: Out of host memory for staging buffers\n");
        return -1;
    }

    s_d11.hwnd = dx11_create_window(s_d11.guest_w, s_d11.guest_h, title);
    if (!s_d11.hwnd) {
        dx11_log("[D3D11] ERROR: Window creation failed\n");
        return -1;
    }

    if (dx11_init_device(s_d11.guest_w, s_d11.guest_h) != 0) {
        dx11_log("[D3D11] ERROR: D3D11 device/swapchain initialization failed\n");
        return -1;
    }

    /* Apply initial window mode from environment */
    {
        const char* wm = getenv("WINDOW_MODE");
        if (wm) {
            if (_stricmp(wm, "borderless") == 0 || strcmp(wm, "1") == 0) dx11_apply_window_mode(1);
            else if (_stricmp(wm, "fullscreen") == 0 || strcmp(wm, "2") == 0) dx11_apply_window_mode(2);
        }
    }

    memset(&s_d3d11_backend, 0, sizeof(s_d3d11_backend));
    s_d3d11_backend.userdata           = &s_d11;
    s_d3d11_backend.init               = d11_init;
    s_d3d11_backend.shutdown           = d11_shutdown;
    s_d3d11_backend.begin_frame        = d11_begin_frame;
    s_d3d11_backend.end_frame          = d11_end_frame;
    s_d3d11_backend.present            = d11_present;
    s_d3d11_backend.clear              = d11_clear;
    s_d3d11_backend.set_render_target  = d11_set_render_target;
    s_d3d11_backend.set_viewport       = d11_set_viewport;
    s_d3d11_backend.set_blend          = d11_set_blend;
    s_d3d11_backend.set_depth_stencil  = d11_set_depth_stencil;
    s_d3d11_backend.set_shader         = d11_set_shader;
    s_d3d11_backend.set_vertex_attribs = d11_set_vertex_attribs;
    s_d3d11_backend.draw_arrays        = d11_draw_arrays;
    s_d3d11_backend.draw_indexed       = d11_draw_indexed;
    s_d3d11_backend.bind_texture       = d11_bind_texture;
    rsx_set_backend(&s_d3d11_backend);

    s_d11.initialized   = 1;
    s_d11.last_fps_time = GetTickCount64();
    dx11_log("[D3D11] Backend ready: %ux%u (scene %ux%u, FL 0x%X, flip=%d, tearing=%d, merge=%d)\n",
             s_d11.guest_w, s_d11.guest_h, s_d11.scene_w, s_d11.scene_h,
             (unsigned)s_d11.feature_level, s_d11.flip_model, s_d11.allow_tearing, dx11_draw_merge_on());
    if (s_d11.feature_level < D3D_FEATURE_LEVEL_11_0)
        dx11_log("[D3D11] WARNING: feature level below 11_0; the game's shaders are shader model 5 and may fail on this GPU\n");
    s_d11_diag.last = GetTickCount64();
    return 0;
}

void rsx_d3d11_backend_shutdown(void)
{
    if (!s_d11.initialized) return;
    rsx_set_backend(NULL);
    if (s_spec_thread) {
        InterlockedExchange(&s_spec_stop, 1); ReleaseSemaphore(s_spec_sem, 1, NULL);
        WaitForSingleObject(s_spec_thread, 5000); CloseHandle(s_spec_thread); s_spec_thread = NULL;
        for (u32 i = 0; i < DX11_SPEC_MAX; i++) if (s_spec[i].ps) { ID3D11PixelShader_Release(s_spec[i].ps); s_spec[i].ps = NULL; }
    }

    for (u32 i = 0; i < s_d11.vs_count; i++) if (s_d11.vs_cache[i].vs) ID3D11VertexShader_Release(s_d11.vs_cache[i].vs);
    for (u32 i = 0; i < s_d11.ps_count; i++) if (s_d11.ps_cache[i].ps) ID3D11PixelShader_Release(s_d11.ps_cache[i].ps);
    for (u32 i = 0; i < s_d11.tex_count; i++) {
        if (s_d11.tex_cache[i].srv) ID3D11ShaderResourceView_Release(s_d11.tex_cache[i].srv);
        if (s_d11.tex_cache[i].tex) ID3D11Texture2D_Release(s_d11.tex_cache[i].tex);
    }
    for (u32 i = 0; i < s_d11.off_rt_count; i++)
        dx11_release_off_rt(&s_d11.off_rts[i]);
    dx11_post_shutdown();
    s_d11_bound_rt0 = NULL;
    for (u32 i = 0; i < s_d11.off_ds_count; i++) {
        dx11_release_off_ds(&s_d11.off_ds[i]);
    }
    for (u32 i = 0; i < s_d11.rs_count; i++) if (s_d11.rs_cache[i].state) ID3D11RasterizerState_Release(s_d11.rs_cache[i].state);
    for (u32 i = 0; i < s_d11.ds_count; i++) if (s_d11.ds_cache[i].state) ID3D11DepthStencilState_Release(s_d11.ds_cache[i].state);
    for (u32 i = 0; i < s_d11.bs_count; i++) if (s_d11.bs_cache[i].state) ID3D11BlendState_Release(s_d11.bs_cache[i].state);
    for (u32 i = 0; i < s_d11.samp_count; i++) if (s_d11.samp_cache[i].state) ID3D11SamplerState_Release(s_d11.samp_cache[i].state);

    if (s_d11.ov_srt.srv)     ID3D11ShaderResourceView_Release(s_d11.ov_srt.srv);
    if (s_d11.ov_srt.tex)     ID3D11Texture2D_Release(s_d11.ov_srt.tex);
    if (s_d11.ov_trophy.srv)  ID3D11ShaderResourceView_Release(s_d11.ov_trophy.srv);
    if (s_d11.ov_trophy.tex)  ID3D11Texture2D_Release(s_d11.ov_trophy.tex);
    if (s_d11.ov_loading.srv) ID3D11ShaderResourceView_Release(s_d11.ov_loading.srv);
    if (s_d11.ov_loading.tex) ID3D11Texture2D_Release(s_d11.ov_loading.tex);
    if (s_d11.ov_modal.srv)   ID3D11ShaderResourceView_Release(s_d11.ov_modal.srv);
    if (s_d11.ov_modal.tex)   ID3D11Texture2D_Release(s_d11.ov_modal.tex);

    if (s_d11.ui_vb)          ID3D11Buffer_Release(s_d11.ui_vb);
    if (s_ui_geom_menu.vb)    ID3D11Buffer_Release(s_ui_geom_menu.vb);
    if (s_ui_geom_srt.vb)     ID3D11Buffer_Release(s_ui_geom_srt.vb);
    memset(&s_ui_geom_menu, 0, sizeof s_ui_geom_menu); memset(&s_ui_geom_srt, 0, sizeof s_ui_geom_srt);
    if (s_d11.ui_layout)      ID3D11InputLayout_Release(s_d11.ui_layout);
    if (s_d11.ui_ps_tex)      ID3D11PixelShader_Release(s_d11.ui_ps_tex);
    if (s_d11.ui_ps_color)    ID3D11PixelShader_Release(s_d11.ui_ps_color);
    if (s_d11.ui_vs)          ID3D11VertexShader_Release(s_d11.ui_vs);
    if (s_d11.present_ps)     ID3D11PixelShader_Release(s_d11.present_ps);
    if (s_d11.present_vs)     ID3D11VertexShader_Release(s_d11.present_vs);
    if (s_d11.present_cb)     ID3D11Buffer_Release(s_d11.present_cb);
    if (s_d11.present_samp)   ID3D11SamplerState_Release(s_d11.present_samp);
    if (s_d11.uiblend_bs)     ID3D11BlendState_Release(s_d11.uiblend_bs);
    if (s_d11.noblend_bs)     ID3D11BlendState_Release(s_d11.noblend_bs);
    if (s_d11.nodst_ds)       ID3D11DepthStencilState_Release(s_d11.nodst_ds);
    if (s_d11.nocull_rs)      ID3D11RasterizerState_Release(s_d11.nocull_rs);
    if (s_d11.dummy_cube_srv) ID3D11ShaderResourceView_Release(s_d11.dummy_cube_srv);
    if (s_d11.dummy_cube_tex) ID3D11Texture2D_Release(s_d11.dummy_cube_tex);
    if (s_d11.dummy_2d_srv)   ID3D11ShaderResourceView_Release(s_d11.dummy_2d_srv);
    if (s_d11.dummy_2d_tex)   ID3D11Texture2D_Release(s_d11.dummy_2d_tex);
    if (s_d11.cb_texmeta)     ID3D11Buffer_Release(s_d11.cb_texmeta);
    if (s_d11.cb_ps)          ID3D11Buffer_Release(s_d11.cb_ps);
    if (s_d11.cb_vp)          ID3D11Buffer_Release(s_d11.cb_vp);
    if (s_d11.gpu_vb)         ID3D11Buffer_Release(s_d11.gpu_vb);
    if (s_d11.vp_input_layout) ID3D11InputLayout_Release(s_d11.vp_input_layout);
    if (s_d11.scene_ds_srv)   ID3D11ShaderResourceView_Release(s_d11.scene_ds_srv);
    if (s_d11.scene_dsv)      ID3D11DepthStencilView_Release(s_d11.scene_dsv);
    if (s_d11.scene_ds_tex)   ID3D11Texture2D_Release(s_d11.scene_ds_tex);
    if (s_d11.scene_srv)      ID3D11ShaderResourceView_Release(s_d11.scene_srv);
    if (s_d11.scene_rtv)      ID3D11RenderTargetView_Release(s_d11.scene_rtv);
    if (s_d11.scene_tex)      ID3D11Texture2D_Release(s_d11.scene_tex);
    if (s_d11.backbuffer_rtv) ID3D11RenderTargetView_Release(s_d11.backbuffer_rtv);
    if (s_d11.swap_chain)     IDXGISwapChain_Release(s_d11.swap_chain);
    if (s_d11.ctx)            ID3D11DeviceContext_Release(s_d11.ctx);
    if (s_d11.device)         ID3D11Device_Release(s_d11.device);

    free(s_d11.cpu_vb);
    free(s_d11.draws);
    free(s_d11.vcb_pool);
    free(s_d11.fp_arena);
    if (s_d11.hwnd) DestroyWindow(s_d11.hwnd);
    timeEndPeriod(1);
    s_d11.initialized = 0;
    printf("[D3D11] Backend shut down\n");
}

void rsx_d3d11_disable_forced_anisotropy(void) { s_d11.no_forced_aniso = 1; }

int rsx_d3d11_backend_pump_messages(void)
{
    LONG want_mode = InterlockedExchange(&s_d11_win_mode, -1);
    if (want_mode >= 0) dx11_apply_window_mode((int)want_mode);

    if (InterlockedExchange(&s_d11_title_dirty, 0) && s_d11.hwnd) {
        char tb[256];
        AcquireSRWLockShared(&s_d11_title_lock);
        memcpy(tb, s_d11_title_buf, sizeof(tb));
        ReleaseSRWLockShared(&s_d11_title_lock);
        SetWindowTextA(s_d11.hwnd, tb);
    }

    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return -1;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return s_d11.window_closed ? -1 : 0;
}

void rsx_d3d11_backend_present(void)
{
    if (!s_d11.initialized) return;
    if (s_d11.clear_presents > 0) return;

    int has_display = (s_d11.draw_count == 0 && !s_d11.seen_content);
    for (u32 i = 0; i < s_d11.draw_count; i++) {
        if (!s_d11.draws[i].is_clear && s_d11.draws[i].rt_off == 0) {
            has_display = 1;
            break;
        }
    }
    if (has_display && s_d11.draw_count > 0) s_d11.seen_content = 1;
    if (has_display || s_d11.draw_count > 0) {
        dx11_render_frame(has_display);
        dx11_reset_frame_recording();
    }
}

void rsx_d3d11_present_modal(void)
{
    if (!s_d11.initialized) return;
    dx11_present_to_backbuffer(1);
}

void* rsx_d3d11_window(void) { return s_d11.hwnd; }

void rsx_d3d11_close(void)
{
    s_d11.window_closed = 1;
    if (s_d11.hwnd) PostMessageA(s_d11.hwnd, WM_CLOSE, 0, 0);
}

void rsx_d3d11_set_window_mode(int mode) { InterlockedExchange(&s_d11_win_mode, mode); }

void rsx_d3d11_set_res_scale(float f)
{
    if (f < 0.5f) f = 0.5f;
    if (f > 4.0f) f = 4.0f;
    s_d11_res_want = f;
    InterlockedExchange(&s_d11_res_dirty, 1);
}

void rsx_d3d11_set_aa(int mode) { InterlockedExchange(&s_d11_aa_mode, mode); }

void rsx_d3d11_set_color_adjust(int brightness, int contrast)
{
    if (brightness < -80) brightness = -80;
    if (brightness >  80) brightness =  80;
    if (contrast   <  50) contrast   =  50;
    if (contrast   > 180) contrast   = 180;
    InterlockedExchange(&s_d11_bright, brightness);
    InterlockedExchange(&s_d11_contrast, contrast);
}

void rsx_d3d11_set_saturation(int saturation)
{
    if (saturation <   0) saturation =   0;
    if (saturation > 200) saturation = 200;
    InterlockedExchange(&s_d11_saturation, saturation);
}

void rsx_d3d11_set_sharpness(int pct)
{
    if (pct < 0)   pct = 0;
    if (pct > 100) pct = 100;
    InterlockedExchange(&s_d11_sharpness, pct);
}

void rsx_d3d11_set_vsync(int on) { InterlockedExchange(&s_d11_vsync, on ? 1 : 0); }
void rsx_d3d11_set_frame_pace(int hz) { InterlockedExchange(&s_d11_pace_hz, hz > 0 ? hz : 0); }
void rsx_d3d11_request_screenshot(void) { InterlockedExchange(&s_d11_shot_req, 1); }

int rsx_d3d11_request_thumbnail(rsx_d3d11_thumb_cb cb, void* context)
{
    if (!cb) return 0;
    AcquireSRWLockExclusive(&s_d11_thumb_lock);
    s_d11_thumb_cb  = cb;
    s_d11_thumb_ctx = context;
    ReleaseSRWLockExclusive(&s_d11_thumb_lock);
    return 1;
}

void rsx_d3d11_set_ui_quads(const rsx_ui_quad* quads, uint32_t count)
{
    AcquireSRWLockExclusive(&s_d11_ui_lock);
    if (!quads || count == 0) {
        s_d11_ui_count = 0;
    } else {
        if (count > DX11_MAX_UI_QUADS) count = DX11_MAX_UI_QUADS;
        memcpy(s_d11_ui_quads, quads, count * sizeof(rsx_ui_quad));
        s_d11_ui_count = count;
        s_d11_ui_time  = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&s_d11_ui_lock);
}

void rsx_d3d11_set_ui_retained(int active)
{
    AcquireSRWLockExclusive(&s_d11_ui_lock);
    s_d11_ui_retained = active ? 1 : 0;
    ReleaseSRWLockExclusive(&s_d11_ui_lock);
}

int rsx_d3d11_record_blit(u32 src, u32 sp, u32 dst, u32 dp, u32 w, u32 h)
{
    if (!s_d11.initialized || !sp || !dp || (sp % 4) || (dp % 4) || !w || !h || s_d11.draw_count >= DX11_MAX_DRAWS)
        return 0;
    u32 sb = src, sw = 0, sh = 0, sfmt = 0, db = dst, dw = dp / 4u, dh = h;
    for (u32 i = 0; i < s_d11.draw_count; i++) {
        const DX11DrawRecord* r = &s_d11.draws[i];
        if (r->rt_off && (r->rt_fmt & 0x1Fu) == 8u && src >= r->rt_off && (u64)(src - r->rt_off) < (u64)sp * r->rt_h && r->rt_w == sp / 4u)
            { sb = r->rt_off; sw = r->rt_w; sh = r->rt_h; sfmt = r->rt_fmt; }
        if (r->rt_off && (r->rt_fmt & 0x1Fu) == 8u && dst >= r->rt_off && (u64)(dst - r->rt_off) < (u64)dp * r->rt_h && r->rt_w == dw)
            { db = r->rt_off; dh = r->rt_h; }
    }
    if (!sw) {
        for (u32 i = 0; i < s_d11.off_rt_count; i++) {
            const DX11OffRT* r = &s_d11.off_rts[i];
            if (r->tex && r->dxgi == DXGI_FORMAT_R8G8B8A8_UNORM && r->w == sp / 4u && src >= r->off && (u64)(src - r->off) < (u64)sp * r->h)
                { sb = r->off; sw = r->w; sh = r->h; sfmt = 8; break; }
        }
    }
    /* Reinterpreting a destination at another pitch/format needs a byte-wise
     * resolve; never replace an existing render target with other dims. */
    for (u32 i = 0; i < s_d11.draw_count; i++) {
        const DX11DrawRecord* r = &s_d11.draws[i];
        if (!r->is_clear && r->rt_off == db && (r->rt_w != dw || r->rt_h != dh || (r->rt_fmt & 0x1Fu) != 8u)) return 0;
    }
    for (u32 i = 0; i < s_d11.off_rt_count; i++) {
        const DX11OffRT* r = &s_d11.off_rts[i];
        if (r->tex && r->off == db && (r->w != dw || r->h != dh || r->dxgi != DXGI_FORMAT_R8G8B8A8_UNORM)) return 0;
    }
    if (!sw || (src % 4) || (dst % 4)) {
        s_d11_diag.blit_refused++;
        { static int n = 0; if (n++ < 5) dx11_log("[D3D11] blit refused (source %08X is no surface this renderer drew): -> %08X %ux%u\n", src, dst, w, h); }
        return 0;
    }
    u32 sx = ((src - sb) % sp) / 4u, sy = (src - sb) / sp;
    u32 dx = ((dst - db) % dp) / 4u, dy = (dst - db) / dp;
    if ((u64)sx + w > sw || (u64)sy + h > sh || (u64)dx + w > dw || (u64)dy + h > dh || sb == db) {
        s_d11_diag.blit_refused++;
        { static int n = 0; if (n++ < 5) dx11_log("[D3D11] blit refused (out of bounds): src %08X+%ux%u -> dst %08X %ux%u\n", sb, w, h, db, dw, dh); }
        return 0;
    }

    s_d11.merge_prim = 0;
    DX11DrawRecord* r = &s_d11.draws[s_d11.draw_count++];
    memset(r, 0, sizeof(*r));
    r->is_copy  = 1;
    r->rt_off   = db; r->rt_w = dw; r->rt_h = dh; r->rt_fmt = sfmt;
    r->copy_src = sb; r->copy_sx = sx; r->copy_sy = sy;
    r->copy_dx  = dx; r->copy_dy = dy; r->copy_w = w; r->copy_h = h;
    return 1;
}

void rsx_d3d11_pose_scene(u32 scene) { (void)scene; }
void rsx_d3d11_camera_cut(void) {}
void rsx_d3d11_camera_hold(int hold) { (void)hold; }
int  rsx_d3d11_pose_replay_enabled(void) { return 0; }

#else
#include "rsx_d3d11_backend.h"
int   rsx_d3d11_backend_init(u32 w, u32 h, const char* t) { (void)w; (void)h; (void)t; return -1; }
void  rsx_d3d11_backend_shutdown(void) {}
void  rsx_d3d11_disable_forced_anisotropy(void) {}
int   rsx_d3d11_backend_pump_messages(void) { return 0; }
void  rsx_d3d11_backend_present(void) {}
void  rsx_d3d11_present_modal(void) {}
void* rsx_d3d11_window(void) { return NULL; }
void  rsx_d3d11_close(void) {}
void  rsx_d3d11_set_window_mode(int m) { (void)m; }
void  rsx_d3d11_set_res_scale(float f) { (void)f; }
void  rsx_d3d11_set_aa(int m) { (void)m; }
void  rsx_d3d11_set_color_adjust(int b, int c) { (void)b; (void)c; }
void  rsx_d3d11_set_saturation(int s) { (void)s; }
void  rsx_d3d11_set_sharpness(int p) { (void)p; }
void  rsx_d3d11_set_vsync(int o) { (void)o; }
void  rsx_d3d11_set_frame_pace(int h) { (void)h; }
void  rsx_d3d11_request_screenshot(void) {}
int   rsx_d3d11_request_thumbnail(rsx_d3d11_thumb_cb cb, void* ctx) { (void)cb; (void)ctx; return 0; }
void  rsx_d3d11_set_ui_quads(const rsx_ui_quad* q, uint32_t c) { (void)q; (void)c; }
void  rsx_d3d11_set_ui_retained(int a) { (void)a; }
int   rsx_d3d11_record_blit(u32 s, u32 sp, u32 d, u32 dp, u32 w, u32 h) { (void)s;(void)sp;(void)d;(void)dp;(void)w;(void)h; return 0; }
void  rsx_d3d11_pose_scene(u32 s) { (void)s; }
void  rsx_d3d11_camera_cut(void) {}
void  rsx_d3d11_camera_hold(int h) { (void)h; }
int   rsx_d3d11_pose_replay_enabled(void) { return 0; }
#endif
