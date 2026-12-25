/*
 * ps3recomp - Native Direct3D 11 RSX Backend (Experimental)
 *
 * Clean, standalone, high-performance D3D11 backend for the RSX command
 * processor. Designed for full compatibility across legacy and modern GPUs
 * (Feature Level 10_0 through 11_1, including Intel Haswell HD 4600 whose
 * D3D12 driver hangs on DrawInstanced).
 *
 * Reuses the shared RSX modules (rsx_vp_decompiler, rsx_fp_decompiler,
 * rsx_vertex_fetch, rsx_texture_layout, rsx_texture_pack, rsx_primitives)
 * without modifying rsx_d3d12_backend.c.
 */

#ifndef PS3RECOMP_RSX_D3D11_BACKEND_H
#define PS3RECOMP_RSX_D3D11_BACKEND_H

#include "rsx_commands.h"
#include "rsx_ui_batch.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*rsx_d3d11_thumb_cb)(void* ctx, const uint32_t* rgba, unsigned w, unsigned h);

/* Lifecycle */
int  rsx_d3d11_backend_init(u32 width, u32 height, const char* title);
void rsx_d3d11_backend_shutdown(void);
void rsx_d3d11_disable_forced_anisotropy(void);
int  rsx_d3d11_backend_pump_messages(void);
void rsx_d3d11_backend_present(void);
void rsx_d3d11_present_modal(void);

/* Window & runtime controls */
void* rsx_d3d11_window(void);
void  rsx_d3d11_close(void);
void  rsx_d3d11_set_window_mode(int mode);
void  rsx_d3d11_set_res_scale(float f);
void  rsx_d3d11_set_aa(int mode);
void  rsx_d3d11_set_color_adjust(int brightness, int contrast);
void  rsx_d3d11_set_saturation(int saturation);
void  rsx_d3d11_set_sharpness(int pct);
void  rsx_d3d11_set_vsync(int on);
void  rsx_d3d11_set_frame_pace(int hz);
void  rsx_d3d11_request_screenshot(void);
int   rsx_d3d11_request_thumbnail(rsx_d3d11_thumb_cb cb, void* context);

/* UI batch & blits */
void rsx_d3d11_set_ui_quads(const rsx_ui_quad* quads, uint32_t count);
void rsx_d3d11_set_ui_retained(int active);
int  rsx_d3d11_record_blit(u32 src, u32 sp, u32 dst, u32 dp, u32 w, u32 h);

/* Pose/camera hooks (no-op on DX11, kept for interface parity) */
void rsx_d3d11_pose_scene(u32 scene);
void rsx_d3d11_camera_cut(void);
void rsx_d3d11_camera_hold(int hold);
int  rsx_d3d11_pose_replay_enabled(void);

#ifdef __cplusplus
}
#endif
#endif /* PS3RECOMP_RSX_D3D11_BACKEND_H */
