# v2.4.4 — Cargo Bay freeze fix, Drone audio fix, and Hold Action to open doors (RE3 Classic, experimental) / Correção de travamento no Cargo Bay, áudio do Drone e abrir portas segurando Ação (RE3 Clássico, experimental)

## English

**Cargo Bay (`rm_4020`) black screen / freeze fix (reported in issue #61)**
- During long sessions with door skipping enabled, entering the Cargo Bay (`rm_4020`) could leave the game stuck on a black screen after an SPU task read a malformed DMA descriptor pointing into the unmapped `0xFF000000` range and overwrote its own stack.
- SPU DMA transfers now reject invalid high addresses (`>= 0xF0000000`) before committing memory or transferring data, preventing the SPU/RSX stall across the entire game.

**Seeker / Drone audio fix in Chris's 1F Facility (reported in issue #60)**
- When using **Skip elevator and submarine transitions**, taking the elevator to Chris's 1F (`rm_7191`) loaded the room map correctly but left the room sound case on the default zombie bank instead of the Seeker/Drone sound bank (`en_010_000_0.arc`).
- The elevator skip now updates the sound case for Chris's 1F so the Drone plays its original audio, while keeping all other floors (such as Chris's 2F `rm_7031`) untouched.

**Hold the Action button to open doors — RE3 Classic style (Experimental, requested in issue #62)**
- Added an optional setting in **Launcher → Patches** (**Hold the Action button to open doors (RE3 Classic)**, off by default, translated into all 13 launcher languages).
- When enabled, holding the Action button while walking into normal unlocked doors or script-controlled doors opens them automatically without mashing, while ignoring items, stairs, aiming, item/key door prompts, puzzles, typewriters, item boxes, and long cutscenes.
- This feature is currently **experimental** — it passed our tests on both direct and script-controlled doors, and community feedback from full playthroughs and speedruns is welcome.

Downloads: extract the complete **CodeVeronica-PC-v2.4.4.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Correção de tela preta / travamento no Cargo Bay (`rm_4020`) (relatado na issue #61)**
- Em sessões longas com pulo de portas ativado, entrar no Cargo Bay (`rm_4020`) podia travar o jogo numa tela preta após uma tarefa da SPU ler um descritor DMA corrompido apontando para a faixa inválida `0xFF000000` e sobrescrever a própria pilha.
- As transferências DMA da SPU agora rejeitam endereços inválidos (`>= 0xF0000000`) antes de alocar memória ou copiar dados, prevenindo esse travamento de SPU/RSX no jogo inteiro.

**Correção do áudio do Drone (Seeker) no 1F do Chris (relatado na issue #60)**
- Com a opção **Pular transições de elevador e submarino** ativada, descer de elevador para o 1F do Chris (`rm_7191`) carregava o mapa corretamente, mas mantinha o banco de áudio padrão de zumbis em vez do banco de áudio do Drone (`en_010_000_0.arc`).
- O pulo do elevador agora atualiza o índice de áudio no 1F do Chris para o Drone reproduzir o som original, mantendo todos os demais andares (como o 2F `rm_7031`) intactos.

**Abrir portas segurando o botão de Ação — estilo RE3 Clássico (Experimental, pedido na issue #62)**
- Nova opção opcional em **Launcher → Patches** (**Abrir portas segurando o botão de Ação (RE3 Clássico)**, desligada por padrão, traduzida nos 13 idiomas do Launcher).
- Quando ativada, segurar o botão de Ação ao encostar em portas comuns ou portas controladas por script abre a porta automaticamente sem precisar ficar apertando repetidamente, ignorando itens, escadas, mira, portas com menu de item/chave, quebra-cabeças, máquinas de escrever, baús e cutscenes longas.
- Esse recurso está em **fase experimental** — funcionou nos nossos testes tanto em portas diretas quanto em portas de script, mas novos testes em zeramentos completos e speedruns são muito bem-vindos para refinar qualquer detalhe.

Downloads: extraia o **CodeVeronica-PC-v2.4.4.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
