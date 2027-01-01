// Native unskippable 3D cutscene skip engine (CV_SKIP_ALL_CUTSCENES).
// Parameterized across JP (NPJB00135), US (NPUB30467), and EU (NPEB00553).
#include "cv_cutscene_skip.h"
#include "cv_scene_region.h"
#include "cv_version.h"
#include "cv_options.h"
#include "ppu_recomp.h"
#include "../../libs/input/pad_map.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

extern "C" uint8_t* vm_base;
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*));
extern "C" void rsx_d3d12_camera_cut(void);
extern "C" void rsx_d3d12_set_cutscene_skip_hold_hook(int (*hold_fn)(void));
extern "C" void cell_pad_set_cutscene_skip_hooks(unsigned (*report_fn)(unsigned, int), int (*is_skipping_fn)(void));
extern "C" void perf_overlay_skip_hint(const wchar_t* text, int visible);

#if defined(CV_REGION_JP)
static constexpr uint32_t CV_SKIP_ENEMY_BASE  = 0x00BDEBF8u;
static constexpr uint32_t CV_SKIP_VM_PC       = 0x00CA75ACu;
static constexpr uint32_t CV_SKIP_VM_CUR      = 0x00CA75C8u;
static constexpr uint32_t CV_SKIP_VM_TASKS    = 0x00CA75D0u;
static constexpr uint32_t CV_SKIP_ADDR_DELAY  = 0x00137BC8u;
static constexpr uint32_t CV_SKIP_ADDR_FRAME  = 0x0012EB5Cu;
static constexpr uint32_t CV_SKIP_ADDR_COND   = 0x00137CA0u;
static constexpr uint32_t CV_SKIP_ADDR_YIELD  = 0x00137E50u;
static constexpr uint32_t CV_SKIP_ADDR_OP8D   = 0x00133974u;
#define CV_SKIP_FN_DELAY func_00137BC8
#define CV_SKIP_FN_FRAME func_0012EB5C
#define CV_SKIP_FN_COND  func_00137CA0
#define CV_SKIP_FN_YIELD func_00137E50
#define CV_SKIP_FN_OP8D  func_00133974
#elif defined(CV_REGION_US)
static constexpr uint32_t CV_SKIP_ENEMY_BASE  = 0x00BDEB78u;
static constexpr uint32_t CV_SKIP_VM_PC       = 0x00CA752Cu;
static constexpr uint32_t CV_SKIP_VM_CUR      = 0x00CA7548u;
static constexpr uint32_t CV_SKIP_VM_TASKS    = 0x00CA7550u;
static constexpr uint32_t CV_SKIP_ADDR_DELAY  = 0x00137C30u;
static constexpr uint32_t CV_SKIP_ADDR_FRAME  = 0x0012EBC4u;
static constexpr uint32_t CV_SKIP_ADDR_COND   = 0x00137D08u;
static constexpr uint32_t CV_SKIP_ADDR_YIELD  = 0x00137EB8u;
static constexpr uint32_t CV_SKIP_ADDR_OP8D   = 0x001339DCu;
#define CV_SKIP_FN_DELAY func_00137C30
#define CV_SKIP_FN_FRAME func_0012EBC4
#define CV_SKIP_FN_COND  func_00137D08
#define CV_SKIP_FN_YIELD func_00137EB8
#define CV_SKIP_FN_OP8D  func_001339DC
#else
static constexpr uint32_t CV_SKIP_ENEMY_BASE  = 0x00BEEE78u;
static constexpr uint32_t CV_SKIP_VM_PC       = 0x00CB782Cu;
static constexpr uint32_t CV_SKIP_VM_CUR      = 0x00CB7848u;
static constexpr uint32_t CV_SKIP_VM_TASKS    = 0x00CB7850u;
static constexpr uint32_t CV_SKIP_ADDR_DELAY  = 0x00138030u;
static constexpr uint32_t CV_SKIP_ADDR_FRAME  = 0x0012EFC4u;
static constexpr uint32_t CV_SKIP_ADDR_COND   = 0x00138108u;
static constexpr uint32_t CV_SKIP_ADDR_YIELD  = 0x001382B8u;
static constexpr uint32_t CV_SKIP_ADDR_OP8D   = 0x00133DDCu;
#define CV_SKIP_FN_DELAY func_00138030
#define CV_SKIP_FN_FRAME func_0012EFC4
#define CV_SKIP_FN_COND  func_00138108
#define CV_SKIP_FN_YIELD func_001382B8
#define CV_SKIP_FN_OP8D  func_00133DDC
#endif

void CV_SKIP_FN_DELAY(ppu_context*);
void CV_SKIP_FN_FRAME(ppu_context*);
void CV_SKIP_FN_COND(ppu_context*);
void CV_SKIP_FN_YIELD(ppu_context*);
void CV_SKIP_FN_OP8D(ppu_context*);
static uint32_t labWord(uint32_t a){
    uint32_t v=0;
    if(a>=65536 && uint64_t(a)+4<=0x100000000ull) memcpy(&v,vm_base+a,4);
    return __builtin_bswap32(v);
}
static bool labReadable(uint32_t address,unsigned count){
    if(address<65536||uint64_t(address)+count>0x100000000ull)return false;
    const uint8_t* p=vm_base+address;const uint8_t* end=p+count;
    while(p<end){MEMORY_BASIC_INFORMATION m{};if(!VirtualQuery(p,&m,sizeof m)||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return false;
        const auto* next=static_cast<const uint8_t*>(m.BaseAddress)+m.RegionSize;if(next<=p)return false;p=next;}
    return true;
}
static volatile LONG labVisualState;
static bool labProbeOnly;
static inline void labSetVisual(LONG v){ if(!labProbeOnly) InterlockedExchange(&labVisualState,v); }
static unsigned lab906Delays,lab906Frames;
static unsigned lab009LoopYields;
static bool lab009Event2Mode;
static bool labDoorArmed;
static ULONGLONG labSelectCooldownUntil;
static uint32_t labDoorRoom;
static unsigned labDoorMode; // 0=normal, 1=rm105 part1 (stop at tasks&0x1000)
static unsigned lab401ReturnTask;
static ULONGLONG labDoorStarted;
static unsigned labDoorTicks;
static unsigned lab109Segment,lab109ShortenedWaits;
static uint32_t lab109Ending;
static unsigned lab109SecondTicks,lab109FollowingTicks;
static ULONGLONG lab109FollowingAt;
static uint32_t lab10DTransferPC;
static unsigned lab10DSavedTicks;
void cv_cutscene_skip_tick(){
    ++labDoorTicks;
    if(labDoorRoom!=0x01090000u||lab109Segment!=2)return;
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    if(labWord(sys+0x78)==0x54700000u){
        if(!lab109FollowingAt)lab109FollowingAt=GetTickCount64();
        ++lab109FollowingTicks;
    }else{
        ++lab109SecondTicks;
    }
}
int cv_cutscene_skip_active(){
    if(!labDoorArmed)return 0;
    const uint32_t room=labWord(CV_SRT_ROOM),sys=labWord(CV_SCENE_SYSTEM);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    bool scripts=false;
    const unsigned maxTask=(labDoorRoom==0x01050000)?6u:(labDoorRoom==0x04020000)?10u:16u;
    for(unsigned i=0;i<maxTask;++i){
        if((labDoorRoom==0x010D0000||labDoorRoom==0x010D0100)&&i==10)continue;
        if((labDoorRoom==0x04030100u||labDoorRoom==0x04040200u||labDoorRoom==0x05010000u)&&i==10)continue;
        if(labDoorRoom==0x03110200&&i==7)continue;
        if(labDoorRoom==0x030E0000&&i==1)continue;
        if(labWord(CV_SKIP_VM_TASKS+i*0x134+4)&0x01000000u)scripts=true;
    }
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const bool controlReturned=!(f70&0x01000000u)&&!(f74&4u);
    const uint32_t t0pc=labWord((CV_SKIP_VM_TASKS+12u));
    const bool t0Is109Watcher=labDoorRoom==0x01090000u&&labReadable(t0pc,4)&&labWord(t0pc)==0xF3012604u;
    const bool markedSceneDone=labDoorRoom==0x01090000
        ?(labDoorMode==1
            ?room==labDoorRoom&&((tasks&0x1000u)||controlReturned)
            :room==labDoorRoom&&controlReturned&&(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||t0Is109Watcher))
        :labDoorRoom==0x010A0000&&
            (room==0x02000000u||(room==labDoorRoom&&(f74&7u)==1u&&tasks==0x00700040u));
    const bool introReachedNextTask=labDoorMode==4&&room==labDoorRoom&&(tasks&0x200u);
    // In rm_008 v0 task 1 normally survives the return to gameplay.
    const bool room007Done=labDoorRoom==0x00070000u&&room==labDoorRoom&&
        controlReturned&&!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    const bool room008Done=labDoorRoom==0x00080000u&&room==labDoorRoom&&controlReturned&&
        !((labWord(CV_SKIP_VM_TASKS+2*0x134+4)|labWord(CV_SKIP_VM_TASKS+3*0x134+4))&0x01000000u);
    const bool room00BDone=labDoorRoom==0x000B0000u
        ?room==0x000C0000u||(room==labDoorRoom&&(f74&7u)==1u&&tasks==0x00700040u)
        :labDoorRoom==0x000B0100u&&room==labDoorRoom&&controlReturned&&
            !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    const bool room204Done=labDoorRoom==0x02040000u&&room==labDoorRoom&&controlReturned&&
        !(labWord(CV_SKIP_VM_TASKS+0x134+4)&0x01000000u);
    // In rm_206 the main script has a native 45-frame follow-up after control returns (12 01).
    // f70 can be 00010000 or 00015000 on return; exit immediately on controlReturned && f74==0.
    const bool room206Done=labDoorRoom==0x02060000u&&room==labDoorRoom&&controlReturned&&f74==0u;
    const uint32_t soundLoad=labWord(sys+0x1B130);
    const bool room10DTransfer=labDoorMode==5&&
        (room==0x010E0000u||(room==labDoorRoom&&tasks==0x00700040u&&
            ((f74&7u)==1u||((f74&7u)==5u&&soundLoad))));
    const bool room401Transfer=labDoorMode==6&&
        (room==0x05000000u||(room==labDoorRoom&&tasks==0x00700040u&&
            ((f74&7u)==1u||((f74&7u)==5u&&soundLoad))));
    // These cutscenes finish with their first two tasks. Higher-numbered
    // tasks also run in gameplay in the natural captures.
    const bool room401Control=labDoorMode==7&&room==labDoorRoom&&controlReturned&&
        !((labWord((CV_SKIP_VM_TASKS+4u))|labWord(CV_SKIP_VM_TASKS+0x134+4))&0x01000000u);
    // The same scene can occupy slots 0â€“2 or 7â€“9 after a reload.
    const uint32_t returnTask=(CV_SKIP_VM_TASKS+4u)+lab401ReturnTask*0x134;
    const bool room401Return=labDoorMode==8&&room==labDoorRoom&&controlReturned&&
        !((labWord(returnTask)|labWord(returnTask+0x134)|labWord(returnTask+2*0x134))&0x01000000u);
    const bool room601Done=labDoorRoom==0x06010000u&&room==labDoorRoom&&
        controlReturned&&!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    const bool room603Handoff=labDoorMode==10&&room==labDoorRoom&&controlReturned&&
        !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)&&((f74&0x100u)||(tasks&0x200u));
    const bool room607Done=labDoorRoom==0x06070000u&&room==labDoorRoom&&controlReturned&&
        !((labWord((CV_SKIP_VM_TASKS+4u))|labWord((CV_SKIP_VM_TASKS+4u)+0x134))&0x01000000u);
    // In rm_608 v0, the animation hands off to a message/item prompt (f70&0x200 / tasks&0x200)
    // while ambient enemy tasks 12..16 persist in gameplay.
    const bool room608Done=labDoorRoom==0x06080000u&&room==labDoorRoom&&
        ((f70&0x200u)||(tasks&0x200u)||controlReturned);
    // rm_602 hands off to a message before returning to gameplay.
    const bool room602Handoff=labDoorRoom==0x06020000u&&room==labDoorRoom&&
        ((f70&0x200u)||((f74&0x850u)==0x850u&&tasks==0x00700340u));
    const bool room700Handoff=labDoorRoom==0x07000000u&&room==labDoorRoom&&
        controlReturned&&(f74&7u)==1u&&tasks==0x00700040u;
    const bool room70BOr710Transfer=((labDoorRoom&0xFFFF0000u)==0x070B0000u||(labDoorRoom&0xFFFF0000u)==0x07100000u)&&
        (room!=labDoorRoom||(room==labDoorRoom&&(f74&7u)==1u&&tasks==0x00700040u));
    // In rm_70E v0, real task 2 (TASK 3) has a 60-frame tail after control returns;
    // release on the exact tick control returns so fast-forward never runs gameplay ticks.
    const bool room70EDone=labDoorRoom==0x070E0000u&&room==labDoorRoom&&
        controlReturned&&!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    // In rm_800 and rm_801, ambient room tasks (9..15 / 10,12) persist in gameplay;
    // exit on the exact tick control returns and the cutscene's own tasks finish.
    const bool room800Done=(labDoorRoom&0xFFFF0000u)==0x08000000u&&room==labDoorRoom&&controlReturned&&
        !((labWord(CV_SKIP_VM_TASKS+4*0x134+4)|labWord(CV_SKIP_VM_TASKS+5*0x134+4)|labWord(CV_SKIP_VM_TASKS+6*0x134+4)|labWord(CV_SKIP_VM_TASKS+7*0x134+4))&0x01000000u);
    const bool room801Done=(labDoorRoom&0xFFFF0000u)==0x08010000u&&room==labDoorRoom&&controlReturned&&
        !((labWord((CV_SKIP_VM_TASKS+4u))|labWord(CV_SKIP_VM_TASKS+0x134+4)|labWord(CV_SKIP_VM_TASKS+2*0x134+4))&0x01000000u);
    // In rm_715 v2, real task 7 (TASK 8) remains at state=01FF0000 in gameplay;
    // exit on the exact tick control returns and real task 0 finishes.
    const bool room715Done=(labDoorRoom&0xFFFF0000u)==0x07150000u&&room==labDoorRoom&&controlReturned&&
        !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    // In rm_70A, real task 0 has a 40-frame tail (F9 00 28 A6 35 00 14 FF) after 12 01;
    // exit on the exact tick control returns so fast-forward never runs gameplay ticks.
    const bool room70ADone=(labDoorRoom&0xFFFF0000u)==0x070A0000u&&room==labDoorRoom&&controlReturned;
    const bool room903Done=(labDoorRoom&0xFFFF0000u)==0x09030000u&&room==labDoorRoom&&controlReturned&&
        !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    // In rm_904 v0, real task 0 finishes and hands off to a manual message (TASK 4 / f70&0x200).
    const bool room904Done=(labDoorRoom&0xFFFF0000u)==0x09040000u&&room==labDoorRoom&&
        ((f70&0x200u)||(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)&&(tasks&0x200u)));
    // In rm_911 v0, real task 0 spawns real task 11 (50-frame post-control BGM fade) right after 12 01;
    // exit on the exact tick control returns and real task 0 finishes.
    const bool room911Done=(labDoorRoom&0xFFFF0000u)==0x09110000u&&room==labDoorRoom&&controlReturned&&
        !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u);
    // In rm_90B v0, TASK 2 may linger briefly after event 1 returns control; exit immediately on controlReturned.
    const bool room90BDone=(labDoorRoom&0xFFFF0000u)==0x090B0000u&&room==labDoorRoom&&controlReturned;
    // In rm_91D v1, real task 10 (TASK 11) is a permanent ambient sound loop;
    // exit on the exact tick control returns and real tasks 0 & 1 finish.
    const bool room91DDone=(labDoorRoom&0xFFFF0000u)==0x091D0000u&&room==labDoorRoom&&controlReturned&&
        !((labWord((CV_SKIP_VM_TASKS+4u))|labWord(CV_SKIP_VM_TASKS+0x134+4))&0x01000000u);
    // In rm_920 v3, event 1 returns control while TASK 1 lingers; event 2 transfers to rm_914.
    const bool room920Done=(labDoorRoom&0xFFFF0000u)==0x09200000u&&
        (room!=labDoorRoom||(room==labDoorRoom&&((f74&7u)==1u&&tasks==0x00700040u))||
         (room==labDoorRoom&&controlReturned&&!(labWord(CV_SKIP_VM_TASKS+0x134+4)&0x01000000u)));
    // In rm_915 v0, the animation hands off to an item/message prompt (tasks&0x200 / f70&0x200).
    const bool room915Done=(labDoorRoom&0xFFFF0000u)==0x09150000u&&room==labDoorRoom&&((f70&0x200u)||(tasks&0x200u));
    const bool room301Done=(labDoorRoom&0xFFFFFF00u)==0x03010200u&&room==labDoorRoom&&((f70&0x200u)||(tasks&0x200u)||controlReturned);
    const bool room306Done=labDoorRoom==0x03060000u&&room==labDoorRoom&&controlReturned&&!((labWord((CV_SKIP_VM_TASKS+4u))|labWord(CV_SKIP_VM_TASKS+0x134+4))&0x01000000u);
    const bool room402CraneDone=labDoorRoom==0x04020000u&&labDoorMode==12&&room==labDoorRoom&&!(f74&7u);
    // In rm_917 v0, event 1's real task 1 (TASK 2) ends without FF (stays state=01FF0000);
    // exit on the exact tick control returns and real task 2 (player) finishes.
    const bool room917Done=(labDoorRoom&0xFFFF0000u)==0x09170000u&&room==labDoorRoom&&controlReturned&&
        !(labWord(CV_SKIP_VM_TASKS+2*0x134+4)&0x01000000u);
    // In rm_91E (091E0001 / 091E0002):
    // - 091E0001 event 1 MUST exit on the exact tick real task 2 (player) calls 12 01 FF
    //   so gameplay ticks never fast-forward (preserves full reaction window to save Claire);
    // - 091E0001 event 2 (mode 11) hands off to the FMV/CGI (tasks&0x1000 or tasks==00700040) or transfers to 091E0002;
    // - 091E0002 exits on the exact tick control returns (before TASK 2's 10-frame post-12 01 BGM tail).
    const bool room91EDone=(labDoorRoom==0x091E0001u&&(labDoorMode==11
        ?(room!=labDoorRoom||(room==labDoorRoom&&((tasks&0x1000u)||(tasks==0x00700040u&&((f74&7u)==1u||(f74&7u)==5u)))))
        :(room==labDoorRoom&&controlReturned&&!(labWord(CV_SKIP_VM_TASKS+2*0x134+4)&0x01000000u))))||
        (labDoorRoom==0x091E0002u&&room==labDoorRoom&&controlReturned);
    // Migrated early-game scenes (now unified on labDoorArmed):
    const bool room004Done=labDoorRoom==0x00040000u&&room==labDoorRoom&&((f70&0x200u)||(tasks&0x200u));
    const bool room005Done=(labDoorRoom&0xFFFF0000u)==0x00050000u&&room==labDoorRoom&&controlReturned&&
        (labDoorMode==13||!((labWord((CV_SKIP_VM_TASKS+4u))|labWord(CV_SKIP_VM_TASKS+0x134+4))&0x01000000u));
    const bool room009Done=labDoorRoom==0x00090000u&&room==labDoorRoom&&(lab009Event2Mode
        ?((f70&0x200u)||(controlReturned&&!(f74&7u)&&!((labWord((CV_SKIP_VM_TASKS+4u))|labWord(CV_SKIP_VM_TASKS+0x134+4)|labWord(CV_SKIP_VM_TASKS+2*0x134+4))&0x01000000u)))
        :(controlReturned&&!(f74&7u)&&!(labWord(CV_SKIP_VM_TASKS+0x134+4)&0x01000000u)));
    const bool room009V1Done=labDoorRoom==0x00090100u&&room==labDoorRoom&&
        ((f70&0x04000200u)||(tasks&0x20000u)||(controlReturned&&!(f74&7u)&&!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)));
    const bool room102Done=labDoorRoom==0x01020000u&&room==labDoorRoom&&controlReturned&&
        !((labWord(CV_SKIP_VM_TASKS+0x134+4)|labWord(CV_SKIP_VM_TASKS+2*0x134+4))&0x01000000u);
    const bool room401OldDone=labDoorRoom==0x04010000u&&labDoorMode==0&&room==labDoorRoom&&controlReturned&&
        !(labWord(CV_SKIP_VM_TASKS+11*0x134+4)&0x01000000u);
    const bool done=markedSceneDone||introReachedNextTask||room004Done||room005Done||room007Done||room008Done||room009Done||room009V1Done||room00BDone||room102Done||room204Done||room206Done||room10DTransfer||room301Done||room306Done||room402CraneDone||room401OldDone||room401Transfer||room401Control||room401Return||room601Done||room603Handoff||room607Done||room608Done||room602Handoff||room700Handoff||room70BOr710Transfer||room70EDone||room800Done||room801Done||room715Done||room70ADone||room903Done||room904Done||room911Done||room90BDone||room91DDone||room920Done||room915Done||room917Done||room91EDone||((labDoorMode==1)
        ?(room==labDoorRoom&&((tasks&0x1000u)||!(labWord(sys+0x74)&4u)))
        :(labDoorMode==2)
            ?(room==labDoorRoom&&(!(labWord(CV_SKIP_VM_TASKS+3*0x134+4)&0x01000000u)||(labWord(sys+0x78)&0x00400000u)||!(labWord(sys+0x74)&4u)))
            :(labDoorMode==3)
                ?(room==labDoorRoom&&(!(labWord(CV_SKIP_VM_TASKS+4)&0x01000000u)||(labWord(sys+0x70)&0x01000000u)||!(labWord(sys+0x74)&4u)))
                :(room==labDoorRoom&&!scripts&&controlReturned));
    const bool allowTimer=(labDoorRoom==0x030E0000)||
        (labDoorMode==9&&room==0x010D0000u&&labWord(sys+0x1B170)==2u)||
        ((labDoorRoom==0x091F0000u||labDoorRoom==0x091E0001u||labDoorRoom==0x091E0002u)&&labWord(sys+0x1B170)==3u);
    const bool transferAutomaticDialogue=labDoorMode==5&&room==0x010D0000u&&
        (f70&0x01000000u)&&((f74&7u)==4u||(f74&7u)==5u)&&
        (tasks==0x007001C0u||tasks==0x00700040u);
    const bool stopForText=labDoorRoom!=0x030E0000u&&labDoorRoom!=0x03120100u&&labDoorRoom!=0x091F0000u&&!(labDoorRoom==0x00090000u&&!lab009Event2Mode)&&(f70&0x200u)&&!transferAutomaticDialogue;
    const bool abort=room!=labDoorRoom||soundLoad||(!allowTimer&&labWord(sys+0x1B170))||stopForText||GetTickCount64()-labDoorStarted>10000;
    if(!done&&!abort)return 1;
    lab109Segment=0;lab009Event2Mode=false;
    labDoorArmed=false;labDoorMode=0;
    labSelectCooldownUntil=GetTickCount64()+800;
    rsx_d3d12_camera_cut();InterlockedExchange(&labVisualState,2);
    return 0;
}
static bool labSkip109Or10A(){
    const uint32_t room=labWord(CV_SRT_ROOM),sys=labWord(CV_SCENE_SYSTEM);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||(room!=0x01090000u&&room!=0x010A0000u)||
       !(labWord(sys+0x74)&4u)||!(labWord(sys+0x70)&0x01000000u)||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||(tasks&0x1000u)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;

    const uint32_t flags=labWord(sys+0x78),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const unsigned char first[]={0x8D,7,0xF8,0xF9,0,0x1E,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x57,1};
    const unsigned char second[]={0x13,1,1,0,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x24,0,0,1,0x12,1,0x57,1,5,4,8,0,0,0};
    const unsigned char third[]={0x13,1,0,0,0x64,0x80,0x12,1,0xFF,0,0,0,0xF8,0xF9,0,0x0A,0x24,1,1,1,0x65,1,1,0};
    const unsigned char transfer[]={0x33,0,0,0x80,2,0,0,0x19,0x12,1,0xFF,0,0,0};
    const unsigned char* signature=nullptr;
    unsigned length=0,segment=0;
    if(room==0x01090000u){
        if(flags==0x10100000u||flags==0x20100000u){signature=first;length=sizeof first;segment=1;}
        if(flags==0x50100000u){signature=second;length=sizeof second;segment=2;}
        if(flags==0x54700000u){signature=third;length=sizeof third;segment=3;}
    }else if(flags==0x00300000u){
        signature=transfer;length=sizeof transfer;segment=4;
    }
    if(!signature)return false;
    uint32_t endingAddress=0;
    for(unsigned i=0;i<256;++i){
        if(labReadable(pc+i,length)&&!memcmp(vm_base+pc+i,signature,length)){endingAddress=pc+i;break;}
    }
    if(!endingAddress)return false;

    unsigned mode=0;
    if(room==0x01090000u&&segment==1){
        static const unsigned char cut5E[]={0x5E,3,0,0};
        for(unsigned i=0;i<96;++i){
            if(labReadable(pc+i,sizeof cut5E)&&!memcmp(vm_base+pc+i,cut5E,sizeof cut5E)){mode=1;break;}
        }
    }
    labDoorRoom=room;labDoorMode=mode;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab109Segment=room==0x01090000u?segment:0;
    lab109Ending=endingAddress;
    lab109ShortenedWaits=0;
    lab109SecondTicks=lab109FollowingTicks=0;
    lab109FollowingAt=0;
    labSetVisual(1);
    return true;
}
static bool labSkip70BOr710(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const bool is70B=(room&0xFFFF0000u)==0x070B0000u,is710=(room&0xFFFF0000u)==0x07100000u;
    if(labDoorArmed||(!is70B&&!is710)||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char depart70B[]={0xFB,0,0x93,0,0x33,0,0,0,7,0x10,2,0x52,5,5,0x1D,0,0,1,0x12,4,0x64,0x80,0xFF};
    static const unsigned char arrive710[]={0xFB,0,0x69,0x29,1,0,0x69,0x17,1,0,0x69,0x0C,0,0,0,0,0x69,7,0x0C,0x4E,0,0,0x2C,0x24,0x0A,0x2C,1,0,0x0B,4,1,0,0x64,0x80,5,5,0x1D,0,0,1,0x12,4,0xFF};
    static const unsigned char depart710[]={0xFB,0,0x33,0,0,1,7,0x0B,3,0x52,5,5,0x1D,0,0,1,0x12,4,0x64,0x80,0xFF};
    bool matched=false;
    for(unsigned i=0;i<96;++i){
        if(is70B&&labReadable(pc+i,sizeof depart70B)&&!memcmp(vm_base+pc+i,depart70B,sizeof depart70B)){matched=true;break;}
        if(is710&&labReadable(pc+i,sizeof arrive710)&&!memcmp(vm_base+pc+i,arrive710,sizeof arrive710)){matched=true;break;}
        if(is710&&labReadable(pc+i,sizeof depart710)&&!memcmp(vm_base+pc+i,depart710,sizeof depart710)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip800(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+4*0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x08000000u||!(f74&4u)||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0xF9,0,0x87,0x12,1,0x13,1,0,0,0x24,0,0,1,0x0B,3,0,0,0xFF};
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip801(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS,t1=CV_SKIP_VM_TASKS+0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74),player=labWord(CV_SCENE_ACTOR);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x08010000u||!(f74&4u)||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char endingA[]={0xF9,0,0xDC,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,5,4,8,0,0,1,0x12,1,0xFF};
    static const unsigned char endingB[]={0xF9,0,0x64,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x20,1,1,1,5,6,0x1E,0,0,0,5,4,9,0,0,0,5,4,8,0,0,1,0x0A,0x4A,1,0,0x0B,5,0,0,0x0B,8,1,0,0xFF};
    uint32_t pc=0;bool matched=false;
    if((labWord(t0+4)&0x01000000u)&&labWord(t0+8)==player){
        pc=labWord(t0+12);
        for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof endingA)&&!memcmp(vm_base+pc+i,endingA,sizeof endingA)){matched=true;break;}
    }
    if(!matched&&(labWord(t1+4)&0x01000000u)&&labWord(t1+8)==player){
        pc=labWord(t1+12);
        for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof endingB)&&!memcmp(vm_base+pc+i,endingB,sizeof endingB)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip715(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x07150000u||!(f74&4u)||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={
        0xF9,0,0x5A,0x24,0,0,1,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x13,1,0,0,0x12,1,
        0x0A,0x2B,1,0,0x0B,0x0E,0,0,0x0B,0,0,0,0x0B,6,0,0,0x0B,8,1,0,0x0B,4,1,0,0x0B,0x13,1,0,0x0B,0x12,1,0,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip713(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x07130000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x64,0x80,0x12,1,5,5,0x1D,0,0,1,5,4,6,0,0,0,0xFF,0,0,0,0x65,1,0,0,0x67,0x94,0,0};
    bool matched=false;
    for(unsigned i=0;i<160;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip702(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x07020000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0xF8,0xF9,0,0x2D,0x24,0,0,1,0x13,1,0,0,0x57,1,0x12,1,0xFF,0,0,0};
    static const unsigned char ending2[]={0xFB,0,0x9E,0,0x9F,4,0x9E,1,0x69,0x0C,0,0,0,0,0x69,7,0x1D,0xE1,0,0,7,0xD0,0x12,1,0x24,0,0,1,0x13,1,0,0,0x57,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<160;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
        if(labReadable(pc+i,sizeof ending2)&&!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x07020000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip70A(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x070A0000u||!(f74&4u)||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={
        0xF9,0,0x31,0x69,0x17,1,0,0x69,0x29,1,0,0x67,0x8F,1,0,0,0,0x24,0,0,1,0x13,1,0,0,0x12,1,
        5,4,0,0,0,0,0x1D,0,0x28,0,0xF8,0xF9,0,0x28,0xA6,0x35,0,0x14,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip904(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09040000u||!(f74&4u)||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={
        0xF9,0,0x3C,5,5,0x1D,0,0,1,5,0x0A,0x1B,0,0,0,8,8,0x75,0,8,0x14,5,0,0x12,1,0xF8,0xF9,0,0x14,0x14,0,3,3,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<160;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip90A(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x090A0000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        0x64,0x82,0x64,0x96,1,0,0x64,0x80,0x12,1,0xA6,0x23,0,0x19,5,6,0x1F,0,0,0,5,6,0x1E,0,0,0,5,6,0x1B,0,0,1,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip90E(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS,t10=CV_SKIP_VM_TASKS+10*0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74),player=labWord(CV_SCENE_ACTOR);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x090E0000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending1[]={
        0xF9,0,0x34,0x2A,1,0,0,0x13,1,0,0,0xF8,0xF9,0,1,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x34,0x64,0x80,0x12,1,0xFF
    };
    static const unsigned char ending2[]={
        0xF9,0,0x0F,0x14,0,1,0x0A,0xF8,0xF9,0,0x1E,0x12,1,5,5,0x1D,0,0,1,0x65,0,0,0,0x64,0x34,0x64,0x80,0x24,0,0,1,0x13,1,0,0,0x14,0,2,0x10,0xFF
    };
    uint32_t pc=0;bool matched=false;
    if((labWord(t10+4)&0x01000000u)&&labWord(t10+8)==player){
        pc=labWord(t10+12);
        if(labReadable(pc,160+sizeof ending1))
            for(unsigned i=0;i<160;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    }
    if(!matched&&(labWord(t0+4)&0x01000000u)){
        pc=labWord(t0+12);
        if(labReadable(pc,160+sizeof ending2))
            for(unsigned i=0;i<160;++i)if(!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip910(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09100000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending[]={0xFC,8,4,0x0A,0x12,0,0,1,0xFE,0xFD,0x14,0,1,0x1D,0xFF};
    static const unsigned char ending2[]={0xF9,0,0x14,0x86,7,0,0,0,0x80,0x80,0,0,0,0,0,0,0,2,6,1,0x12,4,7,0,0x32,0,0};
    static const unsigned char ending3[]={0xFC,8,4,0x0A,0x12,0,0,1,0xFE,0xFD,0x14,0,9,0x1D,0xFF};
    static const unsigned slots[]={0,2,5};
    uint32_t matchedPC=0;bool matched=false;
    for(unsigned s=0;s<3&&!matched;++s){
        const uint32_t thread=CV_SKIP_VM_TASKS+slots[s]*0x134;
        if(!(labWord(thread+4)&0x01000000u))continue;
        const uint32_t pc=labWord(thread+12);
        if(!labReadable(pc,192+sizeof ending2))continue;
        for(unsigned i=0;i<192;++i){
            if(!memcmp(vm_base+pc+i,ending,sizeof ending)||
               !memcmp(vm_base+pc+i,ending2,sizeof ending2)||
               !memcmp(vm_base+pc+i,ending3,sizeof ending3)){
                matched=true;matchedPC=pc;break;
            }
        }
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip911(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09110000u||!(f74&4u)||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        0x64,0x8E,0x69,0x29,1,0,0x64,0x80,5,0x0E,0,0,0,1,0x12,1,1,0x0C,4,1,1,0xBC,0,1,0x14,0,0x0B,0x14,3,0,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip912(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS,t10=CV_SKIP_VM_TASKS+10*0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09120000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending1[]={
        0xF9,0,0x2D,0x1F,0,0x19,0,0xF8,0xF9,0,0x1E,0xFC,8,4,0x0A,0x12,0,0,1,0xFE,0xFD,0x1F,1,0,1,0x24,0,0,1,0x13,1,0,0,0x12,1,0xFF
    };
    static const unsigned char ending2[]={
        0x12,1,0x16,0x0A,0xA6,0x1E,0x96,0,0x43,0,1,0,0x0B,3,1,0,0x13,1,0,0,0x9A,2,0,0,5,1,1,0xA9,0,0,5,4,9,0,0,1,0xFF
    };
    uint32_t pc=0;bool matched=false;
    if(labWord(t10+4)&0x01000000u){
        pc=labWord(t10+12);
        if(labReadable(pc,128+sizeof ending1))
            for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    }
    if(!matched&&(labWord(t0+4)&0x01000000u)){
        pc=labWord(t0+12);
        if(labReadable(pc,256+sizeof ending2))
            for(unsigned i=0;i<256;++i)if(!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip90B(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS,t1=CV_SKIP_VM_TASKS+0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74),player=labWord(CV_SCENE_ACTOR);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x090B0000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending1[]={
        0xF9,0,0x3C,0x18,1,0x36,0,0,0,0,0x14,0x12,1,0x64,0x34,0xAF,0x0A,0x0B,1,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0xFF
    };
    static const unsigned char ending3[]={
        0xFD,0x12,1,0x13,1,0,0,0x64,0x80,5,5,0x1D,0,0,1,0xFF
    };
    uint32_t pc=0;bool matched=false;
    if((labWord(t0+4)&0x01000000u)&&labWord(t0+8)==player){
        pc=labWord(t0+12);
        if(labReadable(pc,160+sizeof ending1))
            for(unsigned i=0;i<160;++i)
                if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    }
    if(!matched&&(labWord(t1+4)&0x01000000u)&&labWord(t1+8)==player){
        pc=labWord(t1+12);
        if(labReadable(pc,160+sizeof ending3))
            for(unsigned i=0;i<160;++i)
                if(!memcmp(vm_base+pc+i,ending3,sizeof ending3)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip91D(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x091D0000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending1[]={
        0xF9,0,0x0F,0x25,5,0x8C,0,0,2,0,0,3,0,0x69,0x17,1,0,0x64,0x80,0x65,3,3,0,0x69,0x0D,0,1,0,0,0x69,0x0B,0x0F,0x2D,0x2D,0,0x12,1,0x57,1,0xFF
    };
    static const unsigned char ending2[]={
        0xF9,0,0x11,0xF8,0xF9,0,0x0F,0x64,0x80,0x12,1,0xFF,0,0,0,0x9E,0,0x65,3,3,0,0x69,0x0C,0,0,0,0,0x69,7,0x13,0x88,4,0xF6,0x27,0x10
    };
    if(!labReadable(pc,288+sizeof ending1))return false;
    bool matched=false;
    for(unsigned i=0;i<288;++i){
        if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)||!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip920(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS,t1=CV_SKIP_VM_TASKS+0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74),player=labWord(CV_SCENE_ACTOR);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09200000u||!(f74&4u)||(f70&0x200u)||!((f70&4u)||(f70&0x01000000u))||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending1[]={6,0,0xF8,0xF9,0,2,0xFB,0,0x64,0x80,0x12,1,0xFF};
    static const unsigned char ending2[]={0xF8,0xF9,0,0x0A,0x36,0xFF,0,0,0,0x1E,0xF8,0xF9,0,0x1E,5,4,1,0,0,0,0x13,1,0,0,0x6A,0,0x24,0,0,1,0x16,0x1E,0xFF};
    uint32_t pc=0;bool matched=false;
    if((labWord(t1+4)&0x01000000u)&&labWord(t1+8)==player){
        pc=labWord(t1+12);
        if(labReadable(pc,64+sizeof ending1))
            for(unsigned i=0;i<64;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    }
    if(!matched&&(labWord(t0+4)&0x01000000u)){
        pc=labWord(t0+12);
        if(labReadable(pc,96+sizeof ending2))
            for(unsigned i=0;i<96;++i)if(!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip915(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09150000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={
        8,8,0x5C,0,5,0x0A,0x1B,0,0,0,0xF8,0xF9,0,0x1E,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x24,0,0,1,0x2A,1,0,0
    };
    if(!labReadable(pc,128+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip918(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09180000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending1[]={
        0x24,0,0,1,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x12,4,5,6,0x1B,0,0,1,0xFF
    };
    static const unsigned char ending2[]={
        0xF9,0,0x82,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x12,4,5,6,0x1B,0,0,1,0xFF
    };
    if(!labReadable(pc,128+sizeof ending1))return false;
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)||!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip917(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t1=CV_SKIP_VM_TASKS+0x134,t2=CV_SKIP_VM_TASKS+2*0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74),player=labWord(CV_SCENE_ACTOR);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09170000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending1[]={0xF9,0,0x28,0x69,0x29,1,0,0x64,0x80,0x12,1,0xFF};
    static const unsigned char ending2[]={0xF9,0,0x64,0x69,0x29,1,0,0x64,0x80,0x12,1,0xFF};
    uint32_t pc=0;bool matched=false;
    if((labWord(t2+4)&0x01000000u)&&labWord(t2+8)==player){
        pc=labWord(t2+12);
        if(labReadable(pc,128+sizeof ending1))
            for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    }
    if(!matched&&(labWord(t1+4)&0x01000000u)&&labWord(t1+8)==player){
        pc=labWord(t1+12);
        if(labReadable(pc,128+sizeof ending2))
            for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip916(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09160000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(t0+4)&0x01000000u))return false;
    static const unsigned char ending1[]={
        0xF9,1,0,0x24,0,0,1,0x20,0,1,1,0x43,0,1,0,0x43,2,0,0,0x14,0,1,5,0x14,0,2,8,0x12,1,
        5,6,0x1F,0,0,0,5,6,0x1E,0,0,0,5,6,0x19,0,0,0,5,5,0x1D,0,0,1,0xFF
    };
    const uint32_t pc=labWord(t0+12);
    if(!labReadable(pc,128+sizeof ending1))return false;
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip712(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x07120000u||!(f74&4u)||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x64,0x82,0x64,0x96,1,0,0x64,0x34,0x64,0x80,0xA6,0x23,0,0x19,5,4,0x0E,0,0,0,0x35,0,4,0,0x12,1,0xFF,0,0,0};
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip70E(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x070E0000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x13,0,5,0,0xF8,0xF9,0,1,0x29,0,0xF8,0xF9,0,0x1D,0x29,1,0xF8,0xF9,0,0x78,0x13,1,0,0,0x12,1,0xFF,0,0,0};
    bool matched=false;
    for(unsigned i=0;i<64;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x070E0000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip705(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x07050000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char seg1[]={0xF9,0,0x2D,5,4,6,0,0,0,0xFF,0,0,0,0x65,2,6,0,0x69,0x1B,0,0,0,0x5A,0,0};
    static const unsigned char seg2[]={0x65,2,6,0,0x69,0x0D,0,0,0,0,0x69,0x0B,0,0,0,0,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x24,0,0,1,5,5,0x1D,0,0,1,0x12,4,0xFF,0,0,0};
    if(!labReadable(pc,192+sizeof seg2))return false;
    unsigned segment=0;
    for(unsigned i=0;i<192;++i){
        if(!memcmp(vm_base+pc+i,seg1,sizeof seg1)){segment=1;break;}
        if(!memcmp(vm_base+pc+i,seg2,sizeof seg2)){segment=2;break;}
    }
    if(!segment)return false;
    labDoorRoom=0x07050000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkipChapter7(){
    const uint32_t room=labWord(CV_SRT_ROOM),sys=labWord(CV_SCENE_SYSTEM);
    const bool room700=room==0x07000000u;
    const bool room706=room==0x07060200u;
    if(labDoorArmed||(!room700&&!room706&&room!=0x07080300u))return false;
    if((labWord(sys+0x74)&7u)!=4u||
       (labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;

    static const unsigned char ending700[]={
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x12,1,0xFF,0,0,0,
        0x9E,0,0x65,1,0,0
    };
    static const unsigned char ending706[]={
        0xF9,0,0x9C,0x69,0x29,1,0,0x69,0x17,1,0,
        0x64,0x80,0x12,1,0xFF,0,0,0,0x12,0,0x13,0,4,0,0x24,3,3,1
    };
    static const unsigned char ending708[]={
        0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x80,0x12,1,0x6A,1,
        5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0xFF,0,0,0
    };
    const auto* ending=room700?ending700:(room706?ending706:ending708);
    const unsigned size=room700?sizeof ending700:(room706?sizeof ending706:sizeof ending708);
    const uint32_t player=labWord(CV_SCENE_ACTOR);
    if(!player)return false;
    for(unsigned slot=0;slot<16;++slot){
        const uint32_t task=CV_SKIP_VM_TASKS+slot*0x134,pc=labWord(task+12);
        // The rm_706 camera task hands its owner over to the player mid-scene.
        if(!(labWord(task+4)&0x01000000u)||(room706?slot!=3:labWord(task+8)!=player))continue;
        for(unsigned offset=0;offset<128;++offset){
            if(!labReadable(pc+offset,size)||memcmp(vm_base+pc+offset,ending,size))continue;
            labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
            labSetVisual(1);
            return true;
        }
    }
    return false;
}
static bool labSkip606(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    constexpr uint32_t room=0x06060200u;
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=room||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        0x05,0x06,0x1A,0,0,0,0x05,0x05,0x1D,0,0,1,
        0x13,1,0,0,0x12,1,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<96;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip602(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    constexpr uint32_t room=0x06020000u;
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=room||
       (labWord(sys+0x74)&7u)!=4u||
       (labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    static const unsigned char sequence[]={
        0x43,2,0,0,0x43,3,0,0,0xF8,0xF9,0,0x14,
        8,8,0x58,0,5,0x0A,0x1B,0,0,0,5,0x0A,0x11,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,sizeof sequence)&&!memcmp(vm_base+pc+i,sequence,sizeof sequence)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip604(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u)),room=labWord(CV_SRT_ROOM);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x06040000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;

    static const unsigned char ending[]={
        0x69,0x2F,0x69,0x29,1,0,0x64,0x80,0xF8,0xF9,0,2,
        0x13,1,0,0,0x12,1,0x6A,1,0x9E,1,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<160;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip605Variant3(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u)),room=labWord(CV_SRT_ROOM);
    const uint32_t owner=labWord((CV_SKIP_VM_TASKS+8u));
    if(labDoorArmed||(room&0xFFFF0000u)!=0x06050000u||
       !(labWord(sys+0x74)&4u)||(labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;

    const bool first=owner&&owner!=labWord(CV_SCENE_ACTOR);
    const bool second=owner==labWord(CV_SCENE_ACTOR);
    if(!first&&!second)return false;
    static const unsigned char firstEnding[]={
        0x13,1,0,0,0x65,0,0,0,0x64,0x83,1,0,0x64,0x80,0x24,0,0,1,
        0x12,1,0x14,0,9,0x0A,0xFF,0,0,0
    };
    static const unsigned char secondEnding[]={
        0x14,0,9,0x0A,0xF8,0xF9,0,3,0x12,1,0xFF,0,0,0,
        0xFC,8,4,4,0x1F,0,0,0,0xFE,0xFD,5,4,5,0,0,0
    };
    const auto* signature=first?firstEnding:secondEnding;
    const unsigned length=first?sizeof firstEnding:sizeof secondEnding;
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,length)&&!memcmp(vm_base+pc+i,signature,length)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;

    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip607(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x06070000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    static const unsigned char ending[]={
        0x12,1,0x65,0,0,0,0x64,0x34,0x64,0x80,0x24,0,0,1,
        1,0x0C,4,3,0,0xC3,0,1,0x20,0,1,1,3,0,1,0x0C,4,3,0,0xC4,0,1
    };
    static const unsigned char laterEnding[]={
        0x65,0,0,0,0x64,0x34,0x64,0x80,0x24,0,0,1,
        0x20,0,1,1,0x20,1,1,1,0x20,2,1,1,0x13,1,0,0,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<384;++i){
        if((labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending))||
           (labReadable(pc+i,sizeof laterEnding)&&!memcmp(vm_base+pc+i,laterEnding,sizeof laterEnding))){
            matched=true;break;
        }
    }
    if(!matched)return false;
    labDoorRoom=0x06070000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip605(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u)),room=labWord(CV_SRT_ROOM);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x06050000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        5,6,0x1A,0,0,0,5,5,0x1D,0,0,1,0x2A,1,0,0,0x12,1,
        0xF8,0xF9,0,1,0x44,3,3,3,2,0,5,6,0x1B,0,0,1,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip608(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x06080000u||
       (f74&7u)!=4u||!(f70&4u)||(f70&0x200u)||(tasks&0x200u)||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        1,0x18,4,4,4,0,0,0,5,4,4,0,0,1,5,7,1,0x1D,0,0,0x24,3,0,0,3,0,
        0x12,1,5,6,0x1F,0,0,0,5,6,0x1E,0,0,0,5,6,0x19,0,0,0,5,5,0x1D,0,0,1,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x06080000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip903(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u)),room=labWord(CV_SRT_ROOM);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x09030000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        0x24,0,0,1,0x69,0x0C,0,0,0,0,0x64,7,8,0x0C,0,0,0x1B,0xBC,
        0x12,1,5,5,0x1D,0,0,1,0x64,0x34,0x64,0x80,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<160;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip603(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u)),room=labWord(CV_SRT_ROOM);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x06030000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;

    static const unsigned char ending[]={
        0x64,0x83,1,0,0xF8,0xF9,0,0x0C,0x12,1,0x13,1,0,0,
        0xF8,0xF9,0,1,0x64,0x8E,0x64,0x80,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<96;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=10;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip501(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x05010000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=CV_SKIP_ENEMY_BASE)return false;
    static const unsigned char ending[]={
        0x13,1,0,0,0x12,1,0xBC,5,5,3,0,0xB9,0,0,
        0x24,1,0,0,0x24,1,2,1,0x24,0,0,1,0x43,8,1,0,0x0A,8,1,0
    };
    bool matched=false;
    for(unsigned i=0;i<384;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x05010000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip404(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x04040200u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    static const unsigned char ending[]={
        0x12,1,0x13,1,0,0,5,6,0x1E,0,0,0,5,6,0x1F,0,0,0,0x24,0,0,1,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x04040200u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip401Additional(){
    const uint32_t room=labWord(CV_SRT_ROOM),sys=labWord(CV_SCENE_SYSTEM);
    if(labDoorArmed||(room!=0x04010101u&&room!=0x04010501u&&room!=0x04010401u)||
       !(labWord(sys+0x74)&4u)||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;

    static const unsigned char firstEnding[]={
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0xFF,0,0,0,0x24,0,0,0,
        0x86,7,0,0,0,0x80,0x80,0,0,2,6,0,0,0,2,0x4A
    };
    static const unsigned char transferEnding[]={
        0x33,0,0,0x60,5,0,0,0x33,2,0x0A,0x33,0,0,0,5,0,0,0x33,0x57,1,5,6,0x1F,0,0,0,0x12,4,0xFF
    };
    static const unsigned char arrivalEnding[]={
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,5,6,0x1F,0,0,0,5,4,4,0,0,1,0x12,4,0xFF
    };
    static const unsigned char returnEnding[]={
        0x69,0x29,1,0,0x69,0x17,1,0,5,4,4,0,0,1,0x64,0x80,0x12,1,0xFF,0,0,0,
        5,8,0,0x82,0,0,5,8,0,0x80,0,1
    };
    const bool returnScene=room==0x04010401u,arrival=room==0x04010501u;
    bool matched=false,transfer=false;
    unsigned task=arrival?0u:1u;
    uint32_t pc=0;
    for(unsigned candidate=0;candidate<(returnScene?2u:1u)&&!matched;++candidate){
        if(returnScene)task=candidate?7u:0u;
        const uint32_t thread=CV_SKIP_VM_TASKS+task*0x134;
        if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))continue;
        pc=labWord(thread+12);
        for(unsigned i=0;i<160;++i){
            if(returnScene&&labReadable(pc+i,sizeof returnEnding)&&!memcmp(vm_base+pc+i,returnEnding,sizeof returnEnding)){matched=true;break;}
            if(arrival&&labReadable(pc+i,sizeof arrivalEnding)&&!memcmp(vm_base+pc+i,arrivalEnding,sizeof arrivalEnding)){matched=true;break;}
            if(room==0x04010101u&&labReadable(pc+i,sizeof transferEnding)&&!memcmp(vm_base+pc+i,transferEnding,sizeof transferEnding)){matched=true;transfer=true;break;}
            if(room==0x04010101u&&labReadable(pc+i,sizeof firstEnding)&&!memcmp(vm_base+pc+i,firstEnding,sizeof firstEnding)){matched=true;break;}
        }
    }
    if(!matched)return false;
    if(returnScene)lab401ReturnTask=task;
    labDoorRoom=room;labDoorMode=returnScene?8u:(transfer?6u:7u);labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip206(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x02060000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;

    static const unsigned char ending[]={
        0xF8,0xF9,0,0x25,0x12,1,0x13,1,0,0,0xF8,0xF9,0,0x0F,
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x16,0x0A,
        0xF8,0xF9,0,0x1E,0x15,5,0x0A,0,0xFF,0,0,0
    };
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;
    labDoorRoom=0x02060000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip10B(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),state=labWord(sys+0x74);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x010B0000u||
       (state&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;

    // The same script rotates the object (bit 0x40) and runs the cutscene.
    // Advance both to the shared native ending.
    static const unsigned char ending[]={
        0xF8,0xF9,0,0x1E,0x13,1,0,0,0x24,0,0,1,
        0x69,0x0D,0,0,0,0,0x69,0x0B,0,0x28,0,0,5,4,2,0,0,0,0x43,0,1,0
    };
    const uint32_t pc=labWord((CV_SKIP_VM_TASKS+12u));
    bool matched=false;
    for(unsigned i=0;i<192;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;
    labDoorRoom=0x010B0000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip00F(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x000F0000u||
       !(labWord(sys+0x74)&4u)||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    const bool isPlayer=labWord((CV_SKIP_VM_TASKS+8u))==labWord(CV_SCENE_ACTOR);

    // The first two scripts share an ending. The object setup immediately
    // after FF identifies each captured block independently.
    static const unsigned char first[]={
        0x57,1,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x64,0x80,0x12,1,
        0xFF,0,0,0,0x65,2,5,0,0x69,0x0D,0,1,0,0,0x69,0x0B,0,0xB4
    };
    static const unsigned char second[]={
        0x57,1,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x64,0x80,0x12,1,
        0xFF,0,0,0,0x65,2,5,0,0x69,0x0D,0,1,0,0,0x69,0x0B,0,0
    };
    static const unsigned char third[]={
        0x64,0x80,0x57,1,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,
        5,6,0x1F,0,0,0,5,6,0x1E,0,0,0,5,5,0x1D,0,0,1,5,4,1,0,0,0,0xFF
    };
    static const unsigned char fifth[]={
        0x64,0x80,0x57,1,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,
        0x12,1,5,5,0x1D,0,0,1,0xFF
    };
    const uint32_t pc=labWord((CV_SKIP_VM_TASKS+12u));
    unsigned segment=0;
    for(unsigned i=0;i<128;++i){
        if(isPlayer&&labReadable(pc+i,sizeof first)&&!memcmp(vm_base+pc+i,first,sizeof first)){segment=1;break;}
        if(isPlayer&&labReadable(pc+i,sizeof second)&&!memcmp(vm_base+pc+i,second,sizeof second)){segment=2;break;}
        if(isPlayer&&labReadable(pc+i,sizeof third)&&!memcmp(vm_base+pc+i,third,sizeof third)){segment=3;break;}
        if(isPlayer&&labReadable(pc+i,sizeof fifth)&&!memcmp(vm_base+pc+i,fifth,sizeof fifth)){segment=5;break;}
        static const unsigned char fourth[]={0x12,1,0x24,0,0,1,0x65,0,0,0,0x69,0x29,0,0,0x69,0x17,0,0,0x69,0x0D,0,1,0,0,0x69,0x0B,0,0x5A,0,0,0x69,0x0C,0,0,0,0,0x69,7,0x11,0x30,0,0,0x0F,0xA0};
        if(labReadable(pc+i,sizeof fourth)&&!memcmp(vm_base+pc+i,fourth,sizeof fourth)){segment=4;break;}
    }
    if(!segment)return false;
    labDoorRoom=0x000F0000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip00B(){
    const uint32_t room=labWord(CV_SRT_ROOM),sys=labWord(CV_SCENE_SYSTEM);
    if(labDoorArmed||(room!=0x000B0000u&&room!=0x000B0100u)||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;

    static const unsigned char transfer[]={0x33,0,0,6,0,0x0C,0,5,0x64,0x80,0x12,1,0xFF,0,0,0};
    static const unsigned char release[]={0x69,7,0x0D,0x48,0,0,6,0xA4,0x69,0x2F,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x12,1,0xFF,0,0,0};
    static const unsigned char laterRelease[]={
        0x24,0,0,1,0x20,4,1,1,0x20,1,1,1,5,6,0x1E,0,0,0,
        5,5,0x1D,0,0,1,0x13,1,0,0,0x12,1,0xFF,0,0,0
    };
    const bool variant1=room==0x000B0100u;
    const bool isPlayer=labWord((CV_SKIP_VM_TASKS+8u))==labWord(CV_SCENE_ACTOR);
    const uint32_t pc=labWord((CV_SKIP_VM_TASKS+12u));
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(!variant1&&isPlayer&&labReadable(pc+i,sizeof transfer)&&!memcmp(vm_base+pc+i,transfer,sizeof transfer)){matched=true;break;}
        if(variant1&&isPlayer&&labReadable(pc+i,sizeof release)&&!memcmp(vm_base+pc+i,release,sizeof release)){matched=true;break;}
        if(variant1&&labReadable(pc+i,sizeof laterRelease)&&!memcmp(vm_base+pc+i,laterRelease,sizeof laterRelease)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip008v0(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x00080000u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    const uint32_t thread=CV_SKIP_VM_TASKS+2*0x134,pc=labWord(thread+12);
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={
        0x13,1,0,0,0x24,0,0,1,5,5,0x1D,0,0,1,0x24,0,0,1,
        0x20,0,1,1,0x20,1,1,1,0x20,2,1,1
    };
    bool matched=false;
    for(unsigned i=0;i<64;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){
            matched=true;
            break;
        }
    }
    if(!matched)return false;
    labDoorRoom=0x00080000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip000Intro(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x00000100u||
       (labWord(sys+0x74)&7u)!=4u||!(labWord(sys+0x70)&4u)||
       labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    const uint32_t thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12),flags=labWord(sys+0x78);
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char prelude[]={0xF9,0,0x2D,0x64,0x80,5,4,8,0,0,0,0xFF,0,0,0,0x9A,1,0,0};
    static const unsigned char scene[]={0xFD,0x13,0,0x10,0,0xF8,0xF9,0,1,0x29,0,0xFC,8,0x38,1,0,0,0,0x86,0xFE,0xFD};
    const bool preludeMatch=flags==0x01000000u&&labReadable(pc,sizeof prelude)&&!memcmp(vm_base+pc,prelude,sizeof prelude);
    const bool sceneMatch=flags==0x11200000u&&labReadable(pc,sizeof scene)&&!memcmp(vm_base+pc,scene,sizeof scene);
    if(!preludeMatch&&!sceneMatch)return false;
    // Stop at the engine's handoff to the next task, before it shows text.
    labDoorRoom=0x00000100u;labDoorMode=4;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip204Or205(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    const uint32_t room=labWord(CV_SRT_ROOM);
    const bool room204=room==0x02040000u;
    if(labDoorArmed||(!room204&&room!=0x02050000u)||
       !(labWord(sys+0x74)&4u)||(labWord(sys+0x70)&0x204u)!=4u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending[]={
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x24,0,0,1,
        0xF8,0xF9,0,1,0x12,1,0xFF,0,0,0,0x13,0,0x18,0
    };
    static const unsigned char other205[]={
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x12,4,0x24,0,0,1,
        0xFF,0,0,0,0x13,0,0x18,0,0xFC,8,4,5,0x1C,0,0,0,0xFE,0xFD
    };
    static const unsigned char ending204[]={
        0x69,0x29,1,0,0x31,0x4E,0x2A,1,0,0,0xF8,0xF9,0,1,0x12,1,
        0x24,0,0,1,0x64,0x80,0xFF,0,0,0
    };
    static const unsigned char ending204Obj[]={
        0x2A,1,0,0,0xF8,0xF9,0,1,0x24,0,0,1,5,5,0x1C,0,0,0,
        0xF8,0xF9,0,2,5,5,0x1C,0,0,1,5,1,0,0xB3,0,0,0x12,1,0xFF
    };
    bool matched=false;uint32_t pc=0;
    for(unsigned task=room204?1u:0u;task<=1&&!matched;++task){
        const uint32_t thread=CV_SKIP_VM_TASKS+task*0x134;
        if(!(labWord(thread+4)&0x01000000u))continue;
        const bool isPlayer=labWord(thread+8)==labWord(CV_SCENE_ACTOR);
        if(!isPlayer&&!room204)continue;
        pc=labWord(thread+12);
        const auto* signature=room204?(isPlayer?ending204:ending204Obj):(task==0?other205:ending);
        const unsigned length=room204?(isPlayer?sizeof ending204:sizeof ending204Obj):(task==0?sizeof other205:sizeof ending);
        if(!labReadable(pc,256+length))continue;
        for(unsigned i=0;i<256;++i){
            if(!memcmp(vm_base+pc+i,signature,length)){matched=true;break;}
        }
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip104(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x01040000u||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x69,0x29,1,0,0x64,0x80,0x12,1,0x25,3,0x80,0x0E,2,6,0,0,3,0,0x25,6,0x80,0x0E,5,8,0,0,3,0};
    bool matched=false;
    for(unsigned i=0;i<256;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip304(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x03040000||!(f74&4u)||!(f70&0x01000000u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0x69,0x0C,0,1,0,0,0x69,7,0x0F,0xAF,0x0C,0x76,7,0xD0,0x86,7,0,0,0,0x80,0x80,0,0,0,0,0,0,0,2,1,0x13,1,0,0,0x57,1,0x24,0,0,1,0x12,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x03040000;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip30F(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x030F0000||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={5,6,0x1F,0,0,0,0x64,0x80,0x12,1,5,4,4,0,0,0,1,0x4C,4,2,0,0x53,0,0};
    bool matched=false;
    for(unsigned i=0;i<64;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x030F0000;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip311(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+2*0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x03110200||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x64,0x80,0x12,1,0x25,0x11,0xB4,0,0,0x0D,0,0,3,0,0x0B,0x0F,1,0,0x0B,9,1,0,0x0A,0x19,1,0,0x0C,5,1,0};
    bool matched=false;
    for(unsigned i=0;i<64;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x03110200;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip310(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x03100100||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x64,0x80,5,6,0x1E,0,0,0,0x12,1,0x0B,4,1,0,0x0A,0x0F,1,0,0x0C,0,1,0,0x0B,9,0,0,1,0x18,4,2,0,0xD5,0,0};
    bool matched=false;
    for(unsigned i=0;i<64;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x03100100;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip30C(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x030C0100||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending1[]={0x67,0x80,0x24,1,3,0,0x12,1,5,6,0x1F,0,0,0,0xBD,0,5,6,0x1B,0,0,1,0xFF};
    static const unsigned char ending2[]={0x0A,0x23,1,0,0x0B,0x0B,1,0,0x0C,0,1,0,0x25,6,0x80,0x0E,0,2,0,0,3,0,0x15,0x11,0x3C,0,0x13,1,0,0,0x65,0,0,0,0x64,0x34,0x64,0x80,0x12,1};
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(labReadable(pc+i,sizeof ending1)&&!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
        if(labReadable(pc+i,sizeof ending2)&&!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x030C0100;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip300(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x03000100||!(f74&4u)||!(f70&4u)||(f70&0x01000000u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={5,8,0,0x51,0,0,5,8,0,0x53,0,0,5,6,0x1B,0,0,1,0x9E,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x03000100;labDoorMode=3;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip308(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x03080000u||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    static const unsigned char ending[]={0x69,0x17,1,0,0x69,0x29,1,0,0x12,1,1,0x30,4,1,0,0xD5,0,0};
    bool matched=false;uint32_t pc=0;
    for(unsigned t=0;t<2&&!matched;++t){
        const uint32_t thread=CV_SKIP_VM_TASKS+t*0x134;
        if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))continue;
        pc=labWord(thread+12);
        for(unsigned i=0;i<64;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip30A(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+3*0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x030A0000||!(f74&4u)||!(f70&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={5,6,0x1A,0,0,0,5,5,0x1D,0,0,0,0x12,4,0xFF};
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x030A0000;labDoorMode=2;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip312(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+4*0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x03120100||!(f74&4u)||!(f70&0x01000000u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0x24,0,0,1,0x33,0,0,0,3,0x10,2,0x2F,5,6,0x1B,0,0,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x03120100;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip402(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+2*0x134,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x04020000||!(f74&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    // Claw/crane minigame (ENEMY 0 id=00380000): while positioning horizontally Y stays at -15.0f (0xC1700000);
    // once Action is pressed to grab the crate, Y moves vertically -> safe to skip to control return.
    if((f70&0x01000205u)==5u&&(f74&0x00003044u)==0x00003044u&&
       labWord(CV_SKIP_ENEMY_BASE+0x04u)==0x00380000u&&labWord(CV_SKIP_ENEMY_BASE+0x0Cu)==0x01000000u&&
       labWord(CV_SKIP_ENEMY_BASE+0x14u)!=0xC1700000u){
        labDoorRoom=0x04020000u;labDoorMode=12;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
        labSetVisual(1);
        return true;
    }
    if((f70&0x01010010u)!=0x01010010u)return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0xFF,0,0,0,0xFF,0,0,0,0x24,1,1,1,0x65,1,1,0};
    bool matched=false;
    for(unsigned i=0;i<64;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x04020000;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip403(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x04030100u||
       (labWord(sys+0x74)&7u)!=4u||(labWord(sys+0x70)&0x01000200u)!=0x01000000u||
       labWord(sys+0x1B130)||labWord(sys+0x1B170)||
       !(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;

    static const unsigned char ending[]={
        0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,5,4,0x0F,0,0,1,0x12,1,
        0xF8,0xF9,0,0x0A,0x86,7,0,0,0,0x80,0x80,0,0,1,0,0,0,0,2,0,0xFF
    };
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x04030100u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip10D(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t timer=labWord(sys+0x1B170);
    const bool timed=room==0x010D0000u&&timer==2u;
    if(labDoorArmed||(room!=0x010D0000&&room!=0x010D0100)||!(f74&4u)||!((f70&4u)||(f70&0x01000000u))||
       labWord(sys+0x1B130)||(timer&&!timed))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    bool matched=false,transfer=false;
    if(timed&&!(f70&0x200u)){
        static const unsigned char timedEnding[]={
            0x39,1,1,0,0x39,0,3,0,0x13,1,0,0,0x0A,7,1,0,0x0B,2,1,0,0x12,1,
            0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x80,1,0x0E,4,1,1,3,0,0,
            5,6,0x16,0,0,0,3,0,0xFF
        };
        for(unsigned i=0;i<512;++i)if(labReadable(pc+i,sizeof timedEnding)&&!memcmp(vm_base+pc+i,timedEnding,sizeof timedEnding)){matched=true;break;}
    }else if(room==0x010D0000){
        if(!(f70&0x200u)){
            static const unsigned char ending[]={0x39,1,1,0,0x39,0,3,0,0x13,1,0,0,0x0A,7,1,0,0x0B,2,1,0,0x12,1,0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x80,1,0x0E,4,1,1,3,0,0,5,6,0x16,0,0,0,3,0,0xFF};
            for(unsigned i=0;i<512;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
        }
        if(!matched){
            static const unsigned char nextRoom[]={0x33,0,0,0x41,1,0x0E,0,0x10,0xFF,0,0,0,0x65,1,0,0,0x19,0,1,0xE5};
            for(unsigned i=0;i<512;++i){
                if(labReadable(pc+i,sizeof nextRoom)&&!memcmp(vm_base+pc+i,nextRoom,sizeof nextRoom)){
                    matched=transfer=true;
                    lab10DTransferPC=pc+i;
                    lab10DSavedTicks=0;
                    break;
                }
            }
        }
    }
    if(!matched&&!(f70&0x200u)){
        static const unsigned char ending1[]={0x0A,0x1E,1,0,0x0A,0x1F,1,0,0x0A,0x15,1,0,0x0B,3,1,0,0x12,1,0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x80,0xFF};
        static const unsigned char ending2[]={0x39,1,1,0,0x39,0,3,0,0x0A,7,1,0,0x0B,2,1,0,0x12,1,0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x80,0xFF};
        for(unsigned i=0;i<512;++i)if((labReadable(pc+i,sizeof ending1)&&!memcmp(vm_base+pc+i,ending1,sizeof ending1))||(labReadable(pc+i,sizeof ending2)&&!memcmp(vm_base+pc+i,ending2,sizeof ending2))){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=timed?9u:(transfer?5u:0u);labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip105(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||room!=0x01050000||!(f74&4u)||labWord(sys+0x1B130)||labWord(sys+0x1B170)||(tasks&0x1000u))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    // Part 1: before 5E 02 00 00 (mid-sequence)
    if(!(f70&0x01000000u)&&(f70&4u)){
        static const unsigned char p1[]={0x5E,2,0,0,0xF8,0xF9,0,1,0x64,0x82,0x64,0x96,1,0};
        for(unsigned i=0;i<256;++i)if(labReadable(pc+i,sizeof p1)&&!memcmp(vm_base+pc+i,p1,sizeof p1)){
            labDoorRoom=0x01050000;labDoorMode=1;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
            labSetVisual(1);
            return true;
        }
    }
    // Part 2: after mid-sequence (object + lights + camera return)
    if(f70&0x01000000u){
        static const unsigned char p2[]={0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x80,0x13,1,0,0,0x39,0,0,0,0x12,1,5,8,0,0x3B,0,0,5,2,0,0x1F,0,0,0xFF};
        for(unsigned i=0;i<256;++i)if(labReadable(pc+i,sizeof p2)&&!memcmp(vm_base+pc+i,p2,sizeof p2)){
            labDoorRoom=0x01050000;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
            labSetVisual(1);
            return true;
        }
    }
    return false;
}
static bool labSkip009Event2(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x00090000||!(f74&4u)||!(f70&0x01000000u)||(f70&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0xF9,0,0x1E,0x8D,6,0xF8,0xF9,0,0x1E,5,4,0x0E,0,0,0,0xFF,0,0,0};
    if(!labReadable(pc,256+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<256;++i)if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    // Redirect real task 1 (machine sparks loop) to its native cleanup block
    // (stops sparks 43 35/36/37, stops sound, sets flag 05 04 15, then FF).
    const uint32_t t1=CV_SKIP_VM_TASKS+0x134;
    if(labWord(t1+4)&0x01000000u){
        const uint32_t pc1=labWord(t1+12);
        static const unsigned char clean1[]={0x18,0,0x86,7,1,0,0,0x80,0x80,0,0,0,0,0,0,0,2,0x0E,0x43,0x35,0,0,0x43,0x36,0,0,0x43,0x37,0,0,5,4,0x15,0,0,1,0xFF};
        if(labReadable(pc1,512+sizeof clean1))
            for(unsigned i=0;i<512;++i)if(!memcmp(vm_base+pc1+i,clean1,sizeof clean1)){
                const uint32_t dst=__builtin_bswap32(pc1+i);
                memcpy(vm_base+t1+12,&dst,4);vm_base[t1+5]=0;break;
            }
    }
    // Redirect real task 2 (machine sound loop) directly to its native FF.
    const uint32_t t2=CV_SKIP_VM_TASKS+2*0x134;
    if(labWord(t2+4)&0x01000000u){
        const uint32_t pc2=labWord(t2+12);
        static const unsigned char clean2[]={0xF9,0,3,0xFB,0,0xFF,0,0,0};
        if(labReadable(pc2,256+sizeof clean2))
            for(unsigned i=0;i<256;++i)if(!memcmp(vm_base+pc2+i,clean2,sizeof clean2)){
                const uint32_t dst=__builtin_bswap32(pc2+i+5);
                memcpy(vm_base+t2+12,&dst,4);vm_base[t2+5]=0;break;
            }
    }
    labDoorRoom=0x00090000u;labDoorMode=0;lab009Event2Mode=true;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=0;
    labSetVisual(1);
    return true;
}
static bool labSkip002v1(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x00020101||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0x13,1,0,0,0x20,0,1,1,0x20,1,1,1,0x20,2,1,1,0x20,3,1,1,0x20,4,1,1,5,6,0x1F,0,0,0,5,6,0x1E,0,0,0,0x24,0,0,1,0x12,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<1024;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x00020101;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkipDoor(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    unsigned reject=0;
    if(labDoorArmed)reject|=1;
    if(room!=0x00080100)reject|=2;
    if((f74&7)!=4)reject|=4;
    if((f70&0x01000200u)!=0x01000000u)reject|=8;
    if(labWord(sys+0x1B130))reject|=32;
    if(labWord(sys+0x1B170))reject|=64;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))reject|=128;
    if(reject)return false;
    // Bit 31 of +78 is a separate scene flag and varied between the two
    // natural captures of this exact script. Keep the other bits exact.
    // Match the ending sequence of real task 0 (TASK 1 in motion-trace.txt)
    // ahead of the current PC so Select works at any point during the event.
    static const unsigned char ending[]={0xF9,0,0x4F,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0xAD,8,0,0,0x12,1,0x13,1,0,0,0x57,1,5,5,0x1D,0,0,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<512;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x00080100;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool lab906Active(){
    if(!labDoorArmed||labWord(CV_SRT_ROOM)!=labDoorRoom)return false;
    return labDoorRoom==0x09060000u||((labDoorRoom&0xFFFF0000u)==0x00050000u&&labDoorMode==0)||labDoorRoom==0x00090000u||
           labDoorRoom==0x00090100u||labDoorRoom==0x01020000u||(labDoorRoom==0x04010000u&&labDoorMode==0);
}
static bool lab109CanShortenWait(uint32_t thread,uint32_t pc){
    if(!labDoorArmed||labDoorRoom!=0x01090000u||labWord(CV_SRT_ROOM)!=labDoorRoom||!lab109Segment)return false;
    if(lab109Segment==1){
        if(thread!=CV_SKIP_VM_TASKS)return false;
        // After 5E 03 completes, shorten the pure camera/delay holds before 8D 07.
        return pc<lab109Ending&&lab109Ending-pc<=64u;
    }
    if(lab109Segment!=2)return false;
    if(thread==CV_SKIP_VM_TASKS+0x134){
        // Shorten TASK 2's 300-frame hold (F9 01 2C) once TASK 3 & 4 have finished their loops.
        if((labWord(CV_SKIP_VM_TASKS+2*0x134+4)|labWord(CV_SKIP_VM_TASKS+3*0x134+4))&0x01000000u)return false;
        return labReadable(pc,4)&&labWord(pc)==0xF9012C2Bu;
    }
    if(thread!=CV_SKIP_VM_TASKS)return false;
    if(pc<lab109Ending&&lab109Ending-pc<=32u){
        // Keep TASK 1's 160+140 frame waits (F9 00 A0 / F9 00 8C) aligned with TASK 3 & 4 finishing.
        if((labWord(pc)&0xFFFFFF00u)==0xF900A000u||(labWord(pc)&0xFFFFFF00u)==0xF9008C00u){
            return !((labWord(CV_SKIP_VM_TASKS+2*0x134+4)|labWord(CV_SKIP_VM_TASKS+3*0x134+4))&0x01000000u);
        }
    }
    if(pc+3!=lab109Ending||labWord(pc)!=0xF9007813u)return false;
    // The last hold may still overlap the object animation. Resume the
    // native wait until the event's object and effects scripts have finished.
    for(unsigned i=1;i<=3;++i)
        if(labWord(CV_SKIP_VM_TASKS+i*0x134+4)&0x01000000u)return false;
    return true;
}
static void lab906Delay(ppu_context* ctx){
    bool consumed=false;
    const uint32_t thread=labWord(CV_SKIP_VM_CUR);
    const uint32_t pc=labWord(CV_SKIP_VM_PC);
    const bool shorten109=lab109CanShortenWait(thread,pc);
    // In rm_70A, once TASK 4 (real task 3) finishes its native effect loop (~112 ticks),
    // shorten the remaining pure camera/pose F9 waits on real task 0 (cuts ~470 -> ~115 ticks).
    const bool shorten70A=labDoorArmed&&(labDoorRoom&0xFFFF0000u)==0x070A0000u&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        thread==CV_SKIP_VM_TASKS&&!(labWord(CV_SKIP_VM_TASKS+3*0x134+4)&0x01000000u)&&
        labReadable(pc,3)&&(labWord(pc)>>8)!=0xF90028u;
    // In rm_911 v0, shorten F9 waits on real tasks 0 and 12 immediately, and ONLY shorten
    // real task 1 (TASK 2) once real task 0 has already reached FD 64 8E 69 (past flag 4 = 0),
    // preventing TASK 2 from setting flag 4 = 1 before TASK 1 clears it.
    const uint32_t t0pc911=labWord((CV_SKIP_VM_TASKS+12u));
    const bool t0Waiting911=labReadable(t0pc911,4)&&labWord(t0pc911)==0xFD648E69u;
    const bool shorten911=labDoorArmed&&(labDoorRoom&0xFFFF0000u)==0x09110000u&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        (thread==CV_SKIP_VM_TASKS||thread==CV_SKIP_VM_TASKS+12*0x134||(thread==CV_SKIP_VM_TASKS+0x134&&t0Waiting911));
    // In rm_912 v0 event 2 (real tasks 0..7, not event 1 on task 10), shorten pure F9 waits
    // (cuts ~465 ticks / 600 ms down to ~100 ticks / ~130 ms while keeping all 38 frame waits native).
    const bool shorten912=labDoorArmed&&(labDoorRoom&0xFFFF0000u)==0x09120000u&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        thread>=CV_SKIP_VM_TASKS&&thread<CV_SKIP_VM_TASKS+8*0x134;
    // In rm_91D v1 (final boss), shorten F9 waits on real task 1 (TASK 2) immediately,
    // and ONLY shorten real task 0 (TASK 1) once TASK 2 has finished, so TASK 1 never
    // returns control (12 01) before TASK 2 ends (prevents fast-forwarding gameplay ticks).
    const bool t1Done91D=!(labWord(CV_SKIP_VM_TASKS+0x134+4)&0x01000000u);
    const bool shorten91D=labDoorArmed&&(labDoorRoom&0xFFFF0000u)==0x091D0000u&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        (thread==CV_SKIP_VM_TASKS+0x134||(thread==CV_SKIP_VM_TASKS&&t1Done91D));
    // In rm_91F v0 (self-destruct), only shorten remaining F9 waits AFTER real task 1 (TASK 2,
    // 0xA4 frames) finishes, so TASK 8 never deletes object 09 while TASK 2 is still waiting on it.
    const bool shorten91F=labDoorArmed&&labDoorRoom==0x091F0000u&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        !(labWord(CV_SKIP_VM_TASKS+0x134+4)&0x01000000u)&&thread>=CV_SKIP_VM_TASKS+2*0x134&&thread<CV_SKIP_VM_TASKS+9*0x134;
    // In rm_10D v0 (mode==0, non-transfer/non-timed), shorten F9 waits on helper tasks immediately,
    // and shorten real task 0 (TASK 1) once TASK 2/12/13 finish their native loops.
    const bool helpersDone10D=!((labWord(CV_SKIP_VM_TASKS+0x134+4)|labWord(CV_SKIP_VM_TASKS+11*0x134+4)|labWord(CV_SKIP_VM_TASKS+12*0x134+4))&0x01000000u);
    const bool shorten10D=labDoorArmed&&labDoorRoom==0x010D0000u&&labDoorMode==0&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        (thread!=CV_SKIP_VM_TASKS||helpersDone10D);
    // In rm_602 v0, shorten pure F9 waits on real tasks 0 and 13 (cuts ~462-2657 ticks -> ~60 ticks).
    const bool shorten602=labDoorArmed&&labDoorRoom==0x06020000u&&labWord(CV_SRT_ROOM)==labDoorRoom&&
        (thread==CV_SKIP_VM_TASKS||thread==CV_SKIP_VM_TASKS+13*0x134);
    // Trim at most 15 ticks from the final 60-tick hold after the actors'
    // scripts have completed. The transfer and remaining ticks stay native.
    if(labDoorArmed&&labDoorMode==5&&!lab10DSavedTicks&&thread==CV_SKIP_VM_TASKS&&
       labWord(CV_SRT_ROOM)==0x010D0000u&&pc+3==lab10DTransferPC&&labWord(pc)==0xF9003C33u&&
       !((labWord(CV_SKIP_VM_TASKS+0x134+4)|labWord(CV_SKIP_VM_TASKS+4*0x134+4))&0x01000000u)){
        const int depth=(int8_t)vm_base[thread+5];
        if(depth>=0&&depth<12){
            const uint32_t counter=thread+0x40+4*depth,remaining=labWord(counter);
            if(remaining>45&&remaining<=60){
                const uint32_t value=__builtin_bswap32(45u);
                memcpy(vm_base+counter,&value,4);
                lab10DSavedTicks=remaining-45;
            }
        }
    }
    if((shorten109||shorten10D||shorten602||shorten70A||shorten911||shorten912||shorten91D||shorten91F||lab906Active())&&thread>=CV_SKIP_VM_TASKS&&thread<CV_SKIP_VM_TASKS+16*0x134){
        const int depth=(int8_t)vm_base[thread+5];
        const uint32_t counter=thread+0x40+4*depth;
        if(depth>=0&&depth<12&&labReadable(counter,4)){
            const uint32_t one=__builtin_bswap32(1u);memcpy(vm_base+counter,&one,4);consumed=true;
            if(shorten109||shorten10D||shorten602||shorten70A||shorten911||shorten912||shorten91D||shorten91F)++lab109ShortenedWaits;
            else ++lab906Delays;
        }
    }
    CV_SKIP_FN_DELAY(ctx);
    // The native F9 returns zero even after its counter reaches zero. That
    // yields one display frame per removed delay. Continue the interpreter
    // after this verified completed delay, without another game update.
    if(consumed)ctx->gpr[3]=1;
}
static void lab906Frame(ppu_context* ctx){
    const bool skip=lab906Active();CV_SKIP_FN_FRAME(ctx);
    if(skip){ctx->gpr[3]=0;++lab906Frames;}
}
static void lab906Condition(ppu_context* ctx){
    const bool skip=lab906Active();const uint32_t thread=labWord(CV_SKIP_VM_CUR),pc=labWord(CV_SKIP_VM_PC);
    const bool valid=thread>=CV_SKIP_VM_TASKS&&thread<CV_SKIP_VM_TASKS+16*0x134&&labReadable(thread,0x134);
    const int depth=valid?(int8_t)vm_base[thread+5]:-1;
    CV_SKIP_FN_COND(ctx);
    if(skip&&valid&&ctx->gpr[3]==0&&depth>=0&&(int8_t)vm_base[thread+5]==depth-1&&labWord(CV_SKIP_VM_PC)!=pc)ctx->gpr[3]=1;
}
static void lab009Skip8D(ppu_context* ctx){
    const uint32_t thread=labWord(CV_SKIP_VM_CUR),pc=labWord(CV_SKIP_VM_PC);
    static const unsigned char sig[]={0x8D,6,0xF8,0xF9,0,0x1E,5,4,0x0E,0,0,0,0xFF};
    if(labDoorRoom==0x00090000u&&lab009Event2Mode&&lab906Active()&&thread==CV_SKIP_VM_TASKS&&labReadable(pc,sizeof sig)&&!memcmp(vm_base+pc,sig,sizeof sig)){
        const uint32_t next=__builtin_bswap32(pc+2);
        memcpy(vm_base+CV_SKIP_VM_PC,&next,4);
        ctx->gpr[3]=1;
        return;
    }
    CV_SKIP_FN_OP8D(ctx);
}
static void lab009Yield(ppu_context* ctx){
    const uint32_t thread=labWord(CV_SKIP_VM_CUR),pc=labWord(CV_SKIP_VM_PC);
    // Only the captured finite opacity loop of the two variant-1 events.
    // Do not remove FE from condition loops: those need another game tick.
    static const unsigned char body[]={0x69,0x21,0x00,0xFE,0xFB,0x00};
    bool finite=false;
    if(labDoorRoom==0x00090100u&&lab906Active()&&thread==CV_SKIP_VM_TASKS&&pc>=3&&labReadable(pc-3,sizeof body)&&!memcmp(vm_base+pc-3,body,sizeof body)){
        const int depth=(int8_t)vm_base[thread+5];
        if(depth>=0&&depth<12){
            const uint32_t remaining=labWord(thread+0x40+4*depth),start=labWord(thread+0x10+4*depth);
            finite=start==pc-3&&remaining>=1&&remaining<=90;
        }
    }
    // Also remove FE yield from the two finite 240/300-step movement loops (69 12 00 FE FB 00)
    // in rm_109 segment 2 (real tasks 2 and 3) so all steps execute natively in 1 tick.
    static const unsigned char body109[]={0x69,0x12,0x00,0xFE,0xFB,0x00};
    if(!finite&&labDoorArmed&&labDoorRoom==0x01090000u&&lab109Segment==2&&
       (thread==CV_SKIP_VM_TASKS+2*0x134||thread==CV_SKIP_VM_TASKS+3*0x134)&&
       pc>=3&&labReadable(pc-3,sizeof body109)&&!memcmp(vm_base+pc-3,body109,sizeof body109)){
        const int depth=(int8_t)vm_base[thread+5];
        if(depth>=0&&depth<12){
            const uint32_t remaining=labWord(thread+0x40+4*depth);
            finite=remaining>=1&&remaining<=300;
        }
    }
    // In rm_10D v0 (mode==0), remove FE yield from finite rotation/opacity loops on real tasks 1 & 11.
    static const unsigned char body10D_rot[]={0x69,0x03,0x00,0xFE,0xFB,0x00};
    if(!finite&&labDoorArmed&&labDoorRoom==0x010D0000u&&labDoorMode==0&&pc>=3&&
       ((thread==CV_SKIP_VM_TASKS+0x134&&labReadable(pc-3,sizeof body10D_rot)&&!memcmp(vm_base+pc-3,body10D_rot,sizeof body10D_rot))||
        (thread==CV_SKIP_VM_TASKS+11*0x134&&labReadable(pc-3,sizeof body)&&!memcmp(vm_base+pc-3,body,sizeof body)))){
        const int depth=(int8_t)vm_base[thread+5];
        if(depth>=0&&depth<12){
            const uint32_t remaining=labWord(thread+0x40+4*depth);
            finite=remaining>=1&&remaining<=150;
        }
    }
    // In rm_602 v0, remove FE yield from real task 13's finite opacity loops (30 / 210 steps).
    if(!finite&&labDoorArmed&&labDoorRoom==0x06020000u&&thread==CV_SKIP_VM_TASKS+13*0x134&&
       pc>=3&&labReadable(pc-3,sizeof body)&&!memcmp(vm_base+pc-3,body,sizeof body)){
        const int depth=(int8_t)vm_base[thread+5];
        if(depth>=0&&depth<12){
            const uint32_t remaining=labWord(thread+0x40+4*depth);
            finite=remaining>=1&&remaining<=220;
        }
    }
    CV_SKIP_FN_YIELD(ctx);
    if(finite){ctx->gpr[3]=1;++lab009LoopYields;}
}
static bool labSkip906(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x09060000||(labWord(sys+0x74)&7)!=4||!(labWord(sys+0x70)&0x01000000)||labWord(sys+0x1B130))return false;
    static const unsigned char ending[]={0x13,1,0,0,0x32,5,6,0x12,0,0,0,0,0,0,0,0,0x32,5,7,0x16};
    bool match=false;for(unsigned i=0;i<512;++i)if(labReadable(pc+i,sizeof ending)&&memcmp(vm_base+pc+i,ending,sizeof ending)==0){match=true;break;}
    if(!match)return false;
    labDoorRoom=0x09060000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=0;
    labSetVisual(1);
    return true;
}
static bool labSkipAlbinoid(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x030E0000||!(labWord(sys+0x74)&4u)||!(labWord(sys+0x70)&0x01000000u)||labWord(sys+0x1B130))return false;
    if(labWord(sys+0x1B170)!=1||!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    static const unsigned char ending[]={0x13,1,0,0,0x12,1,5,6,0x1F,0,0,0,5,6,0x1B,0,0,1,0xFF};
    bool matched=false;
    for(unsigned i=0;i<512;++i)if(labReadable(pc+i,sizeof ending)&&!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x030E0000;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip401(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+11*0x134,pc=labWord(thread+12);
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x04010000||!(f74&4u)||!(f70&0x01000000u)||(f70&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(labWord(thread+8)!=labWord(CV_SCENE_ACTOR)||!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,5,4,2,0,0,1,0x13,1,0,0,0x57,1,0x12,1,0xFF};
    if(!labReadable(pc,64+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<64;++i)if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=0x04010000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=0;
    labSetVisual(1);
    return true;
}
static bool labSkip102(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x01020000||!(f74&4u)||!(f70&0x01000000u)||(f70&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    bool matched=false;uint32_t pc=0;
    const uint32_t t2=CV_SKIP_VM_TASKS+2*0x134;
    if(labWord(t2+8)==labWord(CV_SCENE_ACTOR)&&(labWord(t2+4)&0x01000000u)){
        pc=labWord(t2+12);
        static const unsigned char ending1[]={0xA4,1,2,0,0xF8,0xF9,0,0x0A,5,6,0x1F,0,0,0,5,6,0x1A,0,0,0,5,5,0x1D,0,0,0,0xFF};
        if(labReadable(pc,256+sizeof ending1))
            for(unsigned i=0;i<256;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;break;}
    }
    if(!matched){
        const uint32_t t1=CV_SKIP_VM_TASKS+0x134;
        if(labWord(t1+4)&0x01000000u){
            pc=labWord(t1+12);
            static const unsigned char ending2[]={0x24,0,0,1,0xF8,0xF9,0,1,0x13,1,0,0,0x12,1,1,0x14,0x11,0x49,5,4,0x0A,0,0,0,5,5,0x1D,0,0,0,0x1F,0,5,0,3,0,0xFF};
            if(labReadable(pc,256+sizeof ending2))
                for(unsigned i=0;i<256;++i)if(!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
        }
    }
    if(!matched)return false;
    labDoorRoom=0x01020000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=0;
    labSetVisual(1);
    return true;
}
static bool labSkip003(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x00030000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u)||labWord(thread+8)!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={
        0xF9,0,0x3C,0x69,0x29,1,0,0x64,0x80,0x20,2,1,1,0x20,3,1,1,0x20,4,1,1,0x20,5,1,1,0x24,0,0,1,0x12,4,5,6,0x1B,0,0,1,0xFF
    };
    if(!labReadable(pc,128+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip004(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS,pc=labWord(thread+12);
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x00040000u||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||(tasks&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending1[]={
        0x69,0x0C,0,0,0,0,0x69,7,3,0x20,0,0,0x0C,0x80,0x69,0x0D,0,0,0,0,0x69,0x0B,0,0,0,0,0x69,0x2F,
        0x24,0,0,1,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x13,1,0,0
    };
    static const unsigned char ending2[]={
        0xF9,0,0x14,0x12,1,0x13,1,0,0,0x69,0x0D,0,0,0,0,0x69,0x0B,0,0,0x14,0,0x24,0,0,1,5,6,0x1B,0,0,1,0xFF
    };
    if(!labReadable(pc,128+sizeof ending1))return false;
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)||!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x00040000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip005(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u)),room=labWord(CV_SRT_ROOM);
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFF0000u)!=0x00050000u||(f74&7)!=4||!(f70&0x01000000u)||(f70&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;

    static const unsigned char ending[]={0xF9,0,0x50,0x13,1,0,0,0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,0x12,1,0xFF,0,0,0};
    static const unsigned char endingV2[]={0x69,0x0D,1,0,0,0,0x69,0x0B,0,0x5A,0,0,0x69,0x0C,1,0,0,0,0x69,7,0x4A,0x38,0,0,0x21,0xFC,0x69,0x2F,0x69,0x19,1,0,0x2A,0,0,6,0x13,1,0,0};
    const size_t maxLen=sizeof endingV2>sizeof ending?sizeof endingV2:sizeof ending;
    if(!labReadable(pc,512+maxLen))return false;
    unsigned mode=0;bool match=false;
    for(unsigned i=0;i<512;++i){
        if(!memcmp(vm_base+pc+i,ending,sizeof ending)){match=true;mode=0;break;}
        if(!memcmp(vm_base+pc+i,endingV2,sizeof endingV2)){match=true;mode=13;break;}
    }
    if(!match)return false;
    labDoorRoom=room;labDoorMode=mode;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=0;
    labSetVisual(1);
    return true;
}
static bool labSkip009(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),thread=CV_SKIP_VM_TASKS+0x134,pc=labWord(thread+12);
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x00090000||(f74&7)!=4||!(f70&4)||(tasks&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(labWord(thread+8)!=labWord(CV_SCENE_ACTOR)||!(labWord(thread+4)&0x01000000u))return false;
    static const unsigned char ending[]={0xF9,0,0x78,0x1F,1,0x10,0,0x5C,0,0x12,1,0x2A,1,0,0,0x24,0,0,1,0x20,0,1,1,0x20,2,1,1,0x20,4,1,1,5,6,0x1E,0,0,0,0xFF};
    if(!labReadable(pc,1024+sizeof ending))return false;
    bool match=false;for(unsigned i=0;i<1024;++i)if(!memcmp(vm_base+pc+i,ending,sizeof ending)){match=true;break;}
    if(!match)return false;
    labDoorRoom=0x00090000u;labDoorMode=0;lab009Event2Mode=false;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=0;
    labSetVisual(1);
    return true;
}
static bool labSkip009Variant(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x00090100||(f74&7)!=4||!(f70&0x01000000u)||(f70&0x04000200u)||(tasks&0x20000u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    static const unsigned char first[]={0xFB,0x00,0x86,0x07,0x00,0x00,0x00,0x80,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x03,0x0A,0x43,0x00,0x00,0x0C,0x07,0x00,0x00,0x0B,0x0A,0x00,0x00,0x25,0x0A,0x90,0x0E,0x07,0x12,0x00,0x00,0x03,0x00};
    static const unsigned char second[]={0x86,0x07,0x00,0x00,0x00,0x80,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x14,0x65,0x02,0x07,0x01,0x69,0x1B,0x00,0x00,0x00,0x00,0x00,0x00,0x69,0x1B,0x01,0x00,0x00,0x00,0x00,0x00};
    if(!labReadable(pc,512+sizeof first))return false;
    bool matched=false;unsigned which=0;
    for(unsigned i=0;i<512;++i){
        if(!memcmp(vm_base+pc+i,first,sizeof first)){matched=true;which=1;break;}
        if(!memcmp(vm_base+pc+i,second,sizeof second)){matched=true;which=2;break;}
    }
    if(!matched)return false;
    labDoorRoom=0x00090100u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    lab906Delays=lab906Frames=lab009LoopYields=0;
    labSetVisual(1);
    return true;
}
static bool labSkip91E(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),t0=CV_SKIP_VM_TASKS,t1=CV_SKIP_VM_TASKS+0x134,t2=CV_SKIP_VM_TASKS+2*0x134;
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74),player=labWord(CV_SCENE_ACTOR);
    const uint32_t timer=labWord(sys+0x1B170);
    if(labDoorArmed||(room!=0x091E0001u&&room!=0x091E0002u)||!(f74&4u)||(f70&0x01000200u)!=0x01000000u||labWord(sys+0x1B130)||(timer&&timer!=3u))return false;
    uint32_t pc=0;unsigned mode=0;bool matched=false;
    if(room==0x091E0001u){
        static const unsigned char ending1[]={
            0x69,0x29,1,0,0x69,0x17,1,0,0x64,0x80,5,6,0x19,0,0,0,5,5,0x1F,0,0,1,0x5B,0,0x13,1,0,0,0x12,1,0xFF
        };
        static const unsigned char ending2[]={
            0xFC,8,0x38,1,0,0,0,0x42,0xFE,0xFD,5,6,0x1E,0,0,1,5,4,2,0,0,0,0xFF
        };
        if((labWord(t2+4)&0x01000000u)&&labWord(t2+8)==player){
            pc=labWord(t2+12);
            if(labReadable(pc,128+sizeof ending1))
                for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending1,sizeof ending1)){matched=true;mode=0;break;}
        }
        if(!matched&&(labWord(t1+4)&0x01000000u)){
            pc=labWord(t1+12);
            if(labReadable(pc,128+sizeof ending2))
                for(unsigned i=0;i<128;++i)if(!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;mode=11;break;}
        }
    }else{
        static const unsigned char ending3[]={
            0xFD,0x69,0x17,1,0,0x69,0x29,1,0,0x64,0x34,0x64,0x80,5,0x0D,0,0x1D,0,1,0xFF
        };
        if((labWord(t0+4)&0x01000000u)&&labWord(t0+8)==player){
            pc=labWord(t0+12);
            if(labReadable(pc,64+sizeof ending3))
                for(unsigned i=0;i<64;++i)if(!memcmp(vm_base+pc+i,ending3,sizeof ending3)){matched=true;mode=0;break;}
        }
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=mode;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip007(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x00070000u||(f74&7u)!=4u||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0x69,0x29,1,0,0x69,0x17,1,0,0x24,2,7,1,0x24,2,8,1,0x0A,0x21,1,0,0x7C,2,0,0,2,0,0,0,1,0,0x13,1,0,0,0x64,0x80,0x12,1};
    if(!labReadable(pc,256+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip601(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x06010000u||(f74&7u)!=4u||(f70&0x204u)!=4u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0xF8,0xF9,0,0x1E,5,6,0x19,0,0,0,0x13,1,0,0,0x2A,1,0,0,0x64,0x80,0x12,1,0xFF};
    static const unsigned char ending2[]={0x69,0x29,1,0,0x39,1,5,0,0x2A,0,6,0,0x2A,1,0,0,0x64,0x80,0x12,1,0xFF};
    if(!labReadable(pc,128+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<128;++i){
        if(!memcmp(vm_base+pc+i,ending,sizeof ending)||!memcmp(vm_base+pc+i,ending2,sizeof ending2)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip301(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||(room&0xFFFFFF00u)!=0x03010200u||(f74&7u)!=4u||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u))return false;
    static const unsigned char ending[]={0x05,0x01,0x00,0xC4,0x00,0x00,0x05,0x09,0x00,0x13,0x00,0x00,0x05,0x0A,0x1B,0x00,0x00,0x00,0x08,0x08,0x4C,0x00,0xF8,0xF9,0x00,0x1E,0x12,0x01,0x13,0x01,0x00,0x00,0x0C,0x04,0x01,0x00,0x24,0x00,0x00,0x01,0xFF};
    if(!labReadable(pc,256+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<256;++i){
        if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip306(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t room=labWord(CV_SRT_ROOM),f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    if(labDoorArmed||room!=0x03060000u||(f74&7u)!=4u||(f70&0x01000204u)!=0x01000004u||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;
    static const unsigned char ending[]={0xF9,0x00,0x3C,0x13,0x01,0x00,0x00,0x05,0x06,0x1E,0x00,0x00,0x00,0x24,0x00,0x00,0x01,0x69,0x29,0x01,0x00,0x69,0x17,0x01,0x00,0x64,0x80,0x13,0x01,0x00,0x00,0x12,0x01,0xFF};
    if(!labReadable(pc,320+sizeof ending))return false;
    bool matched=false;
    for(unsigned i=0;i<320;++i){
        if(!memcmp(vm_base+pc+i,ending,sizeof ending)){matched=true;break;}
    }
    if(!matched)return false;
    labDoorRoom=room;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}
static bool labSkip91F(){
    const uint32_t sys=labWord(CV_SCENE_SYSTEM),pc=labWord((CV_SKIP_VM_TASKS+12u));
    const uint32_t f70=labWord(sys+0x70),f74=labWord(sys+0x74);
    const uint32_t tasks=labWord(sys+0x64)&~labWord(sys+0x68);
    if(labDoorArmed||labWord(CV_SRT_ROOM)!=0x091F0000u||!(f74&4u)||!(f70&0x01000000u)||(tasks&0x200u)||labWord(sys+0x1B130)||labWord(sys+0x1B170))return false;
    if(!(labWord((CV_SKIP_VM_TASKS+4u))&0x01000000u)||labWord((CV_SKIP_VM_TASKS+8u))!=labWord(CV_SCENE_ACTOR))return false;

    static const unsigned char exitCode[]={0xFD,0x13,1,0,0,0x12,1,0x9E,1,0xFF,0,0,0};
    if(!labReadable(pc,sizeof exitCode)||memcmp(vm_base+pc,exitCode,sizeof exitCode))return false;
    labDoorRoom=0x091F0000u;labDoorMode=0;labDoorArmed=true;labDoorStarted=GetTickCount64();labDoorTicks=0;
    labSetVisual(1);
    return true;
}

static int cv_cutscene_skip_visual_hold(){
    return (int)InterlockedCompareExchange(&labVisualState,0,2);
}

static int cv_cutscene_skip_is_skipping(){
    return labDoorArmed?1:0;
}

static bool labRunSkipMatchers(){
    return !lab906Active()&&(
        labSkip91F()||labSkip91E()||labSkip906()||labSkipAlbinoid()||
        labSkip003()||labSkip004()||labSkip005()||labSkip007()||labSkip009()||labSkip009Variant()||
        labSkipDoor()||labSkip002v1()||labSkip009Event2()||labSkip102()||labSkip105()||labSkip10D()||
        labSkip401()||labSkip402()||labSkip308()||labSkip30A()||labSkip312()||labSkip30C()||
        labSkip300()||labSkip301()||labSkip306()||labSkip30F()||labSkip311()||labSkip310()||labSkip304()||labSkip104()||
        labSkip109Or10A()||labSkip204Or205()||labSkip000Intro()||labSkip008v0()||labSkip00B()||
        labSkip00F()||labSkip10B()||labSkip206()||labSkip403()||labSkip401Additional()||labSkip404()||
        labSkip501()||labSkip601()||labSkip603()||labSkip605()||labSkip607()||labSkip608()||labSkip605Variant3()||
        labSkip604()||labSkip602()||labSkip606()||labSkipChapter7()||labSkip705()||labSkip70E()||
        labSkip712()||labSkip713()||labSkip702()||labSkip70A()||labSkip70BOr710()||labSkip800()||
        labSkip801()||labSkip715()||labSkip903()||labSkip904()||labSkip90A()||labSkip90B()||labSkip90E()||
        labSkip910()||labSkip911()||labSkip912()||labSkip915()||labSkip916()||labSkip917()||
        labSkip918()||labSkip91D()||labSkip920());
}

static bool labProbeSkippable(){
    const auto s906d=lab906Delays,s906f=lab906Frames,s009y=lab009LoopYields;
    const auto s009e=lab009Event2Mode,sArm=labDoorArmed;
    const auto sRoom=labDoorRoom,sMode=labDoorMode,s401=lab401ReturnTask;
    const auto sStart=labDoorStarted;
    const auto sTicks=labDoorTicks,s109s=lab109Segment,s109w=lab109ShortenedWaits;
    const auto s109e=lab109Ending,s109t2=lab109SecondTicks,s109tf=lab109FollowingTicks;
    const auto s109a=lab109FollowingAt;
    const auto s10dpc=lab10DTransferPC,s10dt=lab10DSavedTicks;
    labProbeOnly=true;
    const bool ok=labRunSkipMatchers();
    labProbeOnly=false;
    lab906Delays=s906d;lab906Frames=s906f;lab009LoopYields=s009y;
    lab009Event2Mode=s009e;labDoorArmed=sArm;
    labDoorRoom=sRoom;labDoorMode=sMode;lab401ReturnTask=s401;
    labDoorStarted=sStart;
    labDoorTicks=sTicks;lab109Segment=s109s;lab109ShortenedWaits=s109w;
    lab109Ending=s109e;lab109SecondTicks=s109t2;lab109FollowingTicks=s109tf;
    lab109FollowingAt=s109a;
    lab10DTransferPC=s10dpc;lab10DSavedTicks=s10dt;
    return ok;
}

static int labParseSelectVk(){
    const char* env=std::getenv("PAD_KEYMAP");
    if(env&&*env){
        const char* p=env;
        while(*p){
            while(*p==','||*p==' ')++p;
            if(!std::strncmp(p,"select=",7)){
                int vk=std::atoi(p+7);
                if(vk>0&&vk<256)return vk;
                break;
            }
            while(*p&&*p!=',')++p;
        }
    }
    return k_pad_default_key[PA_SELECT];
}

static void labVkLabel(int vk,wchar_t out[24]){
    switch(vk){
    case VK_TAB: std::wcscpy(out,L"TAB"); return;
    case VK_BACK: std::wcscpy(out,L"BACKSPACE"); return;
    case VK_RETURN: std::wcscpy(out,L"ENTER"); return;
    case VK_SPACE: std::wcscpy(out,L"SPACE"); return;
    case VK_ESCAPE: std::wcscpy(out,L"ESC"); return;
    case VK_LSHIFT: case VK_RSHIFT: case VK_SHIFT: std::wcscpy(out,L"SHIFT"); return;
    case VK_LCONTROL: case VK_RCONTROL: case VK_CONTROL: std::wcscpy(out,L"CTRL"); return;
    case VK_LMENU: case VK_RMENU: case VK_MENU: std::wcscpy(out,L"ALT"); return;
    case VK_UP: std::wcscpy(out,L"UP"); return;
    case VK_DOWN: std::wcscpy(out,L"DOWN"); return;
    case VK_LEFT: std::wcscpy(out,L"LEFT"); return;
    case VK_RIGHT: std::wcscpy(out,L"RIGHT"); return;
    case VK_CAPITAL: std::wcscpy(out,L"CAPS"); return;
    default: break;
    }
    if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9')){out[0]=wchar_t(vk);out[1]=0;return;}
    if(vk>=VK_F1&&vk<=VK_F12){std::swprintf(out,24,L"F%d",vk-VK_F1+1);return;}
    UINT scan=MapVirtualKeyW(UINT(vk),MAPVK_VK_TO_VSC);
    if(scan){
        if(vk==VK_INSERT||vk==VK_DELETE||vk==VK_HOME||vk==VK_END||vk==VK_PRIOR||vk==VK_NEXT)scan|=0x100u;
        wchar_t tmp[32]={};
        if(GetKeyNameTextW(LONG(scan<<16),tmp,31)>0){
            int n=0;
            for(;tmp[n]&&n<16;++n)out[n]=std::towupper(tmp[n]);
            out[n]=0;
            return;
        }
    }
    std::wcscpy(out,L"TAB");
}

static bool labUseKeyboardHint(){
    const char* ov=std::getenv("CV_BUTTON_ICONS");
    if(ov&&*ov){
        if(!std::strcmp(ov,"keyboard"))return true;
        if(!std::strcmp(ov,"ps")||!std::strcmp(ov,"xbox")||!std::strcmp(ov,"switch"))return false;
    }
    const int last=pad_last_input();
    return last==PAD_INPUT_KEYBOARD||last==PAD_KIND_NONE;
}

static int labLangIndex(){
    const char* lg=std::getenv("SRT_LANGUAGE");
    if(!lg||!*lg)return 1;
    static const char* const ids[13]={"pt","en","es","ja","fr","de","it","pl","tr","ar","zh","ko","ru"};
    for(int i=0;i<13;++i)if(!std::strcmp(lg,ids[i]))return i;
    return 1;
}

static void labFormatSkipHint(int source,bool useKb,wchar_t out[96]){
    static const wchar_t* const kCutscene[13]={
        L"Cutscene",L"Cutscene",L"Cinem\u00e1tica",L"\u30ab\u30c3\u30c8\u30b7\u30fc\u30f3",
        L"Cin\u00e9matique",L"Zwischensequenz",L"Filmato",L"Przerywnik",
        L"Ara sahne",L"\u0645\u0634\u0647\u062f",L"\u8fc7\u573a\u52a8\u753b",L"\ucef7\uc2e0",L"\u041a\u0430\u0442-\u0441\u0446\u0435\u043d\u0430"
    };
    static const wchar_t* const kEvent[13]={
        L"Elevador",L"Elevator",L"Ascensor",L"\u30a8\u30ec\u30d9\u30fc\u30bf\u30fc",
        L"Ascenseur",L"Aufzug",L"Ascensore",L"Winda",
        L"Asans\u00f6r",L"\u0645\u0635\u0639\u062f",L"\u7535\u68af",L"\uc5d8\ub9ac\ubca0\uc774\ud130",L"\u041b\u0438\u0444\u0442"
    };
    static const wchar_t* const kSkip[13]={
        L"Pular",L"Skip",L"Saltar",L"\u30b9\u30ad\u30c3\u30d7",
        L"Passer",L"\u00dcberspringen",L"Salta",L"Pomi\u0144",
        L"Ge\u00e7",L"\u062a\u062e\u0637\u064a",L"\u8df3\u8fc7",L"\uac74\ub108\ub6f0\uae30",L"\u041f\u0440\u043e\u043f\u0443\u0441\u0442\u0438\u0442\u044c"
    };
    const int li=labLangIndex();
    wchar_t key[24];
    if(useKb)labVkLabel(labParseSelectVk(),key);
    else std::wcscpy(key,L"SELECT");
    std::swprintf(out,96,L"%ls\x01%ls\x02%ls",source==1?kEvent[li]:kCutscene[li],key,kSkip[li]);
}

extern "C" void cv_skip_hint_update(int source,int ready){
    if(source<0||source>1)return;
    static int s_ready[2]={0,0};
    static int s_shown_src=-1;
    static int s_shown_kb=-1;
    static int s_shown_vk=-1;
    s_ready[source]=ready?1:0;
    const int want=s_ready[0]?0:(s_ready[1]?1:-1);
    if(want<0){
        if(s_shown_src>=0){
            s_shown_src=-1;s_shown_kb=-1;s_shown_vk=-1;
            perf_overlay_skip_hint(nullptr,0);
        }
        return;
    }
    const int kb=labUseKeyboardHint()?1:0;
    const int vk=kb?labParseSelectVk():0;
    if(want!=s_shown_src||kb!=s_shown_kb||vk!=s_shown_vk){
        s_shown_src=want;s_shown_kb=kb;s_shown_vk=vk;
        wchar_t buf[96];
        labFormatSkipHint(want,kb!=0,buf);
        perf_overlay_skip_hint(buf,1);
    }
}

static unsigned cv_cutscene_skip_report(unsigned buttons,int fresh){
    static bool consumeSelect;
    static unsigned previous;
    const bool enabled=cv_options::enabled("CV_SKIP_ALL_CUTSCENES");
    if(!enabled&&!labDoorArmed){
        consumeSelect=false;
        cv_skip_hint_update(0,0);
        if(fresh)previous=buttons;
        return buttons;
    }
    const auto nowTick=GetTickCount64();
    const uint32_t sysNow=labWord(CV_SCENE_SYSTEM);
    const uint32_t f70Now=sysNow?labWord(sysNow+0x70):0,f74Now=sysNow?labWord(sysNow+0x74):0;
    const uint32_t tasksNow=sysNow?(labWord(sysNow+0x64)&~labWord(sysNow+0x68)):0;
    const bool inFreeGameplay=!(f70Now&0x01000000u)&&!(f74Now&4u)&&!(tasksNow&0x1000u);
    const bool selectGuard=labDoorArmed||(nowTick<labSelectCooldownUntil&&inFreeGameplay);
    if(!fresh)return (consumeSelect||selectGuard)?(buttons&~1u):buttons;
    if(!(buttons&1u))consumeSelect=false;
    const bool select=(buttons&1u)&&!(previous&1u);
    if(select&&enabled&&sysNow){
        const bool accepted=labRunSkipMatchers();
        consumeSelect=accepted;
    }
    const bool wantHint=enabled&&!labDoorArmed&&sysNow&&!inFreeGameplay&&labProbeSkippable();
    cv_skip_hint_update(0,wantHint?1:0);
    previous=buttons;
    return (consumeSelect||selectGuard)?(buttons&~1u):buttons;
}

void cv_cutscene_skip_register_hooks(){
    static bool registered=false;
    if(registered)return;
    registered=true;
    ppu_register_function(CV_SKIP_ADDR_DELAY,lab906Delay);
    ppu_register_function(CV_SKIP_ADDR_FRAME,lab906Frame);
    ppu_register_function(CV_SKIP_ADDR_COND,lab906Condition);
    ppu_register_function(CV_SKIP_ADDR_YIELD,lab009Yield);
    ppu_register_function(CV_SKIP_ADDR_OP8D,lab009Skip8D);
    cell_pad_set_cutscene_skip_hooks(cv_cutscene_skip_report,cv_cutscene_skip_is_skipping);
    rsx_d3d12_set_cutscene_skip_hold_hook(cv_cutscene_skip_visual_hold);
}
