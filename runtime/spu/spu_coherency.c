/*
 * ps3recomp - PPU <-> SPU lock-line coherence
 *
 * See spu_coherency.h for what this is for. The state here is deliberately
 * plain: a bit per 128-byte line, a small table of the SPU contexts that have
 * ever reserved one, and the lock-line spinlock. Everything that WRITES it runs
 * with the lock-line lock held (the SPU's GETLLAR, the PPU's coherent store),
 * so the read-modify-write on a shared bitmap byte is serialized. Only
 * spu_coh_is_reserved reads without the lock, which is the entire point: it is
 * on every PPU store.
 */

#include "../../libs/video/rsx_getenv_cache.h"   /* getenv() answers once per call site: these paths run thousands of times a second */
#include <stdlib.h>
#include "spu_coherency.h"

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ===========================================================================
 * The lock-line lock
 *
 * Moved here from spu_channels.c, where it was a file-static and so could
 * serialize SPU against SPU but not SPU against PPU -- which left the PPU free
 * to write a line in the middle of a PUTLLC's compare-and-commit. Same
 * spinlock, same semantics, now shared. _InterlockedExchange is a clang-cl/MSVC
 * intrinsic (no runtime library symbol needed); elsewhere use the C11
 * equivalent, which lowers to the same LL/SC or lock-xchg on every target.
 * ===========================================================================*/
#if defined(_MSC_VER)
#include <intrin.h>
#include <windows.h>   /* SwitchToThread */
#define SPU_LL_BUCKETS 64u
typedef struct __declspec(align(64)) {
    volatile long lock;
} spu_ll_bucket_t;
static spu_ll_bucket_t g_ll_buckets[SPU_LL_BUCKETS];
static volatile long s_ctxs_insert_lock = 0;
/* Contention counters for the [PERF] coherence line (spu_coh_stats_report). */
static volatile long s_ll_contended, s_ll_yields;
/* Time spent waiting in the contended path, in QPC ticks (PS3_SPU_STAT). */
volatile long long g_ll_wait_ticks = 0;
static inline uint32_t spu_ll_bucket_idx(uint32_t ea)
{
    return ((ea >> 7) ^ (ea >> 13)) & (SPU_LL_BUCKETS - 1u);
}
static inline void spu_ll_acquire(volatile long* lk)
{
    unsigned spins = 0;
    if (!_InterlockedExchange(lk, 1)) return;
    _InterlockedIncrement(&s_ll_contended);
    static int s_ll_stat = -1;
    if (s_ll_stat < 0) { const char* e = getenv("PS3_SPU_STAT"); s_ll_stat = (e && *e && *e != '0') ? 1 : 0; }
    LARGE_INTEGER t0;
    if (s_ll_stat) QueryPerformanceCounter(&t0);
    do {
        do {
            _mm_pause();
            if (++spins >= 4096) { spins = 0; _InterlockedIncrement(&s_ll_yields); SwitchToThread(); }
        } while (*lk);
    } while (_InterlockedExchange(lk, 1));
    if (s_ll_stat) {
        LARGE_INTEGER t1; QueryPerformanceCounter(&t1);
        _InterlockedExchangeAdd64(&g_ll_wait_ticks, t1.QuadPart - t0.QuadPart);
    }
}
static inline void spu_ll_release(volatile long* lk)
{
    _WriteBarrier();
    *lk = 0;
}
void spu_lockline_lock_ea(uint32_t ea)
{
    spu_ll_acquire(&g_ll_buckets[spu_ll_bucket_idx(ea)].lock);
}
void spu_lockline_unlock_ea(uint32_t ea)
{
    spu_ll_release(&g_ll_buckets[spu_ll_bucket_idx(ea)].lock);
}
void spu_lockline_lock(void)
{
    for (uint32_t i = 0; i < SPU_LL_BUCKETS; i++)
        spu_ll_acquire(&g_ll_buckets[i].lock);
}
void spu_lockline_unlock(void)
{
    for (uint32_t i = SPU_LL_BUCKETS; i-- > 0; )
        spu_ll_release(&g_ll_buckets[i].lock);
}
#else
#include <stdatomic.h>
static atomic_flag g_lockline = ATOMIC_FLAG_INIT;
void spu_lockline_lock(void)   { while (atomic_flag_test_and_set_explicit(&g_lockline, memory_order_acquire)) { } }
void spu_lockline_unlock(void) { atomic_flag_clear_explicit(&g_lockline, memory_order_release); }
void spu_lockline_lock_ea(uint32_t ea)   { (void)ea; spu_lockline_lock(); }
void spu_lockline_unlock_ea(uint32_t ea) { (void)ea; spu_lockline_unlock(); }
#endif

/* ===========================================================================
 * The reserved-line bitmap
 *
 * One bit per 128-byte line over the whole 32-bit guest address space: 4 MiB of
 * zero-initialized BSS, of which only the pages around addresses an SPU has
 * actually reserved are ever touched. The reference implementation scopes its
 * bitmap to the one window a single title's SPURS structures live in; this
 * runtime hands out guest memory from several disjoint regions (the ELF image,
 * the sys_memory window at 0x40000000, the raw-SPU local-store windows), and a
 * line outside a hardcoded window would be silently non-coherent, which is the
 * failure this whole file exists to remove.
 * ===========================================================================*/
#define SPU_COH_LINE_SHIFT  7                                  /* 128-byte lines */
#define SPU_COH_LINES       (1u << (32 - SPU_COH_LINE_SHIFT))   /* 2^25 lines */
#define SPU_COH_BITMAP_SZ   (SPU_COH_LINES / 8)                 /* 4 MiB */

/* Not static: the PPU store path inlines the reserved-line test. */
unsigned char s_coh_bitmap[SPU_COH_BITMAP_SZ];

/* Zero until the first GETLLAR anywhere. Keeps the PPU fast path off the
 * bitmap entirely for a title that runs no SPU code, and keeps every existing
 * test that stores through vm_write* paying one compare against a hot global.
 * Written once, under the lock; read unlocked, where a stale zero costs at most
 * one missed event on the very first reservation of the run. */
int s_coh_armed;
/* Monotonic 128B-aligned bounding box of all lines ever reserved by an SPU.
 * Initialized to an empty interval [0xFFFFFFFF, 0] so (a >= min && a <= max)
 * is always false before the first GETLLAR and false for all stack/outside
 * stores afterwards, keeping the 4 MiB s_coh_bitmap out of L1/L2 cache. */
uint32_t s_coh_min_ea = 0xFFFFFFFFu;
uint32_t s_coh_max_ea = 0u;

/* The SPU contexts that have reserved a line. Sized to match the MFC engine
 * registry in spu_channels.c, which is the ceiling on live SPU contexts. It
 * was 8 while that registry grew to 64: Code Veronica runs ~40 tasks at once,
 * and a task left out of this table never got its lock-line-lost wakeup --
 * every such wait ran to the 10 ms channel timeout, which is the whole
 * budget of one audio mixer round. */
#define SPU_COH_MAX_CTX 64
static spu_context* s_coh_ctxs[SPU_COH_MAX_CTX];
/* Compact L1-friendly mirror of each context's active reserved 128B line
 * ((ea & ~127u) | 1u, or 0 when none). Avoids chasing 40 spu_context pointers
 * on every coherent store and prevents cross-bucket resv_valid races. */
static volatile long s_coh_line_resv[SPU_COH_MAX_CTX];
/* One past the last occupied slot; trim trailing holes at release so walkers
 * do not keep scanning an old high-water mark. */
static volatile int s_coh_n = 0;

unsigned long g_spu_lr_raise = 0;

static inline void spu_coh_raise_lr(spu_context* c)
{
#if defined(_MSC_VER)
    _InterlockedOr((volatile long*)&c->event_status, (long)SPU_EVENT_LR);
#else
    __atomic_fetch_or(&c->event_status, SPU_EVENT_LR, __ATOMIC_RELEASE);
#endif
}

void spu_coh_reserve(spu_context* ctx, uint32_t ea)
{
    uint32_t line = ea >> SPU_COH_LINE_SHIFT;
    unsigned char mask = (unsigned char)(1u << (line & 7));
    if (!(s_coh_bitmap[line >> 3] & mask)) {
#if defined(_MSC_VER)
        _InterlockedOr8((volatile char*)&s_coh_bitmap[line >> 3], (char)mask);
#else
        __atomic_fetch_or(&s_coh_bitmap[line >> 3], mask, __ATOMIC_RELAXED);
#endif
        uint32_t lo = ea & ~127u;
        uint32_t hi = ea | 127u;
#if defined(_MSC_VER)
        uint32_t cur_min = s_coh_min_ea;
        while (lo < cur_min) {
            uint32_t prev = (uint32_t)_InterlockedCompareExchange((volatile long*)&s_coh_min_ea, (long)lo, (long)cur_min);
            if (prev == cur_min) break;
            cur_min = prev;
        }
        uint32_t cur_max = s_coh_max_ea;
        while (hi > cur_max) {
            uint32_t prev = (uint32_t)_InterlockedCompareExchange((volatile long*)&s_coh_max_ea, (long)hi, (long)cur_max);
            if (prev == cur_max) break;
            cur_max = prev;
        }
#else
        uint32_t cur_min = __atomic_load_n(&s_coh_min_ea, __ATOMIC_RELAXED);
        while (lo < cur_min && !__atomic_compare_exchange_n(&s_coh_min_ea, &cur_min, lo, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
        uint32_t cur_max = __atomic_load_n(&s_coh_max_ea, __ATOMIC_RELAXED);
        while (hi > cur_max && !__atomic_compare_exchange_n(&s_coh_max_ea, &cur_max, hi, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
#endif
    }
    if (!s_coh_armed) s_coh_armed = 1;

    if (!ctx) return;
    long tag = (long)((ea & ~127u) | 1u);
    /* Fast path: ctx is already registered (true for >99.99% of GETLLARs). */
    int n = s_coh_n;
    for (int i = 0; i < n; i++) {
        if (s_coh_ctxs[i] == ctx) {
#if defined(_MSC_VER)
            _InterlockedExchange(&s_coh_line_resv[i], tag);
#else
            __atomic_store_n(&s_coh_line_resv[i], tag, __ATOMIC_RELEASE);
#endif
            return;
        }
    }
    /* Slow path: register a newly-seen context under s_ctxs_insert_lock. */
#if defined(_MSC_VER)
    while (_InterlockedExchange(&s_ctxs_insert_lock, 1)) _mm_pause();
#endif
    int hole = -1;
    for (int i = 0; i < s_coh_n; i++) {
        if (s_coh_ctxs[i] == ctx) {
            hole = i;
            break;
        }
        if (!s_coh_ctxs[i] && hole < 0) hole = i;
    }
    if (hole < 0 && s_coh_n < SPU_COH_MAX_CTX) {
        hole = s_coh_n;
        s_coh_ctxs[hole] = ctx;
#if defined(_MSC_VER)
        _InterlockedExchange(&s_coh_line_resv[hole], tag);
        _WriteBarrier();
#else
        __atomic_store_n(&s_coh_line_resv[hole], tag, __ATOMIC_RELEASE);
#endif
        s_coh_n = hole + 1;
    } else if (hole >= 0) {
        s_coh_ctxs[hole] = ctx;
#if defined(_MSC_VER)
        _InterlockedExchange(&s_coh_line_resv[hole], tag);
#else
        __atomic_store_n(&s_coh_line_resv[hole], tag, __ATOMIC_RELEASE);
#endif
    }
#if defined(_MSC_VER)
    _WriteBarrier();
    s_ctxs_insert_lock = 0;
#endif
    if (hole >= 0) return;
    /* More live SPU contexts than the registry holds. The ones already in it
     * still get their events; this one would silently never wake, so say so. */
    { static int warned = 0;
      if (!warned) { warned = 1;
          fprintf(stderr, "[spu-coh] more than %d reserving SPU contexts -- "
                          "spu=0x%X will not receive lock-line events\n",
                  SPU_COH_MAX_CTX, ctx->spu_id);
          fflush(stderr); } }
}

/* Route stores to this line through the existing coherent-store barrier.
 * This marks no context and creates no SPU reservation or synthetic event.
 * Used by the optional RSX publication observer to cover lifted inline stores. */
void spu_coh_watch_line(uint32_t ea)
{
    spu_lockline_lock();
    spu_coh_reserve(NULL,ea);
    spu_lockline_unlock();
}

/* Drop a context from the reserving set.
 *
 * There was no way to do this, and the contexts that most need it are
 * TRANSIENT: spu_run_lifted_job_abi runs each job on a STACK-LOCAL
 * spu_context, which registered itself here on its first reservation and then
 * returned. The entry outlived the object, so spu_coh_notify_write walked a
 * dangling pointer -- reading resv_valid, writing event_status and calling
 * spu_ch_wake on reclaimed stack. Undefined behaviour, and observable: Guitar
 * Hero III showed THREE live-looking contexts for one dispatch, stealing each
 * other`s reservations, with every PUTLLC failing "no reservation". */
void spu_coh_unregister(spu_context* ctx)
{
    if (!ctx) return;
    /* Every run that ends here also gives back its MFC engine slot. SPURS
     * task runs never did: after 64 tasks the table was full for good, and
     * every DMA of every later task took the claim lock and shared one
     * fallback engine -- Code Veronica's lighter tasks spent ~70% of their
     * time waiting on that lock. */
    { extern void spu_mfc_release(spu_context*); spu_mfc_release(ctx); }
    /* Under the lock-line lock, which every walker of s_coh_ctxs holds: a
     * notifier that loaded this pointer just before the NULL store would
     * otherwise go on dereferencing it after the job returned and its stack
     * (or its whole async thread) was gone. GH3 at -O2 crashed that way in
     * spu_coh_notify_write, reading a freed thread stack. */
    spu_lockline_lock();
    for (int i = 0, n = s_coh_n; i < n; i++)
        if (s_coh_ctxs[i] == ctx) { s_coh_ctxs[i] = NULL; s_coh_line_resv[i] = 0; }
    while(s_coh_n>0 && !s_coh_ctxs[s_coh_n-1])--s_coh_n;
    spu_lockline_unlock();
}

/* Drop every registered context that lies in [lo, hi) -- a host thread's
 * stack, called as that thread exits. A stack-local context still registered
 * then has leaked past its unregister; the next walker would read an unmapped
 * stack (GH3 at the end of a Havok task: spu_coh_notify_write faulting).
 * ponytail: safety net that also names the leak; find the path that skips
 * spu_coh_unregister if it keeps firing. */
void spu_coh_forget_range(uintptr_t lo, uintptr_t hi)
{
    { extern void spu_mfc_forget_range(uintptr_t, uintptr_t); spu_mfc_forget_range(lo, hi); }
    spu_lockline_lock();
    for (int i = 0, n = s_coh_n; i < n; i++) {
        uintptr_t c = (uintptr_t)s_coh_ctxs[i];
        if (c >= lo && c < hi) {
            static int _n = 0;
            if (_n++ < 16)
                fprintf(stderr, "[spu-coh] leaked ctx %p (img=%d) dropped at thread exit\n",
                        (void*)c, s_coh_ctxs[i]->image_id);
            s_coh_ctxs[i] = NULL;
            s_coh_line_resv[i] = 0;
        }
    }
    while(s_coh_n>0 && !s_coh_ctxs[s_coh_n-1])--s_coh_n;
    spu_lockline_unlock();
}

int spu_coh_is_reserved(uint32_t addr)
{
    if (addr < s_coh_min_ea || addr > s_coh_max_ea) return 0;
    uint32_t line = addr >> SPU_COH_LINE_SHIFT;
    return (s_coh_bitmap[line >> 3] >> (line & 7)) & 1u;
}

/* A DMA PUT is issued BY an SPU, and hardware does not take that SPU's own
 * reservation away for its own MFC write -- the MFC is part of the same SPE.
 * Our notify had no way to say "everyone but me", so an SPU that reserved a
 * line and then DMA'd a buffer overlapping it killed its own reservation and
 * its next PUTLLC could never succeed. Guitar Hero III's job policy module
 * livelocks exactly there: 16 million atomic ops on one line, every PUTLLC
 * failing for "no reservation", 600k of them self-inflicted.
 *
 * The PUTLLC path already guards this case by dropping its own reservation
 * before notifying; this gives the DMA path the same ability. */
void spu_coh_notify_write_except(uint32_t ea, const void* self)
{
    uint32_t line = ea & ~127u;
    long want = (long)(line | 1u);
    for (int i = 0, n = s_coh_n; i < n; i++) {
        if (s_coh_line_resv[i] != want) continue;
        spu_context* c = s_coh_ctxs[i];
        if (!c || (const void*)c == self) continue;
#if defined(_MSC_VER)
        if (_InterlockedCompareExchange(&s_coh_line_resv[i], 0, want) != want) continue;
#else
        s_coh_line_resv[i] = 0;
#endif
        if (c->resv_valid && (c->resv_ea & ~127u) == line) {
            spu_coh_raise_lr(c);
            c->resv_valid = 0;
            g_spu_lr_raise++;
            spu_ch_wake(c);
        }
    }
}

/* Locked PPU stores, and the lines they hit most (racy counters, diagnostics). */
static volatile long s_coh_stores, s_coh_wakes;
#define SPU_COH_HOT 16
static uint32_t s_coh_hot_line[SPU_COH_HOT];
static unsigned s_coh_hot_ct[SPU_COH_HOT];

void spu_coh_stats_report(void* fp)
{
    FILE* f = (FILE*)fp;
#if defined(_MSC_VER)
    long c = _InterlockedExchange(&s_ll_contended, 0), y = _InterlockedExchange(&s_ll_yields, 0);
#else
    long c = 0, y = 0;
#endif
    fprintf(f, "[PERF-COH] locked PPU stores %ld, SPU wakes %ld, lock contended %ld, yields %ld, box [%08X..%08X] | hot lines:",
            s_coh_stores, s_coh_wakes, c, y, s_coh_min_ea, s_coh_max_ea);
    s_coh_stores = 0; s_coh_wakes = 0;
    for (int r = 0; r < 6; r++) {
        int b = -1;
        for (int i = 0; i < SPU_COH_HOT; i++)
            if (s_coh_hot_ct[i] && (b < 0 || s_coh_hot_ct[i] > s_coh_hot_ct[b])) b = i;
        if (b < 0) break;
        fprintf(f, " %08X x%u", s_coh_hot_line[b], s_coh_hot_ct[b]);
        s_coh_hot_ct[b] = 0;
    }
    for (int i = 0; i < SPU_COH_HOT; i++) { s_coh_hot_ct[i] = 0; s_coh_hot_line[i] = 0; }
    fprintf(f, "\n");
}

void spu_coh_notify_write(uint32_t ea)
{
    uint32_t line = ea & ~127u;
    long want = (long)(line | 1u);
    s_coh_stores++;
    { int i = (int)((line >> 7) * 2654435761u >> 28) & (SPU_COH_HOT - 1);
      if (s_coh_hot_line[i] == line || !s_coh_hot_ct[i]) { s_coh_hot_line[i] = line; s_coh_hot_ct[i]++; } }
    for (int i = 0, n = s_coh_n; i < n; i++) {
        if (s_coh_line_resv[i] != want) continue;
        spu_context* c = s_coh_ctxs[i];
        if (!c) continue;
#if defined(_MSC_VER)
        if (_InterlockedCompareExchange(&s_coh_line_resv[i], 0, want) != want) continue;
#else
        s_coh_line_resv[i] = 0;
#endif
        if (c->resv_valid && (c->resv_ea & ~127u) == line) {
            spu_coh_raise_lr(c);
            c->resv_valid = 0;          /* reservation lost, PUTLLC must fail */
            { static int s_w = -1;
              if (s_w < 0) s_w = getenv("SPU_PUTLLC_WHY") ? 1 : 0;
              if (s_w) { static unsigned long long n;
                  if ((++n % 200000) == 1)
                      fprintf(stderr, "[resv-lost] %llu: line 0x%08X taken from img=%d ctx=%p\n",
                              n, line, c->image_id, (void*)c); } }
            g_spu_lr_raise++;
            s_coh_wakes++;
            spu_ch_wake(c);
        }
    }
}

#ifdef __cplusplus
}
#endif
