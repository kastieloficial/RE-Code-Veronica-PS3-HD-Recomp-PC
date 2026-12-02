# v2.4.7 — Native Hold Action rewrite (fixes Cargo Bay / Oil Pressure audio, Chris rm_8000 freeze & camera bug) and lighter support logging / Reescrita nativa do Segurar Ação (corrige áudio do Cargo Bay e puzzle do óleo, freeze e câmera do Chris em rm_8000) e log de suporte mais completo

## English

**Hold Action to open doors (`CV_HOLD_DOOR`) — native 1-frame input pulse rewrite (fixes issue #66 & #63 follow-up)**
- Previously, `hold_door_open_tick()` wrote door/event state flags and invoked room events directly before the native game tick. On script-controlled doors (`type 3`, such as `rm_4010 -> rm_4020`, `rm_4010 -> rm_4000`, `rm_8010 -> rm_8000`/`rm_8001`), this triggered concurrent double room loads (`rm_XXXX.arc` opened twice), causing:
  - Missing sound effects in Cargo Bay (`rm_4020`: elevator, container claw, Biohazard Card zombie elevator) and in Chris's Oil Pressure puzzle (`rm_8000`, `3/5/10` tanks).
  - 3D model chunk corruption (`njCnkDrawModelLocal`), 8-second freezes, and permanent camera breakage when entering Chris's Airport Bridge (`rm_8000`/`rm_8001`) or Claire's (`rm_4000`).
- `CV_HOLD_DOOR` now makes **zero** guest memory writes: when holding Action into a valid door trigger, it only pulses the Action input off for a single frame (16 ms) in `cv_controls_input()`, letting the game's own native `bhCheckAot` open the door identically to a manual button press. Double room loads are completely eliminated across all regions (US/EU/JP).

**Chris elevator `SOUND_CASE_NO` cleanup**
- `elevator_skip()` now always resets `SOUND_CASE_NO` back to `0` when Chris rides from 1F to B1F or 2F.

**Lightweight support log improvements**
- Startup `[SUPPORT-SETTING]` / `[SUPPORT-GAMEPLAY]` now records `CV_HOLD_DOOR`, `CV_FAST_INVENTORY`, and `CV_INPUT_COMFORT` (zero runtime overhead).
- Rare `[FP] UNHANDLED opcode` log lines now include the exact hex opcode/offset and whether the guest shader buffer changed mid-snapshot (`race=CHANGED` vs `race=STATIC`) to help isolate rare visual issues without creating extra files.

Downloads: extract the complete **CodeVeronica-PC-v2.4.7.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Abrir portas segurando Ação (`CV_HOLD_DOOR`) — reescrita 100% nativa por pulso de 1 frame (corrige a issue #66 e o relato da #63)**
- Antes, `hold_door_open_tick()` escrevia flags de porta/evento direto na memória do jogo antes do frame nativo. Em portas controladas por script (`tipo 3`, como `rm_4010 -> rm_4020`, `rm_4010 -> rm_4000`, `rm_8010 -> rm_8000`/`rm_8001`), isso disparava carregamentos duplos simultâneos da mesma sala (`rm_XXXX.arc` abrindo duas vezes), causando:
  - Falta de efeitos sonoros no Cargo Bay (`rm_4020`: elevador, garra do container, elevador de zumbis do Biohazard Card) e no puzzle de pressão do óleo do Chris (`rm_8000`, tanques `3/5/10`).
  - Corrupção de chunks de modelo 3D (`njCnkDrawModelLocal`), travamentos de 8 segundos e câmera bugada ao entrar na ponte do aeroporto com o Chris (`rm_8000`/`rm_8001`) ou com a Claire (`rm_4000`).
- Agora o `CV_HOLD_DOOR` não escreve **nenhum byte** na memória do jogo: ao segurar Ação entrando em uma porta válida, ele apenas solta o botão virtualmente por 1 frame (16 ms) em `cv_controls_input()`, deixando o próprio `bhCheckAot` original do jogo abrir a porta exatamente como um aperto manual. Os carregamentos duplos foram eliminados em todas as regiões (US/EU/JP).

**Limpeza do `SOUND_CASE_NO` no elevador do Chris**
- `elevator_skip()` agora sempre zera `SOUND_CASE_NO` para `0` quando o Chris sai do 1F para o B1F ou 2F.

**Melhorias leves no log de suporte (`run-log.txt`)**
- O cabeçalho `[SUPPORT-SETTING]` / `[SUPPORT-GAMEPLAY]` agora registra `CV_HOLD_DOOR`, `CV_FAST_INVENTORY` e `CV_INPUT_COMFORT` (custo zero no FPS).
- Caso ocorra algum `[FP] UNHANDLED opcode` raro, o log agora registra o opcode/offset exato em hex e se houve sobrescrita concorrente na RAM (`race=CHANGED` vs `race=STATIC`), sem gerar arquivos extras na pasta do jogo.

Downloads: extraia o **CodeVeronica-PC-v2.4.7.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
