#pragma once
#include <filesystem>
#include <string>
#include "cv_appearance_assets.h"
namespace cv_appearance {
// Shared bounded writer for locally generated archives.
std::vector<uint8_t> encode_archive_resources(const std::vector<Resource>& records);
// The largest level of the pieces' texture exactly as the generated archive stores it (the renderer identifies textures by it).
namespace skin_data { struct GameGeometry; }
std::vector<uint8_t> skin_atlas_blocks(const skin_data::GameGeometry& geometry);
// Changes one invisible pixel of a texture (TEX resource), so the renderer can tell the gameplay body's copy from the
// cutscene model's identical one. The same bytes always give the same result.
bool mark_own_texture(std::vector<uint8_t>& texture);
// The name of an appearance's archive, for the game and on disk. A skin with pieces has its own (cvskin_xxxxxxxx), taken from
// the skin and not from its slot: the game never loads the same name twice, and the slots are shared by all the skins.
std::string appearance_resource_name(unsigned choice);
std::filesystem::path appearance_system_directory(const std::filesystem::path& game_root);
// Read-only source game files; generated archives live only below cache_root.
std::filesystem::path appearance_cache_root(const std::filesystem::path& system);
bool prepare_appearance_asset(const std::filesystem::path& system,
    const std::filesystem::path& cache_root, unsigned choice,
    std::filesystem::path& archive, std::string& error);
}
