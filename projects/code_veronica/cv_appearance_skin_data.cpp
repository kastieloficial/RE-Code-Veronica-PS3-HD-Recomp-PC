#include "cv_appearance_skin_data.h"
#include "cv_appearance_assets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "zlib.h"
namespace cv_appearance { namespace skin_data {
namespace fs=std::filesystem;
namespace {
std::string trim(std::string s){
 const char* ws=" \t\r\n\xEF\xBB\xBF";
 s.erase(0,s.find_first_not_of(ws)==std::string::npos?s.size():s.find_first_not_of(ws));
 s.erase(s.find_last_not_of(ws)==std::string::npos?0:s.find_last_not_of(ws)+1);return s;
}
bool read_skin(const fs::path& dir,Skin& out){
 std::ifstream f(dir/"skin.ini");if(!f)return false;
 out.dir=dir;{const auto n=dir.filename().u8string();out.name.assign(n.begin(),n.end());}   // UTF-8: string() throws on a name outside the Windows code page
 std::string line,section;bool known=true;
 while(std::getline(f,line)){
  line=trim(line);if(line.empty()||line[0]==';'||line[0]=='#')continue;
  if(line[0]=='['){section=line.substr(1,line.find(']')==std::string::npos?std::string::npos:line.find(']')-1);continue;}
  const auto eq=line.find('=');if(eq==std::string::npos)continue;
  const std::string key=trim(line.substr(0,eq)),value=trim(line.substr(eq+1));
  if(section.rfind("peca3d",0)==0){
   Piece* piece=nullptr;
   if(key=="modelo"){out.pieces.emplace_back();out.pieces.back().model=dir/fs::u8path(value);}
   if(out.pieces.empty())continue;piece=&out.pieces.back();
   if(key=="ancora")std::sscanf(value.c_str(),"%f,%f,%f",&piece->anchor[0],&piece->anchor[1],&piece->anchor[2]);
   else if(key=="ajuste")std::sscanf(value.c_str(),"%f,%f,%f,%f,%f,%f,%f,%f,%f,%f",&piece->offset[0],&piece->offset[1],&piece->offset[2],&piece->rot[0],&piece->rot[1],&piece->rot[2],&piece->scale,&piece->stretch[0],&piece->stretch[1],&piece->stretch[2]);
   else if(key=="osso")piece->bone=std::atoi(value.c_str());
   else if(key=="bracos")piece->arms_down=value!="abertos";   // the Skin Studio shows the arms lowered unless told otherwise
   else if(key=="jogo")std::sscanf(value.c_str(),"%f,%f,%f,%f,%f,%f",&piece->game[0],&piece->game[1],&piece->game[2],&piece->game[3],&piece->game[4],&piece->game[5]);
   continue;
  }
  if(section=="skin"){
   if(key=="nome"&&!value.empty())out.name=value;
   else if(key=="personagem"){known=value=="pl00"||value=="pl01";out.character=value=="pl01"?1u:0u;}
   else if(key=="sem_rabo")out.hide_hair=value=="1";
  }else if(section=="cena"&&key=="roupa"){out.scene_original=value=="original";
  }else if(section=="texturas"||section=="cena"){
   if(key.rfind("Corpo/",0)!=0)continue;   // hands and other groups use other archives
   const auto at=key.rfind("tex");if(at==std::string::npos||key.size()<at+7||value.empty())continue;
   const unsigned number=unsigned(std::atoi(key.substr(at+3,4).c_str()));
   if(value.find("..")!=std::string::npos||value.find(':')!=std::string::npos||value[0]=='/'||value[0]=='\\')continue;   // inside the skin folder only
   (section=="cena"?out.scene_textures:out.textures)[number]=dir/fs::u8path(value);
  }
 }
 return known&&!out.textures.empty();
}
}
// The cutscene models (en91a00, en92a00) carry these of the player's textures, byte for byte. The others are left alone:
// Claire's 1 is also the hands of every weapon.
std::vector<unsigned> gameplay_only_textures(const Skin& skin){
 std::vector<unsigned> out;if(!skin.scene_original||skin.pieces.empty())return out;   // without pieces the game's own body is worn: there is nothing to tell apart
 for(const auto& [number,path]:skin.textures){
  const bool in_scenes=skin.character==1?number<=2||number==5:number==0||number==3||number==4;
  const auto scene=skin.scene_textures.find(number);
  if(in_scenes&&(scene==skin.scene_textures.end()||scene->second.filename()!=fs::path("original")))out.push_back(number);
 }
 return out;
}
std::vector<Skin> scan(const fs::path& folder){
 std::vector<Skin> list;std::error_code ec;
 for(fs::directory_iterator it(folder,ec),end;!ec&&it!=end&&list.size()<64;it.increment(ec)){
  std::error_code e2;if(!it->is_directory(e2))continue;
  // A skin that cannot be read is left out by itself: the others stay in the list.
  try{Skin skin;if(read_skin(it->path(),skin))list.push_back(std::move(skin));}
  catch(const std::exception& e){std::fprintf(stderr,"[appearance] a skin could not be read and was left out: %s\n",e.what());}
 }
 std::sort(list.begin(),list.end(),[](const Skin& a,const Skin& b){return a.name<b.name;});
 return list;
}
namespace {
void rotate(const float r[3],float& x,float& y,float& z){
 const float d=3.14159265f/180.f,cx=std::cos(r[0]*d),sx=std::sin(r[0]*d),cy=std::cos(r[1]*d),sy=std::sin(r[1]*d),cz=std::cos(r[2]*d),sz=std::sin(r[2]*d);
 float y1=cx*y-sx*z,z1=sx*y+cx*z;y=y1;z=z1;
 float x2=cy*x+sy*z,z2=-sy*x+cy*z;x=x2;z=z2;
 float x3=cz*x-sz*y,y3=sz*x+cz*y;x=x3;y=y3;
}
}
// Wavefront OBJ (what the Skin Studio writes) and its MTL: textures named by map_Kd, one per material.
bool read_obj(const fs::path& file,std::vector<Tri3>& tris,std::vector<fs::path>& images){
 std::ifstream f(file);if(!f)return false;
 std::vector<std::array<float,3>> p,n;std::vector<std::array<float,2>> t;std::map<std::string,unsigned> material_index;unsigned material=0;
 std::string line,mtl;std::map<std::string,fs::path> material_image;
 while(std::getline(f,line)){
  std::istringstream in(line);std::string k;in>>k;
  if(k=="v"){std::array<float,3> a{};in>>a[0]>>a[1]>>a[2];p.push_back(a);}
  else if(k=="vn"){std::array<float,3> a{};in>>a[0]>>a[1]>>a[2];n.push_back(a);}
  else if(k=="vt"){std::array<float,2> a{};in>>a[0]>>a[1];t.push_back(a);}
  else if(k=="mtllib"){in>>mtl;}
  else if(k=="usemtl"){std::string name;in>>name;auto it=material_index.find(name);if(it==material_index.end())it=material_index.emplace(name,unsigned(material_index.size())).first;material=it->second;}
  else if(k=="f"){
   std::vector<Vtx> face;std::string c;
   while(in>>c){
    int vi=0,ti=0,ni=0;const auto a=c.find('/');vi=std::atoi(c.c_str());
    if(a!=std::string::npos){ti=std::atoi(c.c_str()+a+1);const auto b=c.find('/',a+1);if(b!=std::string::npos)ni=std::atoi(c.c_str()+b+1);}
    if(vi<0)vi+=int(p.size())+1;if(ti<0)ti+=int(t.size())+1;if(ni<0)ni+=int(n.size())+1;
    if(vi<1||size_t(vi)>p.size())return false;
    Vtx v{};for(int i=0;i<3;i++)v.p[i]=p[size_t(vi-1)][i];
    if(ni>=1&&size_t(ni)<=n.size())for(int i=0;i<3;i++)v.n[i]=n[size_t(ni-1)][i];else v.n[1]=1;
    if(ti>=1&&size_t(ti)<=t.size()){v.uv[0]=t[size_t(ti-1)][0];v.uv[1]=1.f-t[size_t(ti-1)][1];}
    face.push_back(v);
   }
   for(size_t i=2;i<face.size();i++)tris.push_back({{face[0],face[i-1],face[i]},material});
  }
 }
 // MTL: image of each material (a missing file leaves the material plain grey).
 if(!mtl.empty()){
  std::ifstream m(file.parent_path()/fs::u8path(mtl));std::string current;
  while(std::getline(m,line)){
   std::istringstream in(line);std::string k;in>>k;
   if(k=="newmtl")in>>current;else if(k=="map_Kd"){std::string name;std::getline(in>>std::ws,name);while(!name.empty()&&(name.back()=='\r'||name.back()==' '))name.pop_back();material_image[current]=file.parent_path()/fs::u8path(name);}
  }
 }
 images.assign(std::max<size_t>(material_index.size(),1),fs::path());
 for(const auto& [name,index]:material_index){auto it=material_image.find(name);if(it!=material_image.end())images[index]=it->second;}
 return !tris.empty();
}
// Vertex clustering: corners that share a place AND a texture spot are merged, so seams stay closed
// and the texture stays put. Coarser cells until the piece is within the budget.
std::vector<Tri3> reduce(const std::vector<Tri3>& in,size_t budget){
 if(in.size()<=budget)return in;
 float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
 for(const auto& t:in)for(const auto& v:t.v)for(int k=0;k<3;k++){lo[k]=std::min(lo[k],v.p[k]);hi[k]=std::max(hi[k],v.p[k]);}
 const float extent=std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2],1e-6f});
 std::vector<Tri3> best;
 for(float cells=120.f;cells>=1.5f;cells*=.82f){
  struct Key{int a[5];bool operator<(const Key& o)const{return std::lexicographical_compare(a,a+5,o.a,o.a+5);}};
  struct Sum{Vtx v{};unsigned count=0;};
  std::map<Key,Sum> clusters;const float cell=extent/cells,uv_cells=std::clamp(cells*.33f,3.f,40.f);   // the texture grid gets coarser with the mesh
  auto key_of=[&](const Vtx& v){return Key{{int(std::floor((v.p[0]-lo[0])/cell)),int(std::floor((v.p[1]-lo[1])/cell)),int(std::floor((v.p[2]-lo[2])/cell)),int(std::floor(v.uv[0]*uv_cells)),int(std::floor(v.uv[1]*uv_cells))}};};
  for(const auto& t:in)for(const auto& v:t.v){auto& c=clusters[key_of(v)];for(int k=0;k<3;k++){c.v.p[k]+=v.p[k];c.v.n[k]+=v.n[k];}for(int k=0;k<2;k++)c.v.uv[k]+=v.uv[k];++c.count;}
  for(auto& [key,c]:clusters){const float s=1.f/float(c.count);for(int k=0;k<3;k++){c.v.p[k]*=s;c.v.n[k]*=s;}for(int k=0;k<2;k++)c.v.uv[k]*=s;}
  std::vector<Tri3> out;
  for(const auto& t:in){
   const Key k0=key_of(t.v[0]),k1=key_of(t.v[1]),k2=key_of(t.v[2]);
   auto same=[](const Key& a,const Key& b){return std::equal(a.a,a.a+5,b.a);};
   if(same(k0,k1)||same(k1,k2)||same(k0,k2))continue;
   out.push_back({{clusters[k0].v,clusters[k1].v,clusters[k2].v},t.material});
  }
  best=std::move(out);if(best.size()<=budget)break;
 }
 return best;
}
void place(const Piece& piece,std::vector<Tri3>& tris){
 const float center[3]={piece.anchor[0]+piece.offset[0],piece.anchor[1]+piece.offset[1],piece.anchor[2]+piece.offset[2]};
 for(auto& t:tris)for(auto& v:t.v){
  v.p[0]*=piece.scale*piece.stretch[0];v.p[1]*=piece.scale*piece.stretch[1];v.p[2]*=piece.scale*piece.stretch[2];
  rotate(piece.rot,v.p[0],v.p[1],v.p[2]);rotate(piece.rot,v.n[0],v.n[1],v.n[2]);
  for(int k=0;k<3;k++)v.p[k]+=center[k];
 }
}
namespace {
uint64_t feed_file(uint64_t hash,const fs::path& file){
 std::ifstream f(file,std::ios::binary);char buffer[65536];
 hash^=0x9e3779b97f4a7c15ull;
 while(f){f.read(buffer,sizeof buffer);for(std::streamsize i=0;i<f.gcount();i++){hash^=uint8_t(buffer[size_t(i)]);hash*=1099511628211ull;}}
 return hash;
}
}
std::vector<uint8_t> encode_png(unsigned width,unsigned height,const std::vector<uint8_t>& rgba){
 std::vector<uint8_t> raw;raw.reserve(size_t(height)*(width*4+1));
 for(unsigned y=0;y<height;y++){raw.push_back(0);raw.insert(raw.end(),rgba.begin()+size_t(y)*width*4,rgba.begin()+size_t(y+1)*width*4);}
 uLongf size=compressBound(uLong(raw.size()));std::vector<uint8_t> packed(size);
 if(compress2(packed.data(),&size,raw.data(),uLong(raw.size()),Z_BEST_SPEED)!=Z_OK)return {};
 packed.resize(size);
 std::vector<uint8_t> out={0x89,'P','N','G',0x0d,0x0a,0x1a,0x0a};
 auto chunk=[&](const char* type,const std::vector<uint8_t>& data){
  const uint32_t n=uint32_t(data.size());for(int i=3;i>=0;i--)out.push_back(uint8_t(n>>(i*8)));
  const size_t at=out.size();out.insert(out.end(),type,type+4);out.insert(out.end(),data.begin(),data.end());
  const uint32_t crc=uint32_t(crc32(0,out.data()+at,uInt(out.size()-at)));for(int i=3;i>=0;i--)out.push_back(uint8_t(crc>>(i*8)));
 };
 std::vector<uint8_t> header(13);
 for(int i=0;i<4;i++){header[size_t(i)]=uint8_t(width>>((3-i)*8));header[size_t(4+i)]=uint8_t(height>>((3-i)*8));}
 header[8]=8;header[9]=6;chunk("IHDR",header);chunk("IDAT",packed);chunk("IEND",{});
 return out;
}
std::vector<uint8_t> compose_atlas(const std::vector<fs::path>& images,unsigned grid,unsigned size){
 std::vector<uint8_t> rgba(size_t(size)*size*4,0);const unsigned cell=size/grid,pad=2*size/kAtlasSize,inner=cell-2*pad;
 for(size_t i=0;i<images.size();i++){
  PreviewTexture texture;std::string e;const unsigned x0=unsigned(i%grid)*cell,y0=unsigned(i/grid)*cell;
  if(images[i].empty()||!load_png_texture(images[i],inner,texture,e)){texture.width=texture.height=4;texture.argb.assign(16,0xFFC8C8C8u);}
  for(unsigned y=0;y<cell;y++)for(unsigned x=0;x<cell;x++){   // the piece's image stretched over its cell (edges repeat into the padding)
   const unsigned sx=std::min(texture.width-1,unsigned(std::max<int>(0,int(x)-int(pad))*texture.width/inner));
   const unsigned sy=std::min(texture.height-1,unsigned(std::max<int>(0,int(y)-int(pad))*texture.height/inner));
   const uint32_t argb=texture.argb[size_t(sy)*texture.width+sx];
   uint8_t* px=&rgba[(size_t(y0+y)*size+x0+x)*4];
   px[0]=uint8_t(argb>>16);px[1]=uint8_t(argb>>8);px[2]=uint8_t(argb);px[3]=255;
  }
 }
 return rgba;
}
bool build_game_geometry(const Skin& skin,size_t triangle_budget,GameGeometry& out,std::string& error){
 out={};
 struct Loaded{Piece piece;std::vector<Tri3> tris;std::vector<fs::path> images;};
 std::vector<Loaded> loaded;size_t total=0;
 for(const auto& piece:skin.pieces){
  if(piece.bone<1||piece.bone>21)continue;   // loose pieces are not part of the model
  Loaded item;item.piece=piece;if(!read_obj(piece.model,item.tris,item.images))continue;
  place(piece,item.tris);
  {  // Game-only fine tuning: size about the piece's centre, then a shift (units of the Skin Studio's ajuste).
   const float c[3]={piece.anchor[0]+piece.offset[0],piece.anchor[1]+piece.offset[1],piece.anchor[2]+piece.offset[2]};
   for(auto& t:item.tris)for(auto& v:t.v)for(int k=0;k<3;k++)v.p[k]=c[k]+(v.p[k]-c[k])*piece.game[3+k]+piece.game[k];
  }
  total+=item.tris.size();loaded.push_back(std::move(item));
 }
 if(loaded.empty()){error="No attached pieces";return false;}
 // Each piece gets a share of the budget by size (never less than 120 triangles).
 uint64_t hash=14695981039346656037ull;
 hash=feed_file(hash,skin.dir/"skin.ini");
 for(const auto& [number,path]:skin.textures){   // transparent parts of the skin's textures are parts the model must not draw
  if(number>4)continue;hash=feed_file(hash,path);
  PreviewTexture t;std::string e;if(!load_png_texture(path,128,t,e)||!t.width||!t.height)continue;
  AlphaMap map;map.w=t.width;map.h=t.height;map.a.resize(t.argb.size());bool any=false;
  for(size_t i=0;i<t.argb.size();i++){map.a[i]=uint8_t(t.argb[i]>>24);if(map.a[i]<200)any=true;}
  if(any)out.alpha[number]=std::move(map);
 }
 size_t small_total=0,big_total=0;for(const auto& item:loaded){if(item.tris.size()<=900)small_total+=std::min<size_t>(item.tris.size(),900);else big_total+=item.tris.size();}
 // Pieces that use the same image file share one cell, so a skin with a single image gets the whole atlas for it.
 std::vector<fs::path> images;std::vector<std::vector<unsigned>> cells_of;
 for(const auto& item:loaded){
  cells_of.emplace_back();
  for(const auto& image:item.images){
   size_t at=images.size();if(!image.empty())for(size_t k=0;k<images.size();k++)if(images[k]==image){at=k;break;}
   if(at==images.size())images.push_back(image);cells_of.back().push_back(unsigned(at));
  }
 }
 unsigned grid=1;while(size_t(grid)*grid<images.size())++grid;
 constexpr unsigned kAtlas=kAtlasSize;const unsigned cell=kAtlas/grid,pad=2;
 out.atlas_size=kAtlas;out.atlas_grid=grid;out.atlas_images=images;out.atlas_rgba=compose_atlas(images,grid,kAtlas);
 for(const auto& image:images)if(!image.empty())hash=feed_file(hash,image);
 for(size_t piece_index=0;piece_index<loaded.size();piece_index++){
  auto& item=loaded[piece_index];const auto& cell_of=cells_of[piece_index];
  // Small pieces (a thin foot, a buckle) keep up to 900 triangles: squeezing them further crumples them.
  // The big ones share what is left by size (never less than 220).
  const size_t share=item.tris.size()<=900?std::min<size_t>(item.tris.size(),900):std::max<size_t>(220,(triangle_budget>small_total?triangle_budget-small_total:0)*item.tris.size()/std::max<size_t>(big_total,1));
  hash=feed_file(hash,item.piece.model);
  auto reduced=reduce(item.tris,share);
  std::map<std::array<float,10>,uint32_t> shared;
  for(const auto& t:reduced){
   std::array<uint32_t,3> face{};
   for(int c=0;c<3;c++){
    const auto& v=t.v[c];const unsigned cell_id=cell_of[std::min<size_t>(t.material,cell_of.size()-1)];
    const float u=std::clamp(v.uv[0],0.f,1.f),w=std::clamp(v.uv[1],0.f,1.f);
    const float au=(float((cell_id%grid)*cell+pad)+u*float(cell-2*pad))/float(kAtlas),av=(float((cell_id/grid)*cell+pad)+w*float(cell-2*pad))/float(kAtlas);
    float nx=v.n[0],ny=v.n[1],nz=v.n[2];const float l=std::sqrt(nx*nx+ny*ny+nz*nz);if(l>1e-6f){nx/=l;ny/=l;nz/=l;}else{nx=0;ny=1;nz=0;}
    const std::array<float,10> key={v.p[0],v.p[1],v.p[2],nx,ny,nz,au,av,float(item.piece.bone),0};
    auto it=shared.find(key);
    if(it==shared.end()){
     it=shared.emplace(key,uint32_t(out.vertices.size())).first;
     out.vertices.push_back({{v.p[0],v.p[1],v.p[2]},{nx,ny,nz},au,av,unsigned(item.piece.bone),item.piece.arms_down});
    }
    face[size_t(c)]=it->second;
   }
   if(face[0]==face[1]||face[1]==face[2]||face[0]==face[2])continue;
   // The game's triangles run so that the face normal agrees with the stored vertex normals.
   const auto &A=out.vertices[face[0]],&B=out.vertices[face[1]],&C=out.vertices[face[2]];
   const float e1[3]={B.p[0]-A.p[0],B.p[1]-A.p[1],B.p[2]-A.p[2]},e2[3]={C.p[0]-A.p[0],C.p[1]-A.p[1],C.p[2]-A.p[2]};
   const float cr[3]={e1[1]*e2[2]-e1[2]*e2[1],e1[2]*e2[0]-e1[0]*e2[2],e1[0]*e2[1]-e1[1]*e2[0]};
   float sum[3]={};for(int k=0;k<3;k++)sum[k]=A.n[k]+B.n[k]+C.n[k];
   if(cr[0]*sum[0]+cr[1]*sum[1]+cr[2]*sum[2]<0)std::swap(face[1],face[2]);
   out.triangles.push_back(face);
  }
 }
 if(out.vertices.empty()||out.vertices.size()>60000||out.triangles.empty()){error="Pieces produced no geometry";return false;}
 out.own_textures=gameplay_only_textures(skin);for(unsigned number:out.own_textures){hash^=number+1;hash*=1099511628211ull;}
 char text[80];std::snprintf(text,sizeof text,"%016llx-%zu-%zu-a3",static_cast<unsigned long long>(hash),triangle_budget,out.triangles.size());
 out.fingerprint=text;error.clear();return true;
}
bool compose_boots_texture(const Skin& skin,const GameGeometry& g,std::vector<uint8_t>& rgba,unsigned& width,unsigned& height){
 const unsigned S=g.atlas_size;if(!S||g.atlas_rgba.size()!=size_t(S)*S*4)return false;
 width=S*2;height=S;rgba.assign(size_t(width)*height*4,255);
 PreviewTexture boots;std::string e;auto found=skin.textures.find(4);
 if(found!=skin.textures.end()&&load_png_texture(found->second,S,boots,e)&&boots.width&&boots.height){
  for(unsigned y=0;y<S;y++)for(unsigned x=0;x<S;x++){
   const uint32_t argb=boots.argb[size_t(y*boots.height/S)*boots.width+x*boots.width/S];
   uint8_t* d=&rgba[(size_t(y)*width+x)*4];d[0]=uint8_t(argb>>16);d[1]=uint8_t(argb>>8);d[2]=uint8_t(argb);d[3]=uint8_t(argb>>24);
  }
 }else for(unsigned y=0;y<S;y++)for(unsigned x=0;x<S;x++){uint8_t* d=&rgba[(size_t(y)*width+x)*4];d[0]=d[1]=d[2]=90;d[3]=255;}
 for(unsigned y=0;y<S;y++)for(unsigned x=0;x<S;x++)std::copy_n(&g.atlas_rgba[(size_t(y)*S+x)*4],4,&rgba[(size_t(y)*width+S+x)*4]);
 return true;
}
namespace { std::mutex slot_lock;GameGeometry slot_store[16];bool slot_used[16]; }
void store_slot(unsigned index,const GameGeometry& geometry){if(index>=16)return;std::lock_guard<std::mutex> guard(slot_lock);slot_store[index]=geometry;slot_used[index]=true;}
bool load_slot(unsigned index,GameGeometry& geometry){if(index>=16)return false;std::lock_guard<std::mutex> guard(slot_lock);if(!slot_used[index])return false;geometry=slot_store[index];return true;}
uint32_t slot_tag(unsigned index){
 if(index>=16)return 0;std::lock_guard<std::mutex> guard(slot_lock);if(!slot_used[index])return 0;
 uint64_t hash=14695981039346656037ull;for(unsigned char c:slot_store[index].fingerprint){hash^=c;hash*=1099511628211ull;}
 const uint32_t tag=uint32_t(hash^hash>>32);return tag?tag:1u;
}
}}
