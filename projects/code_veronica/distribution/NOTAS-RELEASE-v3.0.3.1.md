# Code Veronica PC v3.0.3.1

**Unlocked-FPS timer & cutscene fixes, Gamma setting, RE1/RE0-style Modern Controls, Right-Stick Quick Turn & manual Elevator Skip / Correções de tempo e cutscenes em FPS alto, Gama, Controles Modernos estilo RE1/RE0, Quick Turn no analógico direito e skip manual de elevadores**

## English

### High-FPS & Unlocked-FPS Fixes
- **Steve Trap 1-minute rescue timer fixed:** the rescue countdown (`system + 0x8B4`) previously ran per drawn frame instead of at 30 Hz, causing the slower cutscene and S-Rank point loss on 60+ / unlocked FPS. It is now locked to exact 30 Hz across all framerates.
- **Alfred's palace sniper cutscene early fade-out fixed:** the PS3 HD port's hardcoded fade-out counter (`obj + 0x15B4`) ran per drawn frame and faded the screen to black while Alfred was still speaking on 60+ / unlocked FPS. Both PS3 HD cutscene fade counters are now paced strictly at 30 Hz.
- **All main game & S-Rank timers verified:** In-Game Time (`system + 0x8B0`), self-destruct countdown, and Battle Game clock all run at exact 30 Hz regardless of FPS cap.

### Controls & Gameplay
- **Modern Controls — D-Pad stays Tank Controls:** matching RE1 HD and RE0 HD, enabling Modern Controls now converts only the Left Analog Stick (and WASD) to camera-relative movement while keeping the controller D-Pad as classic tank controls at all times.
- **Right Analog Stick Quick Turn (180°):** flicking the Right Analog Stick in any direction performs a 180° Quick Turn out of the box on Xbox, PlayStation (DS4/DualSense), and Nintendo Switch controllers (works in both Tank and Modern modes, yielding automatically when Quick Select is active). On keyboard, `X` is now pre-configured as the default key for Right Stick Down (Quick Turn) and can be remapped freely.
- **Manual Elevator & Submarine Skip (Select):** elevator and submarine skips now trigger only when you press the cutscene-skip button (**Select**), letting you watch rides normally or skip them on demand.
- **Gulp Worm boss fight protection (`rm_717`):** the cave elevator skip is disabled while the Gulp Worm boss is alive, preventing accidental or unintended skipping of the boss fight. After defeating the Gulp Worm, the cave elevator skips cleanly in two independent steps (arrival and ride).

### Graphics & UI
- **Gamma setting in RECOMP SETTINGS → Graphics:** added a true power-law **Gamma** control (`0.50` to `2.50`, default `1.00`) alongside Brightness, Contrast, and Saturation — brightening dark areas and midtones without washing out pure blacks, with zero extra GPU passes under FXAA/SMAA. Saved to `cv_launcher.ini` and reset by *Reset colors*.
- **Smoother color slider adjustment:** tapping Left/Right on Brightness, Contrast, Gamma, and Saturation always steps 1 by 1; holding for 2+ seconds smoothly accelerates.

### Everything else preserved
- Built on top of all **v3.0.3** performance and frame-pacing optimizations across **European, American, and Japanese** versions.
- Saves, settings, included skins, and Speedrun Ghost recordings are kept.

### How to update
Open the launcher and accept the update, or download `CodeVeronica-PC-v3.0.3.1.zip` and extract it over the old folder. **Veronica PKG Extractor** is a separate, optional ZIP for those who still need to extract the game from their own PKG.

---

## Português (Brasil)

### Correções em 60+ FPS e FPS Desbloqueado
- **Cronômetro da armadilha do Steve corrigido:** o timer de 1 minuto para salvar o Steve (`system + 0x8B4`) corria por frame desenhado em vez de 30 Hz, fazendo a armadilha acabar rápido demais em FPS alto/desbloqueado e tirando pontos de Rank S. Agora roda cravado em 30 Hz em qualquer taxa de quadros.
- **Cutscene do Alfred no palácio corrigida:** o contador de fade-out do port de PS3 HD (`obj + 0x15B4`) corria por frame desenhado e escurecia a tela antes da hora enquanto o Alfred ainda falava em 60+ / desbloqueado. Os dois contadores de fade de cutscene do port de PS3 agora estão travados em 30 Hz exatos.
- **Tempos do jogo e Rank S verificados:** tempo total de jogo (IGT), contagem regressiva de autodestruição e Battle Game rodam todos em 30 Hz exatos em qualquer FPS.

### Controles e Jogabilidade
- **Controles Modernos com D-Pad Tanque:** igual ao RE1 HD e RE0 HD, com os Controles Modernos ligados apenas o analógico esquerdo (e WASD) usa movimento moderno, enquanto o **D-Pad do controle continua sempre como controle tanque**.
- **Quick Turn (giro 180°) no Analógico Direito:** dar um toque no analógico direito em qualquer direção faz o giro rápido de 180° pronto de fábrica em controles Xbox, PlayStation (DS4/DualSense) e Nintendo Switch (funciona tanto no modo Tanque quanto no Moderno, sem conflitar com o Quick Select). No teclado, a tecla **`X`** já vem pré-configurada por padrão para o Quick Turn (remapeável livremente).
- **Pulo manual nos elevadores e submarino (Select):** os skips de elevador e submarino agora só disparam quando você aperta o botão de pular cutscene (**Select**), permitindo assistir a cena normalmente ou pular quando quiser.
- **Proteção da luta contra o Gulp Worm (`rm_717`):** o skip do elevador da caverna do Chris fica desativado enquanto o verme estiver vivo, impedindo pular a luta do chefe. Após derrotar o verme, o elevador pula certinho em duas etapas separadas (chegada e subida).

### Gráficos e Interface
- **Ajuste de Gama no RECOMP SETTINGS → Gráficos:** adicionada a opção **Gama** (`0.50` a `2.50`, padrão `1.00`) junto de Brilho, Contraste e Saturação — clareando sombras e meios-tons sem lavar o preto em cinza e sem perda de performance com FXAA/SMAA. Salva automaticamente no `cv_launcher.ini` e reseta em *Restaurar cores*.
- **Ajuste mais preciso nas barras de cor:** toques individuais em Brilho, Contraste, Gama e Saturação sempre avançam 1 por 1; segurar por 2 segundos acelera suavemente.

### O resto continua igual
- Feito em cima de todas as otimizações de desempenho e frame pacing da **v3.0.3** nas versões **europeia, americana e japonesa**.
- Saves, configurações, skins incluídas e gravações do Ghost são mantidos.

### Como atualizar
Abra o launcher e aceite a atualização, ou baixe `CodeVeronica-PC-v3.0.3.1.zip` e extraia por cima da pasta antiga. O **Veronica PKG Extractor** é um ZIP separado e opcional para quem ainda precisa extrair o jogo do seu próprio PKG.

---

## Español

### Correcciones en 60+ FPS y FPS Desbloqueado
- **Temporizador de la trampa de Steve corregido:** el temporizador de 1 minuto (`system + 0x8B4`) avanzaba por fotograma dibujado en lugar de a 30 Hz, agotándose demasiado rápido con FPS desbloqueado. Ahora está fijado a 30 Hz exactos en cualquier tasa de fotogramas.
- **Cinemática de Alfred en el palacio corregida:** el contador de fundido a negro del port de PS3 HD (`obj + 0x15B4`) avanzaba por fotograma dibujado y oscurecía la pantalla antes de tiempo en 60+ / FPS desbloqueado. Ambos contadores de fundido de cinemáticas ahora están fijados a 30 Hz exactos.

### Controles y Jugabilidad
- **Controles Modernos con cruceta (D-Pad) tipo tanque:** igual que en RE1 HD y RE0 HD, al activar Controles Modernos solo el stick izquierdo (y WASD) se mueve respecto a la cámara, mientras la cruceta mantiene siempre los controles de tanque.
- **Giro rápido (180°) con el stick derecho:** mover el stick derecho en cualquier dirección realiza el giro rápido de 180° en mandos de Xbox, PlayStation y Nintendo Switch (en modo Tanque y Moderno). En teclado, **`X`** viene preconfigurada por defecto para el giro rápido.
- **Salto manual de ascensores y submarino (Select):** ahora solo se saltan al pulsar **Select**, y el ascensor de la cueva de Chris (`rm_717`) permanece bloqueado mientras el Gulp Worm siga con vida.

### Gráficos e Interfaz
- **Ajuste de Gama en RECOMP SETTINGS → Gráficos:** nuevo control de **Gama** (`0.50` a `2.50`, por defecto `1.00`) junto a Brillo, Contraste y Saturación, sin pérdida de rendimiento y con aceleración suave al mantener pulsado 2 segundos.

### Cómo actualizar
Abre el launcher y acepta la actualización, o descarga `CodeVeronica-PC-v3.0.3.1.zip` y extráelo sobre la carpeta anterior. **Veronica PKG Extractor** es un ZIP separado y opcional para quienes aún necesiten extraer el juego desde su propio PKG.
