#pragma once
// Character skins: folders with a skin.ini and PNG textures, found in the skins folder the launcher
// passes in CV_SKIN_DIR. A skin only replaces Claire's own textures (by hash), so the original
// Claire is the one that changes and every other model keeps its textures, HD mods included.
#include <filesystem>
#include <string>
#include "cv_appearance_assets.h"
#include "cv_appearance_skin_data.h"
namespace cv_appearance { namespace skins {
// Looks at the skins folder again; `system` is the game's character system folder (has pl00.arc).
void refresh(const std::filesystem::path& system);
unsigned count();
const char* name(unsigned index);
// -1 = none. Returns false when the skin could not be applied (the original textures stay).
bool select(int index);
// A skin with pieces runs on one of the hidden catalog slots (Claire's body plus the pieces,
// generated into the local cache). Returns that catalog index, or 0 when the skin has no pieces
// the game can carry (it then works as a texture-only skin).
unsigned game_slot(int index);

// Whether the skin has pieces that are attached to the character's bones.
bool has_pieces(int index);
int active();
// A skin can ask for Claire's ponytail and other hair attachments to be hidden (sem_rabo=1 in skin.ini).
// `choice` is the hidden catalog slot of a skin with pieces.
bool hides_hair(unsigned choice);
// The menu preview of a skin: the original Claire preview with the skin's textures and its 3D
// pieces (reduced to a few hundred triangles each, so the menu stays light).
bool make_preview(int index,const PreviewModel& base,PreviewModel& out,std::string& error);
}}
