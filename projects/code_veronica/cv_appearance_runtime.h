#pragma once
#include "cv_appearance_assets.h"
struct ppu_context;
namespace cv_appearance {
// Called only on the game's PPU thread. Selection previews are independent of
// this explicit application request. The original actor's identity never changes.
// slot: 0 Claire, 1 Chris, 2 Steve, 3 Wesker. The playing character's choice is
// applied live; another character's is stored and applies when they enter.
bool request(ppu_context*,unsigned slot,unsigned choice,const PlayerAsset*);
// Every character back to their own body (restores the one in play).
void restore_all(ppu_context*);
// Drops the loaded body of a hidden skin slot whose pieces changed (it is loaded again on the next request).
void forget_variant(unsigned choice);
// The same choice for a save that is about to be loaded: nothing is put on the body in play now, the new one comes in
// when the character is loaded again.
bool request_for_load(ppu_context*,unsigned slot,unsigned choice,const PlayerAsset*);
// 0..3 for the character in play right now, 4 when none (title, loading).
unsigned playing_character();
// The catalog entry chosen for a character this session.
unsigned choice_of(unsigned slot);
// The catalog entry of a character's own body.
unsigned own_choice(unsigned slot);
void frame(ppu_context*,bool in_menu=false);
unsigned applied();
bool busy();
const char* status();
}
