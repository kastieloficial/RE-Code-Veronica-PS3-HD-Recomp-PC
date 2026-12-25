# DirectX 11 (experimental)

Source only, no executable. The main port uses DirectX 12; this branch is kept for whoever wants to continue the idea.

- **What it is for:** PCs whose graphics card cannot open DirectX 12. Tested on an i5-4440 with Intel HD 4600: 35 to 42 FPS at 720p in four test rooms.
- **Base:** v2.9.5 with the DirectX 12 optimizations of that moment plus the DirectX 11 renderer. It does not have the rest of v3.0.0.
- **Where:** `libs/video/rsx_win_dispatch.c` picks the renderer; `libs/video/rsx_d3d11_backend.c` draws.
- **Building:** as in the README. You need your own copy of the game, because the recompiled code is generated on your machine. Only the Japanese version was built.

## Missing
- Shaders are not prepared ahead, so each one stutters the first time it appears.
- The lighter's cube shadow and FSR Frame Generation do not work.
- Everything named `CV_LAB*`, `cv_lab.cpp` and `cv_hotspot.cpp` is test code and can be removed.

---

# DirectX 11 (experimental)

Só o código, sem executável. O port principal usa DirectX 12; este ramo fica guardado para quem quiser continuar a ideia.

- **Para que serve:** PCs cuja placa não abre o DirectX 12. Testado num i5-4440 com vídeo integrado (HD 4600): 35 a 42 FPS em 720p, em quatro salas.
- **Base:** v2.9.5, com as otimizações do DirectX 12 daquele momento e o renderizador DirectX 11. Não tem o resto da v3.0.0.
- **Falta:** preparar os shaders antes (engasga na primeira vez), a sombra em cubo do isqueiro e a geração de quadros FSR. Só a versão japonesa foi compilada.
