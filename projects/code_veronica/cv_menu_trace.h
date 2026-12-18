#pragma once
// Menu trace (diagnostic, CV_MENU_TRACE=1): after each logic tick while a menu
// is opening, open or closing, write to menu-trace.txt which words of the
// inventory/menu struct and of the system fade area changed, plus how many 2D
// sprites and 3D meshes the tick queued. Used to find what moves when the
// inventory, map and file screens open and close, before drawing it at 60 FPS.
#include "cv_scene_region.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cv_menu_trace {
inline bool enabled() {
    static const bool on=[] {const char* e=std::getenv("CV_MENU_TRACE");return e&&std::strcmp(e,"1")==0;}();
    return on;
}
static constexpr unsigned menu_words=0x800/4,low_words=0xC0/4,fade_words=0x180/4;
inline uint32_t last_menu[menu_words],last_low[low_words],last_fade[fade_words];
inline unsigned ticks=0,quiet=0;inline uint32_t last_tasks=0;
inline std::FILE* file() {
    static std::FILE* f=std::fopen("menu-trace.txt","w");
    return f;
}
inline void dump(std::FILE* f,const char* name,uint32_t base,const uint32_t* now,uint32_t* last,unsigned words,bool first) {
    std::fprintf(f,"  %s@%08X:",name,base);
    unsigned shown=0;
    for(unsigned i=0;i<words;i++) {
        if(!first&&now[i]==last[i])continue;
        float v;std::memcpy(&v,&now[i],4);
        if(shown++<128)std::fprintf(f," +%03X=%08X(%g)",i*4,now[i],v);
    }
    std::fprintf(f," [%u changed]\n",shown);
    std::memcpy(last,now,words*4);
}
inline void after_tick() {
    if(!enabled())return;
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(!system)return;
    const uint32_t tasks=vm_read32(system+0x64)&~vm_read32(system+0x68);
    // Plain gameplay (room running, no menu task) is not traced, except the
    // few ticks after a menu closed.
    const bool menu=(tasks&0x200)||!(tasks&0x80)||(tasks&0x400);
    if(menu)quiet=12;else if(quiet)--quiet;else {last_tasks=tasks;return;}
    std::FILE* f=file();if(!f)return;
    const bool first=ticks==0||tasks!=last_tasks;
    const uint32_t menu_base=CV_SCENE_INVENTORY;
    uint32_t m[menu_words],low[low_words],fade[fade_words];
    for(unsigned i=0;i<menu_words;i++)m[i]=vm_read32(menu_base+4*i);
    for(unsigned i=0;i<low_words;i++)low[i]=vm_read32(system+0x60+4*i);
    for(unsigned i=0;i<fade_words;i++)fade[i]=vm_read32(system+0x2A580+4*i);
    const uint32_t object=vm_read32(CV_SCENE_RENDER);
    unsigned sprites[3]{},meshes=0;
    if(object) {
        constexpr uint32_t counts[]={0xC4,0xD8,0xEC};
        for(unsigned g=0;g<3;g++)sprites[g]=vm_read32(object+counts[g]);
        meshes=vm_read32(object+0x128);
    }
    std::fprintf(f,"[MENU t=%u] tasks=%08X inv44=%08X inv48=%08X sprites=%u/%u/%u meshes=%u%s\n",ticks,tasks,m[0x44/4],m[0x48/4],
        sprites[0],sprites[1],sprites[2],meshes,tasks!=last_tasks?" TASKS-CHANGED":"");
    // The first sprites of each 2D list: vertex count and first two colours
    // (the screen fader is one of these).
    if(object) {
        constexpr uint32_t counts[]={0xC4,0xD8,0xEC};
        std::fprintf(f,"  first-sprites:");
        for(unsigned g=0;g<3;g++) {
            const uint32_t list=vm_read32(object+counts[g]+12);
            for(unsigned i=0;i<sprites[g]&&i<3;i++) {
                const uint32_t c=vm_read32(list+4*i);
                if(!c||vm_read32(c)!=CV_SCENE_SPRITE_VTABLE){std::fprintf(f," [g%u other]",g);continue;}
                const uint32_t colors=vm_read32(c+8),n=vm_read32(c+12);
                std::fprintf(f," [g%u n=%u c=%08X/%08X]",g,n,colors?vm_read32(colors):0,colors&&n>1?vm_read32(colors+4):0);
            }
        }
        std::fprintf(f,"\n");
    }
    dump(f,"menu",menu_base,m,last_menu,menu_words,first);
    dump(f,"sys60",system+0x60,low,last_low,low_words,first);
    dump(f,"sysfade",system+0x2A580,fade,last_fade,fade_words,first);
    last_tasks=tasks;++ticks;
    std::fflush(f);
}
}
