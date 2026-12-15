#include "cv_scene_region.h"
#include "ppu_recomp.h"
#include "cv_inventory_ui_interpolation.h"
#include <cstring>
extern "C" uint8_t* vm_base;
void cv_ui_original_enqueue(ppu_context*);
void cv_fast_enqueue_00015AFC(ppu_context*);
static inline uint32_t cv_ui_rd32(uint32_t a) {
    uint32_t raw; std::memcpy(&raw, vm_base + a, 4);
#if defined(_MSC_VER) && !defined(__clang__)
    return _byteswap_ulong(raw);
#else
    return __builtin_bswap32(raw);
#endif
}
void func_00015AFC(ppu_context* ctx){
    using namespace cv_inventory_ui;
    const uint32_t command=uint32_t(ctx->gpr[4]);
    /* Check sprite vtable FIRST with an inline load: >99% of 3D gameplay
     * enqueues are non-sprite commands and skip all 5 vm_read32 calls. */
    if(__builtin_expect(enabled() && vm_base != nullptr && range(command,0x3C) &&
                        cv_ui_rd32(command)==CV_SCENE_SPRITE_VTABLE &&
                        (cv_ui_rd32(CV_SCENE_SYSTEM)==0 || active()), 0)){
        DrawRole role{};role[0]=uint32_t(ctx->lr);role[4]=uint32_t(ctx->gpr[31]);
        uint32_t sp=uint32_t(ctx->gpr[1]);
        // The generated PPC prologues save LR at parent SP + 0x10.
        // Bound each backchain step to its frame; never walk arbitrary pointers.
        for(unsigned i=1;i<=3;i++){
            if(sp<0x10000||sp>0xFFFF0000u)break;
            const uint32_t parent=uint32_t(vm_read64(sp));
            if(parent<=sp||parent-sp>0x10000||parent>0xFFFF0000u)break;
            role[i]=uint32_t(vm_read64(parent+0x10));sp=parent;
        }
        record(command,role);
    }
    cv_fast_enqueue_00015AFC(ctx);
}
