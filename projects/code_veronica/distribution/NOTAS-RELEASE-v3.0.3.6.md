# Code Veronica PC v3.0.3.6

**Hardware-Independent IGT/FRT After 3D Cutscene Skips, Async SRT Kill Counter & Cutscene/Elevator Skip Indicator / IGT/FRT independente da CPU após pulos de cutscenes 3D, Contador de Abates assíncrono no SRT e indicador de pulo de cutscenes e elevadores**

## English

### Speedrun & Timer Accuracy
- **Fixed post-skip IGT / FRT time jump after 3D cutscene skips (`cv_fps_experimental.cpp`):** previously, in 60+ / Unlocked FPS mode with Smooth Animation enabled, when `fast_forward_cutscene_skip` (or `fast_forward_alfred_lift`) finished fast-forwarding a 3D cutscene on the CPU, the next `CV_FN_FRAME_PACE` measured the real-time CPU stall (~0.2–0.6s depending on processor speed) and dumped it straight into the in-game timer (`system+0x8B0`) and `LogicClock` on the first frame movement returned. That stall delta is now discarded on the frame immediately following any single-frame fast-forward skip across **all** 3D cutscenes in the game (European, American, and Japanese versions), eliminating the `+0.4s` timer jump and making IGT / LiveSplit FRT (IGT LRT) completely independent of CPU speed. No changes required to the LiveSplit `.asl` script.

### SRT Overlay & Launcher
- **New Kill Counter in SRT (`cv_srt_data.cpp`, `cv_srt.cpp`, `launcher.cpp`):** added an optional **Kill counter** toggle in the Launcher's SRT tab (translated across all 13 languages) that counts every enemy and boss defeated during a run and resets automatically on New Game / Save Load. Updates run asynchronously on the background SRT worker thread (`THREAD_PRIORITY_BELOW_NORMAL`) with zero frametime spikes.
- **Compact Hits & Kills layout (`cv_srt.cpp`):** **Hits** and **Kills** now share a single compact row aligned directly beneath **Saves / Retries / F.A.S.**, keeping the SRT panel clean and minimal.

### Quality of Life
- **Dynamic Cutscene & Elevator Skip indicator (`cv_cutscene_skip.cpp`, `cv_test_tools.cpp`, `rsx_perf_overlay.c`):** when **Skip All Cutscenes** or **Skip Elevators** is enabled, a compact, cached bottom-right pill appears at the exact moment a 3D cutscene or elevator/submarine ride becomes skippable, displaying either `SELECT` (on controller) or the player's actual configured keyboard key for Select (translated across all 13 languages), with zero gameplay performance impact.

### Everything else preserved
- Built on top of all **v3.0.3.5** improvements across **European, American, and Japanese** versions.
- Saves, settings, included skins, and Speedrun Ghost recordings are kept.

### How to update
Open the launcher and accept the update, or download `CodeVeronica-PC-v3.0.3.6.zip` and extract it over the old folder. **Veronica PKG Extractor** is a separate, optional ZIP for those who still need to extract the game from their own PKG.

---

## Português (Brasil)

### Precisão do Cronômetro e Speedruns
- **Corrigido o salto de IGT / FRT após pular cutscenes 3D (`cv_fps_experimental.cpp`):** antes, no modo 60+ / FPS desbloqueado com Animação Suave ativa, quando `fast_forward_cutscene_skip` (ou `fast_forward_alfred_lift`) terminava de acelerar uma cutscene 3D na CPU, o frame seguinte (`CV_FN_FRAME_PACE`) media o tempo real de processamento da CPU (~0,2–0,6s dependendo do processador) e despejava esse atraso direto no relógio interno do jogo (`system+0x8B0`) e no `LogicClock` no instante em que o controle voltava. Agora esse atraso da CPU é descartado no frame logo após qualquer pulo em **todas** as cutscenes 3D do jogo (versões europeia, americana e japonesa), eliminando o salto de `+0,4s` e tornando o IGT / LiveSplit FRT (IGT LRT) 100% independente da velocidade do PC. Não é necessário alterar nada no arquivo `.asl` do LiveSplit.

### SRT e Launcher
- **Novo Contador de Abates no SRT (`cv_srt_data.cpp`, `cv_srt.cpp`, `launcher.cpp`):** adicionada a opção **Contador de abates** na aba SRT do Launcher (traduzida em todos os 13 idiomas), contando todos os inimigos e chefes eliminados na run e zerando automaticamente em Novo Jogo / Load Save. A atualização roda de forma assíncrona na thread secundária (`THREAD_PRIORITY_BELOW_NORMAL`), sem picos de frametime.
- **Layout compacto de Golpes e Abates (`cv_srt.cpp`):** **Golpes (Hits)** e **Abates (Kills)** agora dividem uma única fileira compacta alinhada diretamente abaixo de **Saves / Retries / F.A.S.**.

### Qualidade de Vida
- **Indicador dinâmico de pulo de Cutscenes e Elevadores (`cv_cutscene_skip.cpp`, `cv_test_tools.cpp`, `rsx_perf_overlay.c`):** quando **Pular todas as cutscenes** ou **Pular elevadores** está ativado, uma notificação compacta em cache aparece no canto inferior direito no momento exato em que a cena 3D ou viagem de elevador/submarino pode ser pulada, exibindo `SELECT` (no controle) ou a tecla exata configurada no teclado (traduzida em todos os 13 idiomas), sem impacto algum na gameplay.

### O resto continua igual
- Feito em cima de todas as correções da **v3.0.3.5** nas versões **europeia, americana e japonesa**.
- Saves, configurações, skins incluídas e gravações do Ghost são mantidos.

### Como atualizar
Abra o launcher e aceite a atualização, ou baixe `CodeVeronica-PC-v3.0.3.6.zip` e extraia por cima da pasta antiga. O **Veronica PKG Extractor** é um ZIP separado e opcional para quem ainda precisa extrair o jogo do seu próprio PKG.

---

## Español

### Precisión del Cronómetro y Speedruns
- **Corregido el salto de IGT / FRT tras saltar cinemáticas 3D (`cv_fps_experimental.cpp`):** el tiempo de espera de la CPU durante el avance rápido de cualquier cinemática 3D (`fast_forward_cutscene_skip` / `fast_forward_alfred_lift`) ya no se suma al reloj interno del juego (`system+0x8B0`) ni a `LogicClock` en el primer fotograma al recuperar el control, haciendo que IGT / LiveSplit FRT sean completamente independientes del procesador.

### SRT y Calidad de Vida
- **Nuevo Contador de Bajas (Kill Counter) en SRT:** cuenta todos los enemigos y jefes eliminados (actualización asíncrona sin picos de frametime, traducido en los 13 idiomas) en una fila compacta junto a **Golpes (Hits)**.
- **Indicador dinámico para saltar cinemáticas 3D y ascensores:** muestra un aviso compacto en la esquina inferior derecha en el instante exacto en que se puede saltar (cuando la opción está activada), adaptando automáticamente el botón entre `SELECT` (mando) y la tecla configurada en teclado.

### Cómo actualizar
Abre el launcher y acepta la actualización, o descarga `CodeVeronica-PC-v3.0.3.6.zip` y extráelo sobre la carpeta anterior. **Veronica PKG Extractor** es un ZIP separado y opcional para quienes aún necesiten extraer el juego desde su propio PKG.
