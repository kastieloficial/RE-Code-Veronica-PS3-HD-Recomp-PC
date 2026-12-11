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
std::map<unsigned,uint64_t> hashes;   // Claire's texNNNN -> hash the renderer uses
int current=-1;
std::mutex lock;
struct Slot{int skin=-1;};
Slot slots[skin_slot_count];
unsigned next_slot=0;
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
std::map<unsigned,uint64_t> compute_hashes(const fs::path& system){
 std::map<unsigned,uint64_t> hashes;
 std::vector<Resource> resources;std::string error;
 if(system.empty()||!load_archive_resources(system/"pl00.arc",resources,error))return hashes;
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
bool load_hashes(){
 if(!hashes.empty())return true;
 hashes=compute_hashes(system_dir);
 return !hashes.empty();
}
}
void refresh(const fs::path& system){
 std::lock_guard<std::mutex> guard(lock);
 system_dir=system;hashes.clear();list.clear();for(auto& slot:slots)slot={};
 const char* folder=std::getenv("CV_SKIN_DIR");if(!folder||!*folder)return;
 list=skin_data::scan(fs::u8path(folder));
 if(current>=int(list.size()))current=-1;
 std::fprintf(stderr,"[appearance] %zu skin(s) found\n",list.size());
 {std::lock_guard<std::mutex> p(prep_lock);prepared.clear();}
 const unsigned mine=++generation;
 std::vector<Skin> copy=list;const fs::path system_copy=system_dir;
 std::thread([copy,mine,system_copy]{
  for(const auto& skin:copy){if(generation.load()!=mine)return;ensure(skin);}
  auto ready=compute_hashes(system_copy);
  {std::lock_guard<std::mutex> guard(lock);if(generation.load()==mine&&hashes.empty())hashes=std::move(ready);}
 }).detach();
}
unsigned count(){std::lock_guard<std::mutex> guard(lock);return unsigned(list.size());}
const char* name(unsigned index){std::lock_guard<std::mutex> guard(lock);return index<list.size()?list[index].name.c_str():"";}
int active(){std::lock_guard<std::mutex> guard(lock);return current;}
bool has_pieces(int index){
 std::lock_guard<std::mutex> guard(lock);
 if(index<0||index>=int(list.size()))return false;
 return std::any_of(list[size_t(index)].pieces.begin(),list[size_t(index)].pieces.end(),[](const auto& p){return p.bone>=1&&p.bone<=21;});
}
bool select(int index){
 std::lock_guard<std::mutex> guard(lock);
 texpack_skin_clear();current=-1;
 if(index<0)return true;
 if(index>=int(list.size())||!load_hashes()){std::fprintf(stderr,"[appearance] skin unavailable; original textures kept\n");return false;}
 unsigned added=0;std::error_code ec;
 for(const auto& [number,path]:list[size_t(index)].textures){
  const auto found=hashes.find(number);
  if(found==hashes.end()||!fs::is_regular_file(path,ec))continue;
  if(texpack_skin_add(found->second,path.c_str()))++added;
 }
 if(!added){texpack_skin_clear();return false;}
 current=index;std::fprintf(stderr,"[appearance] skin '%s' applied (%u textures)\n",list[size_t(index)].name.c_str(),added);return true;
}
bool hides_hair(unsigned choice){
 return choice>=skin_first&&choice<skin_first+skin_slot_count&&slot_hides_hair[choice-skin_first].load();
}
unsigned game_slot(int index){
 Skin skin;
 {std::lock_guard<std::mutex> guard(lock);if(index<0||index>=int(list.size()))return 0;skin=list[size_t(index)];
  for(unsigned i=0;i<skin_slot_count;i++)if(slots[i].skin==index)return skin_first+i;}
 const auto data=ensure(skin);
 std::lock_guard<std::mutex> guard(lock);
 if(index>=int(list.size()))return 0;
 if(!data->geometry_ok){
  std::fprintf(stderr,"[appearance] skin '%s' has no pieces for the game: %s\n",skin.name.c_str(),data->geometry_error.c_str());return 0;
 }
 const unsigned i=next_slot;next_slot=(next_slot+1)%skin_slot_count;
 if(slots[i].skin>=0)forget_variant(skin_first+i);   // another skin used this slot: its loaded body is stale
 slots[i].skin=index;slot_hides_hair[i]=skin.hide_hair;skin_data::store_slot(i,data->geometry);
 std::fprintf(stderr,"[appearance] skin '%s' carries %zu vertices / %zu triangles of pieces (slot %u)\n",skin.name.c_str(),data->geometry.vertices.size(),data->geometry.triangles.size(),i);
 return skin_first+i;
}
bool make_preview(int index,const PreviewModel& base,PreviewModel& out,std::string& error){
 Skin skin;
 {std::lock_guard<std::mutex> guard(lock);if(index<0||index>=int(list.size())){error="Skin missing";return false;}skin=list[size_t(index)];}
 const auto data=ensure(skin);
 out=base;error.clear();
 for(const auto& [number,texture]:data->body)if(number<out.textures.size())out.textures[number]=texture;
 const unsigned first=unsigned(out.textures.size());
 for(const auto& t:data->piece_textures)out.textures.push_back(t);
 for(auto triangle:data->piece_tris){triangle.texture+=first;out.triangles.push_back(triangle);}
 return true;
}
}}
