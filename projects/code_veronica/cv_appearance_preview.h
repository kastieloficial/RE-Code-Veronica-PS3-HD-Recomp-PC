#pragma once
#include "cv_appearance_assets.h"
#include "rsx_ui_batch.h"
namespace cv_appearance {
// Genuine orthographic 3D render of local game geometry; host menu only.
// Caller controls cadence; no gameplay actor/camera state is touched.
void render_preview(const PreviewModel& model,float yaw,std::vector<rsx_ui_quad>& quads,
                    float x,float y,float width,float height);
// Still image of a model for the menu: a list of coloured rectangles (the menu UI only draws those) on a
// static_w x static_h grid, with a soft floor shadow, anti-aliased. Stored in the local cache so that
// choosing an appearance later needs no model and no rasterising.
struct StaticRun{uint16_t x,y,w,h;uint32_t argb;};
constexpr unsigned static_w=320,static_h=370;
bool render_static(const PreviewModel& model,float yaw,std::vector<StaticRun>& runs);
}
