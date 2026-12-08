// Sound-effect request log (diagnostic, off by default). With CV_SE_LOG=1 every
// call into the game's SE request functions is written to se-log.txt beside the
// exe: wrapper, arguments, the request block and three return addresses. F9
// writes a mark line, so a sound heard in game can be matched to its request.
// Used to find the player's hurt/bite/fire voices for the CJ bonus voice set.
#include "ppu_recomp.h"
#include "cv_version.h"
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

extern "C" uint8_t* vm_base;

/* Per region: the generic SE wrappers (by id, positional, actor) and the two
 * request functions they end in. EU names are canonical; JP/US bodies were
 * matched to the EU ones by instruction shape. SE_VOICE plays a sound by id
 * (r3 = bank<<8|number); 0x402/0x403 are the player's pain voice, which the CJ
 * appearance replaces (cv_cj_voice.cpp). */
#if defined(CV_REGION_JP)
#define SE_FN(X) X(00195928) X(001985BC) X(00195A64) X(00195D18) X(00194CCC) X(00197FC8) X(001952D4) X(001DB3B0) X(001DB828)
#elif defined(CV_REGION_US)
#define SE_FN(X) X(00195968) X(001985FC) X(00195AA4) X(00195D58) X(00194D0C) X(00198008) X(00195314) X(001DB230) X(001DB6A8)
#else
#define SE_FN(X) X(00197308) X(00199F9C) X(00197444) X(001976F8) X(001966AC) X(001999A8) X(00196CB4) X(001DD050) X(001DD4C8)
#endif
#if defined(CV_REGION_JP)
#define SE_VOICE 00195308
#elif defined(CV_REGION_US)
#define SE_VOICE 00195348
#else
#define SE_VOICE 00196CE8
#endif

namespace {
bool enabled(){
 static const bool on=[]{char v[8]{};return GetEnvironmentVariableA("CV_SE_LOG",v,sizeof v)&&v[0]=='1';}();
 return on;
}
bool readable(uint32_t a,unsigned n){
 MEMORY_BASIC_INFORMATION m{};
 return vm_base&&a>=0x10000&&uint64_t(a)+n<=0x100000000ull&&VirtualQuery(vm_base+a,&m,sizeof m)&&m.State==MEM_COMMIT&&
        !(m.Protect&(PAGE_NOACCESS|PAGE_GUARD))&&uintptr_t(vm_base)+uint64_t(a)+n<=uintptr_t(m.BaseAddress)+m.RegionSize;
}
uint64_t r64(uint32_t a){return readable(a,8)?vm_read64(a):0;}
std::mutex lock;
FILE* out(){
 static FILE* f=[]{
  wchar_t exe[32768]{};DWORD n=GetModuleFileNameW(nullptr,exe,32768);
  std::wstring path(exe,n);path=path.substr(0,path.find_last_of(L"\\/")+1)+L"se-log.txt";
  FILE* file=_wfopen(path.c_str(),L"w");
  if(file)std::fprintf(file,"# CV SE log (%s). Columns: time fn char room | r3..r8 | lr lr2 lr3 | block[r3..+0x20]\n",CV_TITLE_ID);
  return file;
 }();
 return f;
}
double now(){static const ULONGLONG t0=GetTickCount64();return (GetTickCount64()-t0)/1000.0;}
void log(const char* fn,const ppu_context* ctx){
 std::lock_guard<std::mutex> guard(lock);
 FILE* f=out();if(!f)return;
 static bool f9=false;static unsigned marks=0;
 const bool down=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
 if(down&&!f9)std::fprintf(f,"%9.2f ===== F9 MARK #%u =====\n",now(),++marks);
 f9=down;
 const uint32_t sp=uint32_t(ctx->gpr[1]);const uint32_t sp2=uint32_t(r64(sp)),sp3=uint32_t(r64(sp2));
 const unsigned ch=readable(CV_SRT_CHARACTER,1)?vm_read8(CV_SRT_CHARACTER):255;
 const unsigned room=readable(CV_SRT_ROOM,2)?vm_read16(CV_SRT_ROOM):0xffff;
 std::fprintf(f,"%9.2f %s ch=%u rm=%04X | %08X %08X %08X %08X %08X %08X | lr=%08X %08X %08X |",now(),fn,ch,room,
  uint32_t(ctx->gpr[3]),uint32_t(ctx->gpr[4]),uint32_t(ctx->gpr[5]),uint32_t(ctx->gpr[6]),uint32_t(ctx->gpr[7]),uint32_t(ctx->gpr[8]),
  uint32_t(ctx->lr),uint32_t(r64(sp2+0x10)),uint32_t(r64(sp3+0x10)));
 const uint32_t block=uint32_t(ctx->gpr[3]);
 if(readable(block,0x20))for(unsigned i=0;i<0x20;i++)std::fprintf(f,"%s%02X",i%4?"":" ",vm_read8(block+i));
 std::fputc('\n',f);std::fflush(f);
}
}

#define SE_DECLARE(a) void cv_original_##a(ppu_context*);
SE_FN(SE_DECLARE)
#define SE_HOOK(a) void func_##a(ppu_context* ctx){if(enabled())log(#a,ctx);cv_original_##a(ctx);}
SE_FN(SE_HOOK)

bool cv_cj_voice(const ppu_context* ctx);
#define SE_PASTE(a,b) a##b
#define SE_NAME(a,b) SE_PASTE(a,b)
#define SE_STR2(a) #a
#define SE_STR(a) SE_STR2(a)
void SE_NAME(cv_original_,SE_VOICE)(ppu_context*);
void SE_NAME(func_,SE_VOICE)(ppu_context* ctx){
 if(enabled())log(SE_STR(SE_VOICE),ctx);
 if(!cv_cj_voice(ctx))SE_NAME(cv_original_,SE_VOICE)(ctx);
}
