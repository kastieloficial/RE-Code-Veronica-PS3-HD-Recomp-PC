# v2.4.6 — 1126 monitor fix for Hold Action, Submarine Dock 3 FPS stall fix, and 60 FPS scene guard / Correção do monitor 1126 no modo segurar Ação, correção dos 3 FPS na doca do submarino e proteção de cena 60 FPS

## English

**Hold Action to open doors — 1126 monitor loop fix (reported in issue #63)**
- In `rm_3120`, the security camera monitor used to check the `1126` password uses the script `DOOR` opcode (`0x33`) with animation byte `0xFF` (no door animation) to enter the close-up monitor screen (`rm_3140`).
- `CV_HOLD_DOOR` now ignores `DOOR` opcodes with `anim == 0xFF` so interactive monitors and close-up panels are never treated as doors and never re-enter automatically when dismissing text. Real doors (`anim != 0xFF`) continue to open normally.

**Submarine Dock (`rm_1130`) 3 FPS stall fix (reported in issue #63)**
- When an invalid or unterminated fragment program pointer was submitted to the RSX FIFO during long sessions, `fp_snapshot()` re-scanned up to 42 KB on every draw call without caching the rejection, dropping performance to ~3 FPS.
- Rejected fragment program addresses are now cached per RSX drain epoch in `rsx_d3d12_backend.c`, eliminating the 3 FPS slowdown.

**60 FPS scene guard refinement**
- Restored the `system + 0x6C & 0x000800C0` guard outside of Sniper Rifle / Linear Launcher scope view so non-scope rooms using those flags keep their native rendering behavior untouched while scope view stays at 60 FPS.

Downloads: extract the complete **CodeVeronica-PC-v2.4.6.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Abrir portas segurando Ação — correção do loop no monitor `1126` (relatado na issue #63)**
- Na sala `rm_3120`, o monitor da câmera usado para conferir a senha `1126` utiliza o opcode de script `DOOR` (`0x33`) com byte de animação `0xFF` (sem animação de porta) para abrir a tela em close (`rm_3140`).
- O modo `CV_HOLD_DOOR` agora ignora opcodes `DOOR` com `anim == 0xFF`, evitando que monitores e painéis interativos sejam tratados como portas ou reabertos automaticamente ao fechar o texto. Portas reais (`anim != 0xFF`) continuam abrindo normalmente.

**Correção da queda para 3 FPS na doca do submarino (`rm_1130`) (relatado na issue #63)**
- Quando um ponteiro inválido ou incompleto de fragment shader era enviado à fila do RSX em sessões longas, `fp_snapshot()` re-escaneava até 42 KB a cada draw call sem guardar a rejeição em cache, derrubando o jogo para ~3 FPS.
- Endereços de fragment shader rejeitados agora ficam em cache por epoch de drenagem do RSX em `rsx_d3d12_backend.c`, eliminando a queda para 3 FPS.

**Ajuste na proteção de cena 60 FPS**
- Restaurada a proteção de `system + 0x6C & 0x000800C0` quando o jogador **não** está usando a mira da Sniper Rifle / Linear Launcher, mantendo a mira em 60 FPS sem alterar o comportamento nativo de outras salas que utilizam essas flags.

Downloads: extraia o **CodeVeronica-PC-v2.4.6.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
