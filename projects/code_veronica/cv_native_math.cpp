/* Native x64 implementation of Code Veronica's hottest 3D math / Ninja matrix
 * functions (12 functions: sincos, matrix copy/get/push/pop, rotate X/Y/Z,
 * point/vector transforms, translate, scale).
 *
 * Lifted, each function does dozens of big-endian vm_read32/vm_write32 calls,
 * stack spills, and emulated PPC FMA/bitfield helpers thousands of times per
 * frame. Doing them directly against guest RAM (vm_base) with host floats
 * removes that overhead while keeping the exact guest sine table, matrix
 * layout, and ABI invariants.
 *
 * Set CV_NATIVE_MATH=0 to run the lifted bodies instead (for A/B testing). */

#include "ppu_recomp.h"
#include "cv_version.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
extern uint8_t* vm_base;
int spu_coh_is_reserved(uint32_t addr);
void ppu_vm_move(uint32_t d, uint32_t s, uint32_t n);
}

void CV_OG_MATH_SINCOS(ppu_context* ctx);
void CV_OG_MATH_COPY_MTX(ppu_context* ctx);
void CV_OG_MATH_GET_MTX(ppu_context* ctx);
void CV_OG_MATH_ROTATE_X(ppu_context* ctx);
void CV_OG_MATH_ROTATE_Y(ppu_context* ctx);
void CV_OG_MATH_ROTATE_Z(ppu_context* ctx);
void CV_OG_MATH_CALC_POINT(ppu_context* ctx);
void CV_OG_MATH_CALC_VEC(ppu_context* ctx);
void CV_OG_MATH_TRANSLATE_V(ppu_context* ctx);
void CV_OG_MATH_SCALE_V(ppu_context* ctx);
void CV_OG_MATH_PUSH_MTX(ppu_context* ctx);
void CV_OG_MATH_POP_MTX(ppu_context* ctx);
void CV_OG_MATH_UNIT_ROT(ppu_context* ctx);
void CV_OG_MATH_PUSH_EX(ppu_context* ctx);
void CV_OG_MATH_UNIT_MTX(ppu_context* ctx);
void CV_OG_MATH_GET_CUR(ppu_context* ctx);
void CV_OG_MATH_TRANSLATE(ppu_context* ctx);
void CV_OG_MATH_ROTATE_XYZ(ppu_context* ctx);
void CV_OG_MATH_ADD_VEC(ppu_context* ctx);
void CV_OG_MATH_SUB_VEC(ppu_context* ctx);
void CV_OG_MATH_ROTATE_EX(ppu_context* ctx);
void CV_OG_MATH_CALC_VEC2(ppu_context* ctx);
void CV_OG_MATH_SIN(ppu_context* ctx);
void CV_OG_MATH_COS(ppu_context* ctx);
void CV_OG_MATH_SQRT(ppu_context* ctx);
void CV_OG_MATH_INV_SQRT(ppu_context* ctx);
void CV_OG_MATH_LERP_VEC(ppu_context* ctx);
void CV_OG_MATH_POP_EX(ppu_context* ctx);
void CV_OG_MATH_TRANSPOSE(ppu_context* ctx);
void CV_OG_MATH_CALC_PT_CUR(ppu_context* ctx);
void CV_OG_MATH_UNIT_VEC(ppu_context* ctx);
void CV_OG_MATH_SCALOR(ppu_context* ctx);
void CV_OG_MATH_SCALOR2(ppu_context* ctx);
void CV_OG_MATH_CROSS(ppu_context* ctx);
void CV_OG_MATH_DOT(ppu_context* ctx);
void CV_OG_MATH_MEMCPY8(ppu_context* ctx);
void CV_OG_MATH_MEMCPY32(ppu_context* ctx);

namespace {

static bool native_math()
{
    static const bool on = [] {
        const char* e = std::getenv("CV_NATIVE_MATH");
        const bool v = !(e && *e == '0');
        std::fprintf(stderr, "[MATH] guest 3D math (37 funcs): %s\n", v ? "native" : "lifted");
        return v;
    }();
    return on;
}

static inline uint32_t bswap32(uint32_t v)
{
#if defined(_MSC_VER) && !defined(__clang__)
    return _byteswap_ulong(v);
#else
    return __builtin_bswap32(v);
#endif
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

/* Exact guest Ninja 16-bit BAM sin/cos lookup using CV_MATH_SIN_TABLE. */
static inline void guest_sincos(uint32_t angle, float& out_s, float& out_c)
{
    const uint32_t idx = angle & 0x3FFFu;
    const uint32_t q   = (angle >> 14) & 3u;
    float s, c;
    if ((q & 1u) == 0u) {
        s = rd_f32(CV_MATH_SIN_TABLE + (idx << 2));
        c = rd_f32(CV_MATH_SIN_TABLE + ((0x3FFFu - idx) << 2));
        if (q == 2u) {
            s = -s;
            c = -c;
        }
    } else {
        s = rd_f32(CV_MATH_SIN_TABLE + ((0x3FFFu - idx) << 2));
        c = rd_f32(CV_MATH_SIN_TABLE + (idx << 2));
        if (q == 1u) {
            c = -c;
        } else {
            s = -s;
        }
    }
    out_s = s;
    out_c = c;
}

static inline bool mtx_reserved(uint32_t addr)
{
    return spu_coh_is_reserved(addr) || spu_coh_is_reserved(addr + 60u);
}

static inline bool vec3_reserved(uint32_t addr)
{
    return spu_coh_is_reserved(addr) || spu_coh_is_reserved(addr + 8u);
}

static inline void copy_or_unit_mtx(uint32_t dst, uint32_t src)
{
    if (src != 0u) {
        std::memmove(vm_base + dst, vm_base + src, 64);
    } else {
        std::memset(vm_base + dst, 0, 60);
        std::memcpy(vm_base + dst + 0x3Cu, vm_base + CV_MATH_UNIT_M33_CONST, 4);
    }
}

static inline void rot_x_inplace(uint32_t m, uint32_t angle)
{
    float s, c;
    guest_sincos(angle, s, c);
    const float r10 = rd_f32(m + 0x10u), r11 = rd_f32(m + 0x14u), r12 = rd_f32(m + 0x18u);
    const float r20 = rd_f32(m + 0x20u), r21 = rd_f32(m + 0x24u), r22 = rd_f32(m + 0x28u);
    wr_f32(m + 0x10u, c * r10 + s * r20);
    wr_f32(m + 0x14u, c * r11 + s * r21);
    wr_f32(m + 0x18u, c * r12 + s * r22);
    wr_f32(m + 0x20u, c * r20 - s * r10);
    wr_f32(m + 0x24u, c * r21 - s * r11);
    wr_f32(m + 0x28u, c * r22 - s * r12);
}

static inline void rot_y_inplace(uint32_t m, uint32_t angle)
{
    float s, c;
    guest_sincos(angle, s, c);
    const float r00 = rd_f32(m + 0x00u), r01 = rd_f32(m + 0x04u), r02 = rd_f32(m + 0x08u);
    const float r20 = rd_f32(m + 0x20u), r21 = rd_f32(m + 0x24u), r22 = rd_f32(m + 0x28u);
    wr_f32(m + 0x00u, c * r00 - s * r20);
    wr_f32(m + 0x04u, c * r01 - s * r21);
    wr_f32(m + 0x08u, c * r02 - s * r22);
    wr_f32(m + 0x20u, s * r00 + c * r20);
    wr_f32(m + 0x24u, s * r01 + c * r21);
    wr_f32(m + 0x28u, s * r02 + c * r22);
}

static inline void rot_z_inplace(uint32_t m, uint32_t angle)
{
    float s, c;
    guest_sincos(angle, s, c);
    const float r00 = rd_f32(m + 0x00u), r01 = rd_f32(m + 0x04u), r02 = rd_f32(m + 0x08u);
    const float r10 = rd_f32(m + 0x10u), r11 = rd_f32(m + 0x14u), r12 = rd_f32(m + 0x18u);
    wr_f32(m + 0x00u, c * r00 + s * r10);
    wr_f32(m + 0x04u, c * r01 + s * r11);
    wr_f32(m + 0x08u, c * r02 + s * r12);
    wr_f32(m + 0x10u, c * r10 - s * r00);
    wr_f32(m + 0x14u, c * r11 - s * r01);
    wr_f32(m + 0x18u, c * r12 - s * r02);
}

} // namespace

/* 1. njSinCos(angle16, float* out_sin, float* out_cos) */
void CV_FN_MATH_SINCOS(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SINCOS(ctx); return; }
    const uint32_t angle   = (uint32_t)ctx->gpr[3];
    const uint32_t out_sin = (uint32_t)ctx->gpr[4];
    const uint32_t out_cos = (uint32_t)ctx->gpr[5];
    if (spu_coh_is_reserved(out_sin) || spu_coh_is_reserved(out_cos)) {
        CV_OG_MATH_SINCOS(ctx);
        return;
    }
    float s, c;
    guest_sincos(angle, s, c);
    wr_f32(out_sin, s);
    wr_f32(out_cos, c);
}

/* 2. njCopyMatrix(dst, src) -- if src == 0, clears [0..14] and writes m[15] const */
void CV_FN_MATH_COPY_MTX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_COPY_MTX(ctx); return; }
    const uint32_t dst = (uint32_t)ctx->gpr[3];
    if (dst == 0u) return;
    if (mtx_reserved(dst)) { CV_OG_MATH_COPY_MTX(ctx); return; }
    copy_or_unit_mtx(dst, (uint32_t)ctx->gpr[4]);
}

/* 3. njGetMatrix / copy to dst (or current matrix if dst == 0) */
void CV_FN_MATH_GET_MTX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_GET_MTX(ctx); return; }
    uint32_t dst = (uint32_t)ctx->gpr[3];
    if (dst == 0u) {
        dst = rd_u32(CV_MATH_CUR_MTX);
        ctx->gpr[3] = dst;
    }
    if (dst == 0u) return;
    if (mtx_reserved(dst)) { CV_OG_MATH_GET_MTX(ctx); return; }
    copy_or_unit_mtx(dst, (uint32_t)ctx->gpr[4]);
}

/* 4. njRotateX(m, angle16) */
void CV_FN_MATH_ROTATE_X(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_ROTATE_X(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_ROTATE_X(ctx); return; }

    float s, c;
    guest_sincos((uint32_t)ctx->gpr[4], s, c);

    const float r10 = rd_f32(m + 0x10u), r11 = rd_f32(m + 0x14u), r12 = rd_f32(m + 0x18u);
    const float r20 = rd_f32(m + 0x20u), r21 = rd_f32(m + 0x24u), r22 = rd_f32(m + 0x28u);

    wr_f32(m + 0x10u, c * r10 + s * r20);
    wr_f32(m + 0x14u, c * r11 + s * r21);
    wr_f32(m + 0x18u, c * r12 + s * r22);
    wr_f32(m + 0x20u, c * r20 - s * r10);
    wr_f32(m + 0x24u, c * r21 - s * r11);
    wr_f32(m + 0x28u, c * r22 - s * r12);
}

/* 5. njRotateY(m, angle16) */
void CV_FN_MATH_ROTATE_Y(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_ROTATE_Y(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_ROTATE_Y(ctx); return; }

    float s, c;
    guest_sincos((uint32_t)ctx->gpr[4], s, c);

    const float r00 = rd_f32(m + 0x00u), r01 = rd_f32(m + 0x04u), r02 = rd_f32(m + 0x08u);
    const float r20 = rd_f32(m + 0x20u), r21 = rd_f32(m + 0x24u), r22 = rd_f32(m + 0x28u);

    wr_f32(m + 0x00u, c * r00 - s * r20);
    wr_f32(m + 0x04u, c * r01 - s * r21);
    wr_f32(m + 0x08u, c * r02 - s * r22);
    wr_f32(m + 0x20u, s * r00 + c * r20);
    wr_f32(m + 0x24u, s * r01 + c * r21);
    wr_f32(m + 0x28u, s * r02 + c * r22);
}

/* 6. njRotateZ(m, angle16) */
void CV_FN_MATH_ROTATE_Z(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_ROTATE_Z(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_ROTATE_Z(ctx); return; }

    float s, c;
    guest_sincos((uint32_t)ctx->gpr[4], s, c);

    const float r00 = rd_f32(m + 0x00u), r01 = rd_f32(m + 0x04u), r02 = rd_f32(m + 0x08u);
    const float r10 = rd_f32(m + 0x10u), r11 = rd_f32(m + 0x14u), r12 = rd_f32(m + 0x18u);

    wr_f32(m + 0x00u, c * r00 + s * r10);
    wr_f32(m + 0x04u, c * r01 + s * r11);
    wr_f32(m + 0x08u, c * r02 + s * r12);
    wr_f32(m + 0x10u, c * r10 - s * r00);
    wr_f32(m + 0x14u, c * r11 - s * r01);
    wr_f32(m + 0x18u, c * r12 - s * r02);
}

/* 7. njCalcPoint(m, src_vec3, dst_vec3) */
void CV_FN_MATH_CALC_POINT(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_CALC_POINT(ctx); return; }
    uint32_t m         = (uint32_t)ctx->gpr[3];
    const uint32_t src = (uint32_t)ctx->gpr[4];
    const uint32_t dst = (uint32_t)ctx->gpr[5];
    if (vec3_reserved(dst)) { CV_OG_MATH_CALC_POINT(ctx); return; }
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);

    const float x = rd_f32(src + 0x0u);
    const float y = rd_f32(src + 0x4u);
    const float z = rd_f32(src + 0x8u);

    const float ox = rd_f32(m + 0x00u) * x + rd_f32(m + 0x10u) * y + rd_f32(m + 0x20u) * z + rd_f32(m + 0x30u);
    const float oy = rd_f32(m + 0x04u) * x + rd_f32(m + 0x14u) * y + rd_f32(m + 0x24u) * z + rd_f32(m + 0x34u);
    const float oz = rd_f32(m + 0x08u) * x + rd_f32(m + 0x18u) * y + rd_f32(m + 0x28u) * z + rd_f32(m + 0x38u);

    wr_f32(dst + 0x0u, ox);
    wr_f32(dst + 0x4u, oy);
    wr_f32(dst + 0x8u, oz);
}

/* 8. njCalcVector(m, src_vec3, dst_vec3) */
void CV_FN_MATH_CALC_VEC(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_CALC_VEC(ctx); return; }
    uint32_t m         = (uint32_t)ctx->gpr[3];
    const uint32_t src = (uint32_t)ctx->gpr[4];
    const uint32_t dst = (uint32_t)ctx->gpr[5];
    if (vec3_reserved(dst)) { CV_OG_MATH_CALC_VEC(ctx); return; }
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);

    const float x = rd_f32(src + 0x0u);
    const float y = rd_f32(src + 0x4u);
    const float z = rd_f32(src + 0x8u);

    const float ox = rd_f32(m + 0x00u) * x + rd_f32(m + 0x10u) * y + rd_f32(m + 0x20u) * z;
    const float oy = rd_f32(m + 0x04u) * x + rd_f32(m + 0x14u) * y + rd_f32(m + 0x24u) * z;
    const float oz = rd_f32(m + 0x08u) * x + rd_f32(m + 0x18u) * y + rd_f32(m + 0x28u) * z;

    wr_f32(dst + 0x0u, ox);
    wr_f32(dst + 0x4u, oy);
    wr_f32(dst + 0x8u, oz);
}

/* 9. njTranslateV(vec3) -- translates current matrix in place */
void CV_FN_MATH_TRANSLATE_V(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_TRANSLATE_V(ctx); return; }
    const uint32_t v = (uint32_t)ctx->gpr[3];
    const uint32_t m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_TRANSLATE_V(ctx); return; }

    const float x = rd_f32(v + 0x0u);
    const float y = rd_f32(v + 0x4u);
    const float z = rd_f32(v + 0x8u);

    wr_f32(m + 0x30u, rd_f32(m + 0x00u) * x + rd_f32(m + 0x10u) * y + rd_f32(m + 0x20u) * z + rd_f32(m + 0x30u));
    wr_f32(m + 0x34u, rd_f32(m + 0x04u) * x + rd_f32(m + 0x14u) * y + rd_f32(m + 0x24u) * z + rd_f32(m + 0x34u));
    wr_f32(m + 0x38u, rd_f32(m + 0x08u) * x + rd_f32(m + 0x18u) * y + rd_f32(m + 0x28u) * z + rd_f32(m + 0x38u));
}

/* 10. njScaleV(vec3) -- scales current matrix basis rows in place */
void CV_FN_MATH_SCALE_V(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SCALE_V(ctx); return; }
    const uint32_t v = (uint32_t)ctx->gpr[3];
    const uint32_t m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_SCALE_V(ctx); return; }

    const float sx = rd_f32(v + 0x0u);
    const float sy = rd_f32(v + 0x4u);
    const float sz = rd_f32(v + 0x8u);

    wr_f32(m + 0x00u, rd_f32(m + 0x00u) * sx);
    wr_f32(m + 0x04u, rd_f32(m + 0x04u) * sx);
    wr_f32(m + 0x08u, rd_f32(m + 0x08u) * sx);
    wr_f32(m + 0x10u, rd_f32(m + 0x10u) * sy);
    wr_f32(m + 0x14u, rd_f32(m + 0x14u) * sy);
    wr_f32(m + 0x18u, rd_f32(m + 0x18u) * sy);
    wr_f32(m + 0x20u, rd_f32(m + 0x20u) * sz);
    wr_f32(m + 0x24u, rd_f32(m + 0x24u) * sz);
    wr_f32(m + 0x28u, rd_f32(m + 0x28u) * sz);
}

/* 11. njPushMatrix() -> 1 on success, 0 on overflow */
void CV_FN_MATH_PUSH_MTX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_PUSH_MTX(ctx); return; }
    const int32_t depth = (int32_t)rd_u32(CV_MATH_STACK_DEPTH);
    const int32_t max_d = (int32_t)rd_u32(CV_MATH_STACK_MAX);
    if (depth >= max_d) {
        CV_OG_MATH_PUSH_MTX(ctx);
        return;
    }
    const uint32_t cur = rd_u32(CV_MATH_CUR_MTX);
    const uint32_t nxt = cur + 0x40u;
    if (mtx_reserved(nxt) || spu_coh_is_reserved(CV_MATH_CUR_MTX) || spu_coh_is_reserved(CV_MATH_STACK_DEPTH)) {
        CV_OG_MATH_PUSH_MTX(ctx);
        return;
    }
    wr_u32(CV_MATH_CUR_MTX, nxt);
    wr_u32(CV_MATH_STACK_DEPTH, (uint32_t)(depth + 1));
    std::memcpy(vm_base + nxt, vm_base + cur, 64);
    ctx->gpr[3] = 1;
}

/* 12. njPopMatrix() -> 1 on success, 0 on underflow */
void CV_FN_MATH_POP_MTX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_POP_MTX(ctx); return; }
    const int32_t next_depth = (int32_t)rd_u32(CV_MATH_STACK_DEPTH) - 1;
    if (next_depth < 0) {
        ctx->gpr[3] = 0;
        return;
    }
    if (spu_coh_is_reserved(CV_MATH_CUR_MTX) || spu_coh_is_reserved(CV_MATH_STACK_DEPTH)) {
        CV_OG_MATH_POP_MTX(ctx);
        return;
    }
    const uint32_t cur = rd_u32(CV_MATH_CUR_MTX);
    wr_u32(CV_MATH_STACK_DEPTH, (uint32_t)next_depth);
    wr_u32(CV_MATH_CUR_MTX, cur - 0x40u);
    ctx->gpr[3] = 1;
}

/* 13. njUnitRotMatrix(m) -- identity 3x3 rotation, preserves translation row */
void CV_FN_MATH_UNIT_ROT(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_UNIT_ROT(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_UNIT_ROT(ctx); return; }
    std::memset(vm_base + m, 0, 48);
    wr_u32(m + 0x00u, 0x3F800000u);
    wr_u32(m + 0x14u, 0x3F800000u);
    wr_u32(m + 0x28u, 0x3F800000u);
}

/* 14. njPushMatrixEx(src_or_null) -> 1 on success, 0 on overflow */
void CV_FN_MATH_PUSH_EX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_PUSH_EX(ctx); return; }
    const int32_t depth = (int32_t)rd_u32(CV_MATH_STACK_DEPTH);
    const int32_t max_d = (int32_t)rd_u32(CV_MATH_STACK_MAX);
    if (depth >= max_d) {
        CV_OG_MATH_PUSH_EX(ctx);
        return;
    }
    const uint32_t cur = rd_u32(CV_MATH_CUR_MTX);
    const uint32_t nxt = cur + 0x40u;
    const uint32_t src = (uint32_t)ctx->gpr[3] ? (uint32_t)ctx->gpr[3] : cur;
    if (mtx_reserved(nxt) || spu_coh_is_reserved(CV_MATH_CUR_MTX) || spu_coh_is_reserved(CV_MATH_STACK_DEPTH)) {
        CV_OG_MATH_PUSH_EX(ctx);
        return;
    }
    wr_u32(CV_MATH_STACK_DEPTH, (uint32_t)(depth + 1));
    wr_u32(CV_MATH_CUR_MTX, nxt);
    std::memmove(vm_base + nxt, vm_base + src, 64);
    ctx->gpr[3] = 1;
}

/* 15. njUnitMatrix(m) -- full 4x4 identity matrix */
void CV_FN_MATH_UNIT_MTX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_UNIT_MTX(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_UNIT_MTX(ctx); return; }
    std::memset(vm_base + m, 0, 64);
    wr_u32(m + 0x00u, 0x3F800000u);
    wr_u32(m + 0x14u, 0x3F800000u);
    wr_u32(m + 0x28u, 0x3F800000u);
    wr_u32(m + 0x3Cu, 0x3F800000u);
}

/* 16. njGetCurrentMatrix(dst) -- copies current matrix to dst */
void CV_FN_MATH_GET_CUR(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_GET_CUR(ctx); return; }
    const uint32_t dst = (uint32_t)ctx->gpr[3];
    if (dst == 0u) return;
    if (mtx_reserved(dst)) { CV_OG_MATH_GET_CUR(ctx); return; }
    copy_or_unit_mtx(dst, rd_u32(CV_MATH_CUR_MTX));
}

/* 17. njTranslate(m, x=fpr[1], y=fpr[2], z=fpr[3]) */
void CV_FN_MATH_TRANSLATE(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_TRANSLATE(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_TRANSLATE(ctx); return; }

    const float x = (float)ctx->fpr[1];
    const float y = (float)ctx->fpr[2];
    const float z = (float)ctx->fpr[3];

    wr_f32(m + 0x30u, rd_f32(m + 0x00u) * x + rd_f32(m + 0x10u) * y + rd_f32(m + 0x20u) * z + rd_f32(m + 0x30u));
    wr_f32(m + 0x34u, rd_f32(m + 0x04u) * x + rd_f32(m + 0x14u) * y + rd_f32(m + 0x24u) * z + rd_f32(m + 0x34u));
    wr_f32(m + 0x38u, rd_f32(m + 0x08u) * x + rd_f32(m + 0x18u) * y + rd_f32(m + 0x28u) * z + rd_f32(m + 0x38u));
}

/* 18. njRotateXYZ(m, ax, ay, az) -- applies Z then Y then X in place */
void CV_FN_MATH_ROTATE_XYZ(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_ROTATE_XYZ(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_ROTATE_XYZ(ctx); return; }
    rot_z_inplace(m, (uint32_t)ctx->gpr[6]);
    rot_y_inplace(m, (uint32_t)ctx->gpr[5]);
    rot_x_inplace(m, (uint32_t)ctx->gpr[4]);
}

/* 19. njAddVector(dst, src) -- dst[0..2] += src[0..2] */
void CV_FN_MATH_ADD_VEC(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_ADD_VEC(ctx); return; }
    const uint32_t dst = (uint32_t)ctx->gpr[3];
    const uint32_t src = (uint32_t)ctx->gpr[4];
    if (vec3_reserved(dst)) { CV_OG_MATH_ADD_VEC(ctx); return; }
    wr_f32(dst + 0x0u, rd_f32(dst + 0x0u) + rd_f32(src + 0x0u));
    wr_f32(dst + 0x4u, rd_f32(dst + 0x4u) + rd_f32(src + 0x4u));
    wr_f32(dst + 0x8u, rd_f32(dst + 0x8u) + rd_f32(src + 0x8u));
}

/* 20. njSubVector(dst, src) -- dst[0..2] -= src[0..2] */
void CV_FN_MATH_SUB_VEC(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SUB_VEC(ctx); return; }
    const uint32_t dst = (uint32_t)ctx->gpr[3];
    const uint32_t src = (uint32_t)ctx->gpr[4];
    if (vec3_reserved(dst)) { CV_OG_MATH_SUB_VEC(ctx); return; }
    wr_f32(dst + 0x0u, rd_f32(dst + 0x0u) - rd_f32(src + 0x0u));
    wr_f32(dst + 0x4u, rd_f32(dst + 0x4u) - rd_f32(src + 0x4u));
    wr_f32(dst + 0x8u, rd_f32(dst + 0x8u) - rd_f32(src + 0x8u));
}

/* 21. njRotateEx(ang3_ptr, flag) -- rotates current matrix by (ax,ay,az) */
void CV_FN_MATH_ROTATE_EX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_ROTATE_EX(ctx); return; }
    const uint32_t ang  = (uint32_t)ctx->gpr[3];
    const uint32_t flag = (uint32_t)ctx->gpr[4];
    const uint32_t m    = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_ROTATE_EX(ctx); return; }
    const uint32_t ax = rd_u32(ang + 0x0u);
    const uint32_t ay = rd_u32(ang + 0x4u);
    const uint32_t az = rd_u32(ang + 0x8u);
    if (flag != 0u) {
        rot_y_inplace(m, ay);
        rot_x_inplace(m, ax);
        rot_z_inplace(m, az);
    } else {
        rot_z_inplace(m, az);
        rot_y_inplace(m, ay);
        rot_x_inplace(m, ax);
    }
}

/* 22. njCalcVector2(m, src_vec3, dst_vec3) -- called in skinning loop */
void CV_FN_MATH_CALC_VEC2(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_CALC_VEC2(ctx); return; }
    uint32_t m         = (uint32_t)ctx->gpr[3];
    const uint32_t src = (uint32_t)ctx->gpr[4];
    const uint32_t dst = (uint32_t)ctx->gpr[5];
    if (vec3_reserved(dst)) { CV_OG_MATH_CALC_VEC2(ctx); return; }
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);

    const float x = rd_f32(src + 0x0u);
    const float y = rd_f32(src + 0x4u);
    const float z = rd_f32(src + 0x8u);

    const float ox = rd_f32(m + 0x00u) * x + rd_f32(m + 0x10u) * y + rd_f32(m + 0x20u) * z;
    const float oy = rd_f32(m + 0x04u) * x + rd_f32(m + 0x14u) * y + rd_f32(m + 0x24u) * z;
    const float oz = rd_f32(m + 0x08u) * x + rd_f32(m + 0x18u) * y + rd_f32(m + 0x28u) * z;

    wr_f32(dst + 0x0u, ox);
    wr_f32(dst + 0x4u, oy);
    wr_f32(dst + 0x8u, oz);
}

/* 23. njSin(angle16) -> fpr[1] */
void CV_FN_MATH_SIN(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SIN(ctx); return; }
    const uint32_t a = (uint32_t)ctx->gpr[3] & 0xFFFFu;
    const uint32_t idx = a & 0x3FFFu;
    float s = (a & 0x4000u) ? rd_f32(CV_MATH_SIN_TABLE + ((0x3FFFu - idx) << 2))
                            : rd_f32(CV_MATH_SIN_TABLE + (idx << 2));
    if (a & 0x8000u) s = -s;
    ctx->fpr[1] = (double)s;
}

/* 24. njCos(angle16) -> fpr[1] */
void CV_FN_MATH_COS(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_COS(ctx); return; }
    const uint32_t a = (uint32_t)ctx->gpr[3] & 0xFFFFu;
    const uint32_t idx = a & 0x3FFFu;
    float c;
    if (a < 0x4000u)      c =  rd_f32(CV_MATH_SIN_TABLE + ((0x3FFFu - idx) << 2));
    else if (a < 0x8000u) c = -rd_f32(CV_MATH_SIN_TABLE + (idx << 2));
    else if (a < 0xC000u) c = -rd_f32(CV_MATH_SIN_TABLE + ((0x3FFFu - idx) << 2));
    else                  c =  rd_f32(CV_MATH_SIN_TABLE + (idx << 2));
    ctx->fpr[1] = (double)c;
}

/* 25. njSqrt(fpr[1]) -> fpr[1] */
void CV_FN_MATH_SQRT(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SQRT(ctx); return; }
    ctx->fpr[1] = (double)std::sqrtf((float)ctx->fpr[1]);
}

/* 26. njInvertSqrt(fpr[1]) -> fpr[1] */
void CV_FN_MATH_INV_SQRT(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_INV_SQRT(ctx); return; }
    ctx->fpr[1] = (double)(1.0f / std::sqrtf((float)ctx->fpr[1]));
}

/* 27. njLerpVec3(src_pair, dst, t=fpr[1]) */
void CV_FN_MATH_LERP_VEC(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_LERP_VEC(ctx); return; }
    const uint32_t src = (uint32_t)ctx->gpr[3];
    const uint32_t dst = (uint32_t)ctx->gpr[4];
    if (vec3_reserved(dst)) { CV_OG_MATH_LERP_VEC(ctx); return; }
    const float t = (float)ctx->fpr[1];
    const float x0 = rd_f32(src + 0x00u), y0 = rd_f32(src + 0x04u), z0 = rd_f32(src + 0x08u);
    const float x1 = rd_f32(src + 0x0Cu), y1 = rd_f32(src + 0x10u), z1 = rd_f32(src + 0x14u);
    wr_f32(dst + 0x0u, x0 + (x1 - x0) * t);
    wr_f32(dst + 0x4u, y0 + (y1 - y0) * t);
    wr_f32(dst + 0x8u, z0 + (z1 - z0) * t);
}

/* 28. njPopMatrixEx(count) -> 1 on success, 0 on underflow */
void CV_FN_MATH_POP_EX(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_POP_EX(ctx); return; }
    const uint32_t cnt = (uint32_t)ctx->gpr[3];
    const int32_t next_depth = (int32_t)rd_u32(CV_MATH_STACK_DEPTH) - (int32_t)cnt;
    if (next_depth < 0) {
        ctx->gpr[3] = 0;
        return;
    }
    if (spu_coh_is_reserved(CV_MATH_CUR_MTX) || spu_coh_is_reserved(CV_MATH_STACK_DEPTH)) {
        CV_OG_MATH_POP_EX(ctx);
        return;
    }
    const uint32_t cur = rd_u32(CV_MATH_CUR_MTX);
    wr_u32(CV_MATH_STACK_DEPTH, (uint32_t)next_depth);
    wr_u32(CV_MATH_CUR_MTX, cur - (cnt << 6));
    ctx->gpr[3] = 1;
}

/* 29. njTransposeMatrix3x3(m) -- swaps off-diagonal 3x3 elements in place */
void CV_FN_MATH_TRANSPOSE(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_TRANSPOSE(ctx); return; }
    uint32_t m = (uint32_t)ctx->gpr[3];
    if (m == 0u) m = rd_u32(CV_MATH_CUR_MTX);
    if (mtx_reserved(m)) { CV_OG_MATH_TRANSPOSE(ctx); return; }
    const uint32_t m01 = rd_u32(m + 0x04u), m02 = rd_u32(m + 0x08u);
    const uint32_t m10 = rd_u32(m + 0x10u), m12 = rd_u32(m + 0x18u);
    const uint32_t m20 = rd_u32(m + 0x20u), m21 = rd_u32(m + 0x24u);
    wr_u32(m + 0x04u, m10); wr_u32(m + 0x08u, m20);
    wr_u32(m + 0x10u, m01); wr_u32(m + 0x18u, m21);
    wr_u32(m + 0x20u, m02); wr_u32(m + 0x24u, m12);
}

/* 30. njCalcPointCur(src_vec3, dst_vec3) -- transforms by current matrix */
void CV_FN_MATH_CALC_PT_CUR(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_CALC_PT_CUR(ctx); return; }
    const uint32_t src = (uint32_t)ctx->gpr[3];
    const uint32_t dst = (uint32_t)ctx->gpr[4];
    if (vec3_reserved(dst)) { CV_OG_MATH_CALC_PT_CUR(ctx); return; }
    const uint32_t m = rd_u32(CV_MATH_CUR_MTX);
    const float x = rd_f32(src + 0x0u);
    const float y = rd_f32(src + 0x4u);
    const float z = rd_f32(src + 0x8u);
    wr_f32(dst + 0x0u, rd_f32(m + 0x00u) * x + rd_f32(m + 0x10u) * y + rd_f32(m + 0x20u) * z + rd_f32(m + 0x30u));
    wr_f32(dst + 0x4u, rd_f32(m + 0x04u) * x + rd_f32(m + 0x14u) * y + rd_f32(m + 0x24u) * z + rd_f32(m + 0x34u));
    wr_f32(dst + 0x8u, rd_f32(m + 0x08u) * x + rd_f32(m + 0x18u) * y + rd_f32(m + 0x28u) * z + rd_f32(m + 0x38u));
}

/* 31. njUnitVector(vec3) -- normalizes in place, returns length in fpr[1] */
void CV_FN_MATH_UNIT_VEC(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_UNIT_VEC(ctx); return; }
    const uint32_t v = (uint32_t)ctx->gpr[3];
    if (vec3_reserved(v)) { CV_OG_MATH_UNIT_VEC(ctx); return; }
    const float x = rd_f32(v + 0x0u);
    const float y = rd_f32(v + 0x4u);
    const float z = rd_f32(v + 0x8u);
    const float len = std::sqrtf(x * x + y * y + z * z);
    wr_f32(v + 0x0u, x / len);
    wr_f32(v + 0x4u, y / len);
    wr_f32(v + 0x8u, z / len);
    ctx->fpr[1] = (double)len;
}

/* 32. njScalor(vec3) -> length in fpr[1] */
void CV_FN_MATH_SCALOR(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SCALOR(ctx); return; }
    const uint32_t v = (uint32_t)ctx->gpr[3];
    const float x = rd_f32(v + 0x0u);
    const float y = rd_f32(v + 0x4u);
    const float z = rd_f32(v + 0x8u);
    ctx->fpr[1] = (double)std::sqrtf(x * x + y * y + z * z);
}

/* 33. njScalor2(vec3) -> squared length in fpr[1] */
void CV_FN_MATH_SCALOR2(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_SCALOR2(ctx); return; }
    const uint32_t v = (uint32_t)ctx->gpr[3];
    const float x = rd_f32(v + 0x0u);
    const float y = rd_f32(v + 0x4u);
    const float z = rd_f32(v + 0x8u);
    ctx->fpr[1] = (double)(x * x + y * y + z * z);
}

/* 34. njOuterProduct(a, b, dst) -> dst = a x b, returns |dst| in fpr[1] */
void CV_FN_MATH_CROSS(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_CROSS(ctx); return; }
    const uint32_t a   = (uint32_t)ctx->gpr[3];
    const uint32_t b   = (uint32_t)ctx->gpr[4];
    const uint32_t dst = (uint32_t)ctx->gpr[5];
    if (vec3_reserved(dst)) { CV_OG_MATH_CROSS(ctx); return; }
    const float ax = rd_f32(a + 0x0u), ay = rd_f32(a + 0x4u), az = rd_f32(a + 0x8u);
    const float bx = rd_f32(b + 0x0u), by = rd_f32(b + 0x4u), bz = rd_f32(b + 0x8u);
    const float cx = ay * bz - az * by;
    const float cy = az * bx - ax * bz;
    const float cz = ax * by - ay * bx;
    wr_f32(dst + 0x0u, cx);
    wr_f32(dst + 0x4u, cy);
    wr_f32(dst + 0x8u, cz);
    ctx->fpr[1] = (double)std::sqrtf(cx * cx + cy * cy + cz * cz);
}

/* 35. njInnerProduct(a, b) -> dot(a, b) in fpr[1] */
void CV_FN_MATH_DOT(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_DOT(ctx); return; }
    const uint32_t a = (uint32_t)ctx->gpr[3];
    const uint32_t b = (uint32_t)ctx->gpr[4];
    ctx->fpr[1] = (double)(rd_f32(a + 0x0u) * rd_f32(b + 0x0u) +
                           rd_f32(a + 0x4u) * rd_f32(b + 0x4u) +
                           rd_f32(a + 0x8u) * rd_f32(b + 0x8u));
}

/* 36. njMemCopy(dst, src, byte_len) */
void CV_FN_MATH_MEMCPY8(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_MEMCPY8(ctx); return; }
    const uint32_t n = (uint32_t)ctx->gpr[5];
    if (n) ppu_vm_move((uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], n);
}

/* 37. njMemCopy32(dst, src, word_count) */
void CV_FN_MATH_MEMCPY32(ppu_context* ctx)
{
    if (!native_math()) { CV_OG_MATH_MEMCPY32(ctx); return; }
    const uint32_t words = (uint32_t)ctx->gpr[5];
    if (words) ppu_vm_move((uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], words << 2);
}
