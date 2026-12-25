#include "ppu_recomp.h"
#include "cv_scene_region.h"
#include "cv_options.h"
#include "cv_play_time.h"
#include "cv_lrt.h"
#include "cv_version.h"

void CV_SCENE_FN_TIMER(ppu_context*);
extern "C" bool cv_fps_elapsed_ticks(float*);

namespace {
void set_cr0(ppu_context* ctx,int64_t a,int64_t b) {
    const uint32_t v=a<b?8u:a>b?4u:2u;
    ctx->cr=(ctx->cr&~(0xFu<<28))|(v<<28);
}
// The original routine (EU 001D027C / US 001CE45C / JP 001CE5DC) without its
// guest write: one tick on the play-time counter (system+0x8B0) when the task
// (+0x64 bit 0x80) and the game (+0x6C bit 31) run and the limit is not
// reached. Returns the counter it would leave and sets r3/r4/r5/cr as it would.
uint32_t timer_step(ppu_context* ctx,uint32_t system,uint32_t count) {
    ctx->gpr[4]=system;
    ctx->gpr[3]=vm_read32(system+0x64)&0x80u;
    set_cr0(ctx,int32_t(uint32_t(ctx->gpr[3])),0);
    if(!ctx->gpr[3])return count;
    ctx->gpr[3]=vm_read32(system+0x6C)&0x80000000u;
    set_cr0(ctx,int32_t(uint32_t(ctx->gpr[3])),0);
    if(!ctx->gpr[3])return count;
    ctx->gpr[5]=cv_play_time::limit;
    ctx->gpr[3]=count;
    set_cr0(ctx,int32_t(count),int32_t(cv_play_time::limit));
    if(!(int32_t(count)<int32_t(cv_play_time::limit)))return count;
    ctx->gpr[3]=uint64_t(count)+1;
    ctx->xer&=~(1u<<29);
    return count+1;
}
}

// Replaces the original adjacent pair, not the game logic or SRT formatter.
// Above 30 FPS the pair (+2 a frame, made for 30 FPS) used to run and then be
// corrected down to the elapsed time: between the two writes the counter stood
// a tick ahead, and a reader (LiveSplit) could see it step back by one -- which
// made the in-game-time load remover throw its removed door time away. Now the
// pair is evaluated without writing and the counter gets one final value,
// never below the one it had. At 30 FPS / smooth animation off: unchanged.
void cv_play_time_update(ppu_context* ctx) {
    static thread_local cv_play_time::Clock clock;
    const uint32_t stateAddress=vm_read32(CV_SCENE_SYSTEM);
    float elapsed=0;
    if(!cv_options::enabled("CV_SMOOTH_ANIMATION")||!stateAddress||!cv_fps_elapsed_ticks(&elapsed)) {
        clock.reset();
        const uint32_t start=stateAddress?vm_read32(stateAddress+0x8B0):0;
        ctx->lr=0x00028A88;CV_SCENE_FN_TIMER(ctx);
        ctx->lr=0x00028A8C;CV_SCENE_FN_TIMER(ctx);
        if(stateAddress)cv_lrt::counter().step(start,vm_read32(stateAddress+0x8B0),(vm_read8(CV_SRT_DOOR_FLAG)&1)!=0);
        return;
    }
    const uint32_t before=vm_read32(stateAddress+0x8B0);
    ctx->lr=0x00028A88;uint32_t after=timer_step(ctx,stateAddress,before);
    ctx->lr=0x00028A8C;after=timer_step(ctx,stateAddress,after);
    const uint32_t corrected=clock.advance(stateAddress,before,after,elapsed);
    cv_lrt::counter().step(before,corrected,(vm_read8(CV_SRT_DOOR_FLAG)&1)!=0);
    if(corrected!=before)vm_write32(stateAddress+0x8B0,corrected);
}
