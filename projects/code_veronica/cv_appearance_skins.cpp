#include "cv_appearance_skins.h"
#include "cv_appearance_skin_data.h"
#include "cv_appearance_assets.h"
#include "cv_appearance_runtime.h"
#include "cv_appearance_catalog.h"
#include "../../libs/video/rsx_texture_pack.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
namespace cv_appearance { namespace skins { namespace {
namespace fs=std::filesystem;
using skin_data::Skin;
constexpr uint32_t TEX=0x241f5deb;
std::vector<Skin> list;
fs::path system_dir;
std::map<unsigned,uint64_t> hashes[2];   // texNNNN -> hash the renderer uses; [0] Claire (pl00), [1] Chris (pl01)
int current[2]={-1,-1};                  // list index of the skin applied to each character
// The k-th skin of a character (k counts only that character's skins) as an index into `list`; -1 when there is none.
int nth(unsigned character,int k){
 if(k<0)return -1;
 for(size_t i=0;i<list.size();i++)if(list[i].character==character&&k--==0)return int(i);
 return -1;
}
const char* archive_of(unsigned character){return character==1?"pl01.arc":"pl00.arc";}
std::mutex lock;
struct Slot{int skin=-1;};
Slot slots[skin_slot_count];
unsigned next_slot[2]={0,0};   // round-robin inside each character's four slots (Claire 0-3, Chris 4-7)
std::atomic<bool> slot_hides_hair[skin_slot_count];   // read by the game thread without taking `lock`
// Everything slow about a skin (images, OBJ pieces, reduction) is done once, off the menu thread when possible.
struct Prepared{
 std::vector<std::pair<unsigned,PreviewTexture>> body;std::vector<PreviewTexture> piece_textures;std::vector<PreviewTriangle> piece_tris;
 bool geometry_ok=false;skin_data::GameGeometry geometry;std::string geometry_error;
};
std::map<std::string,std::shared_ptr<const Prepared>> prepared;
std::mutex prep_lock;
std::atomic<unsigned> generation{0};
std::shared_ptr<const Prepared> ensure(const Skin& skin){
 std::lock_guard<std::mutex> guard(prep_lock);
 const std::string key=skin.dir.string();
 auto found=prepared.find(key);if(found!=prepared.end())return found->second;
 auto result=std::make_shared<Prepared>();
 for(const auto& [number,path]:skin.textures){PreviewTexture t;std::string e;if(load_png_texture(path,256,t,e))result->body.emplace_back(number,std::move(t));}
 for(const auto& piece:skin.pieces){
  std::vector<skin_data::Tri3> tris;std::vector<fs::path> images;
  if(!skin_data::read_obj(piece.model,tris,images))continue;
  skin_data::place(piece,tris);tris=skin_data::reduce(tris,500);
  const unsigned first=unsigned(result->piece_textures.size());
  for(const auto& image:images){
   PreviewTexture t;std::string e;
   if(image.empty()||!load_png_texture(image,128,t,e)){t.width=t.height=4;t.argb.assign(16,0xFFC8C8C8u);}
   result->piece_textures.push_back(std::move(t));
  }
  for(const auto& t:tris){
   PreviewTriangle triangle{};triangle.texture=first+std::min<unsigned>(t.material,unsigned(images.size())-1);
   for(int i=0;i<3;i++){const auto& v=t.v[i];triangle.vertices[i]={v.p[0],v.p[1],v.p[2],v.n[0],v.n[1],v.n[2],v.uv[0],v.uv[1]};}
   result->piece_tris.push_back(triangle);
  }
 }
 result->geometry_ok=skin_data::build_game_geometry(skin,2800,result->geometry,result->geometry_error);
 prepared[key]=result;return result;
}

uint32_t be32(const std::vector<uint8_t>& b,size_t p){return p+4<=b.size()?uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|b[p+3]:0;}
// Claire's textures as the renderer sees them (same rule as the Skin Studio and the texture export).
std::map<unsigned,uint64_t> compute_hashes(const fs::path& system,unsigned character){
 std::map<unsigned,uint64_t> hashes;
 std::vector<Resource> resources;std::string error;
 if(system.empty()||!load_archive_resources(system/archive_of(character),resources,error))return hashes;
 for(const auto& r:resources){
  if(r.type!=TEX)continue;
  const auto at=r.name.rfind("\\tex");if(at==std::string::npos||r.name.size()<at+8)continue;
  const unsigned number=unsigned(std::atoi(r.name.substr(at+4,4).c_str()));
  const auto& b=r.bytes;if(be32(b,0)!=0x00584554)continue;
  const uint32_t dims=be32(b,8),w=(dims>>6)&8191,h=(dims>>19)&8191,fmt=(be32(b,12)>>8)&255,start=be32(b,16);
  uint32_t rsx=0;size_t block=8;
  if(fmt==0x14||fmt==0x1e)rsx=0x86;else if(fmt==0x16){rsx=0x87;block=16;}else if(fmt==0x18){rsx=0x88;block=16;}else continue;
  if(!w||!h||w>4096||h>4096)continue;
  const size_t n=size_t((w+3)/4)*((h+3)/4)*block;if(start>b.size()||n>b.size()-start)continue;
  hashes[number]=texpack_hash(b.data()+start,n,w,h,rsx);
 }
 return hashes;
}
// Reading Claire's whole archive takes about a second, so refresh() already does it in the background
// thread; this only runs it here when that has not finished (or was never started).
bool load_hashes(unsigned character){
 if(!hashes[character].empty())return true;
 hashes[character]=compute_hashes(system_dir,character);
 return !hashes[character].empty();
}
// Puts the textures of the skin applied to `character` into the renderer's replacement table.
unsigned add_textures(unsigned character){
 unsigned added=0;std::error_code ec;
 if(current[character]<0||current[character]>=int(list.size())||hashes[character].empty())return 0;
 for(const auto& [number,path]:list[size_t(current[character])].textures){
  const auto found=hashes[character].find(number);
  // [cena]: the texture the game's own model shows (or `original`: the game's own texture, untouched) (cutscenes draw it, with no pieces). The skin's pieces-model
  // still hides what the plain texture leaves transparent, so gameplay is unchanged.
  const auto& skin=list[size_t(current[character])];
  const auto scene=skin.scene_textures.find(number);
  const fs::path& use=scene!=skin.scene_textures.end()?scene->second:path;
  // `original`: leave the game's own texture in place (nothing is shipped; the player's own game provides it).
  if(scene!=skin.scene_textures.end()&&scene->second.filename()==fs::path("original"))continue;
  if(found==hashes[character].end()||!fs::is_regular_file(use,ec))continue;
  if(texpack_skin_add(found->second,use.c_str()))++added;
 }
 return added;
}
}
void refresh(const fs::path& system){
 std::lock_guard<std::mutex> guard(lock);
 system_dir=system;hashes[0].clear();hashes[1].clear();list.clear();for(auto& slot:slots)slot={};
 const char* folder=std::getenv("CV_SKIN_DIR");if(!folder||!*folder)return;
 list=skin_data::scan(fs::u8path(folder));
 for(auto& c:current)if(c>=int(list.size()))c=-1;
 std::fprintf(stderr,"[appearance] %zu skin(s) found\n",list.size());
 {std::lock_guard<std::mutex> p(prep_lock);prepared.clear();}
 const unsigned mine=++generation;
 std::vector<Skin> copy=list;const fs::path system_copy=system_dir;
 std::thread([copy,mine,system_copy]{
  for(const auto& skin:copy){if(generation.load()!=mine)return;ensure(skin);}
  for(unsigned who=0;who<2;who++){
   auto ready=compute_hashes(system_copy,who);
   std::lock_guard<std::mutex> guard(lock);if(generation.load()==mine&&hashes[who].empty())hashes[who]=std::move(ready);
  }
 }).detach();
}
unsigned count(unsigned character){std::lock_guard<std::mutex> guard(lock);unsigned n=0;for(const auto& s:list)n+=s.character==character;return n;}
const char* name(unsigned index,unsigned character){std::lock_guard<std::mutex> guard(lock);const int i=nth(character,int(index));return i>=0?list[size_t(i)].name.c_str():"";}
int active(unsigned character){
 std::lock_guard<std::mutex> guard(lock);
 if(character>1||current[character]<0)return -1;
 int k=0;for(int i=0;i<current[character];i++)k+=list[size_t(i)].character==character;
 return k;
}
bool has_pieces(int k,unsigned character){
 std::lock_guard<std::mutex> guard(lock);
 const int index=nth(character,k);
 if(index<0)return false;
 return std::any_of(list[size_t(index)].pieces.begin(),list[size_t(index)].pieces.end(),[](const auto& p){return p.bone>=1&&p.bone<=21;});
}
bool select(int k,unsigned character){
 std::lock_guard<std::mutex> guard(lock);
 if(character>1)return false;
 texpack_skin_clear();current[character]=-1;
 add_textures(1-character);   // the other character keeps her/his skin
 if(k<0)return true;
 const int index=nth(character,k);
 if(index<0||!load_hashes(character)){std::fprintf(stderr,"[appearance] skin unavailable; original textures kept\n");return false;}
 current[character]=index;
 const unsigned added=add_textures(character);
 if(!added){current[character]=-1;texpack_skin_clear();add_textures(1-character);return false;}
 std::fprintf(stderr,"[appearance] skin '%s' applied (%u textures)\n",list[size_t(index)].name.c_str(),added);return true;
}
bool hides_hair(unsigned choice){
 return choice>=skin_first&&choice<skin_first+skin_slot_count&&slot_hides_hair[choice-skin_first].load();
}
unsigned game_slot(int k,unsigned character){
 Skin skin;int index;
 {std::lock_guard<std::mutex> guard(lock);if(character>1)return 0;index=nth(character,k);if(index<0)return 0;skin=list[size_t(index)];
  for(unsigned i=0;i<skin_slot_count;i++)if(slots[i].skin==index)return skin_first+i;}
 const auto data=ensure(skin);
 std::lock_guard<std::mutex> guard(lock);
 if(index>=int(list.size()))return 0;
 if(!data->geometry_ok){
  std::fprintf(stderr,"[appearance] skin '%s' has no pieces for the game: %s\n",skin.name.c_str(),data->geometry_error.c_str());return 0;
 }
 const unsigned per=skin_slot_count/2,i=character*per+next_slot[character];next_slot[character]=(next_slot[character]+1)%per;
 if(slots[i].skin>=0)forget_variant(skin_first+i);   // another skin used this slot: its loaded body is stale
 slots[i].skin=index;slot_hides_hair[i]=skin.hide_hair;skin_data::store_slot(i,data->geometry);
 std::fprintf(stderr,"[appearance] skin '%s' carries %zu vertices / %zu triangles of pieces (slot %u)\n",skin.name.c_str(),data->geometry.vertices.size(),data->geometry.triangles.size(),i);
 return skin_first+i;
}
bool make_preview(int k,const PreviewModel& base,PreviewModel& out,std::string& error,unsigned character){
 Skin skin;
 {std::lock_guard<std::mutex> guard(lock);const int index=nth(character,k);if(index<0){error="Skin missing";return false;}skin=list[size_t(index)];}
 const auto data=ensure(skin);
 out=base;error.clear();
 for(const auto& [number,texture]:data->body)if(number<out.textures.size())out.textures[number]=texture;
 const unsigned first=unsigned(out.textures.size());
 for(const auto& t:data->piece_textures)out.textures.push_back(t);
 for(auto triangle:data->piece_tris){triangle.texture+=first;out.triangles.push_back(triangle);}
 return true;
}
std::string preview_key(int k,unsigned character){
 Skin skin;
 {std::lock_guard<std::mutex> guard(lock);const int index=nth(character,k);if(index<0)return {};skin=list[size_t(index)];}
 uint64_t hash=14695981039346656037ull;
 auto feed=[&](const std::string& text){for(unsigned char c:text){hash^=c;hash*=1099511628211ull;}};
 auto feed_file=[&](const fs::path& path){
  std::error_code ec;feed(path.filename().string());
  feed(std::to_string(fs::file_size(path,ec)));feed(std::to_string(fs::last_write_time(path,ec).time_since_epoch().count()));
 };
 feed_file(skin.dir/"skin.ini");
 for(const auto& [number,path]:skin.textures){feed(std::to_string(number));feed_file(path);}
 for(const auto& piece:skin.pieces)feed_file(piece.model);
 char text[32];std::snprintf(text,sizeof text,"%016llx",static_cast<unsigned long long>(hash));return text;
}
}}
