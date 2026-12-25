#pragma once
// Character skins: folders with a skin.ini and PNG textures, found in the skins folder the launcher
// passes in CV_SKIN_DIR. A skin only replaces Claire's own textures (by hash), so the original
// Claire is the one that changes and every other model keeps its textures, HD mods included.
#include <filesystem>
#include <functional>
#include <string>
#include "cv_appearance_assets.h"
#include "cv_appearance_skin_data.h"
namespace cv_appearance { namespace skins {
// Looks at the skins folder again; `system` is the game's character system folder (has pl00.arc).
// Does nothing when neither the folder nor `system` changed since the last time.
void refresh(const std::filesystem::path& system);
// Called on the game's first frames: starts making the skins ready in the background, so that the first
// change of skin in the menu does not have to wait for it. Only the first call does anything.
void prepare_early();
// Skins of one character: 0 = Claire (pl00), 1 = Chris (pl01). Indexes below count only that character's skins.
unsigned count(unsigned character=0);
const char* name(unsigned index,unsigned character=0);
// The skin with this name, if its folder is still there (-1: deleted or renamed).
int find(const std::function<bool(const std::string&)>& is_it,unsigned character=0);
// -1 = none. Returns false when the skin could not be applied (the original textures stay).
bool select(int index,unsigned character=0);   // the other character's skin stays applied
// A skin with pieces runs on one of the hidden catalog slots (Claire's body plus the pieces,
// generated into the local cache). Returns that catalog index, or 0 when the skin has no pieces
// the game can carry (it then works as a texture-only skin).
unsigned game_slot(int index,unsigned character=0);   // catalog entry of the skin's body with its pieces (0: no pieces)

// Whether the skin has pieces that are attached to the character's bones.
bool has_pieces(int index,unsigned character=0);
int active(unsigned character=0);
// A skin can ask for Claire's ponytail and other hair attachments to be hidden (sem_rabo=1 in skin.ini).
// `choice` is the hidden catalog slot of a skin with pieces.
bool hides_hair(unsigned choice);
// The menu preview of a skin: the original Claire preview with the skin's textures and its 3D
// pieces (reduced to a few hundred triangles each, so the menu stays light).
// Short text that changes whenever the skin's files change (names the skin's cached still preview).
std::string preview_key(int index,unsigned character=0);
// The skin's ready-made photo for the menu (`previa.jpg` in its folder), or an empty path.
std::filesystem::path picture_file(int index,unsigned character=0);
bool make_preview(int index,const PreviewModel& base,PreviewModel& out,std::string& error,unsigned character=0);
}}
