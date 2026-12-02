// Optional modern movement. Behavioral reference: aikatore/recvx-enhanced-port (MIT).
// Convert input before native edge/history generation; preserve native animation flow.
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include "ppu_recomp.h"
#include "cv_scene_region.h"
#include "cv_version.h"
#include "cv_options.h"
#include "cv_items.h"
#include "cv_quick_select.h"
#include "modern_math.h"
#include "modern_bindings.h"
#include "../../libs/codec/audio_gain.h"
extern "C" {
extern uint8_t* vm_base;extern int g_pad_block;void* rsx_d3d12_window();
uint32_t vm_read32(uint64_t);uint16_t vm_read16(uint64_t);uint8_t vm_read8(uint64_t);
void vm_write32(uint64_t,uint32_t);void vm_write16(uint64_t,uint16_t);void vm_write8(uint64_t,uint8_t);
uint32_t cv_modern_axes();
}
namespace {
using namespace cv_modern_math;
std::atomic<int> modern{0};std::atomic<unsigned> generation{0};
unsigned seen=~0u;Hold held;uint32_t actor=0;bool steer=false;float wanted=0;
bool readable(uint32_t a,unsigned n){MEMORY_BASIC_INFORMATION m{};return a>=0x10000&&n&&uint64_t(a)+n<=0x100000000ull&&VirtualQuery(vm_base+a,&m,sizeof(m))&&m.State==MEM_COMMIT&&!(m.Protect&(PAGE_NOACCESS|PAGE_GUARD))&&uintptr_t(vm_base)+uint64_t(a)+n<=uintptr_t(m.BaseAddress)+m.RegionSize;}
float real(uint32_t a){uint32_t w=vm_read32(a);float f;memcpy(&f,&w,4);return f;}
bool focused(){return !g_pad_block&&GetForegroundWindow()==static_cast<HWND>(rsx_d3d12_window());}
void reset(){held.reset();steer=false;}
std::wstring ini(){wchar_t path[32768];GetModuleFileNameW(nullptr,path,32768);return (std::filesystem::path(path).parent_path()/L"cv_launcher.ini").wstring();}
// Optional responsive inventory navigation (opt-in, off by default):
// 5-frame initial hold (~167 ms), a steady 3-frame repeat (~100 ms; the old
// 2.5-frame repeat alternated 2/3 and could step twice on a quick press), and
// an instant reset when switching directions without releasing to neutral.
void fast_inventory_tick(uint32_t pad){
 static uint32_t prev_dir=0;
 static bool short_step=true;(void)short_step;
 if(!cv_options::enabled("CV_FAST_INVENTORY"))return;
 const uint32_t state=vm_read32(CV_SCENE_SYSTEM);
 if(!readable(state,0x78)||!readable(CV_SCENE_INVENTORY+0x98,2)){prev_dir=0;short_step=true;return;}
 const uint32_t tasks=vm_read32(state+0x64)&~vm_read32(state+0x68);
 if(!(tasks&0x200)||!(vm_read32(state+0x70)&8)){prev_dir=0;short_step=true;return;}
 const uint32_t dir=pad&0xFu;
 if(!dir){prev_dir=0;short_step=true;return;}
 if(prev_dir&&dir!=prev_dir){
  vm_write8(CV_SCENE_INVENTORY+0x98,0);
  vm_write8(CV_SCENE_INVENTORY+0x99,0);
  prev_dir=dir;
  short_step=true;
  return;
 }
 const uint8_t init=vm_read8(CV_SCENE_INVENTORY+0x98);
 const uint8_t rep=vm_read8(CV_SCENE_INVENTORY+0x99);
 if(init>=5&&init<11){
  vm_write8(CV_SCENE_INVENTORY+0x98,11);
  vm_write8(CV_SCENE_INVENTORY+0x99,3);
  short_step=true;
 }else if(init>=11&&rep>=2&&rep<3){
  vm_write8(CV_SCENE_INVENTORY+0x99,3);   // the 3-frame step every time (the 2-frame one stepped twice on quick presses)
 }
 prev_dir=dir;
}
void audio_diag_tick(){
 if(!ps3_audio_log_enabled())return;
 static bool booted=false;
 if(!booted){
  booted=true;
  const char* ds=std::getenv("CV_FAST_DOOR_MODE");
  const char* se=std::getenv("CV_SKIP_EVENTS");
  const char* f60=std::getenv("CV_FPS_EXPERIMENTAL");
  const char* fi=std::getenv("CV_FAST_INVENTORY");
  ps3_audio_logf("[audio-env] title=%s door_skip=%s skip_events=%s fps60=%s fast_inv=%s",
                 CV_TITLE_ID, ds?ds:"0", se?se:"0", f60?f60:"0", fi?fi:"0");
 }
 const uint32_t state=vm_read32(CV_SCENE_SYSTEM);
 if(!readable(state,0x1B140))return;
 const int st=int((int8_t)vm_read8(state+0x95));
 const int rm=int(vm_read8(state+0x96));
 const int sub=int(vm_read8(state+0x97));
 const uint32_t ch=vm_read8(CV_SRT_CHARACTER);
 const uint32_t tasks=vm_read32(state+0x64)&~vm_read32(state+0x68);
 const uint32_t ev74=vm_read32(state+0x74);
 const uint32_t md0=vm_read8(state+0x1B108);
 const uint32_t sdm_flg=vm_read32(state+0x1B130);
 const uint32_t sdm_mode=vm_read32(state+0x1B134);
 static int p_st=-999,p_rm=-1,p_sub=-1;
 static uint32_t p_ch=~0u,p_md0=~0u,p_sdm_flg=~0u,p_sdm_mode=~0u,p_ev74=~0u;
 if(st!=p_st||rm!=p_rm||sub!=p_sub||ch!=p_ch||md0!=p_md0||sdm_flg!=p_sdm_flg||sdm_mode!=p_sdm_mode||(ev74&0x14u)!=(p_ev74&0x14u)){
  p_st=st;p_rm=rm;p_sub=sub;p_ch=ch;p_md0=md0;p_sdm_flg=sdm_flg;p_sdm_mode=sdm_mode;p_ev74=ev74;
  ps3_audio_logf("[audio-room] st=%d rm=%d sub=%d ch=%u md0=%u tasks=0x%08X ev74=0x%08X sdm_flg=0x%08X sdm_mode=0x%08X",
                 st,rm,sub,ch,md0,tasks,ev74,sdm_flg,sdm_mode);
 }
 static bool f9_was=false;
 static unsigned mark_n=0;
 const bool f9_now=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
 if(f9_now&&!f9_was){
  ps3_audio_logf("=== [AUDIO-MARK #%u] USER PRESSED F9 === st=%d rm=%d sub=%d ch=%u md0=%u tasks=0x%08X ev74=0x%08X sdm_flg=0x%08X sdm_mode=0x%08X",
                 ++mark_n,st,rm,sub,ch,md0,tasks,ev74,sdm_flg,sdm_mode);
 }
 f9_was=f9_now;
}
}
extern "C" int cv_modern_get(){return modern;}
extern "C" void cv_modern_set(int value){modern=value!=0;generation++;}
extern "C" void cv_modern_change(int value){cv_modern_set(value);WritePrivateProfileStringW(L"jogabilidade",L"movimento_moderno",value?L"1":L"0",ini().c_str());}
extern "C" void cv_modern_boot(){cv_modern_set(GetPrivateProfileIntW(L"jogabilidade",L"movimento_moderno",0,ini().c_str())!=0);}
// Keep distinct physical confirmation presses while another confirm/run button
// remains held. Only room text uses this override; movement retains its history.
extern "C" uint32_t cv_controls_previous(uint32_t previous){
 if(!cv_options::enabled("CV_INPUT_COMFORT"))return previous;
 const auto state=vm_read32(CV_SCENE_SYSTEM);
 if(readable(state,0x1b07c)&&(vm_read32(state+0x70)&0x200)){
  const auto input=vm_read32(state+0x1b078);
  if(readable(input,0x14)&&(vm_read32(input+0x10)&0xc000))return previous&~0x800u;
 }
 return previous;
}
extern "C" std::atomic<int> g_hold_door_release_frames;
extern "C" uint32_t cv_controls_input(uint32_t pad){
 if(g_hold_door_release_frames.exchange(0,std::memory_order_relaxed)>0)pad&=~0x0200u;
 fast_inventory_tick(pad);
#ifndef CV_DISTRIBUTION
 audio_diag_tick();   // dev: CV_AUDIO_LOG room/sound states and F9 marks
#endif
 steer=false;if(seen!=generation){seen=generation;reset();}
 if(!modern||!focused()||cv_quick::consumes_stick()){reset();return pad;}
 const auto inv=cv_items::read();if(!inv.valid||!inv.playing||!readable(EXP_PLAYER_PTR,4)){reset();return pad;}
 actor=vm_read32(EXP_PLAYER_PTR);const auto state=cv_items::state_base();
 // 0x10000 is set by native movement animations. It suppresses a native
 // mode-selection pass, but does not suspend input conversion. Rejecting it
 // here alternates modern/tank inputs and resets the walk on every step.
 if(!readable(actor,0x400)||vm_read32(EXP_PLAYER_PTR-8)!=state||!readable(state+0x1b0c0,0x28)||vm_read8(actor+12)!=1||vm_read8(actor+13)!=0||(pad&0x10)){reset();return pad;}
 // A room text or choice box ("Push which button?") reads the d-pad itself:
 // converting the stick to walk/turn keys leaves only the far direction working.
 if(readable(state,0x1b07c)&&(vm_read32(state+0x70)&0x200)){reset();return pad;}
 const auto axes=cv_modern_axes();if(!(axes&0x10000)){reset();return pad;}
 float x=(int(axes&255)-128)/127.f,y=(128-int((axes>>8)&255))/127.f;bool moving=stick(x,y);const bool analog=moving&&(axes&0x20000);
 if(!moving&&(pad&15)){x=float(bool(pad&8))-float(bool(pad&4));y=float(bool(pad&1))-float(bool(pad&2));moving=x!=0||y!=0;}
 if(!moving){reset();return pad;}
 float rx,rz;
 {
  if(!readable(EXP_CAMERA,0xa4)){reset();return pad;}
  const auto matrix=vm_read32(EXP_CAMERA+0x9c);if(!readable(matrix,64)){reset();return pad;}
  rx=real(matrix);rz=real(matrix+32);if(!std::isfinite(rx+rz)||std::hypot(rx,rz)<.1f||std::hypot(rx,rz)>2){reset();return pad;}
  const auto room=vm_read16(CV_SRT_ROOM);const auto cut=vm_read32(EXP_CAMERA+0x8c)^(vm_read32(EXP_CAMERA+4)<<16);
  const int phase=vm_read8(actor+14);if(phase>13||phase==12)held.reset();
  held.use(room,cut,x,y,rx,rz);
 }
 wanted=target(rx,rz,x,y);const auto d=wrap(wanted-int32_t(vm_read32(actor+32)));
 const auto phase=vm_read8(actor+14);const bool special=phase>13||phase==12;
 auto result=pad&~0x6fu;
 if(special){if(std::fabs(d)<16384)result|=1;}
 else{result|=std::fabs(d)>65536.f*100/360&&!(vm_read32(actor)&0x100000)?(d>0?4:8):1;if(analog&&x*x+y*y>=.49f)result|=0x400;steer=true;}
 const uint16_t amount=uint16_t(std::lround(127*(analog?std::min(1.f,std::hypot(x,y)):1.f)));
 vm_write16(state+0x1b0e0,amount);vm_write16(state+0x1b0e4,amount);
 return result;
}
extern "C" void cv_modern_turn(){
 if(!modern||!steer||vm_read32(EXP_PLAYER_PTR)!=actor||vm_read8(actor+12)!=1||vm_read8(actor+13)!=0||vm_read8(actor+14)>13||vm_read8(actor+14)==12||(vm_read32(actor)&0x100000))return;
 const int32_t yaw=int32_t(vm_read32(actor+32));vm_write32(actor+32,uint32_t(yaw+int(turn(float(yaw),wanted))));
}

extern "C" unsigned cv_title_input(unsigned input){return input&(cv_options::enabled("CV_INPUT_COMFORT")?0xc008u:8u);}
