# v2.4.25 — Shooting FPS fix and updated skins / Correção de FPS ao atirar e skins atualizadas

## English

**Frame rate when shooting**
- Skins with 3D pieces (shoes, hats, capes...) could drop the frame rate when shooting, because every triangle of a piece was drawn separately and the game repeats each draw for the muzzle flash and shadows. The pieces are now chained into strips, which cuts the number of draws by 3× to 15× with an identical look. The old drop (about 45 FPS in some rooms) is gone in testing.

**Skins**
- Claire Terno Scarpin, Claire - Bruxa Rubra, Kill Bill, Chris Smoking and Chris Terno Preto are lighter (fewer triangles in the big pieces, shared hand textures, optimized images).
- Fixed the Chris boot textures: a white margin next to the sole leaked a light patch onto the boot.
- **Updating from an older version now also updates the ready-made skins.** The launcher replaces its five skin folders in `bin/mods/skins` with the new versions the first time it opens. Your other skins and texture mods are not touched. If you edited one of these five, keep a copy under another name first.

Everything from v2.4.24 is included.

Downloads: extract the complete **CodeVeronica-PC-v2.4.25.zip** and open **Code Veronica.exe**. Keep `bin/` and `assets/` alongside it. **Veronica-PKG-Extractor-v1.0.1.zip** is supplied separately and is unchanged. Supply your own original PS3 game files; no original game archives, game models, saves or personal settings are included. The only bundled models are the skin pieces, made by fans.

## Português

**FPS ao atirar**
- Skins com peças 3D (sapatos, chapéus, mantas...) podiam derrubar o FPS ao atirar, porque cada triângulo de uma peça era desenhado separadamente e o jogo repete cada desenho para o clarão do tiro e as sombras. As peças agora são encadeadas em tiras, o que reduz de 3× a 15× o número de desenhos, com o visual idêntico. A queda antiga (uns 45 FPS em algumas salas) sumiu nos testes.

**Skins**
- Claire Terno Scarpin, Claire - Bruxa Rubra, Kill Bill, Chris Smoking e Chris Terno Preto ficaram mais leves (menos triângulos nas peças grandes, texturas das mãos compartilhadas, imagens otimizadas).
- Corrigida a textura da bota do Chris: uma margem branca ao lado da sola deixava uma mancha clara na bota.
- **Atualizar de uma versão antiga agora também atualiza as skins prontas.** O launcher substitui as cinco pastas de skin em `bin/mods/skins` pelas versões novas na primeira vez que abre. Suas outras skins e mods de textura não são mexidos. Se você editou uma dessas cinco, guarde uma cópia com outro nome antes.

Inclui tudo da v2.4.24.

Downloads: extraia o **CodeVeronica-PC-v2.4.25.zip** completo e abra **Code Veronica.exe**, mantendo `bin/` e `assets/` ao lado. **Veronica-PKG-Extractor-v1.0.1.zip** acompanha em arquivo separado, sem alterações. Forneça seus arquivos originais do jogo PS3; nenhum arquivo original do jogo, modelo do jogo, save ou configuração pessoal acompanha o pacote. Os únicos modelos incluídos são as peças das skins, feitas por fãs.
