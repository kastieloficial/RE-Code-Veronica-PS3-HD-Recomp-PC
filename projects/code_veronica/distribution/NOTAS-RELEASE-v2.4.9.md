# v2.4.9 — Faster Inventory responsiveness & precision tuning (prevents accidental double-steps) / Ajuste de precisão e resposta do Inventário mais rápido (evita pular 2 slots sem querer)

## English

**Faster Inventory navigation (`CV_FAST_INVENTORY`) — crisper taps & no accidental double-steps**
- **Prevented accidental 2-slot jumps on quick/firm presses:** increased the initial hold delay before auto-repeat kicks in from `5` frames (~167 ms) to `9` frames (~300 ms). Single taps and rapid tapping now reliably move **exactly 1 slot** every time on both **controllers (D-pad / stick)** and **keyboard**.
- **Zero residual cooldown between rapid taps:** releasing a direction or switching directions now clears the inventory repeat counters immediately (`0 ms` extra delay).
- **Fast deliberate scrolling preserved:** when intentionally holding a direction (e.g., scrolling the Item Box or long lists), auto-repeat still scrolls smoothly at `3` frames per slot (~100 ms, ~33% faster than original PS3).
- Opt-in as before: only active when **Faster Inventory** is enabled in the launcher; zero changes when disabled.

**LiveSplit Auto Splitter (`recvx-ps3recomp.asl`)**
- Synced `projects/code_veronica/livesplit/recvx-ps3recomp.asl` with the latest upstream `kapdap/re-cvx-autosplitter` (MIT), bringing 1 ms background polling, ordered event queue, `FRT`/`RRT` load removers, Doorskip routes, and door CSV diagnostics for users who select `Resident Evil: Code: Veronica X (PS3 Recomp)`.

Downloads: extract the complete **CodeVeronica-PC-v2.4.9.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Navegação mais rápida no inventário (`CV_FAST_INVENTORY`) — cliques mais precisos e sem pular 2 slots sem querer**
- **Fim dos pulos duplos acidentais em toques rápidos/firmes:** o tempo de espera inicial antes de ativar o auto-repeat ao segurar subiu de `5` frames (~167 ms) para `9` frames (~300 ms). Cliques simples e cliques rápidos seguidos agora movem **exatamente 1 slot** todas as vezes, tanto no **controle (D-pad / analógico)** quanto no **teclado**.
- **Zero cooldown residual entre cliques rápidos:** ao soltar ou trocar de direção no inventário, os contadores de repetição são zerados na hora (`0 ms` extras).
- **Rolagem rápida ao segurar mantida:** quando você segura de propósito (ex.: rolar a lista do baú), o cursor continua deslizando rápido a `3` frames por slot (~100 ms, ~33% mais rápido que no PS3 original).
- Continua 100% opcional: só atua quando **Inventário mais rápido** está ativado no launcher; desligado não altera nada no jogo.

**Auto Splitter do LiveSplit (`recvx-ps3recomp.asl`)**
- Sincronizado `projects/code_veronica/livesplit/recvx-ps3recomp.asl` com a versão mais recente do `kapdap/re-cvx-autosplitter` (MIT), trazendo leitura em 1 ms, fila ordenada de eventos, novos Load Removers (`FRT`/`RRT`), rotas de Doorskip e diagnóstico CSV de portas pra quem usa `Resident Evil: Code: Veronica X (PS3 Recomp)`.

Downloads: extraia o **CodeVeronica-PC-v2.4.9.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
