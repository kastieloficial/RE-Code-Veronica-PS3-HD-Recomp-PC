# v2.4.1 — Precise frame pacing option / Opção de ritmo de quadros preciso

## English

**New option: Precise frame pacing (launcher, Graphics tab, right below VSync)**
- Off by default. When on, every frame is delivered at even intervals (33.3 ms at 30 FPS, 16.7 ms at 60 FPS), which removes the uneven frame times that made motion look slightly jittery even when the FPS counter read a steady 30 or 60.
- It does not raise FPS; it only evens out when each frame is shown.
- Works with or without VSync. With VSync it matches your monitor's real refresh rate, including 59.94 Hz displays, so frames line up with the screen. For the best result, use both together.
- Switches live while the game runs. Unavailable with Frame Generation (FSR paces its own frames), so turning one on turns the other off.
- Thanks to the player who reported the frame-time jitter in 30 FPS mode (issue #54) and tested the fix.

Downloads: extract the complete **CodeVeronica-PC-v2.4.1.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Nova opção: Ritmo de quadros preciso (launcher, aba Gráficos, logo abaixo do VSync)**
- Vem desligada por padrão. Ligada, cada quadro é entregue em intervalos iguais (33,3 ms em 30 FPS, 16,7 ms em 60 FPS), o que elimina os tempos de quadro irregulares que deixavam o movimento levemente tremido mesmo com o contador de FPS marcando 30 ou 60 estáveis.
- Não aumenta o FPS; só regulariza o momento em que cada quadro aparece.
- Funciona com ou sem VSync. Com VSync, acompanha a taxa de atualização real do seu monitor, inclusive telas de 59,94 Hz, para os quadros casarem com a tela. Para o melhor resultado, use os dois juntos.
- Troca ao vivo com o jogo aberto. Indisponível com a Geração de quadros (o FSR controla o próprio ritmo), então ligar uma opção desliga a outra.
- Obrigado ao jogador que relatou o tremido no tempo de quadro no modo 30 FPS (issue #54) e testou a correção.

Downloads: extraia o **CodeVeronica-PC-v2.4.1.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
