# Faixas pretas das cutscenes (letterbox)

Data: 2026-12-12. Onde o jogo guarda e desenha as faixas pretas das cutscenes,
e como o 60 FPS nativo as redesenha. Foi difícil de achar; está tudo aqui.

## Como o jogo faz

1. **Opacidade das faixas**: um float em `system+0x2A644` (0 = sem faixas,
   1 = faixas inteiras). O alvo fica em `system+0x2A648`. `system` é o ponteiro
   em `CV_SCENE_SYSTEM` (cv_scene_region.h). A mesma posição vale nas três versões.
2. **A cada passo de lógica** (30 por segundo) uma rotina do jogo aproxima a
   opacidade do alvo, para as faixas entrarem e saírem suaves. O alvo depende
   dos bits 0x4 e 0x40 de `system+0x74`:
   - JP `func_0018FED0`, chamada de dentro de `func_001464BC` (o laço do quadro).
3. **Depois de desenhar a cena** (`CV_SCENE_FN_00146BE0`), o laço do quadro
   chama a rotina que **desenha** as faixas, se a opacidade for maior que 0:
   - JP `func_0018FFA8`, US `func_00190010`, EU `func_001919A8`.
   - Ela não desenha nada se `system+0x74` tiver o bit 0x40.
   - Desenha dois retângulos pretos, na tela 640x480 do jogo: x -160..800,
     y 0..48 (em cima) e 432..480 (embaixo), com a opacidade acima.
   - Espera `r31` = base dos globais: 0x00A80000 (JP e US) ou 0x00A90000 (EU).
   - Fica 0x290 bytes antes da rotina da mira (`CV_SCENE_FN_SCOPE`) nas três versões.
   - Na tela de 1280x720 as faixas viram y 0..72 e 648..720, x -80..1360
     (o que `letterbox_bar()` em libs/video/rsx_d3d12_backend.c procura para
     a opção "Remover faixas pretas", `CV_NO_LETTERBOX`).

## Por que piscava em 60 FPS e a correção

O 60 FPS nativo refaz a cena entre os passos de lógica
(`render_scene_between_ticks`, cv_smooth_animation.h). Ele chama
`CV_SCENE_FN_000155D0`, que **apaga toda a camada 2D** do quadro, e depois
redesenha a cena com as funções do jogo, mas não chamava a das faixas. Elas só
apareciam nas imagens não refeitas, e isso fazia piscar.

Correção: logo depois de `CV_SCENE_FN_00146BE0`, se `system+0x2A644 > 0`,
chama `CV_SCENE_FN_LETTERBOX` com `r31 = CV_SCENE_LETTERBOX_BASE` (os dois em
cv_scene_region.h). É o mesmo caso da mira (`CV_SCENE_FN_SCOPE`), do "HOW TO
PLAY" e da contagem regressiva: **todo desenho 2D que o jogo faz no laço do
quadro some no quadro refeito e precisa ser chamado de novo lá.** Se outro
elemento 2D piscar em 60 FPS, a causa provável é essa.

## Cenas sem faixa no jogo original

Algumas cenas curtas não têm faixas pretas no próprio jogo, em 30 e em 60 FPS.
Exemplo: a cena curta no fim do jogo, do aviso "5 minutos para a explosão"
(conferido em 13/12/2026). Nesses casos não há nada a corrigir.

## Como foi achado (para repetir com outro elemento)

1. `CV_LETTERBOX_TRACE=1` (atalho executar-diagnostico-faixas.cmd) registra,
   por imagem, se ela tem as faixas e se foi refeita.
2. Em **30 FPS** (toda imagem é do jogo), compara cada bit da memória de estado
   com "a imagem tem faixa" (`cv_letterbox_flag_scan`, cv_fps_experimental.cpp).
   O bit que bate em todas as imagens é a variável do jogo.
3. `PPU_RWATCH=<endereço>,<tamanho>` (runtime/ppu/ppu_loader.cpp) mostra cada
   função do jogo que lê o endereço (linha `[rwatch-new]`), e `PPU_WWATCH` mostra
   quem escreve. Atalho: executar-diagnostico-faixas-funcao.cmd. Na JP, `system`
   valia 0x00BB3588.
4. Com a função leitora, ler o código lifted em src/recomp_jp para ver o que
   ela desenha e quem a chama.

Armadilha: os objetos do jogo ficam acima de 0x20000000. Um filtro de endereço
"< 0x20000000" descartou todos e levou a uma conclusão errada.

## Céu na decolagem do jato do Chris (DX12, 12/12/2026)

As capturas F12 mostraram dois erros de coordenadas UV. A correção fica em
`jet_sky_uv`, em `libs/video/rsx_d3d12_backend.c`, independente do letterbox.

- **Nuvens** (`B3BABE2B4DC14415`). Na subida, um painel cobria as nuvens já
  desenhadas com a região preta da textura. Somar 0,5 a V desloca a leitura
  128 pixels para baixo e seleciona a região com nuvens.
- **Lua** (`26A77F3BFF0F7B91`). O painel ampliava um recorte de 32 × 32 pixels
  iniciado em (160, 0). Aplicar `(8u - 5, 8v)` recupera a imagem de 256 × 256.
  Quando as coordenadas já cobrem a Lua inteira, elas permanecem intactas.

O DX12 calcula o hash das texturas 2D DXT5 de 256 × 256 mesmo com a extração
desligada. O ajuste visual exige o hash correspondente, o programa de fragmentos
`0FC6822A`, mistura ativa e o padrão UV exato dos seis vértices. Não há filtro
por ID de cena. Outra cena que reutilize a mesma combinação também recebe o ajuste.

Validação na versão japonesa (NPJB00135) com F12 e registros `[JET-SKY]`.
As nuvens apareceram na subida e a Lua ficou redonda atrás do jato. Antes do
lançamento, conferir os dois momentos nas versões americana e europeia.
