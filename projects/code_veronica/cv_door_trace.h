#pragma once
// Door animation trace (diagnostic, CV_DOOR_TRACE=1): for each door tick
// (bhDoor step, JP 0003B7B8 / EU 0003BC10) write which words of the door
// struct and of its model changed since the previous tick, to door-trace.txt.
// Used to find the door's own motion before interpolating it at 60 FPS.
#include "cv_scene_region.h"
#include "cv_door_interpolation.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(CV_SCENE_FN_DOOR_TICK)
void CV_SCENE_FN_DOOR_TICK_ORIGINAL(ppu_context* ctx);
namespace cv_door_trace {
inline bool enabled() {
    static const bool on=[] {const char* e=std::getenv("CV_DOOR_TRACE");return e&&std::strcmp(e,"1")==0;}();
    return on;
}
static constexpr unsigned door_words=0x1C0/4,model_words=0x400/4;
inline uint32_t last_door[door_words],last_model[model_words],last_model_at=0;
inline unsigned ticks=0;
inline std::FILE* file() {
    static std::FILE* f=std::fopen("door-trace.txt","w");
    return f;
}
inline void dump(const char* name,uint32_t base,const uint32_t* now,uint32_t* last,unsigned words,bool first) {
    std::FILE* f=file();if(!f)return;
    std::fprintf(f,"  %s@%08X:",name,base);
    unsigned shown=0;
    for(unsigned i=0;i<words;i++) {
        if(!first&&now[i]==last[i])continue;
        float v;std::memcpy(&v,&now[i],4);
        if(shown++<96)std::fprintf(f," +%03X=%08X(%g)",i*4,now[i],v);
    }
    std::fprintf(f," [%u changed]\n",shown);
    std::memcpy(last,now,words*4);
}
inline void after_tick() {
    std::FILE* f=file();if(!f)return;
    const uint32_t d=CV_SCENE_DOOR;
    uint32_t door[door_words],model[model_words]{};
    for(unsigned i=0;i<door_words;i++)door[i]=vm_read32(d+4*i);
    const uint32_t m=door[0xC4/4];
    const bool new_door=ticks==0||door[0x10/4]<last_door[0x10/4]||m!=last_model_at;
    if(m)for(unsigned i=0;i<model_words;i++)model[i]=vm_read32(m+4*i);
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    float fade=0;if(system){const uint32_t b=vm_read32(system+0x2A5D8);std::memcpy(&fade,&b,4);}
    std::fprintf(f,"[DOOR t=%u] frame=%u flags=%08X mode0=%u fade=%.1f model=%08X%s\n",ticks,door[0x10/4],door[0x8/4],
        system?unsigned(vm_read8(system+0x2A6AC)):0u,fade,m,new_door?" NEW":"");
    dump("door",d,door,last_door,door_words,new_door);
    if(m)dump("model",m,model,last_model,model_words,new_door);
    last_model_at=m;++ticks;
    std::fflush(f);
}
}
#if !defined(CV_DOOR_TRACE_NO_HOOKS)
void CV_SCENE_FN_DOOR_TICK(ppu_context* ctx) {
    CV_SCENE_FN_DOOR_TICK_ORIGINAL(ctx);
    if(cv_door_trace::enabled())cv_door_trace::after_tick();
    cv_door_interpolation::after_step();
}
#endif
#endif
