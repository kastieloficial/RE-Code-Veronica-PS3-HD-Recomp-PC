#pragma once
// Skin folders (skin.ini + PNG textures + OBJ pieces) read from disk. No game data is involved.
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>
namespace cv_appearance { namespace skin_data {
struct Piece{std::filesystem::path model;float anchor[3]={},offset[3]={},rot[3]={},scale=1,stretch[3]={1,1,1};int bone=-1;float game[6]={0,0,0,1,1,1};};   // game: extra offset xyz and size xyz, only in the game (not the Skin Studio preview)
// character: 0 = Claire (pl00), 1 = Chris (pl01)
struct Skin{std::string name;std::filesystem::path dir;unsigned character=0;std::map<unsigned,std::filesystem::path> textures,scene_textures;std::vector<Piece> pieces;bool hide_hair=false;};   // texture number -> PNG
// Every valid skin (Claire or Chris) in the folder, sorted by name (at most 64).
std::vector<Skin> scan(const std::filesystem::path& folder);

struct Vtx{float p[3],n[3],uv[2];};
struct Tri3{Vtx v[3];unsigned material;};
// The OBJ of a piece and the image of each of its materials.
bool read_obj(const std::filesystem::path& file,std::vector<Tri3>& tris,std::vector<std::filesystem::path>& images);
// Piece-local geometry to Claire's rest pose (the Skin Studio's placement).
void place(const Piece& piece,std::vector<Tri3>& tris);
// At most `budget` triangles: corners that share a place and a texture spot are merged.
std::vector<Tri3> reduce(const std::vector<Tri3>& in,size_t budget);

// The pieces as the game draws them: one vertex list in Claire's rest pose, each vertex rigid on
// one bone, one shared texture atlas.
constexpr unsigned kAtlasSize=512;   // the pieces' shared texture, one square
struct GameVertex{float p[3],n[3];float u,v;unsigned bone;};
struct AlphaMap{unsigned w=0,h=0;std::vector<uint8_t> a;};   // a skin texture's transparency (rows from the top)
struct GameGeometry{
 std::map<unsigned,AlphaMap> alpha;   // body texture number -> where the skin is transparent: the model's triangles there are removed
 std::vector<GameVertex> vertices;std::vector<std::array<uint32_t,3>> triangles;
 unsigned atlas_size=0;std::vector<uint8_t> atlas_rgba;   // atlas_size^2 pixels, RGBA
 std::string fingerprint;                                  // changes with any file or setting that matters
};
bool build_game_geometry(const Skin& skin,size_t triangle_budget,GameGeometry& out,std::string& error);
// The game texture that carries the pieces: Claire's boots texture (material 4) gets the skin's own
// boots image on the left half and the pieces' atlas on the right half (1024x512). The game model
// squeezes the boots' U coordinates into the left half and puts the pieces in the right half.
bool compose_boots_texture(const Skin& skin,const GameGeometry& geometry,std::vector<uint8_t>& rgba,unsigned& width,unsigned& height);
// The pieces each hidden skin slot carries (written when a skin is chosen, read when the slot's archive is generated).
void store_slot(unsigned index,const GameGeometry& geometry);
bool load_slot(unsigned index,GameGeometry& geometry);
std::vector<uint8_t> encode_png(unsigned width,unsigned height,const std::vector<uint8_t>& rgba);
}}
