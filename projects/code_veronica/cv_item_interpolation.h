#include "cv_scene_region.h"
#pragma once
#include <vector>
#include <cmath>
#include <cstring>
#include <cstdio>

// EU inventory model commands own transformed vertices; sprites use other lists.
// Borrow only those arrays until the next logic tick, leaving all menu logic alone.
namespace cv_item_interpolation {
constexpr uint32_t menu=CV_SCENE_INVENTORY;
struct SubMeshState {
    uint32_t addr, w48;
    uint8_t a1d, b1f, b20;
};
struct Mesh {
    uint32_t command,model,vertices,normals,count,flags44,flags6c,mesh_arr;
    std::vector<SubMeshState> submeshes;
    std::vector<uint32_t> words;
};
struct Pose {
    uint32_t system=0,object=0,item=0;
    std::vector<Mesh> meshes;
};
inline Pose current,previous;
inline bool paired=false,borrowed=false;
inline float as_float(uint32_t bits) {float f;std::memcpy(&f,&bits,4);return f;}
inline void restore_material_state(const Mesh& m) {
    vm_write32(m.command+0x44,m.flags44);
    vm_write32(m.command+0x6C,m.flags6c);
    if(!m.mesh_arr||m.submeshes.empty())return;
    if(vm_read32(m.command+0x2C)!=m.mesh_arr||vm_read32(m.command+0x20)!=m.submeshes.size())return;
    for(unsigned s=0;s<m.submeshes.size();s++) {
        const auto& sm=m.submeshes[s];
        if(!sm.addr||vm_read32(m.mesh_arr+4*s)!=sm.addr)continue;
        vm_write8(sm.addr+0x1D,sm.a1d);
        vm_write8(sm.addr+0x1F,sm.b1f);
        vm_write8(sm.addr+0x20,sm.b20);
        vm_write32(sm.addr+0x48,sm.w48);
    }
}
inline bool menu_list_active() {
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(!system)return false;
    const uint32_t tasks=vm_read32(system+0x64)&~vm_read32(system+0x68);
    return (tasks&0x200)&&!(tasks&0x180BF)&&(vm_read32(system+0x70)&8);
}
inline bool active() {
    return menu_list_active()&&(vm_read32(menu+0x44)>>16)==2&&(vm_read32(menu+0x48)&0x10);
}
inline bool same_target(const Pose& p) {
    if(!menu_list_active()||p.system!=vm_read32(CV_SCENE_SYSTEM)||p.object!=vm_read32(CV_SCENE_RENDER)||
       p.item!=vm_read32(menu+0x54)||vm_read32(p.object+0x128)!=p.meshes.size())return false;
    const uint32_t list=vm_read32(p.object+0x134);
    if(!list)return false;
    for(unsigned i=0;i<p.meshes.size();i++) {
        const auto& m=p.meshes[i];
        if(vm_read32(list+4*i)!=m.command||vm_read32(m.command)!=CV_SCENE_MESH_VTABLE||
           vm_read32(m.command+0x30)!=m.model||vm_read32(m.command+4)!=m.vertices||
           vm_read32(m.command+12)!=m.normals||vm_read32(m.command+16)!=m.count||
           vm_read32(m.command+20)!=m.count)return false;
    }
    return true;
}
inline void restore() {
    if(same_target(current)) {
        for(const auto& m:current.meshes) {
            restore_material_state(m);
            if(borrowed)for(unsigned a=0;a<2;a++)for(unsigned i=0;i<m.count*4;i++)
                vm_write32((a?m.normals:m.vertices)+4*i,m.words[a*m.count*4+i]);
        }
    }
    borrowed=false;
}
inline void reset() {current={};previous={};paired=false;}
inline void capture() {
    if(!menu_list_active()){reset();return;}
    Pose next;next.system=vm_read32(CV_SCENE_SYSTEM);next.object=vm_read32(CV_SCENE_RENDER);
    next.item=vm_read32(menu+0x54);
    if(!next.object){reset();return;}
    const uint32_t count=vm_read32(next.object+0x128),list=vm_read32(next.object+0x134);
    if(!count||count>128||!list){reset();return;}
    unsigned total=0;
    for(unsigned n=0;n<count;n++) {
        const uint32_t command=vm_read32(list+4*n);
        if(!command||vm_read32(command)!=CV_SCENE_MESH_VTABLE){reset();return;}
        Mesh m{command,vm_read32(command+0x30),vm_read32(command+4),vm_read32(command+12),vm_read32(command+16),vm_read32(command+0x44),vm_read32(command+0x6C),vm_read32(command+0x2C),{},{}};
        const uint32_t mcnt=vm_read32(command+0x20);
        if(m.mesh_arr&&mcnt&&mcnt<=32) {
            m.submeshes.reserve(mcnt);
            for(unsigned s=0;s<mcnt;s++) {
                const uint32_t mp=vm_read32(m.mesh_arr+4*s);
                if(mp) m.submeshes.push_back({mp,vm_read32(mp+0x48),vm_read8(mp+0x1D),vm_read8(mp+0x1F),vm_read8(mp+0x20)});
                else   m.submeshes.push_back({0,0,0,0,0});
            }
        }
        total+=m.count;
        if(!m.model||!m.count||m.count>8192||total>65536||vm_read32(command+20)!=m.count||
           !m.vertices||!m.normals||m.vertices>0xFFFFFFFFu-m.count*16||
           m.normals>0xFFFFFFFFu-m.count*16){reset();return;}
        m.words.reserve(m.count*8);
        for(unsigned a=0;a<2;a++)for(unsigned i=0;i<m.count*4;i++) {
            const uint32_t bits=vm_read32((a?m.normals:m.vertices)+4*i);
            if(!std::isfinite(as_float(bits))){reset();return;}
            m.words.push_back(bits);
        }
        next.meshes.push_back(std::move(m));
    }
    paired=active()&&current.system==next.system&&current.object==next.object&&current.item==next.item&&
        current.meshes.size()==next.meshes.size();
    if(paired)for(unsigned i=0;i<next.meshes.size();i++)
        if(current.meshes[i].model!=next.meshes[i].model||current.meshes[i].count!=next.meshes[i].count)
            paired=false;
    previous=std::move(current);current=std::move(next);

}
inline void render(double phase) {
    if(!same_target(current))return;
    for(const auto& now:current.meshes)restore_material_state(now);
    if(!paired)return;
    const float alpha=static_cast<float>(phase);
    for(unsigned m=0;m<current.meshes.size();m++) {
        const auto& now=current.meshes[m];const auto& before=previous.meshes[m];
        for(unsigned a=0;a<2;a++)for(unsigned i=0;i<now.count*4;i++) {
            // Preserve homogeneous/padding words exactly.
            if(i%4==3)continue;
            const unsigned index=a*now.count*4+i;
            const float p=as_float(before.words[index]),q=as_float(now.words[index]);
            const float value=p+(q-p)*alpha;uint32_t bits;std::memcpy(&bits,&value,4);
            vm_write32((a?now.normals:now.vertices)+4*i,bits);
        }
    }
    borrowed=true;
}
}
