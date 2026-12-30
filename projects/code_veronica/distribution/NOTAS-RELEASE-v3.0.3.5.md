# Code Veronica PC v3.0.3.5

**Smooth SRT Boss Bar Frametimes, Full-FPS Screen Fade Interpolation & Character-Swap Voice Bank Protection / Frametime liso na barra de chefes do SRT, fades suaves em 60+ FPS e proteção do banco de voz na troca de personagem**

## English

### Performance & Smoothness
- **Eliminated SRT frametime spikes during boss fights (`cv_srt.cpp`):** previously, whenever any boss or sub-boss was in the room, every shot that reduced boss HP rebuilt the SRT layout synchronously on the D3D12 render thread, causing noticeable frametime spikes. Boss HP updates now run asynchronously on the background SRT worker thread (at `THREAD_PRIORITY_BELOW_NORMAL`) once the boss atlas is loaded, keeping the frametime graph flat while shooting.
- **Smooth 60+ / Unlocked FPS screen fades (`cv_smooth_animation.h`):** screen fade-ins and fade-outs now interpolate the 2D fade opacity smoothly on rebuilt high-FPS frames (instead of stepping at 30 Hz) and resume 60+ FPS interpolation as soon as the screen leaves full black (`fade < 254`), while keeping full-black frames (`fade >= 254`) native to hide room/model swaps.

### Stability & Audio
- **Character-swap voice bank guard in Supreme Door Skip (`cv_fast_door.cpp`):** extended the native transition guard to cover all character swaps (such as **Claire ↔ Steve** in Disc 1, in addition to Disc 1 ↔ Disc 2), ensuring the player's voice sound bank always reloads cleanly.

### Everything else preserved
- Built on top of all **v3.0.3.4** improvements (including native generic USB/DirectInput gamepad support) across **European, American, and Japanese** versions.
- Saves, settings, included skins, and Speedrun Ghost recordings are kept.

### How to update
Open the launcher and accept the update, or download `CodeVeronica-PC-v3.0.3.5.zip` and extract it over the old folder. **Veronica PKG Extractor** is a separate, optional ZIP for those who still need to extract the game from their own PKG.

---

## Português (Brasil)

### Desempenho e Fluidez
- **Eliminados os picos de frametime na barra de chefes do SRT (`cv_srt.cpp`):** antes, sempre que havia algum chefe ou subchefe na sala, cada tiro que tirava vida reconstruía o painel do SRT de forma síncrona na thread de renderização DirectX 12, gerando picos visíveis no gráfico de frametime. Agora as atualizações de HP dos chefes rodam de forma assíncrona na thread auxiliar (em prioridade `BELOW_NORMAL`), mantendo o frametime liso durante os combates.
- **Fades / escurecimentos suaves em 60+ / FPS desbloqueado (`cv_smooth_animation.h`):** a opacidade do fade 2D agora também interpola suavemente nos frames intermediários (sem degraus de 30 Hz) e a interpolação religa assim que a tela sai do preto total (`fade < 254`), mantendo o preto absoluto (`fade >= 254`) nativo para proteger trocas de sala e modelo.

### Estabilidade e Áudio
- **Proteção do banco de voz em trocas de personagem no Door Skip Supremo (`cv_fast_door.cpp`):** estendida a proteção de transição nativa para cobrir qualquer troca de personagem (como **Claire ↔ Steve** no Disco 1, além do Disco 1 ↔ Disco 2), garantindo que o banco de voz do personagem sempre recarregue corretamente.

### O resto continua igual
- Feito em cima de todas as correções da **v3.0.3.4** (incluindo suporte nativo a controles USB genéricos) nas versões **europeia, americana e japonesa**.
- Saves, configurações, skins incluídas e gravações do Ghost são mantidos.

### Como atualizar
Abra o launcher e aceite a atualização, ou baixe `CodeVeronica-PC-v3.0.3.5.zip` e extraia por cima da pasta antiga. O **Veronica PKG Extractor** é um ZIP separado e opcional para quem ainda precisa extrair o jogo do seu próprio PKG.

---

## Español

### Rendimiento y Fluidez
- **Eliminados los picos de frametime en la barra de jefes del SRT (`cv_srt.cpp`):** las actualizaciones de vida de jefes ahora se ejecutan de forma asíncrona en segundo plano (`BELOW_NORMAL`) sin bloquear el hilo de DirectX 12 al disparar.
- **Fundidos de pantalla suaves en 60+ / FPS desbloqueado (`cv_smooth_animation.h`):** la opacidad del fundido 2D se interpola suavemente en los fotogramas intermedios y reanuda 60+ FPS al salir del negro total (`fade < 254`).
- **Protección del banco de voz al cambiar de personaje (`cv_fast_door.cpp`):** cubre todos los cambios de personaje (**Claire ↔ Steve** y Disco 1 ↔ Disco 2) en Door Skip Supremo.

### Cómo actualizar
Abre el launcher y acepta la actualización, o descarga `CodeVeronica-PC-v3.0.3.5.zip` y extráelo sobre la carpeta anterior. **Veronica PKG Extractor** es un ZIP separado y opcional para quienes aún necesiten extraer el juego desde su propio PKG.
