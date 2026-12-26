/* The guest libc memset and memmove, done natively.
 *
 * Lifted, they store 8 bytes at a time through vm_write64, a call with its
 * checks per store: in Code Veronica's busy rooms the two were ~14% of the
 * main PPU thread, which is what holds the frame rate there. The runtime's
 * ppu_vm_fill / ppu_vm_move keep the stores' rules (SPU reservations, the
 * memory diagnostics). Same registers as the originals on return: r3 is the
 * destination (memmove zero-extends it, as the lifted body does).
 * CV_NATIVE_LIBC=0 runs the lifted bodies instead. */
#include "ppu_recomp.h"
#include "cv_version.h"
#include <cstdio>
#include <cstdlib>

extern "C" void ppu_vm_fill(uint32_t a, uint8_t c, uint32_t n);
extern "C" void ppu_vm_move(uint32_t d, uint32_t s, uint32_t n);
void CV_OG_MEMSET(ppu_context* ctx);
void CV_OG_MEMMOVE(ppu_context* ctx);

static bool native_libc()
{
    static const bool on = [] {
        const char* e = std::getenv("CV_NATIVE_LIBC");
        const bool v = !(e && *e == '0');
        std::fprintf(stderr, "[LIBC] guest memset/memmove: %s\n", v ? "native" : "lifted");
        return v;
    }();
    return on;
}

/* The game's per-frame pools: bump allocators that start over each frame, and
 * the reset (func_00012598 and its twins) zeroes the whole pool, 3.5 MB and
 * 1.5 MB, of which a busy room uses 0.5 MB and 3 KB. Those two memsets were ~7%
 * of the frame in the submarine dock. The pool's header keeps the most it ever
 * handed out (+0x24, brought up to date right before the memset): past that
 * nothing was written since the first reset, which is done whole, so it is
 * still zero. Clearing up to there leaves the same memory.
 * CV_POOL_CLEAR=0 clears everything as the game does; =2 does too, and looks
 * for bytes this shortcut would have left dirty. */
static uint32_t frame_pool_clear(const ppu_context* ctx, uint32_t base, uint32_t size)
{
    static const int mode = [] { const char* e = std::getenv("CV_POOL_CLEAR"); return e && *e ? std::atoi(e) : 1; }();
    if (!mode || (uint32_t)ctx->lr != CV_FRAME_POOL_RESET_LR) return size;
    struct Seen { uint32_t base, size, peak; };
    static Seen seen[8];
    const uint32_t pools = vm_read32(CV_FRAME_POOLS);
    if (!pools) return size;
    for (uint32_t i = 0; i < 8; i++) {
        const uint32_t h = pools + i * 24;
        if (vm_read32(h + 0x38) != base || vm_read32(h + 0x2C) != size) continue;
        const uint32_t peak = vm_read32(h + 0x24);
        Seen& s = seen[i];
        const bool known = s.base == base && s.size == size && peak >= s.peak;
        s = {base, size, peak};
        if (!known || peak >= size || size - peak <= 4096u) return size;
        const uint32_t keep = (peak + 4096u) & ~15u;   /* and a page to spare */
        if (mode == 2) {
            static unsigned long long checks, dirty;
            for (uint32_t o = keep; o < size; o += 8)
                if (vm_read64(base + o)) {
                    if (dirty++ < 20) std::fprintf(stderr, "[POOL] %u dirty at +%u, peak %u of %u\n", i, o, peak, size);
                    break;
                }
            if (++checks % 2000 == 0) std::fprintf(stderr, "[POOL] %llu checks, %llu dirty, peak %u of %u\n", checks, dirty, peak, size);
            return size;
        }
        return keep;
    }
    return size;
}

void CV_FN_MEMSET(ppu_context* ctx)
{
    if (!native_libc()) { CV_OG_MEMSET(ctx); return; }
    uint32_t n = (uint32_t)ctx->gpr[5];
    if (n >= 0x100000u && !(uint8_t)ctx->gpr[4]) n = frame_pool_clear(ctx, (uint32_t)ctx->gpr[3], n);
    ppu_vm_fill((uint32_t)ctx->gpr[3], (uint8_t)ctx->gpr[4], n);
}

void CV_FN_MEMMOVE(ppu_context* ctx)
{
    if (!native_libc()) { CV_OG_MEMMOVE(ctx); return; }
    ctx->gpr[3] = (uint32_t)ctx->gpr[3];
    ppu_vm_move((uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], (uint32_t)ctx->gpr[5]);
}
