# Câmera livre (25/12/2026)

Opção na página **Cheats** do launcher, desligada de fábrica. Com ela ligada, a tecla **−** (dá para trocar em Atalhos) ou
R1+R2+L1+L2+↑ no controle solta a câmera durante o jogo. O personagem fica parado; apertar de novo volta exatamente à câmera do jogo.
Lançada na v3.0.1.

## Controles
| | Teclado e mouse | Controle |
|---|---|---|
| Voar para onde olha | W A S D | analógico esquerdo |
| Devagar (segurar) | Shift | L2 / LT / ZL |
| Virar | mouse | analógico direito |
| FOV (zoom) | rodinha | direcional ↑ / ↓ |
| Ocultar / mostrar as dicas | H | △ / Y / X |
| Sair | − | ○ / B / A |

- **Pose de mira:** quem estiver mirando ao ligar continua mirando até sair, sem segurar nada.
- **Caixa de dicas**, à direita: aparece quando algo se mexe, some 2,5 s depois. Troca entre teclado e controle sozinha. 13 idiomas.
- F10 tira a foto sem a caixa. Combina com "Inimigos parados" (tecla 0).
- Fora da sala é vazio ou preto: o jogo só tem cenário onde a câmera dele olha.
- Porta, menu, cena ou outra sala: a câmera do jogo volta sozinha, e a livre recomeça na sala nova se ainda estiver ligada.

## Como funciona
- Uma rotina só do jogo (EU 00034478, US 00034078, JP 00034020) monta toda a visão. Voando, ela recebe a posição e os ângulos
  do jogador só durante a chamada e os valores do jogo voltam logo depois. Por isso sala, personagens, sombras e itens andam juntos.
- A posição inicial é a do desenho (ponto − direção × distância), não a de +0x24: com distância, aquela vem com a profundidade invertida.
- As peças da sala escondidas por câmera (`sala+0x118`) ficam como o jogo quer perto do ponto inicial e todas visíveis longe dele.
- Arquivos: `cv_free_camera.h` (chaves), `cv_free_camera_fly.h` (voo), `cv_free_camera_tips.h` (caixa), `launcher_cheats_i18n.h` (textos).

## Peso (1080p x 1,5, FPS livre, mediana de 3)
| Sala | v3.0.0 | desligada | ligada, sem voar | voando |
|---|---|---|---|---|
| 0-3 (zumbis) | 356 | 353 | 351 | 353 |
| 7-6 (Chris) | 382 | 380 | 399 | 386 |

Diferenças dentro da variação entre rodadas (até uns 60 FPS na sala 7-6).

## Testado no laboratório (versão japonesa)
Claire, Chris e Steve; pose de mira; zumbi parado; FOV fechado e aberto; 30 FPS e suavizado; troca de sala voando; caixa nos 13 idiomas e
com PlayStation, Xbox e Switch; páginas Cheats e Atalhos. O Gabriel testou no jogo e gostou; ele achou
esquerda e direita invertidas (corrigido, mouse e controle) e pediu o andar devagar (1/5 da velocidade). Depois testou de novo e aprovou. Europeia e americana conferidas em uma sala cada. Não fotografada com skin.

Com SRT e Ghost abertos juntos (sala 0-3, 9 rodadas): v3.0.0 287, v3.0.1 289; a mesma v3.0.0 repetida como controle deu 304, então o PC varia uns 6% sozinho.
