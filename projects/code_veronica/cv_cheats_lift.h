#pragma once
// Included AFTER the lift's memory helpers/macros, before any guest function.
// Fast single-range guard covers all three cheat targets (INVENTORY, HEALTH,
// ENEMIES[0..63]) in one unsigned subtract+compare (~266 KB window), so 99.99%
// of stores skip cv_cheats_filter() even when cheats are enabled.
#include "cv_cheats.h"
#include "cv_version.h"
#define CV_CHEATS_WIN_LO   (CV_SRT_INVENTORY)
#define CV_CHEATS_WIN_SPAN ((CV_SRT_ENEMIES + 64u * 0x578u) - CV_SRT_INVENTORY)
static inline void cv_cheats_store8(uint64_t a, uint8_t v) {
    unsigned f = cv_cheats_flags_fast;
    if (__builtin_expect(f != 0u && ((uint32_t)a - CV_CHEATS_WIN_LO) < CV_CHEATS_WIN_SPAN, 0))
        v = uint8_t(cv_cheats_filter(a, v, 1, f));
    vm_write8(a, v);
}
static inline void cv_cheats_store16(uint64_t a, uint16_t v) {
    unsigned f = cv_cheats_flags_fast;
    if (__builtin_expect(f != 0u && ((uint32_t)a - CV_CHEATS_WIN_LO) < CV_CHEATS_WIN_SPAN, 0))
        v = uint16_t(cv_cheats_filter(a, v, 2, f));
    vm_write16(a, v);
}
static inline void cv_cheats_store32(uint64_t a, uint32_t v) {
    unsigned f = cv_cheats_flags_fast;
    if (__builtin_expect(f != 0u && ((uint32_t)a - CV_CHEATS_WIN_LO) < CV_CHEATS_WIN_SPAN, 0))
        v = cv_cheats_filter(a, v, 4, f);
    vm_write32(a, v);
}
#undef vm_write8
#undef vm_write16
#undef vm_write32
#define vm_write8(a,v) cv_cheats_store8((a),(v))
#define vm_write16(a,v) cv_cheats_store16((a),(v))
#define vm_write32(a,v) cv_cheats_store32((a),(v))
