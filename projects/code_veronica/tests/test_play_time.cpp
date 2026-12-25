#include "../cv_scene_region.h"
#include "ppu_recomp.h"
#include "../cv_play_time.h"
#include "../cv_lrt.h"
#include "../cv_version.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

void cv_play_time_update(ppu_context*);
static uint32_t stateAddress=0x10000,ticks=0,task=0x80,flags=0x80000000;
static float elapsed=0.5f;
static bool have_timing=true,smooth=true;
static unsigned calls=0,writes=0;
uint32_t vm_read32(uint64_t address) {
    if(address==CV_SCENE_SYSTEM)return stateAddress;
    if(address==stateAddress+0x64)return task;
    if(address==stateAddress+0x6C)return flags;
    assert(address==stateAddress+0x8B0);return ticks;
}
static uint8_t door=0;
uint8_t vm_read8(uint64_t address) {assert(address==CV_SRT_DOOR_FLAG);return door;}
// The counter is read by LiveSplit while the game runs: it may never be
// written below the value it holds (a one-tick step back made the in-game
// time load remover throw away the door time it had removed).
void vm_write32(uint64_t address,uint32_t value) {assert(address==stateAddress+0x8B0);assert(value>=ticks);++writes;ticks=value;}
extern "C" bool cv_fps_elapsed_ticks(float* out) {*out=elapsed;return have_timing;}
void CV_SCENE_FN_TIMER(ppu_context* ctx) {
    // Original EU guard and limit; two calls still provide original clobbers.
    assert(ctx->lr==(calls%2?0x00028A8C:0x00028A88));++calls;
    if((task&0x80)&&(flags&0x80000000)&&ticks<cv_play_time::limit)++ticks;
    ctx->gpr[3]=ticks;ctx->gpr[4]=stateAddress;ctx->cr=123;
}
static void option(bool on) {
#ifdef _WIN32
    _putenv_s("CV_SMOOTH_ANIMATION",on?"1":"0");
#else
    setenv("CV_SMOOTH_ANIMATION",on?"1":"0",1);
#endif
    smooth=on;
}
static void reset(uint32_t value=0) {stateAddress+=0x1000;ticks=value;task=0x80;flags=0x80000000;have_timing=true;}
static void frame(double seconds) {
    elapsed=static_cast<float>(seconds*30);ppu_context ctx{};ctx.gpr[20]=42;
    const auto before=calls,written=writes;cv_play_time_update(&ctx);
    assert(ctx.gpr[20]==42&&ctx.lr==0x00028A8C);
    if(!smooth||!have_timing)assert(calls==before+2&&ctx.cr==123);   // original pair
    else assert(calls==before&&writes<=written+1&&ctx.gpr[4]==stateAddress);   // one final write
}
static void lrt_checks() {
    auto& c=cv_lrt::counter();
    for(bool on:{true,false}) for(int fps:{30,60,144,300}) {
        option(on);reset();uint32_t shut=0;
        for(int i=0;i<fps*40;i++) {
            door=(i/fps)%4==3;const uint32_t before=ticks;   // a door of one second every four
            elapsed=float(30.0/fps);ppu_context ctx{};cv_play_time_update(&ctx);
            if(door)shut+=ticks-before;
            assert(c.value(ticks)==ticks-shut);
        }
        assert(c.from_new_game());
    }
    option(true);door=0;
    // A picture that takes half a second counts whole, in play and behind a door.
    reset();frame(1.0/60);const uint32_t a=c.value(ticks);frame(.5);assert(c.value(ticks)==a+30);
    door=1;frame(.5);assert(c.value(ticks)==a+30&&c.at_door()==a+30);door=0;frame(.1);assert(c.value(ticks)==a+36);
    // A save put in place: its own clock, and not a run from the beginning.
    ticks=90000;assert(c.value(ticks)==90000);frame(.1);assert(c.value(ticks)==90006&&!c.from_new_game());
    door=1;frame(1);door=0;assert(c.value(ticks)==90006);
    // The clock blinks (Claire gives way to Chris) and comes back as it was.
    const uint32_t left=ticks;ticks=0;frame(1.0/60);ticks=left;frame(1.0/60);assert(c.value(ticks)==90007);
    reset();frame(1.0/60);assert(c.from_new_game()&&c.value(ticks)==1);
}
int main() {
    lrt_checks();
    option(true);
    for(int fps: {15,30,35,40,59,60,120,144,240}) {
        reset();for(int i=0;i<fps*10;i++)frame(1.0/fps);
        assert(ticks>=599&&ticks<=601);
    }
    // Same elapsed time, different frame partitions (including a long frame).
    for(const auto& frames:std::vector<std::vector<double>>{{.5,.5},{.01,.09,.2,.7},{1.0}}) {
        reset();for(double delta:frames)frame(delta);assert(ticks==60);
    }
    reset();frame(1.0/120);assert(ticks==0);frame(1.0/120);assert(ticks==1);
    // Pause discards fractions and cannot turn paused wall time into game time.
    reset();frame(1.0/120);task=0;frame(5);assert(ticks==0);task=0x80;
    frame(1.0/120);assert(ticks==0);frame(1.0/120);assert(ticks==1);
    flags=0;frame(5);assert(ticks==1);flags=0x80000000;frame(1.0/60);assert(ticks==2);
    // Loading / replacing the counter must not inherit an old fractional tick.
    reset();frame(1.0/120);ticks=100;frame(1.0/120);assert(ticks==100);
    frame(1.0/120);assert(ticks==101);
    reset();frame(1.0/120);stateAddress+=0x1000;frame(1.0/120);assert(ticks==0);
    reset(cv_play_time::limit-1);frame(10);assert(ticks==cv_play_time::limit);
    frame(10);assert(ticks==cv_play_time::limit);
    reset();frame(0);assert(ticks==0);
    have_timing=false;frame(1.0/60);assert(ticks==2);have_timing=true;
    frame(std::numeric_limits<double>::quiet_NaN());assert(ticks==4);
    frame(-1);assert(ticks==6);
    option(false);reset();for(int i=0;i<60;i++)frame(1.0/60);assert(ticks==120);
    // Above 30 FPS the counter only ever moves forward, one write a frame.
    option(true);
    for(int fps: {60,120,144}) {
        reset();uint32_t last=0;
        for(int i=0;i<fps*5;i++) {frame(1.0/fps);assert(ticks>=last&&ticks-last<=1);last=ticks;}
        assert(ticks>=299&&ticks<=301);
    }
    std::puts("PASS: elapsed time at 15-240 FPS, uneven frames, pause, load, limit, fallback, opt-out, never steps back");
}
