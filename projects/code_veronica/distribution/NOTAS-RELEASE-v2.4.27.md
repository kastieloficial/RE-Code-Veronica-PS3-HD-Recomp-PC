# CodeVeronica-PC-v2.4.27

## English

- **Fixed a crash when closing the game.** On exit, Windows reported an access violation (`0xC0000005`), and launchers such as Recomp Launcher showed it as a crash (issues #68 and #69). The cause was a small image cache for the keyboard key icons, released after the drawing library had already shut down. It is no longer released at exit.
- Nothing changes in gameplay, graphics, frame rate or saves.

## Português

- **Corrigido um erro ao fechar o jogo.** Na saída, o Windows registrava uma violação de acesso (`0xC0000005`), e launchers como o Recomp Launcher mostravam isso como travamento (issues #68 e #69). A causa era um pequeno cache de imagens dos ícones de teclas, liberado depois que a biblioteca de desenho já tinha sido desligada. Ele não é mais liberado na saída.
- Nada muda na gameplay, nos gráficos, no FPS nem nos saves.
