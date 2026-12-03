# v2.4.8 — Hold Action polish (fixes camera micro-stutter, edge retries, and stairs-to-door transitions) / Polimento do Segurar Ação (corrige engasgo na câmera, retry na borda e transição escada→porta)

## English

**Hold Action to open doors (`CV_HOLD_DOOR`) — smoothness & reliability improvements**
- **Fixed camera/movement micro-stutter while holding Action:** `hold_door_open_tick()` previously called `VirtualQuery()` (`mapped()`) on every AOT entry each frame while Action was held, causing noticeable camera/movement hiccups in rooms with many triggers. The room AOT table mapping is now cached once per room, eliminating the stutter completely.
- **Fixed stairs-to-door transitions while holding Action:** climbing or descending stairs while continuing to hold the same Action press previously failed to open the door at the top/bottom until Action was released and pressed again (the game keeps flag `f74 & 0x0100` latched while Action stays held after stairs). Holding Action through stairs now opens the next door seamlessly without releasing the button.
- **Improved reliability on door trigger edges:** if the character barely grazed the outer edge of a door trigger while running and the first native pulse did not catch it, a safe ~200 ms retry automatically re-pulses without ever re-triggering entry doors or causing double room loads.

**Optional internal deep diagnostics (`CV_DEEP_DIAG=1`)**
- Off by default (zero overhead in normal gameplay). When explicitly enabled via `CV_DEEP_DIAG=1`, dumps extra shader/SPU context only if a rare `[FP] UNHANDLED opcode` or malformed SPU MFC transfer occurs.

Downloads: extract the complete **CodeVeronica-PC-v2.4.8.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**Abrir portas segurando Ação (`CV_HOLD_DOOR`) — melhorias de fluidez e confiabilidade**
- **Corrigido engasgo na câmera/movimentação ao segurar Ação:** antes, `hold_door_open_tick()` chamava `VirtualQuery()` (`mapped()`) para cada AOT da sala em todo frame enquanto Ação ficava pressionado, causando pequenos engasgos na câmera e na corrida. Agora o mapeamento da tabela de AOTs é cacheado uma única vez por sala, eliminando o engasgo por completo.
- **Corrigida entrada em portas logo após subir/descer escadas segurando Ação:** ao apertar Ação para subir ou descer uma escada e continuar segurando o mesmo botão até a porta seguinte, a porta não abria sem soltar e apertar de novo (o jogo mantinha a flag interna `f74 & 0x0100` travada após a escada). Agora subir/descer escadas segurando Ação já entra na próxima porta de primeira, mantendo 100% seguro contra carregamento duplo de salas.
- **Mais confiabilidade nas bordas das portas:** se o personagem encostar apenas na pontinha da área da porta correndo e o primeiro pulso nativo não pegar, um retry seguro (~200 ms) tenta novamente sem nunca reabrir a porta de entrada nem duplicar carregamento.

**Diagnóstico profundo opcional (`CV_DEEP_DIAG=1`)**
- Desligado por padrão (custo zero no FPS em gameplay normal). Quando ativado manualmente com `CV_DEEP_DIAG=1`, salva dumps extras apenas se ocorrer algum erro raro de shader (`[FP] UNHANDLED opcode`) ou DMA de SPU.

Downloads: extraia o **CodeVeronica-PC-v2.4.8.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
