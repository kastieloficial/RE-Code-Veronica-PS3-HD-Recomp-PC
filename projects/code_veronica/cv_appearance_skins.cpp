#include "cv_appearance_skins.h"
#include "cv_appearance_skin_data.h"
#include "cv_appearance_assets.h"
#include "cv_appearance_runtime.h"
#include "cv_appearance_catalog.h"
#include "cv_appearance_prepare.h"
#include "../../libs/video/rsx_texture_pack.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>
#define NOMINMAX
#include <windows.h>
namespace cv_appearance { namespace skins { namespace {
namespace fs=std::filesystem;
using skin_data::Skin;
constexpr uint32_t TEX=0x241f5deb;
std::vector<Skin> list;
fs::path system_dir;
// The background thread can still be running when the game closes, so what it touches is never destroyed.
std::map<unsigned,uint64_t> (&hashes)[2]=*reinterpret_cast<std::map<unsigned,uint64_t>(*)[2]>(new std::map<unsigned,uint64_t>[2]);   // texNNNN -> hash the renderer uses; [0] Claire (pl00), [1] Chris (pl01)
int current[2]={-1,-1};                  // list index of the skin applied to each character
// The k-th skin of a character (k counts only that character's skins) as an index into `list`; -1 when there is none.
int nth(unsigned character,int k){
 if(k<0)return -1;
 for(size_t i=0;i<list.size();i++)if(list[i].character==character&&k--==0)return int(i);
 return -1;
}
const char* archive_of(unsigned character){return character==1?"pl01.arc":"pl00.arc";}
std::mutex& lock=*new std::mutex;
struct Slot{int skin=-1;};
std::string utf8(const fs::path& p){const auto s=p.u8string();return std::string(s.begin(),s.end());}   // path::string() throws on names outside the Windows code page
Slot slots[skin_slot_count];
unsigned next_slot[2]={0,0};   // round-robin inside each character's four slots (Claire 0-3, Chris 4-7)
std::atomic<bool> slot_hides_hair[skin_slot_count];   // read by the game thread without taking `lock`
// What the game needs from a skin (pieces, their texture) is slow to make: it is done once, off the menu thread when possible.
struct Prepared{
 bool geometry_ok=false;skin_data::GameGeometry geometry;std::string geometry_error;
};
std::map<std::string,std::shared_ptr<const Prepared>>& prepared=*new std::map<std::string,std::shared_ptr<const Prepared>>;
std::set<std::string>& preparing=*new std::set<std::string>;   // skins being made right now, by any thread
std::mutex& prep_lock=*new std::mutex;                          // guards the two above; never held while a skin is being made
std::condition_variable& prep_done=*new std::condition_variable;
std::atomic<unsigned> generation{0};
// The pieces' texture in high resolution: the archive carries a 512 one, the renderer shows this file in its place.
struct HdAtlas{uint64_t hash=0;fs::path file;};
std::map<std::string,HdAtlas>& hd_atlas=*new std::map<std::string,HdAtlas>;   // skin folder -> its texture
std::mutex& hd_lock=*new std::mutex;
fs::path hd_folder(const fs::path& system){return appearance_cache_root(system)/"skin-textures";}
void make_hd_atlas(const Skin& skin,const skin_data::GameGeometry& geometry,const fs::path& system){
 if(system.empty()||geometry.atlas_images.empty())return;
 const auto blocks=skin_atlas_blocks(geometry);if(blocks.empty())return;
 HdAtlas made;made.hash=texpack_hash(blocks.data(),blocks.size(),geometry.atlas_size,geometry.atlas_size,0x86);
 std::error_code ec;const fs::path folder=hd_folder(system);made.file=folder/(geometry.fingerprint+".png");
 if(!fs::is_regular_file(made.file,ec)){
  const auto png=skin_data::encode_png(skin_data::kAtlasHdSize,skin_data::kAtlasHdSize,skin_data::compose_atlas(geometry.atlas_images,geometry.atlas_grid,skin_data::kAtlasHdSize));
  fs::create_directories(folder,ec);fs::path part=made.file;part+="."+std::to_string(GetCurrentThreadId())+".part";   // two skins can be made at the same time
  {std::ofstream f(part,std::ios::binary|std::ios::trunc);f.write(reinterpret_cast<const char*>(png.data()),std::streamsize(png.size()));f.close();
   if(png.empty()||!f){fs::remove(part,ec);return;}}   // no file: the 512 texture is shown
  fs::rename(part,made.file,ec);if(ec){fs::remove(part,ec);if(!fs::is_regular_file(made.file,ec))return;}
 }
 std::lock_guard<std::mutex> guard(hd_lock);hd_atlas[utf8(skin.dir)]=made;
}
bool add_hd_atlas(const Skin& skin){
 HdAtlas found;{std::lock_guard<std::mutex> guard(hd_lock);const auto at=hd_atlas.find(utf8(skin.dir));if(at==hd_atlas.end())return false;found=at->second;}
 return texpack_skin_has(found.hash)||texpack_skin_add(found.hash,found.file.c_str());
}
std::shared_ptr<const Prepared> ensure(const Skin& skin,const fs::path& system){
 const std::string key=utf8(skin.dir);unsigned mine=0;
 {
  std::unique_lock<std::mutex> guard(prep_lock);
  for(;;){
   const auto found=prepared.find(key);if(found!=prepared.end())return found->second;
   if(!preparing.count(key))break;
   prep_done.wait(guard);   // only this skin is waited for; the others do not hold it back
  }
  preparing.insert(key);mine=generation.load();
 }
 struct Finish{const std::string& key;~Finish(){{std::lock_guard<std::mutex> guard(prep_lock);preparing.erase(key);}prep_done.notify_all();}} finish{key};
 auto result=std::make_shared<Prepared>();
 // Nothing wrong inside a skin's files may reach the game: that skin just goes without its pieces, or without the large texture.
 try{result->geometry_ok=skin_data::build_game_geometry(skin,2800,result->geometry,result->geometry_error);}
 catch(const std::exception& e){result->geometry={};result->geometry_ok=false;result->geometry_error=e.what();}
 if(result->geometry_ok)try{make_hd_atlas(skin,result->geometry,system);}
 catch(const std::exception& e){std::fprintf(stderr,"[appearance] skin '%s': large texture not made: %s\n",skin.name.c_str(),e.what());}
 std::lock_guard<std::mutex> guard(prep_lock);
 if(generation.load()==mine)prepared[key]=result;   // the folder was read again meanwhile: do not keep an old version
 return result;
}
// What only the menu's still picture needs. The picture is made once and kept on disk, so this is not kept in memory.
struct PreviewParts{std::vector<std::pair<unsigned,PreviewTexture>> body;std::vector<PreviewTexture> textures;std::vector<PreviewTriangle> triangles;};
PreviewParts load_preview_parts(const Skin& skin){
 PreviewParts result;
 for(const auto& [number,path]:skin.textures){PreviewTexture t;std::string e;if(load_png_texture(path,256,t,e))result.body.emplace_back(number,std::move(t));}
 std::map<fs::path,unsigned> opened;   // many pieces share one image: it is read once
 for(const auto& piece:skin.pieces){
  std::vector<skin_data::Tri3> tris;std::vector<fs::path> images;
  // `pecaN_previa.obj` (optional): a shape of the piece used only by this picture; the game always uses pecaN.obj.
  fs::path still=piece.model;still.replace_filename(piece.model.stem().wstring()+L"_previa.obj");std::error_code ec;
  if(!skin_data::read_obj(fs::is_regular_file(still,ec)?still:piece.model,tris,images))continue;
  skin_data::place(piece,tris);tris=skin_data::reduce(tris,500);
  std::vector<unsigned> where;
  for(const auto& image:images){
   if(const auto at=opened.find(image);at!=opened.end()){where.push_back(at->second);continue;}
   where.push_back(opened[image]=unsigned(result.textures.size()));
   PreviewTexture t;std::string e;
   // 1024: at 128 the colours of neighbouring parts mixed at the seams (a dark line down the legs).
   if(image.empty()||!load_png_texture(image,1024,t,e)){t.width=t.height=4;t.argb.assign(16,0xFFC8C8C8u);}
   result.textures.push_back(std::move(t));
  }
  for(const auto& t:tris){
   PreviewTriangle triangle{};triangle.texture=where[std::min<size_t>(t.material,where.size()-1)];
   for(int i=0;i<3;i++){const auto& v=t.v[i];triangle.vertices[i]={v.p[0],v.p[1],v.p[2],v.n[0],v.n[1],v.n[2],v.uv[0],v.uv[1]};}
   result.triangles.push_back(triangle);
  }
 }
 return result;
}
// Name, size and date of everything in the skins folder: tells whether it changed since it was last read.
std::string folder_stamp(const fs::path& folder){
 std::set<std::string> lines;std::error_code ec;
 for(auto it=fs::recursive_directory_iterator(folder,fs::directory_options::skip_permission_denied,ec);!ec&&it!=fs::recursive_directory_iterator();it.increment(ec)){
  std::error_code e2;if(!it->is_regular_file(e2))continue;
  std::string name;try{name=utf8(it->path());}catch(const std::exception&){continue;}
  lines.insert(name+'|'+std::to_string(it->file_size(e2))+'|'+std::to_string(it->last_write_time(e2).time_since_epoch().count()));
 }
 std::string all;for(const auto& l:lines){all+=l;all+='\n';}
 return all;
}
std::string read_stamp;   // of the folder and system the current list came from (guarded by `lock`)

uint32_t be32(const std::vector<uint8_t>& b,size_t p){return p+4<=b.size()?uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|b[p+3]:0;}
constexpr unsigned own_copy=1000;   // hashes[number+own_copy]: the gameplay body's marked copy of that texture (mark_own_texture)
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
  if(auto copy=b;mark_own_texture(copy))hashes[number+own_copy]=texpack_hash(copy.data()+start,n,w,h,rsx);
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
 // `roupa=original` in [cena]: these go on the gameplay body only; the cutscene model keeps the game's own.
 const auto own=skin_data::gameplay_only_textures(list[size_t(current[character])]);
 for(const auto& [number,path]:list[size_t(current[character])].textures){
  const auto found=hashes[character].find(std::find(own.begin(),own.end(),number)!=own.end()?number+own_copy:number);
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
 if(added)add_hd_atlas(list[size_t(current[character])]);
 return added;
}
}
void refresh(const fs::path& system){
 const char* folder=std::getenv("CV_SKIN_DIR");
 const std::string stamp=folder&&*folder?utf8(fs::path(system).lexically_normal().make_preferred())+'\n'+folder+'\n'+folder_stamp(fs::u8path(folder)):std::string();
 std::lock_guard<std::mutex> guard(lock);
 if(!stamp.empty()&&stamp==read_stamp)return;   // already read (when the game started) and nothing changed: keep what is ready
 read_stamp=stamp;
 system_dir=system;hashes[0].clear();hashes[1].clear();list.clear();for(auto& slot:slots)slot={};
 if(!folder||!*folder)return;
 list=skin_data::scan(fs::u8path(folder));
 for(auto& c:current)if(c>=int(list.size()))c=-1;
 std::fprintf(stderr,"[appearance] %zu skin(s) found\n",list.size());
 unsigned mine=0;
 {std::lock_guard<std::mutex> p(prep_lock);prepared.clear();mine=++generation;}
 {std::lock_guard<std::mutex> p(hd_lock);hd_atlas.clear();}
 std::vector<Skin> copy=list;const fs::path system_copy=system_dir;
 std::thread([copy,mine,system_copy]{try{   // an error here must never close the game
  SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);   // the game comes first
  for(unsigned who=0;who<2;who++){
   auto ready=compute_hashes(system_copy,who);
   std::lock_guard<std::mutex> guard(lock);if(generation.load()==mine&&hashes[who].empty())hashes[who]=std::move(ready);
  }
  for(const auto& skin:copy){if(generation.load()!=mine)return;ensure(skin,system_copy);}
  {   // textures of skins that changed or are gone
   std::set<fs::path> used;{std::lock_guard<std::mutex> p(hd_lock);for(const auto& [dir,atlas]:hd_atlas)used.insert(atlas.file.filename());}
   std::error_code ec;std::vector<fs::path> old;
   if(generation.load()==mine)for(const auto& e:fs::directory_iterator(hd_folder(system_copy),ec))if(e.path().extension()==".png"&&!used.count(e.path().filename()))old.push_back(e.path());
   for(const auto& file:old)fs::remove(file,ec);
  }
 }catch(const std::exception& e){std::fprintf(stderr,"[appearance] skin preparation stopped: %s\n",e.what());}
 catch(...){std::fprintf(stderr,"[appearance] skin preparation stopped\n");}}).detach();
}
void prepare_early(){
 static std::atomic<bool> done{false};if(done.exchange(true))return;
 const char* root=std::getenv("PS3_VFS_ROOT");if(!root||!*root)return;
 try{refresh(appearance_system_directory(fs::path(root)));}
 catch(const std::exception& e){std::fprintf(stderr,"[appearance] early skin preparation skipped: %s\n",e.what());}
}
unsigned count(unsigned character){std::lock_guard<std::mutex> guard(lock);unsigned n=0;for(const auto& s:list)n+=s.character==character;return n;}
const char* name(unsigned index,unsigned character){std::lock_guard<std::mutex> guard(lock);const int i=nth(character,int(index));return i>=0?list[size_t(i)].name.c_str():"";}
int find(const std::function<bool(const std::string&)>& is_it,unsigned character){
 std::lock_guard<std::mutex> guard(lock);
 int k=0;for(const auto& s:list)if(s.character==character){
  std::error_code ec;if(is_it(s.name)&&fs::is_regular_file(s.dir/"skin.ini",ec))return k;
  ++k;
 }
 return -1;
}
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
 Skin skin;int index;fs::path system;
 {std::lock_guard<std::mutex> guard(lock);if(character>1)return 0;index=nth(character,k);if(index<0)return 0;skin=list[size_t(index)];system=system_dir;
  for(unsigned i=0;i<skin_slot_count;i++)if(slots[i].skin==index)return skin_first+i;}
 const auto data=ensure(skin,system);
 std::lock_guard<std::mutex> guard(lock);
 if(index>=int(list.size()))return 0;
 if(current[character]==index)add_hd_atlas(skin);   // before the body that uses it is loaded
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
 Skin skin;fs::path system;
 {std::lock_guard<std::mutex> guard(lock);const int index=nth(character,k);if(index<0){error="Skin missing";return false;}skin=list[size_t(index)];system=system_dir;}
 const auto data=ensure(skin,system);
 auto parts=load_preview_parts(skin);
 out=base;error.clear();
 // A skin that hides the ponytail in the game (sem_rabo=1) has none in the picture either.
 if(skin.hide_hair&&out.hair_first<out.hair_end&&out.hair_end<=out.triangles.size())
  out.triangles.erase(out.triangles.begin()+ptrdiff_t(out.hair_first),out.triangles.begin()+ptrdiff_t(out.hair_end));
 for(auto& [number,texture]:parts.body)if(number<out.textures.size())out.textures[number]=std::move(texture);
 // As in the game: a body triangle where the skin is transparent is hidden whole, every other one is drawn whole.
 for(const auto& [number,map]:data->geometry.alpha){
  if(number>=out.textures.size()||!map.w||!map.h)continue;
  auto clear=[&map=map](float u,float v){const unsigned x=std::min(map.w-1,unsigned((u-std::floor(u))*map.w)),y=std::min(map.h-1,unsigned((v-std::floor(v))*map.h));return map.a[size_t(y)*map.w+x]<8;};
  const unsigned body=number;
  std::erase_if(out.triangles,[&](const PreviewTriangle& t){
   if(t.texture!=body)return false;const auto* p=t.vertices;
   return clear(p[0].u,p[0].v)&&clear(p[1].u,p[1].v)&&clear(p[2].u,p[2].v)&&clear((p[0].u+p[1].u+p[2].u)/3,(p[0].v+p[1].v+p[2].v)/3);});
  for(auto& c:out.textures[number].argb)c|=0xFF000000u;
 }
 const unsigned first=unsigned(out.textures.size());
 for(auto& t:parts.textures)out.textures.push_back(std::move(t));
 for(auto triangle:parts.triangles){triangle.texture+=first;out.triangles.push_back(triangle);}
 return true;
}
fs::path picture_file(int k,unsigned character)try{
 std::lock_guard<std::mutex> guard(lock);const int index=nth(character,k);if(index<0)return {};
 std::error_code ec;auto file=list[size_t(index)].dir/"previa.jpg";return fs::is_regular_file(file,ec)?file:fs::path();
}catch(const std::exception&){return {};}
std::string preview_key(int k,unsigned character)try{
 Skin skin;
 {std::lock_guard<std::mutex> guard(lock);const int index=nth(character,k);if(index<0)return {};skin=list[size_t(index)];}
 uint64_t hash=14695981039346656037ull;
 auto feed=[&](const std::string& text){for(unsigned char c:text){hash^=c;hash*=1099511628211ull;}};
 auto feed_file=[&](const fs::path& path){
  std::error_code ec;feed(utf8(path.filename()));
  feed(std::to_string(fs::file_size(path,ec)));feed(std::to_string(fs::last_write_time(path,ec).time_since_epoch().count()));
 };
 feed("picture 3");   // goes up when the picture is drawn differently, so the ones kept on disk are made again
 feed_file(skin.dir/"skin.ini");
 for(const auto& [number,path]:skin.textures){feed(std::to_string(number));feed_file(path);}
 for(const auto& piece:skin.pieces)feed_file(piece.model);
 feed(folder_stamp(skin.dir));   // the pieces' images and the picture-only shapes too
 char text[32];std::snprintf(text,sizeof text,"%016llx",static_cast<unsigned long long>(hash));return text;
}catch(const std::exception&){return "unreadable-"+std::to_string(k);}   // not empty: that would stand for the original body's picture
}}
