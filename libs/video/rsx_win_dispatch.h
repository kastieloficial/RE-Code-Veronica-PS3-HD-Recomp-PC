/*
 * ps3recomp - Windows RSX Backend Dispatcher (D3D12 default / D3D11 experimental)
 *
 * Routes host calls to either rsx_d3d12_* (default, completely untouched) or
 * rsx_d3d11_* when CV_RENDERER=dx11 is set in the environment.
 */

#ifndef PS3RECOMP_RSX_WIN_DISPATCH_H
#define PS3RECOMP_RSX_WIN_DISPATCH_H

#include "ps3emu/ps3types.h"
#include "rsx_ui_batch.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*rsx_win_thumb_cb)(void* ctx, const uint32_t* rgba, unsigned w, unsigned h);

/* Returns 1 if DirectX 11 (Experimental) was selected via CV_RENDERER=dx11,
 * 0 for DirectX 12 (Default). Cached on first call. */
int         rsx_win_is_d3d11(void);
const char* rsx_win_backend_name(void);

/* Lifecycle */
int  rsx_win_backend_init(u32 width, u32 height, const char* title);
void rsx_win_backend_shutdown(void);
void rsx_win_disable_forced_anisotropy(void);
int  rsx_win_backend_pump_messages(void);
void rsx_win_backend_present(void);
void rsx_win_present_modal(void);

/* Window & runtime controls */
void* rsx_win_window(void);
void  rsx_win_close(void);
void  rsx_win_set_window_mode(int mode);
void  rsx_win_set_res_scale(float f);
void  rsx_win_set_aa(int mode);
void  rsx_win_set_color_adjust(int brightness, int contrast);
void  rsx_win_set_saturation(int saturation);
void  rsx_win_set_sharpness(int pct);
void  rsx_win_set_vsync(int on);
void  rsx_win_set_frame_pace(int hz);
void  rsx_win_request_screenshot(void);
int   rsx_win_vblank_lock(unsigned* count);
int   rsx_win_request_thumbnail(rsx_win_thumb_cb cb, void* context);
void  rsx_win_set_custom_cursor(void* hcursor);
void  rsx_win_set_cutscene_skip_hold_hook(int (*hold_fn)(void));
void  rsx_win_set_fps_cap(int hz);
void  rsx_win_set_monitor(const char* device);
void  rsx_win_set_vblank_target(int hz);


/* UI batch & blits */
void rsx_win_set_ui_quads(const rsx_ui_quad* quads, uint32_t count);
void rsx_win_set_ui_retained(int active);
int  rsx_win_record_blit(u32 src, u32 sp, u32 dst, u32 dp, u32 w, u32 h);

/* Pose/camera hooks */
void rsx_win_pose_scene(u32 scene);
void rsx_win_camera_cut(void);
void rsx_win_camera_hold(int hold);
int  rsx_win_pose_replay_enabled(void);

#ifdef __cplusplus
}
#endif
#endif /* PS3RECOMP_RSX_WIN_DISPATCH_H */
