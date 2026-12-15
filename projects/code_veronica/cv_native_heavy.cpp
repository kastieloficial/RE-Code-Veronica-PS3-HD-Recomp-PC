/* Native x64 implementation of Code Veronica's hottest heavy-stage PPU
 * functions (Batch 3 — 9 functions):
 *   1. CV_FN_HEAVY_CTOR_DRV   (JP 00215CEC, ~3.68% active CPU in heavy rooms)
 *   2. CV_FN_HEAVY_CTOR_WRAP  (JP 00287024)
 *   3. CV_FN_HEAVY_CTOR_BASE  (JP 00286FA0)
 *   4. CV_FN_HEAVY_SHADER_COPY(JP 004C50A8, ~0.76%)
 *   5. CV_FN_HEAVY_SHADER_BIND(JP 004C5FB0, ~0.62%)
 *   6. CV_FN_HEAVY_MORPH_LERP (JP 001665D8, ~0.54%)
 *   7. CV_FN_HEAVY_SHADER_PRM (JP 004C55E4, ~0.44%)
 *   8. CV_FN_HEAVY_HASH_FIND  (JP 001CF714, ~0.36%)
 *   9. CV_FN_HEAVY_STATE_SET  (JP 0034ADE8, ~0.32%)
 *
 * Set CV_NATIVE_HEAVY=0 to run the lifted bodies instead (for A/B testing). */

#include "ppu_recomp.h"
#include "cv_version.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
extern uint8_t* vm_base;
extern PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
void ppu_vm_move(uint32_t d, uint32_t s, uint32_t n);
int ppu_stwcx32(uint64_t ea, uint32_t expected, uint32_t val);
void ps3_indirect_call(ppu_context* ctx);
}

static inline void drain_trampoline(ppu_context* ctx)
{
    while (g_trampoline_fn) {
        void (*tf)(void*) = g_trampoline_fn;
        g_trampoline_fn = nullptr;
        tf(ctx);
    }
}

static inline uint32_t rlwimi32(uint32_t dst, uint32_t src, int sh, int mb, int me)
{
    uint32_t rot = (sh == 0) ? src : ((src << sh) | (src >> (32 - sh)));
    uint32_t m_hi = 0xFFFFFFFFu >> mb;
    uint32_t m_lo = 0xFFFFFFFFu << (31 - me);
    uint32_t mask = (mb <= me) ? (m_hi & m_lo) : (m_hi | m_lo);
    return (rot & mask) | (dst & ~mask);
}

void CV_OG_HEAVY_CTOR_DRV(ppu_context* ctx);
void CV_OG_HEAVY_CTOR_WRAP(ppu_context* ctx);
void CV_OG_HEAVY_CTOR_BASE(ppu_context* ctx);
void CV_OG_HEAVY_SHADER_COPY(ppu_context* ctx);
void CV_OG_HEAVY_SHADER_BIND(ppu_context* ctx);
void CV_OG_HEAVY_MORPH_LERP(ppu_context* ctx);
void CV_OG_HEAVY_SHADER_PRM(ppu_context* ctx);
void CV_OG_HEAVY_HASH_FIND(ppu_context* ctx);
void CV_OG_HEAVY_STATE_SET(ppu_context* ctx);
void CV_OG_HEAVY_FRUSTUM(ppu_context* ctx);
void CV_OG_HEAVY_STATE_HASH(ppu_context* ctx);
void CV_OG_HEAVY_STRIP_BUILD(ppu_context* ctx);

#if defined(CV_REGION_JP)
#define CV_FN_HEAVY_SKIN_BLEND    func_00167F78
#define CV_OG_HEAVY_SKIN_BLEND    cv_original_00167F78
#define CV_FN_HEAVY_SKIN_PREP     func_00167D4C
#define CV_FN_HEAVY_SKIN_PUSH     func_001CDEFC
#define CV_FN_HEAVY_SKIN_POP      func_001CDF6C
#define CV_HEAVY_SKIN_PTR         0x00CA8CF0u
#define CV_HEAVY_SKIN_WTBL        0x00AA06F4u
#define CV_HEAVY_SKIN_ONE_F       0x00167F70u
#define CV_HEAVY_SKIN_CUR_MAT     0x00AAEB00u
#define CV_FN_HEAVY_SHADER_APPLY  func_004C5A3C
#define CV_OG_HEAVY_SHADER_APPLY  cv_original_004C5A3C
#define CV_HEAVY_SHDR_SEQ         0x00AEB250u
#define CV_HEAVY_SHDR_CFG         0x00AEBB18u
#define CV_HEAVY_SHDR_TBL         0x008B325Cu
#define CV_HEAVY_SHDR_TAG         0x00BA116Cu
#define CV_HEAVY_LIST_ALLOC_CTX   0x00BAA098u
#define CV_FN_HEAVY_GET_ALLOC     func_006C467C
/* Batch 6: 0027DB40 (render state prep) & 00528374 (SPU render job dispatch) */
#define CV_FN_HEAVY_RENDER_STATE  func_0027DB40
#define CV_OG_HEAVY_RENDER_STATE  cv_original_0027DB40
#define CV_B6_ALLOC_FN            func_0052E844
#define CV_B6_SHDR_LOOKUP_FN      func_00549094
#define CV_B6_ALLOC_GLOB          0x00AEBA6Cu
#define CV_B6_SHDR_MGR            0x00AEBB5Cu
#define CV_B6_FCONST_ADDR         0x0027DB34u
#define CV_B6_SHDR_LUT            0x008B29FCu
#define CV_FN_HEAVY_SPU_DISPATCH  func_00528374
#define CV_OG_HEAVY_SPU_DISPATCH  cv_original_00528374
#define CV_B6_GCM_0               func_0079C8D0
#define CV_B6_GCM_1               func_0079C974
#define CV_B6_GCM_2               func_0079D0FC
#define CV_B6_GCM_3               func_0079CA08
#define CV_B6_GCM_4               func_0079CB70
#define CV_B6_GCM_5               func_0079CF18
#define CV_B6_GCM_6               func_0079CC98
#define CV_B6_GCM_7               func_0079CDD8
#define CV_B6_GCM_8               func_0079CE6C
#define CV_B6_GCM_9               func_0079CC04
#define CV_B6_GCM_A               func_0079CA9C
#define CV_B6_GCM_B               func_0079D1F4
#define CV_B6_GCM_ADDR2OFF        func_0086AA50
#define CV_B6_GCM_JUMP            func_0079C614
#define CV_B6_GCM_INIT_CB         func_0079C448
#define CV_B6_LOG_ERR             func_006CA16C
#define CV_B6_SPU_MGR_PREP        func_002753C8
#define CV_B6_SPU_MGR_GET         func_00275384
#define CV_B6_SPU_JOB_INIT        func_0027AA44
#define CV_B6_SPU_JOB_SET         func_0027AAE4
#define CV_B6_SPU_JOB_SUBMIT      func_00279BDC
#define CV_B6_SPU_JOB_FINI        func_0027AA80
#define CV_B6_SPU_JOB_JOIN        func_00279C70
#define CV_B6_LOG_OBJ             0x00B3052Cu
#define CV_B6_ERR_STR1            0x008B6C08u
#define CV_B6_ERR_STR2            0x008B6C28u
#define CV_B6_ERR_STR3            0x008B6C30u
#define CV_B6_GCM_CB_FN           0x00A652B8u
#define CV_B6_SPU_MGR_PTR         0x00AB62D8u
#define CV_B6_SPU_IMG_ADDR        0x0094EB00u
#elif defined(CV_REGION_US)
#define CV_FN_HEAVY_SKIN_BLEND    func_00167FC8
#define CV_OG_HEAVY_SKIN_BLEND    cv_original_00167FC8
#define CV_FN_HEAVY_SKIN_PREP     func_00167D9C
#define CV_FN_HEAVY_SKIN_PUSH     func_001CDD7C
#define CV_FN_HEAVY_SKIN_POP      func_001CDDEC
#define CV_HEAVY_SKIN_PTR         0x00CA8C70u
#define CV_HEAVY_SKIN_WTBL        0x00AA06A4u
#define CV_HEAVY_SKIN_ONE_F       0x00167FC0u
#define CV_HEAVY_SKIN_CUR_MAT     0x00AAEA44u
#define CV_FN_HEAVY_SHADER_APPLY  func_004C514C
#define CV_OG_HEAVY_SHADER_APPLY  cv_original_004C514C
#define CV_HEAVY_SHDR_SEQ         0x00AEB1D0u
#define CV_HEAVY_SHDR_CFG         0x00AEBA98u
#define CV_HEAVY_SHDR_TBL         0x008B29B4u
#define CV_HEAVY_SHDR_TAG         0x00BA10ECu
#define CV_HEAVY_LIST_ALLOC_CTX   0x00BAA018u
#define CV_FN_HEAVY_GET_ALLOC     func_006C3D8C
#define CV_FN_HEAVY_RENDER_STATE  func_0027D250
#define CV_OG_HEAVY_RENDER_STATE  cv_original_0027D250
#define CV_B6_ALLOC_FN            func_0052DF54
#define CV_B6_SHDR_LOOKUP_FN      func_005487A4
#define CV_B6_ALLOC_GLOB          0x00AEB9ECu
#define CV_B6_SHDR_MGR            0x00AEBADC
#define CV_B6_FCONST_ADDR         0x0027D244u
#define CV_B6_SHDR_LUT            0x008B2154u
#define CV_FN_HEAVY_SPU_DISPATCH  func_00527A84
#define CV_OG_HEAVY_SPU_DISPATCH  cv_original_00527A84
#define CV_B6_GCM_0               func_0079BFE0
#define CV_B6_GCM_1               func_0079C084
#define CV_B6_GCM_2               func_0079C80C
#define CV_B6_GCM_3               func_0079C118
#define CV_B6_GCM_4               func_0079C280
#define CV_B6_GCM_5               func_0079C628
#define CV_B6_GCM_6               func_0079C3A8
#define CV_B6_GCM_7               func_0079C4E8
#define CV_B6_GCM_8               func_0079C57C
#define CV_B6_GCM_9               func_0079C314
#define CV_B6_GCM_A               func_0079C1AC
#define CV_B6_GCM_B               func_0079C904
#define CV_B6_GCM_ADDR2OFF        func_0086A160
#define CV_B6_GCM_JUMP            func_0079BD24
#define CV_B6_GCM_INIT_CB         func_0079BB58
#define CV_B6_LOG_ERR             func_006C987C
#define CV_B6_SPU_MGR_PREP        func_00274AD8
#define CV_B6_SPU_MGR_GET         func_00274A94
#define CV_B6_SPU_JOB_INIT        func_0027A154
#define CV_B6_SPU_JOB_SET         func_0027A1F4
#define CV_B6_SPU_JOB_SUBMIT      func_002792EC
#define CV_B6_SPU_JOB_FINI        func_0027A190
#define CV_B6_SPU_JOB_JOIN        func_00279380
#define CV_B6_LOG_OBJ             0x00B304ACu
#define CV_B6_ERR_STR1            0x008B6360u
#define CV_B6_ERR_STR2            0x008B6380u
#define CV_B6_ERR_STR3            0x008B6388u
#define CV_B6_GCM_CB_FN           0x00A652B8u
#define CV_B6_SPU_MGR_PTR         0x00AB6218u
#define CV_B6_SPU_IMG_ADDR        0x0094E200u
#else
#define CV_FN_HEAVY_SKIN_BLEND    func_001698C0
#define CV_OG_HEAVY_SKIN_BLEND    cv_original_001698C0
#define CV_FN_HEAVY_SKIN_PREP     func_00169694
#define CV_FN_HEAVY_SKIN_PUSH     func_001CFB9C
#define CV_FN_HEAVY_SKIN_POP      func_001CFC0C
#define CV_HEAVY_SKIN_PTR         0x00CB8F70u
#define CV_HEAVY_SKIN_WTBL        0x00AB09A4u
#define CV_HEAVY_SKIN_ONE_F       0x001698B8u
#define CV_HEAVY_SKIN_CUR_MAT     0x00ABED90u
#define CV_FN_HEAVY_SHADER_APPLY  func_004C710C
#define CV_OG_HEAVY_SHADER_APPLY  cv_original_004C710C
#define CV_HEAVY_SHDR_SEQ         0x00AFB4D0u
#define CV_HEAVY_SHDR_CFG         0x00AFBD98u
#define CV_HEAVY_SHDR_TBL         0x008B5364u
#define CV_HEAVY_SHDR_TAG         0x00BB13ECu
#define CV_HEAVY_LIST_ALLOC_CTX   0x00BBA318u
#define CV_FN_HEAVY_GET_ALLOC     func_006C5D4C
#define CV_FN_HEAVY_RENDER_STATE  func_0027F210
#define CV_OG_HEAVY_RENDER_STATE  cv_original_0027F210
#define CV_B6_ALLOC_FN            func_0052FF14
#define CV_B6_SHDR_LOOKUP_FN      func_0054A764
#define CV_B6_ALLOC_GLOB          0x00AFBCECu
#define CV_B6_SHDR_MGR            0x00AFBDDCu
#define CV_B6_FCONST_ADDR         0x0027F204u
#define CV_B6_SHDR_LUT            0x008B4B04u
#define CV_FN_HEAVY_SPU_DISPATCH  func_00529A44
#define CV_OG_HEAVY_SPU_DISPATCH  cv_original_00529A44
#define CV_B6_GCM_0               func_0079DFA0
#define CV_B6_GCM_1               func_0079E044
#define CV_B6_GCM_2               func_0079E7CC
#define CV_B6_GCM_3               func_0079E0D8
#define CV_B6_GCM_4               func_0079E240
#define CV_B6_GCM_5               func_0079E5E8
#define CV_B6_GCM_6               func_0079E368
#define CV_B6_GCM_7               func_0079E4A8
#define CV_B6_GCM_8               func_0079E53C
#define CV_B6_GCM_9               func_0079E2D4
#define CV_B6_GCM_A               func_0079E16C
#define CV_B6_GCM_B               func_0079E8C4
#define CV_B6_GCM_ADDR2OFF        func_0086C120
#define CV_B6_GCM_JUMP            func_0079DCE4
#define CV_B6_GCM_INIT_CB         func_0079DB18
#define CV_B6_LOG_ERR             func_006CB83C
#define CV_B6_SPU_MGR_PREP        func_00276A98
#define CV_B6_SPU_MGR_GET         func_00276A54
#define CV_B6_SPU_JOB_INIT        func_0027C114
#define CV_B6_SPU_JOB_SET         func_0027C1B4
#define CV_B6_SPU_JOB_SUBMIT      func_0027B2AC
#define CV_B6_SPU_JOB_FINI        func_0027C150
#define CV_B6_SPU_JOB_JOIN        func_0027B340
#define CV_B6_LOG_OBJ             0x00B407ACu
#define CV_B6_ERR_STR1            0x008B8D10u
#define CV_B6_ERR_STR2            0x008B8D30u
#define CV_B6_ERR_STR3            0x008B8D38u
#define CV_B6_GCM_CB_FN           0x00A752B8u
#define CV_B6_SPU_MGR_PTR         0x00AC6568u
#define CV_B6_SPU_IMG_ADDR        0x00950C00u
#endif
void CV_OG_HEAVY_SKIN_BLEND(ppu_context* ctx);
void CV_OG_HEAVY_SHADER_APPLY(ppu_context* ctx);
void CV_OG_HEAVY_RENDER_STATE(ppu_context* ctx);
void CV_OG_HEAVY_SPU_DISPATCH(ppu_context* ctx);

namespace {

static bool native_heavy()
{
    static const bool on = [] {
        const char* e = std::getenv("CV_NATIVE_HEAVY");
        const bool v = !(e && *e == '0');
        std::fprintf(stderr, "[HEAVY] guest heavy-stage funcs (16 funcs): %s\n",
                     v ? "native" : "lifted");
        return v;
    }();
    return on;
}

static inline uint16_t bswap16(uint16_t v)
{
#if defined(_MSC_VER) && !defined(__clang__)
    return _byteswap_ushort(v);
#else
    return __builtin_bswap16(v);
#endif
}

static inline uint32_t bswap32(uint32_t v)
{
#if defined(_MSC_VER) && !defined(__clang__)
    return _byteswap_ulong(v);
#else
    return __builtin_bswap32(v);
#endif
}

static inline uint16_t rd_u16(uint32_t addr)
{
    uint16_t raw;
    std::memcpy(&raw, vm_base + addr, 2);
    return bswap16(raw);
}

static inline void wr_u16(uint32_t addr, uint16_t v)
{
    uint16_t raw = bswap16(v);
    std::memcpy(vm_base + addr, &raw, 2);
}

static inline uint32_t rd_u32(uint32_t addr)
{
    uint32_t raw;
    std::memcpy(&raw, vm_base + addr, 4);
    return bswap32(raw);
}

static inline void wr_u32(uint32_t addr, uint32_t v)
{
    uint32_t raw = bswap32(v);
    std::memcpy(vm_base + addr, &raw, 4);
}

static inline float rd_f32(uint32_t addr)
{
    uint32_t bits = rd_u32(addr);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

static inline void wr_f32(uint32_t addr, float f)
{
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    wr_u32(addr, bits);
}

static inline void ctor_base_impl(uint32_t obj, uint32_t vtable)
{
    uint32_t f = rd_u32(obj + 0x04u);
    f = (f & 0x0000003Fu) | 0x3FD303C0u;
    wr_u32(obj + 0x00u, vtable);
    wr_u32(obj + 0x04u, f);
    wr_u32(obj + 0x08u, 0u);
    wr_u32(obj + 0x0Cu, 0u);
    wr_u32(obj + 0x10u, 0u);
    wr_u32(obj + 0x14u, 0x3F800000u);
    std::memset(vm_base + obj + 0x18u, 0, 0x18u);
}

static inline void shader_copy_impl(ppu_context* ctx, uint32_t mat, uint32_t gfx)
{
    for (uint32_t bank = 0; bank < 4u; ++bank) {
        int16_t slot = (int16_t)rd_u16(mat + 0x50u + bank * 8u);
        if (slot < 0)
            continue;
        uint32_t p74 = rd_u32(mat + 0x74u);
        uint32_t p10 = rd_u32(p74 + 0x10u);
        uint32_t desc = rd_u32(p10 + (uint32_t)((int32_t)slot * 4) + 4u);
        uint32_t cnt = rd_u32(desc + 0x4u) & 0x3FFFu;
        for (uint32_t i = 0; i < cnt; ++i) {
            uint32_t arr = rd_u32(desc + 0x8u);
            uint32_t entry_id = rd_u32(arr + i * 4u);
            uint32_t tbl8 = rd_u32(gfx + 0x8u);
            uint32_t item = rd_u32(tbl8 + ((entry_id << 2) & 0x3FFCu));
            uint32_t nbytes = ((uint32_t)rd_u16(item + 0x18u)) << 2;
            uint32_t aligned = (nbytes + 0xFu) & ~0xFu;
            uint32_t cur = rd_u32(gfx + 0x14u);
            uint32_t end = rd_u32(gfx + 0x18u);
            if (cur + aligned > end) {
                uint64_t saved_lr = ctx->lr;
                ctx->gpr[3] = gfx;
                CV_FN_HEAVY_CMDBUF_GROW(ctx);
                drain_trampoline(ctx);
                ctx->lr = saved_lr;
                cur = rd_u32(gfx + 0x14u);
            }
            wr_u32(gfx + 0x14u, cur + aligned);
            uint32_t slot_addr = gfx + ((entry_id << 3) & 0x7FF8u) + 0x220u;
            uint32_t src_ptr = rd_u32(slot_addr);
            uint32_t copy_len = ((uint32_t)rd_u16(item + 0x18u)) << 2;
            ppu_vm_move(cur, src_ptr, copy_len);
            wr_u32(slot_addr, cur);
            wr_u32(gfx + 0x184u, rd_u32(gfx + 0x184u) | 0x80000000u);
            cnt = rd_u32(desc + 0x4u) & 0x3FFFu;
        }
    }
}

} // namespace

void CV_FN_HEAVY_CTOR_BASE(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_CTOR_BASE(ctx); return; }
    ctor_base_impl((uint32_t)ctx->gpr[3], CV_HEAVY_VTABLE_BASE);
}

void CV_FN_HEAVY_CTOR_WRAP(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_CTOR_WRAP(ctx); return; }
    ctor_base_impl((uint32_t)ctx->gpr[3], CV_HEAVY_VTABLE_BASE);
}

void CV_FN_HEAVY_CTOR_DRV(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_CTOR_DRV(ctx); return; }
    uint32_t obj = (uint32_t)ctx->gpr[3];
    ctor_base_impl(obj, CV_HEAVY_VTABLE_DERIVED);
    wr_u32(obj + 0x30u, 0u);
    vm_base[obj + 0x34u] = 0;
    vm_base[obj + 0x35u] = 0;
    vm_base[obj + 0x36u] = 0;
    std::memset(vm_base + obj + 0x38u, 0, 0x14u);
    ctx->gpr[3] = CV_HEAVY_VTABLE_DERIVED;
}

void CV_FN_HEAVY_SHADER_COPY(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_SHADER_COPY(ctx); return; }
    shader_copy_impl(ctx, (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4]);
}

void CV_FN_HEAVY_SHADER_BIND(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_SHADER_BIND(ctx); return; }
    uint32_t mat = (uint32_t)ctx->gpr[3];
    uint32_t gfx = (uint32_t)ctx->gpr[4];
    int32_t mode = (int32_t)ctx->gpr[6];

    wr_u32(mat + 0x4u, rd_u32(CV_HEAVY_BIND_CNT) + 1u);

    uint8_t want_b;
    if (mode == 0xB) {
        want_b = 0;
    } else if (mode == 0xC || mode == 0x10) {
        want_b = 1;
    } else {
        ctx->gpr[3] = 0;
        return;
    }

    if (rd_u32(gfx + 0x1F8u) != 0x17E159AFu ||
        vm_base[gfx + 0x199u] != want_b ||
        rd_u32(gfx + 0x1FCu) != 0x53E9B99Fu) {
        wr_u32(gfx + 0x1FCu, 0x53E9B99Fu);
        wr_u32(gfx + 0x1F8u, 0x17E159AFu);
        vm_base[gfx + 0x199u] = want_b;
        wr_u32(gfx + 0x184u, rd_u32(gfx + 0x184u) | 0xC0000000u);
    }

    uint32_t vF00 = rd_u32(gfx + 0xF00u);
    uint32_t w11C = rd_u32(gfx + 0x11Cu);
    if (rd_u32(gfx + 0x12Cu) != vF00 || vm_base[gfx + 0x11Cu] != 0) {
        wr_u32(gfx + 0x12Cu, vF00);
        w11C = (w11C & 0x00F00000u) | 1u;
        wr_u32(gfx + 0x11Cu, w11C);
    }

    uint32_t vD68 = rd_u32(gfx + 0xD68u);
    uint32_t vTex = rd_u32(CV_HEAVY_BIND_TEX);
    if (rd_u32(gfx + 0x128u) != vD68 || rd_u32(gfx + 0x118u) != vTex) {
        wr_u32(gfx + 0x128u, vD68);
        wr_u32(gfx + 0x118u, vTex);
        w11C = (rd_u32(gfx + 0x11Cu) & 0xFFF00000u) | 1u;
        wr_u32(gfx + 0x11Cu, w11C);
    }

    uint32_t p24 = rd_u32(mat + 0x24u);
    uint32_t idx2 = 2u;
    if (p24 != 0u) {
        uint32_t t = (rd_u32(p24 + 0x10u) >> 26) & 7u;
        if (t <= 2u) idx2 = t;
    }
    uint32_t tbl1430 = rd_u32(gfx + 0x1430u) & 0xFFFFFFF0u;
    if (tbl1430 != 0u) {
        uint32_t val = rd_u32(tbl1430 + (idx2 << 2));
        if (rd_u32(gfx + 0x130u) != val) {
            wr_u32(gfx + 0x130u, val);
            w11C = (w11C & 0xFFF00000u) | 1u;
            wr_u32(gfx + 0x11Cu, w11C);
        }
    } else {
        wr_u32(gfx + 0x130u, p24);
        w11C = (w11C & 0xFFF00000u) | 1u;
        wr_u32(gfx + 0x11Cu, w11C);
    }

    uint32_t m14 = rd_u32(mat + 0x14u);
    uint32_t f184 = rd_u32(gfx + 0x184u);
    f184 = rlwimi32(f184, m14, 20, 20, 20);
    f184 = rlwimi32(f184, 0u,   0,  3, 10);
    f184 = rlwimi32(f184, m14,  2,  7, 10);
    f184 = rlwimi32(f184, m14,  3, 11, 18);
    f184 = rlwimi32(f184, m14, 26, 19, 19);
    f184 |= 0x80000000u;
    wr_u32(gfx + 0x184u, f184);

    uint32_t nparams = (rd_u32(mat + 0x18u) >> 23) & 0x1FFu;
    uint32_t arr = rd_u32(mat + 0x30u);
    for (uint32_t i = 0; i < nparams; ++i) {
        uint32_t e = arr + i * 0xCu;
        uint32_t off = (rd_u32(e) << 3) & 0x7FF8u;
        uint32_t dst = gfx + off + 0x220u;
        wr_u32(dst + 0x0u, rd_u32(e + 0x4u));
        wr_u32(dst + 0x4u, rd_u32(e + 0x8u));
        nparams = (rd_u32(mat + 0x18u) >> 23) & 0x1FFu;
    }

    wr_u32(gfx + 0x184u, rd_u32(gfx + 0x184u) | 0xC0000000u);
    shader_copy_impl(ctx, mat, gfx);
    ctx->gpr[3] = 1;
}

void CV_FN_HEAVY_MORPH_LERP(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_MORPH_LERP(ctx); return; }
    uint32_t objA = (uint32_t)ctx->gpr[3];
    uint32_t objB = (uint32_t)ctx->gpr[4];
    int32_t  slot_off = (int32_t)((uint32_t)ctx->gpr[6] << 2);

    uint32_t hA = rd_u32(objA + 0x4u);
    uint32_t hB = rd_u32(objB + 0x4u);
    uint32_t a = rd_u32(hA);
    uint32_t b = rd_u32(hB);
    uint16_t cntA = rd_u16(a + 0x6u);
    uint16_t cntB = rd_u16(b + 0x6u);
    if (cntA != cntB)
        return;

    uint32_t dst_slot = (uint32_t)((int32_t)CV_HEAVY_MORPH_TBL + slot_off);
    uint32_t dst = rd_u32(dst_slot);
    vm_base[dst + 0u] = vm_base[a + 0u];
    vm_base[dst + 1u] = vm_base[a + 1u];
    wr_u16(dst + 2u, rd_u16(a + 2u));
    wr_u16(dst + 4u, rd_u16(a + 4u));
    wr_u16(dst + 6u, cntA);

    float scale = rd_f32(CV_HEAVY_MORPH_SCALE);
    float t = (float)(ctx->fpr[1] * (double)scale);

    uint32_t pDst = dst + 0x40u;
    if (cntA != 0u) {
        uint32_t pA = a + 0x40u;
        uint32_t pB = b + 0x40u;
        for (uint32_t i = 0; i < cntA; ++i) {
            float ax = rd_f32(pA + 0x0u), bx = rd_f32(pB + 0x0u);
            float ay = rd_f32(pA + 0x4u), by = rd_f32(pB + 0x4u);
            float az = rd_f32(pA + 0x8u), bz = rd_f32(pB + 0x8u);
            if (ax == bx && ay == by && az == bz) {
                wr_f32(pDst + 0x0u, ax);
                wr_f32(pDst + 0x4u, ay);
                wr_f32(pDst + 0x8u, az);
                wr_f32(pDst + 0x10u, rd_f32(pA + 0x10u));
                wr_f32(pDst + 0x14u, rd_f32(pA + 0x14u));
                wr_f32(pDst + 0x18u, rd_f32(pA + 0x18u));
            } else {
                wr_f32(pDst + 0x0u, (bx - ax) * t + ax);
                wr_f32(pDst + 0x4u, (by - ay) * t + ay);
                wr_f32(pDst + 0x8u, (bz - az) * t + az);
                float nax = rd_f32(pA + 0x10u), nbx = rd_f32(pB + 0x10u);
                float nay = rd_f32(pA + 0x14u), nby = rd_f32(pB + 0x14u);
                float naz = rd_f32(pA + 0x18u), nbz = rd_f32(pB + 0x18u);
                wr_f32(pDst + 0x10u, (nbx - nax) * t + nax);
                wr_f32(pDst + 0x14u, (nby - nay) * t + nay);
                wr_f32(pDst + 0x18u, (nbz - naz) * t + naz);
            }
            pA += 0x20u;
            pB += 0x20u;
            pDst += 0x20u;
        }
    }
    vm_base[pDst] = 0xFFu;
    wr_u32(rd_u32(objA + 0x4u), rd_u32(dst_slot));
}

void CV_FN_HEAVY_SHADER_PRM(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_SHADER_PRM(ctx); return; }
    uint32_t mat = (uint32_t)ctx->gpr[3];
    uint32_t key = (uint32_t)ctx->gpr[4];
    uint32_t val = (uint32_t)ctx->gpr[5];

    uint32_t count = (rd_u32(mat + 0x18u) >> 23) & 0x1FFu;
    if (count == 0u) {
        ctx->gpr[3] = 0;
        return;
    }
    uint32_t arr = rd_u32(mat + 0x30u);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t entry = arr + i * 0xCu;
        uint32_t w0 = rd_u32(entry);
        if ((w0 >> 28) != 0u)
            continue;
        if (((w0 ^ key) & 0xFFFu) != 0u)
            continue;
        uint32_t idx = (val << 3) & 0x7FF8u;
        uint32_t meta = ((key & 0xFFFFF000u) ^ (val & 0xFFFFF000u)) | (val & 0xFFFu);
        uint32_t mgr = rd_u32(CV_HEAVY_SHADER_MGR);
        uint32_t tbl_val = rd_u32(mgr + 0x58u + idx);
        wr_u32(entry + 0x8u, meta);
        wr_u32(entry + 0x4u, tbl_val);
        ctx->gpr[3] = 1;
        return;
    }
    ctx->gpr[3] = 0;
}

void CV_FN_HEAVY_HASH_FIND(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_HASH_FIND(ctx); return; }
    uint32_t key = (uint32_t)ctx->gpr[3];
    uint32_t out_free = (uint32_t)ctx->gpr[4];
    int32_t  tag = (int32_t)ctx->gpr[5];

    if (key == 0u) {
        ctx->gpr[3] = (uint64_t)(int64_t)-1;
        return;
    }
    int32_t free_slot = -1;
    uint32_t key_first = rd_u32(key);
    if (rd_u32(CV_HEAVY_HASH_FLAG) == 0u) {
        uint32_t h = (key >> 4) & ~key;
        for (uint32_t step = 0; step < 200u; ++step) {
            uint32_t slot = h % 200u;
            uint32_t entry = CV_HEAVY_HASH_TBL + slot * 0x24u;
            uint32_t e0 = rd_u32(entry);
            if (e0 == 0u) {
                if (free_slot < 0)
                    free_slot = (int32_t)slot;
            } else if (e0 == key) {
                uint32_t p4 = rd_u32(entry + 0x4u);
                if (rd_u16(p4) == rd_u16(entry + 0x16u) &&
                    (int32_t)rd_u16(entry + 0x18u) == tag &&
                    rd_u32(entry + 0x1Cu) == key_first) {
                    wr_u16(entry + 0x14u, 0x96u);
                    ctx->gpr[3] = (uint64_t)(int64_t)(int16_t)slot;
                    return;
                }
            }
            ++h;
        }
    }
    if (out_free != 0u)
        wr_u16(out_free, (uint16_t)free_slot);
    ctx->gpr[3] = (uint64_t)(int64_t)-1;
}

void CV_FN_HEAVY_STATE_SET(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_STATE_SET(ctx); return; }
    uint32_t obj = (uint32_t)ctx->gpr[3];
    uint32_t dst_slot = (uint32_t)ctx->gpr[4];
    uint32_t src_slot = (uint32_t)ctx->gpr[5];
    if (src_slot == 0u)
        return;

    uint32_t d_off = (dst_slot << 3) & 0x7FF8u;
    uint32_t s_off = (src_slot << 3) & 0x7FF8u;
    uint32_t dst_addr = obj + d_off + 0x220u;
    uint32_t tbl = rd_u32(obj + 0x10u);
    uint32_t cur = rd_u32(dst_addr);
    uint32_t src = rd_u32(tbl + s_off);
    if (cur == src)
        return;

    if ((rd_u32(obj + 0x4Cu) & 0x80u) != 0u) {
        uint32_t idx = rd_u32(obj + 0x5Cu);
        uint32_t rec = obj + idx * 12u + 0x30D44u;
        wr_u32(rec + 0x0u, (dst_slot << 1) & 0x1FFEu);
        wr_u32(rec + 0x4u, cur);
        wr_u32(rec + 0x8u, rd_u32(dst_addr + 0x4u));
        wr_u32(obj + 0x5Cu, idx + 1u);
        tbl = rd_u32(obj + 0x10u);
        src = rd_u32(tbl + s_off);
    }

    uint32_t meta = ((dst_slot & 0xFFFFF000u) ^ (src_slot & 0xFFFFF000u)) | (src_slot & 0xFFFu);
    wr_u32(dst_addr + 0x0u, src);
    wr_u32(dst_addr + 0x4u, meta);
    wr_u32(obj + 0x184u, rd_u32(obj + 0x184u) | 0xC0000000u);
}

void CV_FN_HEAVY_FRUSTUM(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_FRUSTUM(ctx); return; }
    uint32_t cam = (uint32_t)ctx->gpr[3];
    uint32_t sph = (uint32_t)ctx->gpr[4];
    uint32_t planes = rd_u32(cam + 0xCE0u) & ~0xFu;

    float x = rd_f32(sph + 0x0u);
    float y = rd_f32(sph + 0x4u);
    float z = rd_f32(sph + 0x8u);
    float rad = rd_f32(sph + 0xCu);
    float neg_rad = -rad;

    int32_t mask = 0;
    for (uint32_t i = 0; i < 6u; ++i) {
        uint32_t p = planes + (i << 4);
        float px = rd_f32(p + 0x0u);
        float py = rd_f32(p + 0x4u);
        float pz = rd_f32(p + 0x8u);
        float pw = rd_f32(p + 0xCu);
        float d = (px * x + py * y) + (pz * z + pw);
        if (d < neg_rad) {
            ctx->gpr[3] = (uint64_t)(int64_t)-1;
            return;
        }
        if (d >= rad)
            mask |= (1 << i);
    }
    ctx->gpr[3] = (uint64_t)(int64_t)mask;
}

void CV_FN_HEAVY_STATE_HASH(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_STATE_HASH(ctx); return; }
    uint32_t obj = (uint32_t)ctx->gpr[3];
    uint32_t desc = (uint32_t)ctx->gpr[4];
    uint32_t arg5 = (uint32_t)ctx->gpr[5];
    uint32_t keys = (uint32_t)ctx->gpr[6];
    uint32_t w7 = (uint32_t)ctx->gpr[7];
    uint32_t w8 = (uint32_t)ctx->gpr[8];
    uint32_t out_crc = (uint32_t)ctx->gpr[9];
    uint64_t saved_lr = ctx->lr;

    uint32_t sp = (uint32_t)ctx->gpr[1] - 0x4A0u;
    ctx->gpr[1] = sp;
    uint32_t buf = sp + 0x70u;
    uint32_t cur = buf;

    for (uint32_t i = 0; i < 4u; ++i) {
        uint32_t w = rd_u32(keys + (i << 2));
        if (w != 0u) {
            wr_u32(cur, (w & 0xFFFFF000u) | i);
            cur += 4u;
        }
    }
    wr_u32(cur, w7);
    wr_u32(cur + 4u, w8);
    cur += 8u;

    static const uint32_t offs[6] = { 0x0u, 0xCu, 0x10u, 0x8u, 0x4u, 0x14u };
    for (uint32_t i = 0; i < 6u; ++i) {
        uint32_t fp = rd_u32(desc + offs[i]);
        if (fp != 0u) {
            ctx->gpr[3] = obj;
            ctx->gpr[4] = fp;
            ctx->gpr[5] = arg5;
            ctx->gpr[6] = cur;
            CV_FN_HEAVY_STATE_APP(ctx);
            drain_trampoline(ctx);
            cur = (uint32_t)ctx->gpr[3];
        }
    }

    uint32_t nwords = (cur - buf) >> 2;
    if (out_crc != 0u) {
        static uint32_t crc_tbl[256];
        static bool crc_init = false;
        if (!crc_init) {
            for (uint32_t i = 0; i < 256u; ++i)
                crc_tbl[i] = rd_u32(CV_HEAVY_CRC_TBL + (i << 2));
            crc_init = true;
        }
        uint32_t crc = 0xFFFFFFFFu;
        const uint8_t* p = vm_base + buf;
        uint32_t nbytes = nwords << 2;
        for (uint32_t i = 0; i < nbytes; ++i)
            crc = (crc >> 8) ^ crc_tbl[(crc ^ p[i]) & 0xFFu];
        wr_u32(out_crc, crc);
    }

    uint32_t h = 0x811C9DC5u;
    for (uint32_t i = 0; i < nwords; ++i) {
        uint32_t w = rd_u32(buf + (i << 2)) ^ 0x14DA14DAu;
        h = (h * 0x01000193u) ^ (w & 0xFFu);
        h = (h * 0x01000193u) ^ ((w >> 8) & 0xFFu);
        h = (h * 0x01000193u) ^ ((w >> 16) & 0xFFu);
        h = (h * 0x01000193u) ^ ((w >> 24) & 0xFFu);
    }

    ctx->gpr[1] = sp + 0x4A0u;
    ctx->lr = saved_lr;
    ctx->gpr[3] = (uint64_t)h;
}

void CV_FN_HEAVY_STRIP_BUILD(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_STRIP_BUILD(ctx); return; }
    uint32_t src = (uint32_t)ctx->gpr[3];
    if (src == 0u) {
        CV_OG_HEAVY_STRIP_BUILD(ctx);
        return;
    }

    uint16_t hdr = rd_u16(src + 4u);
    uint32_t nstrips = hdr & 0x3FFFu;
    uint32_t key_first = rd_u32(src);
    int32_t hit_slot = -1;
    int32_t free_slot = -1;
    if (rd_u32(CV_HEAVY_HASH_FLAG) == 0u) {
        uint32_t h = (src >> 4) & ~src;
        for (uint32_t step = 0; step < 200u; ++step) {
            uint32_t slot = h % 200u;
            uint32_t entry = CV_HEAVY_HASH_TBL + slot * 0x24u;
            uint32_t e0 = rd_u32(entry);
            if (e0 == 0u) {
                if (free_slot < 0) free_slot = (int32_t)slot;
            } else if (e0 == src) {
                uint32_t p4 = rd_u32(entry + 0x4u);
                if (rd_u16(p4) == rd_u16(entry + 0x16u) &&
                    rd_u16(entry + 0x18u) == nstrips &&
                    rd_u32(entry + 0x1Cu) == key_first) {
                    wr_u16(entry + 0x14u, 0x96u);
                    hit_slot = (int32_t)slot;
                    break;
                }
            }
            ++h;
        }
    }

    uint64_t saved_lr = ctx->lr;
    constexpr uint32_t OVR_BYTE = CV_HEAVY_STRIP_OVR_FLAG + 0x14u;
    constexpr uint32_t COL_BASE = CV_HEAVY_STRIP_OVR_FLAG + 0x15u;
    constexpr uint32_t CUR_BYTE = CV_HEAVY_STRIP_OVR_FLAG + 0x23u;
    constexpr uint32_t FLAG_1C  = CV_HEAVY_STRIP_OVR_FLAG + 0x30u;
    constexpr uint32_t EXTRA_1F = CV_HEAVY_STRIP_OVR_FLAG - 0x1C0u;
    constexpr uint32_t UV_COLOR = CV_HEAVY_STRIP_OVR_FLAG + 0x10u;

    uint8_t b30 = (rd_u32(CV_HEAVY_STRIP_OVR_FLAG) != 0u) ? vm_base[OVR_BYTE] : vm_base[src + 1u];
    vm_base[CUR_BYTE] = b30;

    ctx->gpr[3] = 0u;
    ctx->gpr[4] = 0x4Cu;
    CV_FN_HEAVY_ALLOC(ctx);
    drain_trampoline(ctx);
    uint32_t obj = (uint32_t)ctx->gpr[3];
    if (obj != 0u) {
        wr_u32(obj + 0x00u, CV_HEAVY_STRIP_VTABLE);
        wr_u32(obj + 0x04u, 0u);
        std::memset(vm_base + obj + 0x1Cu, 0, 6);
        wr_u32(obj + 0x28u, 0u);
        wr_u32(obj + 0x2Cu, 0xFFFFFFFFu);
        wr_u32(obj + 0x30u, 0u);
        wr_u32(obj + 0x34u, 0u);
        wr_u32(obj + 0x38u, 0u);
        wr_u32(obj + 0x3Cu, 4u);
        wr_u32(obj + 0x40u, 0xFFFFFFFFu);
        wr_u32(obj + 0x44u, 0u);
        wr_u32(obj + 0x48u, (rd_u32(obj + 0x48u) & ~0x20000000u) | 0xC0000000u);
    }

    ctx->gpr[3] = rd_u32(CV_HEAVY_STRIP_TEX_MGR);
    CV_FN_HEAVY_GETTEX(ctx);
    drain_trampoline(ctx);
    wr_u32(obj + 0x2Cu, (uint32_t)ctx->gpr[3]);

    wr_u32(obj + 0x04u, nstrips);
    ctx->gpr[3] = 0u;
    ctx->gpr[4] = nstrips << 4;
    CV_FN_HEAVY_ALLOC(ctx);
    drain_trampoline(ctx);
    uint32_t strips_arr = (uint32_t)ctx->gpr[3];
    wr_u32(obj + 0x28u, strips_arr);
    wr_u32(obj + 0x24u, 0u);

    std::memcpy(vm_base + obj + 0x08u, vm_base + COL_BASE, 12);
    vm_base[obj + 0x1Du] = vm_base[COL_BASE + 12u];
    vm_base[obj + 0x1Eu] = vm_base[COL_BASE + 13u];
    uint8_t c1c = vm_base[CUR_BYTE];
    if (rd_u32(FLAG_1C) == 1u) {
        c1c |= 1u;
        vm_base[CUR_BYTE] = c1c;
    }
    vm_base[obj + 0x1Cu] = c1c;
    vm_base[obj + 0x21u] = vm_base[COL_BASE + 15u];
    vm_base[obj + 0x1Fu] = vm_base[EXTRA_1F + 0u];
    vm_base[obj + 0x20u] = vm_base[EXTRA_1F + 1u];

    float sc = rd_f32(CV_HEAVY_STRIP_SCALE_F);
    uint32_t a1 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL1 + 0x0u) * sc);
    uint32_t r1 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL1 + 0x4u) * sc);
    uint32_t g1 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL1 + 0x8u) * sc);
    uint32_t b1 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL1 + 0xCu) * sc);
    wr_u32(obj + 0x14u, ((a1 & 0xFFu) << 24) | ((b1 & 0xFFu) << 16) | ((g1 & 0xFFu) << 8) | (r1 & 0xFFu));

    uint32_t c2_0 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL2 + 0x0u) * sc);
    uint32_t c2_1 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL2 + 0x4u) * sc);
    uint32_t c2_2 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL2 + 0x8u) * sc);
    uint32_t c2_3 = (uint32_t)(int64_t)(float)(rd_f32(CV_HEAVY_STRIP_COL2 + 0xCu) * sc);
    wr_u32(obj + 0x18u, ((c2_3 & 0xFFu) << 24) | ((c2_2 & 0xFFu) << 16) | ((c2_1 & 0xFFu) << 8) | (c2_0 & 0xFFu));

    uint32_t ret_end = 0u;
    if (hit_slot >= 0) {
        uint32_t cache_entry = rd_u32(CV_HEAVY_HASH_TBL + 0xCu + (uint32_t)hit_slot * 0x24u);
        uint32_t rec_base = cache_entry + 0xCu;
        for (uint32_t i = 0; i < nstrips; ++i) {
            uint32_t rec = rec_base + i * 12u;
            uint16_t flag = rd_u16(rec + 0u);
            uint32_t nvtx = rd_u16(rec + 2u);
            uint32_t idx_bytes = nvtx << 2;
            uint32_t uv_bytes = nvtx * 12u;

            ctx->gpr[3] = 0u;
            ctx->gpr[4] = idx_bytes;
            CV_FN_HEAVY_ALLOC(ctx);
            drain_trampoline(ctx);
            uint32_t idx_buf = (uint32_t)ctx->gpr[3];

            ctx->gpr[3] = 0u;
            ctx->gpr[4] = uv_bytes;
            CV_FN_HEAVY_ALLOC(ctx);
            drain_trampoline(ctx);
            uint32_t uv_buf = (uint32_t)ctx->gpr[3];

            uint32_t st = strips_arr + (i << 4);
            wr_u32(st + 0x0u, nvtx);
            vm_base[st + 0x4u] = (flag != 0u) ? 1u : 0u;
            vm_base[st + 0x5u] = 1u;
            wr_u32(st + 0x8u, idx_buf);
            wr_u32(st + 0xCu, uv_buf);

            if (idx_buf != 0u && idx_bytes != 0u)
                ppu_vm_move(idx_buf, cache_entry + rd_u32(rec + 4u), idx_bytes);
            if (uv_buf != 0u && uv_bytes != 0u)
                ppu_vm_move(uv_buf,  cache_entry + rd_u32(rec + 8u), uv_bytes);
        }
        ret_end = rd_u32(cache_entry + 4u);
    } else {
        /* Cache MISS path: parse strips from src+6, populate obj, and insert into cache */
        uint32_t ptr = src + 6u;
        uint32_t cache_bytes = 0xCu + nstrips * 12u;
        uint32_t hdr_flags = hdr & 0xC000u;
        uint32_t k2_stride = (hdr_flags == 0xC000u) ? 12u : (hdr_flags == 0x8000u) ? 10u : (hdr_flags == 0x4000u) ? 8u : 6u;
        float uv_div = (float)rd_u32(CV_HEAVY_STRIP_LIST_MGR + 4u);
        uint32_t uv_col = rd_u32(UV_COLOR);
        for (uint32_t i = 0; i < nstrips; ++i) {
            uint16_t raw = rd_u16(ptr);
            ptr += 2u;
            uint8_t is_neg = (raw & 0x8000u) ? 1u : 0u;
            uint32_t nvtx = is_neg ? (uint16_t)(0u - raw) : raw;
            uint32_t idx_bytes = nvtx << 2;
            uint32_t uv_bytes = nvtx * 12u;

            ctx->gpr[3] = 0u;
            ctx->gpr[4] = idx_bytes;
            CV_FN_HEAVY_ALLOC(ctx);
            drain_trampoline(ctx);
            uint32_t idx_buf = (uint32_t)ctx->gpr[3];

            ctx->gpr[3] = 0u;
            ctx->gpr[4] = uv_bytes;
            CV_FN_HEAVY_ALLOC(ctx);
            drain_trampoline(ctx);
            uint32_t uv_buf = (uint32_t)ctx->gpr[3];

            uint32_t st = strips_arr + (i << 4);
            wr_u32(st + 0x0u, nvtx);
            vm_base[st + 0x4u] = is_neg;
            vm_base[st + 0x5u] = (nvtx > 0u) ? 1u : 0u;
            wr_u32(st + 0x8u, idx_buf);
            wr_u32(st + 0xCu, uv_buf);

            for (uint32_t k = 0; k < nvtx; ++k) {
                uint32_t v_idx = rd_u16(ptr + 0u);
                float u_f = (float)rd_u16(ptr + 2u) / uv_div;
                float v_f = (float)rd_u16(ptr + 4u) / uv_div;
                ptr += (k < 2u) ? 6u : k2_stride;
                if (idx_buf != 0u) wr_u32(idx_buf + (k << 2), v_idx);
                if (uv_buf != 0u) {
                    uint32_t uv_p = uv_buf + k * 12u;
                    wr_f32(uv_p + 0u, u_f);
                    wr_f32(uv_p + 4u, v_f);
                    wr_u32(uv_p + 8u, uv_col);
                }
            }
            cache_bytes += idx_bytes + uv_bytes;
        }
        ret_end = ptr;

        /* Insert built strips into the 200-slot cache via original helper */
        ctx->gpr[3] = src;
        ctx->gpr[4] = cache_bytes;
        ctx->gpr[5] = (uint64_t)(int64_t)(int16_t)free_slot;
        ctx->gpr[6] = ptr;
        ctx->gpr[7] = nstrips;
        CV_FN_HEAVY_CACHE_INS(ctx);
        drain_trampoline(ctx);
        uint32_t ce = (uint32_t)ctx->gpr[3];
        if (ce != 0u) {
            wr_u32(ce + 0x0u, src);
            wr_u32(ce + 0x4u, ptr);
            wr_u32(ce + 0x8u, nstrips);
            uint32_t data_off = 0xCu + nstrips * 12u;
            for (uint32_t i = 0; i < nstrips; ++i) {
                uint32_t st = strips_arr + (i << 4);
                uint32_t nvtx = rd_u32(st + 0x0u);
                uint16_t flag = vm_base[st + 0x4u];
                uint32_t idx_buf = rd_u32(st + 0x8u);
                uint32_t uv_buf  = rd_u32(st + 0xCu);
                uint32_t rec = ce + 0xCu + i * 12u;
                wr_u16(rec + 0u, flag);
                wr_u16(rec + 2u, (uint16_t)nvtx);
                uint32_t idx_bytes = nvtx << 2;
                wr_u32(rec + 4u, data_off);
                if (idx_buf != 0u && idx_bytes != 0u)
                    ppu_vm_move(ce + data_off, idx_buf, idx_bytes);
                data_off += idx_bytes;
                uint32_t uv_bytes = nvtx * 12u;
                wr_u32(rec + 8u, data_off);
                if (uv_buf != 0u && uv_bytes != 0u)
                    ppu_vm_move(ce + data_off, uv_buf, uv_bytes);
                data_off += uv_bytes;
            }
        }
    }

    uint32_t list_mgr = rd_u32(CV_HEAVY_STRIP_LIST_MGR);
    if (list_mgr != 0u) {
        uint32_t cnt = rd_u32(list_mgr + 0x20u);
        uint32_t cap = rd_u32(list_mgr + 0x24u);
        uint32_t arr = rd_u32(list_mgr + 0x2Cu);
        if (cnt >= cap) {
            uint32_t new_cap = cap + 0x10u;
            uint32_t new_bytes = new_cap << 2;
            ctx->gpr[3] = CV_HEAVY_LIST_ALLOC_CTX;
            CV_FN_HEAVY_GET_ALLOC(ctx);
            drain_trampoline(ctx);
            uint32_t alloc_obj = (uint32_t)ctx->gpr[3];
            uint32_t vt = rd_u32(alloc_obj);
            ctx->gpr[3] = alloc_obj;
            ctx->gpr[4] = new_bytes;
            ctx->gpr[5] = 0x10u;
            ctx->ctr = rd_u32(rd_u32(vt + 0x1Cu));
            ps3_indirect_call(ctx);
            drain_trampoline(ctx);
            uint32_t new_arr = (uint32_t)ctx->gpr[3];
            if (new_arr != 0u) std::memset(vm_base + new_arr, 0, new_bytes);
            if (arr != 0u && cnt != 0u && new_arr != 0u)
                std::memcpy(vm_base + new_arr, vm_base + arr, cnt << 2);
            ctx->gpr[3] = CV_HEAVY_LIST_ALLOC_CTX;
            CV_FN_HEAVY_GET_ALLOC(ctx);
            drain_trampoline(ctx);
            alloc_obj = (uint32_t)ctx->gpr[3];
            vt = rd_u32(alloc_obj);
            ctx->gpr[3] = alloc_obj;
            ctx->gpr[4] = arr;
            ctx->ctr = rd_u32(rd_u32(vt + 0x28u));
            ps3_indirect_call(ctx);
            drain_trampoline(ctx);
            wr_u32(list_mgr + 0x2Cu, new_arr);
            wr_u32(list_mgr + 0x24u, new_cap);
            arr = new_arr;
        }
        wr_u32(list_mgr + 0x20u, cnt + 1u);
        wr_u32(arr + (cnt << 2), obj);
    } else if (obj != 0u) {
        uint32_t vt = rd_u32(obj);
        ctx->gpr[3] = obj;
        ctx->ctr = rd_u32(rd_u32(vt));
        ps3_indirect_call(ctx);
        drain_trampoline(ctx);
    }
    wr_u32(CV_HEAVY_STRIP_LIST_MGR + 4u, 0x3FFu);

    ctx->lr = saved_lr;
    ctx->gpr[3] = ret_end;
}

void CV_FN_HEAVY_SKIN_BLEND(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_SKIN_BLEND(ctx); return; }
    uint32_t obj   = (uint32_t)ctx->gpr[3];
    int32_t  count = (int32_t)ctx->gpr[4];
    uint32_t cmd   = (uint32_t)ctx->gpr[5];
    if (cmd == 0u) return;

    uint64_t saved_lr = ctx->lr;
    CV_FN_HEAVY_SKIN_PUSH(ctx);
    drain_trampoline(ctx);

    ctx->gpr[3] = obj;
    ctx->gpr[4] = (uint64_t)(int64_t)count;
    ctx->gpr[5] = cmd;
    CV_FN_HEAVY_SKIN_PREP(ctx);
    drain_trampoline(ctx);

    uint32_t cur_cmd = cmd;
    wr_u32(CV_HEAVY_SKIN_PTR, cur_cmd);
    uint32_t node = rd_u32(rd_u32(obj + 0x2D8u) + 0xCu);
    float one_f = rd_f32(CV_HEAVY_SKIN_ONE_F);

    for (int32_t i = 0; i < count; ++i) {
        uint32_t op = rd_u32(cur_cmd);
        cur_cmd += 4u;
        wr_u32(CV_HEAVY_SKIN_PTR, cur_cmd);
        if (op != 0u) {
            if ((op & 2u) == 0u) {
                cur_cmd += 4u;
                wr_u32(CV_HEAVY_SKIN_PTR, cur_cmd);
            } else {
                uint32_t mesh_slot = rd_u32(node + 0x4u);
                uint32_t src_vtx   = rd_u32(mesh_slot);
                uint32_t buf_idx   = rd_u32(cur_cmd);
                cur_cmd += 4u;
                wr_u32(CV_HEAVY_SKIN_PTR, cur_cmd);

                uint32_t dst_vtx = rd_u32(CV_HEAVY_SKIN_PTR + 0xC14u + (buf_idx << 2));
                wr_u32(mesh_slot, dst_vtx);

                int32_t nvtx = (int32_t)rd_u32(cur_cmd);
                cur_cmd += 4u;
                wr_u32(CV_HEAVY_SKIN_PTR, cur_cmd);

                std::memcpy(vm_base + dst_vtx, vm_base + src_vtx, 8);
                uint32_t dst_p = dst_vtx + 0x40u;
                uint32_t src_p = src_vtx + 0x40u;
                uint32_t cur_mat_def = rd_u32(CV_HEAVY_SKIN_CUR_MAT);

                /* Cache last loaded bone matrices (host-endian floats) so consecutive
                 * vertices sharing the same bone avoid 25-50 bswap32 loads per vertex. */
                uint32_t c_m0_addr = 0xFFFFFFFFu;
                uint32_t c_m1_addr = 0xFFFFFFFFu;
                float M0[16], M1[16];
                auto load_mat = [](uint32_t m, float M[16]) {
                    for (uint32_t k = 0; k < 16u; ++k) M[k] = rd_f32(m + (k << 2));
                };

                for (int32_t v = 0; v < nvtx; ++v) {
                    int32_t wdesc = (int32_t)rd_u32(cur_cmd);
                    cur_cmd += 4u;

                    uint32_t w_idx = ((uint32_t)(wdesc >> 16) & 0xFFu);
                    int32_t  b_idx = wdesc >> 24;
                    float w = rd_f32(CV_HEAVY_SKIN_WTBL + (w_idx << 2));
                    uint32_t bone_entry = CV_HEAVY_SKIN_PTR + (uint32_t)(b_idx * 40);

                    float px = rd_f32(src_p + 0u),  py = rd_f32(src_p + 4u),  pz = rd_f32(src_p + 8u);
                    float nx = rd_f32(src_p + 16u), ny = rd_f32(src_p + 20u), nz = rd_f32(src_p + 24u);
                    src_p += 32u;

                    uint32_t m1 = rd_u32(bone_entry + 0xE18u);
                    if (m1 == 0u) m1 = cur_mat_def;
                    if (m1 != c_m1_addr) { c_m1_addr = m1; load_mat(m1, M1); }

                    if (w == one_f) {
                        wr_f32(dst_p + 0x00u, M1[0]*px + M1[4]*py + M1[8]*pz  + M1[12]);
                        wr_f32(dst_p + 0x04u, M1[1]*px + M1[5]*py + M1[9]*pz  + M1[13]);
                        wr_f32(dst_p + 0x08u, M1[2]*px + M1[6]*py + M1[10]*pz + M1[14]);
                        wr_f32(dst_p + 0x0Cu, M1[3]*px + M1[7]*py + M1[11]*pz + M1[15]);
                        wr_f32(dst_p + 0x10u, M1[0]*nx + M1[4]*ny + M1[8]*nz);
                        wr_f32(dst_p + 0x14u, M1[1]*nx + M1[5]*ny + M1[9]*nz);
                        wr_f32(dst_p + 0x18u, M1[2]*nx + M1[6]*ny + M1[10]*nz);
                    } else {
                        uint32_t m0 = rd_u32(bone_entry + 0xE14u);
                        if (m0 == 0u) m0 = cur_mat_def;
                        if (m0 != c_m0_addr) { c_m0_addr = m0; load_mat(m0, M0); }

                        float p0x = M0[0]*px + M0[4]*py + M0[8]*pz  + M0[12];
                        float p0y = M0[1]*px + M0[5]*py + M0[9]*pz  + M0[13];
                        float p0z = M0[2]*px + M0[6]*py + M0[10]*pz + M0[14];
                        float p1x = M1[0]*px + M1[4]*py + M1[8]*pz  + M1[12];
                        float p1y = M1[1]*px + M1[5]*py + M1[9]*pz  + M1[13];
                        float p1z = M1[2]*px + M1[6]*py + M1[10]*pz + M1[14];
                        wr_f32(dst_p + 0x00u, p0x + (p1x - p0x) * w);
                        wr_f32(dst_p + 0x04u, p0y + (p1y - p0y) * w);
                        wr_f32(dst_p + 0x08u, p0z + (p1z - p0z) * w);

                        float n0x = M0[0]*nx + M0[4]*ny + M0[8]*nz;
                        float n0y = M0[1]*nx + M0[5]*ny + M0[9]*nz;
                        float n0z = M0[2]*nx + M0[6]*ny + M0[10]*nz;
                        float n1x = M1[0]*nx + M1[4]*ny + M1[8]*nz;
                        float n1y = M1[1]*nx + M1[5]*ny + M1[9]*nz;
                        float n1z = M1[2]*nx + M1[6]*ny + M1[10]*nz;
                        wr_f32(dst_p + 0x10u, n0x + (n1x - n0x) * w);
                        wr_f32(dst_p + 0x14u, n0y + (n1y - n0y) * w);
                        wr_f32(dst_p + 0x18u, n0z + (n1z - n0z) * w);
                    }
                    dst_p += 32u;
                }
                wr_u32(CV_HEAVY_SKIN_PTR, cur_cmd);
                wr_u32(dst_p, 0xFFu);
            }
        }
        node += 0x34u;
    }

    CV_FN_HEAVY_SKIN_POP(ctx);
    drain_trampoline(ctx);
    ctx->lr = saved_lr;
}

void CV_FN_HEAVY_SHADER_APPLY(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_SHADER_APPLY(ctx); return; }
    uint32_t mat   = (uint32_t)ctx->gpr[3];
    uint32_t rctx  = (uint32_t)ctx->gpr[4];
    uint32_t mode  = (uint32_t)ctx->gpr[5];
    int32_t  pass  = (int32_t)ctx->gpr[6];

    wr_u32(mat + 0x4u, rd_u32(CV_HEAVY_SHDR_SEQ) + 1u);

    if (((rd_u32(mat + 0x1Cu) >> 29) & 1u) != 0u) {
        uint32_t p = rd_u32(rctx + 0x1428u) & 0xFFFFFFF0u;
        if (p != 0u && rd_u32(p) != 0u) {
            if (pass > 0xA && pass <= 0xC) {
                ctx->gpr[3] = 0u;
                return;
            }
        }
    }

    uint32_t cfg_ptr = rd_u32(CV_HEAVY_SHDR_CFG);
    if (vm_base[cfg_ptr + 0x390u] != 0u) {
        if (pass == 0x10 || pass == 0x12) {
            ctx->gpr[3] = 0u;
            return;
        }
    }

    uint32_t p_sub = rd_u32(rctx + 0x1420u) & 0xFFFFFFF0u;
    uint32_t sub_idx = rd_u32(p_sub);

    uint8_t want_tag = 0u;
    uint32_t tbl_off = 0u;
    if (pass == 0xB) {
        want_tag = (mode != 0u) ? 1u : 0u;
        tbl_off = 0u;
    } else if (pass == 0xC) {
        want_tag = (mode != 0u) ? 3u : 2u;
        tbl_off = 0u;
    } else if (pass == 0x10) {
        want_tag = (mode != 0u) ? 5u : 4u;
        tbl_off = 4u;
    } else {
        ctx->gpr[3] = 0u;
        return;
    }

    constexpr uint32_t KEY_F8 = 0x66F2A9A5u;
    constexpr uint32_t KEY_FC = 0x53E9B99Fu;
    if (rd_u32(rctx + 0x1F8u) != KEY_F8 || vm_base[rctx + 0x199u] != want_tag || rd_u32(rctx + 0x1FCu) != KEY_FC) {
        wr_u32(rctx + 0x1F8u, KEY_F8);
        vm_base[rctx + 0x199u] = want_tag;
        wr_u32(rctx + 0x1FCu, KEY_FC);
        wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);
    }

    uint32_t entry_val = rd_u32(CV_HEAVY_SHDR_TBL + tbl_off + (mode << 3) + (sub_idx << 4));
    uint32_t slot_off  = (entry_val & 0xFFFu) << 3;
    uint32_t new_128   = rd_u32(rctx + 0x220u + slot_off);
    uint32_t tag_118   = rd_u32(CV_HEAVY_SHDR_TAG);
    if (rd_u32(rctx + 0x128u) != new_128 || rd_u32(rctx + 0x118u) != tag_118) {
        wr_u32(rctx + 0x128u, new_128);
        wr_u32(rctx + 0x118u, tag_118);
        wr_u32(rctx + 0x11Cu, rlwimi32(rd_u32(rctx + 0x11Cu), 1u, 0, 12, 31));
    }

    wr_u32(rctx + 0x130u, rd_u32(mat + 0x24u));
    wr_u32(rctx + 0x11Cu, rlwimi32(rd_u32(rctx + 0x11Cu), 1u, 0, 12, 31));

    uint32_t m14 = rd_u32(mat + 0x14u);
    uint32_t f184 = rd_u32(rctx + 0x184u);
    f184 = rlwimi32(f184, m14, 20, 20, 20);
    f184 = rlwimi32(f184, 0u,  0,  3,  10);
    f184 = rlwimi32(f184, m14, 2,  7,  10);
    f184 = rlwimi32(f184, m14, 3,  11, 18);
    f184 = rlwimi32(f184, m14, 26, 19, 19);
    f184 |= 0x80000000u;
    wr_u32(rctx + 0x184u, f184);

    uint32_t n_params = (rd_u32(mat + 0x18u) >> 23) & 0x1FFu;
    uint32_t p_arr = rd_u32(mat + 0x30u);
    for (uint32_t i = 0; i < n_params; ++i) {
        uint32_t rec = p_arr + i * 12u;
        uint32_t k = (rd_u32(rec) & 0xFFFu) << 3;
        uint32_t dst = rctx + 0x220u + k;
        wr_u32(dst + 0u, rd_u32(rec + 4u));
        wr_u32(dst + 4u, rd_u32(rec + 8u));
    }

    wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);

    uint64_t saved_lr = ctx->lr;
    ctx->gpr[3] = mat;
    ctx->gpr[4] = rctx;
    CV_FN_HEAVY_SHADER_COPY(ctx);
    drain_trampoline(ctx);
    ctx->lr = saved_lr;
    ctx->gpr[3] = 1u;
}

/* ============================================================================
 * Batch 6: CV_FN_HEAVY_RENDER_STATE (JP 0027DB40 / US 0027D250 / EU 0027F210)
 * Prepares/deduplicates shader state packet before each draw call.
 * ============================================================================ */
void CV_FN_HEAVY_RENDER_STATE(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_RENDER_STATE(ctx); return; }
    uint32_t rctx = (uint32_t)ctx->gpr[3];
    uint32_t arg4 = (uint32_t)ctx->gpr[4];
    uint32_t arg5 = (uint32_t)ctx->gpr[5];
    uint64_t saved_lr = ctx->lr;

    uint32_t r29_ptr = arg4 + arg5 * 40u + 0x1Cu;

    auto alloc_bump = [&](uint32_t sz) -> uint32_t {
        uint32_t cur = rd_u32(rctx + 0x14u);
        uint32_t end = rd_u32(rctx + 0x18u);
        if (cur + sz > end) {
            ctx->gpr[3] = rd_u32(CV_B6_ALLOC_GLOB);
            ctx->gpr[4] = 0x1000u;
            CV_B6_ALLOC_FN(ctx);
            drain_trampoline(ctx);
            cur = (uint32_t)ctx->gpr[3];
            wr_u32(rctx + 0x18u, cur ? (cur + 0x1000u) : 0u);
        }
        wr_u32(rctx + 0x14u, cur + sz);
        return cur;
    };

    auto push_undo = [&](uint32_t tag, uint32_t src_off) {
        if ((rd_u32(rctx + 0x4Cu) & 0x80u) == 0u) return;
        uint32_t cnt = rd_u32(rctx + 0x5Cu);
        uint32_t entry = rctx + 0x30D44u + cnt * 12u;
        wr_u32(entry + 0x0u, tag << 1);
        wr_u32(entry + 0x4u, rd_u32(rctx + src_off));
        wr_u32(entry + 0x8u, rd_u32(rctx + src_off + 4u));
        wr_u32(rctx + 0x5Cu, cnt + 1u);
    };

    if (rd_u32(rctx + 0x160u) != 0u) {
        wr_u32(rctx + 0x160u, 0u);
        uint32_t dst = alloc_bump(0x50u);
        wr_u32(rctx + 0x1C8u, dst);
        std::memcpy(vm_base + dst, vm_base + rctx + 0x134u, 0x50u);
    }

    uint32_t v180 = rd_u32(rctx + 0x180u);
    uint32_t v17c = rd_u32(rctx + 0x17Cu);
    if (rd_u32(rctx + 0xB0u) != v180 || rd_u32(rctx + 0xACu) != v17c) {
        wr_u32(rctx + 0xB0u, v180);
        wr_u32(rctx + 0xACu, v17c);
        uint32_t dst = alloc_bump(0x50u);
        std::memcpy(vm_base + dst, vm_base + rctx + 0x64u, 0x50u);
        wr_u32(rctx + 0xB8u, dst);
    }

    {
        uint32_t c8 = rd_u32(rctx + 0x1C8u);
        uint32_t shdr_mgr = rd_u32(CV_B6_SHDR_MGR);
        for (uint32_t i = 0; i < 4u; ++i) {
            uint32_t v = rd_u32(rctx + 0x1E8u + i * 4u);
            uint8_t flag = 0u;
            if (v != 0u) {
                uint32_t p = rd_u32(shdr_mgr + ((v & 0xFFFu) << 3) + 0x58u);
                if (vm_base[p + 0x24u] != 0u) flag = 1u;
            }
            vm_base[c8 + 0x24u + i] = flag;
        }
    }

    uint32_t m18 = rd_u32(r29_ptr + 0x18u);
    if (m18 != 0u) {
        if ((m18 & 0xFFFu) != 0u) {
            uint32_t val = rd_u32(rctx + 0x220u + ((m18 & 0xFFFu) << 3));
            if (rd_u32(rctx + 0x12Cu) != val) {
                wr_u32(rctx + 0x12Cu, val);
                wr_u32(rctx + 0x11Cu, (rd_u32(rctx + 0x11Cu) & 0xFFF00000u) | 1u);
                m18 = rd_u32(r29_ptr + 0x18u);
            }
        }
        if (((m18 >> 22) & 0x3FFu) != 0u) {
            uint32_t val = rd_u32(rctx + 0x220u + (((m18 >> 22) & 0x3FFu) << 3));
            if (rd_u32(rctx + 0x128u) != val) {
                wr_u32(rctx + 0x128u, val);
                wr_u32(rctx + 0x11Cu, (rd_u32(rctx + 0x11Cu) & 0xFFF00000u) | 1u);
                m18 = rd_u32(r29_ptr + 0x18u);
            }
        }
        if (((m18 >> 12) & 0x3FFu) != 0u) {
            uint32_t val = rd_u32(rctx + 0x220u + (((m18 >> 12) & 0x3FFu) << 3));
            if (rd_u32(rctx + 0x130u) != val) {
                wr_u32(rctx + 0x130u, val);
                wr_u32(rctx + 0x11Cu, (rd_u32(rctx + 0x11Cu) & 0xFFF00000u) | 1u);
            }
        }
    }

    {
        uint32_t f11c = rd_u32(rctx + 0x11Cu);
        if ((f11c & 0x000FFFFFu) != 0u) {
            wr_u32(rctx + 0x11Cu, f11c & 0xFFF00000u);
            uint32_t dst = alloc_bump(0x20u);
            wr_u32(rctx + 0x1C0u, dst);
            std::memcpy(vm_base + dst, vm_base + rctx + 0x118u, 0x1Cu);
            wr_u32(rctx + 0x1D8u, 0u);
            wr_u32(rctx + 0x1D0u, 0u);
            wr_u32(rctx + 0x1E4u, 0u);
            wr_u32(rctx + 0x1DCu, 0u);
        }
    }

    uint32_t p1c0 = rd_u32(rctx + 0x1C0u);
    uint32_t r9 = rd_u32(rctx + 0x184u);
    {
        uint32_t v10 = rd_u32(rd_u32(p1c0 + 0x10u) + 0x10u);
        uint32_t b31 = (v10 >> 31) & 1u;
        if (((r9 >> 29) & 1u) != b31) {
            r9 = (r9 & ~(1u << 29)) | (b31 << 29) | 0x80000000u;
            wr_u32(rctx + 0x184u, r9);
        }
    }

    uint32_t r10 = rd_u32(rctx + 0x10u);
    {
        uint32_t v18 = rd_u32(rd_u32(p1c0 + 0x18u) + 0x10u);
        if (((v18 >> 26) & 7u) == 0u) {
            uint32_t tgt = rd_u32(r10 + 0x1DB0u);
            if (rd_u32(rctx + 0x1FC8u) != tgt) {
                push_undo(0x3B5u, 0x1FC8u);
                r10 = rd_u32(rctx + 0x10u);
                r9 = rd_u32(rctx + 0x184u) | 0xC0000000u;
                wr_u32(rctx + 0x1FCCu, 0x5A0763B6u);
                wr_u32(rctx + 0x1FC8u, rd_u32(r10 + 0x1DB0u));
                wr_u32(rctx + 0x184u, r9);
            }
        } else {
            uint32_t tgt = rd_u32(r10 + 0x1DA8u);
            if (rd_u32(rctx + 0x1FC8u) != tgt) {
                push_undo(0x3B5u, 0x1FC8u);
                r10 = rd_u32(rctx + 0x10u);
                r9 = rd_u32(rctx + 0x184u) | 0xC0000000u;
                wr_u32(rctx + 0x1FCCu, 0x3B5u);
                wr_u32(rctx + 0x1FC8u, rd_u32(r10 + 0x1DA8u));
                wr_u32(rctx + 0x184u, r9);
            }
        }
    }

    {
        uint32_t fd0 = rd_u32(rctx + 0xD0u);
        if ((fd0 >> 28) & 1u) {
            wr_u32(rctx + 0xD0u, fd0 & ~(1u << 28));
            uint32_t dst = alloc_bump(0x60u);
            wr_u32(rctx + 0x1CCu, dst);
            std::memcpy(vm_base + dst, vm_base + rctx + 0xBCu, 0x5Cu);
            wr_u32(rctx + 0x1D4u, 0u);
            wr_u32(rctx + 0x1E0u, 0u);
            r9 = rd_u32(rctx + 0x184u);
            r10 = rd_u32(rctx + 0x10u);
        }
    }

    if ((r9 & 0x80000000u) == 0u) {
        ctx->lr = saved_lr;
        ctx->gpr[3] = 1u;
        return;
    }

    uint32_t r29_flag = (r9 >> 12) & 1u;
    uint32_t b11      = (r9 >> 11) & 1u;
    uint32_t r28_byte = (r9 >> 13) & 0xFFu;
    uint32_t r27_byte = (r9 >> 21) & 0xFFu;
    {
        uint32_t p1cc0 = rd_u32(rd_u32(rctx + 0x1CCu));
        if (p1cc0 == 0u || (rd_u32(p1cc0 + 0x20u) & 0x20u) == 0u) {
            r29_flag = 0u;
        }
    }

    auto update_d08_params = [&](float f31, float f30) {
        uint32_t s574 = rd_u32(rd_u32(rctx + 0x8u) + 0x574u);
        uint32_t nbytes = (uint32_t)rd_u16(s574 + 0x18u) << 2;
        uint32_t aligned = (nbytes + 0xFu) & ~0xFu;
        uint32_t dst = alloc_bump(aligned);
        wr_u32(rctx + 0xD08u, dst);
        wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0x80000000u);
        if (dst != 0u) {
            std::memcpy(vm_base + dst, vm_base + rd_u32(s574 + 0x24u), nbytes);
            wr_f32(dst + 0x0u, f31);
            wr_u32(dst + 0x4u, 0u);
            wr_u32(dst + 0x8u, 0u);
            wr_f32(dst + 0xCu, f30);
            wr_u32(dst + 0x10u, rd_u32(rctx + 0x1ACu));
        }
    };

    if (b11 == 0u) {
        uint32_t tgt = rd_u32(r10 + 0x1F30u);
        if (rd_u32(rctx + 0x2150u) != tgt) {
            push_undo(0x3E6u, 0x2150u);
            r10 = rd_u32(rctx + 0x10u);
            wr_u32(rctx + 0x2154u, 0x3E6u);
            wr_u32(rctx + 0x2150u, rd_u32(r10 + 0x1F30u));
            wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);
        }
    } else if (((r9 >> 29) & 1u) != 0u) {
        float c0 = rd_f32(CV_B6_FCONST_ADDR + 0u);
        float c1 = rd_f32(CV_B6_FCONST_ADDR + 4u);
        float c2 = rd_f32(CV_B6_FCONST_ADDR + 8u);
        float f31 = (float)r28_byte * c0;
        float f30 = c2 / (c1 - f31);
        if (r29_flag != 0u) {
            r27_byte = 4u;
            r28_byte = 0u;
            uint32_t tgt = rd_u32(r10 + 0x1F78u);
            if (rd_u32(rctx + 0x2150u) != tgt) {
                push_undo(0x3E6u, 0x2150u);
                r10 = rd_u32(rctx + 0x10u);
                wr_u32(rctx + 0x2154u, 0xCE03A3EFu);
                wr_u32(rctx + 0x2150u, rd_u32(r10 + 0x1F78u));
                wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);
            }
        } else {
            uint32_t tgt = rd_u32(r10 + 0x1F80u);
            if (rd_u32(rctx + 0x2150u) != tgt) {
                push_undo(0x3E6u, 0x2150u);
                r10 = rd_u32(rctx + 0x10u);
                wr_u32(rctx + 0x2154u, 0xCD3AD3F0u);
                wr_u32(rctx + 0x2150u, rd_u32(r10 + 0x1F80u));
                wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);
            }
        }
        uint32_t p_ae8 = rd_u32(rctx + 0xD08u) & 0xFFFFFFF0u;
        if (rd_f32(p_ae8 + 0xCu) != f30 || rd_f32(p_ae8 + 0x0u) != f31) {
            update_d08_params(f31, f30);
        }
    } else if (r29_flag != 0u) {
        uint32_t tgt = rd_u32(r10 + 0x1F30u);
        if (rd_u32(rctx + 0x2150u) != tgt) {
            push_undo(0x3E6u, 0x2150u);
            r10 = rd_u32(rctx + 0x10u);
            wr_u32(rctx + 0x2154u, 0x3E6u);
            wr_u32(rctx + 0x2150u, rd_u32(r10 + 0x1F30u));
            wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);
        }
    } else {
        uint32_t lut_val = rd_u32(CV_B6_SHDR_LUT + (r27_byte << 2));
        uint32_t off8 = (lut_val & 0xFFFu) << 3;
        uint32_t tgt = rd_u32(r10 + off8);
        if (rd_u32(rctx + 0x2150u) != tgt) {
            push_undo(0x3E6u, 0x2150u);
            r10 = rd_u32(rctx + 0x10u);
            uint32_t new_tag = ((lut_val & 0xFFFFF000u) ^ 0x84F11000u) | (lut_val & 0xFFFu);
            wr_u32(rctx + 0x2150u, rd_u32(r10 + off8));
            wr_u32(rctx + 0x184u, rd_u32(rctx + 0x184u) | 0xC0000000u);
            wr_u32(rctx + 0x2154u, new_tag);
        }
        float c0 = rd_f32(CV_B6_FCONST_ADDR + 0u);
        float c1 = rd_f32(CV_B6_FCONST_ADDR + 4u);
        float c2 = rd_f32(CV_B6_FCONST_ADDR + 8u);
        float f31 = (float)r28_byte * c0;
        float f30 = c2 / (c1 - f31);
        uint32_t p_ae8 = rd_u32(rctx + 0xD08u) & 0xFFFFFFF0u;
        if (rd_f32(p_ae8 + 0x0u) != f31) {
            update_d08_params(f31, f30);
        }
    }

    uint32_t f184 = rd_u32(rctx + 0x184u);
    if ((f184 & 0x40000000u) != 0u) {
        wr_u32(rctx + 0x184u, f184 & ~0x40000000u);
        ctx->gpr[3]  = rd_u32(CV_B6_SHDR_MGR);
        ctx->gpr[4]  = rd_u32(rctx + 0x1F8u);
        ctx->gpr[5]  = arg5;
        ctx->gpr[6]  = rctx + 0x220u;
        ctx->gpr[7]  = rctx + 0x1E8u;
        ctx->gpr[8]  = rd_u32(rctx + 0x1A0u);
        ctx->gpr[9]  = rd_u32(rctx + 0x1A4u);
        ctx->gpr[10] = rd_u32(rctx + 0x1FCu);
        CV_B6_SHDR_LOOKUP_FN(ctx);
        drain_trampoline(ctx);
        wr_u32(rctx + 0x188u, (uint32_t)ctx->gpr[3]);
        f184 = rd_u32(rctx + 0x184u);
    }

    uint32_t prog = rd_u32(rctx + 0x188u);
    if (prog == 0u) {
        ctx->lr = saved_lr;
        ctx->gpr[3] = 0u;
        return;
    }

    f184 &= 0x7FFFFFFFu;
    wr_u32(rctx + 0x184u, f184);

    uint32_t nparams = rd_u32(prog + 0x20u);
    uint32_t base_sz = (nparams - 1u) << 3;
    uint32_t alloc_sz = (base_sz + 0x1Fu) & ~0xFu;
    uint32_t pkt_sz   = base_sz + 0x10u;
    uint32_t dst = alloc_bump(alloc_sz);

    uint32_t word0 = (f184 & 0xE0000FFFu)
                   | ((r27_byte & 0xFFu) << 21)
                   | ((r28_byte & 0xFFu) << 13)
                   | ((r29_flag & 1u)    << 12);
    wr_u32(dst + 0x0u, word0);
    wr_u32(dst + 0x4u, prog);

    uint32_t p_arr = rd_u32(prog + 0x1Cu);
    for (uint32_t i = 0; i < nparams; ++i) {
        uint32_t slot = (rd_u32(p_arr + i * 4u) & 0xFFFu) << 3;
        wr_u32(dst + 8u  + i * 8u, rd_u32(rctx + 0x220u + slot));
        wr_u32(dst + 12u + i * 8u, rd_u32(rctx + 0x224u + slot));
    }

    uint32_t prev = rd_u32(rctx + 0x1C4u);
    if (prev == 0u || rd_u32(prev + 0x4u) != prog || std::memcmp(vm_base + prev, vm_base + dst, pkt_sz) != 0) {
        wr_u32(rctx + 0x1C4u, dst);
        wr_u32(rctx + 0x1D0u, 0u);
        wr_u32(rctx + 0x1DCu, 0u);
    }

    ctx->lr = saved_lr;
    ctx->gpr[3] = 1u;
}

/* ============================================================================
 * Batch 6: CV_FN_HEAVY_SPU_DISPATCH (JP 00528374 / US 00527A84 / EU 00529A44)
 * Splits render command tree into up to 39 SPU jobs and dispatches to spu_0009.
 * ============================================================================ */
void CV_FN_HEAVY_SPU_DISPATCH(ppu_context* ctx)
{
    if (!native_heavy()) { CV_OG_HEAVY_SPU_DISPATCH(ctx); return; }
    uint32_t mgr = (uint32_t)ctx->gpr[3];
    uint64_t saved_lr = ctx->lr;
    uint64_t saved_sp = ctx->gpr[1];
    /* Reserve small guest stack frame for PPU callee out-params (sp+0x70, sp+0xB0, sp+0xF0) */
    uint32_t sp = (uint32_t)(saved_sp - 0x140u);
    ctx->gpr[1] = sp;

    uint32_t gcm_ctx = mgr + 0x445464u;

    auto call_ppu = [&](void (*fn)(ppu_context*)) {
        fn(ctx);
        drain_trampoline(ctx);
    };

    /* Initial GCM state setup on gcm_ctx */
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 0x200u; ctx->gpr[5] = 0u; call_ppu(CV_B6_GCM_0);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 0u; call_ppu(CV_B6_GCM_1);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 0u; ctx->gpr[5] = 0u; ctx->gpr[6] = 0u;
    ctx->gpr[7] = 0u; ctx->gpr[8] = 0u; ctx->gpr[9] = 0u; call_ppu(CV_B6_GCM_2);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 1u; call_ppu(CV_B6_GCM_3);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 0xFFFFu; call_ppu(CV_B6_GCM_4);
    ctx->gpr[3] = gcm_ctx;
    ctx->gpr[4] = rd_u16(mgr + 0x445AA8u);
    ctx->gpr[5] = rd_u16(mgr + 0x445AAAu);
    call_ppu(CV_B6_GCM_5);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 2u; call_ppu(CV_B6_GCM_6);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 1u; call_ppu(CV_B6_GCM_7);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 0u; ctx->gpr[5] = 1u; call_ppu(CV_B6_GCM_8);
    ctx->gpr[3] = gcm_ctx; ctx->gpr[4] = 1u; call_ppu(CV_B6_GCM_9);

    for (uint32_t i = 0; i < 16u; ++i) {
        ctx->gpr[3] = gcm_ctx;
        ctx->gpr[4] = i;
        ctx->gpr[5] = rd_u32(mgr + 0x445B38u) & 0xFFu;
        ctx->gpr[6] = 1u;
        ctx->gpr[7] = 1u;
        call_ppu(CV_B6_GCM_A);

        uint32_t c04 = rd_u32(mgr + 0x445C04u);
        uint32_t en = (c04 != 0u) ? 1u : 0u;
        ctx->gpr[3]  = gcm_ctx;
        ctx->gpr[4]  = i;
        ctx->gpr[5]  = en;
        ctx->gpr[6]  = en;
        ctx->gpr[7]  = en;
        ctx->gpr[8]  = rd_u32(mgr + 0x445C08u) & 0xFFu;
        ctx->gpr[9]  = rd_u32(mgr + 0x445C0Cu) & 0xFFu;
        ctx->gpr[10] = rd_u32(mgr + 0x445C10u) & 0xFFu;
        call_ppu(CV_B6_GCM_B);
    }

    /* Zero 39 SPU job structs (0x12BC bytes each) directly in native memory */
    uint32_t job_ptr_arr = mgr + 0x445534u;
    for (uint32_t i = 0; i < 0x27u; ++i) {
        uint32_t jp = rd_u32(job_ptr_arr + i * 4u);
        std::memset(vm_base + jp, 0, 0x12BCu);
    }

    uint32_t root_idx = rd_u32(mgr + 0x33E80u);
    uint32_t root_beg = rd_u32(mgr + 0x433E98u + (root_idx << 2));
    uint32_t root_cnt = rd_u32(mgr + 0x433EA0u + (root_idx << 2));
    uint32_t root_end = root_beg + (root_cnt << 3);

    /* Pass 1: count total commands across nested command lists (pure native stack!) */
    struct WalkFrame { uint32_t tag; uint32_t cur; uint32_t end; };
    WalkFrame wf[256];
    int32_t depth = 0;
    wf[0] = { 0u, root_beg, root_end };
    uint32_t total_cmds = 0u;

    for (;;) {
        uint32_t entry = wf[depth].cur;
        wf[depth].cur = entry + 8u;
        if (entry >= wf[depth].end) {
            entry = 0u;
            while (depth > 0) {
                --depth;
                if (wf[depth].cur < wf[depth].end) {
                    entry = wf[depth].cur;
                    wf[depth].cur = entry + 8u;
                    break;
                }
            }
        }
        if (entry == 0u) break;
        uint32_t cmd = rd_u32(entry + 4u);
        uint32_t type = (rd_u32(cmd) >> 12) & 0xFu;
        if (type == 6u) {
            ++depth;
            uint32_t sub_beg = rd_u32(cmd + 8u);
            uint32_t sub_cnt = rd_u32(cmd + 0xCu);
            wf[depth].tag = rd_u32(cmd + 4u);
            wf[depth].cur = sub_beg;
            wf[depth].end = sub_beg + (sub_cnt << 3);
        }
        ++total_cmds;
    }

    uint32_t max_chunks = (total_cmds < 0x80u) ? 1u : 0x27u;
    uint32_t chunk_sz = total_cmds / max_chunks;
    uint32_t rem_cmds = total_cmds - chunk_sz * max_chunks;

    /* Pass 2: partition command tree into chunks and snapshot walk state into jobs */
    uint8_t local_buf[0xECC];
    std::memset(local_buf, 0, sizeof(local_buf));
    auto buf_wr32 = [&](uint32_t off, uint32_t v) {
        uint32_t be = __builtin_bswap32(v);
        std::memcpy(local_buf + off, &be, 4);
    };

    uint32_t job0 = rd_u32(job_ptr_arr);
    wr_u32(job0 + 0x238u, root_beg);
    wr_u32(job0 + 0x23Cu, root_end);

    depth = 0;
    wf[0] = { 0u, root_beg, root_end };
    buf_wr32(0x220u, root_beg);
    buf_wr32(0x224u, root_end);
    buf_wr32(0xE1Cu, 0u);

    uint32_t num_chunks = 1u;
    uint32_t cur_chunk_cmds = 0u;
    uint32_t cur_count = 0u;
    uint32_t seen_total = 0u;
    uint32_t target_sz = chunk_sz;

    if (max_chunks > 1u) {
        for (;;) {
            uint32_t prev_count = cur_count;
            uint32_t entry = wf[depth].cur;
            wf[depth].cur = entry + 8u;
            buf_wr32(0x220u + (uint32_t)depth * 12u, wf[depth].cur);
            if (entry >= wf[depth].end) {
                entry = 0u;
                while (depth > 0) {
                    --depth;
                    buf_wr32(0xE1Cu, (uint32_t)depth);
                    if (wf[depth].cur < wf[depth].end) {
                        entry = wf[depth].cur;
                        wf[depth].cur = entry + 8u;
                        buf_wr32(0x220u + (uint32_t)depth * 12u, wf[depth].cur);
                        break;
                    }
                }
            }
            if (entry == 0u) break;

            uint32_t cmd = rd_u32(entry + 4u);
            uint32_t type = (rd_u32(cmd) >> 12) & 0xFu;
            if (type == 6u) {
                ++depth;
                uint32_t sub_beg = rd_u32(cmd + 8u);
                uint32_t sub_cnt = rd_u32(cmd + 0xCu);
                uint32_t sub_end = sub_beg + (sub_cnt << 3);
                uint32_t sub_tag = rd_u32(cmd + 4u);
                wf[depth] = { sub_tag, sub_beg, sub_end };
                uint32_t boff = 0x21Cu + (uint32_t)depth * 12u;
                buf_wr32(boff + 0u, sub_tag);
                buf_wr32(boff + 4u, sub_beg);
                buf_wr32(boff + 8u, sub_end);
                buf_wr32(0xE1Cu, (uint32_t)depth);
            }

            ++cur_count;
            ++cur_chunk_cmds;
            ++seen_total;

            if (cur_count == target_sz) {
                uint32_t ctype = (rd_u32(cmd) >> 12) & 0xFu;
                if (ctype == 1u || ctype == 0u) {
                    if (num_chunks >= max_chunks) {
                        ctx->gpr[3] = CV_B6_LOG_OBJ;
                        ctx->gpr[4] = CV_B6_ERR_STR1;
                        call_ppu(CV_B6_LOG_ERR);
                    }
                    uint32_t prev_job = rd_u32(job_ptr_arr + (num_chunks - 1u) * 4u);
                    wr_u32(prev_job + 0xEE4u, cur_chunk_cmds);
                    uint32_t next_job = rd_u32(job_ptr_arr + num_chunks * 4u);
                    std::memcpy(vm_base + next_job + 0x18u, local_buf, 0xECCu);
                    ++num_chunks;
                    cur_chunk_cmds = 0u;
                    cur_count = 0u;
                    target_sz = (num_chunks == max_chunks - 1u) ? (chunk_sz + rem_cmds) : chunk_sz;
                    if (num_chunks == max_chunks) break;
                } else {
                    if (cur_count == 0u) {
                        ctx->gpr[3] = CV_B6_LOG_OBJ;
                        ctx->gpr[4] = CV_B6_ERR_STR2;
                        call_ppu(CV_B6_LOG_ERR);
                    }
                    cur_count = prev_count;
                }
            }
        }
    }

    {
        uint32_t last_job = rd_u32(job_ptr_arr + (num_chunks - 1u) * 4u);
        uint32_t rem_last = total_cmds - seen_total;
        wr_u32(last_job + 0xEE4u, rem_last);
        if (rem_last == 0u) {
            wr_u32(last_job + 0xEE4u, cur_chunk_cmds);
        }
    }

    wr_u32(mgr + 0x445484u, num_chunks);

    /* Allocate 0x4000-byte RSX command buffer slice per chunk (atomic) */
    uint32_t atomic_ea = mgr + 0x445454u;
    uint32_t buf_limit = rd_u32(mgr + 0x445458u);
    uint32_t buf_base  = rd_u32(mgr + 0x44545Cu);
    for (uint32_t i = 0; i < num_chunks; ++i) {
        uint32_t old_off;
        for (;;) {
            old_off = rd_u32(atomic_ea);
            ctx->reserve_addr = atomic_ea;
            ctx->reserve_value = old_off;
            int ok = ppu_stwcx32(atomic_ea, old_off, old_off + 0x4000u);
            ctx->reserve_addr = 0;
            if (ok) break;
        }
        uint32_t slice = 0u;
        if (old_off + 0x4000u < buf_limit) {
            slice = buf_base + old_off;
        }
        if (slice == 0u) {
            ctx->gpr[3] = CV_B6_LOG_OBJ;
            ctx->gpr[4] = CV_B6_ERR_STR3;
            call_ppu(CV_B6_LOG_ERR);
        }
        uint32_t jp = rd_u32(job_ptr_arr + i * 4u);
        wr_u32(jp + 0xEF0u, slice);
    }

    uint32_t active_spus = rd_u32(mgr + 0x445488u);
    if (active_spus > num_chunks) active_spus = num_chunks;
    if (num_chunks == 1u) active_spus = 1u;
    wr_u32(mgr + 0x44548Cu, active_spus);

    for (uint32_t i = 0; i < 0x27u; ++i) {
        wr_u32(mgr + 0x445494u + i * 4u, 0xFFFFFFFFu);
    }

    /* Safety guard: during save-library room reloads/warps, the SPURS render
     * taskset pointer (wrapper + 0x34) can transiently be NULL. Never emit
     * chained RSX JUMPs to unbuilt SPU command buffers if the taskset is NULL,
     * otherwise RSX parks forever waiting on tasks that CreateTask rejected. */
    uint32_t saved_wrap = 0u, saved_ts = 0u;
    {
        uint32_t smgr = rd_u32(CV_B6_SPU_MGR_PTR);
        saved_wrap = smgr ? rd_u32(smgr + 0x48u) : 0u;
        saved_ts   = saved_wrap ? rd_u32(saved_wrap + 0x34u) : 0u;
        if (saved_ts == 0u) {
            std::fprintf(stderr, "[SPU-DISPATCH-GUARD] skipping frame with null taskset (smgr=0x%08X wrap=0x%08X chunks=%u)\n",
                         smgr, saved_wrap, num_chunks);
            ctx->gpr[1] = saved_sp;
            ctx->lr = saved_lr;
            return;
        }
    }

    /* Chain RSX jump commands across chunks */
    for (uint32_t i = 0; i < num_chunks; ++i) {
        uint32_t jp = rd_u32(job_ptr_arr + i * 4u);
        wr_u32(sp + 0xF0u, 0u);
        ctx->gpr[3] = rd_u32(jp + 0xEF0u);
        ctx->gpr[4] = sp + 0xF0u;
        call_ppu(CV_B6_GCM_ADDR2OFF);

        ctx->gpr[3] = gcm_ctx;
        ctx->gpr[4] = rd_u32(sp + 0xF0u);
        call_ppu(CV_B6_GCM_JUMP);

        wr_u32(jp + 0xF08u, rd_u32(gcm_ctx + 8u));

        ctx->gpr[3] = jp;
        ctx->gpr[4] = rd_u32(jp + 0xEF0u);
        ctx->gpr[5] = 0x3FC0u;
        ctx->gpr[6] = CV_B6_GCM_CB_FN;
        call_ppu(CV_B6_GCM_INIT_CB);

        if (i >= active_spus) {
            ctx->gpr[3] = rd_u32(jp + 0xEF0u);
            ctx->gpr[4] = sp + 0xF0u;
            call_ppu(CV_B6_GCM_ADDR2OFF);
            ctx->gpr[3] = jp;
            ctx->gpr[4] = rd_u32(sp + 0xF0u);
            call_ppu(CV_B6_GCM_JUMP);
        }
    }

    ctx->gpr[3] = rd_u32(CV_B6_SPU_MGR_PTR);
    ctx->gpr[4] = 7u;
    call_ppu(CV_B6_SPU_MGR_PREP);
    uint32_t prep_ret = (uint32_t)ctx->gpr[3];

    for (uint32_t i = 0; i < 6u; ++i) {
        wr_u32(mgr + 0x4455F8u + i * 4u, 0u);
    }

    /* Populate per-chunk SPU job descriptors */
    {
        uint32_t v_545c = rd_u32(mgr + 0x44545Cu);
        uint32_t v_5458 = rd_u32(mgr + 0x445458u);
        uint32_t v_5118 = rd_u32(mgr + 0x445118u);
        uint32_t v_511c = rd_u32(mgr + 0x44511Cu);
        uint32_t v_5230 = rd_u32(mgr + 0x445230u);
        uint32_t v_5240 = rd_u32(mgr + 0x445240u);
        uint8_t  v_31   = vm_base[mgr + 0x31u];
        uint32_t v_5404 = rd_u32(mgr + 0x445404u);
        uint32_t v_5424_0 = rd_u32(mgr + 0x445424u);
        uint32_t v_5424_4 = rd_u32(mgr + 0x445428u);
        uint32_t v_5424_8 = rd_u32(mgr + 0x44542Cu);
        uint32_t v_5424_c = rd_u32(mgr + 0x445430u);
        uint32_t v_5410 = rd_u32(mgr + 0x445410u);
        uint32_t v_526c = rd_u32(mgr + 0x44526Cu);
        uint32_t v_5270 = rd_u32(mgr + 0x445270u);
        uint8_t  v_5681 = vm_base[mgr + 0x445681u];
        uint32_t v_56b8 = rd_u32(mgr + 0x4456B8u);
        uint32_t v_56bc = rd_u32(mgr + 0x4456BCu);
        uint32_t v_5684 = rd_u32(mgr + 0x445684u);
        uint32_t v_5688 = rd_u32(mgr + 0x445688u);
        uint32_t v_568c = rd_u32(mgr + 0x44568Cu);
        uint32_t v_5690 = rd_u32(mgr + 0x445690u);
        uint32_t v_55e0[6];
        for (uint32_t k = 0; k < 6u; ++k) v_55e0[k] = rd_u32(mgr + 0x4455E0u + k * 4u);

        for (uint32_t i = 0; i < num_chunks; ++i) {
            uint32_t jp = rd_u32(job_ptr_arr + i * 4u);
            wr_u32(jp + 0xEE8u, i);
            wr_u32(jp + 0xEECu, num_chunks - 1u);
            wr_u32(jp + 0xEF4u, v_545c);
            wr_u32(jp + 0xEF8u, mgr + 0x445454u);
            wr_u32(jp + 0xEFCu, v_5458);
            wr_u32(jp + 0xF00u, v_5118);
            wr_u32(jp + 0xF04u, v_511c);
            wr_u32(jp + 0xF0Cu, v_5230);
            wr_u32(jp + 0xF10u, mgr + 0x445234u);
            wr_u32(jp + 0xF14u, v_5240);
            wr_u32(jp + 0xF18u, i << 16);
            wr_u32(jp + 0xF1Cu, 0x4Au);
            vm_base[jp + 0x1224u] = v_31;
            wr_u32(jp + 0x1228u, v_5424_0);
            wr_u32(jp + 0x122Cu, v_5424_4);
            wr_u32(jp + 0x1230u, v_5424_8);
            wr_u32(jp + 0x1234u, v_5424_c);
            wr_u32(jp + 0x1238u, v_526c);
            wr_u32(jp + 0x123Cu, v_5270);
            wr_u32(jp + 0x1244u, mgr + 0x445400u);
            wr_u32(jp + 0x1248u, v_5404);
            wr_u32(jp + 0x124Cu, mgr + 0x44540Cu);
            wr_u32(jp + 0x1250u, v_5410);
            wr_u32(jp + 0x1254u, prep_ret + 0x40u);

            uint32_t obj = rd_u32(mgr + 0x4452C8u + i * 4u);
            uint32_t sub24 = rd_u32(obj + 0x24u);
            if (sub24 != 0u) {
                wr_u16(sub24 + 0x84u, 7u);
                wr_u32(obj + 0x3Cu, sub24);
            }
            wr_u32(jp + 0x1258u, obj + 0x38u);

            uint32_t v_125c = 0u;
            if (v_5681 != 1u) {
                v_125c = rd_u32(mgr + 0x4455D4u);
                wr_u16(v_125c + 0x84u, 7u);
            }
            wr_u32(jp + 0x125Cu, v_125c);

            for (uint32_t k = 0; k < 6u; ++k) {
                wr_u32(jp + 0x1260u + k * 4u, mgr + 0x4455F8u + k * 4u);
                wr_u32(jp + 0x1278u + k * 4u, v_55e0[k]);
            }
            wr_u32(jp + 0x1290u, 0u);
            wr_u32(jp + 0x1294u, mgr + 0x445408u);
            wr_u32(jp + 0x1298u, v_56b8);
            wr_u32(jp + 0x129Cu, mgr + 0x4456C0u);
            wr_u32(jp + 0x12A0u, v_56bc);
            vm_base[jp + 0x12A4u] = v_5681;
            wr_u32(jp + 0x12A8u, v_5684);
            wr_u32(jp + 0x12ACu, v_5688);
            wr_u32(jp + 0x12B0u, v_568c);
            wr_u32(jp + 0x12B4u, v_5690);
        }
    }

    /* Submit first batch of SPU tasks (0 .. active_spus - 1) */
    vm_base[mgr + 0x445184u] = 1u;
    wr_u32(mgr + 0x445180u, 0u);
    uint32_t cur_active = rd_u32(mgr + 0x44548Cu);
    uint64_t arg_pair = ((uint64_t)job_ptr_arr << 32) | (uint64_t)(mgr + 0x445180u);

    for (uint32_t i = 0; i < cur_active; ++i) {
        ctx->gpr[3] = sp + 0x70u;
        call_ppu(CV_B6_SPU_JOB_INIT);
        wr_u32(sp + 0x78u, (uint32_t)(arg_pair >> 32));
        wr_u32(sp + 0x7Cu, (uint32_t)arg_pair);
        wr_u32(sp + 0x80u, (uint32_t)(arg_pair >> 32));
        wr_u32(sp + 0x84u, (uint32_t)arg_pair);
        ctx->gpr[3] = sp + 0x70u;
        ctx->gpr[4] = CV_B6_SPU_IMG_ADDR;
        ctx->gpr[5] = 0u;
        call_ppu(CV_B6_SPU_JOB_SET);
        ctx->gpr[3] = rd_u32(CV_B6_SPU_MGR_PTR);
        ctx->gpr[4] = 1u;
        call_ppu(CV_B6_SPU_MGR_GET);
        wr_u32(mgr + 0x445530u, (uint32_t)ctx->gpr[3]);
        ctx->gpr[4] = sp + 0x70u;
        call_ppu(CV_B6_SPU_JOB_SUBMIT);
        wr_u32(mgr + 0x445494u + i * 4u, (uint32_t)ctx->gpr[3]);
        ctx->gpr[3] = sp + 0x70u;
        call_ppu(CV_B6_SPU_JOB_FINI);
        cur_active = rd_u32(mgr + 0x44548Cu);
    }

    /* Join first batch of SPU tasks.
     * CRITICAL: never pass slot_id == 0xFFFFFFFF (-1) to CV_B6_SPU_JOB_JOIN:
     * func_00279C70 indexes wrapper + 0x38 + slot_id*4, so -1 writes 0 to
     * wrapper + 0x34 — wiping the CellSpursTaskset* pointer and causing all
     * 36 remaining tasks in loop 2 to fail with "CreateTask REJECT null taskset"! */
    for (uint32_t i = 0; i < cur_active; ++i) {
        uint32_t slot_id = rd_u32(mgr + 0x445494u + i * 4u);
        if (slot_id != 0xFFFFFFFFu && slot_id < 128u) {
            ctx->gpr[3] = rd_u32(mgr + 0x445530u);
            ctx->gpr[4] = slot_id;
            ctx->gpr[5] = 1u;
            call_ppu(CV_B6_SPU_JOB_JOIN);
        }
        wr_u32(mgr + 0x445494u + i * 4u, 0xFFFFFFFFu);
        cur_active = rd_u32(mgr + 0x44548Cu);
    }
    if (saved_wrap && saved_ts && rd_u32(saved_wrap + 0x34u) == 0u) {
        wr_u32(saved_wrap + 0x34u, saved_ts);
        std::fprintf(stderr, "[SPU-DISPATCH-GUARD] restored wiped taskset 0x%08X on wrap=0x%08X\n", saved_ts, saved_wrap);
    }

    /* Submit remaining SPU tasks (cur_active .. num_chunks - 1) */
    uint32_t sync_addr = mgr + 0x445180u;
    for (uint32_t i = cur_active; i < num_chunks; ++i) {
        ctx->gpr[3] = sp + 0xB0u;
        call_ppu(CV_B6_SPU_JOB_INIT);
        wr_u32(sp + 0xB8u, (uint32_t)(arg_pair >> 32));
        wr_u32(sp + 0xBCu, (uint32_t)arg_pair);
        wr_u32(sp + 0xC0u, 0u);
        wr_u32(sp + 0xC4u, sync_addr);
        ctx->gpr[3] = sp + 0xB0u;
        ctx->gpr[4] = CV_B6_SPU_IMG_ADDR;
        ctx->gpr[5] = 0u;
        call_ppu(CV_B6_SPU_JOB_SET);
        ctx->gpr[3] = rd_u32(CV_B6_SPU_MGR_PTR);
        ctx->gpr[4] = 1u;
        call_ppu(CV_B6_SPU_MGR_GET);
        wr_u32(mgr + 0x445530u, (uint32_t)ctx->gpr[3]);
        ctx->gpr[4] = sp + 0xB0u;
        call_ppu(CV_B6_SPU_JOB_SUBMIT);
        wr_u32(mgr + 0x445494u + i * 4u, (uint32_t)ctx->gpr[3]);
        ctx->gpr[3] = sp + 0xB0u;
        call_ppu(CV_B6_SPU_JOB_FINI);
    }

    ctx->gpr[1] = saved_sp;
    ctx->lr = saved_lr;
}
