#!/usr/bin/env python3
"""Reads hotspots-<pid>.txt (CV_HOTSPOT=1) and prints, per thread, how busy it was
and the hottest functions, using the PDB next to the executable.

Usage: python analisar_hotspots.py <hotspots-NUMERO.txt> <CodeVeronicaPort_JP.exe> [saida.txt]
"""
import collections
import glob
import os
import re
import subprocess
import sys


def find_symbolizer():
    roots = [r"C:\Program Files\Microsoft Visual Studio", r"C:\Program Files (x86)\Microsoft Visual Studio",
             r"C:\Program Files\LLVM"]
    for root in roots:
        for hit in glob.glob(os.path.join(root, "**", "llvm-symbolizer.exe"), recursive=True):
            return hit
    return None


def symbolize(exe, rvas):
    tool = find_symbolizer()
    if not tool or not rvas:
        return {}
    args = [tool, "--obj=" + exe, "--relative-address", "--no-inlines"]
    # addresses go through stdin: thousands of them do not fit in a command line
    out = subprocess.run(args, input="\n".join("0x%x" % r for r in rvas) + "\n",
                         capture_output=True, text=True, errors="replace").stdout
    blocks = [b for b in out.split("\n\n") if b.strip()]
    result = {}
    for rva, block in zip(rvas, blocks):
        lines = block.strip().splitlines()
        result[rva] = lines[0].strip() if lines else "?"
    return result


def category(name):
    n = name.lower()
    if re.match(r"func_[0-9a-f]{6,8}", n):
        return "PPU traduzido (jogo)"
    if n.startswith("spu") or "spu_" in n or "spurs" in n:
        return "SPU (interpretador/lifts)"
    if "rsx" in n or "d3d12" in n or "dxgi" in n:
        return "video (RSX/D3D12)"
    if "vdec" in n or "avcodec" in n or "ffmpeg" in n:
        return "video do jogo (decodificador)"
    return "outros"


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    log, exe = sys.argv[1], sys.argv[2]
    out_path = sys.argv[3] if len(sys.argv) > 3 else None
    threads = {}
    hot = collections.defaultdict(list)
    waits = collections.defaultdict(list)
    modules = collections.defaultdict(list)
    header = ""
    for line in open(log, encoding="utf-8", errors="replace"):
        line = line.rstrip("\n")
        if line.startswith("# CV_HOTSPOT"):
            header = line
        elif line.startswith("T "):
            m = re.match(r"T (\d+) (.*?) samples=(\d+) busy=([\d.]+) waiting=([\d.]+)", line)
            if m:
                threads[int(m.group(1))] = (m.group(2), int(m.group(3)), float(m.group(4)), float(m.group(5)))
        elif line.startswith("M "):
            parts = line.split(" ")
            modules[int(parts[1])].append((" ".join(parts[2:-1]), int(parts[-1])))
        elif line.startswith("W "):
            parts = line.split(" ")
            waits[int(parts[1])].append(([int(x, 16) for x in parts[2:5]], int(parts[5])))
        elif line.startswith("H "):
            parts = line.split(" ")
            tid, count, rva = int(parts[1]), int(parts[-1]), int(parts[-2], 16)
            module = " ".join(parts[2:-2])
            hot[tid].append((module, rva, count))

    exe_name = os.path.basename(exe).lower()
    wanted = sorted({rva for lst in hot.values() for mod, rva, _ in lst if mod.lower() == exe_name} |
                    {r - 1 for lst in waits.values() for chain, _ in lst for r in chain if r})
    names = symbolize(exe, wanted)

    lines = [header, ""]
    lines.append("THREADS (ocupada = fazendo trabalho; esperando = parada em espera do Windows)")
    lines.append("%-8s %-28s %9s %8s %9s" % ("tid", "nome", "amostras", "ocupada", "esperando"))
    for tid, (name, samples, busy, wait) in sorted(threads.items(), key=lambda kv: -kv[1][1] * kv[1][2]):
        lines.append("%-8d %-28s %9d %7.1f%% %8.1f%%" % (tid, name[:28], samples, busy, wait))
    lines.append("")

    for tid, (name, samples, busy, wait) in sorted(threads.items(), key=lambda kv: -kv[1][1] * kv[1][2]):
        if busy < 5.0:
            continue
        lines.append("=== thread %d  %s  (ocupada %.1f%% de %d amostras) ===" % (tid, name, busy, samples))
        for mod, count in sorted(modules[tid], key=lambda x: -x[1])[:4]:
            lines.append("   modulo %-34s %5.1f%% das amostras" % (mod, 100.0 * count / samples))
        by_func = collections.Counter()
        by_cat = collections.Counter()
        for mod, rva, count in hot[tid]:
            if mod.lower() == exe_name:
                fn = names.get(rva, "?")
            else:
                fn = "[%s]" % mod
            by_func[fn] += count
            by_cat[category(fn) if mod.lower() == exe_name else "driver/sistema: " + mod] += count
        lines.append("   por tipo de codigo:")
        for cat, count in by_cat.most_common(6):
            lines.append("      %5.1f%%  %s" % (100.0 * count / samples, cat))
        lines.append("   funcoes mais quentes:")
        for fn, count in by_func.most_common(12):
            lines.append("      %5.1f%%  %s" % (100.0 * count / samples, fn[:110]))
        lines.append("")

    lines.append("QUEM CHAMA A ESPERA (threads que passam mais de 15% esperando; chamador mais proximo primeiro)")
    for tid, (name, samples, busy, wait) in sorted(threads.items(), key=lambda kv: -kv[1][1] * kv[1][3]):
        if wait < 15.0 or not waits.get(tid) or samples < 1000:
            continue
        lines.append("--- thread %d  %s  (esperando %.1f%%)" % (tid, name, wait))
        merged = collections.Counter()
        for chain, count in waits[tid]:
            labels = [names.get(r - 1, "?").split("(")[0] for r in chain if r]
            merged[" <- ".join(labels)] += count
        for label, count in merged.most_common(8):
            lines.append("   %5.1f%%  %s" % (100.0 * count / samples, label[:150]))
    lines.append("")

    text = "\n".join(lines)
    print(text)
    if out_path:
        open(out_path, "w", encoding="utf-8").write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
