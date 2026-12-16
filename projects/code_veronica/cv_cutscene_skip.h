#pragma once
#include <cstdint>

struct ppu_context;

// Native unskippable 3D cutscene skip engine (CV_SKIP_ALL_CUTSCENES).
// Works across JP (NPJB00135), US (NPUB30467), and EU (NPEB00553).
void cv_cutscene_skip_register_hooks();
int  cv_cutscene_skip_active();
void cv_cutscene_skip_tick();
