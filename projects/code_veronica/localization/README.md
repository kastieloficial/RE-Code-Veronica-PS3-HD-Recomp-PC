# Portuguese (Brazil) localization

European NPEB00553 and American NPUB30467. Original is the default. The Japanese version (NPJB00135) only has the pictures of its title and OPTION menus (`ptbr-textures/NPJB00135/`, three images, made from the European ones); its story and files stay in Japanese.

The `.cvp` files contain bounded COPY/literal differences, not complete room archives. The runtime verifies SHA-256 of the base and result and reconstructs a private temporary cache. Original game files are never overwritten. `sysmes.msb` contains translated text records. `ptbr-textures/` contains the approved text images and font; inventory atlas replacements are excluded.

Build the distribution, then run `tools/empacotar_release.py --distribution --version v1.1.7`. The localization directory is included automatically. Keep the root entry point beside `bin/` and `assets/`.

Offline regression: `code_veronica_translation_patch_tests <original-title-folders> <localization-directory> <reference-translated-archives>` verifies all 410 patches, corruption rejection and cache reconstruction. The reference files are test fixtures generated locally from the user's game, not distributed.

Review and corrections: `tools/traducao_ptbr.py extrair --jogo <dev_hdd0/game>` writes `revisao-ptbr.md` (every translated text beside the English original). `tools/traducao_ptbr.py aplicar --jogo <dev_hdd0/game>` applies `correcoes-ptbr.tsv` to EU and US and regenerates the `.cvp` patches and `sysmes.msb` (it can run again safely). `tools/traducao_ptbr.py referencias` writes the test fixtures to a temporary folder.
