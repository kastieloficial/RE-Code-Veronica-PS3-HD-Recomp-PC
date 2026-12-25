// Hotspot sampler (measurement only). Off unless CV_HOTSPOT=1.
//
// Every few milliseconds it looks at where each thread of this process is
// executing (the instruction pointer), one thread at a time, and counts it.
// Every 5 s it rewrites hotspots-<pid>.txt in the working directory with, per
// thread: how much of the time it was busy and how much it was waiting, and
// the hottest instruction addresses. tools/analisar_hotspots.py turns the
// addresses into function names using the PDB.
//
// Nothing here touches the game: the sampler never allocates or takes a lock
// while a thread is suspended, and it does nothing at all without the env var.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

extern volatile LONG g_cv_lab_measuring;
namespace {
constexpr size_t kSlots=16384;            // power of two, per thread
constexpr size_t kMaxThreads=256;

struct Slot {uint64_t rip;uint32_t count;uint32_t pad;};
constexpr size_t kWaitSlots=2048;
// Who called the wait: up to three return addresses inside the game
// executable, nearest first (found by reading the suspended thread's stack).
struct WaitSlot {uint64_t a,b,c;uint32_t count;uint32_t pad;};
struct ThreadInfo {
    DWORD tid=0;
    HANDLE handle=nullptr;
    Slot* table=nullptr;                  // kSlots entries, VirtualAlloc'd
    WaitSlot* waits=nullptr;              // kWaitSlots entries
    uint64_t samples=0,overflow=0;
};
ThreadInfo g_threads[kMaxThreads];
size_t g_thread_count=0;

HMODULE module_of(uint64_t address,std::wstring* path) {
    HMODULE module=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(address),&module)||!module)return nullptr;
    if(path) {
        wchar_t buffer[MAX_PATH]={};
        GetModuleFileNameW(module,buffer,MAX_PATH);
        const wchar_t* slash=wcsrchr(buffer,L'\\');
        *path=slash?slash+1:buffer;
    }
    return module;
}

void refresh_threads() {
    const HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if(snapshot==INVALID_HANDLE_VALUE)return;
    const DWORD pid=GetCurrentProcessId(),self=GetCurrentThreadId();
    THREADENTRY32 entry{sizeof entry};
    if(Thread32First(snapshot,&entry)) do {
        if(entry.th32OwnerProcessID!=pid||entry.th32ThreadID==self)continue;
        bool known=false;
        for(size_t i=0;i<g_thread_count;++i)if(g_threads[i].tid==entry.th32ThreadID){known=true;break;}
        if(known||g_thread_count>=kMaxThreads)continue;
        const HANDLE handle=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ThreadID);
        if(!handle)continue;
        Slot* table=static_cast<Slot*>(VirtualAlloc(nullptr,kSlots*sizeof(Slot),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
        WaitSlot* waits=static_cast<WaitSlot*>(VirtualAlloc(nullptr,kWaitSlots*sizeof(WaitSlot),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
        if(!table||!waits){if(table)VirtualFree(table,0,MEM_RELEASE);if(waits)VirtualFree(waits,0,MEM_RELEASE);CloseHandle(handle);continue;}
        ThreadInfo& t=g_threads[g_thread_count];
        t.tid=entry.th32ThreadID;t.handle=handle;t.table=table;t.waits=waits;t.samples=t.overflow=0;
        ++g_thread_count;
    } while(Thread32Next(snapshot,&entry));
    CloseHandle(snapshot);
}

void record(ThreadInfo& t,uint64_t rip) {
    ++t.samples;
    size_t index=size_t((rip*0x9E3779B97F4A7C15ull)>>50)&(kSlots-1);
    for(size_t probe=0;probe<64;++probe,index=(index+1)&(kSlots-1)) {
        Slot& s=t.table[index];
        if(s.count==0){s.rip=rip;s.count=1;return;}
        if(s.rip==rip){++s.count;return;}
    }
    ++t.overflow;
}

struct Range {uint64_t lo=0,hi=0;};
Range g_code[8];size_t g_code_count=0;        // executable sections of the game exe
Range g_wait[4];size_t g_wait_count=0;        // ntdll / win32u / KERNELBASE / kernel32
uint64_t g_exe_base=0;

Range image_range(HMODULE module) {
    Range r;
    if(!module)return r;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const char*>(module)+dos->e_lfanew);
    r.lo=reinterpret_cast<uint64_t>(module);r.hi=r.lo+nt->OptionalHeader.SizeOfImage;
    return r;
}
void init_ranges() {
    const HMODULE exe=GetModuleHandleW(nullptr);
    g_exe_base=reinterpret_cast<uint64_t>(exe);
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const char*>(exe)+dos->e_lfanew);
    const IMAGE_SECTION_HEADER* section=IMAGE_FIRST_SECTION(nt);
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections&&g_code_count<8;++i)
        if(section[i].Characteristics&IMAGE_SCN_MEM_EXECUTE)
            g_code[g_code_count++]={g_exe_base+section[i].VirtualAddress,g_exe_base+section[i].VirtualAddress+section[i].Misc.VirtualSize};
    for(const wchar_t* name:{L"ntdll.dll",L"win32u.dll",L"KERNELBASE.dll",L"kernel32.dll"}) {
        const Range r=image_range(GetModuleHandleW(name));
        if(r.lo&&g_wait_count<4)g_wait[g_wait_count++]=r;
    }
}
bool in_waits(uint64_t address) {
    for(size_t i=0;i<g_wait_count;++i)if(address>=g_wait[i].lo&&address<g_wait[i].hi)return true;
    return false;
}
bool in_code(uint64_t address) {
    for(size_t i=0;i<g_code_count;++i)if(address>=g_code[i].lo+6&&address<g_code[i].hi)return true;
    return false;
}
// A return address is the byte after a call instruction.
bool after_call(uint64_t address) {
    const uint8_t* p=reinterpret_cast<const uint8_t*>(address);
    if(p[-5]==0xE8)return true;                                   // call rel32
    if(p[-6]==0xFF&&p[-5]==0x15)return true;                      // call [rip+disp32]
    if(p[-2]==0xFF&&(p[-1]&0xF8)==0xD0)return true;               // call reg
    if(p[-3]==0xFF&&(p[-2]&0xF8)==0x50)return true;               // call [reg+disp8]
    if(p[-6]==0xFF&&(p[-5]&0xF8)==0x90)return true;               // call [reg+disp32]
    return false;
}

constexpr size_t kStackBytes=2048;

// One thread at a time: suspend, read RIP and a copy of the top of its stack,
// resume, and only then do anything else, so no thread is ever held while the
// sampler needs a lock. ReadProcessMemory fails cleanly instead of faulting.
bool sample_one(ThreadInfo& t,uint64_t* rip,uint64_t* stack,size_t* stack_qwords) {
    if(SuspendThread(t.handle)==DWORD(-1))return false;
    CONTEXT context{};context.ContextFlags=CONTEXT_CONTROL;
    const BOOL ok=GetThreadContext(t.handle,&context);
    SIZE_T got=0;
    if(ok&&!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(context.Rsp),stack,kStackBytes,&got))got=0;
    ResumeThread(t.handle);
    if(!ok)return false;
    *rip=context.Rip;
    *stack_qwords=got/8;
    return true;
}

void record_wait(ThreadInfo& t,const uint64_t* stack,size_t qwords) {
    uint64_t chain[3]={0,0,0};size_t n=0;
    for(size_t i=0;i<qwords&&n<3;++i) {
        const uint64_t v=stack[i];
        if(in_code(v)&&after_call(v)&&(n==0||chain[n-1]!=v))chain[n++]=v-g_exe_base;
    }
    if(!n)return;
    size_t index=size_t(((chain[0]*0x9E3779B97F4A7C15ull)^(chain[1]*0xC2B2AE3D27D4EB4Full)^(chain[2]*0x165667B19E3779F9ull))>>52)&(kWaitSlots-1);
    for(size_t probe=0;probe<32;++probe,index=(index+1)&(kWaitSlots-1)) {
        WaitSlot& w=t.waits[index];
        if(w.count==0){w.a=chain[0];w.b=chain[1];w.c=chain[2];w.count=1;return;}
        if(w.a==chain[0]&&w.b==chain[1]&&w.c==chain[2]){++w.count;return;}
    }
}

std::wstring thread_name(const ThreadInfo& t) {
    using Get=HRESULT(WINAPI*)(HANDLE,PWSTR*);
    static Get get=reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetThreadDescription")));
    if(!get)return L"";
    PWSTR text=nullptr;
    if(FAILED(get(t.handle,&text))||!text)return L"";
    std::wstring name=text;LocalFree(text);
    return name;
}

bool is_wait_module(const std::wstring& name) {
    return _wcsicmp(name.c_str(),L"ntdll.dll")==0||_wcsicmp(name.c_str(),L"win32u.dll")==0||
           _wcsicmp(name.c_str(),L"KERNELBASE.dll")==0||_wcsicmp(name.c_str(),L"kernel32.dll")==0;
}

void write_report(double seconds,unsigned rounds) {
    // One file per process: the launcher starts again after the game closes
    // and must not overwrite the game's report.
    char name[64];
    std::snprintf(name,sizeof name,"hotspots-%lu.txt",static_cast<unsigned long>(GetCurrentProcessId()));
    FILE* file=std::fopen(name,"wb");
    if(!file)return;
    std::fprintf(file,"# CV_HOTSPOT report: %.1f s sampled, %u rounds (every thread sampled once per round)\n",seconds,rounds);
    std::fprintf(file,"# T tid name samples busy%% waiting%%   |   M tid module samples   |   H tid module rva_hex samples   |   W tid rva1 rva2 rva3 samples (who called the wait, in the game exe)\n");
    for(size_t i=0;i<g_thread_count;++i) {
        ThreadInfo& t=g_threads[i];
        if(!t.samples)continue;
        // group by module, and count waiting (inside the Windows kernel libraries)
        struct ModuleCount {std::wstring name;uint64_t count;};
        std::vector<ModuleCount> modules;
        struct Hot {uint64_t rip;uint32_t count;std::wstring module;uint64_t rva;};
        std::vector<Hot> hot;
        uint64_t waiting=0;
        for(size_t k=0;k<kSlots;++k) {
            const Slot& s=t.table[k];
            if(!s.count)continue;
            std::wstring path;
            HMODULE base=module_of(s.rip,&path);
            if(!base)path=L"(sem modulo)";
            bool found=false;
            for(auto& m:modules)if(m.name==path){m.count+=s.count;found=true;break;}
            if(!found)modules.push_back({path,s.count});
            if(is_wait_module(path)){waiting+=s.count;continue;}
            hot.push_back({s.rip,s.count,path,base?s.rip-reinterpret_cast<uint64_t>(base):s.rip});
        }
        const std::wstring name=thread_name(t);
        const double total=double(t.samples);
        std::fprintf(file,"T %lu %ls samples=%llu busy=%.1f waiting=%.1f\n",t.tid,name.empty()?L"-":name.c_str(),
                     (unsigned long long)t.samples,100.0*(total-double(waiting))/total,100.0*double(waiting)/total);
        std::sort(modules.begin(),modules.end(),[](const ModuleCount& a,const ModuleCount& b){return a.count>b.count;});
        for(size_t k=0;k<modules.size()&&k<6;++k)
            std::fprintf(file,"M %lu %ls %llu\n",t.tid,modules[k].name.c_str(),(unsigned long long)modules[k].count);
        std::sort(hot.begin(),hot.end(),[](const Hot& a,const Hot& b){return a.count>b.count;});
        for(size_t k=0;k<hot.size()&&k<400;++k)
            std::fprintf(file,"H %lu %ls %llx %u\n",t.tid,hot[k].module.c_str(),(unsigned long long)hot[k].rva,hot[k].count);
        std::vector<WaitSlot> waits;
        for(size_t k=0;k<kWaitSlots;++k)if(t.waits[k].count)waits.push_back(t.waits[k]);
        std::sort(waits.begin(),waits.end(),[](const WaitSlot& a,const WaitSlot& b){return a.count>b.count;});
        for(size_t k=0;k<waits.size()&&k<60;++k)
            std::fprintf(file,"W %lu %llx %llx %llx %u\n",t.tid,(unsigned long long)waits[k].a,(unsigned long long)waits[k].b,
                         (unsigned long long)waits[k].c,waits[k].count);
    }
    std::fclose(file);
}

DWORD WINAPI sampler(LPVOID) {
    const char* ms_text=std::getenv("CV_HOTSPOT_MS");
    const int pause=ms_text&&std::atoi(ms_text)>0?std::atoi(ms_text):4;
    init_ranges();
    if(const char* lab=std::getenv("CV_LAB");lab&&*lab=='1')while(!g_cv_lab_measuring)Sleep(20);   // the lab samples only the measured window
    LARGE_INTEGER frequency,start,last_refresh,last_report,now;
    QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);
    last_refresh=last_report=start;
    unsigned rounds=0;
    for(;;) {
        QueryPerformanceCounter(&now);
        if(now.QuadPart-last_refresh.QuadPart>frequency.QuadPart) {refresh_threads();last_refresh=now;}
        for(size_t i=0;i<g_thread_count;++i) {
            uint64_t rip=0,stack[kStackBytes/8];size_t qwords=0;
            if(!sample_one(g_threads[i],&rip,stack,&qwords))continue;
            record(g_threads[i],rip);
            if(in_waits(rip))record_wait(g_threads[i],stack,qwords);
        }
        ++rounds;
        QueryPerformanceCounter(&now);
        if(now.QuadPart-last_report.QuadPart>5*frequency.QuadPart) {
            write_report(double(now.QuadPart-start.QuadPart)/double(frequency.QuadPart),rounds);
            last_report=now;
        }
        Sleep(pause);
    }
}

struct Starter {
    Starter() {
        const char* on=std::getenv("CV_HOTSPOT");
        if(!on||std::strcmp(on,"1")!=0)return;
        std::fprintf(stderr,"[HOTSPOT] sampler on: hotspots-<pid>.txt is rewritten every 5 s (measurement only; the frame rate is lower while it runs)\n");
        CreateThread(nullptr,0,sampler,nullptr,0,nullptr);
    }
} g_starter;
}  // namespace
#endif
