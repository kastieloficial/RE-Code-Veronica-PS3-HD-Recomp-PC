# v2.4.11 — Redesigned Launcher UI, Redesigned FPS & Shader Overlay, Play-Time Statistics, and RE3-Style Inventory Side-Edge Stop / Novo Visual do Launcher, Nova Overlay de FPS e Shaders, Estatísticas de Tempo de Jogo e Trava de Bordas no Inventário (Estilo RE3)

## English

**Launcher Visual Redesign & Reorganization**
- **New unified visual identity**: refreshed background artwork (`launcher_bg.jpg`), subtle **Animated Background** toggle in Advanced (pauses automatically while the game is running), cleaner banner on the **Graphics** tab, and consistent spacing across **Mods**, **Performance**, and **Trophies**.
- **Patches tab reorganized by category**: grouped into **Transitions & Doors** (unified Door Skip 4-mode card + Elevator/Submarine skip + RE3 Hold Action to open doors), **Inventory**, **Startup**, and **Custom Patches**, with full vertical scrolling.
- **SRT tab reorganized**: grouped into **Content**, **Appearance** (all 3 sliders aligned in a single row + full-width border toggle), and **Positioning** with the interactive 16:9 drag preview side by side.
- **In-game HUD preview & refined Combat HUD**: hovering options on the **HUD** tab now shows an in-game preview (`hud_preview.jpg`), and the in-game Combat HUD ammo readout now renders with smooth anti-aliased outlines and reliable system font fallback.
- **Play-Time Statistics & Localized Button Names**: added session & total play-time tracking (total time, sessions, longest/last session, title-return resets, and per-version breakdown) on **Saves & Captures**, plus localized PlayStation face-button names across all 13 supported languages.

**RE3-Style Inventory Side-Edge Stop & Faster Inventory Polish**
- **New opt-in patch — Stop cursor at inventory side edges (`CV_INVENTORY_EDGES`)**: disabled by default so the original Code Veronica behavior is preserved unless enabled. When turned on, pressing Left or Right at the outer edges of the inventory grid stops the cursor instead of wrapping to the previous/next row (closer to Classic RE3, including 2-slot wide weapons). Supported in all 13 languages.
- **Faster Inventory (`CV_FAST_INVENTORY`)**: keeps instant `0`-frame release taps while adding a `3`-frame direction-switch / diagonal debounce (`Down+Right`, etc.) to prevent accidental double-steps.

**Redesigned Performance Overlay (FPS & Shader Loading)**
- Refreshed the in-game FPS / frame-time / shader-loading overlay (`rsx_perf_overlay.c`) with a sharp wine-to-charcoal gradient panel, corner tick accents, embedded **Roboto** typography for labels, and crisp **Bahnschrift** numerals.

Downloads: extract the complete **CodeVeronica-PC-v2.4.11.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Novo Visual e Reorganização do Launcher**
- **Nova identidade visual unificada**: nova arte de fundo (`launcher_bg.jpg`), opção de **Fundo animado** na aba Avançado (pausa automaticamente enquanto o jogo está aberto), banner limpo na aba **Gráficos** e espaçamentos corrigidos em **Mods**, **Desempenho** e **Troféus**.
- **Aba Patches organizada por categoria**: dividida em **Transições e Portas** (card unificado de Pular Portas + Elevadores/Submarino + Abrir portas segurando Ação no estilo RE3 Clássico), **Inventário**, **Inicialização** e **Patches Personalizados**, agora com rolagem vertical completa.
- **Aba SRT reorganizada**: separada em **Conteúdo**, **Aparência** (os 3 sliders alinhados na mesma linha + chave de borda sem texto cortado) e **Posicionamento** com a prévia interativa 16:9 ao lado.
- **Prévia do HUD no launcher & HUD de combate refinado**: passar o mouse nas opções da aba **HUD** agora exibe uma prévia real no jogo (`hud_preview.jpg`), e o contador de munição do HUD de combate foi redesenhado com contornos suaves e fallback confiável de fonte.
- **Estatísticas de Tempo de Jogo & Nomes de Botões Traduzidos**: adicionadas estatísticas de jogo em **Saves e capturas** (tempo total, sessões, maior/última sessão, reinícios via F2/combo e tempo por versão) e nomes dos botões do PlayStation traduzidos nos 13 idiomas do launcher.

**Trava de Bordas Laterais no Inventário (Estilo RE3) e Ajuste no Inventário Rápido**
- **Nova opção independente — Travar bordas laterais do inventário (`CV_INVENTORY_EDGES`)**: vem desativada por padrão (mantendo o comportamento original do jogo). Quando ativada, impede o cursor de pular para a fileira de cima ou de baixo ao apertar Esquerda/Direita nas bordas da grade — mais próximo do RE3 Clássico (incluindo armas de 2 slots). Traduzida nos 13 idiomas.
- **Inventário mais rápido (`CV_FAST_INVENTORY`)**: mantém resposta instantânea ao soltar o direcional (`0` frames) e adiciona um filtro de `3` frames na troca de direção / diagonais (ex.: Baixo+Direita) para evitar pulos duplos acidentais.

**Novo Visual da Overlay de Desempenho (FPS e Carregamento de Shaders)**
- Painel da overlay de FPS, frame time e progresso de carregamento de shaders (`rsx_perf_overlay.c`) redesenhado com gradiente vinho-carvão, detalhes nos cantos em L, fonte **Roboto** embutida para os textos e números nítidos em **Bahnschrift**.

Downloads: extraia o **CodeVeronica-PC-v2.4.11.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
