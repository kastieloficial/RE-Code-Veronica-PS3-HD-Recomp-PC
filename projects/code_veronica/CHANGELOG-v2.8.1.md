# CodeVeronica-PC-v2.8.1

## English

### Improvements & Fixes
- **Flat 30 FPS Frame Pacing (Original 30 FPS Mode)**:
  - Enabled the built-in RTSS-style `Present()` frame limiter (`rtss_present_limit_wait`) in **30 FPS (original)** mode as well — previously it was bypassed whenever `hz <= 30`, leaving 30 FPS mode with uneven frametimes.
  - When **VSync** is enabled in 30 FPS mode, the pacing period automatically aligns to the display's real refresh rate (e.g., `2 / 59.94 Hz = 33.37 ms` on 60 Hz TVs/monitors, `4 / 119.88 Hz` on 120 Hz displays), delivering a flat `33.3 ms` frametime line without the extra input latency of driver-forced 1/2 refresh VSync.
  - **60, 70, 80, 90, 100, 120, 144, 165, 180, 240 FPS, Unlimited, and FSR 3.1 Frame Generation** paths remain completely untouched.
- **3D Item Pickup Preview Flicker Fix (included from v2.8.0 hotfix)**:
  - Extended translucent 3D item material preservation (e.g., Clement α, Clement Σ) to the **Item Pickup 3D Preview** ("Will you take the item? Yes / No") in addition to Inventory 3D Examine, eliminating 30 Hz additive-blend flickering at 60/120+ FPS.

---

## Português (Brasil)

### Melhorias e Correções
- **Frame Pacing Liso em 30 FPS (Modo 30 FPS Original)**:
  - Ativado o limitador de `Present()` estilo RTSS (`rtss_present_limit_wait`) também no modo **30 FPS (original)** — antes ele era ignorado quando `hz <= 30`, deixando o gráfico de frametime irregular em 30 FPS.
  - Com o **VSync** ligado em 30 FPS, o intervalo se alinha automaticamente à taxa real do monitor/TV (ex.: `2 / 59,94 Hz = 33,37 ms` em telas 60 Hz, `4 / 119,88 Hz` em 120 Hz), entregando uma linha reta em `33,3 ms` sem o input lag extra de forçar 1/2 refresh pelo driver.
  - Os modos **60, 70, 80, 90, 100, 120, 144, 165, 180, 240 FPS, Ilimitado e FSR 3.1 Frame Generation** permanecem 100% intactos.
- **Correção de Piscada no Preview 3D ao Pegar Itens (inclusa desde o hotfix da v2.8.0)**:
  - A preservação de material de itens 3D translúcidos (ex.: Clement α, Clement Σ) também cobre a tela de **Preview ao pegar o item** ("Pegar o item? Sim / Não") além do Examinar no inventário, eliminando o piscar em 30 Hz ao jogar em 60/120+ FPS.
