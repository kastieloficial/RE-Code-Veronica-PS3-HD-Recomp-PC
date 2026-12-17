# Changelog — `v2.7.4` (Stable Release)

## Video Memory Aware Pools (JP / US / EU)
The texture and offscreen-target pools added in v2.7.3 now adapt to how much video memory the game has left, so cards with little VRAM (2 GB cards, integrated GPUs) are never pushed over their budget by them.

- **Asks Windows for the free budget:** about twice a second, the same standard DXGI query (`QueryVideoMemoryInfo`) modern DirectX 12 games use. Integrated GPUs report their shared budget the same way.
- **Three levels:**
  - **Plenty (768 MB or more free):** everything works as in v2.7.3.
  - **Tight (384–768 MB free):** no texture prefill at the title screen, and both pools at half their caps.
  - **Low (under 384 MB free):** the pools are emptied and nothing is kept; the port creates textures and targets on demand, as v2.7.2 did.
- **Recovers by itself:** when memory frees up again it climbs back one level at a time, with a margin so it does not flip back and forth.

No change on cards with free video memory, and no change to the game's visuals, logic or timing. `CV_VRAM_FREE_MB=<n>` fakes the free figure for testing.
