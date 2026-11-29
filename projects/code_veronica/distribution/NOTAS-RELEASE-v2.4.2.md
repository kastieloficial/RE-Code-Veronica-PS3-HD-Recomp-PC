# v2.4.2 — Precise frame pacing, steadier Faster inventory and a cleaner Recomp Settings legend / Ritmo de quadros preciso, Inventário mais rápido estável e legenda do Recomp Settings mais limpa

## English

**New option: Precise frame pacing (launcher, Graphics tab, right below VSync)**
- Off by default. When on, every frame is delivered at even intervals (33.3 ms at 30 FPS, 16.7 ms at 60 FPS), removing the uneven frame times that made motion look slightly jittery even with a steady 30 or 60 on the FPS counter.
- It does not raise FPS; it only evens out when each frame is shown, and it never delays a frame that is already late.
- Works with or without VSync. With VSync on, it follows your monitor's real refresh rate (for example 2 refreshes per frame at 59.94 Hz, 4 at 120 Hz), so frames line up with the screen. For the smoothest result, use both together; with a G-Sync/FreeSync monitor it also works well on its own.
- Switches live while the game runs. Unavailable with Frame Generation (FSR paces its own frames), so turning one on turns the other off.
- Thanks to the player who reported and measured the frame-time jitter in 30 FPS mode (issue #54).

**Faster inventory (Enhancements)**
- The repeat while holding a direction is now a steady 3 frames (about 100 ms per step) instead of alternating 2 and 3 frames. Quick presses no longer occasionally move the cursor two slots. The faster start of the repeat (5 frames) is unchanged.

**Recomp Settings menu**
- The bottom legend no longer shows a "Back" button: the list has its own **Back** entry, and the key shown there could clash with the tab keys (Q/E) and do nothing.

**Launcher**
- The FPS notes under the Graphics tab now size themselves to their text, so nothing is cut off when VSync and Precise frame pacing are both on.

Downloads: extract the complete **CodeVeronica-PC-v2.4.2.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Nova opção: Ritmo de quadros preciso (launcher, aba Gráficos, logo abaixo do VSync)**
- Vem desligada por padrão. Ligada, cada quadro é entregue em intervalos iguais (33,3 ms em 30 FPS, 16,7 ms em 60 FPS), eliminando os tempos de quadro irregulares que deixavam o movimento levemente tremido mesmo com o contador marcando 30 ou 60 estáveis.
- Não aumenta o FPS; só regulariza o momento em que cada quadro aparece, e nunca atrasa um quadro que já veio atrasado.
- Funciona com ou sem VSync. Com o VSync ligado, acompanha a taxa de atualização real do seu monitor (por exemplo, 2 atualizações por quadro em 59,94 Hz e 4 em 120 Hz), para os quadros casarem com a tela. Para o resultado mais liso, use os dois juntos; com monitor G-Sync/FreeSync ela também funciona bem sozinha.
- Troca ao vivo com o jogo aberto. Indisponível com a Geração de quadros (o FSR controla o próprio ritmo), então ligar uma opção desliga a outra.
- Obrigado ao jogador que relatou e mediu o tremido no tempo de quadro no modo 30 FPS (issue #54).

**Inventário mais rápido (Melhorias)**
- A repetição ao segurar um direcional agora é fixa em 3 quadros (cerca de 100 ms por passo), em vez de alternar entre 2 e 3. Apertos rápidos não fazem mais o cursor pular dois espaços de vez em quando. O início mais rápido da repetição (5 quadros) continua igual.

**Menu Recomp Settings**
- A legenda de baixo não mostra mais o botão "Voltar": a lista já tem a própria opção **Voltar**, e a tecla mostrada ali podia coincidir com as teclas de aba (Q/E) e não fazer nada.

**Launcher**
- As notas de FPS embaixo da aba Gráficos agora se ajustam ao tamanho do texto, então nada fica cortado com o VSync e o Ritmo de quadros preciso ligados juntos.

Downloads: extraia o **CodeVeronica-PC-v2.4.2.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
