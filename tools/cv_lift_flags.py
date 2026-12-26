"""Keeps the flags of the lifted PPU code that nobody can read out of the context.

CR0/1/5/6/7 and XER.CA are volatile in the PowerPC ABI, yet every compare and
every carry was written back to ctx at each call and return. Here a function
gets locals for them, and only when a walk over all its paths proves that every
read follows a write in that function with no call in between, and that it hands
control to nobody who reads them on entry (pieces of split functions do).
Anything not recognised keeps using ctx."""
import re
FN=re.compile(r'(?m)^void (\w+)\((?:PPU_CTX_ARG|ppu_context\* ctx)\) \{[^\n]*\n')
CR=re.compile(r'ctx->cr\b')
WF=re.compile(r'ctx->cr ?= ?\(ctx->cr & ~\(0xFu ?<< ?(\d+)\)\) ?\|')
WT=re.compile(r'ctx->cr = \(ctx->cr & 0x0FFFFFFFu\) \|')
WB=re.compile(r'ctx->cr = \(ctx->cr & ~\(1u << \(31 - (\d+)\)\)\) \|')
RB=re.compile(r'\(ctx->cr >> \(31 - (\d+)\)\) & 1')
RF=re.compile(r'\(ctx->cr >> (\d+)\) & (\d+)')
XW='ctx->xer = (ctx->xer & ~(1u << 29)) |';XR='(ctx->xer >> 29) & 1';XS='(ctx->xer >> 31) & 1'
XSR=re.compile(r'ppc_sra[wd]\(&ctx->xer,')
VOL=0xFF000FFF;CA=1<<32   # one bit per flag, as in cr
CALL=re.compile(r'[(,] ?(?:\(void\*\)\()?ctx\)|[(,] ?ctx,')
GO=re.compile(r'\bgoto (\w+);');LAB=re.compile(r'^\s*(\w+):');REF=re.compile(r'\bfunc_[0-9A-F]+\b')
def bodies(s):
    for m in FN.finditer(s):
        yield m[1],m.end(),s.index('\n}',m.end()-1)+1
def read_lines(body):
    """per line: label, flags read, written, reads come after the writes?, call, gotos, falls through"""
    L=[];okc=okx=True
    for l in body.split('\n'):
        t=l;r=w=0
        if CR.search(l):
            def W(b):
                nonlocal w
                w|=b;return ''
            def R(b):
                nonlocal r
                r|=b;return ''
            t=WF.sub(lambda m:W(15<<int(m[1])),t);t=WT.sub(lambda m:W(15<<28),t);n=bin(w).count('1')
            t=WB.sub(lambda m:W(1<<31-int(m[1])),t);t=RB.sub(lambda m:R(1<<31-int(m[1])),t);t=RF.sub(lambda m:R(int(m[2])<<int(m[1])),t)
            if CR.search(t) or n>4 or (n and r):okc=False
            if (r|w)&~VOL:okc=False
        if 'ctx->xer' in l:
            x=0
            if XW in t:x=CA;t=t.replace(XW,'')
            if XSR.search(t):x=CA;t=XSR.sub('',t)
            if XR in t:r|=CA;t=t.replace(XR,'')
            w|=x
            if 'ctx->xer' in t.replace(XS,''):okx=False
        m=LAB.match(l);st=l.strip()
        if 'switch' in l or '&&loc_' in l:okc=okx=False
        L.append((m[1] if m else None,r,w,bool(CALL.search(l)),GO.findall(l),not st.startswith(('goto ','return;'))))
    return L,okc,okx
def exposed(L,calls):
    """flags read on some path without a write since entry; calls: or since the last call"""
    lab={x[0]:i for i,x in enumerate(L) if x[0]};IN=[None]*len(L);todo=[(0,0)];bad=0
    while todo:
        i,s=todo.pop()
        while i<len(L):
            o=IN[i]
            if o is not None:
                n=o&s
                if n==o:break
                s=n
            IN[i]=s;x=L[i];bad|=x[1]&~s
            if x[3] and calls:s=0
            s|=x[2]
            for g in x[4]:
                if g in lab:todo.append((lab[g],s))
                else:bad|=CA|VOL
            if not x[5]:break
            i+=1
    return bad
def entry_readers(texts):
    """functions of the whole game that read a volatile flag their caller left"""
    C=set();X=set()
    for s in texts:
        for n,a,b in bodies(s):
            t=s[a:b]
            if not CR.search(t) and 'ctx->xer' not in t:continue
            e=exposed(read_lines(t)[0],False)
            for k in {n,n.replace('cv_original_','func_')}:   # a hooked function is still called by its first name
                if e&~CA:C.add(k)
                if e&CA:X.add(k)
    return C,X
# a jump through a register that is not a call can land in the middle of a split function
# (read_lines refuses the switches; this is the plain form)
JUMP=re.compile(r'(?m)^\s+ps3_indirect_call\(ctx\); DRAIN_TRAMPOLINE\(ctx\);\s*return;|^\s+ps3_indirect_call\(ctx\);\s*return;|^\s+ps3_indirect_call\(ctx\); DRAIN_TRAMPOLINE\(ctx\);\s*\n\s*return;')
WHOLE=re.compile(r'ctx->cr ?= ?\(ctx->cr & ~\(0xFu ?<< ?(\d+)\)\) ?\| ?\((\w+) ?<< ?\1\);')
def rewrite(s,C,X):
    out=[];at=0;st=dict(functions=0,cr=0,ca=0,kept_cr=0,kept_ca=0)
    for n,a,b in bodies(s):
        t=s[a:b];hc=bool(CR.search(t));hx='ctx->xer' in t
        if not hc and not hx:continue
        st['functions']+=1;L,okc,okx=read_lines(t);e=exposed(L,True);refs=set(REF.findall(t));jump=bool(JUMP.search(t));d=''
        if hc and okc and not e&~CA and not refs&C and not jump:
            u=WHOLE.sub(r'_cr\1 = \2;',t);u=RF.sub(lambda m:m[0].replace(f'ctx->cr >> {m[1]}',f'_cr{m[1]}'),u)
            if CR.search(u):t=CR.sub('_cr',t);d+='    uint32_t _cr = 0; (void)_cr;\n'
            else:t=u;d+='    uint32_t _cr0 = 0, _cr4 = 0, _cr8 = 0, _cr24 = 0, _cr28 = 0; (void)_cr0; (void)_cr4; (void)_cr8; (void)_cr24; (void)_cr28;\n'
            st['cr']+=1
        else:st['kept_cr']+=hc
        if hx and okx and not e&CA and not refs&X and not (jump and X):
            t=t.replace(XW,'_xc =').replace('(&ctx->xer,','(&_xc,').replace('(ctx->xer >> 29)','(_xc >> 29)');d+='    uint32_t _xc = 0; (void)_xc;\n';st['ca']+=1
        else:st['kept_ca']+=hx
        out+=[s[at:a],d,t];at=b
    out.append(s[at:]);return ''.join(out),st
