// Offline check of "Claire with a skin's 3D pieces": builds the archive from the game's own pl00.arc and a
// skin folder, checks the model structure the runtime relies on, and draws the result to PNG files.
#include "cv_appearance_prepare.h"
#include "cv_appearance_assets.h"
#include "cv_appearance_catalog.h"
#include "cv_appearance_skin_data.h"
#include "cv_appearance_preview.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs=std::filesystem;
using namespace cv_appearance;
static uint32_t be32(const std::vector<uint8_t>& b,size_t p){if(p+4>b.size())throw std::runtime_error("read past end");return uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|b[p+3];}
static unsigned be16(const std::vector<uint8_t>& b,size_t p){if(p+2>b.size())throw std::runtime_error("read past end");return unsigned(b[p])<<8|b[p+1];}
static void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static void validate(const PlayerAsset& asset,unsigned added,unsigned atlas){   // atlas: index of the pieces' texture (5 Claire, 6 Chris)
 const auto& m=asset.model;size_t p=0;unsigned blocks=0;size_t mdl=0,skin=0;
 while(p+4<=m.size()){size_t n=be32(m,p);p+=4;if(n==0xffffffffu)break;
  if(blocks==0){check(be32(m,p)==0x534b494e,"first block is not SKIN");skin=p;}
  if(blocks==1){check(m[p]=='M'&&be16(m,p+6)==22,"second block is not the body");mdl=p;}
  if(blocks==2||blocks==3){check(m[p]=='M'&&be16(m,p+6)==0&&m[p+3]==0x13&&be32(m,p+12)==0xffffffffu,"blink block");
   const size_t list=p+16+be32(m,p+8);check(be32(m,list+4)==atlas+1,"blink list has no pieces entry");}
  ++blocks;p+=n;}
 check(blocks>=4,"model blocks missing");
 check(m.size()<0x30000,"model larger than the player allocation");
 const size_t root=mdl+16+be32(m,mdl+12),geo=mdl+16+be32(m,root+52+4);
 const size_t vertices=mdl+16+be32(m,geo),polygons=mdl+16+be32(m,geo+4);
 check(m[vertices]==0x33&&be16(m,vertices+4)==0,"vertex chunk");
 const unsigned count=be16(m,vertices+6);
 check(be16(m,vertices+2)==(64+size_t(count)*32)/4-1,"vertex chunk size field");
 check(vertices+64+size_t(count)*32+4<=m.size()&&m[vertices+64+size_t(count)*32]==255,"vertex terminator");
 check(be32(m,skin+16)==count&&skin+20+size_t(count)*4<=m.size(),"skin weight count");
 check(count>=added,"vertex count");
 for(unsigned i=count-added;i<count;i++){const unsigned bone=m[skin+20+i*4];check(bone>0&&bone<22&&m[skin+21+i*4]==9&&m[skin+22+i*4]==bone&&m[skin+23+i*4]==9,"piece weight entry");}
 const size_t list=mdl+16+be32(m,mdl+8);check(be32(m,list+4)==atlas+1,"body texture list");
 size_t at=polygons;unsigned strips=0,piece_chunks=0;bool piece_material=false;
 for(unsigned g=0;g<100000;g++){check(at+4<=m.size(),"polygons run off the end");const unsigned op=m[at];if(op==255)break;
  if(op==8){piece_material=(be16(m,at+2)&0x1fff)==atlas;at+=4;continue;}
  const size_t size=4+size_t(be16(m,at+2))*2;check(at+size<=m.size(),"chunk size");
  if(op==65||op==66){unsigned n=be16(m,at+4)&0x3fff;size_t q=at+6;
   for(unsigned s=0;s<n;s++){const unsigned k=unsigned(std::abs(int(int16_t(be16(m,q)))));q+=2;
    for(unsigned j=0;j<k;j++){check(be16(m,q+j*6)<count,"strip index outside vertices");}q+=size_t(k)*6;++strips;}
   check(q<=at+size,"strip data outside chunk");if(piece_material)++piece_chunks;}
  at+=size;}
 check(piece_chunks>0,"no piece chunk");
 std::cout<<"  model "<<m.size()<<" bytes, "<<count<<" vertices, "<<strips<<" strips, "<<piece_chunks<<" piece chunk(s)"<<std::endl;
}
static void draw(const PreviewModel& model,float yaw,const fs::path& out){
 std::vector<rsx_ui_quad> quads;render_preview(model,yaw,quads,0,0,230,225);
 const unsigned W=230*2,H=225*2;std::vector<uint8_t> rgba(size_t(W)*H*4,0);for(size_t i=3;i<rgba.size();i+=4)rgba[i]=255;
 for(const auto& q:quads){const int x0=int(q.x*2),y0=int(q.y*2),x1=int((q.x+q.w)*2+.5f),y1=int((q.y+q.h)*2+.5f);
  for(int y=std::max(0,y0);y<std::min<int>(H,std::max(y1,y0+1));y++)for(int x=std::max(0,x0);x<std::min<int>(W,std::max(x1,x0+1));x++){
   uint8_t* d=&rgba[(size_t(y)*W+x)*4];const float a=float(q.argb>>24)/255.f;
   d[0]=uint8_t(d[0]*(1-a)+((q.argb>>16)&255)*a);d[1]=uint8_t(d[1]*(1-a)+((q.argb>>8)&255)*a);d[2]=uint8_t(d[2]*(1-a)+(q.argb&255)*a);}}
 auto png=skin_data::encode_png(W,H,rgba);std::ofstream f(out,std::ios::binary);f.write(reinterpret_cast<const char*>(png.data()),std::streamsize(png.size()));
}
int wmain(int argc,wchar_t** argv){
 try{
  if(argc!=4)throw std::runtime_error("Usage: test <system> <skins-folder> <output-folder>");
  const fs::path system=argv[1],folder=argv[2],out=argv[3];fs::create_directories(out);
  if(folder==L"catalog"){   // scratch: still pictures of the "en9" humanoids
   for(unsigned c=0;c<appearance_count;c++){
    {const std::string n=catalog[c].name;if(n!="CJ"&&n.rfind("ALFRED",0)!=0&&n!="RODRIGO")continue;}
    fs::path file;std::string error;
    if(!prepare_appearance_asset(system,out/"cache",c,file,error)){std::cout<<catalog[c].name<<": prepare failed: "<<error<<std::endl;continue;}
    PlayerAsset asset;if(!load_player_asset(file,asset,error)){std::cout<<catalog[c].name<<": load failed: "<<error<<std::endl;continue;}
    {size_t total=0;for(const auto& r:asset.resources)total+=r.bytes.size();std::cout<<catalog[c].name<<" model="<<asset.model.size()<<" motion="<<asset.motion.size()<<" total="<<total<<std::endl;}
    PreviewModel model;if(!make_preview(asset,model,error)){std::cout<<catalog[c].name<<": preview failed: "<<error<<std::endl;continue;}
    std::vector<StaticRun> runs;if(!render_static(model,.45f,runs)){std::cout<<catalog[c].name<<": render failed"<<std::endl;continue;}
    std::vector<uint8_t> rgba(size_t(static_w)*static_h*4,0);for(size_t i=0;i<rgba.size();i+=4){rgba[i]=34;rgba[i+1]=28;rgba[i+2]=20;rgba[i+3]=255;}
    for(const auto& r:runs){const float a=float(r.argb>>24)/255.f;for(unsigned y=r.y;y<unsigned(r.y)+r.h;y++)for(unsigned x=r.x;x<unsigned(r.x)+r.w;x++){uint8_t* d=&rgba[(size_t(y)*static_w+x)*4];
      d[0]=uint8_t(d[0]*(1-a)+((r.argb>>16)&255)*a);d[1]=uint8_t(d[1]*(1-a)+((r.argb>>8)&255)*a);d[2]=uint8_t(d[2]*(1-a)+(r.argb&255)*a);}}
    auto png=skin_data::encode_png(static_w,static_h,rgba);std::ofstream f(out/(std::string(catalog[c].name)+".png"),std::ios::binary);f.write(reinterpret_cast<const char*>(png.data()),std::streamsize(png.size()));
    std::cout<<catalog[c].name<<": ok"<<std::endl;
   }
   return 0;
  }
  auto skins=skin_data::scan(folder);unsigned done=0;
  for(const auto& skin:skins){
   skin_data::GameGeometry g;std::string error;
   if(!skin_data::build_game_geometry(skin,2800,g,error)){std::cout<<"SKIP "<<skin.name<<": "<<error<<std::endl;continue;}
   std::cout<<"SKIN "<<skin.name<<": "<<g.vertices.size()<<" vertices, "<<g.triangles.size()<<" triangles"<<std::endl;
   const unsigned slot=skin.character==1?4u:0u;   // Chris's hidden slots come after Claire's four
   skin_data::store_slot(slot,g);fs::path file;
   if(!prepare_appearance_asset(system,out/"cache",skin_first+slot,file,error))throw std::runtime_error("prepare: "+error);
   PlayerAsset asset;if(!load_player_asset(file,asset,error))throw std::runtime_error("load: "+error);
   validate(asset,unsigned(g.vertices.size()),skin.character==1?6u:5u);
   PlayerAsset baseline;if(!load_player_asset(system/(skin.character==1?"pl01.arc":"pl00.arc"),baseline,error)||!compatible_player_skin(baseline,asset,error))throw std::runtime_error("compatible: "+error);
   check(asset.motion==baseline.motion,"motion blocks must be the character's own");
   PreviewModel model;if(!make_preview(asset,model,error))throw std::runtime_error("preview: "+error);
   // The atlas is texture 5; the body textures (by hash) keep Claire's own pixels.
   for(const auto& [number,path]:skin.textures){PreviewTexture t;std::string e;if(number<model.textures.size()&&load_png_texture(path,256,t,e))model.textures[number]=std::move(t);}
   const std::string base=(out/("skin"+std::to_string(done))).string();
   {std::vector<StaticRun> runs;check(render_static(model,.45f,runs),"still preview");   // the menu's still image on a dark background
    std::vector<uint8_t> rgba(size_t(static_w)*static_h*4,0);for(size_t i=0;i<rgba.size();i+=4){rgba[i]=34;rgba[i+1]=28;rgba[i+2]=20;rgba[i+3]=255;}
    for(const auto& r:runs){const float a=float(r.argb>>24)/255.f;for(unsigned y=r.y;y<unsigned(r.y)+r.h;y++)for(unsigned x=r.x;x<unsigned(r.x)+r.w;x++){uint8_t* d=&rgba[(size_t(y)*static_w+x)*4];
      d[0]=uint8_t(d[0]*(1-a)+((r.argb>>16)&255)*a);d[1]=uint8_t(d[1]*(1-a)+((r.argb>>8)&255)*a);d[2]=uint8_t(d[2]*(1-a)+(r.argb&255)*a);}}
    auto png=skin_data::encode_png(static_w,static_h,rgba);std::ofstream f(base+"_still.png",std::ios::binary);f.write(reinterpret_cast<const char*>(png.data()),std::streamsize(png.size()));
    std::cout<<"  still preview: "<<runs.size()<<" rectangles"<<std::endl;}
   draw(model,0.f,base+"_front.png");draw(model,3.14159f,base+"_back.png");draw(model,1.57f,base+"_side.png");
   ++done;
  }
  check(done>0,"no skin with pieces tested");std::cout<<"PASS "<<done<<" skin(s)"<<std::endl;return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<std::endl;return 1;}
}
