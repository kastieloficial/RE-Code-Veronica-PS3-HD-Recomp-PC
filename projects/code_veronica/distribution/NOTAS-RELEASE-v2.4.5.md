# v2.4.5 — Native 60 FPS Sniper Rifle & Linear Launcher scope and attract-mode "HOW TO PLAY" banner / Mira 60 FPS nativa da Sniper Rifle e Linear Launcher e texto "HOW TO PLAY" da demo

## English

**Native 60 FPS Sniper Rifle & Linear Launcher scope view**
- Aiming with the **Sniper Rifle** or **Linear Launcher** now stays at **60 FPS** instead of dropping back to 30 FPS.
- The interpolated sub-frame now invokes the game's own native scope overlay draw routine (`CV_SCENE_FN_SCOPE` across EU, US, and JP), keeping the original green/amber screen tint, reticle, rotating zoom rings, and `x000` magnification readout intact — with smooth 60 FPS zoom-ring interpolation and a clean camera cut when entering or leaving scope view.

**Native "HOW TO PLAY" banner in the title-screen attract-mode demo at 60 FPS**
- During the title-screen attract-mode gameplay demo, the blinking **"HOW TO PLAY"** text at the top of the screen was previously dropped on interpolated frames when the 2D overlay list was rebuilt.
- The interpolated frame now redraws the localized **"HOW TO PLAY"** banner natively using the game's own font routine and original sine-wave fade animation across EU, US, and JP.

Downloads: extract the complete **CodeVeronica-PC-v2.4.5.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Mira da Sniper Rifle e do Linear Launcher em 60 FPS nativo**
- Mirar com a **Sniper Rifle** ou com o **Linear Launcher** agora permanece em **60 FPS** em vez de cair para 30 FPS.
- O frame interpolado agora chama a própria rotina nativa de desenho da mira do jogo (`CV_SCENE_FN_SCOPE` nas versões EU, US e JP), mantendo o filtro verde/âmbar original, o retículo, os anéis giratórios de zoom e o indicador `x000` intactos — com interpolação suave dos anéis de zoom a 60 FPS e corte limpo de câmera ao entrar e sair da mira.

**Texto "HOW TO PLAY" nativo na demo do menu inicial em 60 FPS**
- Durante a gameplay de demonstração da tela título, o texto piscando **"HOW TO PLAY"** no topo da tela sumia nos frames interpolados quando a lista 2D era limpa.
- O frame interpolado agora redesenha o texto **"HOW TO PLAY"** no idioma original usando a própria função de fonte do jogo e a animação original de aparecer/sumir suavemente nas versões EU, US e JP.

Downloads: extraia o **CodeVeronica-PC-v2.4.5.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
