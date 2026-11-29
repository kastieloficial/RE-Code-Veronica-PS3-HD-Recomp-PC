# v2.4.3 — Falling rain restored and a larger shader pre-compile list / Chuva caindo de volta e lista maior de pré-compilação de shaders

## English

**Falling rain is back (reported by a player, issue #59)**
- The rain streaks falling in outdoor areas — starting with the very first area of the game — were never drawn. The game draws them as short lines, sent in a format the renderer was skipping, so only the splashes on the ground showed up.
- These lines are now drawn, as thin strips one original-resolution pixel wide that scale with your render resolution, so the rain looks the same at 720p and at 4K, like on the original hardware.
- Only rain lines are affected: everything else is drawn exactly as before, and the cost is a couple of extra draws per frame in rainy areas.

**Shader pre-compilation**
- The shader list compiled on your PC before gameplay grew from 6,294 to 6,854 pipelines, including the new rain pipeline, so fewer first-time stutters in areas seen for the first time.

Downloads: extract the complete **CodeVeronica-PC-v2.4.3.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, 3D models, saves or personal settings are included.

## Português

**A chuva caindo voltou (relatado por um jogador, issue #59)**
- Os traços de chuva caindo nas áreas externas — a começar pela primeira área do jogo — nunca eram desenhados. O jogo desenha a chuva com linhas curtas, enviadas num formato que o renderizador pulava, então só os respingos no chão apareciam.
- Agora essas linhas são desenhadas, como tiras finas de um pixel da resolução original que acompanham a sua resolução, então a chuva fica igual em 720p e em 4K, como no console original.
- Só as linhas da chuva mudaram: todo o resto é desenhado exatamente como antes, e o custo é de um ou dois desenhos a mais por quadro nas áreas com chuva.

**Pré-compilação de shaders**
- A lista de shaders compilada no seu PC antes do gameplay passou de 6.294 para 6.854 pipelines, incluindo o da chuva, então há menos travadinhas da primeira vez em áreas novas.

Downloads: extraia o **CodeVeronica-PC-v2.4.3.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo 3D, save ou configuração pessoal acompanha o pacote.
