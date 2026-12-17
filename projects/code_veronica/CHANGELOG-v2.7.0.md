# Changelog — `v2.7.0` (Stable Release)

This stable release consolidates everything tested across `v2.5.0-nightly` and `v2.6.0-nightly`, plus additional cutscene skip fixes, real-time SRT preview while paused, and an expanded pre-seeded shader cache (**7,982** pipelines).

---

## Cutscene Skip (Native — JP / US / EU)
- **New Live-Toggle Option — *Skip all cutscenes* / *Pular todas as cutscenes*:**
  - Press **`Select`** to skip unskippable 3D cutscenes and scripted room events across the entire game (separate from *Skip elevator/submarine animations*, toggleable live in the Launcher in all 13 languages).
  - Covers full playthrough events including native **`rm_402` crane/claw grab skip** (ignores `Select` while positioning and skips cleanly as soon as the claw starts descending), `rm_10D` submarine transfer (now arms immediately during subtitles), `rm_204 v0`, `rm_602 v0` (accelerated from ~3 s to instant), `rm_605 v2/v3`, `rm_608 v0`, and more.
  - **Smooth 300 ms visual transitions:** Instant cut-to-black during single-pass fast-forward + smooth ease-out fade-in with no frozen frames.
  - **Input & Position Protection:** Blocks accidental movement during skip so characters always land in their exact native positions, plus an 800 ms cooldown after skipping so pressing `Select` never accidentally opens the Options menu.

## Performance, Unlocked FPS & Frame Generation
- **Unlocked FPS & CPU/PPU/RSX Optimizations:** Added **70 FPS**, **80 FPS**, higher caps, and **Unlimited FPS** (default alongside VSync ON on fresh installs), keeping original 30 Hz logic with native interpolation and full VSync / AMD FSR 3.1 Frame Generation compatibility.
- **Base FPS Cap Enforced with AMD FSR 3.1 Frame Generation:** Explicit base FPS limits (`60`, `70`, `80`, `90`, etc.) are now strictly respected when Frame Generation is enabled (e.g., `60 → 60/120`, `90 → 90/180`), while *Unlimited* stays uncapped and CGI/FMV videos automatically cap at 60 FPS base.
- **Native Hot-Path Optimizations:** Native implementations for heavy math/runtime routines (`cv_native_math.cpp`, `cv_native_heavy.cpp`, RSX batching/coherency, SPU/PPU paths) yielding major FPS gains (>100–145+ FPS native on mid-range hardware without Frame Gen).
- **Battle Game / Self-Destruct Countdown Optimization (+45 FPS):** Pre-rasterized timer digits once per resolution change instead of rebuilding GDI+ bitmaps 30×/sec (`<0.01 ms/frame`), centered mathematically below the top boss bar when both are visible.
- **Combat HUD & Quick-Select Optimization & 1:1 Crispness:** Pre-rasterized ammo digits cache (`0 ms` on every shot), native backbuffer resolution rendering, and crisp vector keycaps + auto-detected PlayStation / Xbox / Switch button badges.
- **Automatic 60 FPS Lock During CGI/FMV Videos:** Caps `Present()` to a rock-solid 60 FPS during active `cellVdec` playback so high/unlimited FPS never chokes the video decoder.

## Shader Compiler (FXC Optimization) & Shader Seed
- **FXC-Only Vertex Shader Compile Optimization (DXC 100% Untouched):**
  - When running with **FXC** (`shader_cache/fxc-compat/`), `vf_wrap_vs()` now only emits `vf_fetch()` calls for vertex attributes (`input.a0..a15`) actually referenced by the shader instead of all 16, dramatically cutting FXC compilation stalls on older GPUs.
  - Baseline guest shaders also use FXC's separate disk cache (`shader_cache/fxc-compat/`).
  - The default **DXC** pipeline and its cache remain completely untouched.
- **Improved Shader Compiler Help Text (13 Languages):** Clearly guides users on older GPUs (e.g., GTX 10xx) or experiencing black screens / missing textures to switch to **FXC**.
- **Expanded Embedded Shader Seed:** Updated `shader-seed/pipelines-seed.list` to **7,982** pre-seeded pipelines (`+1,112` new shaders since `v2.4.31`).

## Launcher, SRT & Quality of Life (13 Languages)
- **SRT — Speedrun Tool Enhancements:**
  - Drag SRT panels directly on screen **even while the game is paused**.
  - **Real-Time Live Preview While Paused:** Adjusting *Health & info size*, *Inventory size*, *Background opacity*, border, language, or toggles in the Launcher now updates the paused game window immediately in real time without needing to click back into the game window.
  - Renamed to `SRT — Speedrun Tool`, clarified labels, defaulted fresh installs to Boss Health Bar (top center) only, and dynamically synced the Launcher preview.
- **New `FPS Overlay` Sidebar Tab:** Dedicated overlay tab with clean column layout by default, **`PPU`** thread usage, and a lightweight GPU-quad **Frame Time Graph** (`240` samples, 1 px line, `0..50 ms` scale).
- **Manual Pause / Resume Hotkey (`F1` Default):** Simultaneous Keyboard and Controller bindings to freeze gameplay, audio, and LiveSplit timer on demand.
- **`F2` (Return to Title) Unlocked During 3D Cutscenes:** Safely reset back to the title screen during 3D cutscenes and scripted events (still protected during save/load and room transitions).
- **Customizable Open Launcher Hotkey (`F5` Default):** Removed the hardcoded `Insert` key and made the Launcher shortcut customizable.
- **Smart `F7` Archives Memory & Pause Fix:** `MAPS` automatically selects and centers on your current room, `LOAD STATE` / `GAME SAVES` remember your last loaded save, and fixed a hang when saving/loading via `F7` while paused.
- **5 Live-Toggle Patches & Launcher Polish:** *Skip elevator/submarine animations* (credited to Kastiel), *Hold Action to open doors (RE3 Classic)*, *Faster inventory*, *Stop cursor at side edges*, and *Type computer passwords with PC keyboard* can all be toggled live without restarting. Added draggable vertical scrollbars to Launcher dropdown menus.

## Bug Fixes
- **Issue #73 (`uhTrance` — Room 0080 → 0090 door/room transition freeze on JP NPJB00135):** Fixed missing/inaccessible audio directory handling so door transitions no longer stall or freeze during room loading.
- **Issue #75 (`bslenul` — Softlock when quickly scrolling Appearances):** Deferred 3D model/skin loading until Confirm/Back/tab switch, unblocked Back/Cancel, and moved missing `.pv2` preview generation to a debounced background thread.
- **Issue #76 (`eljavito22` — Re-dumping already replaced textures):** Texture dumping now skips hashes already present in active replacement packs.
- **Fullscreen Clipped White Cursor Fix (Windows 11 + AMD MPO / RTSS / Alt+Tab):** Replaced `ShowCursor` toggling with a 32×32 transparent `HCURSOR`.
- **In-Game Computer Exit (`Esc` Key):** Pressing **`Esc`** cleanly exits the in-game computer when PC keyboard typing is enabled (documented with an `[Esc]` badge in all 13 languages).
- **Recomp Config & JP Menu Fixes:** Fixed flickering/vanishing options in Recomp Config under Unlimited FPS and unified confirm button behavior on the Japanese version.
