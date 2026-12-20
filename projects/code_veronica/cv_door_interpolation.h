#pragma once
// Door and stair animations at 60 FPS.
//
// During a door the game's door step (EU 0003BC10, JP 0003B7B8) runs once a
// logic tick: it advances the door's tracks (frame counter, camera dolly,
// light, door model parts) and then draws the door with its own camera. The
// rebuilt 60 FPS frame did not draw it, so doors stayed at 30 FPS.
//
// After each door step the drawn values are captured: the door camera
// (+0x58 position, +0x70 angles), its light (+0x3C) and every part of the door
// model tree (+0x8 position, +0x14 angles, +0x20 scale; child +0x2C, sibling
// +0x30). On a rebuilt frame between two consecutive steps of the same door,
// the values are blended by the frame phase, the door step's own drawing calls
// are repeated (same functions, same order), and the current values are put
// back. No track, counter, sound or load step is run again.
#include "cv_scene_region.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(CV_SCENE_FN_DOOR_TICK) && defined(CV_SCENE_FN_MODEL_TREE)
#define CV_DOOR_INTERPOLATION_AVAILABLE 1
void CV_SCENE_FN_DRAW_FLAGS_HI(ppu_context*);void CV_SCENE_FN_DRAW_FLAGS_LO(ppu_context*);
void CV_SCENE_FN_DRAW_FLAGS_END(ppu_context*);void CV_SCENE_FN_MTX_PUSH(ppu_context*);
void CV_SCENE_FN_MTX_IDENTITY(ppu_context*);void CV_SCENE_FN_MTX_ROT_X(ppu_context*);
void CV_SCENE_FN_MTX_ROT_Y(ppu_context*);void CV_SCENE_FN_MTX_ROT_Z(ppu_context*);
void CV_SCENE_FN_MTX_TRANSLATE(ppu_context*);void CV_SCENE_FN_MTX_SET_VIEW(ppu_context*);
void CV_SCENE_FN_DOOR_HD_CAMERA(ppu_context*);void CV_SCENE_FN_DOOR_LIGHT(ppu_context*);
void CV_SCENE_FN_DOOR_RENDER_STATE(ppu_context*);void CV_SCENE_FN_MODEL_TREE(ppu_context*);
void CV_SCENE_FN_DOOR_LIGHTING(ppu_context*);void CV_SCENE_FN_MTX_POP(ppu_context*);
#else
#define CV_DOOR_INTERPOLATION_AVAILABLE 0
#endif

namespace cv_door_interpolation {
inline bool enabled() {
    static const bool on=[] {
        if(!CV_DOOR_INTERPOLATION_AVAILABLE)return false;
        // On by default; CV_DOOR_60=0 turns 60+ FPS door interpolation off.
        const char* e=std::getenv("CV_DOOR_60");
        return !(e&&std::strcmp(e,"0")==0);
    }();
    return on;
}
static constexpr unsigned max_parts=64;
struct Part {uint32_t node=0,flags=0,words[9]{};};   // +0x8..+0x28
struct Pose {
    uint32_t model=0,frame=0,flags=0,count=0;
    uint32_t camera[6]{};   // +0x58,+0x5C,+0x60 floats; +0x70,+0x74,+0x78 angles
    uint32_t light=0;       // +0x3C float (door fade overlay 0..1 when flags&0x100)
    Part parts[max_parts];
};
inline Pose previous,current;
inline bool have=false,pair=false,stepped=false;

// Log: one [DOOR60] line a door with how many rebuilt frames drew it, plus
// the door's last steps, so a blink at the end can be traced.
struct Step {uint32_t frame=0,flags=0;float fade=0;bool pair=false;unsigned drawn=0,room=0,refused=0;};
inline unsigned door_steps=0,door_drawn=0,door_refused=0,door_room=0,door_number=0;
inline Step recent[8];inline unsigned recent_count=0;
// The frames just before a door begins: was the room rebuilt, and the fade.
struct Before {float fade=0;bool room=false,ticked=false;};
inline Before before[12];inline unsigned before_count=0;
inline float system_fade() {
#if CV_DOOR_INTERPOLATION_AVAILABLE
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(system){uint32_t v=vm_read32(system+0x2A5D8);float f;std::memcpy(&f,&v,4);return f;}
#endif
    return 0;
}
inline void log_before() {
    const unsigned n=std::min(before_count,12u);
    std::fprintf(stderr,"[DOOR60-START] frames before the door:");
    for(unsigned i=before_count-n;i<before_count;i++) {
        const Before& b=before[i%12];
        std::fprintf(stderr," [room=%d tick=%d fade=%.0f]",b.room?1:0,b.ticked?1:0,b.fade);
    }
    std::fprintf(stderr,"\n");
}
inline Step& last_step(){return recent[(recent_count+7)%8];}
inline void log_door_end() {
    if(!door_steps)return;
    door_number++;
    std::fprintf(stderr,"[DOOR60] door=%u steps=%u extra_frames=%u refused=%u room_frames=%u last:",
        door_number,door_steps,door_drawn,door_refused,door_room);
    const unsigned n=std::min(recent_count,8u);
    for(unsigned i=recent_count-n;i<recent_count;i++) {
        const Step& s=recent[i%8];
        std::fprintf(stderr," [f=%u fl=%08X fade=%.0f pair=%d drawn=%u room=%u no=%u]",
            s.frame,s.flags,s.fade,s.pair?1:0,s.drawn,s.room,s.refused);
    }
    std::fprintf(stderr,"\n");
    door_steps=door_drawn=door_refused=door_room=0;recent_count=0;
}

inline float as_float(uint32_t v){float f;std::memcpy(&f,&v,4);return f;}
inline uint32_t as_word(float f){uint32_t v;std::memcpy(&v,&f,4);return v;}
inline uint32_t mix_float(uint32_t a,uint32_t b,float t) {
    const float x=as_float(a),y=as_float(b);
    if(!std::isfinite(x)||!std::isfinite(y))return b;
    return as_word(x+(y-x)*t);
}
inline uint32_t mix_angle(uint32_t a,uint32_t b,float t) {
    // Angles are 16-bit turns; take the short way round like the room camera.
    const int delta=int((b-a+0x8000u)&0xFFFFu)-0x8000;
    return a+uint32_t(int(std::lround(delta*t)));
}

#if CV_DOOR_INTERPOLATION_AVAILABLE
inline bool read_pose(Pose& p) {
    const uint32_t d=CV_SCENE_DOOR;
    p.model=vm_read32(d+0xC4);p.frame=vm_read32(d+0x10);p.flags=vm_read32(d+0x8);p.count=0;
    if(!p.model)return false;
    p.camera[0]=vm_read32(d+0x58);p.camera[1]=vm_read32(d+0x5C);p.camera[2]=vm_read32(d+0x60);
    p.camera[3]=vm_read32(d+0x70);p.camera[4]=vm_read32(d+0x74);p.camera[5]=vm_read32(d+0x78);
    p.light=vm_read32(d+0x3C);
    // Depth-first walk of the model tree, as 001D0A74 draws it.
    uint32_t stack[max_parts];unsigned depth=0;uint32_t node=p.model;
    while(node||depth) {
        if(!node){node=stack[--depth];continue;}
        if(p.count==max_parts)return false;
        Part& part=p.parts[p.count++];
        part.node=node;part.flags=vm_read32(node);
        for(unsigned i=0;i<9;i++)part.words[i]=vm_read32(node+8+4*i);
        const uint32_t child=vm_read32(node+0x2C),sibling=vm_read32(node+0x30);
        if(sibling){if(depth==max_parts)return false;stack[depth++]=sibling;}
        node=child;
    }
    return true;
}
inline bool same_door(const Pose& a,const Pose& b) {
    if(a.model!=b.model||a.count!=b.count||b.frame!=a.frame+1)return false;
    for(unsigned i=0;i<a.count;i++)
        if(a.parts[i].node!=b.parts[i].node||a.parts[i].flags!=b.parts[i].flags)return false;
    return true;
}
inline float effective_door_fade(const Pose& p) {
    if(!(p.flags&0x100u))return 0.0f;
    const float v=as_float(p.light);
    return std::isfinite(v)?std::clamp(v,0.0f,1.0f):0.0f;
}
inline float write_pose(const Pose& from,const Pose& to,float t) {
    const uint32_t d=CV_SCENE_DOOR;
    for(unsigned i=0;i<3;i++)vm_write32(d+0x58+4*i,mix_float(from.camera[i],to.camera[i],t));
    for(unsigned i=0;i<3;i++)vm_write32(d+0x70+4*i,mix_angle(from.camera[3+i],to.camera[3+i],t));
    // Clamp effective door fade (0..1) and treat flags&0x100==0 as 0.0f so the
    // negative residual (-0.02) left after fade-in never underflows alpha in
    // CV_SCENE_FN_DOOR_LIGHTING when fade-out starts (which caused a black flash).
    const float f0=effective_door_fade(from),f1=effective_door_fade(to);
    const float blended_fade=std::clamp(f0+(f1-f0)*t,0.0f,1.0f);
    vm_write32(d+0x3C,as_word(blended_fade));
    for(unsigned n=0;n<to.count;n++) {
        const Part& a=from.parts[n];const Part& b=to.parts[n];
        for(unsigned i=0;i<9;i++) {
            const bool angle=i>=3&&i<6;
            vm_write32(b.node+8+4*i,angle?mix_angle(a.words[i],b.words[i],t):mix_float(a.words[i],b.words[i],t));
        }
    }
    return blended_fade;
}
inline void restore_pose(const Pose& p) {
    const uint32_t d=CV_SCENE_DOOR;
    for(unsigned i=0;i<3;i++)vm_write32(d+0x58+4*i,p.camera[i]);
    for(unsigned i=0;i<3;i++)vm_write32(d+0x70+4*i,p.camera[3+i]);
    vm_write32(d+0x3C,p.light);
    for(unsigned n=0;n<p.count;n++) {
        const Part& b=p.parts[n];
        for(unsigned i=0;i<9;i++)vm_write32(b.node+8+4*i,b.words[i]);
    }
}
// After the game's door step: keep its drawn pose.
inline void after_step() {
    stepped=true;
    if(enabled()) {
        const uint32_t d=CV_SCENE_DOOR;
        if(vm_read32(d+0x10)<=1&&door_steps)log_door_end();   // a new door began
        if(!door_steps){log_before();before_count=0;}
        Step& s=recent[recent_count++%8];s=Step{};
        s.frame=vm_read32(d+0x10);s.flags=vm_read32(d+0x8);
        s.fade=system_fade();
        door_steps++;
    }
    // The step draws only while flag 0x200 is set (the door is on screen).
    if(!enabled()||!(vm_read32(CV_SCENE_DOOR+0x8)&0x200u)) {have=pair=false;return;}
    static Pose next;
    if(!read_pose(next)) {have=pair=false;return;}
    pair=have&&same_door(current,next);
    previous=current;current=next;have=true;
    last_step().pair=pair;
}
#endif
// Logic tick boundaries: a tick without a door step ends the door.
inline bool ticked=false;
inline void begin_tick() {stepped=false;ticked=true;}
inline void end_tick() {if(!stepped){have=pair=false;log_door_end();}}

// Rebuilt frame: draw the door between its last two steps. room: the room
// rebuild drew a frame too (it should not while a door is on screen).
template<class Drain>
inline bool render(ppu_context* ctx,double phase,bool room,Drain drain) {
#if CV_DOOR_INTERPOLATION_AVAILABLE
    const bool tick=ticked;ticked=false;
    if(!door_steps) {
        Before& b=before[before_count++%12];
        b.room=room;b.ticked=tick;b.fade=system_fade();
    }
    if(!enabled()||!door_steps)return false;
    if(room){door_room++;last_step().room++;}
    auto refuse=[]{door_refused++;last_step().refused++;return false;};
    // First step of a door: nothing to blend yet, so the rebuilt frames show
    // that step as drawn (they used to be skipped, a blink before the fade-in).
    if(!have)return refuse();
    const uint32_t d=CV_SCENE_DOOR;
    // The door must still be the one captured (nothing ran in between).
    if(vm_read32(d+0xC4)!=current.model||vm_read32(d+0x10)!=current.frame)return refuse();
    const uint32_t flags=vm_read32(d+0x8);
    if(!(flags&0x200u))return refuse();
    const uint32_t object=CV_SCENE_RENDER;
    if(!vm_read32(object))return refuse();
    door_drawn++;last_step().drawn++;
    const float t=float(std::clamp(phase,0.0,1.0));
    const ppu_context incoming=*ctx;
    // Start a new image, as the room rebuild does.
    const uint32_t camera=CV_SCENE_CAMERA;
    const uint32_t counter=vm_read32(camera+0x4B0),last=vm_read32(camera+0x4AC);
    ctx->gpr[3]=vm_read32(object);CV_SCENE_FN_000155D0(ctx);drain(ctx);
    vm_write32(camera+0x4B0,counter);vm_write32(camera+0x4AC,last);
    const float blended_fade=write_pose(pair?previous:current,current,t);
    // The door step's drawing, same calls and arguments (JP 0003B81C, 0003BAA8..0003BBE8).
    ctx->gpr[3]=0x01000000u;CV_SCENE_FN_DRAW_FLAGS_HI(ctx);drain(ctx);
    ctx->gpr[3]=2;CV_SCENE_FN_DRAW_FLAGS_LO(ctx);drain(ctx);
    vm_write32(CV_SCENE_DOOR_STATE_A,0xD);vm_write32(CV_SCENE_DOOR_STATE_B,0x1000);
    auto neg=[](uint32_t v){return uint64_t(int64_t(-int32_t(v)));};
    ctx->gpr[3]=0;CV_SCENE_FN_MTX_PUSH(ctx);drain(ctx);
    ctx->gpr[3]=0;CV_SCENE_FN_MTX_IDENTITY(ctx);drain(ctx);
    ctx->gpr[3]=0;ctx->gpr[4]=0x8000;CV_SCENE_FN_MTX_ROT_X(ctx);drain(ctx);
    ctx->gpr[3]=0;ctx->gpr[4]=neg(vm_read32(d+0x78));CV_SCENE_FN_MTX_ROT_Z(ctx);drain(ctx);
    ctx->gpr[3]=0;ctx->gpr[4]=neg(vm_read32(d+0x70));CV_SCENE_FN_MTX_ROT_X(ctx);drain(ctx);
    ctx->gpr[3]=0;ctx->gpr[4]=neg(vm_read32(d+0x74));CV_SCENE_FN_MTX_ROT_Y(ctx);drain(ctx);
    ctx->gpr[3]=0;
    ctx->fpr[1]=-double(as_float(vm_read32(d+0x58)));
    ctx->fpr[2]=-double(as_float(vm_read32(d+0x5C)));
    ctx->fpr[3]=-double(as_float(vm_read32(d+0x60)));
    CV_SCENE_FN_MTX_TRANSLATE(ctx);drain(ctx);
    CV_SCENE_FN_MTX_SET_VIEW(ctx);drain(ctx);
    ctx->gpr[3]=d;CV_SCENE_FN_DOOR_HD_CAMERA(ctx);drain(ctx);
    if(vm_read32(d+0x8)&0x400u) {ctx->gpr[3]=0;ctx->gpr[4]=0x8000;CV_SCENE_FN_MTX_ROT_Y(ctx);drain(ctx);}
    if(const uint32_t light=vm_read32(d+0xC8)) {ctx->gpr[3]=light;CV_SCENE_FN_DOOR_LIGHT(ctx);drain(ctx);}
    ctx->gpr[3]=0x31C7;CV_SCENE_FN_DOOR_RENDER_STATE(ctx);drain(ctx);
    ctx->gpr[3]=vm_read32(d+0xC4);CV_SCENE_FN_MODEL_TREE(ctx);drain(ctx);
    if(blended_fade>0.001f) {
        ctx->gpr[3]=CV_SCENE_DOOR_LIGHT_CONST;
        ctx->gpr[4]=uint64_t(int64_t(int32_t(vm_read32(d+0x40))));
        ctx->fpr[2]=double(blended_fade);
        ctx->fpr[1]=as_float(vm_read32(CV_SCENE_DOOR_LIGHT_CONST+8));
        CV_SCENE_FN_DOOR_LIGHTING(ctx);drain(ctx);
    }
    ctx->gpr[3]=1;CV_SCENE_FN_MTX_POP(ctx);drain(ctx);
    CV_SCENE_FN_DRAW_FLAGS_END(ctx);drain(ctx);
    // Put the exact current step back for the next logic tick.
    restore_pose(current);
    vm_write32(d+0x8,flags);
    *ctx=incoming;
    return true;
#else
    (void)ctx;(void)phase;(void)room;(void)drain;return false;
#endif
}
}
