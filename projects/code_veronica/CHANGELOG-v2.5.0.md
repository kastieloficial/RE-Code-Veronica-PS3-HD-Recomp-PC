# Resident Evil: Code Veronica X HD (PC Recomp) — Registro de Mudanças v2.5.0

Documentação técnica e funcional completa de todas as otimizações, correções de bugs, novos recursos e melhorias de interface implementadas desde a release `v2.4.31`.

---

## 1. Performance, FPS Desbloqueado e Estabilidade

### 1.1 Desbloqueio de FPS e Otimizações de CPU/PPU/RSX
- **FPS Ilimitado e novos limites** (`30`, `60`, `90`, `100`, `120`, `144`, `165`, `180`, `240` e **Ilimitado**), mantendo a lógica original do jogo em 30 Hz com interpolação nativa e compatibilidade total com VSync e AMD FSR 3.1 Frame Generation.
- **Padrão de fábrica atualizado (`v2.5.0`)** para instalações novas em `projects/code_veronica/launcher.cpp`: **FPS Ilimitado** (`s.fps = 9`) + **VSync ligado** (mantendo intactas as configurações de quem já possui `cv_launcher.ini`).
- **Otimizações nativas de rotinas pesadas** (`cv_native_math.cpp`, `cv_native_heavy.cpp`, `rsx_d3d12_backend.c`) reduzindo significativamente o tempo de frame em CPU/PPU e RSX (ganhos expressivos acima de 100–145 FPS nativos sem Frame Generation em hardware intermediário).
- **Trava automática em 60 FPS durante vídeos CGI/FMV** (`libs/codec/cellVdec.c`, `libs/video/rsx_d3d12_backend.c`):
  - Exportado `cellVdec_is_playing()` monitorando `cellVdecOpen` / `cellVdecClose`.
  - Durante a reprodução de qualquer vídeo pré-renderizado (CGI 30 FPS), `rtss_present_limit_wait()` limita automaticamente o `Present()` a **60 FPS** (evitando que o renderizador gire a 300+ FPS e engasgue o decodificador), restaurando o limite escolhido assim que o vídeo termina.

### 1.2 Otimização do Timer (Battle Game / Autodestruição) — +45 FPS
- **Arquivo:** `projects/code_veronica/cv_combat_hud.cpp` (`countdown_quads`).
- **Causa corrigida:** antes, a cada centésimo de segundo (30×/s), criava um `Gdiplus::Bitmap`, carregava fonte `Times New Roman`, desenhava 14 `DrawString` e rasterizava ~20.000 quads na thread de render (~5,7 ms/frame).
- **Solução:** pré-rasterização única dos 12 glifos (`0–9`, `’`, `”`) em `glyph_cache[12]` apenas quando a resolução muda; custo por frame reduzido para **< 0,01 ms** com zero chamadas GDI+.
- **Centralização matemática e altura inteligente:** timer agora centralizado exatamente em `width / 2 - total_w / 2` em resolução nativa 1:1, e quando a **Barra de Vida dos Chefes** está visível no topo (`cv_srt_top_boss_bottom()` em `cv_srt.cpp`), o timer se posiciona automaticamente logo abaixo da barra (`boss_bot - 12 * unit`) sem sobrepor `FASE II` / HP.

### 1.3 Otimização e Nitidez 1:1 do HUD de Combate e Seleção Rápida
- **Arquivo:** `projects/code_veronica/cv_combat_hud.cpp`, `projects/code_veronica/quick_edit_render.cpp.inc`.
- **Cache de glifos da munição (`AmmoGlyphCache`):** pré-rasteriza os dígitos de munição uma única vez por escala, eliminando a criação/varredura de bitmap GDI+ `240×190 × escala` na thread de render a cada disparo.
- **Nitidez 1:1 na resolução da janela/monitor:** removida a trava em `resolution_scale(resolution)` tanto no HUD de Combate quanto na cruz de Seleção Rápida e na caixa *Substituir atalho* — agora permanecem nítidos mesmo com o jogo em 720p/1080p em monitores 1440p/4K.
- **Ícones de tecla e controle na Seleção Rápida:** substituídos os textos simples (`F / △: Editar`, `I / K`, `Enter / ×: Confirmar`) por *keycaps* vetoriais + ícones coloridos de **PlayStation / Xbox / Switch** com detecção automática (`CV_BUTTON_ICONS` ou controle conectado via `pad_phys_poll`).

---

## 2. Correções de Bugs Reportados (GitHub Issues e Testes)

### 2.1 Issue #73 (`uhTrance` — Freeze na porta sala 0080 -> 0090 na versão JP)
- Corrigida falha no tratamento de diretório/arquivos de áudio ausentes ou inacessíveis que travava a transição de sala durante o carregamento.

### 2.2 Issue #75 (`bslenul` — Softlock / travamento ao rolar Aparências rapidamente)
- **Arquivos:** `projects/code_veronica/cv_appearance_menu.cpp`, `cv_appearance_runtime.cpp`, `cv_appearance_menu_preview.h`, `cv_appearance_menu_preview.cpp`.
- **Solução:**
  - Estado adiado (`AppearanceDraft`): rolar `<`/`>` apenas atualiza a seleção e o preview 2D instantaneamente (tanto modelos originais quanto skins customizadas de Claire/Chris); o carregamento real do modelo 3D acontece uma única vez ao confirmar / trocar aba / voltar.
  - Botão **Voltar** nunca fica bloqueado por `cv_appearance::busy()`; timeout reduzido de 15 s para 5 s.
  - Geração de previews `.pv2` faltantes movida para `std::thread` em segundo plano com debounce de 140 ms (protegida por mutex), eliminando travamentos na animação de fundo do menu.

### 2.3 Issue #76 (`eljavito22` — Re-dump de texturas já substituídas)
- **Arquivo:** `libs/video/rsx_texture_pack.c` (`texpack_dump_wanted`).
- Quando a substituição de texturas (`texpack_replace_on()`) está ativa, verifica `texpack_lookup(hash)` (varrendo subpastas até profundidade 16) e ignora o dump de texturas que já possuem substituição instalada.

### 2.4 Bug do Cursor Branco Cortado em Tela Cheia (Windows 11 + AMD MPO / RTSS / Alt+Tab)
- **Arquivo:** `libs/video/rsx_d3d12_backend.c`.
- Substituída a alternância de `ShowCursor(FALSE/TRUE)` por um cursor 32×32 100% transparente (`get_blank_cursor()`), aplicado em `WM_SETCURSOR`, `WM_ACTIVATE`, `WM_SETFOCUS`, `WM_LBUTTONDOWN` e no pump de mensagens. Funciona em AMD, NVIDIA e Intel sem deixar resquício de cursor na tela cheia.

### 2.5 Menu Recomp Config em FPS Ilimitado + Controles na Versão JP
- Corrigido o problema em que opções do menu Recomp Config piscavam/sumiam em FPS ilimitado.
- Unificado o comportamento dos botões de confirmação no menu de opções/Recomp na versão japonesa.

### 2.6 Tela Cheia, Seleção de Monitor e Tecla `Esc` nos Computadores do Jogo
- Seleção de monitor funcionando em tela cheia e janela sem borda, sem queda de FPS em tela cheia e com Alt+Tab estável.
- **Tecla `Esc` nos terminais do jogo** (`projects/code_veronica/cv_terminal_keyboard.h`): ao ativar *"Digitar senhas pelo teclado do PC"*, pressionar **`Esc`** aciona o botão `[ESC]` (col 0, row 1) do terminal para sair do computador do jogo sem conflitar com letras do teclado. Aviso com ícone `[Esc]` adicionado ao card nos 13 idiomas.

---

## 3. Novos Recursos e Melhorias no Launcher (13 Idiomas)

### 3.1 Botão Manual de Pausar / Retomar o Jogo (Teclado + Controle)
- **Arquivos:** `projects/code_veronica/cv_focus_pause.cpp`, `projects/code_veronica/launcher.cpp`.
- Substituído o card antigo de *"Pausar ao perder o foco"* na aba **Jogo** por um card compacto **Pausar / Retomar jogo** configurável simultaneamente para **Teclado** (padrão `F1`) e **Controle** (padrão vazio), com botões `×` para limpar.
- Salvo em `cv_launcher.ini` (`[jogo] pausa_tecla` / `pausa_botao`). Congela gameplay, áudio e timer (LiveSplit) instantaneamente.

### 3.2 Nova Aba `Overlay FPS`, Gráfico de Frame Time e Monitor de `PPU`
- **Arquivos:** `libs/video/rsx_perf_overlay.c`, `projects/code_veronica/launcher.cpp`.
- Criada aba dedicada **Overlay FPS** na barra lateral (ícone vetorial de onda de frame time, 13 idiomas), removendo o overlay e a seção duplicada de **Log do jogo** da aba **Avançado**.
- **Layout fixo em coluna** (removida a opção horizontal).
- **Novo item `PPU`:** monitora a thread `ppu:*` mais ocupada aproveitando o mesmo monitor de threads de `SPU`/`RSX` (custo extra zero).
- **Novo item `Gráfico` (`FRAME TIME`):** gráfico de linha em tempo real estilo MSI Afterburner/RTSS:
  - 240 amostras, espessura de 1 px, escala fixa `0..50 ms`, linha verde-menta com picos âmbar/vermelho.
  - Emitido diretamente como quads leves na GPU (zero GDI por frame, zero impacto no FPS) e acompanha o modo **Só texto** (sem fundo).

### 3.3 Patches ao Vivo (Sem Reiniciar o Jogo)
- **Arquivos:** `projects/code_veronica/cv_test_tools.cpp`, `cv_terminal_keyboard.h`, `cv_fps_experimental.cpp`, `launcher.cpp`, `launcher_i18n.h`.
- Liberadas **5 opções** para ativar/desativar com o jogo aberto (removido *"Reinicie o jogo."* nos 13 idiomas):
  1. Pular animações de elevadores e submarino
  2. Abrir portas segurando o botão de Ação (RE3 Clássico)
  3. Inventário mais rápido
  4. Travar bordas laterais do inventário
  5. Digitar senhas pelo teclado do PC

### 3.4 Melhorias na Aba `SRT — Speedrun Tool`
- **Arquivo:** `projects/code_veronica/launcher.cpp`.
- Título renomeado para **`SRT — Speedrun Tool`**; rótulos mais claros nos 13 idiomas (**Informações do jogo**, **Vida do personagem**, **Inimigos do cenário**).
- **Padrão limpo para instalações novas:** SRT ligado apenas com **Barra de vida dos chefes: No centro, em cima** (demais itens e inimigos do cenário desligados por padrão).
- **Preview interativo fiel em camadas:** a caixinha principal agora acompanha em tempo real a altura real das opções ativas, exibindo cada seção proporcionalmente (com **Chefe** acima de **Inimigos** quando *No painel*) e a faixa de **Barra de vida dos chefes** no topo/rodapé quando centralizada.
