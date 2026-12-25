"""Renames the lifted functions of a recorded clang profile (pgo/jogo.profdata, Japanese version) to
another region's addresses, so the European and American builds use the same recording.

The three lifts hold the same functions in the same order at different addresses: both sequences are
aligned by function body with every number and address taken out. A wrong pair is harmless: clang drops
a record whose control-flow hash does not match. Only counts per function, nothing of the game.

Usage: pgo_regiao.py --profile jogo.profdata --from src/recomp_jp --to src/recomp --out pgo/jogo-eu.profdata"""
import argparse, difflib, hashlib, re, subprocess, tempfile
from pathlib import Path
START = re.compile(rb'(?m)^void func_([0-9A-F]{8})\(ppu_context\* ctx\) \{')
NOISE = re.compile(rb'/\*.*?\*/|//[^\n]*|\w*_?[0-9A-F]{8}\b|0x[0-9A-Fa-f]+|\b\d+\b')

def functions(folder):
    out = []
    for f in sorted(Path(folder).glob('ppu_recomp_0*.cpp')):
        b = f.read_bytes(); m = list(START.finditer(b))
        for i, x in enumerate(m):
            body = b[x.end():m[i + 1].start() if i + 1 < len(m) else len(b)]
            out.append((int(x[1], 16), hashlib.md5(NOISE.sub(b'#', body)).digest()[:8]))
    return sorted(set(out))

def main():
    a = argparse.ArgumentParser()
    for k in ('profile', 'from', 'to', 'out'): a.add_argument('--' + k, required=True)
    a.add_argument('--llvm', default='C:/Program Files/LLVM/bin/llvm-profdata.exe')
    o = vars(a.parse_args())
    s, d = functions(o['from']), functions(o['to'])
    pair = {}
    sm = difflib.SequenceMatcher(None, [h for _, h in s], [h for _, h in d], autojunk=False)
    for tag, i, i2, j, j2 in sm.get_opcodes():
        if tag == 'equal' or (tag == 'replace' and i2 - i == j2 - j):
            for k in range(i2 - i): pair['%08X' % s[i + k][0]] = '%08X' % d[j + k][0]
    print(f'{len(s)} functions, {len(d)} in the other region, {len(pair)} paired')
    with tempfile.TemporaryDirectory() as t:
        txt = Path(t) / 'p.txt'
        subprocess.run([o['llvm'], 'merge', '-text', o['profile'], '-o', txt], check=True)
        out, seen, keep, gone = [], set(), True, 0
        for rec in re.split(r'\n\n', txt.read_text(encoding='utf-8')):
            head, _, rest = rec.partition('\n# Func Hash:')
            lines = head.split('\n'); name = lines[-1]
            m = re.findall(r'(?:(?<!spu_)func|cv_original)_([0-9A-F]{8})', name)
            if m:   # the SPU images (spu_..._spu_func_) are the same in every region
                if any(x not in pair for x in m): gone += 1; continue
                name = re.sub(r'((?<!spu_)func|cv_original)_([0-9A-F]{8})', lambda x: x[1] + '_' + pair[x[2]], name)
            out.append('\n'.join(lines[:-1] + [name]) + ('\n# Func Hash:' + rest if rest else ''))
        txt.write_text('\n\n'.join(out) + '\n', encoding='utf-8')
        subprocess.run([o['llvm'], 'merge', txt, '-o', o['out']], check=True)
    print(f'{gone} records without a pair dropped; written {o["out"]}')
main()
