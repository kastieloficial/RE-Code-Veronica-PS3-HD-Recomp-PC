# v2.4.12 — Launcher Visual Polish (Contrast, Wrapped Descriptions, Compact HUD & Cleaner Games Tab) and Lightweight Texture Anomaly Logging / Polimento Visual do Launcher (Contraste, Descrições Completas, Aba HUD Compacta e Aba Jogos Limpa) e Log Leve de Anomalias de Textura

## English

**Launcher Polish & Layout Refinements**
- **Stronger card contrast (`panel`)**: deepened the wine-to-graphite panel fill with higher opacity, a subtle perimeter border, and a thicker active accent bar so cards stand out clearly against the dark background.
- **No more middle-truncated patch descriptions**: `patch_card` and `door_skip_card` now wrap long descriptions cleanly across two lines instead of clipping them with `...` (fixing *Stop cursor at inventory side edges* and *Hold Action to open doors (Classic RE3)* across all 13 languages).
- **Compact, card-wrapped HUD tab**: reorganized the lower **HUD** bindings into 3 matching dark panels — **Manual Reload** (with *Restore defaults* in the header), a compact **Quick Menu** table (`Action | Keyboard | Gamepad` + keyboard directions), and a **2×2 grid** for **Equipment by direction**.
- **Cleaner Games tab**: removed redundant didactic helper notes (*multiple-version prompt*, *RAP info*, and *remove keeps files* lines) and tightened card spacing.

**Lightweight Graphics Anomaly Diagnostics (`[GFX-ANOM]`)**
- Added an always-on, zero-overhead, deduplicated `[GFX-ANOM]` logger in `libs/video/rsx_d3d12_backend.c` (capped at 64 unique entries per session, writing unbuffered to `run-log.txt` only when an actual anomaly occurs — zero output during normal gameplay).
- Captures exact texture offset, format, dimensions, pitch, remap, shader addresses, and vertex count for `TEX_ADDR_ALIAS`, `UNSUPPORTED_TEX_FMT`, `TEX_CUBE_MISMATCH`, `TEX_UPLOAD_FAIL`, `TEX_ZERO_SRC`, and `TEX_SENTINEL_SRC` so rare visual glitches can be diagnosed directly from a user's `run-log.txt`.

Downloads: extract the complete **CodeVeronica-PC-v2.4.12.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Polimento Visual e Organização do Launcher**
- **Contraste mais forte nos cards (`panel`)**: preenchimento vinho → grafite mais escuro e mais opaco, com borda fina de contorno e barra lateral ativa mais visível para destacar bem os blocos sobre o fundo.
- **Fim dos `...` cortando descrições na aba Patches**: `patch_card` e `door_skip_card` agora quebram descrições longas em 2 linhas automaticamente (corrigindo *Travar bordas laterais do inventário* e *Abrir portas segurando o botão de Ação (RE3 Clássico)* em todos os 13 idiomas).
- **Aba HUD reorganizada e compacta**: os controles da parte inferior agora ficam dentro de **3 cards padronizados** — **Botões de Recarga** (com *Restaurar padrões* no cabeçalho), tabela compacta do **Menu Rápido** (`Ação | Teclado | Controle` + direções do teclado) e **grade 2×2** para **Equipamento por direção**.
- **Aba Jogos mais limpa**: removidos os avisos didáticos redundantes (texto de múltiplas versões e as duas linhas `ⓘ` abaixo dos cards), deixando o espaçamento mais enxuto.

**Log Leve de Anomalias Gráficas no `run-log.txt` (`[GFX-ANOM]`)**
- Adicionado diagnóstico leve, deduplicado e sem impacto no FPS em `libs/video/rsx_d3d12_backend.c` (máximo de 64 registros únicos por sessão, gravado sem buffer no `run-log.txt` apenas quando ocorre uma anomalia real — zero poluição quando o jogo roda normal).
- Registra endereço da textura, formato, dimensões, pitch, shaders e vértices em casos de `TEX_ADDR_ALIAS`, `UNSUPPORTED_TEX_FMT`, `TEX_CUBE_MISMATCH`, `TEX_UPLOAD_FAIL`, `TEX_ZERO_SRC` e `TEX_SENTINEL_SRC`, facilitando investigar qualquer bug visual raro direto pelo `run-log.txt`.

Downloads: extraia o **CodeVeronica-PC-v2.4.12.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
