# CodeVeronica-PC-v2.8.2

## English

### Improvements & Fixes
- **Built-in Precise Frame Pacing for 30 FPS (Original) Mode**:
  - Restored the high-resolution waitable-timer **Precise Frame Pacing** (`frame_pace_wait` from v2.4.2) internally for **30 FPS (original)** mode only (active with both VSync ON and VSync OFF).
  - Disabled `VBLANK-LOCK` exclusively in **30 FPS** mode so it never conflicts with 30 FPS frame pacing, delivering steady `33.3 ms` frametimes across room transitions without the extra input latency of driver-forced 1/2 refresh VSync.
  - **60, 70, 80, 90, 100, 120, 144, 165, 180, 240 FPS, Unlimited, and FSR 3.1 Frame Generation** paths remain 100% untouched and identical to v2.8.0.

---

## Português (Brasil)

### Melhorias e Correções
- **Precise Frame Pacing Integrado no Modo 30 FPS (Original)**:
  - Reativado internamente o **Precise Frame Pacing** com timer de alta resolução (`frame_pace_wait` da v2.4.2) **somente para o modo 30 FPS (original)** (funciona com VSync ligado e desligado).
  - O `VBLANK-LOCK` foi desativado exclusivamente em **30 FPS** para não entrar em conflito com o frame pacing de 30 FPS, mantendo o frametime estável em `33,3 ms` entre salas sem o input lag extra de forçar 1/2 refresh pelo driver.
  - Todos os modos **60, 70, 80, 90, 100, 120, 144, 165, 180, 240 FPS, Ilimitado e FSR 3.1 Frame Generation** permanecem 100% intactos e idênticos à v2.8.0.
