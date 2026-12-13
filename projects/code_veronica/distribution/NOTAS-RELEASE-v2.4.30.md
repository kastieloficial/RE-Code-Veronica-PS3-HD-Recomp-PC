# CodeVeronica-PC-v2.4.30

## English

- **The cutscene black bars no longer flicker at 60 FPS.** In the 3D cutscenes with 60 FPS on, the black bars at the top and bottom could blink, because the extra frames the port draws between the game's own frames were drawn without them. The port now draws the bars with the game's own routine on every frame, so they show (and fade in and out) exactly as at 30 FPS. The "Remove cutscene black bars" option is unchanged.
- **The moon and the clouds in Chris's jet take-off now show correctly.** In that cutscene the sky sometimes used a different texture layout, so the moon appeared as a square and the clouds were missing during the climb. The port now reads the right part of the texture for those two pieces of the sky only. No game image is shipped.
- **Safer saves, with automatic backups.**
  - Saves are now written to a temporary file first and only then swapped in, so a save that fails halfway (antivirus, cloud sync, a locked file, a full disk) no longer damages the save that was already there.
  - If the save file is briefly locked by another program, the port waits and tries again, both when saving and when loading, instead of failing at once.
  - After every save, a copy of your save goes to the **"Backup dos Saves"** folder, next to your saves, keeping the last 10 copies per game. A `LEIA-ME.txt` there explains how to put a copy back.
  - If a save still fails, `run-log.txt` now says why (file in use, access denied, disk full, cloud sync not running...).
- **PT-BR subtitle corrections** in several cutscenes (Claire and Steve, Chris and Steve, Wesker and Alexia, the opening and others).
- Nothing else changes in gameplay, frame rate or the other options.

## Português

- **As faixas pretas das cutscenes não piscam mais em 60 FPS.** Nas cutscenes em 3D com 60 FPS ligado, as faixas pretas de cima e de baixo podiam piscar, porque os quadros extras que o port desenha entre os quadros do jogo saíam sem elas. Agora o port desenha as faixas com a própria rotina do jogo em todos os quadros, então elas aparecem (e somem aos poucos) igual em 30 FPS. A opção "Remover faixas pretas das cutscenes" não muda.
- **A lua e as nuvens na decolagem do jato do Chris agora aparecem certas.** Nessa cutscene o céu às vezes usava outra organização da textura: a lua aparecia como um quadrado e as nuvens sumiam durante a subida. Agora o port lê a parte certa da textura só para essas duas partes do céu. Nenhuma imagem do jogo é distribuída.
- **Saves mais seguros, com backup automático.**
  - O save agora é gravado primeiro num arquivo temporário e só depois troca o antigo, então um save que falha no meio (antivírus, sincronização com a nuvem, arquivo travado, disco cheio) não estraga mais o save que já existia.
  - Se o arquivo do save estiver travado por outro programa por um instante, o port espera e tenta de novo, tanto ao salvar quanto ao carregar, em vez de falhar na hora.
  - Depois de cada save, uma cópia vai para a pasta **"Backup dos Saves"**, ao lado dos seus saves, guardando as 10 últimas cópias de cada jogo. Um `LEIA-ME.txt` lá dentro explica como colocar uma cópia de volta.
  - Se um save ainda falhar, o `run-log.txt` agora diz o motivo (arquivo em uso, acesso negado, disco cheio, sincronização da nuvem parada...).
- **Correções nas legendas em português** em várias cutscenes (Claire e Steve, Chris e Steve, Wesker e Alexia, a abertura e outras).
- Nada mais muda na gameplay, no FPS nem nas outras opções.
