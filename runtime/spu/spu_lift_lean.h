/* spu_lift_lean.h -- the MFC channel accesses of the optimized SPU images
 * (tools/cv_spu_fast.py) without a call each. A DMA is six register writes and
 * one command, about a million times a second; the writes only store a field.
 * Same effect as the fast paths at the top of spu_wrch / spu_rdch, which stay
 * for every other case. */
#ifndef SPU_LIFT_LEAN_H
#define SPU_LIFT_LEAN_H
static inline __attribute__((always_inline)) void spu_wrch_x(spu_context* ctx, uint32_t channel, u128 value)
{
    if (__builtin_constant_p(channel)) {
        const uint32_t v = value._u32[0];
        switch (channel) {
        case MFC_LSA:       ctx->mfc_lsa = v;        return;
        case MFC_EAH:       ctx->mfc_eah = v;        return;
        case MFC_EAL:       ctx->mfc_eal = v;        return;
        case MFC_Size:      ctx->mfc_size = v;       return;
        case MFC_TagID:     ctx->mfc_tag = v & 0x1F; return;
        case MFC_WrTagMask: ctx->mfc_tag_mask = v;   return;
        case MFC_WrTagUpdate:
            if (!(ctx->event_mask & 0x1u) && !ctx->list_stall_mask) {
                ctx->mfc_tag_status = ctx->mfc_tag_mask;
                return;
            }
            break;
        default: break;
        }
    }
    spu_wrch(ctx, channel, value);
}
static inline __attribute__((always_inline)) u128 spu_rdch_x(spu_context* ctx, uint32_t channel)
{
    if (__builtin_constant_p(channel) && channel == MFC_RdTagStat) {
        u128 r; memset(&r, 0, sizeof r);
        r._u32[0] = ctx->mfc_tag_status;
        return r;
    }
    return spu_rdch(ctx, channel);
}
#define spu_wrch spu_wrch_x
#define spu_rdch spu_rdch_x
#endif
