"""Optimize lifted SPU C code by eliminating direct trampoline returns.

1. Merges weakly connected components (2 <= size <= 80) into single super-functions
   connected by `goto`, allowing the compiler to keep `ctx->gpr[...]` in XMM/YMM
   registers across basic blocks.
2. Replaces all remaining direct same-image trampoline returns with
   `__attribute__((musttail)) return target(ctx);`, eliminating `spu_drain_call`
   overhead and TLS trampoline dispatch on every branch.
"""
import argparse
import re
from collections import defaultdict
from pathlib import Path


NATIVE_SPU_0009_HELPERS = r"""
/* Native x64 C replacements for the hottest functions in spu_0009 (spu_execute2_task.elf). */
static inline uint32_t cv_spu_ls_rd32(const spu_context* ctx, uint32_t a) {
    uint32_t v;
    memcpy(&v, ctx->ls + (a & SPU_LS_MASK), 4);
    return SPU_BSWAP32(v);
}

static inline void cv_spu_ls_wr32(spu_context* ctx, uint32_t a, uint32_t v) {
    v = SPU_BSWAP32(v);
    memcpy(ctx->ls + (a & SPU_LS_MASK), &v, 4);
}

extern void spu_dma_direct(spu_context* ctx, uint32_t lsa, uint64_t ea,
                           uint32_t size, uint32_t tag, uint32_t cmd);
extern void spu_dma_get_direct_wait(spu_context* ctx, uint32_t lsa, uint64_t ea,
                                    uint32_t size, uint32_t tag);

static inline void cv_spu_dma_loop(spu_context* ctx, uint32_t lsa, uint64_t ea,
                                   uint32_t size, uint32_t tag, uint32_t cmd) {
    spu_dma_direct(ctx, lsa, ea, size, tag, cmd);
}

static inline void cv_spu_dma_get_wait(spu_context* ctx, uint32_t lsa, uint64_t ea,
                                       uint32_t size, uint32_t tag) {
    spu_dma_get_direct_wait(ctx, lsa, ea, size, tag);
}

static void cv_native_spu_0009_00020D38(spu_context* ctx) {
    uint32_t lsa  = ctx->gpr[3]._u32[0];
    uint64_t ea   = ((uint64_t)ctx->gpr[4]._u32[0] << 32) | (uint64_t)ctx->gpr[4]._u32[1];
    uint32_t size = ctx->gpr[5]._u32[0];
    uint32_t tag  = ctx->gpr[6]._u32[0];
    uint32_t cmd  = ctx->gpr[7]._u32[0];
    cv_spu_dma_loop(ctx, lsa, ea, size, tag, cmd);
    SPU_RET(ctx);
}

static inline u128 cv_spu_splat32(uint32_t v) {
    return (u128){ ._u32 = { v, v, v, v } };
}

static void cv_native_spu_0009_0000B630_impl(spu_context* ctx, const uint32_t state_ls, const uint32_t base_vertex) {
    /* 1. Cache vertex attribute table (320 bytes) in Local Store */
    const uint32_t ea_attr = cv_spu_ls_rd32(ctx, state_ls + 44u);
    if (ea_attr != cv_spu_ls_rd32(ctx, 0x22E10u)) {
        const uint32_t ls_dst = (ea_attr & 15u) + cv_spu_ls_rd32(ctx, 0x22E30u);
        cv_spu_ls_wr32(ctx, 0x22E20u, ls_dst);
        cv_spu_dma_get_wait(ctx, ls_dst, (uint64_t)ea_attr, 320u, 6u);
        cv_spu_ls_wr32(ctx, 0x22E10u, ea_attr);
    }
    uint32_t ls_attr = cv_spu_ls_rd32(ctx, 0x22E20u);
    cv_spu_ls_wr32(ctx, state_ls + 44u, ls_attr);

    /* 2. Cache vertex buffer pointer table (80 bytes) in Local Store */
    const uint32_t ea_vbuf = cv_spu_ls_rd32(ctx, state_ls + 20u);
    if (ea_vbuf != cv_spu_ls_rd32(ctx, 0x22E70u)) {
        const uint32_t ls_dst = (ea_vbuf & 15u) + cv_spu_ls_rd32(ctx, 0x22E90u);
        cv_spu_ls_wr32(ctx, 0x22E80u, ls_dst);
        cv_spu_dma_get_wait(ctx, ls_dst, (uint64_t)ea_vbuf, 80u, 7u);
        cv_spu_ls_wr32(ctx, 0x22E70u, ea_vbuf);
    }
    const uint32_t ls_vbuf = cv_spu_ls_rd32(ctx, 0x22E80u);
    cv_spu_ls_wr32(ctx, state_ls + 20u, ls_vbuf);

    /* 3. Emit NV4097_SET_VERTEX_DATA_ARRAY_OFFSET for streams 0..3 */
    for (uint32_t stream = 0u; stream <= 3u; ++stream) {
        const uint32_t stream_off = stream << 2;
        const uint32_t stride     = cv_spu_ls_rd32(ctx, state_ls + stream_off + 68u);
        const uint32_t v_off      = cv_spu_ls_rd32(ctx, state_ls + stream_off + 84u);
        const uint32_t vb_ea      = cv_spu_ls_rd32(ctx, ls_vbuf + stream_off);

        for (uint32_t i = 0u; ; ++i) {
            const uint32_t entry = ls_attr + i * 20u;
            if (cv_spu_ls_rd32(ctx, entry + 12u) == 0u) break;
            if (cv_spu_ls_rd32(ctx, entry + 16u) != stream) continue;

            const uint32_t attr_reg = cv_spu_ls_rd32(ctx, entry + 0u) & 0xFFu;
            const uint32_t attr_off = cv_spu_ls_rd32(ctx, entry + 4u);

            uint32_t vb_loc = 0u;
            uint32_t vb_base_off = 0u;
            if (vb_ea != 0u) {
                if (cv_spu_ls_rd32(ctx, 0x22EA0u + stream_off) != vb_ea) {
                    const uint32_t ls_vb = (vb_ea & 15u) + cv_spu_ls_rd32(ctx, 0x22EC0u + stream_off);
                    cv_spu_ls_wr32(ctx, 0x22EB0u + stream_off, ls_vb);
                    cv_spu_dma_get_wait(ctx, ls_vb + 4u, (uint64_t)vb_ea + 4u, 40u, 8u);
                    cv_spu_ls_wr32(ctx, 0x22EA0u + stream_off, vb_ea);
                }
                const uint32_t ls_vb = cv_spu_ls_rd32(ctx, 0x22EB0u + stream_off);
                vb_loc      = cv_spu_ls_rd32(ctx, ls_vb + 28u);
                vb_base_off = cv_spu_ls_rd32(ctx, ls_vb + 40u);
            }

            const uint32_t rsx_offset = vb_base_off + base_vertex * stride + v_off + attr_off;
            const uint32_t cache_addr = state_ls + (i << 2) + 3624u;
            if (cv_spu_ls_rd32(ctx, cache_addr) == rsx_offset) continue;

            const uint32_t cmd = cv_spu_ls_rd32(ctx, state_ls + 4u);
            uint32_t cur = cv_spu_ls_rd32(ctx, cmd + 8u);
            const uint32_t end = cv_spu_ls_rd32(ctx, cmd + 4u);
            int emit = 1;
            if (cur + 8u > end) {
                const uint32_t flush_fn = cv_spu_ls_rd32(ctx, cmd + 12u);
                u128 saved_lr = ctx->gpr[0];
                ctx->gpr[3] = (u128){ ._u32 = { cmd, 0, 0, 0 } };
                ctx->gpr[4] = (u128){ ._u32 = { 2u, 0, 0, 0 } };
                ctx->gpr[0] = spu_link(0xBB90);
                {
                    int32_t _si = (int32_t)ctx->image_id;
                    ctx->pc = flush_fn;
                    ctx->host_depth++;
                    spu_indirect_branch(ctx);
                    spu_drain_call(ctx, 0xBB90);
                    ctx->host_depth--;
                    spu_img_restore(ctx, _si);
                }
                ctx->gpr[0] = saved_lr;
                ls_attr = cv_spu_ls_rd32(ctx, state_ls + 44u);
                if (ctx->gpr[3]._u32[0] != 0u) {
                    emit = 0;
                } else {
                    cur = cv_spu_ls_rd32(ctx, cmd + 8u);
                }
            }
            if (emit) {
                cv_spu_ls_wr32(ctx, cur + 0u, 0x00040000u | (5760u + (attr_reg << 2)));
                cv_spu_ls_wr32(ctx, cur + 4u, rsx_offset | (vb_loc << 31));
                cv_spu_ls_wr32(ctx, cmd + 8u, cur + 8u);
            }
            cv_spu_ls_wr32(ctx, cache_addr, rsx_offset);
        }
    }

    /* 4. Restore original main-memory EAs */
    cv_spu_ls_wr32(ctx, state_ls + 20u, ea_vbuf);
    cv_spu_ls_wr32(ctx, state_ls + 44u, ea_attr);
}

static void cv_native_spu_0009_0000B630(spu_context* ctx) {
    cv_native_spu_0009_0000B630_impl(ctx, ctx->gpr[3]._u32[0], ctx->gpr[4]._u32[0]);
    SPU_RET(ctx);
}

static void cv_native_spu_0009_0001C0E0(spu_context* ctx) {
    uint32_t cur = ctx->gpr[24]._u32[0];
    const uint32_t cmd  = ctx->gpr[86]._u32[0];
    const uint32_t mode = ctx->gpr[84]._u32[0] & 0xFFu;
    const uint32_t cntm = ctx->gpr[89]._u32[0];

    cv_spu_ls_wr32(ctx, cur + 0u,  0x400C1714u);
    cv_spu_ls_wr32(ctx, cur + 4u,  0u);
    cv_spu_ls_wr32(ctx, cur + 8u,  0u);
    cv_spu_ls_wr32(ctx, cur + 12u, 0u);
    cv_spu_ls_wr32(ctx, cur + 16u, 0x00041808u);
    cv_spu_ls_wr32(ctx, cur + 20u, mode);
    cv_spu_ls_wr32(ctx, cur + 24u, 0x00041814u);
    cv_spu_ls_wr32(ctx, cur + 28u, cntm << 24);
    cur += 32u;
    cv_spu_ls_wr32(ctx, cmd + 8u, cur);

    ctx->gpr[24] = cv_spu_splat32(cur);
    ctx->gpr[90] = cv_spu_splat32(cntm + 1u);

    if (ctx->gpr[88]._u32[0] == 0u) {
        __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001C278(ctx);
    }
    ctx->gpr[82] = cv_spu_splat32(0x5FFC1814u);
    ctx->gpr[80] = cv_spu_splat32(0u);
    ctx->gpr[83] = cv_spu_splat32(0x0007FF00u);
    ctx->gpr[81] = cv_spu_splat32(8192u);
    __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001C1D0(ctx);
}

static void cv_native_spu_0009_0001C320(spu_context* ctx) {
    const uint32_t cur = ctx->gpr[24]._u32[0];
    const uint32_t cmd = ctx->gpr[86]._u32[0];
    cv_spu_ls_wr32(ctx, cur + 0u, 0x00041808u);
    cv_spu_ls_wr32(ctx, cur + 4u, 0u);
    cv_spu_ls_wr32(ctx, cmd + 8u, cur + 8u);
    __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001C368(ctx);
}

static void cv_native_spu_0009_00016260(spu_context* ctx) {
    if (ctx->ls[0x3A370u] != 0u) {
        __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_00016510(ctx);
    }
    const uint32_t r1 = ctx->gpr[1]._u32[0];
    const uint32_t idx = cv_spu_ls_rd32(ctx, r1 + 0xFECu);
    ctx->gpr[12] = cv_spu_splat32(idx);
    const uint32_t base = r1 + 32u + idx * 12u;
    const uint32_t cur = cv_spu_ls_rd32(ctx, base + 0x3D0u);
    cv_spu_ls_wr32(ctx, base + 0x3D0u, cur + 8u);
    const uint32_t lim = cv_spu_ls_rd32(ctx, base + 0x3D4u);
    ctx->gpr[9] = cv_spu_splat32(cur);
    if (lim <= cur) {
        __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_00016488(ctx);
    }
    __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_000162C4(ctx);
}

static void cv_native_spu_0009_000162DC(spu_context* ctx) {
    cv_spu_ls_wr32(ctx, 0x22D90u, cv_spu_ls_rd32(ctx, 0x22D90u) + 1u);
    const uint32_t ea0 = ctx->gpr[9]._u32[0];
    if (ea0 == 0u) {
        __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_00016510(ctx);
    }
    const uint32_t ls0 = (ea0 & 15u) + cv_spu_ls_rd32(ctx, 0x22DC0u);
    cv_spu_dma_get_wait(ctx, ls0, (uint64_t)ea0, 8u, 4u);
    const uint32_t ea1 = cv_spu_ls_rd32(ctx, ls0 + 4u);
    const uint32_t ls1 = (ea1 & 15u) + cv_spu_ls_rd32(ctx, 0x22DD0u);
    ctx->gpr[91] = cv_spu_splat32(ls1);
    cv_spu_dma_get_wait(ctx, ls1, (uint64_t)ea1, 128u, 5u);
    const uint32_t prev_ls = ctx->gpr[90]._u32[0];
    if (prev_ls == 0u) {
        __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_00017568(ctx);
    }
    const uint32_t w_new = cv_spu_ls_rd32(ctx, ls1);
    const uint32_t w_old = cv_spu_ls_rd32(ctx, prev_ls);
    if (((w_new >> 8) & 0xF0u) == ((w_old >> 8) & 0xF0u)) {
        __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_000192B8(ctx);
    }
    ctx->gpr[80] = cv_spu_splat32(cv_spu_ls_rd32(ctx, prev_ls + 12u));
    __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_000163B8(ctx);
}

static inline void cv_spu_call_state(spu_context* ctx, void (*fn)(spu_context*),
                                     uint32_t state, uint32_t val, uint32_t ret_pc) {
    int32_t _si = (int32_t)ctx->image_id;
    ctx->gpr[3] = cv_spu_splat32(state);
    ctx->gpr[4] = cv_spu_splat32(val);
    ctx->gpr[0] = spu_link(ret_pc);
    ctx->host_depth++;
    fn(ctx);
    if (__builtin_expect(g_spu_trampoline_fn != 0 || (ctx->pc & SPU_LS_MASK) != (ret_pc & SPU_LS_MASK), 0))
        spu_drain_call(ctx, ret_pc);
    ctx->host_depth--;
    if (__builtin_expect((int32_t)ctx->image_id != _si, 0))
        spu_img_restore(ctx, _si);
}

static void cv_native_spu_0009_00017730(spu_context* ctx);

static void cv_native_spu_0009_00017670(spu_context* ctx) {
    const uint32_t r91 = ctx->gpr[91]._u32[0];
    const uint32_t state = ctx->gpr[1]._u32[0] + 464u;
    uint32_t v;
    v = cv_spu_ls_rd32(ctx, r91 + 4u);
    if (cv_spu_ls_rd32(ctx, state + 0x08u) != v)
        cv_spu_call_state(ctx, spu_0009_at_00940C00_spu_func_0000C3D8, state, v, 0x17690u);
    v = cv_spu_ls_rd32(ctx, r91 + 8u);
    if (cv_spu_ls_rd32(ctx, state + 0x0Cu) != v)
        cv_spu_call_state(ctx, spu_0009_at_00940C00_spu_func_0000A170, state, v, 0x176A8u);
    v = cv_spu_ls_rd32(ctx, r91 + 16u);
    if (cv_spu_ls_rd32(ctx, state + 0x14u) != v)
        cv_spu_call_state(ctx, spu_0009_at_00940C00_spu_func_00009510, state, v, 0x176B8u);
    v = cv_spu_ls_rd32(ctx, r91 + 12u);
    if (cv_spu_ls_rd32(ctx, state + 0x10u) != v)
        cv_spu_call_state(ctx, spu_0009_at_00940C00_spu_func_0000E7D0, state, v, 0x176C8u);

    const uint32_t ea  = cv_spu_ls_rd32(ctx, r91 + 12u);
    const uint32_t r87 = cv_spu_ls_rd32(ctx, r91 + 20u);
    ctx->gpr[80] = cv_spu_splat32(ea);
    ctx->gpr[87] = cv_spu_splat32(r87);
    if (ea != cv_spu_ls_rd32(ctx, 0x231A0u)) {
        const uint32_t dst = (ea & 15u) + cv_spu_ls_rd32(ctx, 0x231C0u);
        cv_spu_ls_wr32(ctx, 0x231B0u, dst);
        cv_spu_dma_get_wait(ctx, dst, (uint64_t)ea, 16u, 22u);
        cv_spu_ls_wr32(ctx, 0x231A0u, ea);
    }
    __attribute__((musttail)) return cv_native_spu_0009_00017730(ctx);
}

static void cv_native_spu_0009_00017730(spu_context* ctx) {
    const uint32_t r91 = ctx->gpr[91]._u32[0];
    const uint32_t r8  = cv_spu_ls_rd32(ctx, 0x231B0u);
    cv_spu_ls_wr32(ctx, r91 + 12u, r8);
    ctx->gpr[8]  = cv_spu_splat32(r8);
    ctx->gpr[84] = cv_spu_splat32(1u);
    const uint32_t w = cv_spu_ls_rd32(ctx, r8);
    ctx->gpr[25] = cv_spu_splat32(w);
    const uint32_t idx = (((w << 21) >> 24) - 1u);
    switch (idx) {
        case 0u: __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001C000(ctx);
        case 1u: __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001CC88(ctx);
        case 2u: __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001CC78(ctx);
        case 3u: __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001CC80(ctx);
        default: __attribute__((musttail)) return spu_0009_at_00940C00_spu_func_0001C008(ctx);
    }
}
"""

NATIVE_SPU_0009_OVERRIDES = {
    "0000B630": "cv_native_spu_0009_0000B630(ctx);",
    "00020D38": "cv_native_spu_0009_00020D38(ctx);",
    "00020DF0": "cv_native_spu_0009_00020D38(ctx);",
    "0001C0E0": "__attribute__((musttail)) return cv_native_spu_0009_0001C0E0(ctx);",
    "0001C320": "__attribute__((musttail)) return cv_native_spu_0009_0001C320(ctx);",
    "00016260": "__attribute__((musttail)) return cv_native_spu_0009_00016260(ctx);",
    "000162DC": "__attribute__((musttail)) return cv_native_spu_0009_000162DC(ctx);",
    "00017670": "__attribute__((musttail)) return cv_native_spu_0009_00017670(ctx);",
    "00017730": "__attribute__((musttail)) return cv_native_spu_0009_00017730(ctx);",
}

# Hoist cache-hit early-outs above the 11..41 register stack spill prologues
NATIVE_SPU_0009_EARLY_OUTS = {
    "0000E7D0": "if (cv_spu_ls_rd32(ctx, ctx->gpr[3]._u32[0] + 0x10u) == ctx->gpr[4]._u32[0]) { SPU_RET(ctx); }",
    "0000C3D8": "if (cv_spu_ls_rd32(ctx, ctx->gpr[3]._u32[0] + 0x08u) == ctx->gpr[4]._u32[0]) { SPU_RET(ctx); }",
    "00009510": "if (cv_spu_ls_rd32(ctx, ctx->gpr[3]._u32[0] + 0x14u) == ctx->gpr[4]._u32[0]) { SPU_RET(ctx); }",
    "0000A170": "if (cv_spu_ls_rd32(ctx, ctx->gpr[3]._u32[0] + 0x0Cu) == ctx->gpr[4]._u32[0]) { SPU_RET(ctx); }",
    "00008980": "if (ctx->gpr[7]._u32[0] == 0u || cv_spu_ls_rd32(ctx, ctx->gpr[4]._u32[0] + 36u) == 0u) { SPU_RET(ctx); }",
}


def optimize_spu_source(src: str, prefix: str, max_cluster: int = 80, allow_irq: bool = False) -> tuple[str, dict]:
    if "spu_iret" in src:
        raise RuntimeError(f"Refusing to bypass trampolines on iret-using image {prefix}")
    has_irq = "ctx->int_enable" in src
    if has_irq and not allow_irq:
        raise RuntimeError(f"Refusing to bypass trampolines on interrupt-using image {prefix} without --allow-irq")

    fn_re = re.compile(
        rf"^void ({re.escape(prefix)}_spu_func_([0-9A-F]+))\(spu_context\* ctx\) \{{",
        re.M,
    )
    reg_pos = src.find("typedef struct { uint32_t addr;")
    if reg_pos == -1:
        reg_pos = src.find("static const spu_func_entry")
    if reg_pos == -1:
        reg_marker = f"void {prefix}_spu_recomp_register("
        reg_pos = src.find(reg_marker)
    if reg_pos == -1:
        raise RuntimeError(f"Could not find function table or register fn for {prefix}")

    matches = list(fn_re.finditer(src, 0, reg_pos))
    if not matches:
        raise RuntimeError(f"No functions found for {prefix}")

    header = src[: matches[0].start()]
    footer = src[reg_pos:]

    funcs: dict[str, tuple[str, str]] = {}  # addr -> (full_name, inner_body)
    order: list[str] = []
    for i, m in enumerate(matches):
        start = m.start()
        end = matches[i + 1].start() if i + 1 < len(matches) else reg_pos
        chunk = src[start:end]
        open_brace = chunk.find("{")
        close_brace = chunk.rfind("}")
        inner = chunk[open_brace + 1 : close_brace]
        addr = m.group(2)
        funcs[addr] = (m.group(1), inner)
        order.append(addr)

    tramp_re = re.compile(
        rf"\{{ ctx->pc = 0x[0-9A-Fa-f]+; g_spu_trampoline_fn = {re.escape(prefix)}_spu_func_([0-9A-F]+); return; \}}"
    )

    edges: dict[str, set[str]] = defaultdict(set)
    rev: dict[str, set[str]] = defaultdict(set)
    for addr, (_, inner) in funcs.items():
        for tgt in tramp_re.findall(inner):
            if tgt in funcs:
                edges[addr].add(tgt)
                rev[tgt].add(addr)

    # Find weakly connected components
    visited: set[str] = set()
    wccs: list[list[str]] = []
    for addr in order:
        if addr in visited:
            continue
        comp: list[str] = []
        q = [addr]
        visited.add(addr)
        while q:
            u = q.pop()
            comp.append(u)
            for v in edges[u] | rev[u]:
                if v not in visited:
                    visited.add(v)
                    q.append(v)
        comp.sort(key=lambda a: int(a, 16))
        wccs.append(comp)

    drain_re = re.compile(r"spu_drain_call\(ctx,\s*(0x[0-9A-Fa-f]+)\);")
    img_re = re.compile(r"spu_img_restore\(ctx,\s*_si\);")

    def inline_drain_and_img(code: str) -> str:
        code = drain_re.sub(
            r"if (__builtin_expect(g_spu_trampoline_fn != 0 || (ctx->pc & SPU_LS_MASK) != (\1u & SPU_LS_MASK), 0)) spu_drain_call(ctx, \1);",
            code,
        )
        code = img_re.sub(
            r"if (__builtin_expect((int32_t)ctx->image_id != _si, 0)) spu_img_restore(ctx, _si);",
            code,
        )
        return code

    out_parts: list[str] = [header]
    overrides = NATIVE_SPU_0009_OVERRIDES if prefix == "spu_0009_at_00940C00" else {}
    early_outs = NATIVE_SPU_0009_EARLY_OUTS if prefix == "spu_0009_at_00940C00" else {}
    if overrides:
        out_parts.append(NATIVE_SPU_0009_HELPERS + "\n")
    stats = {"clusters": 0, "clustered_funcs": 0, "goto_jumps": 0, "musttail_jumps": 0, "native_overrides": 0, "early_outs": 0}
    cluster_id = 0

    for comp in wccs:
        if 2 <= len(comp) <= max_cluster:
            comp_set = set(comp)
            cid = cluster_id
            cluster_id += 1
            stats["clusters"] += 1
            stats["clustered_funcs"] += len(comp)

            cluster_fn = f"{prefix}_cluster_{cid}"
            lines = [f"static void {cluster_fn}(spu_context* ctx, uint32_t _entry) {{"]
            lines.append("    switch (_entry) {")
            for a in comp:
                lines.append(f"        case 0x{a}u: goto bb_{a};")
            lines.append("        default: return;")
            lines.append("    }")

            for a in comp:
                _, inner = funcs[a]

                def repl_cluster(m: re.Match) -> str:
                    tgt = m.group(1)
                    if tgt in comp_set:
                        stats["goto_jumps"] += 1
                        if has_irq:
                            return f"{{ if (__builtin_expect(ctx->int_enable && (ctx->event_status & ctx->event_mask), 0)) {m.group(0)} goto bb_{tgt}; }}"
                        return f"goto bb_{tgt};"
                    return m.group(0)

                patched = inline_drain_and_img(tramp_re.sub(repl_cluster, inner))
                lines.append(f"bb_{a}: {{")
                if a in early_outs:
                    stats["early_outs"] += 1
                    lines.append(f"    {early_outs[a]}")
                lines.append(patched)
                lines.append("    return;")
                lines.append("}")

            lines.append("}\n")
            for a in comp:
                full_name, _ = funcs[a]
                if a in overrides:
                    stats["native_overrides"] += 1
                    lines.append(f"void {full_name}(spu_context* ctx) {{ {overrides[a]} }}")
                elif a in early_outs:
                    lines.append(f"void {full_name}(spu_context* ctx) {{ {early_outs[a]} {cluster_fn}(ctx, 0x{a}u); }}")
                else:
                    lines.append(f"void {full_name}(spu_context* ctx) {{ {cluster_fn}(ctx, 0x{a}u); }}")
            lines.append("\n")
            out_parts.append("\n".join(lines))
        else:
            for a in comp:
                full_name, inner = funcs[a]
                if a in overrides:
                    stats["native_overrides"] += 1
                    out_parts.append(f"void {full_name}(spu_context* ctx) {{ {overrides[a]} }}\n\n")
                    continue

                def repl_tail(m: re.Match) -> str:
                    tgt = m.group(1)
                    stats["musttail_jumps"] += 1
                    if has_irq:
                        return f"{{ if (__builtin_expect(ctx->int_enable && (ctx->event_status & ctx->event_mask), 0)) {m.group(0)} __attribute__((musttail)) return {prefix}_spu_func_{tgt}(ctx); }}"
                    return f"{{ __attribute__((musttail)) return {prefix}_spu_func_{tgt}(ctx); }}"

                patched = inline_drain_and_img(tramp_re.sub(repl_tail, inner))
                eo = ""
                if a in early_outs:
                    stats["early_outs"] += 1
                    eo = f"\n        {early_outs[a]}"
                out_parts.append(f"void {full_name}(spu_context* ctx) {{{eo}{patched}}}\n\n")

    out_parts.append(footer)
    return "".join(out_parts), stats


GEN_RE = re.compile(r"^\s*ctx->gpr\[(\d+)\] = spu_(cbd|chd|cwd|cdd|cbx|chx|cwx|cdx)\(")
SET_RE = re.compile(r"^\s*ctx->gpr\[(\d+)\] = spu_\w+\(")
SHUF_RE = re.compile(r"^(\s*ctx->gpr\[\d+\] = )spu_shufb(\(ctx->gpr\[\d+\], ctx->gpr\[\d+\], ctx->gpr\[(\d+)\]\);\s*)$")
KEEP_RE = re.compile(r"^\s*(spu_ls_write128\(|spu_wrch\(|/\*|if \(ctx->gpr\[\d+\]\._u(16|32)\[0\] [!=]= 0\))")


def insertions(text: str) -> str:
    """shufb whose control was generated by cbd/chd/cwd/cdd earlier in the same
    straight-line run: a plain scalar insertion, named as such."""
    out, kind = [], {}
    for line in text.split("\n"):
        m = SHUF_RE.match(line)
        if m and m.group(3) in kind:
            line = f"{m.group(1)}spu_shufb_c{kind[m.group(3)]}{m.group(2)}"
        s = SET_RE.match(line)
        if s and line.count(";") == 1:
            g = GEN_RE.match(line)
            kind.pop(s.group(1), None)
            if g:
                kind[g.group(1)] = g.group(2)[1]
        elif not line.strip() or (KEEP_RE.match(line) and "host_depth" not in line):
            pass
        else:
            kind.clear()
        out.append(line)
    return "\n".join(out)


def lean(text: str) -> str:
    """Registers never overlap local store or guest memory (SPU_CTX_ARG)."""
    text = re.sub(r'#include "[./\w]*spu_helpers\.h"\n', '#include "spu_helpers.h"\n#include "spu_lift_lean.h"\n', text, count=1)
    text = re.sub(r"(?<!const )\bspu_context\* ctx(?=[,)])", "SPU_CTX_ARG", text)
    return text.replace("void (*_tf)(spu_context*) =", "spu_tramp_t _tf = (spu_tramp_t)").replace("_tf = spu_take_interrupt(ctx, _tf)", "_tf = (spu_tramp_t)spu_take_interrupt(ctx, (void (*)(spu_context*))_tf)")


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--input", required=True, type=Path)
    p.add_argument("--output", required=True, type=Path)
    p.add_argument("--prefix", help="default: from the first lifted function")
    p.add_argument("--max-cluster", type=int, default=80)
    p.add_argument("--allow-irq", action="store_true")
    args = p.parse_args()

    src = args.input.read_text(encoding="utf-8", errors="surrogateescape")
    if not args.prefix:
        args.prefix = re.search(r"^void (\w+?)_spu_func_[0-9A-F]+\(spu_context\* ctx\) \{", src, re.M).group(1)
    out, stats = optimize_spu_source(src, args.prefix, args.max_cluster, args.allow_irq)
    if args.prefix == "spu_0009_at_00940C00":   # a bad program record must not move the ring every task shares
        at = "ctx->gpr[5] = spu_ai(ctx->gpr[82], 128);"
        assert out.count(at) == 1, out.count(at)
        out = out.replace(at, "{ extern void cv_fp_record_check(spu_context*); cv_fp_record_check(ctx); } " + at)
    out = lean(insertions(out))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    hdr_in = args.input.with_name("spu_recomp.h")
    if hdr_in.exists():
        hdr_out = args.output.with_name("spu_recomp.h")
        hdr_txt = lean(hdr_in.read_text(encoding="utf-8", errors="surrogateescape"))
        if not hdr_out.exists() or hdr_out.read_text(encoding="utf-8", errors="surrogateescape") != hdr_txt:
            hdr_out.write_text(hdr_txt, encoding="utf-8", errors="surrogateescape", newline="\n")
    if not args.output.exists() or args.output.read_text(encoding="utf-8", errors="surrogateescape") != out:
        args.output.write_text(out, encoding="utf-8", errors="surrogateescape", newline="\n")
    print(f"[cv_spu_fast] {args.prefix}: {stats}")


if __name__ == "__main__":
    main()
