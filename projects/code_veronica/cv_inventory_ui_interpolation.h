#pragma once
#include "cv_scene_region.h"
#include "cv_version.h"
#include <vector>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <map>
#include <unordered_map>

// Region-mapped inventory interpolation. Native sprite constructors produce
// packets identified by CV_SCENE_SPRITE_VTABLE: +4 float4 positions, +8 RGBA words, +C vertex count,
// +38 integer texture coordinates. 00015AFC enqueues them in these lists.
// Borrow only drawing arrays, exactly as cv_item_interpolation does for meshes.
// No task, animation timer, input, inventory item or game state is advanced.
namespace cv_inventory_ui {
using DrawRole=std::array<uint32_t,6>;
using DrawId=std::array<uint32_t,7>;
inline std::unordered_map<uint32_t,DrawId> draw_ids;
inline std::map<DrawRole,uint32_t> draw_counts;
inline void begin(){draw_ids.clear();draw_counts.clear();}
inline void record(uint32_t command,const DrawRole& role){
    DrawId id{};std::copy(role.begin(),role.end(),id.begin());id[6]=draw_counts[role]++;draw_ids[command]=id;
}
struct Sprite {
    DrawId id{};
    uint32_t key=0,command=0,positions=0,colors=0,uv=0,count=0;
    std::array<uint32_t,6> state{};
    std::vector<uint32_t> xyzw,rgba,tex;
    int previous=-1;
};
// Any inventory slot change (equip, combine, use, discard, item box transfer)
// shifts sprite draw order even when tab and cursor stay the same. Hash all 16
// inventory words for the active character so that boundary cuts cleanly.
using Selection=std::array<uint32_t,4>;
inline Selection selection_state(){
    const uint32_t character=vm_read8(CV_SRT_CHARACTER);
    uint32_t inv_hash=0xFFFFFFFFu;
    if(character<4){
        inv_hash=2166136261u;
        const uint32_t base=CV_SRT_INVENTORY+character*0x40;
        for(unsigned i=0;i<16;i++){
            inv_hash^=vm_read32(base+i*4);
            inv_hash*=16777619u;
        }
    }
    return {vm_read32(CV_SCENE_INVENTORY+0x44),vm_read32(CV_SCENE_INVENTORY+0x54),
        character,inv_hash};
}
struct Frame {uint32_t system=0,object=0;Selection selection{};std::map<DrawRole,uint32_t> role_counts;std::vector<Sprite> sprites;};
inline Frame current,previous;
inline bool borrowed=false;
inline unsigned captures=0;
inline bool enabled() {static const bool v=[]{const char* e=std::getenv("CV_INVENTORY_UI_SMOOTH");return e&&!std::strcmp(e,"1");}();return v;}
inline bool range(uint32_t p,uint32_t n) {return p>=0x10000&&p<0xBFFFF000u&&n<=0xBFFFF000u-p&&(p&3)==0;}
inline float real(uint32_t w) {float f;std::memcpy(&f,&w,4);return f;}
inline uint32_t word(float f) {uint32_t w;std::memcpy(&w,&f,4);return w;}
inline bool active() {
    if(!enabled())return false;
    const uint32_t sys=vm_read32(CV_SCENE_SYSTEM);
    if(!range(sys,0x78))return false;
    const uint32_t tasks=vm_read32(sys+0x64)&~vm_read32(sys+0x68);
    return (tasks&0x200)&&!(tasks&0x180BF)&&(vm_read32(sys+0x70)&8);
}
inline void reset() {current={};previous={};borrowed=false;}
inline bool live(const Sprite& s) {
    if(!range(s.command,0x3C)||vm_read32(s.command)!=CV_SCENE_SPRITE_VTABLE||
       vm_read32(s.command+4)!=s.positions||vm_read32(s.command+8)!=s.colors||
       vm_read32(s.command+12)!=s.count||vm_read32(s.command+0x38)!=s.uv)return false;
    for(unsigned i=0;i<6;i++)if(vm_read32(s.command+0x10+4*i)!=s.state[i])return false;
    return true;
}
inline bool owner() {return active()&&current.system==vm_read32(CV_SCENE_SYSTEM)&&current.object==vm_read32(CV_SCENE_RENDER);}
inline void restore() {
    if(borrowed&&owner())for(const auto& s:current.sprites)if(live(s)) {
        for(unsigned i=0;i<s.count;i++) {
            // Z, W and texture coordinates are never modified.
            vm_write32(s.positions+16*i,s.xyzw[4*i]);
            vm_write32(s.positions+16*i+4,s.xyzw[4*i+1]);
            vm_write32(s.colors+4*i,s.rgba[i]);
        }
    }
    borrowed=false;
}
// Study trace (CV_MENU_TRACE=1, inventory-trace.txt): per logic tick, why
// sprites were left at 30 FPS, and for sprites that changed picture
// (texture coordinates or texture state) the old and new picture, to see
// whether animated pictures skip frames.
inline bool tracing() {static const bool v=[]{const char* e=std::getenv("CV_MENU_TRACE");return e&&!std::strcmp(e,"1");}();return v;}
inline std::FILE* trace_file() {static std::FILE* f=tracing()?std::fopen("inventory-trace.txt","w"):nullptr;return f;}
inline unsigned trace_ticks=0,trace_flips=0;
inline void trace_begin(){trace_flips=0;}
inline void trace_flip(const Sprite& s,const Sprite& p) {
    std::FILE* f=trace_file();if(!f||trace_flips++>=24)return;
    float cx=0,cy=0;for(unsigned v=0;v<s.count;v++){cx+=real(s.xyzw[4*v]);cy+=real(s.xyzw[4*v+1]);}
    cx/=s.count;cy/=s.count;
    std::fprintf(f,"   flip role=%08X/%08X/%u at=(%.0f,%.0f) n=%u uv0 %d,%d -> %d,%d uv2 %d,%d -> %d,%d state",
        s.id[0],s.id[1],s.id[6],cx,cy,s.count,
        int32_t(p.tex[0]),int32_t(p.tex[1]),int32_t(s.tex[0]),int32_t(s.tex[1]),
        s.count>1?int32_t(p.tex[4%(2*s.count)]):0,s.count>1?int32_t(p.tex[5%(2*s.count)]):0,
        s.count>1?int32_t(s.tex[4%(2*s.count)]):0,s.count>1?int32_t(s.tex[5%(2*s.count)]):0);
    for(unsigned i=0;i<6;i++)if(p.state[i]!=s.state[i])std::fprintf(f," [%u]%08X->%08X",i,p.state[i],s.state[i]);
    std::fprintf(f,"\n");
}
inline void trace_end(size_t total,unsigned matched,const unsigned* why) {
    std::FILE* f=trace_file();if(!f)return;
    std::fprintf(f,"[INV t=%u] mode=%08X sub=%08X sprites=%zu smoothed=%u left: role=%u identity=%u shape=%u texture-state=%u picture=%u jump=%u\n",
        trace_ticks++,vm_read32(CV_SCENE_INVENTORY+0x44),vm_read32(CV_SCENE_INVENTORY+0x48),total,matched,why[0],why[1],why[2],why[3],why[4],why[5]);
    std::fflush(f);
}
inline void capture() {
    if(!active()){reset();return;}
    Frame next;next.system=vm_read32(CV_SCENE_SYSTEM);next.object=vm_read32(CV_SCENE_RENDER);
    if(!range(next.object,0x100)){reset();return;}
    next.selection=selection_state();
    next.role_counts=draw_counts;
    constexpr uint32_t counts[]={0xC4,0xD8,0xEC};
    unsigned vertices=0;
    for(unsigned group=0;group<3;group++) {
        const uint32_t count=vm_read32(next.object+counts[group]);
        const uint32_t list=vm_read32(next.object+counts[group]+12);
        if(count>1024||(count&&!range(list,4*count))){reset();return;}
        for(unsigned i=0;i<count;i++) {
            Sprite s;s.key=(group<<16)|i;s.command=vm_read32(list+4*i);
            if(!range(s.command,0x3C)||vm_read32(s.command)!=CV_SCENE_SPRITE_VTABLE)continue;
            const auto origin=draw_ids.find(s.command);
            if(origin==draw_ids.end())continue;
            s.id=origin->second;
            s.positions=vm_read32(s.command+4);s.colors=vm_read32(s.command+8);
            s.count=vm_read32(s.command+12);s.uv=vm_read32(s.command+0x38);
            if(!s.count||s.count>512||!range(s.positions,16*s.count)||
               !range(s.colors,4*s.count)||!range(s.uv,8*s.count))continue;
            vertices+=s.count;if(vertices>16384){reset();return;}
            for(unsigned j=0;j<6;j++)s.state[j]=vm_read32(s.command+0x10+4*j);
            s.xyzw.reserve(s.count*4);
            bool valid=true;
            for(unsigned j=0;j<s.count*4;j++) {
                auto v=vm_read32(s.positions+4*j);s.xyzw.push_back(v);
                if(j%4<2&&(!std::isfinite(real(v))||std::abs(real(v))>16384))valid=false;
            }
            if(!valid)continue;
            s.rgba.reserve(s.count);
            for(unsigned j=0;j<s.count;j++)s.rgba.push_back(vm_read32(s.colors+4*j));
            s.tex.reserve(s.count*2);
            for(unsigned j=0;j<s.count*2;j++)s.tex.push_back(vm_read32(s.uv+4*j));
            next.sprites.push_back(std::move(s));
        }
    }
    previous=std::move(current);current=std::move(next);
    unsigned matched=0,moving=0;
    // Match the ORIGINAL draw role, not a screen-space neighbor or transient
    // list index. A changing glyph/icon can no longer disable a whole panel.
    std::vector<std::pair<DrawId,size_t>> identities;
    if(previous.system==current.system&&previous.object==current.object&&
       previous.selection==current.selection){
        identities.reserve(previous.sprites.size());
        for(size_t i=0;i<previous.sprites.size();i++)identities.emplace_back(previous.sprites[i].id,i);
        std::sort(identities.begin(),identities.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    }
    // FILE pages and inventory/map panels can slide while their opacity changes
    // (including opening/closing transitions). Keep mode 1 snapped.
    const unsigned mode=current.selection[0]>>16;
    const bool sliding_panel=mode!=1;
    const double max_step=sliding_panel?160.0:44.0;
    unsigned why[6]{};trace_begin();
    for(auto& s:current.sprites) {
        DrawRole role{};std::copy(s.id.begin(),s.id.begin()+6,role.begin());
        const auto cur_rc=current.role_counts.find(role),prev_rc=previous.role_counts.find(role);
        if(cur_rc==current.role_counts.end()||prev_rc==previous.role_counts.end()||cur_rc->second!=prev_rc->second){why[0]++;continue;}
        const auto found=std::lower_bound(identities.begin(),identities.end(),s.id,
            [](const auto& a,const DrawId& b){return a.first<b;});
        if(found==identities.end()||found->first!=s.id){why[1]++;continue;}
        const auto& p=previous.sprites[found->second];
        if((p.key>>16)!=(s.key>>16)||p.count!=s.count){why[2]++;continue;}
        if(p.state!=s.state||p.tex!=s.tex){why[p.state!=s.state?3:4]++;trace_flip(s,p);continue;}
        bool valid=true,changed=p.rgba!=s.rgba;
        double max_delta=0.0;
        double pmin[2]={1e9,1e9},pmax[2]={-1e9,-1e9},smin[2]={1e9,1e9},smax[2]={-1e9,-1e9};
        for(unsigned v=0;v<s.count;v++) {
            for(unsigned k=0;k<2;k++) {
                const double pv=real(p.xyzw[4*v+k]),sv=real(s.xyzw[4*v+k]);
                const double delta=std::abs(sv-pv);
                if(delta>max_step)valid=false;
                if(delta>max_delta)max_delta=delta;
                if(delta>0.001)changed=true;
                if(pv<pmin[k])pmin[k]=pv;
                if(pv>pmax[k])pmax[k]=pv;
                if(sv<smin[k])smin[k]=sv;
                if(sv>smax[k])smax[k]=sv;
            }
            // Original draw identity permits smooth motion;
            // depth and homogeneous terms retain their original ownership.
            if(p.xyzw[4*v+2]!=s.xyzw[4*v+2]||p.xyzw[4*v+3]!=s.xyzw[4*v+3])valid=false;
        }
        if(std::abs((smax[0]-smin[0])-(pmax[0]-pmin[0]))>24.0||
           std::abs((smax[1]-smin[1])-(pmax[1]-pmin[1]))>24.0)valid=false;
        // Only relax the jump guard for a rigid translation of the same picture.
        if(sliding_panel&&((mode!=0x80&&max_delta>44.0)||(p.rgba!=s.rgba&&max_delta>16.0))){
            for(unsigned v=0;v<s.count;v++){
                for(unsigned k=0;k<2;k++){
                    const double delta=real(s.xyzw[4*v+k])-real(p.xyzw[4*v+k]);
                    if(std::abs(delta-(smin[k]-pmin[k]))>1.0)valid=false;
                }
                if((p.rgba[v]^s.rgba[v])&0x00FFFFFFu)valid=false;
            }
        }else
        if(p.rgba!=s.rgba&&max_delta>16.0)valid=false;
        if(valid){++matched;if(changed){s.previous=int(found->second);++moving;}}else why[5]++;
    }
    trace_end(current.sprites.size(),matched,why);
#ifndef CV_DISTRIBUTION
    static unsigned moving_reports=0;
    if(captures++%150==0||(moving&&moving_reports++<8))
        std::fprintf(stderr,"[INVENTORY-UI] origin-v5 sprites=%zu paired=%u animated=%u registered=%zu; mode=%08X item=%08X character=%u equipped=%u; logic unchanged at 30 Hz\n",current.sprites.size(),matched,moving,draw_ids.size(),current.selection[0],current.selection[1],current.selection[2],current.selection[3]);
#endif
}

inline uint32_t color(uint32_t a,uint32_t b,float t) {
    uint32_t out=0;for(unsigned shift=0;shift<32;shift+=8) {
        const float x=float((a>>shift)&255),y=float((b>>shift)&255);
        out|=uint32_t(std::lround(x+(y-x)*t))<<shift;
    }return out;
}
inline void render(double phase) {
    if(!owner()||!std::isfinite(phase))return;
    if(current.selection!=selection_state())return;
    // Each element owns a verified source identity; unrelated new content snaps.
    for(const auto& s:current.sprites)if(s.previous>=0&&!live(s))return;
    const float t=float(std::clamp(phase,0.0,1.0));
    for(const auto& s:current.sprites) {
        if(s.previous<0)continue;
        const auto& p=previous.sprites[size_t(s.previous)];
        for(unsigned i=0;i<s.count;i++) {
            for(unsigned k=0;k<2;k++) {
                const auto a=real(p.xyzw[4*i+k]),b=real(s.xyzw[4*i+k]);
                vm_write32(s.positions+16*i+4*k,word(a+(b-a)*t));
            }
            vm_write32(s.colors+4*i,color(p.rgba[i],s.rgba[i],t));
        }
        borrowed=true;
    }
}
}
