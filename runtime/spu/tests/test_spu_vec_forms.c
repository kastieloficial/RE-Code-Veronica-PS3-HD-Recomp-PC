/* The whole-vector forms at the end of spu_helpers.h against the loops they
 * replace, bit for bit: every immediate, shift words with junk above, random
 * and extreme lanes. (spu_x)(...) names the loop, spu_x(...) the macro. */
#include "spu_helpers.h"
#include <stdio.h>
static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { s_rng ^= s_rng << 13; s_rng ^= s_rng >> 7; s_rng ^= s_rng << 17; return (uint32_t)(s_rng >> 16); }
static u128 rnd128(void) {
    static const uint32_t k[] = { 0, 0xFFFFFFFFu, 0x80000000u, 0x7FFFFFFFu, 0x8000u, 0x7FFFu, 0xFFFFu, 0xFFFF0000u, 0x80008000u, 0x00800080u };
    u128 r; for (int i = 0; i < 4; i++) r._u32[i] = (rnd() & 3) ? rnd() : k[rnd() % 10]; return r; }
static unsigned long long s_n, s_f;
static void check(const char* op, u128 g, u128 w, int k) {
    s_n++; if (!memcmp(&g, &w, 16)) return;
    if (s_f++ < 20) printf("FAIL %s %d got %08X %08X %08X %08X want %08X %08X %08X %08X\n", op, k, g._u32[0], g._u32[1], g._u32[2], g._u32[3], w._u32[0], w._u32[1], w._u32[2], w._u32[3]); }
#define I(op) check(#op, op(a, i), (op)(a, i), i)
#define B(op) check(#op, op(a, b), (op)(a, b), 0)
#define U(op) check(#op, op(a), (op)(a), 0)
int main(void) {
    for (int it = 0; it < 20000; it++) {
        const u128 a = rnd128(), b = rnd128(), c = rnd128();
        for (int i = -128; i < 256; i++) {
            I(spu_cbd); I(spu_chd); I(spu_cwd); I(spu_cdd); I(spu_roti); I(spu_rothi); I(spu_shlqbii); I(spu_rotqbii); I(spu_rotqmbii); }
        { const int i = (int)(int16_t)rnd(); I(spu_mpyui); I(spu_cwd); }
        B(spu_cbx); B(spu_chx); B(spu_cwx); B(spu_cdx); B(spu_mpy); B(spu_mpyu); B(spu_mpyh); B(spu_mpyhh); B(spu_mpyhhu);
        B(spu_shlqbi); B(spu_rotqbi); B(spu_rotqmbi);
        check("mpya", spu_mpya(a, b, c), (spu_mpya)(a, b, c), 0);
        U(spu_xsbh); U(spu_xshw); U(spu_xswd); U(spu_orx); U(spu_gb); U(spu_gbh); U(spu_gbb); U(spu_fsm); U(spu_fsmh); U(spu_fsmb);
        check("ins b", spu_shufb_cb(a, b, spu_cbd(c, 0)), spu_shufb_ref(a, b, (spu_cbd)(c, 0)), 0);
        check("ins h", spu_shufb_ch(a, b, spu_chd(c, 0)), spu_shufb_ref(a, b, (spu_chd)(c, 0)), 0);
        check("ins w", spu_shufb_cw(a, b, spu_cwd(c, 0)), spu_shufb_ref(a, b, (spu_cwd)(c, 0)), 0);
        check("ins d", spu_shufb_cd(a, b, spu_cdd(c, 0)), spu_shufb_ref(a, b, (spu_cdd)(c, 0)), 0);
    }
    for (int i = -70000; i < 70000; i++) check("fsmbi", spu_fsmbi(i), (spu_fsmbi)(i), i);
    printf("%llu checks, %llu failed\n", s_n, s_f); return s_f != 0; }
