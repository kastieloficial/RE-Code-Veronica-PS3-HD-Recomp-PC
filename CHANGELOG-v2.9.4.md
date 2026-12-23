# CodeVeronica-PC v2.9.4

## English

### Bug Fix
- **Speedrun Ghost — Timer now pauses properly while the game is paused:**
  - Fixed an issue where moving the mouse over the game window, dragging the Ghost splits panel, or adjusting Ghost appearance sliders (opacity/size) in the launcher while paused (`F1`, focus-pause, or port modals) caused the Ghost's **Total Time / Room Time** (`LRT`) to keep ticking and recording idle samples.
  - The Ghost timer now checks the port's pause state (`cv_focus_pause_active()`) as well as in-game pause (`IGT` stalled), freezing cleanly on pause and resuming seamlessly from the exact millisecond on unpause.
  - Live visual adjustments (dragging the panel, changing opacity/size/trail) still preview immediately while paused without affecting the timer.

---

## Português (Brasil)

### Correção
- **Speedrun Ghost — Cronômetro agora pausa corretamente com o jogo pausado:**
  - Corrigido o bug em que mover o mouse na janela do jogo, arrastar o painel do Ghost ou ajustar os sliders (opacidade/tamanho) no launcher com o jogo pausado (`F1`, pausa ao perder foco ou janelas do port) fazia o **Tempo Total / Tempo da Sala** (`LRT`) continuar rodando.
  - O cronômetro do Ghost agora respeita o estado de pausa do port (`cv_focus_pause_active()`) e também a pausa interna do jogo (`IGT` parado), congelando na hora ao pausar e retomando exatamente do mesmo milissegundo ao despausar.
  - Ajustes visuais ao vivo (arrastar o painel, mudar opacidade/tamanho/rastro) continuam atualizando na tela mesmo pausado, sem avançar o relógio.

---

## Español

### Corrección
- **Speedrun Ghost — El cronómetro ahora se pausa correctamente cuando el juego está pausado:**
  - Se corrigió un problema donde mover el ratón sobre la ventana del juego, arrastrar el panel del Ghost o ajustar la opacidad/tamaño en el launcher mientras el juego estaba pausado (`F1`, pausa al perder el foco o ventanas del port) hacía que el **Tiempo Total / Tiempo de Sala** (`LRT`) siguiera avanzando.
  - El cronómetro del Ghost ahora respeta tanto la pausa del port como la pausa interna del juego, congelándose al pausar y reanudando exactamente desde el mismo milisegundo al quitar la pausa.
