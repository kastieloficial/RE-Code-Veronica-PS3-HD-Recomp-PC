# CodeVeronica-PC-v2.9.0

## English

### New Features
- **3D Speedrun Ghost (Optional Practice & Route Tool)**:
  - Added a built-in **Speedrun Ghost** under the renamed **Speedrun Tools** launcher tab (completely **OFF by default**, zero CPU/GPU/RAM overhead when disabled, 100% read-only).
  - Records your real 18-joint character skeleton (Claire, Chris, Steve, Wesker) and ground route into lightweight zlib-compressed `.cvghost` files inside `ghosts\`.
  - Displays a sleek translucent 3D hologram silhouette with inner skeleton bones, a smooth burning-fuse route trail behind the ghost, and a static world-locked dashed route line ahead, projected using the exact HD 4×4 View Matrix (`hd_camera + 0x0E0`) with 3D near-plane & 2D screen clipping.
  - **Two modes**:
    - **Full Run (per visit `#1..#N`)**: tracks every room visit separately and syncs the ghost to global Load-Removed Time (LRT) — so the ghost never waits at doors. Auto-resets on Return to Title Screen, Game Over, New Game, or Load Save.
    - **Room Practice (per door)**: starts the ghost alongside you at `0.00s` on room entry for focused single-room grinding.
  - **SRT-Themed LiveSplit Timing Panel (LRT)**: shows real game room codes (`RM-0010`), Best/Last reference, live LRT clock, `+/-` split deltas (Gold/Green/Red), configurable history rows (`0 / 2 / 4 / 6 / 8`), and free mouse-dragging both in-game and live inside the launcher's **Panel Positions** preview.
  - **Customizable Shortcuts**: toggle Ghost (`F3`), switch Best PB / Last run (`F4`), and clear & re-record current room (`F11`) — editable and synced across both the **Speedrun Tools** and **Shortcuts** tabs, plus a safe confirmation dialog for clearing all recordings.

### Launcher & Localization Improvements
- **Graphics Tab Descriptions**: added crisp, pixel-aligned descriptions under Film Filter, Dynamic Shadows, Depth of Field, Remove Cutscene Black Bars, and Frame Generation (FSR 3.1), matching the VSync hint style.
- **Full 13-Language Localization**: localized all new Speedrun Ghost options, in-game LRT panel labels, shortcut descriptions, and Graphics descriptions across all 13 supported launcher languages (`PT, EN, ES, JA, FR, DE, IT, PL, TR, AR, ZH, KO, RU`).
- **Shortcuts Tooltip Fix**: fixed text truncation (`...`) on hover tooltips in the **Shortcuts** tab.

---

## Português (Brasil)

### Novidades
- **Speedrun Ghost 3D (Ferramenta Opcional de Treino e Rota)**:
  - Adicionado o **Speedrun Ghost** na aba renomeada para **Speedrun Tools** no launcher (vem **desligado por padrão**, com zero uso de CPU/GPU/RAM quando desativado e 100% somente leitura).
  - Grava o esqueleto real de 18 juntas do personagem (Claire, Chris, Steve e Wesker) e a rota no chão em arquivos `.cvghost` leves (compactados com zlib) dentro da pasta `ghosts\`.
  - Exibe uma silhueta holográfica 3D translúcida com esqueleto interno, rastro contínuo estilo pavio atrás do fantasma e linha pontilhada fixa à frente, projetados pela matriz 4×4 View oficial do jogo (`hd_camera + 0x0E0`) com recorte 3D/2D para câmeras de corredor.
  - **Dois modos**:
    - **Run completa (por visita `#1..#N`)**: separa cada visita à mesma sala e sincroniza o fantasma no LRT global (o fantasma não espera na porta). Reseta automaticamente ao voltar para a tela de título, morrer, iniciar Novo Jogo ou carregar save.
    - **Treino por sala (por porta)**: o fantasma larga sempre junto com você em `0,00s` para treinar a mesma sala repetidamente.
  - **Painel de Tempos LRT no Visual do SRT**: mostra o código real das salas (`RM-0010`), tempo de referência (Best/Last), cronômetro LRT ao vivo, diferença `+/-` estilo LiveSplit (Dourado/Verde/Vermelho), histórico configurável (`0 / 2 / 4 / 6 / 8`) e arraste livre tanto direto na tela do jogo quanto na prévia **Posição dos painéis** do launcher.
  - **Atalhos Configuráveis**: ativar/desativar Ghost (`F3`), alternar Melhor / Última (`F4`) e apagar e regravar a sala atual (`F11`) — editáveis e sincronizados nas abas **Speedrun Tools** e **Atalhos**, além de confirmação de segurança ao limpar todas as gravações.

### Melhorias no Launcher e Localização
- **Descrições na Aba Gráficos**: adicionadas descrições nítidas e padronizadas embaixo de Granulado de filme, Sombras dinâmicas, Profundidade de campo, Remover faixas pretas das cutscenes e Geração de quadros (FSR 3.1).
- **Localização Completa nos 13 Idiomas**: todas as novas opções do Speedrun Ghost, painel LRT no jogo, atalhos e descrições de Gráficos traduzidos para os 13 idiomas do launcher (`PT, EN, ES, JA, FR, DE, IT, PL, TR, AR, ZH, KO, RU`).
- **Correção nos Tooltips de Atalhos**: corrigido o corte com `...` nas dicas ao passar o mouse na aba **Atalhos**.
