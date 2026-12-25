/* ppu_lift_lean.h -- what tools/cv_lift_lean.py makes the lifted PPU units use.
 *
 * 1. Guest memory and the register file never overlap, but the compiler could
 *    not know: every guest store forced the registers and vm_base to be read
 *    again and every register store to be written out. `vm_arena` names guest
 *    memory as an object of its own (a dllimport array whose import slot is
 *    our own pointer, set by alloc_guest_vm), and PPU_CTX_ARG says the context
 *    is reached only through ctx.
 * 2. Guest loads and stores are volatile: with (1) the compiler could otherwise
 *    hoist a load out of a guest polling loop and spin forever.
 * 3. vperm / lvlx / lvrx as SSSE3 shuffles instead of 16-step byte loops.
 * 4. fma through the FMA3 instruction when the processor has it: same value as
 *    the C library's fma(), without the call. */
#ifndef PPU_LIFT_LEAN_H
#define PPU_LIFT_LEAN_H
#include <stdint.h>
#include <math.h>
#include <tmmintrin.h>
#define PPU_CTX_ARG ppu_context* __restrict ctx __attribute__((noescape))
typedef void (*ppu_tramp_t)(void* __attribute__((noescape)));
extern "C" __declspec(dllimport) uint8_t vm_arena[];
extern "C" int g_ppu_fma3;
typedef uint16_t ppu_u16u __attribute__((aligned(1), may_alias));
typedef uint32_t ppu_u32u __attribute__((aligned(1), may_alias));
typedef uint64_t ppu_u64u __attribute__((aligned(1), may_alias));

static inline void ppu_vperm_x(void* d, const void* pa, const void* pb, const void* pc)
{
    const __m128i a = _mm_loadu_si128((const __m128i*)pa), b = _mm_loadu_si128((const __m128i*)pb);
    const __m128i i = _mm_and_si128(_mm_loadu_si128((const __m128i*)pc), _mm_set1_epi8(0x1F));
    const __m128i x = _mm_shuffle_epi8(a, _mm_add_epi8(i, _mm_set1_epi8(0x70)));   /* >= 16 -> 0 */
    const __m128i y = _mm_shuffle_epi8(b, _mm_sub_epi8(i, _mm_set1_epi8(16)));     /* <  16 -> 0 */
    _mm_storeu_si128((__m128i*)d, _mm_or_si128(x, y));
}
static inline __m128i ppu_iota_x(void) { return _mm_setr_epi8(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15); }
static inline void ppu_lvlx_x(void* d, const uint8_t* m, uint32_t sh)
{
    const __m128i i = _mm_add_epi8(ppu_iota_x(), _mm_set1_epi8((char)(sh + 0x70)));
    _mm_storeu_si128((__m128i*)d, _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)m), i));
}
static inline void ppu_lvrx_x(void* d, const uint8_t* m, uint32_t sh)
{
    const __m128i i = _mm_add_epi8(ppu_iota_x(), _mm_set1_epi8((char)((int)sh - 16)));
    _mm_storeu_si128((__m128i*)d, _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)m), i));
}
/* ppu_stwcx32 / ppu_stdcx64 check ctx->reserve_addr through g_active_ctx, the
 * one path to the context the compiler is not told about: have the register
 * stores in memory before the call (it only reads). */
#define ppu_stwcx32_x(ea, e, v) (ppu_ctx_flush(ctx), ppu_stwcx32((ea), (e), (v)))
#define ppu_stdcx64_x(ea, e, v) (ppu_ctx_flush(ctx), ppu_stdcx64((ea), (e), (v)))
static inline void ppu_ctx_flush(const ppu_context* ctx) { __asm__ volatile("" : : "m"(*ctx) : "memory"); }
static inline double ppu_fma_x(double a, double c, double b)
{
    if (__builtin_expect(g_ppu_fma3, 1)) {
        __asm__("vfmadd213sd %2, %1, %0" : "+x"(a) : "x"(c), "x"(b));
        return a;
    }
    return fma(a, c, b);
}
#endif
