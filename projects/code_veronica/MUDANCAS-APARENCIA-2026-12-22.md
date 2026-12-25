# O que mudou na aba Aparência (22/12/2026)

Tudo aqui está nas três versões e no commit local de 24/12/2026: sem envio ao GitHub e sem versão nova lançada.
Compilada só a versão japonesa, para teste (`build-release/bin/CodeVeronicaPort_JP.exe`).

## 1. Travada na primeira troca de skin

**Problema:** o jogo só começava a preparar as skins quando a aba Aparência era aberta. Quem trocava antes de
terminar ficava com o jogo parado. Além disso, uma skin segurava a fila de todas as outras, e a mesma imagem
grande era aberta uma vez para cada peça da roupa.

**O que mudou:**
- As skins começam a ser preparadas assim que o jogo abre, em segundo plano e com prioridade baixa.
- Cada skin tem a sua vez separada: esperar por uma não segura as outras.
- As texturas da imagem do menu só são abertas quando essa imagem é criada. Não ficam mais na memória.
- Se a pasta de skins mudar com o jogo aberto antes de entrar na aba, ela é lida de novo. Se não mudou, nada é refeito.
- A imagem do menu é desenhada sem segurar a escolha da aparência.

**Medido neste PC, com 9 skins e tudo do zero (tempo da primeira troca):**

| Situação | Antes | Depois |
|---|---|---|
| Abriu o menu e trocou na hora | 5,4 s | 0,9 s (só se for nos primeiros segundos do jogo) |
| Jogo aberto há 10 segundos | não medido (nada era preparado antes de abrir a aba) | 0,15 s |

**Arquivos:** `cv_appearance_skins.cpp` e `.h` (`ensure`, `refresh`, `prepare_early`, `folder_stamp`,
`load_preview_parts`), `cv_appearance_runtime.cpp` (uma linha em `frame()` que chama `prepare_early`),
`cv_appearance_menu_preview.cpp` (`build_runs_for`).

## 2. Imagem da aba Aparência

- **Linha escura na perna:** a textura das peças era reduzida para 128 só para essa imagem, e as cores vazavam
  na emenda. Agora usa 1024.
- **Furinhos no corpo:** a imagem agora esconde partes do corpo com a mesma regra do jogo (o triângulo inteiro).
- **Perna acabando antes da saia (Claire Fantasia de Natal):** a coxa da skin afina em cima para não furar a saia
  no jogo. A imagem passou a aceitar um arquivo opcional `pecaN_previa.obj`, usado **só na imagem**. Foram criados
  `peca11_previa.obj` e `peca12_previa.obj` na pasta dessa skin. A roupa no jogo não mudou.
- As imagens guardadas são refeitas sozinhas uma vez (`picture 2` em `preview_key`). Se o desenho da imagem mudar
  de novo no futuro, aumentar esse número.

## 3. Zumbis fora da lista de personagens

Saíram os **26 zumbis**. Ficaram: Claire (original e alternativa), Chris, Steve, Wesker, Alexia (primeira forma e
humana), Alfred (normal e ferido), Rodrigo e todas as skins.

**Arquivos:** `cv_appearance_catalog.h` (lista) e `cv_appearance_prepare.cpp` (`selections`, mesma ordem da lista).
As duas listas precisam ter sempre a mesma ordem. Os cinco primeiros personagens têm posição fixa: não mexer neles.

## 4. Skins (só arquivos, sem código)

- Chris Kill Bill: removida.
- Claire Kill Bill: cós da calça e barra da jaqueta com volume, sombra na pele.
- Chris Halloween e Claire Halloween: fresta do chapéu fechada.
- Claire Agente Secreto: óculos um pouco mais alto.

- Chris Fantasia de Natal: ao arrastar caixas o joelho abria e aparecia o vazio dentro do casaco. A calça agora é a perna do
  próprio jogo pintada, com barra de pelo nova e forro dentro do casaco; 1.909 triângulos. Peça vermelha por cima da coxa aparecia mais clara no jogo: ficou só a listra preta e uma tampa pequena,
  escurecida, no buraco do coldre. Cópia de antes:
  `E:\Oficina das skins\copia-antes-natal-joelho`.
- Fantasias de Natal da Claire e do Chris: ganharam as texturas de cena (`[cena]`); sem elas o corpo sairia preto nas cenas.
- Claire Halloween: laço encostado na faixa e com nó, sem rabo de cavalo, seis amuletos espalhados em volta da aba do
  chapéu (pentagramas, luas, estrelas e cruz invertida), presos por baixo dela. Bota sem a ponta enrolada.

## 5. Textura de uma skin aparecendo em outra

**Problema:** as skins da Claire dividem 4 lugares no jogo (as do Chris, outros 4). O nome das texturas vinha do
lugar, não da skin. O jogo guarda cada textura pelo nome e, se o nome repete, devolve a que já está na memória.
Com 5 skins da Claire, a quinta entrava no lugar da primeira e vestia a textura dela, e daí em diante todas erravam.
O defeito já existia; só aparece com 5 skins ou mais do mesmo personagem.

**O que mudou:**
- Cada skin tem um nome próprio, tirado do conteúdo dela: `cvskin_xxxxxxxx.arc` em `appearance_cache`.
- As texturas do corpo, iguais em todas, têm um nome só e são carregadas uma vez.
- Ficam guardados os 40 arquivos de skin mais novos; os mais antigos são apagados. Os `cvskin34` a `cvskin41`
  antigos não são mais usados.
- A imagem do menu não mostra mais o rabo de cavalo nas skins que o escondem (`sem_rabo=1`).

**Arquivos:** `cv_appearance_prepare.cpp` e `.h` (`appearance_resource_name`, `skin_stem`, `skin_archive`,
`keep_newest_skins`), `cv_appearance_skin_data.cpp` e `.h` (`slot_tag`), `cv_appearance_runtime.cpp`
(`right_resource`, `resolved_path`), `button_icons.cpp` (`overlay`), `cv_appearance_skins.cpp`,
`cv_appearance_menu_preview.cpp` e `cv_appearance_assets.h` (cabelo na imagem).

**Teste:** programa que imita a memória do jogo e troca as skins em várias ordens. Código antigo: 30 de 57 trocas
com a textura de outra skin. Código novo: 332 trocas, nenhuma errada.

## 6. Pacote e launcher prontos para a próxima versão

- `skins-incluidas` tem as 9 skins atuais, agora com as duas Fantasias de Natal.
- `cv_retired_skins.h` (novo) e `install_included_skins()` em `launcher.cpp`: quem atualiza perde as quatro skins
  retiradas (Claire - Bruxa Rubra, Claire Terno Scarpin, Chris Terno Preto e Kill Bill antiga). Só sai a que estiver
  igual à que o port instalou; skin mudada pelo jogador, ou feita por ele com o mesmo nome, fica.
- `kRevision` foi de 4 para 5, para as skins corrigidas chegarem a quem já tem o jogo.
- Teste em cópias da instalação real da v2.7.9: quem atualiza, quem mudou uma skin, download novo e arquivo preso por
  outro programa. Os quatro passaram.

## 7. O save do F7 guarda a roupa

- Salvar pelo F7 grava a roupa da Claire, do Chris e do Steve (skin ou outro personagem). Carregar devolve as três.
- Skin apagada ou renomeada: aquele personagem volta para a roupa original; o save carrega normalmente.
- Save feito antes desta mudança: não tem roupa gravada, fica a que estiver em uso.
- Save da máquina de escrever (`DATA0.DAT`): não muda.
- O arquivo tem o mesmo tamanho e a mesma versão: a roupa vai num espaço vazio do cabeçalho (bytes 64 a 99), e as
  versões antigas do port continuam lendo. A skin é guardada pelo nome (`nome=` do `skin.ini`), não pela posição na lista.

**Arquivos:** `cv_save_outfit.h` (novo: o que vai no save), `cv_save_library.cpp` (grava e lê), `cv_appearance_menu.cpp`
(`outfit_capture` e `outfit_apply`), `cv_appearance_runtime.cpp` e `.h` (`request_for_load`: a roupa entra junto com o
personagem, na carga da sala), `cv_appearance_skins.cpp` e `.h` (`find`).

**Teste:** 23 roupas gravadas e devolvidas iguais, skin apagada, modelo que não existe, save sem roupa, dado estragado;
arquivo novo lido pelo código antigo e o contrário. Os 282 saves existentes têm esse espaço vazio. Falta ver no jogo.

**Voltar atrás:** `E:\Oficina das skins\copia-antes-roupa-no-save`.

## 8. Skin com problema não derruba o jogo

- O preparo das skins roda em segundo plano sempre que o jogo abre. Um erro inesperado ali fecharia o jogo, mesmo com a
  roupa original. Agora o erro é anotado no log e o jogo continua.
- Uma pasta de skin com nome em japonês, ou um `skin.ini` salvo em ANSI com acento no nome de um arquivo, fazia todas as
  skins sumirem do menu. Agora a de nome japonês funciona e a do `skin.ini` errado fica de fora sozinha.

**Arquivos:** `cv_appearance_skins.cpp`, `cv_appearance_skin_data.cpp` e `cv_appearance_menu_preview.cpp`.

**Teste:** sete tipos de skin quebrada junto com duas boas: as boas sempre aparecem e vestem. Erro forçado no preparo:
o código anterior fecha, o novo continua. As trocas (232) e a roupa no save (23 casos) seguem sem erro.

**Voltar atrás:** `E:\Oficina das skins\copia-antes-protecao` (inclui o jogo japonês de antes).

## 9. Roupa nas cenas e perna da Claire de Natal (só arquivos das skins)

- Nas cenas o jogo usa outros bonecos (`en91a00` da Claire, `en92a00` do Chris), sem as peças 3D. A pintura do corpo cai
  neles do mesmo jeito que no corpo normal.
- Natal da Claire e do Chris: roupa das cenas pintada de novo, direto no corpo. Antes as cores vinham das peças e borravam.
- Sapato original nas cenas: Claire de Natal, Agente Secreto e Traje Listrado. Chris de Natal: bota e coldre originais.
- Retoques nas cenas: nuca do Agente Secreto da Claire, decote do Traje Listrado e gola do Halloween do Chris.
- Claire de Natal na jogabilidade: a coxa sobe mais e a saia ganhou um forro vermelho escuro por dentro (câmera baixa).
- Sem mudança: os dois do Chris que já estavam prontos (Smoking e Agente Secreto), Kill Bill e Halloween da Claire.

**Scripts:** `skin_studio/blender/fontes/retoques` (`s_natal_cena.py`, `s_cena_retoques.py`, `s_natal_claire_forro.py`).

**Voltar atrás:** `E:\Oficina das skins\copia-antes-cenas`.

## 10. Roupa original do jogo nas cenas (sete skins novas)

- As skins novas aparecem só na jogabilidade; nas cenas fica a roupa original do jogo. Liga com `roupa=original` dentro de
  `[cena]`, no `skin.ini`. Substitui a pintura de cena do item 9.
- Smoking e Agente Secreto do Chris não têm essa linha: continuam iguais, na jogabilidade e nas cenas.
- Como funciona: o corpo da jogabilidade usa uma cópia da textura com um ponto invisível trocado (`sg00`/`sg01`). A skin troca
  só essa cópia; o boneco da cena usa a textura sem marca. Vale para as texturas que a cena usa (Claire 0, 3, 4; Chris 0, 1, 2, 5).
- Mãos do Chris (Natal e Halloween): a mão das armas usa a mesma textura da cena, então agora mostra a luva original do jogo.
  As mãos da Claire não mudam.
- Skin sem peças 3D ignora a opção. Pelo menos uma textura da skin não pode ser `original`: com todas, o jogo recusa a skin.

**Arquivos:** `cv_appearance_skin_data.cpp` e `.h` (lê a opção), `cv_appearance_prepare.cpp` e `.h` (marca a cópia),
`cv_appearance_skins.cpp` (troca só a cópia marcada).

**Teste (fora do jogo):** cena original nas 38 salas da Claire e 22 do Chris com as sete; as duas antigas idênticas a antes;
232 trocas sem mistura; roupa no save do F7 23 de 23; sete tipos de skin com defeito sem fechar o jogo. Falta ver no jogo.

**Voltar atrás:** `E:\Oficina das skins\copia-antes-roupa-original` (código, skins e executáveis).

## 11. Risco na barriga da Claire Agente Secreto (só arquivos das skins)

- Linha escura em volta da cintura: a pele do quadril fica na borda de cima da `tex0003` e, na redução da imagem, puxava o
  preto da borda de baixo. O espaço vazio agora tem a cor da pele vizinha.
- Mesma limpeza na `tex0003` da Claire Kill Bill e em volta da orelha do Chris Fantasia de Natal (`Cena_tex0002`).
- Os pontos que o corpo usa não mudaram. Script: `retoques/s_borda.py`. Voltar atrás: `E:\Oficina das skins\copia-antes-emenda`.

## 12. Casaco e abas do Chris Halloween (só arquivos da skin)

- O quadril do corpo furava o casaco e as abas, logo abaixo do cinto. As peças 3 a 7 (casaco, abas da frente e cauda) ganharam
  folga por fora do corpo e o topo das abas passou para baixo do casaco. Mesmos triângulos, mesma textura.
- Script: `retoques/s_hw_chris_abas.py`. Voltar atrás: `E:\Oficina das skins\copia-antes-abas`.

## Outros arquivos mexidos

`cv_appearance_prepare.h`, `cv_appearance_runtime.h`, `cv_appearance_skin_data.h` e `cv_appearance_skins.h` acompanham os `.cpp` de
mesmo nome citados acima. `APPEARANCE.md` teve a lista de personagens corrigida (sem os zumbis).

## O que foi testado

- As 9 skins geradas pelo código antigo e pelo novo saíram **idênticas, byte a byte** (modelo e textura), antes da
  mudança do item 5, que troca os nomes de propósito.
- Wesker, Alexia (2), Alfred (2) e Rodrigo também saíram idênticos.
- 880 escolhas de skin seguidas, com a pasta mudando ao mesmo tempo: nenhuma falha.
- Fechar o programa no meio da preparação (5 momentos diferentes): fechou sem erro.
- A conta que percorre a lista do menu, nas três linhas e nos dois sentidos: passa por todos, sem repetir nem pular.

Esses testes foram feitos com programas separados que usam o mesmo código. **Falta testar dentro do jogo.**

## Antes de lançar uma versão

- (feito em 24/12/2026) Compilar também as versões europeia e americana.
- (feito) Atualizar os README.

## Sapato da Claire Fantasia de Natal

- Havia buracos entre o sapato e a sola (a sola não tinha tampa e não encostava): dava para ver o chão através dele.
- Sola nova, inteira e com tampa, nas peças 15 e 16. Mesma pintura; 1.973 triângulos no total (eram 1.999).
- Trocado no jogo, em `skins-incluidas` e na cópia leve. Script: `skin_studio/blender/fontes/retoques/sola/sola.py`.
- Voltar: `D:\Ferramentas\Claire de Natal antes da sola nova (guardada)`.

## Laço do sapato da Claire Fantasia de Natal (23/12/2026)

- Os pedacinhos soltos no sapato não pareciam um laço. Saíram, e entrou um laço de verdade: duas voltas, nó e duas pontas.
- O laço fica preso no sapato (peças 15 e 16). Antes ficava preso na canela (peças 13 e 14).
- Pintura (`pecas.png`): a meia ficou branca até a costura, e a parte da perna dentro do sapato ficou da cor do sapato, porque aparecia um risco vermelho.
- Continua com 1.973 triângulos. Trocado no jogo, em `skins-incluidas` e na cópia leve. Script: `skin_studio/blender/fontes/retoques/sola/laco.py`.
- Conferido na simulação, parada, andando e correndo. Quando ela dobra muito o pé, a canela esconde o laço por um instante. Falta ver no jogo.
- Voltar: `D:\Ferramentas\Claire de Natal antes do laco novo (guardada)`.

## Imagem de todas as skins, para o lançamento (23/12/2026)

- Nove skins lado a lado, de frente, com mãos, fundo e nome: `D:\Ferramentas\Skins para o lancamento`. Tem versão sem nome e uma imagem de cada.
- Só imagens. Nada do jogo mudou. Os fundos foram desenhados do zero.
- As mãos têm as luvas originais, porque o jogo ignora a textura de mão da skin.
- Refazer: `E:\Oficina das skins\imagem-lancamento`, nesta ordem: `dados.py`, `foto.py` (no Blender), `fundo.py`.

## Claire Halloween: manchas, faixa e pentagrama (23/12/2026)

- **Manchas:** o brilho pintado no tecido parecia sujeira no escuro. Preto igualado no casaco, na barriga, nas costas e, mais de leve, nas mangas e no chapéu.
- **Cinto:** a argola virou um pentagrama dourado, um pouco maior. Ideia do Kastiel.
- **Faixa do cinto e fita do laço:** o casaco e o corpo furavam a faixa e deixavam a beirada torta. Agora ficam por fora em toda a volta.
- **Casaco e saia:** calça e saia de dentro furavam o casaco. As peças abriram um pouco, mais atrás. Ainda pode furar um pouco em alguns movimentos, mas a cor é a mesma e não aparece na simulação.
- **Bordas vermelhas:** a de cima ficou reta e na largura da de baixo; na ponta da barra as linhas não passam mais uma da outra.
- **Saia de dentro:** o topo aparecia solto na barriga. Entrou um pano liso do cinto até a barra do casaco, e a saia ganhou uma fenda no meio com borda vermelha (ideia do Kastiel).
- 48 triângulos a mais (1.486 nas peças) e mesmo `skin.ini`. Mudou: `pecas.png`, `Corpo_tex0000.png`, `Corpo_tex0003.png` e `peca4` a `peca9`.
- Colocado só em `F:\Code.Veronica.Recomp.Release.v1.0\bin\mods\skins`, para ele ver. O projeto, `skins-incluidas` e o pacote (v2.9.4) ainda têm a antiga.
- Se aprovar: copiar a pasta nova para esses lugares (em `skins-incluidas` o `skin.ini` se chama `skin.cvskin`), subir o `kRevision` do launcher de 5 para 6 e refazer a imagem do lançamento.
- Versão nova: `E:\Oficina das skins\claire-halloween-sem-manchas`. Scripts em `skin_studio/blender/fontes/retoques`: `bruxa2.py` (pintura e pentagrama) e depois `s_hw_claire_abas.py` (folgas).
- Voltar: `D:\Ferramentas\Claire Halloween com as manchas (guardada)`.

## Chris Halloween: peito, abas, cauda e pentagrama (23/12/2026)

- **Peito:** as curvas vermelhas pareciam sutiã. Saíram, com os arabescos, e entraram duas linhas retas em V.
- **Cinto:** a fivela virou um pentagrama dourado, como o da Claire.
- **Abas da frente:** tirados o vermelho e o botão da parte que fica por baixo do casaco, que apareciam como ponta solta.
- **Cauda:** ganhou uma fenda no meio com borda vermelha, porque cada metade segue uma perna e a barra ficava desencontrada.
- **Casaco:** abriu um pouco atrás, onde a cauda furava a barra dele.
- **Manchas:** brilho pintado retirado do casaco, da calça, das mangas e das ombreiras. O chapéu não mudou.
- Mesmos triângulos (1.936 nas peças) e mesmo `skin.ini`.
- Colocado só em `F:\Code.Veronica.Recomp.Release.v1.0\bin\mods\skins`, para ele ver. Se aprovar, fazer junto com a Claire Halloween (projeto, `skins-incluidas`, `kRevision` 6 e imagem do lançamento).
- Versão nova: `E:\Oficina das skins\chris-halloween-novo`. Scripts em `skin_studio/blender/fontes/retoques`: `feiticeiro2.py` e depois `s_hw_chris_cauda.py`.
- Voltar: `D:\Ferramentas\Chris Halloween antes dos ajustes (guardada)`.

## Como voltar atrás

Cópia de tudo como estava antes, incluindo o jogo japonês já compilado:
`E:\Oficina das skins\copia-antes-da-travada`

Só o item 5: `E:\Oficina das skins\copia-antes-da-mistura` (inclui `button_icons.cpp`).

1. Copiar os arquivos `cv_appearance_*` dessa pasta para `projects/code_veronica`.
2. Copiar `CodeVeronicaPort_JP.exe` para `build-release/bin`.
