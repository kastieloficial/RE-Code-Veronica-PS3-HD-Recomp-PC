# Code Veronica PC v3.0.3.3

**FMV/CGI Optimization & A/V Sync Stability, Staircase Fade 60+ FPS Interpolation, `GAME RESET` Mouse & Brightness Fix, and `rm_00F` Cutscene Skip / Otimização de CGIs e estabilidade de áudio/vídeo, interpolação 60+ FPS em fades de escada, correção do `GAME RESET` (mouse e brilho) e skip de cutscene na `rm_00F`**

## English

### FMV / CGI Decoding & A/V Sync Stability
- **Direct YUV420P fast path (`cv_ffmpeg.c`):** bypassed unnecessary `sws_scale` software color/plane conversion when FFmpeg already decodes FMV frames in `YUV420P`, copying the Y/U/V planes directly into guest RAM for lower CPU usage during CGIs (with `SWS_FAST_BILINEAR` fallback when format/size differs).
- **Protected worker thread priority (`cellVdec.c` / `cellDmux.c`):** set `THREAD_PRIORITY_ABOVE_NORMAL` on the FMV video decode and demux worker threads so background CPU load on the PC no longer starves FMV decoding or causes audio/video desync (0% overhead outside CGIs).

### 60+ / Unlocked FPS Interpolation
- **Smooth interpolation during partial room fades (`rm_10C` stairs & similar transitions):** partial room fade-ins/fade-outs (`fade < 245`) now stay smoothly interpolated at 60+ / unlocked FPS while redrawing the game's native 2D screen fade (`CV_SCENE_FN_FADE`) on rebuilt frames so there is no flicker. Full-black screens (`fade >= 245`) remain native to keep model swaps and cutscene-skip transitions hidden.

### Menus & Cutscene Skip
- **`OPTION` → `GAME RESET` dialog mouse support:** added full mouse hover, click, and right-click cancel support for the blue `GAME RESET` Yes/No confirmation box.
- **`GAME RESET` brightness fix after Load State:** fixed an issue where loading a Save State from the Title Screen left `GAME RESET` visually dimmed in the in-game `OPTION` menu even though it worked; it now lights up normally in gameplay while remaining properly disabled on the Title Screen.
- **Additional `rm_00F` cutscene skip (`CV_SKIP_ALL_CUTSCENES`):** added support for an additional unskippable script variant in `rm_00F v0` across EU, US, and JP.

### Everything else preserved
- Built on top of all **v3.0.3.2** improvements across **European, American, and Japanese** versions.
- Saves, settings, included skins, and Speedrun Ghost recordings are kept.

### How to update
Open the launcher and accept the update, or download `CodeVeronica-PC-v3.0.3.3.zip` and extract it over the old folder. **Veronica PKG Extractor** is a separate, optional ZIP for those who still need to extract the game from their own PKG.

---

## Português (Brasil)

### Otimização de CGIs / FMVs e Sincronia de Áudio/Vídeo
- **Cópia direta de planos YUV420P (`cv_ffmpeg.c`):** eliminado o `sws_scale` desnecessário quando o FFmpeg já decodifica a CGI em `YUV420P`, copiando os planos Y/U/V direto para a RAM do jogo com menos uso de CPU (mantendo `SWS_FAST_BILINEAR` como fallback se formato/tamanho variar).
- **Prioridade protegida nas threads de vídeo (`cellVdec.c` / `cellDmux.c`):** threads de decodificação e demux das CGIs agora rodam em `THREAD_PRIORITY_ABOVE_NORMAL`, evitando que tarefas em segundo plano no PC causem travamentos ou dessincronia entre áudio e vídeo (0% de impacto fora das CGIs).

### Interpolação em 60+ / FPS Desbloqueado
- **Interpolação suave em fades parciais (escada da `rm_10C` e transições parecidas):** fades parciais de entrada/saída (`fade < 245`) agora continuam interpolando liso em 60+ / FPS desbloqueado, redesenhando o overlay de fade 2D nativo do jogo (`CV_SCENE_FN_FADE`) nos frames intermediários para não piscar. Telas 100% pretas (`fade >= 245`) continuam nativas para proteger trocas de modelo e skips.

### Menus e Cutscene Skip
- **Mouse na caixa de confirmação do `GAME RESET` (`OPTION`):** suporte completo a hover, clique esquerdo para confirmar e botão direito para cancelar na caixinha azul de Sim/Não.
- **Brilho do `GAME RESET` após carregar Save State:** corrigido o bug em que carregar um Save State a partir da tela de título deixava o texto `GAME RESET` apagado no menu `OPTION` durante a gameplay; agora ele aparece claro normalmente em jogo e continua desativado na tela de título.
- **Novo skip de cutscene na `rm_00F` (`CV_SKIP_ALL_CUTSCENES`):** adicionado suporte a mais um trecho de script não pulável em `rm_00F v0` nas versões EU, US e JP.

### O resto continua igual
- Feito em cima de todas as correções da **v3.0.3.2** nas versões **europeia, americana e japonesa**.
- Saves, configurações, skins incluídas e gravações do Ghost são mantidos.

### Como atualizar
Abra o launcher e aceite a atualização, ou baixe `CodeVeronica-PC-v3.0.3.3.zip` e extraia por cima da pasta antiga. O **Veronica PKG Extractor** é um ZIP separado e opcional para quem ainda precisa extrair o jogo do seu próprio PKG.

---

## Español

### Optimización de CGIs / FMVs y Sincronía A/V
- **Copia directa YUV420P (`cv_ffmpeg.c`)** sin `sws_scale` innecesario y prioridad `THREAD_PRIORITY_ABOVE_NORMAL` en los hilos de decodificación/demux (`cellVdec.c` / `cellDmux.c`) para evitar desincronización de audio/vídeo bajo carga de CPU.

### Interpolación 60+ FPS, Menús y Cutscene Skip
- **Interpolación suave en fundidos parciales (escalera de `rm_10C`):** mantiene 60+ FPS redibujando el fundido 2D nativo (`CV_SCENE_FN_FADE`) sin parpadeos y conservando la protección en pantallas 100% negras (`fade >= 245`).
- **`OPTION` → `GAME RESET`:** soporte completo de ratón en el diálogo azul Sí/No y corrección del brillo tras cargar un Save State desde la pantalla de título.
- **Skip adicional en `rm_00F v0`** (`CV_SKIP_ALL_CUTSCENES`) en EU, US y JP.

### Cómo actualizar
Abre el launcher y acepta la actualización, o descarga `CodeVeronica-PC-v3.0.3.3.zip` y extráelo sobre la carpeta anterior. **Veronica PKG Extractor** es un ZIP separado y opcional para quienes aún necesiten extraer el juego desde su propio PKG.
