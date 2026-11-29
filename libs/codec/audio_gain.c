#include "audio_gain.h"
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
static atomic_int streamed_volume=100,effects_volume=100,voice_volume=100;
static int clamp(int v){return v<0?0:v>100?100:v;}
void ps3_audio_gain_set(int streamed,int effects){atomic_store_explicit(&streamed_volume,clamp(streamed),memory_order_relaxed);atomic_store_explicit(&effects_volume,clamp(effects),memory_order_relaxed);}
void ps3_audio_gain_set_voice(int voice){atomic_store_explicit(&voice_volume,clamp(voice),memory_order_relaxed);}
int ps3_audio_gain_percent(int channel){return atomic_load_explicit(channel==2?&voice_volume:channel?&effects_volume:&streamed_volume,memory_order_relaxed);}
void ps3_audio_gain_s16be(uint8_t* pcm,unsigned samples,int percent){
    percent=clamp(percent);if(percent==100)return;
    for(unsigned i=0;i<samples;i++){int v=(int16_t)((unsigned)pcm[i*2]<<8|pcm[i*2+1]);v=v*percent/100;pcm[i*2]=(uint8_t)((uint16_t)v>>8);pcm[i*2+1]=(uint8_t)v;}
}

/* Recently read ranges of guest memory from files under sound/, newest wins. */
#define TRACK_MAX 256
typedef struct {uint32_t begin,end;int voice;} TrackRange;
static TrackRange ranges[TRACK_MAX];
static unsigned next_range;
static atomic_flag range_lock=ATOMIC_FLAG_INIT;
static void lock(void){while(atomic_flag_test_and_set_explicit(&range_lock,memory_order_acquire)){}}
static void unlock(void){atomic_flag_clear_explicit(&range_lock,memory_order_release);}
int ps3_audio_log_enabled(void){
    static int state=-1;
    if(state<0){
        const char* e=getenv("CV_AUDIO_LOG");
        const char* f=getenv("CV_AUDIO_LOG_FILE");
        state=(e&&e[0]=='1')||(f&&f[0]!=0);
    }
    return state;
}
static atomic_flag log_lock=ATOMIC_FLAG_INIT;
void ps3_audio_logf(const char* fmt, ...){
    if(!ps3_audio_log_enabled())return;
    char body[1024];
    va_list ap;va_start(ap,fmt);vsnprintf(body,sizeof body,fmt,ap);va_end(ap);
    char line[1100];
#ifdef _WIN32
    static ULONGLONG t0=0;
    const ULONGLONG now=GetTickCount64();
    if(!t0)t0=now;
    snprintf(line,sizeof line,"[+%7.2fs] %s\n",(now-t0)/1000.0,body);
#else
    snprintf(line,sizeof line,"%s\n",body);
#endif
    while(atomic_flag_test_and_set_explicit(&log_lock,memory_order_acquire)){}
    fputs(line,stderr);
    fflush(stderr);
    static FILE* log_fp=(FILE*)-1;
    if(log_fp==(FILE*)-1){
        const char* path=getenv("CV_AUDIO_LOG_FILE");
        log_fp=(path&&path[0])?fopen(path,"a"):NULL;
    }
    if(log_fp){fputs(line,log_fp);fflush(log_fp);}
    atomic_flag_clear_explicit(&log_lock,memory_order_release);
}
/* 1 when path contains `part` (case-insensitive, '\' counts as '/'). */
static int has_part(const char* path,const char* part){
    for(const char* p=path;*p;p++){
        const char* a=p;const char* b=part;
        while(*a&&*b){
            char x=*a==92?'/':*a,y=*b;
            if(x>='A'&&x<='Z')x=(char)(x+32);
            if(x!=y)break;
            a++;b++;
        }
        if(!*b)return 1;
    }
    return 0;
}
static atomic_uint sound_reinits;
unsigned ps3_audio_sound_reinit_count(void){return atomic_load_explicit(&sound_reinits,memory_order_acquire);}
void ps3_audio_track_read(const char* path,uint32_t guest_addr,uint64_t bytes){
    if(!path||!bytes||!has_part(path,"sound/"))return;
    /* The sound manager file: the game is (re)initialising its whole sound system (boot, disc swap, title). */
    if(has_part(path,"bio_cv_cvdsman_disc")&&bytes>16)atomic_fetch_add_explicit(&sound_reinits,1,memory_order_release);
    if(bytes>0xFFFFFFFFull-guest_addr)bytes=0xFFFFFFFFull-guest_addr;
    const int voice=has_part(path,"sound/voice");
    lock();
    ranges[next_range%TRACK_MAX]=(TrackRange){guest_addr,guest_addr+(uint32_t)bytes,voice};
    next_range++;
    unlock();
    if(ps3_audio_log_enabled()){
        static atomic_int lines;
        if(atomic_fetch_add(&lines,1)<50000)
            ps3_audio_logf("[audio] read %s ea=0x%08X bytes=%llu class=%s",path,guest_addr,(unsigned long long)bytes,voice?"voice":"music");
    }
}
int ps3_audio_is_voice(uint32_t guest_addr){
    int voice=0;
    lock();
    const unsigned count=next_range<TRACK_MAX?next_range:TRACK_MAX;
    for(unsigned n=1;n<=count;n++){
        const TrackRange* r=&ranges[(next_range-n)%TRACK_MAX];
        if(guest_addr>=r->begin&&guest_addr<r->end){voice=r->voice;break;}
    }
    unlock();
    return voice;
}

/* ---- content fingerprints of the voice files ---- */
#define INDEX_MAX 8192
static uint64_t index_set[INDEX_MAX];
static unsigned index_count;
static int index_sorted;
static atomic_int index_state;   /* 0 not built, 1 building, 2 ready */
uint64_t ps3_audio_fingerprint(const uint8_t* riff,uint32_t bytes){
    if(!riff||bytes<PS3_AUDIO_FP_BYTES||memcmp(riff,"RIFF",4)||memcmp(riff+8,"WAVE",4))return 0;
    uint64_t h=1469598103934665603ull;
    for(uint32_t i=0;i<PS3_AUDIO_FP_BYTES;i++){h^=riff[i];h*=1099511628211ull;}
    return h?h:1;
}
static int cmp64(const void* a,const void* b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return x<y?-1:x>y;}
void ps3_audio_voice_index_add(uint64_t fp){
    if(!fp||index_count>=INDEX_MAX)return;
    index_set[index_count++]=fp;index_sorted=0;
}
static void index_sort(void){
    if(index_sorted)return;
    qsort(index_set,index_count,sizeof index_set[0],cmp64);
    unsigned out=0;
    for(unsigned i=0;i<index_count;i++)if(!out||index_set[i]!=index_set[out-1])index_set[out++]=index_set[i];
    index_count=out;index_sorted=1;
}
#ifdef _WIN32
static void scan_dir(const char* dir,int depth,unsigned* files){
    char pattern[1100];snprintf(pattern,sizeof pattern,"%s/*",dir);
    WIN32_FIND_DATAA fd;HANDLE h=FindFirstFileA(pattern,&fd);
    if(h==INVALID_HANDLE_VALUE)return;
    do{
        if(fd.cFileName[0]=='.'&&(!fd.cFileName[1]||(fd.cFileName[1]=='.'&&!fd.cFileName[2])))continue;
        char path[1100];snprintf(path,sizeof path,"%s/%s",dir,fd.cFileName);
        if(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){if(depth<3)scan_dir(path,depth+1,files);continue;}
        const size_t n=strlen(fd.cFileName);
        if(n<4||_stricmp(fd.cFileName+n-4,".at3"))continue;
        FILE* f=fopen(path,"rb");if(!f)continue;
        uint8_t head[0x10+PS3_AUDIO_FP_BYTES];const size_t got=fread(head,1,sizeof head,f);fclose(f);
        (*files)++;
        /* A 0x10-byte SFH header precedes the RIFF in the disc files; accept a bare RIFF too. */
        uint64_t fp=got>=sizeof head?ps3_audio_fingerprint(head+0x10,PS3_AUDIO_FP_BYTES):0;
        if(!fp&&got>=PS3_AUDIO_FP_BYTES)fp=ps3_audio_fingerprint(head,PS3_AUDIO_FP_BYTES);
        ps3_audio_voice_index_add(fp);
    }while(FindNextFileA(h,&fd));
    FindClose(h);
}
#endif
void ps3_audio_voice_index_build(void){
    int expected=0;
    if(!atomic_compare_exchange_strong(&index_state,&expected,1)){
        while(atomic_load(&index_state)!=2){}   /* another thread is building */
        return;
    }
#ifdef _WIN32
    const char* root=getenv("PS3_VFS_ROOT");
    unsigned files=0;
    if(root&&*root){
        static const char* const tails[]={"/USRDIR/BHCV/nativePS3/sound/voice","/PS3_GAME/USRDIR/BHCV/nativePS3/sound/voice"};
        for(int t=0;t<2&&!files;t++){
            char dir[1100];snprintf(dir,sizeof dir,"%s%s",root,tails[t]);
            scan_dir(dir,0,&files);
        }
    }
    if(!root||!*root){atomic_store(&index_state,0);return;}   /* game folder not known yet: try again later */
    index_sort();
    if(ps3_audio_log_enabled())
        fprintf(stderr,"[audio] voice index: %u voice files read, %u distinct fingerprints (root=%s)\n",files,index_count,root?root:"(PS3_VFS_ROOT not set)");
#else
    index_sort();
#endif
    atomic_store(&index_state,2);
}
unsigned ps3_audio_voice_index_count(void){return atomic_load(&index_state)==2?index_count:0;}
int ps3_audio_is_voice_content(const uint8_t* riff,uint32_t bytes,uint64_t* fingerprint){
    const uint64_t fp=ps3_audio_fingerprint(riff,bytes);
    if(fingerprint)*fingerprint=fp;
    if(!fp)return 0;
    if(atomic_load(&index_state)!=2)ps3_audio_voice_index_build();
    if(!index_sorted)return 0;
    return bsearch(&fp,index_set,index_count,sizeof index_set[0],cmp64)!=NULL;
}
