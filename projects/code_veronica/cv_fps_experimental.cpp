/* Opt-in pacing experiment. Keep the guest's real-time delta calculation.
 * The first vblank-only experiment did not unlock this title's 30 FPS cap.
 * Addresses matched independently in each region's lifted frame routine.
 */
#include "ppu_recomp.h"
#include "cv_version.h"
#include "cv_scene_region.h"
#include "cv_fps_clock.h"
#include "cv_item_interpolation.h"
#include "cv_inventory_ui_interpolation.h"
#include "cv_fps_input.h"
#include "cv_options.h"
#include "cv_cutscene_skip.h"
#include "cv_message_replay.h"
#include "cv_door_trace.h"
#include "cv_menu_trace.h"
#include "cv_fade_interpolation.h"
#include "cv_free_camera.h"
#include "../../libs/input/pad_phys.h"
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <chrono>
#include <atomic>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
void CV_OG_FRAME_PACE(ppu_context*);
// These methods are invoked virtually through the guest function registry.
// There are no direct call sites in any of the three lifted images.
#if defined(CV_REGION_JP)
#define CV_BIO_UPDATE func_0020E9C0
static constexpr uint32_t bio_update_address=0x0020E9C0;
#define CV_ALFRED_FADE_UPDATE func_0022F3B0
static constexpr uint32_t alfred_fade_update_address=0x0022F3B0;
#define CV_CUTSCENE_FADE2_UPDATE func_00237678
static constexpr uint32_t cutscene_fade2_update_address=0x00237678;
#elif defined(CV_REGION_US)
#define CV_BIO_UPDATE func_0020E0D0
static constexpr uint32_t bio_update_address=0x0020E0D0;
#define CV_ALFRED_FADE_UPDATE func_0022EAC0
static constexpr uint32_t alfred_fade_update_address=0x0022EAC0;
#define CV_CUTSCENE_FADE2_UPDATE func_00236D88
static constexpr uint32_t cutscene_fade2_update_address=0x00236D88;
#else
#define CV_BIO_UPDATE func_00210070
static constexpr uint32_t bio_update_address=0x00210070;
#define CV_ALFRED_FADE_UPDATE func_00230A90
static constexpr uint32_t alfred_fade_update_address=0x00230A90;
#define CV_CUTSCENE_FADE2_UPDATE func_00238D58
static constexpr uint32_t cutscene_fade2_update_address=0x00238D58;
#endif
void CV_BIO_UPDATE(ppu_context*);
void CV_ALFRED_FADE_UPDATE(ppu_context*);
void CV_CUTSCENE_FADE2_UPDATE(ppu_context*);
extern "C" void ppu_register_function(uint64_t,void (*)(ppu_context*));
extern "C" void rsx_d3d12_pose_scene(uint32_t);
extern "C" void rsx_d3d12_camera_cut(void);
extern "C" void rsx_d3d12_camera_hold(int);
extern "C" void* rsx_d3d12_window();
extern "C" void rsx_d3d12_mouse_look(int);
extern "C" int rsx_d3d12_take_wheel(void);
extern "C" int cv_event_skip_take_press(void);
void CV_SCENE_FN_CAMERA_ORIGINAL(ppu_context*);
extern "C" int g_pad_block;
// CV_EVENT_LOG dev memory scan (cv_hang_watch.cpp).
void cv_scan_snapshot(int);void cv_scan_report(std::FILE*);void cv_scan_followup(std::FILE*,const char*);void cv_scan_free();
extern "C" void perf_overlay_toast(const wchar_t*,int);
extern "C" int rsx_d3d12_pose_replay_enabled(void);
extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
static void drain_scene(ppu_context* ctx) {
    while(g_trampoline_fn) {auto fn=g_trampoline_fn;g_trampoline_fn=nullptr;fn(ctx);}
}
namespace {
// Publish pacing to a possible engine worker as one consistent snapshot.
std::atomic<uint64_t> timing{0};
// Set when a single-frame fast-forward skip runs so the next CV_FN_FRAME_PACE
// discards the CPU wall-clock stall instead of dumping +0.2..0.6s into IGT
// (system+0x8B0) and LogicClock on the first frame back.
std::atomic<bool> skip_stall_pending{false};
float read_float(uint32_t a) { uint32_t b=vm_read32(a); float f; std::memcpy(&f,&b,4); return f; }
void write_float(uint32_t a,float f) { uint32_t b; std::memcpy(&b,&f,4);vm_write32(a,b); }
bool profile_enabled() {
    static const bool on=[] {const char* e=std::getenv("CV_FRAME_PROFILE");return e&&std::strcmp(e,"1")==0;}();
    return on;
}
bool enabled() {
    static const bool on=[] {const char* e=std::getenv("CV_FPS_TEST_60");return e&&std::strcmp(e,"1")==0;}();
    return on;
}
// In 60+ FPS mode, keep the guest's own frame-pace cap at 1000 so it never
// uses its coarse 1ms usleep; the RTSS-style limiter right before Present()
// in rsx_d3d12_backend.c enforces the exact user FPS target.
std::atomic<float> live_fps_cap{0.0f};
float frame_cap() { return 1000.0f; }
}
extern "C" void cv_set_fps_cap(float hz) {
    if(hz>=30.0f&&hz<=1000.0f)live_fps_cap.store(hz,std::memory_order_relaxed);
}
extern "C" int cv_get_fps_cap_hz(void) {
    if(!enabled())return 30;
    const float live=live_fps_cap.load(std::memory_order_relaxed);
    if(live>=30.0f)return int(live+0.5f);
    const char* unl=std::getenv("CV_FPS_UNLOCKED");
    if(unl&&std::strcmp(unl,"1")==0)return 1000;
    const char* cap=std::getenv("CV_FPS_CAP");
    if(cap&&*cap){const int v=std::atoi(cap);if(v>=30)return v;}
    return 60;
}
namespace {
// The renderer presents every native 30 Hz frame twice (interpolated, then
// recorded): the guest keeps its own pacing, one update and one draw a tick.
bool replay() {
    static const bool on=rsx_d3d12_pose_replay_enabled()!=0;
    return on;
}
}
extern "C" bool cv_fps_elapsed_ticks(float* out) {
    const uint64_t sample=timing.load(std::memory_order_acquire);
    if(!(sample>>32))return false;
    const uint32_t bits=static_cast<uint32_t>(sample);
    std::memcpy(out,&bits,sizeof bits);
    return true;
}
void CV_FN_FRAME_PACE(ppu_context* ctx) {
    if(!enabled()) { CV_OG_FRAME_PACE(ctx);return; }
    const uint32_t object=static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t previous=vm_read32(object+0x64);
    const uint8_t mode=vm_read8(object+0x68);
    const float base=read_float(object+0x60),cap=read_float(object+0x64);
    // Game init writes 30 into +60. Fixed-step mode (+68 != 0) waits
    // for one full logical tick. Select the original variable-step path,
    // with a 60 FPS cap: target delta is 30/60 = 0.5 logical ticks.
    // Keep the base at 30 so elapsed game time is not doubled.
    const bool change=base==30.0f && cap>=30.0f && cap<=3000.0f && mode<=1 && !replay();
    if(change) {write_float(object+0x64,frame_cap());vm_write8(object+0x68,0);}
    static bool announced=false;
    if(!announced) {
        std::fprintf(stderr,"[FPS60 %s] engine object=%08X base=%g cap=%g mode=%u override=%u\n",CV_TITLE_ID,object,base,cap,unsigned(mode),unsigned(change));
        announced=true;
    }
    CV_OG_FRAME_PACE(ctx);
    uint32_t step_bits=vm_read32(object+0x90);
    if(change&&skip_stall_pending.exchange(false,std::memory_order_acq_rel)) {
        step_bits=0u;
    }
    timing.store(change?(0x100000000ull|step_bits):0,std::memory_order_release);
    // No lasting guest setting. Leave a change made by the original routine alone.
    if(change) {
        if(read_float(object+0x64)==frame_cap())vm_write32(object+0x64,previous);
        if(vm_read8(object+0x68)==0)vm_write8(object+0x68,mode);
    }
    if(!profile_enabled())return;
    using Clock=std::chrono::steady_clock;
    static auto start=Clock::now();static unsigned frames=0;static double steps=0;
    frames++;steps+=read_float(object+0x90);
    const auto now=Clock::now();const double elapsed=std::chrono::duration<double>(now-start).count();
    if(elapsed>=5.0) {
        std::fprintf(stderr,"[FPS60 %s] pacing_calls_per_second=%.2f delta_ticks_per_second=%.2f last_step=%.4f override=%u\n",CV_TITLE_ID,frames/elapsed,steps/elapsed,read_float(object+0x90),unsigned(change));
        start=now;frames=0;steps=0;
    }
}

namespace {
bool free_camera_hd(ppu_context*);
#include "cv_smooth_animation.h"
#include "cv_free_camera_fly.h"
// CV_SKIP_EVENTS=1: in rm_317 v0 (self-destruct airport lift), fast-forward the ~4.5 s unskippable
// lift ride before Alfred's skippable scene inside a single frame so no ride frames are shown and
// all room-script threads stay in lockstep across EU/US/JP.
void fast_forward_alfred_lift(ppu_context* ctx) {
    const bool on=cv_options::enabled("CV_SKIP_EVENTS");
    if(!on)return;
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(!system)return;
    if(vm_read8(CV_SRT_ROOM)!=3||vm_read8(CV_SRT_ROOM+1)!=0x17||vm_read8(CV_SRT_ROOM+2)!=0)return;
    if(vm_read32(system+0x2A6A4)!=0x62||vm_read32(system+0x2A6A0)==0)return;
    const uint32_t f74=vm_read32(system+0x74),f70=vm_read32(system+0x70),f78=vm_read32(system+0x78);
    if(((f74&7)!=4&&(f74&7)!=6)||!(f70&0x01010000u)||(f70&0x00004200u)||(f78&0x10000000u))return;
    if(!cv_event_skip_take_press())return;
    const uint32_t timer_on=vm_read32(system+0x1B170),saved_left=vm_read32(system+0x1B174);
    const ppu_context base=*ctx;
    unsigned ticks=0;
    for(;ticks<180;ticks++) {
        *ctx=base;
        CV_BIO_UPDATE(ctx);
        drain_scene(ctx);
        if(vm_read8(CV_SRT_ROOM)!=3||vm_read8(CV_SRT_ROOM+1)!=0x17||vm_read8(CV_SRT_ROOM+2)!=0)break;
        const uint32_t n70=vm_read32(system+0x70),n78=vm_read32(system+0x78),n74=vm_read32(system+0x74);
        if((n78&0x10000000u)||((n74&7)!=4&&(n74&7)!=6)||(n70&0x4000u))break;
    }
    if(timer_on&&saved_left&&vm_read32(system+0x1B170))vm_write32(system+0x1B174,saved_left);
    if(ticks) {
        skip_stall_pending.store(true,std::memory_order_release);
        rsx_d3d12_camera_cut();
        char note[96];std::snprintf(note,sizeof note,"[EVENT-SKIP] countdown lift: pre-Alfred ride fast-forwarded (%u ticks)",ticks);
        std::printf("%s\n",note);std::fflush(stdout);
        native_event_log_note(note);
    }
}
void fast_forward_cutscene_skip(ppu_context* ctx) {
    if(!cv_cutscene_skip_active())return;
    const ppu_context incoming=*ctx;
    const auto started=std::chrono::steady_clock::now();
    unsigned ticks=0;
    for(;ticks<600&&cv_cutscene_skip_active();++ticks) {
        *ctx=incoming;
        CV_BIO_UPDATE(ctx);
        drain_scene(ctx);
        cv_cutscene_skip_tick();
        if(std::chrono::steady_clock::now()-started>std::chrono::milliseconds(600))break;
    }
    if(ticks)skip_stall_pending.store(true,std::memory_order_release);
    *ctx=incoming;
}
void bio_update_skip_only(ppu_context* ctx) {
    const ppu_context incoming=*ctx;
    CV_BIO_UPDATE(ctx);
    drain_scene(ctx);
    *ctx=incoming;
    fast_forward_alfred_lift(ctx);
    fast_forward_cutscene_skip(ctx);
}
// [MENU60] study log (issue #80): one line whenever the game's menu state
// changes, with how the frames since the previous line were made: logic ticks,
// rebuilt room frames, rebuilt door frames, inventory sprites moved. A frame
// that is none of these repeats the last tick's image (30 FPS look).
void menu_frame_log(unsigned ticks,bool room,bool door,bool inventory) {
    static const bool on=[]{const char* e=std::getenv("CV_MENU_LOG");return e&&std::strcmp(e,"1")==0;}();
    if(!on)return;
    static uint32_t last[6]={~0u,~0u,~0u,~0u,~0u,~0u};
    static unsigned frames=0,tick_frames=0,room_frames=0,door_frames=0,inv_frames=0,still=0;
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    uint32_t now[6]={0,0,0,0,0,0};
    if(system) {
        now[0]=vm_read32(system+0x64)&~vm_read32(system+0x68);   // running tasks
        now[1]=vm_read32(system+0x70);now[2]=vm_read32(system+0x74);
        now[3]=vm_read32(system+0x2A6AC);                         // door mode
    }
    now[4]=vm_read32(CV_SCENE_INVENTORY+0x44);now[5]=vm_read32(CV_SCENE_INVENTORY+0x48);
    frames++;if(ticks)tick_frames++;if(room)room_frames++;if(door)door_frames++;if(inventory)inv_frames++;
    bool fade=false;
    fade=cv_fade_interpolation::borrowed;
    if(!ticks&&!room&&!door&&!inventory&&!fade)still++;
    if(std::memcmp(now,last,sizeof now)==0)return;
    std::fprintf(stderr,"[MENU60] tasks=%08X x70=%08X x74=%08X door=%08X inv44=%08X inv48=%08X | before: frames=%u ticks=%u room=%u door=%u inventory=%u repeated=%u\n",
        now[0],now[1],now[2],now[3],now[4],now[5],frames,tick_frames,room_frames,door_frames,inv_frames,still);
    std::memcpy(last,now,sizeof now);
    frames=tick_frames=room_frames=door_frames=inv_frames=still=0;
}
// Virtual room-object update (JP 0022F3B0 / US 0022EAC0 / EU 00230A90) runs
// once per DRAWN frame outside 30 Hz CV_BIO_UPDATE. During Alfred's palace
// sniper cutscene (rm_1021, camera cut 0x10), it counts obj+0x15B4 up to 0x202
// (515 frames) before calling bhSetFade(0xFF000000, 180.0f). At 60+ FPS that
// counter ran 2x..7x too fast and faded the cutscene to black while Alfred was
// still talking. Pace obj+0x15B4 strictly by 30 Hz logic ticks.
std::atomic<unsigned> alfred_fade_budget{0};
std::atomic<unsigned> cutscene_fade2_budget{0};
template<void (*OrigFn)(ppu_context*), std::atomic<unsigned>& Budget>
void cutscene_fade_update_30hz(ppu_context* ctx) {
    const uint32_t obj=static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t before=obj?vm_read32(obj+0x15B4u):0u;
    OrigFn(ctx);
    if(!obj)return;
    const uint32_t after=vm_read32(obj+0x15B4u);
    if(after==before+1u) {
        const unsigned step=Budget.exchange(0u,std::memory_order_relaxed);
        if(step!=1u)vm_write32(obj+0x15B4u,before+step);
    } else if(after==0u) {
        Budget.store(0u,std::memory_order_relaxed);
    }
}
void bio_update_30hz(ppu_context* ctx) {
    const bool smooth=cv_options::enabled("CV_SMOOTH_ANIMATION");
    const bool input_fix=cv_options::enabled("CV_INPUT_COMFORT");
    if(smooth)cv_item_interpolation::restore();
    cv_inventory_ui::restore();
    cv_fade_interpolation::restore();
    native_scene_restore();
    static thread_local cv_fps::LogicClock clock;
    static thread_local cv_fps_input::Latch input;
    const uint64_t sample=timing.load(std::memory_order_acquire);
    unsigned count=1;float elapsed_ticks=1;
    if(!(sample>>32)) {
        // Native pacing (replay or unrecognised object): one update a frame.
        const ppu_context incoming=*ctx;
        clock.reset();input.reset();cv_item_interpolation::reset();cv_inventory_ui::reset();
        cv_fade_interpolation::reset();
        cv_message_replay::begin_tick();cv_door_interpolation::begin_tick();
        CV_BIO_UPDATE(ctx);
        drain_scene(ctx);
        cv_message_replay::end_tick();cv_door_interpolation::end_tick();
        *ctx=incoming;
        fast_forward_alfred_lift(ctx);
        fast_forward_cutscene_skip(ctx);
        if(!replay())return;
    }else {
        uint32_t bits=static_cast<uint32_t>(sample);std::memcpy(&elapsed_ticks,&bits,4);
        count=clock.advance(elapsed_ticks);
        if(input_fix)input.capture();
        // The virtual method is void. Skipped updates leave the incoming guest
        // context alone; each executed update gets the same incoming arguments.
        const ppu_context incoming=*ctx;
        for(unsigned i=0;i<count;i++) {
            *ctx=incoming;
            if(input_fix)input.begin_tick(i==0);
            cv_inventory_ui::begin();
            native_scene_before();
            cv_message_replay::begin_tick();cv_door_interpolation::begin_tick();
            CV_BIO_UPDATE(ctx);
            drain_scene(ctx);
            cv_message_replay::end_tick();cv_door_interpolation::end_tick();cv_menu_trace::after_tick();
            *ctx=incoming;
            fast_forward_alfred_lift(ctx);
            fast_forward_cutscene_skip(ctx);
            if(input_fix)input.end_tick();
            native_scene_after();
            if(smooth)cv_item_interpolation::capture();
            cv_inventory_ui::capture();
            cv_fade_interpolation::capture();
        }
        render_scene_between_ticks(ctx,count,clock.phase());
        const bool room_frame=scene_replacing_active.load(std::memory_order_relaxed);
        bool door_frame=false;
        // Door and stair animations (cv_door_interpolation.h).
        if(cv_options::enabled("CV_SMOOTH_ANIMATION"))
            door_frame=cv_door_interpolation::render(ctx,clock.phase(),room_frame,[](ppu_context* c){drain_scene(c);});
        if(smooth)cv_item_interpolation::render(clock.phase());
        cv_inventory_ui::render(clock.phase());
        cv_fade_interpolation::render(clock.phase(),elapsed_ticks);
        menu_frame_log(count,room_frame,door_frame,cv_inventory_ui::borrowed);
    }
    if(count) {
        unsigned cur=alfred_fade_budget.load(std::memory_order_relaxed);
        alfred_fade_budget.store(std::min(cur+count,8u),std::memory_order_relaxed);
        unsigned cur2=cutscene_fade2_budget.load(std::memory_order_relaxed);
        cutscene_fade2_budget.store(std::min(cur2+count,8u),std::memory_order_relaxed);
    } else {
        // HOW TO PLAY (task bit 24) updates every rendered frame outside 30 Hz
        // logic and reads edge-pressed LEFT/RIGHT from system+0x1B0C8 without
        // clearing it. On non-tick render frames, clear stale LEFT/RIGHT bits
        // so a single tap advances exactly 1 page instead of jumping 1->6.
        const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
        if(system&&(vm_read32(system+0x64)&0x01000000u)) {
            const uint32_t p=vm_read32(system+0x1B0C8);
            if(p&0x000Cu)vm_write32(system+0x1B0C8,p&~0x000Cu);
        }
    }
    // Self-destruct countdown (system+0x1B170 on, +0x1B174 frames left at 60
    // a second): the game takes 2 off once per DRAWN frame, outside the 30 Hz
    // logic, so at 60 FPS it ran twice as fast. Allow only 2 per logic update
    // and give back the rest.
    {
        static uint32_t last=0;static unsigned budget=0;
        const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
        const uint32_t on=system?vm_read32(system+0x1B170):0,left=system?vm_read32(system+0x1B174):0;
        if(!on||!left||!last||left>last){last=on?left:0;budget=0;}
        else {
            budget=std::min(budget+2*count,8u);
            const uint32_t taken=last-left;
            if(taken>budget){vm_write32(system+0x1B174,left+(taken-budget));last=left+(taken-budget);budget=0;}
            else {budget-=taken;last=left;}
        }
    }
    // Script/event timer (system+0x8B4, e.g. Steve Trap 1-minute rescue timer):
    // func_001ABD58 (JP) / 001ABCB0 (US) / 001AD708 (EU) adds +1 once per DRAWN
    // frame outside the 30 Hz logic (confirmed via MARK #3: +245/s at 246 FPS
    // vs +30/s native). Allow only +1 per 30 Hz logic update and give back the
    // rest; only resync on script reset (cur < last) or save-load IGT jump.
    {
        static uint32_t last=0, last_igt=0;static unsigned budget=0;static bool have=false;
        const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
        const uint32_t cur=system?vm_read32(system+0x8B4):0;
        const uint32_t igt=system?vm_read32(CV_SRT_TIME):0;
        const bool jumped=!have||cur<last||igt<last_igt||(igt-last_igt)>180u;
        if(!system||jumped){last=cur;last_igt=igt;budget=0;have=(system!=0);}
        else {
            last_igt=igt;
            budget=std::min(budget+count,8u);
            const uint32_t added=cur-last;
            if(added>budget){
                const uint32_t fixed=last+budget;
                vm_write32(system+0x8B4,fixed);
                last=fixed;budget=0;
            } else {
                budget-=added;last=cur;
            }
        }
    }
    static const bool interpolate=[] {const char* e=std::getenv("CV_RENDER_INTERPOLATION");return e&&std::strcmp(e,"1")==0;}();
    if(interpolate) {
        static const uint32_t markers[]={0x3D650,0x3C4FC,0x3A4D0,0x3E814};
        uint32_t c=vm_read8(CV_SRT_CHARACTER),scene=0;
        if(c<4&&vm_read32(CV_SRT_RDX)==markers[c])scene=0x80000000u|(uint32_t(vm_read8(CV_SRT_ROOM))<<16)|(uint32_t(vm_read8(CV_SRT_ROOM+1))<<8)|c;
        rsx_d3d12_pose_scene(scene);
    }
    if(!profile_enabled())return;
    using Clock=std::chrono::steady_clock;
    static thread_local auto start=Clock::now();
    static thread_local unsigned draws=0,updates=0;
    draws++;updates+=count;
    const auto now=Clock::now();double seconds=std::chrono::duration<double>(now-start).count();
    if(seconds>=5.0) {
        std::fprintf(stderr,"[FPS60-LOGIC %s] render_updates_per_second=%.2f game_updates_per_second=%.2f ticks=%.4f\n",CV_TITLE_ID,draws/seconds,updates/seconds,elapsed_ticks);
        draws=0;updates=0;start=now;
    }
}
}
// True while native 60 FPS rebuilds the frame: the extra scene pass then
// drops the game's own 2D layer (the self-destruct countdown), so the port
// draws that countdown itself (cv_combat_hud.cpp). Read from the render thread.
extern "C" int cv_native_scene_replacing(void) {
    return enabled()&&cv_options::enabled("CV_SMOOTH_ANIMATION")&&scene_replacing_active.load(std::memory_order_relaxed)?1:0;
}
extern "C" void cv_event_log_note(const char* text) {
    native_event_log_note(text);
}
extern "C" void cv_fps_register_game_update() {
    cv_cutscene_skip_register_hooks();
    ppu_register_function(uint32_t(CV_SCENE_HD_UPDATE),free_camera_hd_update);
    const char* raw=std::getenv("CV_FPS_BENCHMARK_RAW");
    if(!enabled()) {
        ppu_register_function(bio_update_address,bio_update_skip_only);
        return;
    }
    if(raw&&std::strcmp(raw,"1")==0) {
        std::fprintf(stderr,"[FPS60] RAW benchmark: game logic still runs once per rendered frame\n");return;
    }
    ppu_register_function(bio_update_address,bio_update_30hz);
    ppu_register_function(alfred_fade_update_address,cutscene_fade_update_30hz<CV_ALFRED_FADE_UPDATE,alfred_fade_budget>);
    ppu_register_function(cutscene_fade2_update_address,cutscene_fade_update_30hz<CV_CUTSCENE_FADE2_UPDATE,cutscene_fade2_budget>);
    if(cv_options::enabled("CV_SMOOTH_ANIMATION")) {
        ppu_register_function(uint32_t(CV_SCENE_PREPARE_CUT),native_prepare_cut);
    }
    std::fprintf(stderr,"[FPS60] 30 Hz game update experiment registered at %08X; rendering kept separate\n",bio_update_address);
}
