# v2.4.13 — Custom Per-Boss Health Bars, Boss Thematic Effects, SRT Visual Overhaul & Launcher Polish / Barras Exclusivas por Chefe, Efeitos Temáticos, Evolução Visual do SRT e Polimento do Launcher

## English

**Custom Per-Boss Health Bars & Thematic Effects (SRT)**
- **9 bespoke boss health bars** (wide on-screen bar + compact SRT panel bar, optimized to ~1.1 MB total and loaded on-demand into the GPU atlas only for the active boss):
  - **Albinoid**, **Alexia (Phase I)**, **Alexia (Phase II & III)**, **Nosferatu**, **Mutated Steve**, **Tyrant**, **Gulp Worm**, **Giant Black Widow**, and **Doctor Zombie** (renamed from *Anatomist Zombie* across all 13 languages).
- **Smooth "Flash & Dissolve" damage animation**: boss health slides smoothly on hit while the lost chunk flashes using the real cracked bar texture and dissolves cleanly.
- **Lightweight per-boss thematic effects** (rendered via a single hardware-interpolated circular glow sprite in the atlas — zero squares, negligible GPU cost):
  - **Albinoid**: thin branching blue electric arcs + pulsing crystal glow.
  - **Nosferatu**: double-beat *lub-dub* pulsing frozen heart (speeds up at low HP) + drifting ice motes.
  - **Alexia I / II / III**: dancing fire wisps along the rails + rising glowing embers.
  - **Mutated Steve & Doctor Zombie**: subtle falling blood drops + emerald/ruby emblem glow.
  - **Giant Black Widow**: glowing hourglass ruby + dripping green venom drops.
  - **Gulp Worm & Tyrant**: rising golden sand motes / ominous crimson core pulse.
- **Cleaner boss layout**: wide on-screen boss bar is ~10% more compact, percentages and HP values always render above the frame (never hidden behind claws or hands), and boss cards inside the SRT panel drop the redundant square portrait with centered `BOSS` and boss name above the emblem.

**SRT Visual & Usability Upgrades**
- **CRT Phosphor Sweep ECG**: recessed dark CRT box with state-tinted oscilloscope grid, subtle scanlines, physiological P-QRS-T waveform with subpixel vertical anti-aliasing, circular radial beam tip, and dynamic BPM per health condition (`FINE`, `CAUTION`, `DANGER`, `POISON`, `DEAD`).
- **Upgraded health bars & bold numerals**: metallic beveled player and enemy health bars with smooth player damage-drain trail and shimmer sweep, plus bold `Bahnschrift SemiBold` numerals for HP, timers, percentages, and counters.
- **Always-free, always-separate SRT panels**: the SRT panel and Inventory panel are now always independently draggable and resizable in-game and in the launcher's 16:9 preview (with a subtle `DISPLAY` watermark), removing redundant dock/position toggles.

**Launcher Polish**
- Replaced plain-text SRT shortcut with real Keyboard (`F8`) and PlayStation/Xbox/Switch controller icons.
- Added inline keycap/controller icons to the **Games** tab (*Reset stats* hint and *Pause when window loses focus* description) with smart punctuation grouping.
- Fixed `GAME LOG` spacing on the **Advanced** tab so it never overlaps the Performance Overlay card.

Downloads: extract the complete **CodeVeronica-PC-v2.4.13.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Barras Exclusivas por Chefe e Efeitos Temáticos (SRT)**
- **9 barras exclusivas ilustradas** (versão grande estilo Dark Souls na tela + versão compacta no painel do SRT, otimizadas em ~1,1 MB no total e carregadas sob demanda no atlas da GPU apenas para o chefe ativo):
  - **Albinoide**, **Alexia (Fase I)**, **Alexia (Fases II e III)**, **Nosferatu**, **Steve Monstro**, **Tirano**, **Verme Gigante**, **Viúva-negra Gigante** e **Doutor Zumbi** (renomeado de *Zumbi anatomista* nos 13 idiomas).
- **Animação de dano "Clarão + Dissolve Suave"**: a vida do chefe recua com suavidade ao levar dano enquanto o trecho perdido dá um clarão usando a própria textura rachada da barra e dissolve sem blocos chapados.
- **Efeitos temáticos leves por chefe** (usando sprite circular radial suave por hardware na GPU — zero quadrados, sem impacto no FPS):
  - **Albinoide**: raios elétricos azuis finos e ramificados + brilho pulsante no cristal.
  - **Nosferatu**: coração congelado pulsando em batimento cardíaco duplo (*lub-dub*, acelerando com vida baixa) + flocos de gelo leves.
  - **Alexia I / II / III**: chamas suaves dançando sobre a barra + brasas subindo.
  - **Steve Monstro e Doutor Zumbi**: gotas de sangue suaves + brilho esmeralda/rubi na gema central.
  - **Viúva-negra Gigante**: brilho rubi na ampulheta + gotas de veneno verde caindo.
  - **Verme Gigante e Tirano**: partículas de areia dourada subindo / pulso carmesim no núcleo.
- **Layout mais limpo para chefes**: barra grande na tela ~10% mais equilibrada, porcentagem e HP desenhados sempre por cima da moldura (nunca tampados por garras/mãos) e card de chefe no painel SRT sem a foto quadrada redundante, com `CHEFE` e nome centralizados sobre o emblema.

**Melhorias Visuais e de Uso no SRT**
- **Monitor ECG estilo CRT com varredura de fósforo**: tela CRT escura com grade de osciloscópio na cor do estado, scanlines sutis, curva P-QRS-T suave com antialiasing subpixel, ponto luminoso circular e BPM dinâmico por condição (`BEM`, `ATENÇÃO`, `PERIGO`, `ENVENENADO`, `MORTO`).
- **Barras de vida e números aprimorados**: barras do jogador e inimigos comuns com moldura metálica, brilho deslizante e cauda suave de dano, além de fonte `Bahnschrift SemiBold` em negrito para números, tempo, porcentagens e contadores.
- **Painéis do SRT sempre livres e separados**: o painel principal e o inventário agora são sempre arrastáveis e redimensionáveis separadamente no jogo e na prévia 16:9 do launcher (com marca d'água `TELA`), removendo opções redundantes de travar/grudar.

**Polimento do Launcher**
- Atalho do SRT agora exibe ícones reais de teclado (`F8`) e controles PlayStation, Xbox e Switch.
- Ícones de teclas/botões inline na aba **Jogos** (dica de zerar estatísticas e descrição de *Pausar quando a janela perde o foco*).
- Corrigido o espaçamento de `LOG DO JOGO` na aba **Avançado** para não encostar no painel de Sobreposição de Desempenho.

Downloads: extraia o **CodeVeronica-PC-v2.4.13.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
