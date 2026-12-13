# Coisas que piscam ou somem em 60 FPS: causa e como corrigir

Guia para quando algum elemento da tela (faixa, número, ícone, texto) pisca,
some ou aparece só às vezes **com 60 FPS ligado**, e em 30 FPS fica normal.

## A causa (quase sempre a mesma)

O jogo roda a lógica a 30 Hz. Em 60 FPS nativo, entre dois passos do jogo, o
port **refaz a cena** num quadro extra (`render_scene_between_ticks` em
`cv_smooth_animation.h`). Para refazer, ele limpa a camada 2D (`000155D0`) e
chama de novo as rotinas que desenham a cena.

Tudo que o jogo desenha **dentro do passo da lógica**, ou depois da cena, e que
o quadro refeito não chama de novo, fica faltando só nos quadros refeitos.
Resultado: aparece num quadro e some no outro, ou seja, **pisca**.

O pisca fica pior num PC que oscila perto de 35 FPS. Abaixo disso o port
desliga o quadro refeito (`consecutive_ticks>=2` em `render_scene_between_ticks`)
e, quando o FPS volta, liga de novo. Cada troca muda o que aparece na tela.

## A correção certa (na raiz)

**Chamar a própria rotina do jogo no quadro refeito**, com as mesmas condições
e os mesmos argumentos que o jogo usa, logo depois de `CV_SCENE_FN_00146BE0`
em `render_scene_between_ticks`. Os endereços de cada região ficam em
`cv_scene_region.h` (JP, US e EU).

Não fazer:
- desenhar por cima uma cópia feita pelo port, só no 60 FPS (dá dois desenhos
  diferentes trocando e piscando);
- regras por imagem ou por sinais da tela (remendo, falha em algum caso).

## Casos já corrigidos

| Elemento | Rotina do jogo (JP / US / EU) | Condição | Detalhes |
|---|---|---|---|
| Faixas pretas das cutscenes (letterbox) | `0018FFA8` / `00190010` / `001919A8`, com r31 = `0xA80000` (JP/US) ou `0xA90000` (EU) | opacidade em `system+0x2A644` > 0 | `FAIXAS-PRETAS-LETTERBOX.md` |
| Timer da autodestruição e relógio do Battle Game | desenho dos números `00161C80` / `00161BD0` / `00162F28`; checagem `00145F5C` / `00145D34` / `00146A2C` | ver abaixo | rotina do passo: `001B1360` / `001B12B8` / `001B2D28` |

### Timer (autodestruição e Battle Game)

A rotina do passo (US `001B12B8`) desconta o tempo e, no fim, desenha os
números. O quadro refeito repete só o desenho:

- **Autodestruição:** se `system+0x1B174` (tempo restante, 60 por segundo) não
  é zero e `system+0x80` tem o bit `0x200`: chama a checagem com
  r3 = `system+0x1A0`, r4 = `0x15D`. Se ela devolver 0, desenha com
  r3 = ponteiro para `{222.0, 76.0}` (posição em 640x480), r4 = 7 (estilo),
  r5 = tempo, r6 = 2 se o tempo < `system+0x1B178`, senão 3, e
  f1 = o float da escala (JP `0x1B135C`, US `0x1B12B4`, EU `0x1B2D24`).
- **Battle Game:** se `system+0x9C` == 3, `system+0x80` tem `0x200`,
  `system+0x68` não tem `0x80` e `system+0x6C` tem `0x80000000`: desenha
  `system+0x8B0` com os mesmos argumentos e r6 = 3.

As três regiões têm o mesmo código nessa rotina; só muda o endereço do ponteiro
`system` (`CV_SCENE_SYSTEM`).

**Visual atual (13/12/2026):** a rotina de desenho dos números é interceptada
(`cv_original_00161C80` / `00161BD0` / `00162F28`, via
`tools/cv_appearance_hooks.py`). Quando a chamada é a do timer (posição
`{222, 76}`, estilo 7), o port não desenha os números do jogo: guarda o tempo e
`cv_combat_hud.cpp` desenha o timer do port no mesmo lugar
(x = largura/2 + (222 - 320) * altura/480, y = 76 * altura/480, dígito com 25/480
da altura), na resolução do jogo, em 30 e em 60 FPS. A contagem continua sendo
do jogo. Para voltar aos números originais, basta chamar a original nesse caso.

## Como achar a rotina de um elemento novo

1. **Saber onde o jogo guarda o dado do elemento** (tempo, opacidade, estado).
   Se não souber, comparar a memória a cada quadro em 30 FPS com "o elemento
   está na tela?" e ver qual bit ou valor acompanha (foi assim com as faixas:
   `cv_letterbox_flag_scan`, só para diagnóstico).
2. **Procurar no código traduzido quem lê esse endereço.** Os deslocamentos
   grandes aparecem como `| 0xB174` depois de `0x1 << 16` (exemplo:
   `system+0x1B174`). Com `PPU_RWATCH` no endereço dá para ver em tempo real
   quais funções leem.
3. **Separar quem só calcula de quem desenha.** A que desenha chama uma rotina
   de 2D (números, retângulos, sprites) com posição e cor.
4. **Achar a mesma função nas outras regiões** comparando o corpo traduzido com
   endereços, `func_` e `loc_` trocados por marcadores. Se as linhas baterem,
   é a mesma.
5. **Repetir só o desenho no quadro refeito**, com as mesmas condições, e
   colocar os endereços em `cv_scene_region.h`.
6. **Testar em 60 FPS e em 30 FPS**, passando por portas, mira, cenas e
   menus. Se der, testar também num PC que não segura 60 FPS.

## Esconder um desenho do jogo sem mexer na lógica

Para trocar só o visual (exemplo: o timer com outro desenho), intercepte a
**rotina de desenho**, não a de lógica: `tools/cv_appearance_hooks.py`
renomeia a função do jogo para `cv_original_<endereço>` e o port define a
própria. Reconheça a chamada pelos argumentos (posição e estilo) e chame a
original para todo o resto. A lógica (contagem, fim do tempo, avisos) continua
igual.
