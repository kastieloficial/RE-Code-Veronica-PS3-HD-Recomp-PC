# Changelog — `v2.7.3` (Stable Release)

## Smoother Room Transitions (JP / US / EU)
Speedrunners reported short frame-time spikes for about half a second after going through a door. The door load itself (the black screen) was never the problem: the stutter came from the first frames inside the new room. Measured on the same doors, the worst frame after a door went from **50–130 ms** down to **0–30 ms** in most rooms, and many rooms now show no spike at all.

- **Offscreen targets reused between rooms:** every room change moved the game's render surfaces (reflections, shadows, the frame copy) to new addresses, and the port recreated 5–17 of them from scratch at the render scale (2–20 ms each). Targets that go out of use are now kept and handed to the next surface of the same size and format.
- **Clear instead of copy:** a new target whose guest memory is all zero is now cleared on the GPU instead of being converted texel by texel on the CPU and uploaded (up to 16 MB per target at 2x). The scaled copy for targets with real contents is also faster. The resulting image is identical.
- **Textures reused between rooms:** texture containers dropped by a room are kept, once the GPU is done with them, and reused by the next texture of the same size and format instead of being created again.
- **Texture size list:** the port now records which texture sizes the game asks for (`texture_sizes.txt`, in the shader cache folder) and prepares empty textures of the most used sizes during the title screen, so a first visit to a room mostly finds them ready. A list recorded in play ships with the game (`assets/shader-seed/texture_sizes.list`) and keeps learning as you play. Memory is capped (about 60 MB) and does not grow with play time.
- **Scene brightness without waiting for the GPU:** the small brightness target the game reads for its exposure is now read back without stalling the CPU on the GPU; right after a door this wait cost about 20 ms.

No change to the game's visuals, logic or timing. Each part has an off switch for testing (`CV_TEX_POOL=0`, `CV_RT_POOL=0`, `CV_TEX_PREWARM=0`, `CV_WB_NOWAIT=0`).
