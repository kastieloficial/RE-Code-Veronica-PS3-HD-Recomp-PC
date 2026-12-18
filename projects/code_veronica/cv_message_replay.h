#pragma once
// Room messages and cutscene subtitles at 60 FPS.
//
// The game's message routine (EU 001611C8, JP 00160494) runs inside the logic
// tick and both ADVANCES the message (text timing, input, sound) and DRAWS it,
// one glyph call (EU 00160A18, JP 0015FF00) per character. The rebuilt 60 FPS
// frame clears the 2D layer (000155D0), so the text used to be lost on those
// frames and the port kept every message/subtitle scene at 30 FPS.
//
// Calling the message routine again would advance the text twice as fast.
// Instead, the glyph calls the routine makes in the logic tick are recorded
// (position, character, style, depth and the routine's scale value) and the
// rebuilt frame calls the game's own glyph draw again with the same values.
// Nothing of the message state is touched. Regions without the addresses in
// cv_scene_region.h keep the old behaviour (message scenes stay native).
#include "cv_scene_region.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#if defined(CV_SCENE_FN_GLYPH)
#define CV_MESSAGE_REPLAY_AVAILABLE 1
void CV_SCENE_FN_GLYPH_ORIGINAL(ppu_context* ctx);
void CV_SCENE_FN_MESSAGE_ORIGINAL(ppu_context* ctx);
void CV_SCENE_FN_MESSAGE_ALT_ORIGINAL(ppu_context* ctx);
#else
#define CV_MESSAGE_REPLAY_AVAILABLE 0
#endif

namespace cv_message_replay {
struct Glyph {
    uint32_t x=0,y=0,code=0,style=0,scale=0;
    double depth=0;
};
inline std::vector<Glyph> glyphs;
inline int inside=0;
inline bool called=false;
// Kill switch for testing: CV_MESSAGE_60=0 keeps message/subtitle scenes native.
inline bool enabled() {
    static const bool on=[] {
        if(!CV_MESSAGE_REPLAY_AVAILABLE)return false;
        const char* e=std::getenv("CV_MESSAGE_60");
        return !(e&&std::strcmp(e,"0")==0);
    }();
    return on;
}
// Logic tick boundaries (cv_fps_experimental.cpp bio_update_30hz).
inline void begin_tick() {called=false;}
inline void end_tick() {if(!called)glyphs.clear();}
#if CV_MESSAGE_REPLAY_AVAILABLE
template<void (*Original)(ppu_context*)>
inline void message(ppu_context* ctx) {
    // Each call draws the whole text: keep only the latest one (a cutscene
    // skip fast-forwards several ticks in one frame).
    if(inside==0)glyphs.clear();
    called=true;
    ++inside;
    Original(ctx);
    --inside;
}
inline void glyph(ppu_context* ctx) {
    if(inside>0&&glyphs.size()<1024) {
        const uint32_t at=uint32_t(ctx->gpr[3]);
        Glyph g;
        if(at) {g.x=vm_read32(at);g.y=vm_read32(at+4);}
        g.code=uint32_t(ctx->gpr[4]);g.style=uint32_t(ctx->gpr[5]);
        g.depth=ctx->fpr[1];g.scale=vm_read32(CV_SCENE_GLYPH_SCALE);
        if(at)glyphs.push_back(g);
    }
    CV_SCENE_FN_GLYPH_ORIGINAL(ctx);
}
#endif
// Called by the rebuilt frame after the scene and the cutscene bars.
template<class Drain>
inline void replay(ppu_context* ctx,Drain drain) {
#if CV_MESSAGE_REPLAY_AVAILABLE
    if(!enabled()||glyphs.empty())return;
    const uint64_t sp=ctx->gpr[1];
    ctx->gpr[1]=sp-0x100;
    const uint32_t at=uint32_t(ctx->gpr[1]+0x70);
    const uint32_t saved_scale=vm_read32(CV_SCENE_GLYPH_SCALE);
    for(const auto& g:glyphs) {
        vm_write32(at,g.x);vm_write32(at+4,g.y);
        vm_write32(CV_SCENE_GLYPH_SCALE,g.scale);
        ctx->gpr[3]=at;ctx->gpr[4]=g.code;ctx->gpr[5]=g.style;ctx->fpr[1]=g.depth;
        CV_SCENE_FN_GLYPH_ORIGINAL(ctx);drain(ctx);
    }
    vm_write32(CV_SCENE_GLYPH_SCALE,saved_scale);
    ctx->gpr[1]=sp;
#else
    (void)ctx;(void)drain;
#endif
}
}

#if CV_MESSAGE_REPLAY_AVAILABLE && !defined(CV_MESSAGE_REPLAY_NO_HOOKS)
void CV_SCENE_FN_GLYPH(ppu_context* ctx) {cv_message_replay::glyph(ctx);}
void CV_SCENE_FN_MESSAGE(ppu_context* ctx) {cv_message_replay::message<CV_SCENE_FN_MESSAGE_ORIGINAL>(ctx);}
void CV_SCENE_FN_MESSAGE_ALT(ppu_context* ctx) {cv_message_replay::message<CV_SCENE_FN_MESSAGE_ALT_ORIGINAL>(ctx);}
#endif
