#pragma once
// Screen fades at 60 FPS (menus, map, file screen, room changes).
//
// The game's screen fader keeps its opacity in system+0x2A5D8 (fade_an,
// 0..255) and changes it once a logic tick; each tick it queues one
// full-screen black sprite with that opacity. When a menu opens or closes, or
// the MAP / FILE screen appears, the screen fades in ~8 ticks, so at 60 FPS the
// fade moved in 30 FPS steps (issue #80).
//
// After each tick the fader's sprite is found in the 2D lists by its colour
// (every vertex the same, one byte following fade_an). On the frames between
// two ticks only that sprite's opacity byte is set to the opacity between the
// two ticks; the tick's own colours are put back before the next tick, as
// cv_inventory_ui does with the inventory sprites. No logic runs again.
#include "cv_scene_region.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cv_fade_interpolation {
inline bool enabled() {
    static const bool on=[] {
        const char* e=std::getenv("CV_FADE_60");
        return !(e&&std::strcmp(e,"0")==0);
    }();
    return on;
}
// Blend all smooth screen fades (menus, doors, room transitions) at 60+ FPS,
// while keeping full-black frames (fade >= 254) and instant cuts (door skip,
// |step| > 64) solid black so scene teardown never flashes through.
// CV_FADE_60=menus restricts to menu fades only; CV_FADE_60=0 turns it off.
inline bool menus_only() {
    static const bool on=[] {
        const char* e=std::getenv("CV_FADE_60");
        return e&&std::strcmp(e,"menus")==0;
    }();
    return on;
}
struct Sprite {uint32_t command=0,positions=0,colors=0,count=0;unsigned byte=0;float scale=1;uint32_t words[8]{};};
static constexpr unsigned max_sprites=4;
inline Sprite sprites[max_sprites];inline unsigned sprite_count=0;
inline float previous_fade=0,current_fade=0;
inline bool have=false,pair=false,borrowed=false;
inline bool menu_fade=false;
inline uint32_t menu_system=0;
inline unsigned frames=0,ticks_found=0;

inline float fade_now() {
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(!system)return 0;
    const uint32_t v=vm_read32(system+0x2A5D8);float f;std::memcpy(&f,&v,4);
    return std::isfinite(f)?std::clamp(f,0.0f,255.0f):0.0f;
}
inline bool range(uint32_t p,uint32_t n){return p>=0x10000&&p<0xBFFFF000u&&n<=0xBFFFF000u-p&&(p&3)==0;}
inline bool live(const Sprite& s) {
    return range(s.command,0x10)&&vm_read32(s.command)==CV_SCENE_SPRITE_VTABLE&&
        vm_read32(s.command+4)==s.positions&&vm_read32(s.command+8)==s.colors&&vm_read32(s.command+12)==s.count;
}
// A fader sprite: 3..8 vertices, all the same colour, one byte equal to the
// fade opacity (or a fixed fraction of it) and the other bytes black.
inline bool match(uint32_t command,float fade,Sprite& out) {
    if(!range(command,0x10)||vm_read32(command)!=CV_SCENE_SPRITE_VTABLE)return false;
    const uint32_t positions=vm_read32(command+4),colors=vm_read32(command+8),count=vm_read32(command+12);
    if(count<3||count>8||!range(colors,4*count)||!range(positions,16*count))return false;
    const uint32_t first=vm_read32(colors);
    for(unsigned i=1;i<count;i++)if(vm_read32(colors+4*i)!=first)return false;
    for(unsigned byte=0;byte<4;byte++) {
        const uint32_t value=(first>>(8*byte))&0xFF;
        if(first&~(0xFFu<<(8*byte)))continue;   // other bytes must be black
        if(fade<8||value==0)continue;
        const float scale=float(value)/fade;
        if(scale<0.45f||scale>1.05f)continue;
        out.command=command;out.positions=positions;out.colors=colors;out.count=count;
        out.byte=byte;out.scale=scale;
        for(unsigned i=0;i<count;i++)out.words[i]=vm_read32(colors+4*i);
        return true;
    }
    return false;
}
inline void restore() {
    if(borrowed)for(unsigned n=0;n<sprite_count;n++) {
        const Sprite& s=sprites[n];
        if(live(s))for(unsigned i=0;i<s.count;i++)vm_write32(s.colors+4*i,s.words[i]);
    }
    borrowed=false;
}
inline void reset(){
    have=pair=false;sprite_count=0;
    menu_fade=false;
    menu_system=0;
}
// After each logic tick.
inline void capture() {
    if(!enabled()){reset();return;}
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(!range(system,0x2A5DC)){reset();return;}
    if(menu_system!=system){reset();menu_system=system;}
    const uint32_t tasks=vm_read32(system+0x64)&~vm_read32(system+0x68);
    // The menu bit clears before the closing fade ends. Follow that fade
    // through camera mode 2 (low 3 bits == 2; upper bits hold room camera flags),
    // then release it on the first ordinary room tick.
    const bool menu_tasks=tasks==0x007001C0u||tasks==0x00700140u||tasks==0x00700340u;
    menu_fade=menu_tasks&&((vm_read32(system+0x70)&8u)||
        (menu_fade&&tasks==0x007001C0u&&(vm_read32(system+0x74)&7u)==2u));
    const float fade=fade_now();
    const uint32_t object=vm_read32(CV_SCENE_RENDER);
    sprite_count=0;
    if(object&&fade>=8) {
        constexpr uint32_t counts[]={0xC4,0xD8,0xEC};
        for(unsigned g=0;g<3&&sprite_count<max_sprites;g++) {
            const uint32_t count=vm_read32(object+counts[g]),list=vm_read32(object+counts[g]+12);
            if(!count||count>1024||!range(list,4*count))continue;
            for(unsigned i=0;i<count&&sprite_count<max_sprites;i++)
                if(match(vm_read32(list+4*i),fade,sprites[sprite_count]))sprite_count++;
        }
    }
    // Blend only between two consecutive ticks of a smooth changing fade.
    // Never pull a full-black frame (fade >= 254) back below 255 — on room
    // changes and door skip the engine may already be swapping/tearing down
    // the scene underneath — and never blend instant cuts (|delta| > 96).
    const float last=have?current_fade:fade;
    const float delta=fade-last;
    const bool smooth_step=delta!=0.0f&&(menu_fade||(std::fabs(delta)<=96.0f&&fade<254.0f));
    const bool was=pair;
    pair=have&&sprite_count&&smooth_step&&(!menus_only()||menu_fade);
    previous_fade=last;current_fade=fade;have=true;
    if(pair)ticks_found++;
    if(was&&!pair) {
        std::fprintf(stderr,"[FADE60] fade ended at %.0f: %u ticks blended, %u extra frames\n",fade,ticks_found,frames);
        ticks_found=frames=0;
    }
}
// Frames between ticks.
inline void render(double phase,float frame_ticks=0.0f) {
    if(!enabled()||!pair||!std::isfinite(phase))return;
    if(fade_now()!=current_fade)return;
    const float t=float(std::clamp(phase,0.0,1.0));
    const float step=current_fade-previous_fade;
    float fade=previous_fade+step*t;
    // Sample the rising ramp at the end of this render interval so the
    // first tick already darkens the screen and the last reaches full black.
    if(step>0.0f&&frame_ticks>0.0f&&frame_ticks<=0.5f)
        fade=previous_fade+step*std::min(1.0f,t+frame_ticks);
    // At zero the game drops the black quad. Finish the falling ramp while
    // its last visible packet still exists, including the half-tick at 60 Hz.
    if(step<0.0f)fade=std::max(0.0f,current_fade+step*t);
    for(unsigned n=0;n<sprite_count;n++) {
        const Sprite& s=sprites[n];
        if(!live(s))continue;
        const uint32_t value=uint32_t(std::lround(std::clamp(fade*s.scale,0.0f,255.0f)));
        for(unsigned i=0;i<s.count;i++)vm_write32(s.colors+4*i,value<<(8*s.byte));
        borrowed=true;
    }
    frames++;
}
}
