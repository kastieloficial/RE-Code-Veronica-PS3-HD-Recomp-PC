# CodeVeronica-PC-v2.4.28

## English

- **Finished the fix for the crash when closing the game or the launcher.** v2.4.27 fixed one cause of the access violation (`0xC0000005`) on exit, but other cached launcher images and fonts could still trigger it (issues #68 and #69). The launcher no longer shuts down the drawing library (GDI+) on close, so none of them can crash at exit. Windows may also have felt briefly slow right after closing, because of the error report; that should be gone too.
- Nothing changes in gameplay, graphics, frame rate or saves.

## Português

- **Completa a correção do erro ao fechar o jogo ou o launcher.** A v2.4.27 corrigiu uma das causas da violação de acesso (`0xC0000005`) na saída, mas outras imagens e fontes guardadas pelo launcher ainda podiam dispará-la (issues #68 e #69). O launcher não desliga mais a biblioteca de desenho (GDI+) ao fechar, então nenhuma delas trava mais na saída. O Windows também podia ficar lento por um instante logo depois de fechar, por causa do relatório de erro; isso também deve sumir.
- Nada muda na gameplay, nos gráficos, no FPS nem nos saves.
