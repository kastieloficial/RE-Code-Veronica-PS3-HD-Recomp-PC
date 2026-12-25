"""Rewrites a lifted PPU unit (the build-local copy) to use ppu_lift_lean.h."""
import re
B=r'\(uint8_t\*\)&ctx->vr\[(\d+)\]'
def label(n):
    return f'void {n}(PPU_CTX_ARG) __asm__("?{n}@@YAXPEAUppu_context@@@Z");\n'
def lean(s):
    def r(a,b,n=1):
        nonlocal s
        assert s.count(a)==n,(a,s.count(a),n);s=s.replace(a,b)
    r('#include "ppu_recomp.h"\n','#define PPU_LIFT_LEAN 1\n#include "ppu_recomp_lean.h"\n')
    s=re.sub(r'(?<![\w>*])vm_base(?!;)','vm_arena',s)
    r('extern int s_coh_armed;','extern volatile int s_coh_armed;')
    r('extern unsigned char s_coh_bitmap[];','extern volatile unsigned char s_coh_bitmap[];')
    r('return vm_arena[a];','return *(const volatile uint8_t*)(vm_arena + a);')
    for n in (16,32,64):
        k=n//8
        r(f'uint{n}_t v; memcpy(&v, vm_arena + a, {k});',f'uint{n}_t v = *(const volatile ppu_u{n}u*)(vm_arena + a);')
        r(f'memcpy(vm_arena + a, &b, {k});',f'*(ppu_u{n}u*)(vm_arena + a) = b;')
    s,n1=re.subn(r'\{ uint8_t\* a = '+B+r'; uint8_t\* b = '+B+r'; uint8_t\* c = '+B+r'; uint8_t\* d = '+B+
        r'; uint8_t tmp\[16\]; for \(int i = 0; i < 16; i\+\+\) \{ uint8_t sel = c\[i\] & 0x1F; tmp\[i\] = \(sel < 16\) \? a\[sel\] : b\[sel - 16\]; \} memcpy\(d, tmp, 16\); \}',
        r'ppu_vperm_x(&ctx->vr[\4], &ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);',s)
    s,n2=re.subn(r'for \(int i = 0; i < 16; i\+\+\) d\[i\] = \(sh \+ \(uint32_t\)i < 16\) \? m\[sh \+ i\] : 0;','ppu_lvlx_x(d, m, sh);',s)
    s,n3=re.subn(r'for \(int i = 0; i < 16; i\+\+\) d\[i\] = \(\(uint32_t\)i >= 16u - sh\) \? m\[i - \(int\)\(16u - sh\)\] : 0;','ppu_lvrx_x(d, m, sh);',s)
    r('fma(a, c, neg_b ? -b : b)','ppu_fma_x(a, c, neg_b ? -b : b)')
    s,n4=re.subn(r'&& ppu_(stwcx32|stdcx64)\(',r'&& ppu_\1_x(',s)
    assert n4==len(re.findall(r'(?m)^ {4,}.*ppu_(?:stwcx32|stdcx64)(?:_x)?\(ea',s)),n4
    # __restrict is part of an MSVC mangled name: keep the names the other files use.
    own=sorted(set(re.findall(r'^void (\w+)\(ppu_context\* ctx\) \{',s,re.M)))
    protos=''.join(label(n) for n in own if not n.startswith('func_'))
    s=s.replace('#include "ppu_recomp_lean.h"\n','#include "ppu_recomp_lean.h"\n'+protos,1)
    s=s.replace('(ppu_context* ctx)','(PPU_CTX_ARG)')
    s=s.replace('void(*_tf)(void*) = g_trampoline_fn;','ppu_tramp_t _tf = (ppu_tramp_t)g_trampoline_fn;')
    print(f'lean: vperm {n1} lvlx {n2} lvrx {n3}')
    return s
def lean_header(h):
    a='} ppu_context;'
    assert h.count(a)==1
    h=re.sub(r'^void (func_\w+)\(ppu_context\* ctx\);\n',lambda m:label(m.group(1)),h,flags=re.M)
    h=h.replace('(ppu_context* ctx)','(PPU_CTX_ARG)')
    return h.replace(a,a+'\n#include "ppu_lift_lean.h"')
