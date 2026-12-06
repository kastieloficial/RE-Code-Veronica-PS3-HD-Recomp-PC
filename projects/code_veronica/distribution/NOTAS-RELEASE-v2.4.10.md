# v2.4.10 — Fix VRAM shader race with VSync + Frame Pacing, IO mapping headroom (16 → 64), and Faster Inventory hold polish / Correção de corrida de shaders com VSync + Ritmo de fotogramas, folga de mapeamento IO (16 → 64) e ajuste fino no Inventário rápido

## English

**D3D12 Stability & Visual Fix (VSync + Precise Frame Pacing)**
- **Fixed darkened/blackened geometry and sudden FPS drops (down to ~17 FPS) when using VSync together with Precise Frame Pacing** (reported on rooms like `rm_4010` / Submarine dock):
  - When **VSync** is already 1:1 with the target refresh rate (e.g., 60 FPS on a 60 Hz display), `frame_pace_wait()` now defers directly to `Present(1)` instead of double-waiting before VBlank, preventing the render thread from stalling the FIFO drain and letting the PPU overwrite active VRAM fragment-shader slots mid-frame (`race=CHANGED`).
  - Added fast VRAM overwrite detection in `fp_snapshot()` (`0xFF000000` fill pattern): when a recycled shader slot is overwritten mid-frame, the backend now reuses the last valid snapshot for that address (or caches the rejection for that drain epoch) instead of repeatedly decompiling garbage every frame and dropping draws.

**RSX / GCM Memory Headroom (`CELL_GCM_MAX_IO_MAPPINGS`)**
- Increased `CELL_GCM_MAX_IO_MAPPINGS` from **`16` to `64`** in `libs/video/cellGcmSys.h`, giving the RSX IO memory auto-mapper comfortable headroom and eliminating `WARNING: auto-map has no free IO mapping slot` warnings during startup and long sessions.

**Faster Inventory Navigation (`CV_FAST_INVENTORY`) — Hold Delay Polish**
- Kept **`0 ms` tap latency** between rapid clicks (immediate cooldown reset on release or direction switch), while raising the initial hold threshold from `9` frames (~300 ms) to the game's native **`11` frames (~367 ms)** so firm presses never accidentally skip 2 slots at once, while preserving fast scrolling when intentionally holding a direction.

Downloads: extract the complete **CodeVeronica-PC-v2.4.10.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Estabilidade e Correção Visual D3D12 (VSync + Ritmo de fotogramas preciso)**
- **Corrigido bug visual (cenário/ponte escurecendo ou tela preta em certos ângulos) e quedas bruscas de FPS (até ~17 FPS) ao usar VSync junto com Ritmo de fotogramas preciso** (relatado em salas como `rm_4010` / doca do submarino):
  - Quando o **VSync** já está em 1:1 com a taxa do monitor (ex.: 60 FPS em tela de 60 Hz), `frame_pace_wait()` agora deixa o próprio `Present(1)` sincronizar o VBlank sem dupla espera, evitando que a thread de renderização atrase a drenagem da FIFO e deixe a PPU sobrescrever shaders na VRAM no meio do frame (`race=CHANGED`).
  - Adicionada proteção em `fp_snapshot()` contra slots de shader sobrescritos em corrida (`0xFF000000` repetido): o backend agora reaproveita o último snapshot válido daquele endereço (ou rejeita em cache naquela época) em vez de tentar decompilar lixo todo frame e pular draws.

**Mais folga no mapeamento de memória IO do RSX (`CELL_GCM_MAX_IO_MAPPINGS`)**
- Aumentado `CELL_GCM_MAX_IO_MAPPINGS` de **`16` para `64`** em `libs/video/cellGcmSys.h`, dando folga para o mapeador automático de memória IO do RSX e eliminando os avisos `WARNING: auto-map has no free IO mapping slot` na inicialização e em sessões longas.

**Inventário mais rápido (`CV_FAST_INVENTORY`) — Ajuste fino no tempo de segurar**
- Mantido o **delay ZERO entre cliques rápidos** (zera o cooldown na hora ao soltar ou trocar de direção), aumentando o tempo inicial antes de começar a passar sozinho ao segurar de `9` frames (~0,30s) para o nativo **`11` frames (~0,37s)** — evitando pular 2 itens sem querer em apertos firmes, mantendo a rolagem rápida quando você segura de propósito.

Downloads: extraia o **CodeVeronica-PC-v2.4.10.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
