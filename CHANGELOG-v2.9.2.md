# CodeVeronica-PC v2.9.2 (Hotfix)

## Português (PT-BR)

### Correções
- **Áudio do inventário / menu mudo após Carregar Estado (F7):** corrigida uma regressão da `v2.9.1` onde a limpeza de bancos de som durante `restore()` (`cv_save_library.cpp`) parava bancos permanentes do sistema (como o banco 0 de menu/inventário). Agora apenas o banco 9 é parado, restaurando 100% dos sons de menu, inventário, passos, armas e vozes após carregar Save States pelo F7.
- Inclui todas as novidades e correções da `v2.9.1` (**Contador de Dano / No-Damage no SRT**, **F7 Carregar Estado liberado durante cutscenes**, **correção do crash de callback stack slots**, e **fallback FXC `X3504`**).

---

## English

### Bug Fixes
- **Muted inventory / menu sounds after F7 Load State:** fixed a `v2.9.1` regression where clearing all sound banks in `restore()` (`cv_save_library.cpp`) stopped permanent UI/system sound banks (such as bank 0). Now only bank 9 is stopped as intended, restoring full menu, inventory, footsteps, weapon, and voice audio after loading Save States.
- Includes all features and fixes from `v2.9.1` (**No-Damage / Hit Counter in SRT**, **F7 Load State unlocked during cutscenes**, **callback stack slot leak crash fix**, and **FXC `X3504` fallback**).
