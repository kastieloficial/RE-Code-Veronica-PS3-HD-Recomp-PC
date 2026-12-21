# CodeVeronica-PC v2.9.1

## Português (PT-BR)

### Novidades
- **Contador de Dano / Golpes (No-Damage) no SRT:** nova opção em **Speedrun Tools → O que mostrar no painel** (desativada por padrão, localizada nos 13 idiomas do launcher e do SRT).
  - Mostra **`Golpes: 0`** + **`SEM DANO`** em verde brilhante enquanto você não levar dano; ao receber dano, exibe o total de golpes e **`-HP`** perdidos na run na mesma fonte condensada (`Bahnschrift SemiBold`) do SRT.
  - Acumula o total da campanha inteira (**Claire, Steve e Chris**) sem resetar e sem falso positivo na troca de personagem; zera automaticamente ao iniciar Novo Jogo ou carregar um save anterior (F7 / Load Game).
- **Carregar Estado (F7) liberado durante cutscenes:** agora é possível abrir o **Arquivos (F7)** e usar **Carregar estado** no meio de cutscenes in-engine (inclusive durante fades), sem precisar esperar a cena terminar para treinar mais rápido. **Salvar estado** continua bloqueado durante cutscenes por segurança.

### Correções
- **Crash após longas sessões de treino com F7 / cutscenes (`[ppu] callback stack slots exhausted`):** corrigido o vazamento de slots de stack de callback em `runtime/ppu/ppu_loader.cpp`, que encerrava o jogo (`abort()`) após 128 threads temporárias de vídeo/áudio (`cellDmux` / `cellAdec`). Agora o pool tem 256 slots recicláveis automaticamente quando cada thread termina.
- **Música / BGM e vozes vazando ao carregar Save State (F7):** ao carregar um estado salvo, agora todos os **12 bancos de áudio (`0..11`)** são limpos nativamente (antes apenas o banco 9 era parado), evitando que músicas ou vozes de uma sala/cutscene anterior continuem tocando em salas silenciosas.
- **Compilador FXC — 2 shaders falhando com `error X3504 (array index out of bounds)`:** adicionado fallback exclusivo para o modo **FXC** que amplia os registradores temporários (`r[64] / h[64]`) apenas quando o FXC reporta `X3504`, sem alterar o compilador **DXC** nem os caches existentes.
- **Versão correta no `run-log.txt`:** corrigido o cabeçalho de log em `distribution/windows_entry.cpp` (que ainda imprimia `v2.4.31`), agora exibindo a versão atual (`v2.9.1`).

---

## English

### New Features
- **No-Damage / Hit Counter in SRT:** new toggle in **Speedrun Tools → What to show on the panel** (off by default, localized across all 13 launcher and SRT languages).
  - Displays **`Hits: 0`** + **`NO DAMAGE`** in bright green while untouched; once hit, shows total hits and **`-HP`** taken during the run using the same crisp `Bahnschrift SemiBold` number font as the rest of the SRT.
  - Tracks across the entire campaign (**Claire, Steve, and Chris**) with zero false positives on character switches, and automatically resets on New Game or save-load rewind.
- **Load State (F7) unlocked during in-engine cutscenes:** you can now open **Archives (F7)** and click **Load state** mid-cutscene (including during fades) for faster practice without waiting for cutscenes to finish. **Save state** remains safely locked during cutscenes.

### Bug Fixes
- **Crash during long F7 practice / cutscene sessions (`[ppu] callback stack slots exhausted`):** fixed a callback stack slot leak in `runtime/ppu/ppu_loader.cpp` that aborted after 128 transient video/audio threads (`cellDmux` / `cellAdec`). Slots are now automatically recycled when threads exit (256-slot thread-safe pool).
- **Leftover BGM / cutscene audio on F7 Load State:** `restore()` now clears all **12 native sound banks (`0..11`)** instead of only bank 9, preventing previous room music or cutscene voices from bleeding into silent rooms.
- **FXC shader compiler `error X3504 (array index out of bounds)`:** added an FXC-only fallback that expands temporary register files to 64 elements (`r[64] / h[64]`) when FXC hits `X3504`, leaving DXC and existing shader caches completely untouched.
- **Accurate version header in `run-log.txt`:** updated `distribution/windows_entry.cpp` so startup/support logs report the actual release version (`v2.9.1`) instead of hardcoded `v2.4.31`.
