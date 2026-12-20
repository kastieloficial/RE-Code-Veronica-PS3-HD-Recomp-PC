# Changelog — `v2.8.0` (Stable Release)

All improvements below apply to **JP, US, and EU** builds.

## Smooth 60/120+ FPS Door & Load-Stair Animations
- Re-enabled real 60/120+ FPS interpolation for door and room-transition stair animations (`cv_door_interpolation.h`).
- Fixed the brief black flash at the end of door animations caused by a negative residual value in `door+0x3C` when the door lighting flag (`door+0x8 & 0x100`) turned off between fade-in and fade-out. Door lighting fade is now properly clamped and exact raw guest words are restored cleanly after each interpolated draw.

## Smooth 60/120+ FPS Room, Door, Door Skip & Menu Fades
- Re-enabled smooth 60/120+ FPS fade interpolation across room transitions, doors, and menus (`cv_fade_interpolation.h`).
- Fixed scene geometry briefly leaking through black screens during door fades and **Door Skip**: full-black frames (`fade >= 254`) and instant cuts (`|delta| > 96`) are never pulled back below solid black.
- Fixed closing-inventory fade detection by masking the camera state bits (`(system+0x74 & 7) == 2`).

## Inventory Panel Transitions & 3D Examine Fix
- Expanded smooth 60/120+ FPS sliding panel transitions when opening/closing the inventory and map (`cv_inventory_ui_interpolation.h`), while keeping all 16 inventory slots and menu logic 100% untouched at 30 Hz.
- Fixed translucent 3D items (such as **Clement α** and **Clement Σ**) flickering during **3D Examine** at 60/120+ FPS (`cv_item_interpolation.h`). The engine's material prep routine (`func_0001F1A4`) multiplied each submesh's alpha byte (`mesh+0x1D`) by `1.5` in place, which on reused intermediate frames crossed the threshold and flipped the material to additive blend (`SRC_ALPHA, ONE`) every other frame. Original submesh material state (`+0x1D`, `+0x1F`, `+0x20`, `+0x48`) and command flags (`+0x44`, `+0x6C`) are now preserved and restored before each intermediate frame.

---

# Notas de Lançamento — `v2.8.0` (Versão Estável)

Todas as melhorias abaixo valem para as versões **JP, US e EU**.

## Animações de Portas e Escadas de Transição a 60/120+ FPS
- Reativada a interpolação real a 60/120+ FPS nas animações de portas e escadas de troca de sala.
- Corrigida a piscada preta que ocorria no final da animação de porta devido a um valor residual negativo em `door+0x3C` quando a flag de fade da porta desligava entre o fade-in e o fade-out.

## Fades de Sala, Porta, Door Skip e Menus a 60/120+ FPS
- Reativados os fades suaves a 60/120+ FPS em portas, trocas de sala e menus.
- Corrigido o vazamento de cenário na tela preta durante fades de porta e **Door Skip**: frames totalmente pretos e cortes instantâneos nunca mais têm o alpha reduzido.
- Corrigida a detecção de fade ao fechar o inventário.

## Transições do Inventário e Correção de Itens 3D Translúcidos no Examinar
- Suavizadas as transições de deslizamento dos painéis ao abrir/fechar o inventário e o mapa (mantendo toda a lógica de slots e itens 100% original a 30 Hz).
- Corrigido o piscar em itens 3D translúcidos (como **Clement α** e **Clement Σ**) no modo **Examinar** a 60/120+ FPS, preservando o estado original de alpha/material de cada submalha (`mesh+0x1D`, `+0x1F`, `+0x20`, `+0x48`) entre frames intermediários para impedir a troca indevida para blend aditivo.
