# v2.4.14 — Truly Smooth 60 FPS with VSync & PC Keyboard Typing on In-Game Computers / 60 FPS Realmente Liso com VSync e Digitação pelo Teclado nos Computadores do Jogo

## English

**Smooth 60 FPS with VSync (60 Hz and 120 Hz monitors)**
- **Fixed VSync locking the game at 30 FPS** on 60 Hz monitors and the uneven, "feels like 40" cadence on 120 Hz monitors. Showing a frame no longer stalls the game while it waits for the screen, so the game keeps running at a full 60.
- **Game clock locked to your monitor**: with VSync on, each game frame now starts right after a real screen refresh (one frame per refresh at 60 Hz, one every two at 120 Hz). This removes the small repeat/skip stutter caused by the game's own 60 Hz timer drifting against the monitor. The lock engages only on 60/120/180/240 Hz displays; anything else keeps the previous timing.
- **Still no tearing** with VSync on, in windowed and borderless fullscreen.
- **Removed the "Precise frame pacing" option**: VSync now paces frames on its own and the old CPU wait could miss refreshes. Old settings files are handled automatically.
- Recommendation: on a 60 Hz monitor without FreeSync/G-Sync, keep **VSync on**.

**Type computer passwords with your PC keyboard (opt-in)**
- New launcher option: type directly on your keyboard (A–Z, 0–9, Backspace, Enter) on the in-game computer terminals (NTC0394, 1971, VERONICA). Gamepad controls stay unchanged. Off by default; available in all 13 languages. Restart the game after enabling.

Downloads: extract the complete **CodeVeronica-PC-v2.4.14.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**60 FPS liso com VSync (monitores de 60 Hz e 120 Hz)**
- **Corrigido o VSync travando o jogo em 30 FPS** em monitores de 60 Hz e o ritmo irregular, que "parecia 40", em monitores de 120 Hz. Mostrar o quadro não segura mais o jogo esperando a tela, então ele roda a 60 cheios.
- **Relógio do jogo sincronizado com o monitor**: com o VSync ligado, cada quadro do jogo começa logo depois de uma atualização real da tela (um quadro por atualização em 60 Hz, um a cada duas em 120 Hz). Isso acaba com a micro-travadinha de quadro repetido/pulado causada pelo relógio próprio de 60 Hz do jogo se desencontrando do monitor. A sincronização só liga em telas de 60/120/180/240 Hz; nos outros casos fica o comportamento anterior.
- **Continua sem tearing** com o VSync ligado, em janela e em tela cheia sem borda.
- **Removida a opção "Ritmo de quadros preciso"**: agora o VSync cuida do ritmo sozinho, e a espera antiga podia perder atualizações da tela. Configurações antigas são ajustadas automaticamente.
- Recomendação: em monitor de 60 Hz sem FreeSync/G-Sync, deixe o **VSync ligado**.

**Digitar senhas pelo teclado do PC (opcional)**
- Nova opção no launcher: digite direto no teclado (A–Z, 0–9, Backspace, Enter) nos computadores do jogo (NTC0394, 1971, VERONICA). O controle continua igual. Desligada por padrão e traduzida nos 13 idiomas. Reinicie o jogo depois de ativar.

Downloads: extraia o **CodeVeronica-PC-v2.4.14.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
