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
extern uint8_t* vm_base;extern int g_pad_block;void* rsx_win_window();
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
bool focused(){return !g_pad_block&&GetForegroundWindow()==static_cast<HWND>(rsx_win_window());}
void reset(){held.reset();steer=false;}
std::wstring ini(){wchar_t path[32768];GetModuleFileNameW(nullptr,path,32768);return (std::filesystem::path(path).parent_path()/L"cv_launcher.ini").wstring();}
// Optional inventory improvements (both opt-in, off by default, independent):
// - CV_INVENTORY_EDGES: RE3-style side edges on the item grid (+0x5E==1),
//   stopping Left/Right at the left/right columns and on wide 2-cell items
//   instead of wrapping to the adjacent row.
// - CV_FAST_INVENTORY: zero-delay taps on release, 3-frame (~100 ms) debounce
//   on direction switches / diagonal combos, 9-frame initial hold (~300 ms),
//   and fast repeat while holding.
uint32_t fast_inventory_tick(uint32_t pad){
 static uint32_t last_dir=0;
 static uint8_t switch_cd=0;
 const bool fast_inv=cv_options::enabled("CV_FAST_INVENTORY");
 const bool edge_stop=cv_options::enabled("CV_INVENTORY_EDGES");
 if(!fast_inv&&!edge_stop)return pad;
 const uint32_t state=vm_read32(CV_SCENE_SYSTEM);
 if(!readable(state,0x78)||!readable(CV_SCENE_INVENTORY+0x98,2)||!readable(CV_SCENE_INVENTORY+0x5E,0x10)){last_dir=0;switch_cd=0;return pad;}
 const uint32_t tasks=vm_read32(state+0x64)&~vm_read32(state+0x68);
 if(!(tasks&0x200)||!(vm_read32(state+0x70)&8)){last_dir=0;switch_cd=0;return pad;}
 if(switch_cd)--switch_cd;
 if(edge_stop&&vm_read16(CV_SCENE_INVENTORY+0x5E)==1){
  /* +0x6C is the grid cell (even = left column, odd = right), which stays
   * accurate even with 2-cell weapons (Ingram pair, launcher) in the grid. */
  const uint32_t cell=vm_read32(CV_SCENE_INVENTORY+0x6C);
  if((pad&8u)&&(cell&1u))pad&=~8u;      // right column: no wrap to the next row
  if((pad&4u)&&!(cell&1u))pad&=~4u;     // left column: no wrap to the row above
  /* A wide weapon fills its whole row, so Left/Right both stay on that row. */
  if((pad&0xCu)&&cell>=2){
   const auto inv=cv_items::read();
   if(inv.valid){
    const int row=int(cell-2)/2;
    for(const auto& c:cv_items::layout(inv))
     if(c.kind==cv_items::Cell::ITEM&&c.span==2&&c.row==row){pad&=~0xCu;break;}
   }
  }
 }
 if(!fast_inv)return pad;
 const uint32_t dir=pad&0xFu;
 if(!dir){
  if(last_dir){
   vm_write8(CV_SCENE_INVENTORY+0x98,0);
   vm_write8(CV_SCENE_INVENTORY+0x99,0);
  }
  last_dir=0;
  return pad;
 }
 const uint32_t added=dir&~last_dir;
 if(last_dir&&added&&!switch_cd){
  vm_write8(CV_SCENE_INVENTORY+0x98,0);
  vm_write8(CV_SCENE_INVENTORY+0x99,0);
  switch_cd=3;
 }
 last_dir=dir;
 const uint8_t init=vm_read8(CV_SCENE_INVENTORY+0x98);
 const uint8_t rep=vm_read8(CV_SCENE_INVENTORY+0x99);
 if(init>=9&&init<11){
  vm_write8(CV_SCENE_INVENTORY+0x98,11);
  vm_write8(CV_SCENE_INVENTORY+0x99,3);
 }else if(init>=11&&rep>=2&&rep<3){
  vm_write8(CV_SCENE_INVENTORY+0x99,3);   // fast repeat while deliberately holding
 }
 return pad;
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
#ifndef CV_DISTRIBUTION
void briefcase_diag_tick(uint32_t pad){
 static int en=-1;
 if(en<0){const char* e=std::getenv("CV_BRIEFCASE_DIAG");en=(e&&*e&&*e!='0')?1:0;}
 if(!en)return;
 static FILE* fp=nullptr;
 static uint64_t t0=0;
 static uint32_t tick=0;
 if(!fp){
  fp=std::fopen("briefcase-diag.txt","a");
  if(!fp)return;
  t0=GetTickCount64();
  const char* fi=std::getenv("CV_FAST_INVENTORY");
  const char* f60=std::getenv("CV_FPS_TEST_60");
  const char* ds=std::getenv("CV_FAST_DOOR_MODE");
  const char* hd=std::getenv("CV_HOLD_DOOR");
  const char* vf=std::getenv("RSX_GPU_VFETCH");
  std::fprintf(fp,"\n=== BRIEFCASE-DIAG START title=%s fast_inv=%s fps60=%s door_skip=%s hold_door=%s vfetch=%s ===\n",
               CV_TITLE_ID,fi?fi:"0",f60?f60:"0",ds?ds:"0",hd?hd:"0",vf?vf:"0");
  std::fflush(fp);
 }
 ++tick;
 const uint32_t state=vm_read32(CV_SCENE_SYSTEM);
 if(!readable(state,0x9C))return;
 const int st=int((int8_t)vm_read8(state+0x95));
 const int rm=int(vm_read8(state+0x96));
 const int sub=int(vm_read8(state+0x97));
 const uint32_t f50=vm_read32(state+0x50);
 const uint32_t tasks=vm_read32(state+0x64);
 const uint32_t blocked=vm_read32(state+0x68);
 const uint32_t f70=vm_read32(state+0x70);
 const uint32_t f74=vm_read32(state+0x74);
 uint32_t inv0=0,inv4=0,inv44=0,inv54=0;
 uint8_t i98=0,i99=0;
 if(readable(CV_SCENE_INVENTORY,0xA0)){
  inv0=vm_read32(CV_SCENE_INVENTORY+0x00);
  inv4=vm_read32(CV_SCENE_INVENTORY+0x04);
  inv44=vm_read32(CV_SCENE_INVENTORY+0x44);
  inv54=vm_read32(CV_SCENE_INVENTORY+0x54);
  i98=vm_read8(CV_SCENE_INVENTORY+0x98);
  i99=vm_read8(CV_SCENE_INVENTORY+0x99);
 }
 static bool f9_was=false;
 const bool f9_now=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
 const bool f9_edge=f9_now&&!f9_was;
 f9_was=f9_now;
 static int p_st=-999,p_rm=-1,p_sub=-1;
 static uint32_t p_f50=~0u,p_t=~0u,p_b=~0u,p_f70=~0u,p_f74=~0u,p_i0=~0u,p_i4=~0u,p_i44=~0u,p_i54=~0u,p_pad=~0u;
 static uint8_t p_98=0xFF,p_99=0xFF;
 const bool changed=(st!=p_st||rm!=p_rm||sub!=p_sub||f50!=p_f50||tasks!=p_t||blocked!=p_b||
                     f70!=p_f70||f74!=p_f74||inv0!=p_i0||inv4!=p_i4||inv44!=p_i44||inv54!=p_i54||
                     i98!=p_98||i99!=p_99||pad!=p_pad);
 if(f9_edge){
  std::fprintf(fp,"[t=%llu #%u] === F9 MARK === st=%d rm=%d sub=%d\n",
               (unsigned long long)(GetTickCount64()-t0),tick,st,rm,sub);
  std::fflush(fp);
 }
 if(changed){
  p_st=st;p_rm=rm;p_sub=sub;p_f50=f50;p_t=tasks;p_b=blocked;p_f70=f70;p_f74=f74;
  p_i0=inv0;p_i4=inv4;p_i44=inv44;p_i54=inv54;p_98=i98;p_99=i99;p_pad=pad;
  std::fprintf(fp,"[t=%llu #%u] st=%d rm=%d sub=%d pad=%04X act=%08X (t=%08X b=%08X) f50=%08X f70=%08X f74=%08X inv=[%08X %08X sel=%08X/%08X rep=%u/%u]\n",
               (unsigned long long)(GetTickCount64()-t0),tick,st,rm,sub,pad&0xFFFFu,
               tasks&~blocked,tasks,blocked,f50,f70,f74,inv0,inv4,inv44,inv54,i98,i99);
  std::fflush(fp);
 }
}
#endif
extern "C" uint32_t cv_controls_input(uint32_t pad){
 if(g_hold_door_release_frames.exchange(0,std::memory_order_relaxed)>0)pad&=~0x0200u;
 pad=fast_inventory_tick(pad);
#ifndef CV_DISTRIBUTION
 audio_diag_tick();   // dev: CV_AUDIO_LOG room/sound states and F9 marks
 briefcase_diag_tick(pad);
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

extern "C" unsigned cv_title_input(unsigned input){
 return input&(cv_options::enabled("CV_INPUT_COMFORT")?0xc008u:8u);
}
