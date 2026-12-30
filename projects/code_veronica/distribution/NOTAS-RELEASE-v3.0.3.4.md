# Code Veronica PC v3.0.3.4

**Native Support for Generic USB / DirectInput Gamepads / Suporte Nativo a Controles USB Genéricos (DirectInput/HID)**

## English

### Generic USB / DirectInput Controller Support
- **Native HID Gamepad / Joystick reader (`pad_phys.c`):** added built-in support for generic USB and wireless DirectInput/HID controllers (`UsagePage 1`, `Usage 4/5`) without requiring external wrappers like `x360ce` or `XOutput`.
  - Automatically parses buttons (1–13), 4-way/8-way D-pad (Hat Switch), left stick (`X/Y`), and right stick (`Z/Rz` or `Rx/Ry`) with a 12% deadzone, with full remapping support in the Launcher's **Controls** tab.
  - Displays as **`USB Gamepad`** in the Launcher, defaults to PlayStation-style prompts in Auto mode, and respects manual **PlayStation / Xbox / Switch** icon overrides.
- **Zero interference with official controllers:** existing **XInput (Xbox)**, **Sony (DualShock 4 / DualSense)**, and **Nintendo (Switch Pro / Joy-Con)** USB and Bluetooth paths remain completely untouched, and XInput HID interfaces (`IG_`) are skipped so Xbox pads never duplicate.

### Everything else preserved
- Built on top of all **v3.0.3.3** improvements across **European, American, and Japanese** versions.
- Saves, settings, included skins, and Speedrun Ghost recordings are kept.

### How to update
Open the launcher and accept the update, or download `CodeVeronica-PC-v3.0.3.4.zip` and extract it over the old folder. **Veronica PKG Extractor** is a separate, optional ZIP for those who still need to extract the game from their own PKG.

---

## Português (Brasil)

### Suporte Nativo a Controles USB Genéricos (DirectInput / HID)
- **Leitor HID nativo para controles genéricos (`pad_phys.c`):** adicionado suporte nativo para controles USB e sem fio genéricos (DirectInput/HID, `UsagePage 1`, `Usage 4/5`) direto no Launcher e no jogo, sem precisar de programas externos como `x360ce` ou `XOutput`.
  - Lê automaticamente botões (1–13), D-pad/Hat Switch (4 ou 8 direções), analógico esquerdo (`X/Y`) e analógico direito (`Z/Rz` ou `Rx/Ry`) com *deadzone* de 12%, com suporte completo a remapeamento na aba **Controles** do Launcher.
  - Aparece como **`USB Gamepad`** no Launcher, usa ícones estilo PlayStation no modo Automático e respeita normalmente a troca manual para **PlayStation / Xbox / Switch**.
- **Sem interferência nos controles oficiais:** os leitores de **XInput (Xbox)**, **Sony (DualShock 4 / DualSense)** e **Nintendo (Switch Pro / Joy-Con)** via USB e Bluetooth continuam 100% intocados, e interfaces XInput (`IG_`) são ignoradas para nunca duplicar controles de Xbox.

### O resto continua igual
- Feito em cima de todas as correções da **v3.0.3.3** nas versões **europeia, americana e japonesa**.
- Saves, configurações, skins incluídas e gravações do Ghost são mantidos.

### Como atualizar
Abra o launcher e aceite a atualização, ou baixe `CodeVeronica-PC-v3.0.3.4.zip` e extraia por cima da pasta antiga. O **Veronica PKG Extractor** é um ZIP separado e opcional para quem ainda precisa extrair o jogo do seu próprio PKG.

---

## Español

### Soporte Nativo para Mandos USB Genéricos (DirectInput / HID)
- **Lector HID nativo (`pad_phys.c`):** añade soporte nativo para mandos USB e inalámbricos genéricos (DirectInput/HID) en el Launcher y en el juego sin necesidad de `x360ce` ni `XOutput`, con lectura automática de botones, cruceta (Hat Switch), sticks (`X/Y` y `Z/Rz` o `Rx/Ry`) y remapeo completo en la pestaña **Controles**.
- **Sin afectar mandos oficiales:** **XInput (Xbox)**, **Sony (DualShock 4 / DualSense)** y **Nintendo (Switch)** siguen intactos y sin duplicados.

### Cómo actualizar
Abre el launcher y acepta la actualización, o descarga `CodeVeronica-PC-v3.0.3.4.zip` y extráelo sobre la carpeta anterior. **Veronica PKG Extractor** es un ZIP separado y opcional para quienes aún necesiten extraer el juego desde su propio PKG.
