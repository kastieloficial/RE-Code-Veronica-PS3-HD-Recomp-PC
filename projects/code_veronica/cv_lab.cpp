// Performance lab (measurement only). Does nothing unless CV_LAB=1.
//
// Records the time of every Present during the measured window and the CPU time
// each thread spent in it, and writes both to CV_LAB_OUT (default lab-result.txt).
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#ifdef CV_LAB_PGO_GEN
extern "C" int __llvm_profile_write_file(void);
#endif

extern "C" { extern void (*g_rsx_present_hook)(void); }
volatile LONG g_cv_lab_measuring=0;
extern "C" {volatile long g_cv_lab_loaded=0;}

namespace {
constexpr size_t kMax=1u<<18;
LONGLONG g_ticks[kMax];volatile LONG g_count=0;
LONGLONG g_begin=0;
struct Cpu {uint64_t user=0,kernel=0,cycles=0;std::wstring name;};
std::unordered_map<DWORD,Cpu> g_cpu;

void on_present() {
    if(!g_cv_lab_measuring)return;
    LARGE_INTEGER t;QueryPerformanceCounter(&t);
    const LONG i=InterlockedIncrement(&g_count)-1;
    if(size_t(i)<kMax)g_ticks[i]=t.QuadPart;
}
uint64_t ft(const FILETIME& f){return uint64_t(f.dwLowDateTime)|(uint64_t(f.dwHighDateTime)<<32);}
std::unordered_map<DWORD,Cpu> cpu_now() {
    std::unordered_map<DWORD,Cpu> out;
    using Get=HRESULT(WINAPI*)(HANDLE,PWSTR*);
    static Get get=reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetThreadDescription")));
    const HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if(snap==INVALID_HANDLE_VALUE)return out;
    THREADENTRY32 e{sizeof e};const DWORD pid=GetCurrentProcessId();
    if(Thread32First(snap,&e))do{
        if(e.th32OwnerProcessID!=pid)continue;
        const HANDLE h=OpenThread(THREAD_QUERY_INFORMATION,FALSE,e.th32ThreadID);if(!h)continue;
        FILETIME c,x,k,u;Cpu v;
        if(GetThreadTimes(h,&c,&x,&k,&u)){v.user=ft(u);v.kernel=ft(k);}
        ULONG64 cy=0;if(QueryThreadCycleTime(h,&cy))v.cycles=cy;
        PWSTR text=nullptr;if(get&&SUCCEEDED(get(h,&text))&&text){v.name=text;LocalFree(text);}
        CloseHandle(h);out.emplace(e.th32ThreadID,std::move(v));
    }while(Thread32Next(snap,&e));
    CloseHandle(snap);return out;
}
struct Starter {Starter(){if(const char* e=std::getenv("CV_LAB");e&&*e=='1')g_rsx_present_hook=on_present;}} g_starter;
}

void cv_lab_begin() {
    g_cpu=cpu_now();g_count=0;LARGE_INTEGER t;QueryPerformanceCounter(&t);g_begin=t.QuadPart;
    InterlockedExchange(&g_cv_lab_measuring,1);
}
void cv_lab_end() {
    InterlockedExchange(&g_cv_lab_measuring,0);
    LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);
    auto after=cpu_now();
    const char* path=std::getenv("CV_LAB_OUT");FILE* o=std::fopen(path&&*path?path:"lab-result.txt","wb");if(!o)return;
    std::fprintf(o,"WINDOW %.6f\n",double(t.QuadPart-g_begin)/double(f.QuadPart));
    for(auto& [tid,v]:after){
        const auto it=g_cpu.find(tid);const uint64_t cpu=v.user+v.kernel-(it==g_cpu.end()?0:it->second.user+it->second.kernel);
        const uint64_t cy=v.cycles-(it==g_cpu.end()?0:it->second.cycles);
        if(cy)std::fprintf(o,"THREAD %lu %.4f %.3f %ls\n",tid,double(cpu)/1e7,double(cy)/1e6,v.name.empty()?L"-":v.name.c_str());
    }
    const size_t n=std::min<size_t>(size_t(g_count),kMax);
    for(size_t i=0;i<n;++i)std::fprintf(o,"P %.3f\n",double(g_ticks[i]-g_begin)*1000.0/double(f.QuadPart));
    std::fclose(o);
#ifdef CV_LAB_PGO_GEN
    __llvm_profile_write_file();
#endif
}
#endif
