# Otimizações do DirectX 12 (24/12/2026)

Vieram do laboratório (`E:\LAB-CodeVeronica`, versão g17). Agora valem para as **três versões** (europeia, americana e japonesa) e estão guardadas no commit local de 24/12/2026.
Lançadas na v3.0.0. Onde um título diz "só JP" ou "sem commit", era a situação do dia em que foi escrito.
Medições completas e o porquê de cada passo: `E:\LAB-CodeVeronica\LEIA-ME-LABORATORIO.md`.

## O que mudou para quem joga
- Muito mais FPS e perto da metade do trabalho do processador, com a mesma imagem.
- Corrigida a tela preta com queda para 30 FPS em algumas salas (Cargo Bay, rm_9050). O defeito já existia antes.

## Medição
1920 x 1080, SMAA, FPS livre, Ryzen 5 5600X + RX 6700 XT. FPS estável do registro do jogo, uma rodada por versão.

| Cena | Versão 2.9.5 | Esta | Ganho |
|---|---|---|---|
| Beco em chamas | 100 | 279-300 | cerca de +185% |
| Doca do submarino | 105 | 247 | +135% |
| Sala dos zumbis | 127 | 255 | +101% |
| Corredor dos soldados | 125 | 255 | +104% |

Medido de novo em 24/12/2026 com a v3.0.0 pronta (mesmas condições, uma rodada, número da foto):

| Cena | v2.9.5 | v3.0.0 | Ganho |
|---|---|---|---|
| Beco em chamas | 107 | 282 | +164% |
| Doca do submarino | 104 | 255 | +145% |
| Sala dos zumbis | 121 | 278 | +130% |
| Corredor dos soldados | 128 | 261 | +104% |

Com as duas travadas em 60 FPS, no beco, o uso total do processador do PC ficou em 28-35% antes e 22-25% agora (inclui os outros programas abertos).
Imagens lado a lado: `D:\Ferramentas\Comparacao de desempenho`. Elas mostram o número do instante da foto, por isso variam um pouco desta tabela.

## O que mudou no código
| Parte | Arquivos | O que faz |
|---|---|---|
| Fila das SPUs | `runtime/spu/spu_task_pool.h`, `spu_workload.c`, `spu_channels.c`, `launcher.cpp` | Menos tarefas ao mesmo tempo e espera curta e atenta em vez de dormir. O launcher escolhe os números pelo processador |
| Código das SPUs | `spu_helpers.h`, `spu_context.h`, `spu_lift_lean.h`, `tools/cv_spu_fast.py`, `tools/spu_cpu_variant.py` | Caminho rápido em todas as imagens, e também na cópia para processador sem AVX2 |
| Código do jogo (PPU) | `runtime/ppu/ppu_lift_lean.h`, `tools/cv_lift_lean.py`, `tools/cv_appearance_hooks.py`, `src/recomp`, `src/recomp_us`, `src/recomp_jp` | Acesso à memória sem as checagens de diagnóstico |
| Vídeo | `rsx_d3d12_backend.c`, `rsx_fp_decompiler.c` | Desfoque das sombras lê só os pontos que contam; montagem dos triângulos mais rápida |
| Tela preta | `rsx_d3d12_backend.c`, `rsx_commands.c/.h`, `spu_channels.c` | Imagens pequenas voltam para a memória que o jogo indica, e não para um endereço adivinhado |
| Prioridade | `main.cpp` | A thread principal do jogo passa na frente |
| Variáveis de ambiente | `rsx_getenv_cache.h` incluído em vários arquivos | Consulta feita uma vez só. Por isso mudar a variável com o jogo aberto não tem efeito |
| Compilação guiada | `CMakeLists.txt`, `pgo/jogo.profdata` | O compilador usa uma partida gravada para saber o que roda mais. Só contagens por função, nada do jogo |

O que servia só ao laboratório (`CV_LAB*`, `cv_lab.cpp`, robô que joga sozinho) ficou de fora.

## Compilar
`build-release.cmd` com `CV_BUILD_US=1` e `CV_BUILD_JP=1` faz as três; `build-release-jp.cmd` faz só a japonesa. A pasta `pgo` é usada sozinha; sem ela compila normal, com menos FPS. Se a versão do LLVM mudar e o arquivo
for recusado, use `-DCV_PGO_PROFILE=`.

## Capturar shaders
`capturar-shaders-jp-limpo.cmd` (e os atalhos na área de trabalho) abre `build-release\bin\CodeVeronicaPort_JP.exe`, que já é esta versão.
O formato da lista é o mesmo: o que já foi capturado continua valendo. `capturar-shaders-live.cmd` abre a versão **europeia**, que também já tem as otimizações.

A lista ia até 8.192 shaders e já estava em 8.084; o que passasse era gravado, mas o jogo não preparava antes. O limite agora é 12.288
(`PL_MAX_FP` em `rsx_d3d12_backend.c` e `tools/merge_pipeline_lists.py`). Vale nas três versões.

Teste de captura: jogo com a lista desligada gravou 77 shaders, todos com a mesma identidade dos que já estavam na lista, e a junção funcionou (numa cópia).

## Em aberto
- [ ] Kastiel jogar bastante na japonesa.
- [x] Levar para a europeia e a americana (ver "As três versões juntas", no fim).
- [ ] Uma versão intermediária do laboratório mostrou uma vez "installation is corrupted" em cerca de 720 trocas de sala e não repetiu. Se voltar, o registro traz linhas `[fs-check]`.
- [ ] Processadores com 16 núcleos ou mais não foram medidos.
- [x] Juntar os shaders novos na lista (v3.0.0: 8.225).
- [ ] No dia do lançamento, mandar o DirectX 11 para um ramo separado do GitHub (`experimento-directx11`), conferir e só então apagar daqui
      `guardado-directx11` e `E:\LAB-CodeVeronica\codigo-dx11`. Não antes: ele mostra estas otimizações. O exe não vai.

## Voltar atrás
Cópia de tudo como estava, com o exe, em `E:\LAB-CodeVeronica\backup-projeto-20261224`. Para só voltar a jogar na antiga, copiar
`bin\CodeVeronicaPort_JP.exe` de lá para `build-release\bin`.

## Gerador de quadros (FSR) segura o FPS real (24/12/2026)
O Kastiel jogou em 1440p com o gerador ligado e viu 111 / 221, igual à versão antiga. O executável era o certo (`SPU_MAX_RUNNING=6` no registro).
Medido no beco em chamas, com a configuração dele (FXC, 1440p, SMAA), shaders já carregados. FPS reais, uma rodada:

| Situação | 2.9.5 | Esta |
|---|---|---|
| Gerador ligado, painéis ligados | 104 | 113 |
| Gerador desligado, painéis ligados | 100 | 186-198 |
| Gerador ligado, sem painéis | 116 | 146 |
| Gerador desligado, sem painéis | 104 | 245 |

Desligando um painel por vez (gerador desligado, controle 186-194): sem SRT 214; sem ghost, sem painel de FPS ou sem corrida, dentro da variação.
Ainda não se sabe por que o gerador limita (não investigado). Possível próximo passo: gerador e desenho do SRT.

## Painéis leves, gerador de quadros, botão do título e avisos (só JP, sem commit)

Medido na sala 89, 1440p, com todos os painéis ligados (FPS real, sem contar os quadros gerados):

| | antes | depois |
|---|---|---|
| gerador ligado | 111-114 | 140 |
| gerador desligado | 193-198 | 223 |

- `rsx_d3d12_backend.c`: os retângulos dos painéis vão para a placa em formato compacto (24 bytes cada, antes 216).
- `cv_srt.cpp`: o SRT é montado numa thread separada; antes travava o desenho por 6 a 8 ms, uma vez por segundo.
- `rsx_fsr31.cpp/.h`: dois conjuntos de imagens de entrada, para processador e placa trabalharem juntos com o gerador ligado. `CV_FSR_OVERLAP=0` volta ao modo antigo.
- Botão TAB APARÊNCIA / SKINS: foi para a esquerda. A piscada vinha do painel sendo sobrescrito enquanto ainda estava na tela; os espaços agora são usados em sequência. Também espera 400 ms o título firmar.
- `rsx_perf_overlay.c/.h`: avisos redesenhados (cartão escuro arredondado, ícone de câmera, certo, desligado, erro e carregando). `perf_overlay_toast`: 1 certo, 0 desligado, 2 câmera, -1 erro.
- O teste `cv_srt_tests` para na linha 370; o código anterior para no mesmo ponto, então não é desta mudança.
- Cópia do código e do executável de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-paineis`.

## Avisos e painel do Ghost em azul-marinho e dourado (24/12/2026, só JP, sem commit)

- `libs/video/rsx_perf_overlay.c/.h`: `draw_pill` com o visual dos menus (fundo azul-marinho, moldura dourada, célula do ícone, letra Barlow). Vale para todos os avisos, inclusive "Carregando shaders". Ícone novo de relógio (`perf_overlay_toast(texto, 3)`) para o tempo da sala que não foi recorde.
- `cv_ghost_panel.h`, `cv_ghost_i18n.h`: painel de tempos no mesmo visual. Tamanho, opacidade e arrastar continuam. Com opacidade abaixo de 35% as letras ganham sombra. "NEW" agora é traduzido.
- `cv_ghost.h`: `room_name()` escreve a sala como nos MAPAS do F7 (`RM_3210`: área, sala em decimal, variante). Antes saía em hexadecimal. Os nomes dos arquivos em `ghosts` não mudaram.
- `launcher.cpp`: opção "Borda do painel" só do painel do Ghost (`[ghost] painel_borda`, `CV_GHOST_PANEL_BORDER`). Sem o valor no ini, usa a do SRT.
- O SRT e o inventário não foram alterados (`cv_srt.cpp` igual).
- Medição (sala 89, 1440p, todos os painéis, FPS real, antes -> depois): sem gerador 204 -> 205; com gerador 133 -> 132. Dentro da variação.
- Risco horizontal visto numa captura: não apareceu em 56 fotos com o gerador ligado. Causa não confirmada.
- Volta: `E:\LAB-CodeVeronica\copia-projeto-antes-dourado` (código e executável).

## Launcher: página Speedrun Tools mais enxuta (24/12/2026, só JP, sem commit)

- `launcher.cpp` (`draw_srt`): linhas de 36 px com o nome, uma descrição curta e o controle pequeno à direita (`row_switch`, `row_list`, `row_slider`). Informações do jogo em três colunas; Aparência e Posicionamento numa caixa só, com a prévia da tela ao lado; Ghost em duas colunas (fantasma / painel), com as quatro teclas e os botões embaixo.
- `launcher_compact_i18n.h` (novo): nomes e descrições curtas nos 13 idiomas. Descrição que não cabe não aparece; valor de lista que não cabe usa letra menor.
- Saiu a opção "Idioma do painel" (`[srt] idioma`): os painéis seguem sempre o idioma do launcher. Um valor antigo no ini é ignorado.
- Letra das descrições em 12 px inteiros (fração de pixel tira a nitidez).
- As outras opções continuam, com o mesmo nome no ini. As dicas longas do Ghost viraram a descrição de cada tecla.
- Volta: `E:\LAB-CodeVeronica\copia-projeto-antes-enxuto`.

## Launcher: saíram os patches personalizados

- A área "Patches personalizados" (pasta com arquivos `.yml` do RPCS3) saiu da aba Patches, a pedido do Kastiel.
- As chaves antigas do ini (`[pastas] patches` e `[patches] arquivos`) não são mais lidas nem aplicadas.
- `patch_files.cpp/.h` ficaram na pasta, mas fora da compilação. Os patches do próprio port não mudaram.

## Launcher: abas Patches e Desempenho em blocos

- `launcher.cpp`: `patch_tile()` desenha um bloco (nome, descrição e interruptor). `draw_patches` usa 4 blocos para o modo das portas e 3 por linha no resto. `draw_desempenho` usa 2 por linha, com até 3 linhas de descrição.
- `launcher_patches_i18n.h` (novo): nomes e descrições da aba Patches em 13 idiomas.
- Nenhum texto dos blocos é cortado com reticências: se não couber, a letra diminui (13, 12 ou 11 px).
- Créditos (Kastiel e Kapdap) numa linha só, no fim da aba Patches.
- As opções e as chaves do ini são as mesmas.

## Launcher: aba Cheats enxuta

- `draw_inventario` refeita: cheats no topo (vida, munição, um golpe, Battle Game), depois Mapas e saves e Menu de itens, e uma tabela única de atalhos. Cabe sem rolar.
- As teclas mostradas são as escolhidas na aba Atalhos (antes o menu de itens mostrava sempre F6).
- Saiu o aviso sobre itens-chave, a pedido do Kastiel.
- `launcher_cheats_i18n.h` (novo): textos em 13 idiomas. As opções e as chaves do ini são as mesmas.

## Launcher: abas HUD e Avançado enxutas

- HUD: a parte de cima não mudou. Embaixo, duas tabelas lado a lado: "Botões" (recarregar, abrir menu, editar, confirmar) e "Menu de equipamento" (direção, tecla e equipamento na mesma linha). Cabe sem rolar.
- Um só "Restaurar padrões": volta a recarga, os atalhos, as direções e os equipamentos ao padrão.
- Avançado: três blocos (Discord, fundo animado, ocultar launcher), dois com controle dentro (atualizações e cursor) e a faixa do cache de shaders.
- `patch_tile()` ganhou `foot` (espaço para um controle) e `plain` (bloco sem interruptor).
- `launcher_pages_i18n.h` (novo): textos em 13 idiomas. As opções e as chaves do ini são as mesmas.

## Launcher: aba Troféus enxuta

- Os 12 troféus em três colunas, sem rolar. Desbloqueado: imagem colorida, borda dourada e estado em verde. Bloqueado: apagado.
- Opções em três blocos; contagem, filtro, "Atualizar" e "Redefinir troféus" na mesma linha.
- Saíram o número "ID" e a frase de introdução. O aviso sobre o progresso local foi reescrito nos 13 idiomas (`launcher_pages_i18n.h`).
- Só o desenho mudou (`launcher_trophies.inc`): o registro e o arquivo de progresso são os mesmos.

## Launcher: aba Mods enxuta

- Três partes: usar mods (texturas e skins, cada uma com a pasta no próprio bloco), extrair texturas do jogo (duas formas, uma pasta, formato PNG/DDS) e o atalho no jogo em uma linha. Cabe sem rolar.
- O andamento e o resultado da extração aparecem ao lado do botão.
- Título: "Mods" no lugar de "Texturas (experimental)". Textos novos em 13 idiomas (`launcher_pages_i18n.h`).
- As opções, as pastas e as chaves do ini são as mesmas.

## Launcher: tela de Jogos enxuta

- Ordem nova: versões, tempo de jogo, durante o jogo (pausar e textos). A versão escolhida tem borda grossa e etiqueta.
- Pasta e licença em uma linha cada; o botão "..." virou "Licença". Um erro da versão aparece inteiro, sem corte.
- Tempo de jogo em uma faixa; a data do último jogo fica na última sessão.
- As opções, as teclas e as chaves do ini são as mesmas. Textos novos em 13 idiomas (`launcher_pages_i18n.h`).

## Launcher: menu lateral em grupos

- As 15 abas ficam em 5 grupos com título: Jogo, Imagem, Controles, Extras e Sistema (`k_nav_groups` em `launcher.cpp`).
- Nenhuma aba saiu ou mudou de nome; só a ordem e a altura das linhas (39 para 31).
- Nome comprido demais (russo) usa letra menor em vez de ser cortado. Títulos em 13 idiomas (`launcher_pages_i18n.h`).

## Launcher: bandeira de cada idioma

- O botão de idioma e a lista mostram a bandeira do idioma no lugar do globo. "Sistema" continua com o globo.
- As 13 bandeiras são desenhadas pelo próprio código (`lang_flag_art` em `launcher.cpp`): nenhum arquivo de imagem novo.
- A escolha do idioma e a chave do ini são as mesmas.

## Jogo: nome das skins no idioma do launcher

- Na aba Aparência, dentro do jogo, o nome das nossas skins acompanha o idioma do launcher, nos 13 idiomas (`cv_skin_names.h`, novo).
- Só muda o nome mostrado. A pasta, o `skin.ini` e os saves guardam o nome original. Skin feita por jogador mantém o nome que o autor deu.
- `cv_menu_text.h`: o texto pode usar a letra de outro idioma, para o japonês, o árabe, o chinês e o coreano saírem certos.

## Jogo: foto pronta das skins na aba Aparência

- As nossas 9 skins trazem uma foto pronta (`previa.jpg`, 600x800, 35 a 63 KB): personagem de corpo inteiro com fundo do tema. O menu mostra essa foto no lugar do desenho antigo.
- Skin de jogador sem `previa.jpg` continua com o desenho de antes. Quem quiser pode pôr a sua foto na pasta da skin.
- A foto só é carregada com o menu aberto. Durante o jogo não há trabalho extra.
- Código: `cv_appearance_menu_preview.*`, `cv_appearance_skins.*` (`picture_file`), `rsx_ui_batch.h` e `rsx_d3d12_backend.c` (uma imagem dentro do menu, `RSX_UI_PICTURE`). O empacotador passou a levar `.jpg`.

## Skins mais leves

- Texturas de 2048 reduzidas para 1024 e canal de transparência sem uso retirado: as 9 skins foram de cerca de 113 MB para 50 MB.
- Sem diferença visível nas imagens de antes e depois. Os modelos não mudaram. As texturas de Chris Smoking e Chris Agente Secreto são as mesmas.
- `kRevision` foi de 6 para 7 em `launcher.cpp`: quem já tem as skins recebe as versões novas.

## Menu dourado e azul: CONFIGURAÇÕES DO RECOMP e skins no título

O menu dentro do jogo (4 abas), o botão "APARÊNCIA / SKINS" da tela de título e a tela de skins usam agora o visual do F6/F7.

- **Arquivos novos:** `cv_recomp_ui.h/.cpp` (o desenho) e `cv_recomp_screen.h/.cpp` (a thread que desenha e entrega a imagem pronta).
- **Leve:** o jogo nunca desenha nem espera. A thread só trabalha quando algo muda e refaz só o pedaço que mudou (a linha, o cartão, a foto). Menu fechado: imagem e foto saem da memória.
- **Nítido:** a imagem entra na resolução da janela, não na do jogo (`ui_picture_batch_draw` em `rsx_d3d12_backend.c`), antes da captura do F10. OBS e F10 mostram o menu.
- **Rodapé:** mostra as teclas e os botões configurados pelo jogador (`pad_map_key`, `pad_map_button` em `cellPad.c`). Enter confirma e Esc volta, a não ser que o jogador tenha dado essas teclas a outra ação. O ícone segue o último aparelho usado (`pad_used_keyboard` para as teclas fixas do menu).
- **Janela estreita:** o menu encolhe para caber.
- A foto da skin saiu de `cv_appearance_menu_preview.*` e é lida pela thread. Aparência sem foto continua com o desenho do modelo.
- `CV_RECOMP_UI_TIMES=1` escreve no log o tempo de cada desenho.

Medido no laboratório, 1080p, 120 FPS, trocando de skin ou linha a cada 0,2 s:

| | Menu antigo | Menu novo |
|---|---|---|
| Pior quadro | 90,6 ms | 8,7 ms |
| Quadros acima de 25 ms | 5 | 0 |

Em 4K os dois ficam iguais (os trancos que existem são do jogo). Memória estável em 60 aberturas. Só na versão japonesa por enquanto. Cópia de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-menu-dourado`.

## Menus do jogo em português na versão japonesa

A tela de título e a tela OPTION da versão japonesa saem em português quando "Textos do jogo" está em Português (Brasil). Em Original, ficam como a Capcom fez.

- **Imagens:** `localization/ptbr-textures/NPJB00135/` (3 arquivos, feitos a partir dos da versão europeia). O aviso em japonês do modo NORMAL foi mantido.
- **Launcher (página Jogos):** a caixa "Textos do jogo" era travada na versão japonesa; agora deixa escolher Original ou Português (Brasil). A escolha é a mesma das três versões, e o idioma europeu escolhido não se perde.
- **Continuam em japonês:** a tela de dentro de AJUSTE DE TELA, a história e os arquivos.
- Europeia e americana não mudaram. Cópia de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-menus-pt`.

## CGI (filmes) mais leve e sem engasgos (24/12, so JP compilada, sem commit)

A qualidade nao mudou: mesmo arquivo, mesmo decodificador (FFmpeg), mesma conversao de cor na placa de video.

| Problema | Causa | Conserto | Arquivo |
|---|---|---|---|
| Final do filme congelado/cortado (547 de 601 quadros na abertura) | o ultimo pedaco do arquivo era descartado | o fim do arquivo termina de decodificar tudo antes de avisar o jogo; pular o filme continua imediato | `libs/codec/cellDmux.c`, `cellVdec.c`, `cellAdec.c`, `cv_ffmpeg.c/.h` |
| Imagem e som parando a cada 2048 ms depois de um tranco do PC | o som descartava atrasos acima de 50 ms e ficava atras do relogio do filme | durante filme, atraso de 10 a 500 ms e recuperado em passo dobrado | `libs/audio/cellAudio.c` |
| Quadros com duracao desigual | tela a 60, filme a 59,94 | durante filme, o limitador usa 60000/1001 e sai da beirada entre dois quadros | `libs/video/rsx_d3d12_backend.c` |
| Um nucleo inteiro gasto so esperando | o fio principal perguntava ~190 mil vezes por segundo | durante filme, descansa 200 us entre perguntas | `runtime/syscalls/sys_timer.c` |

Medido no laboratorio (abertura `mv_016`): processador 150% -> 59% de um nucleo; quadros 547 -> 601. Com um congelamento proposital
de 150 ms: engasgos no resto do filme 7 e 19 -> 2 e 2. Abertura do Novo Jogo (`mv_000`, 3:30) tocou ate o fim. Pular no meio e no
fim funciona. Limitar a 30 FPS foi testado e nao ajudou. Congelamentos do PC inteiro (outros programas) ainda aparecem na hora em que
acontecem; o filme se recupera em seguida. Fora dos filmes nada muda. Os demais filmes nao foram tocados um a um.

## Botao APARENCIA / SKINS na tela de titulo (24/12, so JP)

- So aparece na lista (CARREGAR, NOVO JOGO...), nunca em PRESSIONE START, onde a demonstracao fecharia a tela (`CV_TITLE_STATE` == 0xF).
- Clicar no launcher nao fecha mais a tela de skins.
- Testado: voltar de cada item da lista, F2, tela de morte -> No. REINICIAR JOGO nao foi testado (apagado nas salas do laboratorio).
- Antes de EU/US: confirmar que o estado 0xF vale la tambem.

Copia de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-cgi`.

## Trava ao examinar a maleta (24/12, so JP compilada, sem commit)

O inventario ficava preso para sempre depois de ler o documento da maleta (o tempo corria e o F2 funcionava).

- **Causa (defeito do proprio jogo):** abrir o Manual de jogo liga um aviso (`0x40000000` no inventario +0x48): "tirar o manual da
  mochila quando este documento fechar". Voltar ao titulo com o manual aberto (F2 ou reinicio) deixava o aviso ligado, e a partida nova o
  herdava. O proximo documento fechado, o da maleta, tirava o manual da lista; todos os itens subiam uma casa, o cursor ficava no vazio
  e o jogo esperava pela maleta para sempre. Por isso so acontecia de vez em quando, e mais com quem reinicia muito.
- **Conserto:** com o inventario fechado, o aviso que sobrou e apagado (`drop_stale_manual_request`, em `cv_modern.cpp`). O manual
  continua na mochila. Aparece no log como `[INVENTORY] dropped a stale manual request`.
- **Testado no laboratorio:** versao antiga com o aviso sobrando travou em todas as tentativas; a corrigida, nenhuma. F2 de verdade com
  o manual aberto: o aviso sobra na antiga e some na corrigida. Ler o manual normalmente continua tirando ele da mochila.
- O arquivo e o mesmo das tres versoes; europeia e americana recebem na proxima compilacao, mas ainda nao foram testadas.

- **Glitch do manual (speedrun) preservado:** o Kastiel fez o glitch da Bowgun na versao japonesa ja corrigida, em 24/12/2026, e funcionou.

Copia de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-maleta`. Robo de teste: `E:\LAB-CodeVeronica\softlock`.

## Tela congelada com a musica tocando (24/12, so JP compilada, sem commit)

Relato de um jogador (versao americana, v2.9.3/v2.9.5, FXC). Sao dois problemas diferentes.

**1. Trava curta, que volta sozinha.**
- O FXC guarda os shaders prontos em um arquivo unico (`pipelines.bin`, uns 63 MB). O jogo regravava o arquivo inteiro durante a
  partida, na mesma linha de trabalho que desenha: imagem e cronometro paravam, a musica nao.
- Conserto em `libs/video/rsx_d3d12_backend.c`: a gravacao e feita a parte, no maximo a cada 30 s, e uma ultima vez ao sair.
- Medido (sala 89, SSD): antes, 1 parada de 0,32 s, do tamanho exato da gravacao; depois, nenhuma. Os 3,5 s do video dele sao
  atribuidos a disco mais lento, sem medicao no PC dele.
- Lista da v2.9.5: 8792 registros, mas 708 sao repetidos; shaders diferentes sao 8084, os mesmos da lista atual (comparado um por um). O jogo ignora os repetidos, entao a v2.9.5 tambem carregava todos. Limite atual: 12288.
- `cv_ghost.h`: leitura ou gravacao do Ghost acima de 50 ms aparece no log como `[GHOST] slow disk`. E so um medidor.

**2. Trava que nao volta: a placa de video cai.**
- O registro dele tem duas quedas (`[DRED] GPU device lost`, 0x887A0006), em partidas diferentes. Nas duas a placa parou em um
  desenho do comeco do quadro, perto da etapa de sombras. Causa NAO encontrada; nada foi corrigido aqui.
- Testado no laboratorio com a validacao rigorosa do Windows (GPU-based validation), em 1,5x: 5 lutas do Nosferatu, 170 s, 8 recargas,
  nenhum erro e nenhuma queda (outra placa e outro driver).
- Depois da queda o jogo continua rodando sem imagem. O port ainda nao sabe se recuperar.

## Logo nova do launcher (24/12)

`launcher_art/launcher_logo.png`: 1,69 MB -> 0,41 MB (720x365).

Copias de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-maleta`. Robo da luta: `E:\LAB-CodeVeronica\softlock\repete.py`.

## Cheat "Inimigos parados"
- Launcher, pagina Cheats, desligado por padrao (`cv_freeze_enemies` em `[patches]`). Com ele ligado, a tecla 0 (fileira de cima, troca em Atalhos) para e solta os
  inimigos durante a partida, com aviso no canto. Com ele desligado a tecla nao faz nada. Se a tecla estiver em uso nos controles do jogo, o atalho nao age.
- Como funciona: o jogo tem um laco unico que roda o codigo de cada personagem a cada quadro. `enemy_hold` em `tools/cv_native_menu_hooks.py` pergunta a
  `cv_enemy_hold` (`cv_test_tools.cpp`) antes de cada um. Vale para as tres regioes (o trecho e igual), mas so a japonesa foi compilada.
- O inimigo continua agindo quando: acabou de aparecer (30 quadros; sem isso tiros passavam por ele), levou golpe, esta ferido ou morrendo, ou a
  personagem esta agarrada. Cutscenes, portas e menus nao mudam.
- Testado no laboratorio: 90 salas abertas sem erro; onde os inimigos andavam, pararam com a tecla e voltaram ao soltar. Zumbis e um Hunter
  parados levaram tiro e morreram. NAO testado: tiro em cachorro, aranha, verme, mariposa, Bandersnatch e chefes parados, e as lutas de chefe inteiras.
- Testado no jogo e aprovado pelo Kastiel em 24/12/2026 (versao japonesa).
- Arquivos: `cv_cheats.cpp/.h`, `cv_port_hotkeys.h`, `launcher.cpp`, `launcher_cheats_i18n.h` (13 idiomas), `cv_support_log.h`.

## Descricao de "Profundidade de campo" no launcher (24/12, so JP compilada, sem commit)
- Nome mantido. Descricao nova nos 13 idiomas (`cv_ghost_i18n.h`): "Efeito original do PS3 que embaca a imagem, ate os rostos. Desligue para
  ver tudo mais nitido." (no launcher, com acentos).
- `launcher.cpp`: essa opcao ganhou 3 linhas de descricao; "Remover faixas pretas" desceu 18 pontos. O efeito e o botao nao mudaram.
- Conferido em foto do launcher nos 13 idiomas. Copia de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-desfoque`.
- Titulo de "Remover faixas pretas" encurtado em frances ("Retirer les bandes noires") e alemao ("Schwarze Balken entfernen"): antes aparecia cortado.

## Pagina Graficos do launcher sem o titulo do jogo (24/12, so JP compilada, sem commit)
- `launcher.cpp`, `draw_inicio`: saiu "CODE: VERONICA X" com o codigo da versao; entrou o cabecalho padrao das outras paginas. As tres caixas subiram e a
  pagina nao precisa mais de rolagem.
- Os textos soltos de baixo sairam. O util foi para dentro da caixa Desempenho, nos 13 idiomas: nota do limite de quadros (30 ou 60+) e descricao do VSync, que
  vira aviso quando a geracao de quadros esta ligada. "Reinicie o jogo para aplicar" ficou embaixo do titulo.
- Removidos por falta de uso: `fps_unlocked_note` (`launcher.cpp`) e `cv_dof_help` (`launcher_i18n.h`).
- Conferido em foto nos 13 idiomas, em 30 FPS e com geracao de quadros; lista e botoes respondem na posicao nova. NAO conferido: a pagina com o jogo aberto.
- Copia de antes: `E:\LAB-CodeVeronica\copia-projeto-antes-graficos`.

## As três versões juntas (24/12/2026)

Tudo o que foi aprovado na japonesa está agora também na europeia e na americana.

**O que precisou mudar**
- `src/recomp` e `src/recomp_us` (fora do git): o começo dos arquivos ganhou o mesmo acesso leve à memória da japonesa. `tools/ppu_lifter.py`, que gera
  esse código, foi atualizado igual, para nada se perder se ele for gerado de novo.
- `tools/pgo_regiao.py` (novo): traduz a gravação da `pgo` feita na japonesa para os endereços das outras duas (`jogo-eu.profdata`, `jogo-us.profdata`).
  Mais de 98% das funções têm par; onde não tem, o compilador segue normal. Se regravar a `jogo.profdata`, rodar de novo para as duas.
- O resto já era código comum às três.

**Testado no laboratório, 1080p, com os três jogos**

| Teste | Europeia | Americana |
|---|---|---|
| Saves abertos, sem erro | 7, entre 300 e 432 FPS | 16, entre 275 e 462 FPS |
| Trava da maleta (aviso sobrando some) | sim | sim |
| Inimigos parados (tecla 0 solta e congela) | sim | sim |
| Filme de abertura, título e demonstração | sim | sim |
| Botão APARÊNCIA / SKINS só na lista do título | sim | sim |
| RECOMP SETTINGS dourado, F2 e F7 | sim | sim |
| 4 skins da Claire, vestidas pelo save F7 | sim | sim |
| Launcher novo | sim | sim |

Falta: jogar de verdade nas duas (portas, chefes, cenas), Ghost e corrida inteira, e apertar o botão das skins na tela de título delas.

## Troca das skins pesadas pelas leves na atualização (24/12/2026)

Quem tem versão anterior recebe as skins novas sozinho: na primeira abertura o launcher troca as que vieram com o port (`kRevision` 7 em `launcher.cpp`).
Skins e texturas do próprio jogador não são tocadas.

- **Defeito achado e corrigido:** o atualizador deixa os arquivos antigos com o nome `.cvupd-old` até o programa velho fechar. O launcher copiava essas
  sobras junto para a pasta das skins, e elas ficavam lá para sempre. Agora são ignoradas; as que já tinham ficado de versões anteriores somem na troca.
- **Teste:** pacote v2.9.5 de verdade, atualizado com o código do próprio atualizador, nas três versões.

| Pasta das skins | Tamanho | Sobras |
|---|---|---|
| v2.9.5 | 108 MB | 0 |
| Atualizado, sem a correção | 155 MB | 286 arquivos |
| Atualizado, com a correção | 50 MB | 0 |

- Depois da troca a pasta fica idêntica à do pacote; abrir de novo não copia outra vez.
- Quem alterou uma skin incluída, sem trocar o nome da pasta, perde a alteração (já era assim). Quem escolheu outra pasta de skins no launcher não recebe a troca.
- As peças 3D (`.obj`) das skins estavam fora do git por engano, pela regra de arquivos do compilador. O `.gitignore` agora as deixa entrar.

## Lançamento v3.0.0 (24/12/2026)

- Pacote de 300 MB (v2.9.5: 456 MB). Lista de shaders com 8.225 combinações, preparadas sem falha.
- Atualização da v2.9.5 para o ZIP da v3.0.0 testada nas três versões: arquivos trocados, skins leves instaladas, skin e textura do jogador intactas, nenhuma sobra.
- As três versões do pacote abriram um save e fecharam sem erro.
- `distribution/CMakeLists.txt`: o acesso leve à memória também vale para um arquivo recompilado na hora do lançamento.

## Três otimizações depois da v3.0.1 (25/12/2026) - lançadas na v3.0.2

Aprovadas por ele na pasta de teste (versão japonesa). Valem para as três versões. A imagem não muda.

| O que | Antes | Agora | Onde |
|---|---|---|---|
| Limpeza de memória por quadro | Limpava as duas reservas inteiras (3,5 MB e 1,5 MB) | Só até o máximo já usado, mais 4 KB | `cv_native_libc.cpp`, `cv_version.h` |
| Pose dos 60 FPS | Copiava 261 modelos (1,07 MB) | Copia só os modelos e ossos que existem | `cv_smooth_animation.h` |
| Sinais internos do código do jogo | Gravados na memória em cada chamada | Variáveis locais quando nenhuma função os lê depois | `tools/cv_lift_flags.py` (novo), `tools/cv_appearance_hooks.py`, `CMakeLists.txt` |

- `CV_POOL_CLEAR=0` volta à limpeza original; `=2` procura sujeira.
- **Ganho (japonesa, aproximado, medições curtas):** as duas primeiras, +7 a +16% nas salas 8010, 4010 e 4011 em 1080p. A terceira, uns 2 a 3% a menos de trabalho do processador. FPS da europeia e da americana não foi medido.
- **Sujeira na memória:** 0 nas três versões (10 salas em cada).
- **Salas abertas pela porta, com os executáveis do projeto:** europeia 205 de 205, americana 205 de 205, japonesa 204 de 205 (a 7181 abriu na cópia do laboratório). Nenhum defeito.
- **Paradas do roteiro, iguais na v3.0.1:** 3100 e 5010 esperam um botão numa caixa de texto; 7031 na americana era a tela "YOU DIED".
- **Uma vez só:** parada de mais de 8 s nas duas cópias da europeia, ao mesmo tempo, na primeira abertura depois de compilar, esperando o som carregar. Não voltou nas aberturas seguintes. Causa não provada; parece o disco.
- **Não testado:** combate, chefes, inventário, F7, troca de skin durante o jogo, partida longa.
- **Lançamento v3.0.2:** pacote de 291 MB (v3.0.1: 300 MB). Atualização pelo launcher testada; as três versões do pacote abriram um save e fecharam sem erro.
- `code_veronica_smooth_animation_tests` não monta: faltam peças de fora destas mudanças (`cv_scan_*`, `perf_overlay_toast`). Não foi conferido se já era assim na v3.0.1.
- **Voltar atrás:** `E:\LAB-CodeVeronica\copia-projeto-antes-otimizacao-3` (executáveis e arquivos da v3.0.1).
- **Repetir o teste das salas:** `E:\LAB-CodeVeronica\rota3.py` e `faltam3.py`.

## Picos dos painéis (25/12/2026) - lançado na v3.0.3
- **Painel de desempenho** (`libs/video/rsx_perf_overlay.c`): era montado na linha de desenho do jogo a cada 500 ms (8 a 12 ms por vez). Agora é montado numa linha própria (`panel_thread`) e o jogo só troca o resultado pronto (`panel_take`). Ao ligar ou mudar uma opção, monta na hora uma vez. O contorno e a conversão da imagem também ficaram mais leves.
- **SRT** (`cv_srt.cpp`): quando só os relógios mudam, usa o painel guardado e desenha só os relógios (`BuiltParts`); o inventário também fica guardado. De 16,3 para 5,9 ms por segundo, em linha separada. Com chefe na sala continua na linha do jogo, só mais leve.
- **Aparência:** idêntica em 400 painéis de desempenho e 1200 estados do SRT sorteados.
- **Medido no jogo** (JP, sala 4010, 1440p, 165 FPS): quadros com pico em cerca de 11 s de 57 para 11 (3 com o Ghost ligado); 1% mais lento de 18,4 para 6,5 ms.
- **Ghost:** conferido, não causa picos; não mexido.
