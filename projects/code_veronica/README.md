# Resident Evil Code: Veronica X HD — PS3 static recompilation (hobby port)

> The player-facing documentation (features, setup, credits, license) is the
> [repository README](../../README.md) — also in [Português](../../README.pt-BR.md)
> and [Español](../../README.es.md). This page keeps developer notes.

A native Windows port of **Resident Evil Code: Veronica X HD** for the PS3 PSN
releases (EU `NPEB00553`, US `NPUB30467`, JP `NPJB00135`, all 01.00), built with
[ps3recomp](https://github.com/sp00nznet/ps3recomp). Current release: **v2.4.26**.

> **This repository contains no game data and no code from the game.**
> You must own the game and supply your own decrypted copy. Everything lifted
> from the game's executable (`src/recomp/`, `src/recomp_us/`, `src/recomp_jp/`,
> `projects/code_veronica/spu/`) is generated locally on your machine and is never committed.

## Status

| Area | State |
|---|---|
| Boot, menus, FMV | Working on EU, US and JP (FMV through FFmpeg, ATRAC3/ATRAC3plus decoded in the port) |
| Gameplay | Played start to finish; used by speedrunners for practice |
| Renderer | Direct3D 12; 480p–4K, FXAA/SMAA, FSR 1 RCAS, optional FSR 3.1 frame generation |
| Frame rate | 30 FPS (original) or 60 FPS (game logic stays at 30 Hz, guest-side smooth animation) |

Graphical glitches can still appear. Report region, PC specs and `run-log.txt`.

## 30/60 FPS, VSync and frame generation

Fresh settings default to native 30 FPS. In 60 FPS mode the game logic stays at
30 Hz and the extra frames come from the native smooth-animation path
(`CV_SMOOTH_ANIMATION`).

With **VSync** on, the frame clock ticks the guest vblank off the monitor's real
refresh (`rsx_d3d12_vblank_lock` in `libs/video/rsx_d3d12_backend.c`, used by
`frame_clock` in `main.cpp`): one guest vblank per refresh at 60 Hz, one every two
at 120 Hz, and likewise at 180/240 Hz. Present uses SyncInterval 0 on the
flip-discard chain, so it never blocks the thread that drains the FIFO. On other
refresh rates, or with VSync off, the guest keeps its own 60 Hz timer.
`CV_VBLANK_LOCK=0` disables the lock, and `VSYNC_INTERVAL=n` forces a blocking `Present(n)`.

FSR Frame Generation 3.1.6 is opt-in for 60 FPS and never runs together with VSync.
Its official AMD runtime and license are copied beside the executables.

More detail: [FPS60-EXPERIMENTAL.md](FPS60-EXPERIMENTAL.md),
[FSR-FRAME-GENERATION.md](FSR-FRAME-GENERATION.md),
[MOTION-CAPTURE.md](MOTION-CAPTURE.md).

## Requirements

- Windows 10/11 x64, a Direct3D 12 GPU
- Visual Studio 2022+ (or Build Tools) with the C++ workload, **LLVM/clang-cl**, CMake ≥ 3.20, Ninja
- Python 3.12
- Your own copy of the game, decrypted (`USRDIR/EBOOT.elf` plus the game folder)
- The game's `.rap` license for EU/US and for the paid JP PSN edition (the free-licence JP edition needs none)
- FFmpeg 7.1 shared DLLs (`avcodec-61`, `avutil-59`, `swscale-8`, `swresample-5`),
  already in `third_party/ffmpeg/bin/`

**No PS3 firmware (`dev_flash`) is needed.** Sound effects are decoded by the
runtime's own ATRAC3 plug-in (the launcher sets `PS3_ATRAC_STANDIN=1`). A
`dev_flash` path in the ini or in `PS3_DEV_FLASH` is still honoured but optional.

## Building

1. **Put the game** in `JOGO/NPEB00553/` (ignored by git), so that
   `JOGO/NPEB00553/USRDIR/EBOOT.elf` exists.
2. **Lift the PPU code** into `src/recomp/` (EU), `src/recomp_us/` (US) and
   `src/recomp_jp/` (JP) with `tools/ppu_loader.py` and `tools/ppu_lifter.py`, as
   described in [docs/GETTING_STARTED.md](../../docs/GETTING_STARTED.md). For example, for JP:

   ```
   python tools/ppu_loader.py <NPJB00135>/USRDIR/EBOOT.elf -o out_jp/
   python tools/ppu_lifter.py <NPJB00135>/USRDIR/EBOOT.elf --functions out_jp/EBOOT.functions.json --hle-stubs out_jp/EBOOT.imports.json --patches projects/code_veronica/patches.json -o src/recomp_jp
   ```

3. **Generate the SPU folder** from the EU EBOOT (the SPU images are shared by all regions):

   ```
   python tools/cv_make_spu.py <NPEB00553>/USRDIR/EBOOT.elf
   ```

4. **Build optimized**: run `build-release.cmd`. Set `CV_BUILD_US=1` and/or
   `CV_BUILD_JP=1` to build those regions in the same run. The output is
   `build-release/bin/CodeVeronicaPort{,_US,_JP}.exe` with the DLLs copied beside them.
   Each executable carries both AVX2 and SSE4.1 code and picks one at startup
   (`CV_CPU_UNIFIED`, on by default), so no separate `_SSE4` build is needed.

   Use the Release build. With the Debug build the lifted game code runs
   unoptimized and the game is far too slow.

The guest addresses the port uses for each version are in `cv_version.h` and
`cv_scene_region.h`. JP has two editions with identical code: the free-licence one (no `.rap`) and the
paid PSN one (needs its `.rap`). Their decrypted EBOOTs differ by 9 bytes of data;
the launcher accepts both.

## Running

Start the launcher (`CodeVeronicaPort.exe`, or `Code Veronica.exe` in a
distribution build), add the game folder (and the `.rap` for EU/US) on the
**Games** page and press **PLAY**. `executar-code-veronica-jogar.cmd` opens the
same launcher from the source tree. The log is written to `run-log.txt`.

Keyboard defaults (without a pad): arrows = D-pad, X = Cross, Z = Circle,
A = Square, S = Triangle, I = Start, R = Select. Port shortcuts: Insert/F5 menu,
F2 title, F6 items, F7 archives, F8 SRT, F9 mod textures, F10 screenshot
(F2 and F6–F10 can be rebound on the launcher's Shortcuts page).

## Releasing

1. Bump `k_launcher_version` in `launcher.cpp` and the banner in
   `distribution/windows_entry.cpp`, and write `distribution/NOTAS-RELEASE-<version>.md` (bilingual).
2. `build-release.cmd` with `CV_BUILD_US=1` and `CV_BUILD_JP=1`.
3. `python distribution/build.py` (EU, US and JP distribution executables).
4. `python tools/empacotar_release.py --distribution --output-dir build-distribution/pacote`.
5. Publish a stable GitHub Release with the port ZIP, its `.sha256` and the
   unchanged `Veronica-PKG-Extractor-v1.0.1.zip`.

Details: [PUBLICAR-ATUALIZACAO.md](PUBLICAR-ATUALIZACAO.md).

## Useful environment variables

| Variable | Effect |
|---|---|
| `PS3_VERBOSE=1` | Per-frame/per-call logging (slows the game down) |
| `CV_STATS=1` | Per-session frame-time log in `logs-fluidez/` (refresh rate, VSync, vblank lock) |
| `CV_VBLANK_LOCK=0` | Keeps the guest vblank on its own 60 Hz timer even with VSync on |
| `CV_VIDEO_PACE_TRACE=1` | Logs movie frame delivery vs. wall clock once a second |
| `CV_AV_TRACE=1` | Traces every decoded picture/PCM frame |

Further notes: [SAVES-E-VERSAO-AMERICANA.md](SAVES-E-VERSAO-AMERICANA.md) (US
version and save folder), [SRT-NATIVO.md](SRT-NATIVO.md) (native SRT overlay).

## Credits

- [ps3recomp](https://github.com/sp00nznet/ps3recomp) by sp00nznet and contributors (MIT)
- [FFmpeg](https://ffmpeg.org) (LGPL 2.1) for MPEG-2 and ATRAC3plus decoding
- SRT memory addresses and game-state rules studied in
  [re-cvx-srt-provider, by Kapdap (MIT)](https://github.com/kapdap/re-cvx-srt-provider)
- CJ bonus appearance: [Carl Johnson (CJ)](https://sketchfab.com/tsaphnattsaphnatmbuyispidermb) by **Tsaphnat Tsaphnat Mbuyi (Spider-Mbuyi)**, licensed under [CC Attribution](https://creativecommons.org/licenses/by/4.0/)
- Resident Evil Code: Veronica © Capcom. This project is not affiliated with Capcom or Sony.

---

## Resumo em português

Port nativo para PC do **Resident Evil Code: Veronica X HD** de PS3 (versões PSN
EU, US e JP), feito com o ps3recomp. Versão atual: **v2.4.26**. **Não tem nenhum
arquivo do jogo aqui.** Você precisa ter o jogo e gerar o código recompilado na
sua própria máquina.

**Não precisa do firmware do PS3 (`dev_flash`).** O port decodifica os efeitos
sonoros sozinho. Só a licença `.rap` é necessária: na EU/US e na edição
japonesa paga da PSN (a japonesa de licença grátis não precisa).

Para compilar: coloque o jogo em `JOGO/NPEB00553/`, gere o código PPU e a pasta
SPU (veja "Building" acima e o `docs/GETTING_STARTED.md`) e rode o
`build-release.cmd`, com `CV_BUILD_US=1` e `CV_BUILD_JP=1` para as outras regiões.
Cada executável já roda em processadores com e sem AVX2. Para jogar, abra o
launcher, adicione a pasta do jogo e clique em **JOGAR**. Para lançar uma versão,
siga a seção "Releasing" e o [PUBLICAR-ATUALIZACAO.md](PUBLICAR-ATUALIZACAO.md).
