#!/usr/bin/env python3
"""Editor de legendas PT-BR do Code Veronica (janela).

Procura qualquer frase ou palavra da tradução (ou do inglês original), mostra
o texto em inglês ao lado e salva a correção. Por baixo usa as mesmas funções
de tools/traducao_ptbr.py: a correção vai para localization/correcoes-ptbr.tsv
e os arquivos de tradução (.cvp e sysmes.msb) são gerados de novo para as
versões europeia e americana. Os arquivos originais do jogo só são lidos.

Abrir: tools/abrir-editor-legendas.cmd (ou pythonw tools/editor_legendas.py).
"""
import json, os, queue, re, sys, threading, unicodedata
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import traducao_ptbr as t  # noqa: E402

CONFIG = os.path.join(os.path.expanduser("~"), ".cv_editor_legendas.json")
CORRECTIONS = os.path.join(t.LOCALIZATION, "correcoes-ptbr.tsv")
EU, US = "NPEB00553", "NPUB30467"
CODE = re.compile(r"\{[0-9a-f:]+\}")


# ---------------------------------------------------------------- data
def fold(s):
    """Lower case, no accents: 'Não' and 'nao' find the same thing."""
    s = unicodedata.normalize("NFD", s.lower())
    return "".join(c for c in s if unicodedata.category(c) != "Mn")


def place(key):
    """rdx_lnk/rm_0000.arc#11 -> 'Sala 0000'; adv/opt.arc#0 -> 'Menu opt'."""
    m = re.match(r"rdx_lnk/rm_(\w+)\.arc#", key)
    if m: return "Sala " + m.group(1)
    if key.startswith("sysmes"): return "Sistema " + key.split("#")[1]
    m = re.match(r"adv/(\w+)\.arc#", key)
    return ("Menu " + m.group(1)) if m else key


def load_rows(game):
    """Every translated message: key, index, English, PT (exact), US differs?"""
    eu = list(t.units(game, EU)); us = list(t.units(game, US))
    rows = []
    for (key, en, pt), (_, en_us, pt_us) in zip(eu, us):
        for i in range(max(len(en), len(pt))):
            e = t.decode(t.words(en[i])) if i < len(en) else ""
            p = t.decode(t.words(pt[i])) if i < len(pt) else ""
            if e == p: continue
            pu = t.decode(t.words(pt_us[i])) if i < len(pt_us) else ""
            rows.append(dict(key=key, index=i, en=e, pt=p, us_differs=(pu != p), warn=warnings(e, p),
                             search=fold(t.readable(p) + " \n " + t.readable(e))))
    return rows


def warnings(en, pt):
    """Hints that the translation may have lost something compared with the English."""
    e, p = clean(en), clean(pt)
    if not e: return "só voz no inglês"
    w = []
    if len(e) > 25 and len(p) < 0.55 * len(e): w.append("bem mais curta")
    if len(p) > 25 and len(p) > 2.2 * len(e): w.append("bem mais longa")
    if en.count("{ffff}") != pt.count("{ffff}"): w.append("páginas diferentes")
    if len(re.findall(r"\{ff0[34]", en)) != len(re.findall(r"\{ff0[34]", pt)): w.append("item/cor diferente")
    if re.search(r"[0-9]", e) and set(re.findall(r"[0-9]+", e)) != set(re.findall(r"[0-9]+", p)):
        w.append("números diferentes")
    return ", ".join(w)


def clean(text):
    """Readable text without control codes, for comparing and listing."""
    return re.sub(r" +", " ", CODE.sub(" ", t.readable(text))).strip()


def game_ok(game):
    try:
        t.original_path(game, EU, "system/sysmes.msb"); t.original_path(game, US, "system/sysmes.msb")
        return True
    except Exception:
        return False


def guess_game():
    try:
        with open(CONFIG, encoding="utf-8") as f:
            g = json.load(f).get("jogo", "")
        if g and game_ok(g): return g
    except Exception:
        pass
    for g in (r"D:\Jogos\rpcs3-v0.0.33-17018-0a57c459_win64\dev_hdd0\game",):
        if game_ok(g): return g
    return ""


def save_config(game):
    try:
        with open(CONFIG, "w", encoding="utf-8") as f: json.dump({"jogo": game}, f)
    except Exception:
        pass


# Where the game reads the translation: assets/<title> beside bin/ of each copy
# of the port (the dev build and the user's release install).
PROJECT = os.path.normpath(os.path.join(HERE, ".."))
GAME_ASSETS = [os.path.join(PROJECT, "build-release", "assets"),
               r"F:\Code.Veronica.Recomp.Release.v1.0\assets"]


def send_to_game():
    """Copy the translation files that changed into every installed copy. Returns the folders updated."""
    import shutil
    done = []
    for dest in GAME_ASSETS:
        if not os.path.isdir(dest): continue
        for title in (EU, US):
            src_root = os.path.join(t.LOCALIZATION, title)
            for dp, _, fs in os.walk(src_root):
                for f in fs:
                    if not (f.endswith(".cvp") or f == "sysmes.msb"): continue
                    src = os.path.join(dp, f)
                    dst = os.path.join(dest, title, os.path.relpath(src, src_root))
                    if os.path.isfile(dst) and t.read(dst) == t.read(src): continue
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copyfile(src, dst)
        done.append(dest)
    return done


def snapshot():
    out = {}
    for title in (EU, US):
        for dp, _, fs in os.walk(os.path.join(t.LOCALIZATION, title)):
            for f in fs:
                if f.endswith(".cvp") or f == "sysmes.msb":
                    out[os.path.join(dp, f)] = t.read(os.path.join(dp, f))
    return out


def restore(snap):
    for path, data in snap.items():
        if t.read(path) != data:
            with open(path, "wb") as f: f.write(data)


def to_box(exact): return exact.replace("|", "\n")
def from_box(text): return text.rstrip("\n").replace("\r", "").replace("\n", "|")


# ---------------------------------------------------------------- window
class App:
    def __init__(self, root):
        self.root = root; self.rows = []; self.shown = []; self.cur = None; self.busy = False; self.sent = []
        self.done = queue.Queue()   # work threads hand results back here; only this thread touches Tk
        self.poll()
        root.title("Editor de legendas PT-BR — Code Veronica")
        root.geometry("1400x860"); root.minsize(1000, 600)
        style = ttk.Style()
        try: style.theme_use("vista")
        except Exception: pass
        big = ("Segoe UI", 11)

        top = ttk.Frame(root, padding=(10, 10, 10, 4)); top.pack(fill="x")
        ttk.Label(top, text="Procurar:", font=("Segoe UI", 11, "bold")).pack(side="left")
        self.q = tk.StringVar(); self.q.trace_add("write", lambda *a: self.filter())
        e = ttk.Entry(top, textvariable=self.q, font=("Segoe UI", 12), width=50); e.pack(side="left", padx=8)
        e.focus_set()
        self.in_en = tk.BooleanVar(value=True)
        ttk.Checkbutton(top, text="procurar também no inglês", variable=self.in_en,
                        command=self.filter).pack(side="left", padx=6)
        self.count = ttk.Label(top, text="", font=big); self.count.pack(side="left", padx=10)
        ttk.Button(top, text="Pasta do jogo...", command=self.pick_game).pack(side="right")

        self.show = tk.StringVar(value="Todas")
        ttk.Label(top, text="Mostrar:", font=big).pack(side="left", padx=(16, 4))
        cb = ttk.Combobox(top, textvariable=self.show, state="readonly", width=26, font=big,
                          values=["Todas", "Só com aviso", "Só as que têm inglês", "Só voz no inglês"])
        cb.pack(side="left"); cb.bind("<<ComboboxSelected>>", lambda e: self.filter())

        body = ttk.PanedWindow(root, orient="vertical"); body.pack(fill="both", expand=True, padx=10, pady=6)
        up = ttk.Frame(body); body.add(up, weight=3)
        style.configure("Treeview", font=big, rowheight=26)
        style.configure("Treeview.Heading", font=("Segoe UI", 10, "bold"))
        self.list = ttk.Treeview(up, columns=("sala", "pt", "en", "aviso"), show="headings", selectmode="browse")
        for col, title, width, stretch in (("sala", "Sala", 95, False), ("pt", "Português", 520, True),
                                           ("en", "Inglês (original)", 420, True), ("aviso", "Aviso", 170, False)):
            self.list.heading(col, text=title, anchor="w"); self.list.column(col, width=width, stretch=stretch, anchor="w")
        self.list.tag_configure("warn", foreground="#b45309")
        self.list.tag_configure("voice", foreground="#555555")
        sb = ttk.Scrollbar(up, command=self.list.yview); self.list.config(yscrollcommand=sb.set)
        self.list.pack(side="left", fill="both", expand=True); sb.pack(side="right", fill="y")
        self.list.bind("<<TreeviewSelect>>", lambda e: self.select())

        down = ttk.Frame(body, padding=(0, 8, 0, 0)); body.add(down, weight=1)
        self.where = ttk.Label(down, text="", font=("Segoe UI", 11, "bold")); self.where.pack(anchor="w")
        boxes = ttk.Frame(down); boxes.pack(fill="both", expand=True, pady=(4, 0))
        boxes.columnconfigure(0, weight=1, uniform="b"); boxes.columnconfigure(1, weight=1, uniform="b")
        boxes.rowconfigure(1, weight=1)
        ttk.Label(boxes, text="Inglês (original):", font=big).grid(row=0, column=0, sticky="w")
        ttk.Label(boxes, text="Português (edite aqui; Enter = quebra de linha):", font=big).grid(
            row=0, column=1, sticky="w", padx=(10, 0))
        self.en = tk.Text(boxes, height=5, wrap="word", font=big, bg="#f3f3f3", relief="flat")
        self.en.grid(row=1, column=0, sticky="nsew")
        self.pt = tk.Text(boxes, height=5, wrap="word", font=("Segoe UI", 12), undo=True)
        self.pt.grid(row=1, column=1, sticky="nsew", padx=(10, 0))
        for box in (self.en, self.pt): box.tag_config("code", foreground="#999999")
        self.pt.bind("<KeyRelease>", lambda e: self.paint())
        foot = ttk.Frame(down); foot.pack(fill="x", pady=(6, 0))
        self.save_btn = ttk.Button(foot, text="Salvar correção", command=self.save); self.save_btn.pack(side="left")
        ttk.Button(foot, text="Desfazer o que digitei", command=self.select).pack(side="left", padx=8)
        ttk.Label(foot, foreground="#666666", font=("Segoe UI", 9),
                  text="Códigos cinzas { } = pausa, cor, item; {ffff} = troca de página. Não apague."
                  ).pack(side="left", padx=10)
        self.status = ttk.Label(root, text="", font=big, padding=(10, 2, 10, 8)); self.status.pack(fill="x")

        self.game = guess_game()
        if not self.game: root.after(200, self.pick_game)
        else: self.reload()

    # ---- loading
    def poll(self):
        while True:
            try: fn = self.done.get_nowait()
            except queue.Empty: break
            fn()
        self.root.after(100, self.poll)

    def set_status(self, s): self.status.config(text=s); self.root.update_idletasks()

    def pick_game(self):
        g = filedialog.askdirectory(title="Escolha a pasta dev_hdd0\\game (com NPEB00553 e NPUB30467)")
        if not g: return
        if not game_ok(g):
            messagebox.showerror("Pasta do jogo", "Essa pasta não tem as versões europeia (NPEB00553) e "
                                 "americana (NPUB30467). Escolha a pasta dev_hdd0\\game.")
            return
        self.game = g; save_config(g); self.reload()

    def reload(self, keep=None, done=None):
        self.busy = True; self.set_status("Carregando as legendas... (uns 20 segundos)")
        def work():
            try: rows = load_rows(self.game); err = None
            except Exception as ex: rows = []; err = ex
            self.done.put(lambda: self.loaded(rows, err, keep, done))
        threading.Thread(target=work, daemon=True).start()

    def loaded(self, rows, err, keep, done=None):
        self.busy = False
        if err:
            self.set_status("Não consegui ler o jogo: %s" % err); return
        self.rows = rows; self.filter()
        self.set_status(done or "%d frases traduzidas carregadas. Digite uma palavra para procurar." % len(rows))
        if keep:
            for n, r in enumerate(self.shown):
                if (r["key"], r["index"]) == keep:
                    self.pick(n); self.select(); break

    # ---- search and show
    def filter(self):
        words = fold(self.q.get()).split(); mode = self.show.get()
        out = []
        for r in self.rows:
            if mode == "Só com aviso" and (not r["warn"] or r["warn"] == "só voz no inglês"): continue
            if mode == "Só as que têm inglês" and r["warn"] == "só voz no inglês": continue
            if mode == "Só voz no inglês" and r["warn"] != "só voz no inglês": continue
            hay = r["search"] if self.in_en.get() else fold(t.readable(r["pt"]))
            if all(w in hay for w in words): out.append(r)
        self.shown = out
        self.list.delete(*self.list.get_children())
        for n, r in enumerate(out):
            tag = "voice" if r["warn"] == "só voz no inglês" else ("warn" if r["warn"] else "")
            self.list.insert("", "end", iid=str(n), tags=(tag,),
                             values=(place(r["key"]), clean(r["pt"]), clean(r["en"]) or "—", r["warn"]))
        self.count.config(text="%d encontradas" % len(out))

    def pick(self, n):
        self.list.selection_set(str(n)); self.list.see(str(n))

    def select(self):
        sel = self.list.selection()
        if not sel: return
        r = self.shown[int(sel[0])]; self.cur = r
        self.where.config(text="%s  —  mensagem %d   (%s)%s" % (place(r["key"]), r["index"], r["key"],
                          "   ⚠ " + r["warn"] if r["warn"] else ""))
        self.en.config(state="normal"); self.en.delete("1.0", "end")
        self.en.insert("1.0", to_box(r["en"]) if clean(r["en"]) else "(sem texto em inglês: no jogo em inglês esta fala é só voz)")
        self.paint(self.en); self.en.config(state="disabled")
        self.pt.config(state="normal"); self.pt.delete("1.0", "end"); self.pt.insert("1.0", to_box(r["pt"]))
        self.pt.edit_reset(); self.paint()
        if r["us_differs"]:
            self.pt.config(state="disabled"); self.save_btn.config(state="disabled")
            self.set_status("Esta frase é diferente na versão americana; corrija pelo arquivo correcoes-ptbr.tsv.")
        else:
            self.save_btn.config(state="normal")

    def paint(self, box=None):
        box = box or self.pt
        box.tag_remove("code", "1.0", "end")
        text = box.get("1.0", "end")
        for m in CODE.finditer(text):
            box.tag_add("code", "1.0+%dc" % m.start(), "1.0+%dc" % m.end())

    # ---- save
    def save(self):
        r = self.cur
        if not r or self.busy: return
        new = from_box(self.pt.get("1.0", "end"))
        if new == r["pt"]:
            self.set_status("Nada mudou nesta frase."); return
        if CODE.findall(new) != CODE.findall(r["pt"]):
            if not messagebox.askyesno("Códigos { }", "Os códigos cinzas entre { } mudaram (pausa, cor, "
                                       "item ou troca de página). Isso muda o tempo da legenda.\n\n"
                                       "Salvar mesmo assim?"):
                return
        try: t.encode(new)
        except ValueError as ex:
            bad = re.search(r"character '(.)'", str(ex))
            messagebox.showerror("Letra sem desenho", "A fonte do jogo não tem esta letra: %s\n\n"
                                 "Troque por outra (por exemplo, sem acento)." % (bad.group(1) if bad else ex))
            return
        if "\t" in new: new = new.replace("\t", " ")
        line = "%s\t%d\t%s\t%s\n" % (r["key"], r["index"], r["pt"], new)
        with open(CORRECTIONS, "rb") as f: before = f.read()
        with open(CORRECTIONS, "ab") as f:
            if before and not before.endswith(b"\n"): f.write(b"\n")
            f.write(line.encode("utf-8"))
        self.busy = True; self.save_btn.config(state="disabled")
        self.set_status("Salvando e gerando a tradução de novo (europeia e americana)...")
        keep = (r["key"], r["index"])

        def work():
            err = None
            class A: pass
            a = A(); a.jogo = self.game; a.correcoes = CORRECTIONS
            snap = snapshot()      # apply writes EU then US: undo everything if any line fails
            try: t.cmd_apply(a)
            except SystemExit as ex:
                if ex.code: err = "a correção não coube nas duas versões"
            except Exception as ex: err = str(ex)
            if err:   # undo the line and every regenerated file so all stays consistent
                with open(CORRECTIONS, "wb") as f: f.write(before)
                restore(snap)
            else:
                try: self.sent = send_to_game()
                except Exception as ex: err = "salvou no projeto, mas não copiou para o jogo: %s" % ex
            self.done.put(lambda: self.saved(err, keep))
        threading.Thread(target=work, daemon=True).start()

    def saved(self, err, keep):
        self.busy = False; self.save_btn.config(state="normal")
        if err:
            messagebox.showerror("Não salvou", "Não consegui aplicar: %s\nNada foi alterado." % err)
            self.set_status("Não salvou: %s" % err); return
        self.reload(keep, "Salvo e enviado para o jogo (%s). Abra o jogo de novo para ver." %
                    " e ".join(self.sent) if self.sent else
                    "Salvo no projeto, mas não achei a pasta assets do jogo para copiar.")


def main():
    try:
        from ctypes import windll; windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        pass
    root = tk.Tk()
    App(root); root.mainloop()


if __name__ == "__main__":
    main()
