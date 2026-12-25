/*
 * ps3recomp - Windows RSX Backend Dispatcher (D3D12 default / D3D11 experimental)
 */

#include "rsx_win_dispatch.h"
#include "rsx_d3d12_backend.h"
#include "rsx_d3d11_backend.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
/* External declarations for D3D12 hooks not listed in rsx_d3d12_backend.h */
extern void  rsx_d3d12_present_modal(void);
extern void* rsx_d3d12_window(void);
extern void  rsx_d3d12_close(void);
extern void  rsx_d3d12_set_window_mode(int mode);
extern void  rsx_d3d12_set_res_scale(float f);
extern void  rsx_d3d12_set_aa(int mode);
extern void  rsx_d3d12_set_color_adjust(int brightness, int contrast);
extern void  rsx_d3d12_set_saturation(int saturation);
extern void  rsx_d3d12_set_sharpness(int pct);
extern void  rsx_d3d12_set_vsync(int on);
extern void  rsx_d3d12_set_frame_pace(int hz);
extern void  rsx_d3d12_request_screenshot(void);
extern int   rsx_d3d12_request_thumbnail(rsx_win_thumb_cb cb, void* context);
extern int   rsx_d3d12_record_blit(u32 src, u32 sp, u32 dst, u32 dp, u32 w, u32 h);
extern void  rsx_d3d12_camera_cut(void);
extern void  rsx_d3d12_camera_hold(int hold);
extern int   rsx_d3d12_pose_replay_enabled(void);
extern int   rsx_d3d12_vblank_lock(unsigned* count);
extern void  rsx_d3d12_set_custom_cursor(void* hcursor);
extern void  rsx_d3d12_set_cutscene_skip_hold_hook(int (*hold_fn)(void));
extern void  rsx_d3d12_set_fps_cap(int hz);
extern void  rsx_d3d12_set_monitor(const char* device);
extern void  rsx_d3d12_set_vblank_target(int hz);
/* Newer than the D3D11 backend, which does not do these yet. */
void rsx_win_set_custom_cursor(void* c) { if (!rsx_win_is_d3d11()) rsx_d3d12_set_custom_cursor(c); }
void rsx_win_set_cutscene_skip_hold_hook(int (*f)(void)) { if (!rsx_win_is_d3d11()) rsx_d3d12_set_cutscene_skip_hold_hook(f); }
void rsx_win_set_fps_cap(int hz) { if (!rsx_win_is_d3d11()) rsx_d3d12_set_fps_cap(hz); }
void rsx_win_set_monitor(const char* d) { if (!rsx_win_is_d3d11()) rsx_d3d12_set_monitor(d); }
void rsx_win_set_vblank_target(int hz) { if (!rsx_win_is_d3d11()) rsx_d3d12_set_vblank_target(hz); }


static int s_use_d3d11 = -1;
static int s_backend_locked = 0;

int rsx_win_is_d3d11(void)
{
    if (!s_backend_locked) {
        const char* e = getenv("CV_RENDERER");
        if (e && (_stricmp(e, "dx11") == 0 || _stricmp(e, "d3d11") == 0 || strcmp(e, "1") == 0))
            s_use_d3d11 = 1;
        else
            s_use_d3d11 = 0;
    }
    return s_use_d3d11;
}

const char* rsx_win_backend_name(void)
{
    return rsx_win_is_d3d11() ? "D3D11 (Experimental)" : "D3D12";
}

int rsx_win_backend_init(u32 width, u32 height, const char* title)
{
    int dx11 = rsx_win_is_d3d11();
    s_backend_locked = 1;
    return dx11
        ? rsx_d3d11_backend_init(width, height, title)
        : rsx_d3d12_backend_init(width, height, title);
}

void rsx_win_backend_shutdown(void)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_backend_shutdown();
    else                    rsx_d3d12_backend_shutdown();
}

void rsx_win_disable_forced_anisotropy(void)
{
    rsx_d3d12_disable_forced_anisotropy();
    rsx_d3d11_disable_forced_anisotropy();
}

int rsx_win_backend_pump_messages(void)
{
    return rsx_win_is_d3d11()
        ? rsx_d3d11_backend_pump_messages()
        : rsx_d3d12_backend_pump_messages();
}

void rsx_win_backend_present(void)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_backend_present();
    else                    rsx_d3d12_backend_present();
}

void rsx_win_present_modal(void)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_present_modal();
    else                    rsx_d3d12_present_modal();
}

void* rsx_win_window(void)
{
    return rsx_win_is_d3d11() ? rsx_d3d11_window() : rsx_d3d12_window();
}

void rsx_win_close(void)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_close();
    else                    rsx_d3d12_close();
}

void rsx_win_set_window_mode(int mode)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_window_mode(mode);
    else                    rsx_d3d12_set_window_mode(mode);
}

void rsx_win_set_res_scale(float f)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_res_scale(f);
    else                    rsx_d3d12_set_res_scale(f);
}

void rsx_win_set_aa(int mode)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_aa(mode);
    else                    rsx_d3d12_set_aa(mode);
}

void rsx_win_set_color_adjust(int brightness, int contrast)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_color_adjust(brightness, contrast);
    else                    rsx_d3d12_set_color_adjust(brightness, contrast);
}

void rsx_win_set_saturation(int saturation)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_saturation(saturation);
    else                    rsx_d3d12_set_saturation(saturation);
}

void rsx_win_set_sharpness(int pct)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_sharpness(pct);
    else                    rsx_d3d12_set_sharpness(pct);
}

void rsx_win_set_vsync(int on)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_vsync(on);
    else                    rsx_d3d12_set_vsync(on);
}

void rsx_win_set_frame_pace(int hz)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_frame_pace(hz);
    else                    rsx_d3d12_set_frame_pace(hz);
}

void rsx_win_request_screenshot(void)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_request_screenshot();
    else                    rsx_d3d12_request_screenshot();
}

int rsx_win_request_thumbnail(rsx_win_thumb_cb cb, void* context)
{
    return rsx_win_is_d3d11()
        ? rsx_d3d11_request_thumbnail(cb, context)
        : rsx_d3d12_request_thumbnail(cb, context);
}

/* VSync guest-vblank lock (D3D12 only). D3D11 returns 0: the guest vblank
 * stays on main.cpp's own 60 Hz timer, exactly as before the lock existed. */
int rsx_win_vblank_lock(unsigned* count)
{
    if (rsx_win_is_d3d11()) return 0;
    return rsx_d3d12_vblank_lock(count);
}

void rsx_win_set_ui_quads(const rsx_ui_quad* quads, uint32_t count)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_ui_quads(quads, count);
    else                    rsx_d3d12_set_ui_quads(quads, count);
}

void rsx_win_set_ui_retained(int active)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_set_ui_retained(active);
    else                    rsx_d3d12_set_ui_retained(active);
}

int rsx_win_record_blit(u32 src, u32 sp, u32 dst, u32 dp, u32 w, u32 h)
{
    return rsx_win_is_d3d11()
        ? rsx_d3d11_record_blit(src, sp, dst, dp, w, h)
        : rsx_d3d12_record_blit(src, sp, dst, dp, w, h);
}

void rsx_win_pose_scene(u32 scene)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_pose_scene(scene);
    else                    rsx_d3d12_pose_scene(scene);
}

void rsx_win_camera_cut(void)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_camera_cut();
    else                    rsx_d3d12_camera_cut();
}

void rsx_win_camera_hold(int hold)
{
    if (rsx_win_is_d3d11()) rsx_d3d11_camera_hold(hold);
    else                    rsx_d3d12_camera_hold(hold);
}

int rsx_win_pose_replay_enabled(void)
{
    return rsx_win_is_d3d11()
        ? rsx_d3d11_pose_replay_enabled()
        : rsx_d3d12_pose_replay_enabled();
}

#else
int         rsx_win_is_d3d11(void) { return 0; }
const char* rsx_win_backend_name(void) { return "stub"; }
int         rsx_win_backend_init(u32 w, u32 h, const char* t) { (void)w; (void)h; (void)t; return -1; }
void        rsx_win_backend_shutdown(void) {}
void        rsx_win_disable_forced_anisotropy(void) {}
int         rsx_win_backend_pump_messages(void) { return 0; }
void        rsx_win_backend_present(void) {}
void        rsx_win_present_modal(void) {}
void*       rsx_win_window(void) { return NULL; }
void        rsx_win_close(void) {}
void        rsx_win_set_window_mode(int m) { (void)m; }
void        rsx_win_set_res_scale(float f) { (void)f; }
void        rsx_win_set_aa(int m) { (void)m; }
void        rsx_win_set_color_adjust(int b, int c) { (void)b; (void)c; }
void        rsx_win_set_saturation(int s) { (void)s; }
void        rsx_win_set_sharpness(int p) { (void)p; }
void        rsx_win_set_vsync(int o) { (void)o; }
void        rsx_win_set_frame_pace(int h) { (void)h; }
void        rsx_win_request_screenshot(void) {}
int         rsx_win_request_thumbnail(rsx_win_thumb_cb cb, void* ctx) { (void)cb; (void)ctx; return 0; }
int         rsx_win_vblank_lock(unsigned* c) { (void)c; return 0; }
void        rsx_win_set_ui_quads(const rsx_ui_quad* q, uint32_t c) { (void)q; (void)c; }
void        rsx_win_set_ui_retained(int a) { (void)a; }
int         rsx_win_record_blit(u32 s, u32 sp, u32 d, u32 dp, u32 w, u32 h) { (void)s;(void)sp;(void)d;(void)dp;(void)w;(void)h; return 0; }
void        rsx_win_pose_scene(u32 s) { (void)s; }
void        rsx_win_camera_cut(void) {}
void        rsx_win_camera_hold(int h) { (void)h; }
int         rsx_win_pose_replay_enabled(void) { return 0; }
#endif
