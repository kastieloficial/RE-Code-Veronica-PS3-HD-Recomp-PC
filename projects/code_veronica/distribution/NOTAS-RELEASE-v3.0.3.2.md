# Code Veronica PC v3.0.3.2

**Full Mouse Support in Menus, Battle Game 1st-Person 60+ FPS, Frame-0 Hold-to-Open Doors & Title Screen Status Box / Suporte completo ao mouse nos menus, Battle Game 1ª Pessoa em 60+ FPS, Segurar Confirmar em portas sem atraso e painel de status na tela de título**

## English

### Mouse Support Across All Menus
- **Title Screen & Main Menus:** full mouse hover and click support on `PRESS START`, Main Menu (`LOAD GAME`..`CREDITS`), `MODE SELECT` (`NORMAL` / `EASY` / `VERY EASY`), `APPEARANCE / SKINS`, and `RECOMP SETTINGS` (tabs, rows, `<`/`>` steppers with hold acceleration, live slider dragging, cards, and right-click Back).
- **OPTION Menu & Sub-screens:** full mouse support across all `OPTION` rows (including `VIBRATION ON/OFF`), `MONITOR TUNING` (click to exit), and `SCREEN SETTINGS` (smooth drag on the `- ... +` gauge + `EXIT` hover/click + right-click back).
- **Battle Game Select (`rm_532`):** click the green `<`/`>` arrows or character card in `PLAYER SELECT`, hover and click `THIRD PERSON` / `FIRST PERSON` in `VIEW SELECT`, and right-click to go back.
- **HOW TO PLAY & CREDITS:** click the top-left/top-right green arrows to flip pages (`1/6`..`6/6`) and right-click to return to the title screen; right-click during `CREDITS` sends `SELECT` to skip back to the title menu.
- **HOW TO PLAY high-FPS page-skip fix:** fixed a bug where a single Left/Right tap at 60+ / unlocked FPS jumped straight from page 1 to page 6.
- **All Blue System & Ending Dialogs:** mouse hover, click, and right-click cancel work on autosave notices (`OK`), PSN/difficulty prompts (`Yes`/`No`), and the Ending `CONGRATULATIONS!!` rank screen and its post-game dialogs.

### Battle Game First-Person Mode
- **60+ / Unlocked FPS interpolation enabled:** Battle Game First-Person mode now runs smoothly interpolated at 60+ / unlocked FPS instead of feeling locked to 30 FPS.
- **Claire's hair/head clipping fix:** synchronized first-person camera capture with interpolated player poses so Claire's head/hair no longer clips into view when running at 60+ FPS.
- **Modern Controls auto-disabled in 1st-Person:** camera-relative Modern Controls are automatically disabled during Battle Game First-Person mode so first-person movement stays natural.

### Gameplay & Speedrun QoL
- **Hold Confirm to Open Doors (`CV_HOLD_DOOR`) — zero-delay & stairs fix:**
  - Eliminated the 2–3 frame release-and-repress delay and the 8-frame retry lockout by generating the trigger edge directly inside `cv_controls_previous()` on the exact same 30 Hz tick (matching frame-perfect 30 Hz mashing), while keeping all double-load, locked-door, and room-entry protections intact.
  - Fixed the stairs-to-door issue where releasing and holding Confirm before a stair animation finished left the character standing in front of the door.
- **Title Screen Active Settings & Cheats Box:** compact dark translucent status box in the bottom-right corner of the title screen (above the shader preloader toast), showing the configured FPS target (`FPS: 30` / `60` / `120` / `240` / `UNLOCKED`), active gameplay patches, and a separate red `CHEATS` section whenever any cheat is enabled — updates live and follows the launcher language (Portuguese / English).
- **In-game Skins & `RECOMP SETTINGS` language sync:** the title screen Skins button, Skins panel, and `RECOMP SETTINGS` menu now follow the launcher's selected language automatically across EU, US, and JP.

### Everything else preserved
- Built on top of all **v3.0.3.1** fixes across **European, American, and Japanese** versions.
- Saves, settings, included skins, and Speedrun Ghost recordings are kept.

### How to update
Open the launcher and accept the update, or download `CodeVeronica-PC-v3.0.3.2.zip` and extract it over the old folder. **Veronica PKG Extractor** is a separate, optional ZIP for those who still need to extract the game from their own PKG.

---

## Português (Brasil)

### Suporte Completo ao Mouse nos Menus
- **Tela de Título e Menus Principais:** suporte completo ao mouse em `PRESS START`, Menu Principal (`LOAD GAME`..`CREDITS`), `MODE SELECT` (`NORMAL` / `EASY` / `VERY EASY`), `APARÊNCIA / SKINS` e `RECOMP SETTINGS` (abas, linhas, setas `<`/`>` com aceleração ao segurar, arrastar barras douradas ao vivo, cards e botão direito para voltar).
- **Menu `OPTION` e Subtelas:** clique e hover em todas as opções (incluindo `VIBRATION ON/OFF`), `MONITOR TUNING` (clique para sair) e `SCREEN SETTINGS` (arraste suave na barra `- ... +`, clique em `EXIT` e botão direito para voltar).
- **Seleção do Battle Game (`rm_532`):** clique nas setinhas verdes `<`/`>` e no personagem em `PLAYER SELECT`, passe o mouse e clique em `THIRD PERSON` / `FIRST PERSON` em `VIEW SELECT`, e botão direito para voltar.
- **HOW TO PLAY e CREDITS:** clique nas setas verdes do topo para trocar as páginas (`1/6`..`6/6`) e botão direito para sair; nos `CREDITS`, o botão direito envia `SELECT` para pular e voltar ao menu.
- **Correção das páginas do HOW TO PLAY em FPS alto:** corrigido o bug em que um único toque no teclado/controle em 60+ / FPS desbloqueado pulava direto da página 1 para a página 6.
- **Avisos Azuis do Sistema e Final do Jogo:** suporte completo ao mouse (hover, clique e botão direito) nos avisos de autosave (`OK`), avisos da PSN ao iniciar/escolher dificuldade (`Sim`/`Não`) e na tela final `CONGRATULATIONS!!` com seus diálogos.

### Battle Game em Primeira Pessoa
- **Interpolação em 60+ / FPS desbloqueado ativada:** o modo Battle Game em primeira pessoa agora roda suave em 60+ / FPS desbloqueado em vez de parecer travado em 30 FPS.
- **Correção do cabelo/cabeça da Claire:** sincronizada a captura da câmera em primeira pessoa com a pose interpolada para que a cabeça/cabelo da Claire não apareça na frente da câmera ao correr.
- **Controles Modernos desativados automaticamente em 1ª pessoa:** evita conflito com a movimentação em primeira pessoa do Battle Game.

### Jogabilidade, Speedrun e Interface
- **Segurar Ação para abrir portas (`CV_HOLD_DOOR`) — 0 frames de atraso e correção nas escadas:**
  - Eliminado o atraso de 2–3 frames e a trava de 8 frames nas portas: a borda de aperto agora é gerada direto em `cv_controls_previous()` no **mesmo tick de 30 Hz** (equivalente a *mashing* frame-perfect em 30 Hz), mantendo intactas todas as proteções contra *double-load*, portas trancadas e reentrada na sala.
  - Corrigido o bug ao subir escadas em que soltar e segurar Confirmar antes da animação terminar impedia de abrir a porta no topo.
- **Caixinha de status na tela de título:** painel discreto no canto inferior direito (acima do aviso de *Carregando shaders*), exibindo o FPS configurado (`FPS: 30` / `60` / `120` / `240` / `ILIMITADO`), os patches de gameplay ativos e uma seção separada em vermelho para `CHEATS` quando ligados — atualiza em tempo real em Português e Inglês conforme o idioma do launcher.
- **Sincronização de idioma nas Skins e `RECOMP SETTINGS`:** o botão de Skins, o painel de Aparência e o menu `RECOMP SETTINGS` agora acompanham automaticamente o idioma selecionado no launcher em EU, US e JP.

### O resto continua igual
- Feito em cima de todas as correções da **v3.0.3.1** nas versões **europeia, americana e japonesa**.
- Saves, configurações, skins incluídas e gravações do Ghost são mantidos.

### Como atualizar
Abra o launcher e aceite a atualização, ou baixe `CodeVeronica-PC-v3.0.3.2.zip` e extraia por cima da pasta antiga. O **Veronica PKG Extractor** é um ZIP separado e opcional para quem ainda precisa extrair o jogo do seu próprio PKG.

---

## Español

### Soporte Completo de Ratón en Todos los Menús
- **Pantalla de título, `OPTION`, `RECOMP SETTINGS`, `Battle Game` (`rm_532`), `HOW TO PLAY`, `CREDITS` y diálogos azules:** navegación con ratón, arrastre suave de barras (`SCREEN SETTINGS` y `RECOMP SETTINGS`), clic derecho para volver (y `SELECT` en `CREDITS`) y corrección del salto de páginas 1→6 en `HOW TO PLAY` a FPS altos.

### Battle Game en Primera Persona
- **60+ / FPS desbloqueado activado**, corrección del cabello/cabeza de Claire al correr y desactivación automática de Controles Modernos en primera persona.

### Jugabilidad e Interfaz
- **Mantener Confirmar para abrir puertas (`CV_HOLD_DOOR`) sin retraso:** generación en el mismo tick de 30 Hz (0 fotogramas de retraso) y corrección al subir escaleras hacia una puerta.
- **Cuadro de estado en la pantalla de título:** muestra el objetivo de FPS, los parches activos y los cheats activos (en rojo) en la esquina inferior derecha, además de sincronizar el idioma del panel de Skins y `RECOMP SETTINGS` con el launcher.

### Cómo actualizar
Abre el launcher y acepta la actualización, o descarga `CodeVeronica-PC-v3.0.3.2.zip` y extráelo sobre la carpeta anterior. **Veronica PKG Extractor** es un ZIP separado y opcional para quienes aún necesiten extraer el juego desde su propio PKG.
