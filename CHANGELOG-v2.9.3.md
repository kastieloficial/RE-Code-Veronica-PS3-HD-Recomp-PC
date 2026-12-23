# Code Veronica PC — v2.9.3

![Novas Skins v2.9.3](https://raw.githubusercontent.com/kastieloficial/RE-Code-Veronica-PS3-HD-Recomp-PC/code-veronica/docs/release-images/skins-v2.9.3.jpg)

## Português (PT-BR)

### Novidades — Skins & Aparência
- **Atalho direto na tela de título (`APARÊNCIA / SKINS`):** novo botão compacto no canto inferior direito da tela de título (clique com o mouse, tecla `Tab` sozinha — protegido contra `Alt+Tab` — ou `Y` / `△` no controle) que abre direto o painel de Aparência/Skins com prévia 3D, mantendo também a aba dentro de `OPTIONS → RECOMP SETTINGS`.
- **9 skins inclusas e renovadas (incluindo Natal!):**
  - **Claire:** Fantasia de Natal *(nova)*, Halloween *(retocada)*, Agente Secreto *(retocada)*, Kill Bill *(retocada)* e Traje Listrado.
  - **Chris:** Fantasia de Natal *(nova)*, Halloween *(retocada)*, Agente Secreto e Smoking.
  - **Atualização automática limpa:** quem atualizar de uma versão anterior recebe as skins corrigidas/novas automaticamente e tem as 4 skins antigas retiradas removidas (preservando qualquer skin editada ou criada pelo próprio jogador).
- **Texturas HD 2048×2048 para peças de skins** (com fallback automático para 512×512) e **roupa original nas cutscenes** nas 7 skins novas (evitando borrados em modelos de cena).
- **Preparação em segundo plano (sem travada na primeira troca):** as skins são preparadas com prioridade baixa ao abrir o jogo; a primeira troca caiu de ~5,4 s para ~0,15 s.
- **Correção de mistura de texturas com 5+ skins:** cada skin agora gera seu próprio arquivo `cvskin_xxxxxxxx.arc` com nomes únicos no cache, eliminando qualquer mistura de texturas entre skins.
- **Roupa salva no Save State (F7):** salvar pelo F7 agora guarda a roupa/skin de Claire, Chris e Steve nos bytes livres do cabeçalho (100% compatível com saves antigos).
- **Lista de personagens mais limpa:** removidos os 26 zumbis da lista de Aparência (permanecem Claire original/alternativa, Chris, Steve, Wesker, Alexia 1ª forma/humana, Alfred normal/ferido, Rodrigo e todas as skins).
- **Proteção contra skins quebradas / pastas em japonês:** uma skin com erro nunca fecha o jogo nem esconde as demais.

### Novidades — Speedrun Ghost 3D (Reformulado)
- **Visual novo e muito mais leve:** 3 estilos de boneco (**Linhas**, **Holograma** e **Clássico**), 3 estilos de trilha no chão (**Linha fina**, **Faixa** e **Pegadas à frente**), opacidade própria do fantasma (10%–100%), tamanho (50%–200%) e opacidade (0%–100%) próprios do painel de tempos — painel redesenhado com cache de glifos (~0,08 ms/frame em vez de ~2 ms).
- **Painel estilo LiveSplit:** a sala atual agora fica destacada em azul na tabela de splits, mostrando o tempo alvo da porta e contando o atraso `+X.XX` ao vivo em vermelho quando você passa do tempo do fantasma.
- **Dois modos claros:** **"Não me espera"** (padrão — corrida contínua sala após sala, mantendo distância real tanto na frente quanto atrás) e **"Me espera em cada sala"**.
- **Atalhos aprimorados (13 idiomas):** `F3` agora apenas oculta/mostra sem parar a gravação; nova tecla `=` desativa completamente sem gravar; `F4` alterna Melhor/Última; `F11` regrava com segurança (só troca ao cruzar a porta, aperta de novo para cancelar).
- **Trechos contínuos e última sala:** gravação sincronizada com `F7` (não confunde mais load de save com porta), suporte à troca de personagem sem quebrar a run e gravação da última sala na tela de ranking.

### Melhorias de Desempenho, Cutscene Skip e Launcher
- **+810 novos pipelines pré-carregados (`pipelines-seed.list`):** subiu de 7.982 para **8.792 pipelines** prontos na inicialização, reduzindo engasgadas de compilação de shaders em DXC e FXC.
- **Log de execução (`run-log.txt`) muito mais leve:** silenciado o spam de rotina por frame/sala (evitando disputa de I/O entre threads), mantendo 100% dos logs de erro, crash, GPU, shaders e suporte.
- **Pular cutscenes aprimorado para rotas alternativas:** corrigidos casos em que cutscenes não pulavam dependendo da porta/variante de entrada (`rm_005` escada da prisão, `rm_603`, `rm_604`, `rm_605` Antártida) e adicionado skip para `rm_9030` (corredor das mariposas com Chris).
- **Launcher mais confortável:** barra de rolagem mais larga e fácil de clicar; rolar com a rodinha do mouse não altera mais os sliders/barrinhas acidentalmente (somente clicando e arrastando); botão "Limpar todas as gravações" do Ghost agora limpa todos os arquivos de trecho por completo.

---

## English

### Highlights — Skins & Appearance
- **Title-screen quick shortcut (`APPEARANCE / SKINS`):** compact button at the bottom-right corner of the title screen (mouse click, bare `Tab` — protected against `Alt+Tab` — or `Y` / `△` on controller) that opens the Appearance / Skins panel directly with 3D preview, while keeping the tab inside `OPTIONS → RECOMP SETTINGS`.
- **9 included skins (with new Christmas outfits!):**
  - **Claire:** Christmas Outfit *(new)*, Halloween *(refined)*, Secret Agent *(refined)*, Kill Bill *(refined)*, and Pinstripe Suit.
  - **Chris:** Christmas Outfit *(new)*, Halloween *(refined)*, Secret Agent, and Tuxedo.
  - **Clean automatic update:** existing installs automatically update to the refreshed skins and retire the 4 removed ones (without touching any custom or user-edited skins).
- **2048×2048 HD piece textures** (with automatic 512×512 fallback), **original outfit in cutscenes** for the 7 new skins, **background skin preparation** (first swap reduced from ~5.4 s to ~0.15 s), **unique per-skin archive names** (`cvskin_xxxxxxxx.arc`) fixing texture mix-ups with 5+ skins, **outfit saved in F7 Save States** (backwards-compatible), and removal of the 26 unused zombie entries from the character list.

### Highlights — Speedrun Ghost 3D (Overhauled)
- **New lightweight visuals:** 3 figure styles (Lines, Hologram, Classic), 3 trail styles (Thin line, Band, Footsteps ahead), dedicated ghost & panel opacity/scale sliders, and glyph-cached panel rendering (~0.08 ms/frame).
- **LiveSplit-style current split highlight:** active room highlighted in blue with target door time and live red `+X.XX` delay once past the ghost's door time.
- **Refined controls & stretches (13 languages):** `F3` hides/shows while still recording, new `=` key disables completely, safe `F11` re-record, F7 load synchronization, character-switch continuity, and final-room recording at the rank screen.

### Performance, Cutscene Skip & Launcher
- **+810 preloaded shader pipelines (`pipelines-seed.list`):** expanded from 7,982 to **8,792** pipelines to reduce runtime shader stutters on both DXC and FXC.
- **Cleaner `run-log.txt`:** silenced per-frame/per-room routine log spam in distribution builds to reduce cross-thread I/O contention while preserving all error, crash, GPU, shader, and support diagnostics.
- **Cutscene skip route coverage:** fixed variant/door-dependent skips in `rm_005`, `rm_603`, `rm_604`, and `rm_605`, and added skip support for `rm_9030`.
- **Launcher QoL:** wider scrollbar, mouse wheel no longer hijacks sliders while scrolling pages, and "Clear all recordings" now cleans all Ghost stretch files completely.
