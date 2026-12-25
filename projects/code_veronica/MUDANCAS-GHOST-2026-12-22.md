# Speedrun Ghost: visual novo (22/12/2026)

Só na versão japonesa por enquanto. Nada foi commitado nem enviado ao GitHub.

## Como está agora (leia primeiro)

As partes abaixo estão na ordem em que foram feitas. Quando uma parte antiga disser algo diferente, vale este resumo.

- **Grava** da entrada da sala até a próxima porta. A última sala do jogo fecha na tela de ranking.
- **Melhor tempo:** muda sozinho só quando é batido. F11 regrava mesmo mais lento. F4 mostra a última tentativa.
- **Corrida inteira:** o que é gravado a partir de um save entra na corrida do jogo novo. Só para saves feitos desta versão em diante.
- **Morreu e voltou:** o fantasma aparece junto, mesmo em "Não me espera".
- **Teclas:** F3 oculta e continua gravando; `=` desativa e não grava nada; F4 melhor/última; F11 regravar.
- **Painel:** tempo total, diferença, melhor, últimas salas, teclas e a explicação. Tamanho e opacidade próprios no launcher. A Média saiu.
- Compilado nas três versões em 24/12/2026. Falta testar a corrida inteira no jogo e atualizar o README.

## O que mudou para quem joga

- **Boneco do fantasma**, escolhido no launcher (Speedrun Tools): Linhas (padrão), Holograma ou Clássico (o de antes).
  A linha do esqueleto continua no meio dos três.
- **Linha no chão**, escolhida no launcher: Linha fina (padrão), Faixa, ou Linha atrás com pegadas na frente.
  - Atrás: linha inteira, que some 2,5 segundos depois que o fantasma passa, como antes, agora clareando até sumir.
  - Na frente: tracinhos ou pegadas parados no chão, que vão aparecendo adiante conforme o fantasma anda. Antes o caminho
    inteiro da sala ficava desenhado.
  - Verde quando a sala ainda não tem fantasma (gravando a primeira passagem).
- **Opacidade do fantasma** (10% a 100%), que vale para o boneco e a linha. Boneco, linha e opacidade mudam com o jogo aberto.
- **Diferença de tempo em cima da cabeça do fantasma**: vermelho com + (fantasma na frente), verde com - (jogador na frente),
  branco 0.00 (empatado, menos de 0,05 s).
- **Caixinha nova**: sala, cronômetro, a mesma diferença, barra de progresso da sala (parte clara = jogador, marca azul =
  fantasma) e os atalhos com as teclas que estiverem configuradas. Atalho sem tecla não aparece.
- "Regravar" virou "Regravar sala". Textos novos nos 13 idiomas.

## O que não mudou

- As gravações (`ghosts\*.cvghost`): mesmo formato, as antigas funcionam.
- O melhor tempo continua sendo gravado sozinho na porta, e o fantasma não espera o jogador na corrida inteira.
- Os saves do F7. Os pontos A e B do GTA ficaram de fora.

## Arquivos

- `cv_ghost_visual.h` (novo): bonecos, linhas no chão e a conta da diferença.
- `cv_ghost_panel.h` (novo): a caixinha e o tempo na cabeça. O código da caixinha saiu de `cv_combat_hud.cpp`.
- `cv_ghost.h`: escolhas novas (`CV_GHOST_FIGURE`, `CV_GHOST_TRAIL`, `CV_GHOST_OPACITY`) e a chamada dos desenhos novos.
- `cv_ghost_i18n.h`: textos e o tamanho da caixinha, que a prévia do launcher também usa.
- `launcher.cpp`: as três opções novas. No ini, seção `[ghost]`: `boneco`, `linha`, `opacidade`.

## Como a diferença é calculada

O jogo procura, no caminho gravado, o ponto mais perto do jogador e vê em que momento o fantasma passou por ali.
A mais de 25 unidades (cerca de 2,5 m) do caminho, a posição na barra para e o tempo perdido continua contando.

## Testes (programa separado, com o mesmo código e uma gravação real)

- Jogador igual ao fantasma: diferença máxima de 0,02 s. Jogador 10% mais lento e com desvios: erro máximo de 0,18 s.
  Jogador parado 3 s no meio: 3,02 s no final.
- Peso por quadro em 1080p: boneco e linha até 0,06 ms; caixinha 0,08 ms em média. A caixinha antiga era redesenhada
  11 vezes por segundo, a uns 2 ms cada; agora os textos só são redesenhados quando mudam.
- **Falta testar dentro do jogo e no launcher.**

## Como voltar atrás

Cópia dos arquivos e do jogo japonês de antes: `E:\Oficina das skins\copia-antes-ghost`.
Depois de copiar de volta, apagar `cv_ghost_visual.h` e `cv_ghost_panel.h` e compilar de novo.

## Parte 2, no mesmo dia: mais simples de usar

- **Três teclas no jogo:** F3 liga e desliga, F4 troca entre melhor tempo e última corrida, F11 regrava a sala.
  O Shift+F4 e o "modo treino" saíram. O Shift+F4 tinha defeito: o launcher desfazia a troca em 0,25 s e só sobrava a sala recomeçando.
- **O fantasma sai junto com o jogador em cada sala** (padrão novo). A corrida inteira, em que ele não espera, é uma opção do
  launcher: "Quando o fantasma sai". No ini: `[ghost] corrida_inteira` (o antigo `modo_treino` não é mais lido).
  Sem gravação própria da sala, vale a que a corrida inteira gravou entrando pela mesma porta.
- **F11 seguro:** a gravação antiga só é trocada na porta. Apertar de novo cancela. Morrer ou carregar o save não apaga nada.
- **Ligar no meio da sala** (ou mudar a opção, ou limpar as gravações) espera a próxima porta, em vez de gravar tempo pela metade.
- **Depois de carregar um save,** a gravação é separada pelo lugar onde o jogador está (até 10 lugares por sala).
- **A diferença só aparece depois que os dois começam a andar.**
- Botão da caixinha que não serve naquele momento fica apagado.
- Teste: partida simulada fora do jogo com 30 situações (save, porta, F3, F4, F11, morte, corrida inteira), todas certas.
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-simples` (tem também as gravações daquele momento).

## Parte 3, no mesmo dia: trecho grande

- No launcher, "O fantasma" tem dois jeitos: **"Não me espera"** (padrão) e **"Me espera em cada sala"**. No ini: `[ghost] espera_na_sala`
  (substitui o `corrida_inteira` da parte 2, que não é mais lido).
- **Não me espera:** carregar um save começa um trecho. Tudo o que for jogado a partir dali fica num relógio só, sala após sala, e o
  fantasma segue no tempo dele. A caixinha mostra o tempo desde o save e a distância, mesmo com o fantasma já fora da sala.
- **Cada save tem o seu fantasma.** Antes, dois saves que passavam pela mesma sala gravavam no mesmo arquivo.
  A 1ª, 2ª e 3ª passagem pela mesma porta continuam separadas.
- **Uma gravação serve para os dois jeitos:** cada porta grava a sala e também o trecho.
- **Melhor tempo do trecho** é uma corrida inteira, não a soma das melhores salas. Vale o tempo na última porta do melhor.
  Quem foi mais longe, mas passou nessa porta mais devagar, só empresta as salas depois dela, com o tempo emendado.
- Ligar no meio da sala: o trecho começa na próxima porta, do zero.
- F11 no "Não me espera" regrava o trecho; no "Me espera" regrava só a sala.
- As gravações antigas da corrida inteira não entram nos trechos. Elas continuam servindo no "Me espera em cada sala".

Arquivos: `cv_ghost_stretch.h` (novo) e a pasta `ghosts\t_<começo>` com `best.txt`, `last.txt`, `now.txt` e um arquivo por sala. O trecho
jogado é julgado na próxima vez que o mesmo save for carregado, então fechar o jogo no meio não perde as salas já passadas.
"Limpar todas as gravações" apaga também essas pastas, só com os arquivos do Ghost.

Teste: a partida simulada passou a ter 55 situações, todas certas. **Falta testar dentro do jogo.**
Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-trecho`, apagando `cv_ghost_stretch.h`.

## Parte 4, no mesmo dia: carregar o save de outra sala

- **Defeito corrigido:** ao carregar um save, o jogo já troca o número da sala enquanto o boneco antigo ainda anda por uns 0,2 s. O Ghost
  tomava isso por uma porta, e o começo do trecho mudava conforme a sala de onde se carregava. Carregando de uma sala nova, ele não achava o
  fantasma e gravava do zero (a gravação antiga continuava no disco).
- Agora `cv_save_library.cpp` avisa o Ghost que um save está sendo carregado (`cv_ghost_load.h`, novo), e ele espera o personagem do save
  estar no lugar. O relógio começa quando o jogador tem o controle, sem contar a carga.
- **F3 só esconde e mostra.** A corrida continua contando e gravando por trás. Ligar com o Ghost desligado no launcher ainda espera
  a próxima porta ou um save.
- **F11 não esconde mais o fantasma:** ele corre junto enquanto se regrava.
- Trechos gravados antes desta correção começam com a posição da sala antiga e não são usados: gravar de novo uma vez.
- Teste: 65 situações simuladas, com a sequência de carga vista nas gravações reais. **Falta testar dentro do jogo.**
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-save`, apagando `cv_ghost_load.h`.

## Parte 5, no mesmo dia: regravar (F11) e melhor/última (F4)

- **O melhor tempo agora é montado porta a porta** (`judge` em `cv_ghost_stretch.h`). Antes, uma corrida mais rápida só contava se chegasse à
  última sala do melhor. Agora ela melhora as salas até onde foi mais rápida, e as salas seguintes continuam, começando mais cedo.
  Uma corrida por outro caminho não apaga o melhor. As listas passaram para a versão 2, que guarda também para onde a porta levou.
- **F11:** vale desde o save. Na primeira sala, começa na hora. Depois de uma porta, espera o save ser carregado ("Carregue o save para
  regravar"). Só as salas regravadas são trocadas. A marca de F11 das listas da versão 1 é ignorada.
- **F4:** só troca quando a última corrida é diferente da melhor. Quando não há o que trocar, o botão fica apagado e um aviso diz o motivo
  ("A última corrida é o melhor tempo" ou "A última corrida não chegou aqui"). O nome do botão segue o que está na tela.
- Teste: 89 situações simuladas, mais uma cópia das gravações reais. **Falta testar dentro do jogo.**
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-regravar`.

## Parte 6, no mesmo dia: ver que está regravando

- Ao regravar (F11), a **linha verde** aparece atrás do jogador, junto com a linha do fantasma. Antes ela só aparecia em sala sem fantasma.
- **Luz vermelha** de gravação na caixinha, ao gravar pela primeira vez e ao regravar.
- Na porta, o aviso diz o tempo e **"Regravado"** (13 idiomas).
- **Defeito corrigido:** as listas antigas não diziam para onde cada porta levou. Ao regravar, uma volta pela porta errada podia se misturar com
  o melhor antigo, e a regravação seguinte tirava as salas mais para frente. Agora o destino vem da sala que vem depois na lista.
- Teste: 93 situações simuladas. **Falta testar dentro do jogo.**
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-linha-verde`.

## Parte 7, no mesmo dia: tempo da sala

- A tabela da caixinha tem agora **TEMPO DA SALA** (de porta a porta), **+/-** e **TEMPO TOTAL** (desde o save).
- O relógio grande diz o que conta: "TEMPO TOTAL", ou "TEMPO DA SALA" no jeito "Me espera em cada sala".
- Cancelar o F11 avisa "Regravação cancelada". Antes dizia "Contra: última corrida" em sala sem gravação.
- Teste: 102 situações simuladas e a caixinha nos 13 idiomas. **Falta testar dentro do jogo.**
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-tempo-sala`.

## Parte 8, no mesmo dia: ocultar, desativar e a dica do regravar

- **F3 agora se chama Ocultar** (caixinha e launcher): some da tela e continua gravando. O aviso diz isso.
- **Tecla nova, Desativar** (padrão: a tecla `=`; ini `[ghost] tecla_desligar`): não mostra nem grava nada, e o que já foi gravado fica salvo.
  A mesma tecla ativa de novo. Dá para trocar no launcher (Speedrun e Atalhos), e o botão "Ativar Speedrun Ghost" do launcher acompanha.
- **Dica pequena embaixo da caixinha:** "Regravar: aperte F11 e carregue o save", ou "Passe pela porta para salvar a gravação". Usa a tecla escolhida.
- **Ordem da caixinha:** relógio, tabela de tempos, botões, dica.
- As teclas do Ghost só valem com a janela do jogo na frente.
- Launcher: 4 teclas lado a lado e duas explicações novas. Tudo nos 13 idiomas.
- Teste: 113 situações simuladas, e os textos medidos para caber no launcher. **Falta testar dentro do jogo.**
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-desativar`.

## Parte 9, no mesmo dia: Melhor maior e Média

- **Melhor e Média** agora têm uma linha cada, com letra maior, embaixo do relógio e da barra.
- **Média:** das últimas 10 passagens por aquela porta, saindo do mesmo save. No modo "me espera", é a média da sala sozinha.
  Passagem que levou mais que o dobro do normal (parado, pausa) não entra na conta.
- Os tempos ficam em `ghosts\t_<início>\times.txt` e `ghosts\times.txt` (arquivo novo de código: `cv_ghost_times.h`). Começa a contar desta versão em diante.
- O nome do rival ("Contra: melhor tempo") e o aviso de regravando ficam em cima, à direita. A palavra "fantasma" saiu.
- "Limpar gravações" apaga também esses tempos.
- Teste: 123 situações simuladas e a caixinha vista nos 13 idiomas. **Falta testar dentro do jogo.**
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-media` (e apagar `cv_ghost_times.h`).

## Parte 10, no mesmo dia: a Média saiu

- O Kastiel pediu para tirar a média. Ficou só o **Melhor**, em letra maior, embaixo do relógio.
- `cv_ghost_times.h` foi apagado e nenhum tempo novo é guardado. O resto da parte 9 continua (Melhor maior, aviso em cima à direita).
- "Limpar gravações" ainda apaga os `times.txt` que a versão com média possa ter deixado.
- A versão com média está em `E:\Oficina das skins\copia-ghost-com-media`.

## Parte 11, no mesmo dia: a tecla da dica virou botão

- Na dica "Regravar: aperte F11 e carregue o save", a tecla agora é desenhada como botão, igual às de cima, e muda com a tecla escolhida no launcher.
- Nome de tecla comprido fica com letra menor em vez de sair do botão. Visto nos 13 idiomas e com F11, G, Page Down, Caps Lock e Backspace.
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-botao-dica`.

## Parte 12, no mesmo dia: "Melhor: 9.00" junto

- O número do melhor tempo saiu do canto direito e fica logo depois do nome, com dois pontos. Vale também para "Última".
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-melhor-junto`.

## Parte 13, no mesmo dia: cada número com o seu nome em cima

- Em cima do relógio: "TEMPO TOTAL" (ou "TEMPO DA SALA" no modo me espera). Em cima da diferença: "VOCÊ NA FRENTE" (verde) ou "VOCÊ ATRÁS" (vermelho).
- "Contra: melhor tempo" saiu do canto: a linha "Melhor:" ou "Última:" já diz contra qual tempo é. O canto agora só mostra os avisos de regravar.
- 2 textos novos nos 13 idiomas. Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-nomes`.
- Alinhamento: nome e número apoiados na mesma linha (relógio com a diferença, "Melhor:" com o tempo, e cada linha da tabela), medido por pixel em 720p, 1080p e 1440p.

## Parte 14, no mesmo dia: a tecla do aviso virou botão

- No aviso "Ghost · Desativado, não grava nada", a tecla de ativar aparece desenhada como botão, a que o jogador escolheu.
- O desenho do aviso fica em `libs/video/rsx_perf_overlay.c` (fora desta pasta). Os outros avisos continuam iguais.
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-aviso-tecla` (tem também o `rsx_perf_overlay.c`).

## Parte 15, no mesmo dia: a corrida inteira e a volta depois de morrer

- **Última sala:** ela não tem porta, por isso não era gravada. Agora é gravada quando a tela de ranking aparece
  (`CV_SRT_SCREEN` = 4 em `cv_version.h`, o mesmo sinal que o script do LiveSplit usa) e termina no último momento com controle.
- **Troca de personagem:** se os dados do jogo piscarem, a corrida espera e continua. Só recomeça se morrer, carregar um save
  ou se o relógio do jogo não seguir em frente.
- **Morreu e voltou:** o fantasma da corrida gravada aparece onde o jogador voltou, sai junto com ele e segue sem esperar, mesmo
  em "Não me espera". Arquivo novo: `cv_ghost_return.h`. O lugar é achado pelo relógio do jogo guardado no save; sem isso, pela
  posição (até 30 unidades do caminho gravado). Funciona também depois de fechar e abrir o jogo.
  - Se o save foi feito naquela corrida, vale quem chegou antes em cada porta. Se só passou por ali, a gravação do próprio
    save vem primeiro e a corrida completa o resto. F11 continua mandando em tudo.
  - Em "Me espera", a sala do save usa a corrida só enquanto não houver gravação própria.
  - Save numa sala que nunca foi terminada, ou por onde nunca passou, continua sem fantasma.
- As listas (`best.txt`, `last.txt`, `now.txt`) passaram para a versão 3, com o relógio do jogo na entrada de cada sala; as
  antigas continuam valendo. (O `from.txt` desta parte foi trocado pelos arquivos da parte 16.) A procura acontece uma vez por save carregado (10 a 30 ms).
- Testado em simulação, não no jogo: corrida de 200 salas (2 horas), troca de personagem de 4 jeitos, e 21 conferências de morrer e voltar.
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-corrida-inteira`.

## Parte 16, no mesmo dia: os pedaços viram uma corrida só, e a explicação do regravar

- O que é jogado a partir de um save volta para a corrida em que o save foi feito, até a do jogo novo: salas além do fim
  continuam a corrida, e quem chegou antes numa porta entra no lugar do mais lento. F11 entra mesmo mais lento, uma vez só:
  um tempo melhor feito depois não é desfeito. Outro caminho (porta errada) não mexe na corrida.
- O tempo total da corrida do zero passa a ser a soma dos pedaços; o que se perdeu morrendo não conta.
- Só vale para saves feitos em corridas gravadas a partir desta versão (precisa do relógio guardado na parte 15).
- Quando uma tentativa do zero termina mais rápida, ela entra inteira até ali, mesmo que uma sala do meio fosse mais rápida antes.
- Arquivos: `parent.txt` (de qual corrida é o save), `head.cvghost` (a sala até o save), `part.txt` (a tentativa como acabou,
  com a sala que não terminou). A junção roda quando a tentativa acaba (morte, save carregado, título). Código em `cv_ghost_return.h`.
- **Texto novo em 13 idiomas:** "Mais rápido? Regrava sozinho. Mais lento? Não muda." na caixinha, acima da dica do F11 (caixinha 17 mais alta), e uma
  linha igual nas dicas do launcher (quadro 21 mais alto). A tela do launcher não foi vista, só a largura do texto foi medida.
- Testado em simulação, não no jogo: jogo inteiro em 4 pedaços, melhorar, piorar, F11, save dentro de save, fechar no meio, porta errada.
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-emenda`.

## Parte 17, no mesmo dia: explicar que grava de porta a porta

- Enquanto grava (primeira passagem ou regravando), as duas linhas da caixinha dizem: "Grava da entrada da sala até a próxima porta." e
  "Passou na porta? Sala salva! Saiu antes? Não salva." Nos 13 idiomas, sem aumentar a caixinha.
- Quando há fantasma na sala, continuam as duas de antes ("Mais rápido? Regrava sozinho..." e a dica do F11).
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-porta`.

## Parte 18, no mesmo dia: tamanho e opacidade do painel, e barra de rolagem do launcher

- Speedrun Tools, no quadro do Ghost: "Tamanho do painel de tempos" (50% a 200%) e "Opacidade do painel de tempos" (0% a 100%), nos 13 idiomas.
  Mudam na hora; a roda do mouse anda de 5 em 5. A prévia da posição acompanha o tamanho, e o painel nunca passa da tela.
- A opacidade é só do fundo, as letras continuam cheias. Antes o painel usava a opacidade do SRT: quem nunca mexer na opção nova começa com esse valor.
- Guardado em `cv_launcher.ini`, `[ghost]`: `painel_tamanho`, `painel_opacidade`. No jogo: `CV_GHOST_PANEL_SCALE`, `CV_GHOST_PANEL_OPACITY`.
- A dica "aperte F11" tem agora o mesmo espaço dos dois lados do botão em qualquer tamanho.
- Barra de rolagem das páginas do launcher: de 6 para 14 de largura, cor mais clara, e a área de clique vai até a borda da janela.
- Conferido numa cópia do launcher (arrastar os controles e a barra; português, russo, alemão e árabe) e, no painel, por imagem. Falta ver no jogo.
- Voltar só esta parte: `E:\Oficina das skins\copia-antes-ghost-tamanho`.

## Parte 19, em 25/12/2026: o tempo do Ghost é o mesmo LRT do SRT, e a lista rola com o mouse

- O Ghost contava o tempo por conta própria e perdia uns 16 s numa partida inteira. Agora os dois usam um relógio só (`cv_lrt.h`):
  o relógio do jogo menos as portas e carregamentos. O tempo do SRT já estava certo e não mudou.
- Testado no laboratório: nove salas seguidas, diferença entre Ghost e LRT parada no mesmo valor (variação de 0,02 s).
- Gravações antigas continuam valendo, mas têm tempos um pouco menores que o real. Para comparar certo, gravar uma corrida nova.
- Carregando um save, o total do Ghost conta a partir do save; o LRT mostra a partida inteira.
- Lista de salas do painel: com o mouse em cima, a rodinha sobe e desce por todas as salas, com uma barrinha ao lado.
- A pedido do Gabriel, a barrinha ficou mais grossa (de 2,5 para 6) e dá para segurar e arrastar. O resto da caixa continua mudando ela de lugar.
- Voltar só esta parte: `E:\LAB-CodeVeronica\copia-projeto-antes-lrt`.
