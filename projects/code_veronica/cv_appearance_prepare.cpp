// Native counterpart of the local appearance preparation scripts. No bundled
// game resources or Python runtime. Conversion is lazy, bounded and cached.
#include "cv_appearance_prepare.h"
#include "cv_appearance_assets.h"
#include "cv_appearance_catalog.h"
#include "cv_appearance_skin_data.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <map>
#include <cstdlib>
#include <mutex>
#include <sstream>
#include <stdexcept>
#define NOMINMAX
#include <windows.h>
#include "zlib.h"
namespace cv_appearance { namespace {
using B=std::vector<uint8_t>;
using V=std::array<double,3>;
constexpr size_t limit=32*1024*1024;
constexpr uint32_t ALD=0x74afe18c,ENEMY=0x108f442e,TEX=0x241f5deb,DDS=0x6505b384,SCRA=0x73850d05;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void bounds(const B& b,size_t p,size_t n){require(p<=b.size()&&n<=b.size()-p,"Appearance data outside resource");}
uint32_t u(const B& b,size_t p){bounds(b,p,4);return uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|b[p+3];}
unsigned h(const B& b,size_t p){bounds(b,p,2);return unsigned(b[p])<<8|b[p+1];}
uint32_t le(const B& b,size_t p){bounds(b,p,4);return uint32_t(b[p])|uint32_t(b[p+1])<<8|uint32_t(b[p+2])<<16|uint32_t(b[p+3])<<24;}
void put(B& b,size_t p,uint32_t v){bounds(b,p,4);for(unsigned i=0;i<4;i++)b[p+i]=uint8_t(v>>(24-i*8));}
void puth(B& b,size_t p,unsigned v){bounds(b,p,2);b[p]=uint8_t(v>>8);b[p+1]=uint8_t(v);}
void putle(B& b,size_t p,uint32_t v){bounds(b,p,4);for(unsigned i=0;i<4;i++)b[p+i]=uint8_t(v>>(i*8));}
double real(const B& b,size_t p){uint32_t bits=u(b,p);float f;std::memcpy(&f,&bits,4);require(std::isfinite(f),"Nonfinite appearance coordinate");return f;}
void putf(B& b,size_t p,double d){float f=float(d);require(std::isfinite(f),"Appearance coordinate overflow");uint32_t v;std::memcpy(&v,&f,4);put(b,p,v);}
B slice(const B& b,size_t p,size_t n){bounds(b,p,n);return B(b.begin()+p,b.begin()+p+n);}
void append(B& dst,const B& src){require(dst.size()+src.size()<=limit,"Appearance size exceeds limit");dst.insert(dst.end(),src.begin(),src.end());}
void word(B& b,uint32_t v){size_t p=b.size();b.resize(p+4);put(b,p,v);}
B read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary|std::ios::ate);require(bool(f),"Appearance source archive missing");auto n=f.tellg();require(n>0&&n<=std::streamoff(limit),"Invalid appearance archive size");B b(size_t(n),0);f.seekg(0);require(bool(f.read((char*)b.data(),n)),"Cannot read appearance source archive");return b;}
std::string key(const std::vector<std::filesystem::path>& sources,const B& extra={}){
 uint64_t hash=14695981039346656037ull;
 auto feed=[&](const void* data,size_t size){auto p=(const uint8_t*)data;for(size_t i=0;i<size;i++){hash^=p[i];hash*=1099511628211ull;}};
 const std::string recipe="native-appearance-v2";feed(recipe.data(),recipe.size());
 for(const auto& p:sources){auto s=std::filesystem::absolute(p).lexically_normal().u8string();feed(s.data(),s.size());B b=read(p);const auto n=b.size();feed(&n,sizeof n);feed(b.data(),b.size());}
 if(!extra.empty()){const auto n=extra.size();feed(&n,sizeof n);feed(extra.data(),extra.size());}
 std::ostringstream out;out<<std::hex<<std::setw(16)<<std::setfill('0')<<hash;return out.str();
}
void atomic_write(const std::filesystem::path& file,const B& bytes){
 std::filesystem::create_directories(file.parent_path());auto temp=file;temp+=L".tmp-"+std::to_wstring(GetCurrentProcessId());
 try{std::ofstream f(temp,std::ios::binary|std::ios::trunc);require(bool(f),"Cannot write appearance cache");f.write((const char*)bytes.data(),bytes.size());f.close();require(bool(f),"Appearance cache write failed");require(MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,"Cannot finalize appearance cache");}
 catch(...){std::error_code ec;std::filesystem::remove(temp,ec);throw;}
}
std::vector<Resource> load(const std::filesystem::path& p){std::vector<Resource> r;std::string error;if(!load_archive_resources(p,r,error))throw std::runtime_error(error);return r;}
Resource& find(std::vector<Resource>& r,uint32_t type,const std::string& name={}){for(auto& a:r)if(a.type==type&&(name.empty()||a.name==name))return a;throw std::runtime_error("Required appearance resource missing");}
bool ends(const std::string& s,const std::string& tail){return s.size()>=tail.size()&&s.compare(s.size()-tail.size(),tail.size(),tail)==0;}
std::vector<B> parts(const B& b){std::vector<B> out;size_t p=0;while(p+4<=b.size()){uint32_t n=u(b,p);p+=4;if(n==0xffffffff)return out;out.push_back(slice(b,p,n));p+=n;require(out.size()<256,"Too many appearance model chunks");}throw std::runtime_error("Unterminated appearance model");}
std::array<B,3> player(std::vector<Resource>& r){auto& b=find(r,ALD).bytes;std::array<B,3> out;size_t p=0;for(auto& v:out){auto n=u(b,p);p+=4;v=slice(b,p,n);p+=n;}return out;}
std::array<uint8_t,16> checksum(const B& b,size_t start,size_t n){
 const unsigned rotations[]={7,2,5,4,6,3,1,4,2,6,7,3,5,7,1,5},seeds[]={135,85,7,181,75,4,165,174,199,103,190,203,1,80,88,68};
 std::array<uint8_t,16> out{};for(unsigned j=0;j<16;j++){unsigned v=seeds[j];for(size_t at=j;at<n;at+=16)v+=b[start+at];v&=255;out[j]=uint8_t((v<<rotations[j])|(v>>(8-rotations[j])));}return out;
}
B archive(const std::vector<Resource>& records,size_t fixed_logical=0){
 require(records.size()<=4096,"Too many generated appearance resources");B logical(8+80*records.size());put(logical,0,0x00435241);puth(logical,4,8);puth(logical,6,unsigned(records.size()));
 for(size_t i=0;i<records.size();i++){const auto& r=records[i];require(r.name.size()<64&&r.bytes.size()<limit,"Invalid generated appearance resource");size_t a=8+i*80;std::memcpy(logical.data()+a,r.name.data(),r.name.size());uLongf size=compressBound(uLong(r.bytes.size()));B data(size);
  require(compress2(data.data(),&size,r.bytes.data(),uLong(r.bytes.size()),Z_BEST_COMPRESSION)==Z_OK,"Appearance compression failed");data.resize(size);
  put(logical,a+64,r.type);put(logical,a+68,uint32_t(data.size()));put(logical,a+72,uint32_t(r.bytes.size()<<3)|2);put(logical,a+76,uint32_t(logical.size()));append(logical,data);
 }
 if(fixed_logical){require(logical.size()<=fixed_logical,"Generated lens archive exceeds original allocation");logical.resize(fixed_logical);}else logical.resize((logical.size()+15)&~size_t(15));
 B out(16);put(out,0,0x00534648);put(out,4,0x10001);put(out,8,uint32_t(logical.size()));
 for(size_t p=0;p<logical.size();p+=0x1fff0){B chunk=slice(logical,p,std::min(size_t(0x1fff0),logical.size()-p));chunk.resize((chunk.size()+15)&~size_t(15));auto sum=checksum(chunk,0,chunk.size());append(out,chunk);out.insert(out.end(),sum.begin(),sum.end());}return out;
}
B lens(const std::filesystem::path& system){
 B original=read(system/"pl03.arc");require(u(original,0)==0x00534648,"Unsupported original lens archive");auto p=load(system/"pl03.arc"),room=load(system.parent_path()/"rdx_lnk/rm_1002.arc");
 std::string prefix;for(const auto& r:room)if(r.type==0x7db518e8&&ends(r.name,"\\ob_1127")){prefix=r.name;break;}require(!prefix.empty(),"Wesker accessory source missing");
 Resource texture=find(room,TEX,prefix+"\\tex0000_BM");auto extra=find(room,DDS,prefix).bytes,scra=find(room,SCRA,prefix+"_tex").bytes;
 size_t d=0;while(d<p.size()&&p[d].type!=DDS)++d;require(d<p.size(),"Wesker DDS missing");
 require(le(p[d].bytes,8)==12&&le(extra,8)==1,"Unsupported Wesker DDS layout");putle(p[d].bytes,8,13);append(p[d].bytes,slice(extra,12,extra.size()-12));
 auto& s=find(p,SCRA).bytes;require(h(s,6)==13&&scra.size()>=16&&s.size()>=16,"Unsupported Wesker texture script");B tail=slice(s,s.size()-8,8);s.resize(s.size()-8);puth(s,6,14);append(s,slice(scra,8,8));append(s,tail);
 p.insert(p.begin()+d,std::move(texture));B out=archive(p,u(original,8));require(out.size()==original.size(),"Wesker overlay must preserve original file length");return out;
}
struct Node{B raw;V local{},world{};int parent=-1,child=-1,sibling=-1;};
// strict: every node has no rotation and scale 1. Skin pieces only need the hip's rest position, so Chris's body
// (a node scaled 0.97) is read with strict=false: translations are still summed down the tree.
std::vector<Node> rig(const B& mdl,bool strict=true){
 unsigned count=h(mdl,6),header=h(mdl,4);uint32_t root=u(mdl,12);require(header==16&&count>0&&count<64,"Unsupported appearance skeleton");std::vector<Node> nodes(count);std::vector<bool> seen(count);
 for(unsigned i=0;i<count;i++){auto& n=nodes[i];n.raw=slice(mdl,header+root+52*i,52);for(unsigned a=0;a<3;a++){n.local[a]=real(n.raw,8+a*4);require(!strict||(u(n.raw,20+a*4)==0&&std::abs(real(n.raw,32+a*4)-1)<1e-5),"Unsupported appearance bone transform");}
  auto link=[&](size_t p){uint32_t ref=u(n.raw,p);if(ref==0xffffffff)return -1;require(ref>=root&&(ref-root)%52==0&&(ref-root)/52<count,"Invalid appearance bone link");return int((ref-root)/52);};n.child=link(44);n.sibling=link(48);
 }
 auto walk=[&](auto& self,int i,int parent)->void{require(i>=0&&size_t(i)<nodes.size()&&!seen[i],"Cyclic appearance skeleton");seen[i]=true;auto& n=nodes[i];n.parent=parent;for(unsigned a=0;a<3;a++)n.world[a]=n.local[a]+(parent>=0?nodes[parent].world[a]:0);if(n.child>=0)self(self,n.child,i);if(n.sibling>=0)self(self,n.sibling,parent);};walk(walk,0,-1);require(std::all_of(seen.begin(),seen.end(),[](bool v){return v;}),"Disconnected appearance skeleton");return nodes;
}
std::vector<unsigned> mapping(const std::string& id,size_t count){std::vector<unsigned> m;
 if(id=="en51a00")m={0,1,2,3,4,5,7,8,9,11,12,13,14,15,16,18,19,20};
 else if(id.rfind("en01",0)==0)m={0,1,14,15,16,18,19,20,2,3,4,5,7,8,9,11,12,13};
 else if(id=="en26a00")m={0,1,14,15,16,14,18,19,20,18,2,3,4,5,7,8,9,11,12,13};
 else if(id=="en12a00")for(unsigned i=0;i<22;i++)m.push_back(i);
 else if(id.rfind("en9",0)==0&&count==27)m={   // the 27-joint people of the story (Alexia, Alfred...)
  0,1,2,3,4,5,5,5,5,5,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21};
 require(m.size()==count,"Unsupported humanoid skeleton mapping");return m;
}
struct TexName{B name;uint32_t attr;};
std::vector<TexName> texlist(const B& mdl){size_t a=16+u(mdl,8);auto ptr=u(mdl,a),count=u(mdl,a+4);require(count<4096,"Invalid appearance texture count");std::vector<TexName> out;for(unsigned i=0;i<count;i++){size_t p=16+ptr+12*i,n=16+le(mdl,p),end=n;bounds(mdl,n,1);while(end<mdl.size()&&mdl[end])++end;require(end<mdl.size(),"Unterminated appearance texture name");out.push_back({slice(mdl,n,end-n),u(mdl,p+4)});}return out;}
B convert(const B& source,const B& skin,const B& baseline,const std::string& id){
 auto nodes=rig(source),target=rig(baseline);auto map=mapping(id,nodes.size());require(target.size()==22,"Invalid player template rig");std::array<V,22> globals{};std::array<bool,22> assigned{};
 for(size_t i=0;i<nodes.size();i++)if(!assigned[map[i]]){globals[map[i]]=nodes[i].world;assigned[map[i]]=true;}
 for(unsigned i=0;i<22;i++)if(!assigned[i]){require(target[i].parent>=0,"Missing humanoid root");globals[i]=globals[target[i].parent];}
 require(globals[7][0]>.5&&globals[11][0]<-.5&&globals[14][1]<globals[1][1]&&globals[18][1]<globals[1][1]&&globals[9][1]>globals[14][1]&&globals[13][1]>globals[18][1],"Humanoid joint orientation differs");
 require(u(skin,0)==0x534b494e,"Humanoid skin missing");std::vector<B> tables(nodes.size());size_t at=4;
 for(size_t i=0;i<nodes.size();i++){auto flags=u(skin,at);at+=4;require(flags==0||flags==1||flags==3,"Unsupported humanoid skin flags");if(!flags)continue;bounds(skin,at,4);at+=4;if(flags&2){auto n=u(skin,at);at+=4;require(n<65536,"Skin table too large");tables[i]=slice(skin,at,n*4);at+=n*4;}}
 require(skin.size()-at==0||skin.size()-at==4,"Unexpected humanoid skin tail");
 B verts,weights,poly;unsigned vertex_count=0;
 for(size_t i=0;i<nodes.size();i++){auto g=u(nodes[i].raw,4);if(g==0xffffffff)continue;size_t gp=16+g,vp=16+u(source,gp),pp=16+u(source,gp+4);bounds(source,vp,64);require(source[vp]==0x33,"Unsupported humanoid vertex format");unsigned first=h(source,vp+4),count=h(source,vp+6);bounds(source,vp+64+count*32,1);require(source[vp+64+count*32]==255&&vertex_count+count<65536,"Invalid humanoid vertex buffer");auto& table=tables[i];require(table.empty()||table.size()==count*4,"Humanoid skin/vertex mismatch");
  for(unsigned k=0;k<count;k++){B v=slice(source,vp+64+k*32,32);for(unsigned a=0;a<3;a++)putf(v,a*4,real(v,a*4)+nodes[i].world[a]-globals[1][a]);append(verts,v);B w=table.empty()?B{uint8_t(i),9,uint8_t(i),9}:slice(table,k*4,4);require(w[0]<nodes.size()&&(w[2]<nodes.size()||(w[2]==255&&w[3]==0)),"Invalid humanoid weights");w[0]=uint8_t(map[w[0]]);if(w[2]!=255)w[2]=uint8_t(map[w[2]]);append(weights,w);}
  append(poly,B{8,0,0,0});size_t p=pp;bool ended=false;
  for(unsigned guard=0;guard<4096;guard++){bounds(source,p,1);unsigned op=source[p];if(op==255){ended=true;break;}size_t size=op==8?4:4+h(source,p+2)*2;B c=slice(source,p,size);
   if(op==65||op==66){unsigned num=h(c,4);require(!(num>>14),"Unsupported humanoid polygon flags");size_t q=6;
    for(unsigned strip=0;strip<num;strip++){int count_strip=int16_t(h(c,q));unsigned n=unsigned(std::abs(count_strip));q+=2;require(n>=3,"Invalid humanoid strip");for(unsigned j=0;j<n;j++){unsigned old=h(c,q);require(old>=first&&old<first+count,"Humanoid index outside vertex buffer");puth(c,q,vertex_count+old-first);if(op==65)for(unsigned axis:{2u,4u}){int uv=int16_t(h(c,q+axis))*4;require(uv>=-32768&&uv<=32767,"Humanoid UV overflow");puth(c,q+axis,unsigned(uv));}q+=6;}}require(q<=size&&size-q<=2,"Invalid humanoid polygon size");c[0]=66;
   }else require(op==8||op==17||op==18||op==19,"Unknown humanoid polygon opcode");append(poly,c);p+=size;
  }require(ended,"Unterminated humanoid polygons");vertex_count+=count;
 }
 require(vertex_count>0&&weights.size()==vertex_count*4,"Empty humanoid mesh");for(size_t i=0;i<weights.size();i+=2)require(weights[i]!=0,"Humanoid vertex attached to player root");append(poly,B{255,0,0,0});
 B payload(22*52);auto add=[&](const B& b,size_t alignment=4){payload.resize((payload.size()+alignment-1)&~(alignment-1));unsigned p=unsigned(payload.size());append(payload,b);return p;};
 V center{},minimum{},maximum{};for(unsigned a=0;a<3;a++){minimum[a]=maximum[a]=real(verts,a*4);for(unsigned i=1;i<vertex_count;i++){double v=real(verts,i*32+a*4);minimum[a]=std::min(minimum[a],v);maximum[a]=std::max(maximum[a],v);}center[a]=(minimum[a]+maximum[a])*.5;}
 double radius=0;for(unsigned i=0;i<vertex_count;i++){double square=0;for(unsigned a=0;a<3;a++){double d=real(verts,i*32+a*4)-center[a];square+=d*d;}radius=std::max(radius,std::sqrt(square));}require(radius>0,"Invalid humanoid bounds");
 B geometry(24);for(unsigned a=0;a<3;a++)putf(geometry,8+a*4,center[a]);putf(geometry,20,-radius);unsigned geo=add(geometry);B vertices(64);vertices[0]=0x33;puth(vertices,2,unsigned((64+verts.size())/4-1));puth(vertices,6,vertex_count);append(vertices,verts);append(vertices,B{255,0,0,0});unsigned vpos=add(vertices,16),ppos=add(poly);put(payload,geo,vpos);put(payload,geo+4,ppos);
 auto names=texlist(source);unsigned tpos=add(B(8)),entries=add(B(12*names.size()));put(payload,tpos,entries);put(payload,tpos+4,unsigned(names.size()));
 for(size_t j=0;j<names.size();j++){B name=names[j].name;name.push_back(0);unsigned pos=add(name);putle(payload,entries+j*12,pos);putle(payload,entries+j*12+4,names[j].attr);}
 for(unsigned i=0;i<22;i++){B rec=target[i].raw;auto flags=u(rec,0);require((i==1)==!(flags&8),"Unexpected player evaluation flags");put(rec,4,i==1?geo:0xffffffff);for(unsigned a=0;a<3;a++){double p=globals[i][a]-(target[i].parent>=0?globals[target[i].parent][a]:0);require(!(flags&1)||std::abs(p)<1e-4,"Nonzero identity player joint");putf(rec,8+a*4,p);}put(rec,44,target[i].child<0?0xffffffff:target[i].child*52);put(rec,48,target[i].sibling<0?0xffffffff:target[i].sibling*52);std::copy(rec.begin(),rec.end(),payload.begin()+i*52);}
 B mdl(16);put(mdl,0,0x4d444cbc);puth(mdl,4,16);puth(mdl,6,22);put(mdl,8,tpos);payload.resize((payload.size()+3)&~size_t(3));append(mdl,payload);
 B sk{'S','K','I','N'};for(unsigned i=0;i<22;i++){word(sk,i==0?0:i==1?3:1);if(!i)continue;word(sk,0);if(i==1){word(sk,vertex_count);append(sk,weights);}}word(sk,0xffffffff);
 B data(8+12*names.size());put(data,0,8);put(data,4,unsigned(names.size()));for(size_t j=0;j<names.size();j++){unsigned pos=unsigned(data.size());append(data,names[j].name);data.push_back(0);putle(data,8+12*j,pos);putle(data,12+12*j,names[j].attr);}data.resize((data.size()+3)&~size_t(3));B expr(16);put(expr,0,0x4d444c13);puth(expr,4,16);put(expr,12,0xffffffff);append(expr,data);
 B out;for(const auto* b:{&sk,&mdl,&expr,&expr}){word(out,unsigned(b->size()));append(out,*b);}word(out,0xffffffff);require(out.size()<0x30000,"Converted humanoid exceeds player allocation");return out;
}
struct Selection{const char* id;const char* room;};
constexpr Selection selections[]={
 {"en12a00","rm_5820.arc"},{"en95a00","rm_2030.arc"},{"en94a00","rm_1020.arc"},{"en96a01","rm_9180.arc"},{"en98a00","rm_0000.arc"}};
static_assert(std::size(selections)+original_appearance_count==skin_first&&skin_first+skin_slot_count==appearance_count);
B humanoid(const std::filesystem::path& system,unsigned choice){
 const auto& item=selections[choice-original_appearance_count];std::string id=item.id;auto claire=load(system/"pl00.arc"),chris=load(system/"pl01.arc"),room=load(system.parent_path()/"rdx_lnk"/item.room);
 auto base_player=player(claire);B baseline;for(const auto& part:parts(base_player[0]))if(part.size()>=8&&u(part,0)>>8==0x4d444c&&h(part,6)==22){baseline=part;break;}require(!baseline.empty(),"Player conversion template missing");
 std::string name;for(const auto& r:room)if(r.type==ENEMY&&ends(r.name,"\\"+id)){name=r.name;break;}require(!name.empty(),"Selected humanoid missing from room");auto chunks=parts(find(room,ENEMY,name).bytes);B mdl;for(const auto& c:chunks)if(c.size()>=4&&(u(c,0)>>8)==0x4d444c){mdl=c;break;}require(!chunks.empty()&&!mdl.empty(),"Humanoid model chunks missing");B converted=convert(mdl,chunks[0],baseline,id);
 auto& donor=(id.rfind("en12",0)==0||id.rfind("en95",0)==0)?claire:chris;auto bp=player(donor);const auto& primary=find(donor,ALD);const auto& dds=find(room,DDS,name);const auto& scra=find(room,SCRA,name+"_tex");
 std::vector<Resource> records;std::string primary_name=primary.name.substr(0,primary.name.find_last_of('\\')+1)+catalog[choice].archive;B ald;for(const auto* b:{&converted,&bp[1],&bp[2]}){word(ald,unsigned(b->size()));append(ald,*b);}records.push_back({primary_name,ALD,std::move(ald)});
 unsigned count=le(dds.bytes,8);require(count<4096,"Invalid humanoid DDS count");size_t p=12;
 for(unsigned i=0;i<count;i++){unsigned n=le(dds.bytes,p+8);B raw=slice(dds.bytes,p+12,n);auto zero=std::find(raw.begin(),raw.end(),0);std::string tex(raw.begin(),zero);records.push_back(find(room,TEX,tex));p+=20+n;}
 require(h(scra.bytes,6)==count+1,"Humanoid material count differs");records.push_back(dds);records.push_back(scra);return archive(records);
}
// CJ bonus model (appearance-assets/build_cj_mod.py): a fan-made mesh, skin
// table and DXT1 textures embedded in the port as RCDATA CV_CJ_MOD. Its 22
// joint records ship zeroed; Chris's skeleton, motions and texture headers are
// taken here from the selected game's own pl01.arc, so no game data is bundled.
B cj_blob(){
 if(HRSRC res=FindResourceW(GetModuleHandleW(nullptr),L"CV_CJ_MOD",MAKEINTRESOURCEW(10))){
  HGLOBAL data=LoadResource(GetModuleHandleW(nullptr),res);DWORD n=SizeofResource(GetModuleHandleW(nullptr),res);
  if(const void* p=data?LockResource(data):nullptr)if(n)return B((const uint8_t*)p,(const uint8_t*)p+n);
 }
 wchar_t exe[32768]{};DWORD n=GetModuleFileNameW(nullptr,exe,32768);require(n&&n<32768,"Cannot locate port folder");
 return read(std::filesystem::path(exe).parent_path()/"assets/cj/cj_mod.bin");
}
B cj(const std::filesystem::path& system,unsigned choice,const B& blob){
 require(blob.size()>=20&&u(blob,0)==0x4356434a&&u(blob,4)==1,"CJ model data is missing or invalid");
 size_t at=8;const uint32_t model_size=u(blob,at);at+=4;B model=slice(blob,at,model_size);at+=model_size;
 const uint32_t tex_count=u(blob,at),tex_size=u(blob,at+4);at+=8;require(tex_count==6&&size_t(tex_count)*tex_size==blob.size()-at,"CJ texture data is invalid");
 auto chris=load(system/"pl01.arc");auto bp=player(chris);
 B skeleton;for(const auto& part:parts(bp[0]))if(part.size()>=16&&u(part,0)>>8==0x4d444c&&h(part,6)==22){skeleton=part;break;}require(!skeleton.empty(),"Chris skeleton missing");
 const size_t source_root=16+u(skeleton,12);for(unsigned i=0;i<22;i++)for(unsigned a=0;a<3;a++)putf(skeleton,source_root+i*52+32+a*4,1.0);
 auto target=rig(skeleton);
 // Model blocks: SKIN, MDL, expression, expression. Fill the MDL joint records.
 auto blocks=parts(model);require(blocks.size()==4&&blocks[1].size()>=16&&u(blocks[1],0)==0x4d444cbc&&h(blocks[1],6)==22,"CJ model layout is invalid");
 B& mdl=blocks[1];const size_t root=16+u(mdl,12);bounds(mdl,root,22*52);
 for(unsigned i=0;i<22;i++)require(std::all_of(mdl.begin()+root+i*52,mdl.begin()+root+i*52+52,[](uint8_t b){return b==0;}),"CJ joint records must ship empty");
 // The geometry record follows the joint table (the converter's first allocation).
 const uint32_t geo=uint32_t(22*52);
 for(unsigned i=0;i<22;i++){B rec=target[i].raw;require((i==1)==!(u(rec,0)&8),"Unexpected player evaluation flags");put(rec,4,i==1?geo:0xffffffff);put(rec,44,target[i].child<0?0xffffffff:uint32_t(target[i].child*52));put(rec,48,target[i].sibling<0?0xffffffff:uint32_t(target[i].sibling*52));std::copy(rec.begin(),rec.end(),mdl.begin()+root+i*52);}
 B data;for(const auto& b:blocks){word(data,unsigned(b.size()));append(data,b);}word(data,0xffffffff);require(data.size()<0x30000,"CJ exceeds player allocation");
 const auto& primary=find(chris,ALD);const std::string dir=primary.name.substr(0,primary.name.find_last_of('\\')+1);
 std::vector<Resource> records;B ald;for(const auto* b:{&data,&bp[1],&bp[2]}){word(ald,unsigned(b->size()));append(ald,*b);}records.push_back({dir+catalog[choice].archive,ALD,std::move(ald)});
 const auto& tex_template=find(chris,TEX).bytes;require(tex_template.size()==48+size_t(tex_size),"Chris texture layout differs");
 auto dds=find(chris,DDS);const std::string donor=dds.name,prefix=dir+"cj33";
 B script{'S','C','R','A',0,8,0,7};
 for(unsigned i=0;i<tex_count;i++){char tail[16];std::snprintf(tail,sizeof tail,"\\tex%04u_BM",i);std::string name=prefix+tail;B tex=slice(tex_template,0,48);append(tex,slice(blob,at+size_t(i)*tex_size,tex_size));records.push_back({name,TEX,std::move(tex)});
  word(script,TEX);word(script,~uint32_t(crc32(0,(const Bytef*)name.data(),uInt(name.size()))));}
 word(script,DDS);word(script,~uint32_t(crc32(0,(const Bytef*)prefix.data(),uInt(prefix.size()))));
 // Point Chris's material table at the CJ textures (same slots and fields).
 size_t replaced=0;for(size_t p=0;p+donor.size()<=dds.bytes.size();){if(std::equal(donor.begin(),donor.end(),dds.bytes.begin()+p)){require(prefix.size()==donor.size(),"CJ texture prefix length differs");std::copy(prefix.begin(),prefix.end(),dds.bytes.begin()+p);p+=donor.size();++replaced;}else ++p;}
 require(replaced==tex_count,"Chris material table differs");dds.name=prefix;records.push_back(std::move(dds));records.push_back({prefix+"_tex",SCRA,std::move(script)});
 return archive(records);
}

// ---- Claire with a skin's 3D pieces -------------------------------------------------------------
// Claire's own body is already one geometry on hip node 1, with one rigid bone per vertex. The pieces
// are appended to that geometry (vertices, one more material, their bone weights); the texture list
// gains a sixth entry that the pieces' atlas fills. Everything else is Claire's own data.
uint32_t block_place(B& block,const B& bytes,size_t alignment){   // appends at an aligned offset; returns it relative to the block payload
 size_t at=(block.size()-16+alignment-1)/alignment*alignment+16;block.resize(at);append(block,bytes);return uint32_t(at-16);
}
B texlist_with_skin(const B& block){   // a texture-only block (blink state) with the extra entry
 auto names=texlist(block);names.push_back({B{'s','k','i','n'},0});
 B data(8+12*names.size());put(data,0,8);put(data,4,unsigned(names.size()));
 for(size_t j=0;j<names.size();j++){size_t pos=data.size();B n=names[j].name;n.push_back(0);append(data,n);putle(data,8+12*j,uint32_t(pos));putle(data,12+12*j,names[j].attr);}
 data.resize((data.size()+3)&~size_t(3));B out=slice(block,0,16);put(out,8,0);append(out,data);return out;
}
B encode_dxt1(const std::vector<uint8_t>& rgba,unsigned size){
 const unsigned mips=[&]{unsigned n=0;for(unsigned s=size;s>1;s>>=1)++n;return n;}();
 std::vector<std::vector<uint8_t>> level{rgba};
 for(unsigned m=1;m<mips;m++){
  const unsigned w=size>>m;std::vector<uint8_t> next(size_t(w)*w*4);const auto& src=level.back();
  for(unsigned y=0;y<w;y++)for(unsigned x=0;x<w;x++)for(unsigned c=0;c<4;c++){
   unsigned sum=0;for(unsigned d=0;d<4;d++)sum+=src[(size_t(2*y+d/2)*(2*w)+2*x+d%2)*4+c];next[(size_t(y)*w+x)*4+c]=uint8_t((sum+2)/4);}
  level.push_back(std::move(next));
 }
 B data;std::vector<uint32_t> offsets;
 const size_t start=16+4*size_t(mips);
 for(unsigned m=0;m<mips;m++){
  const unsigned w=size>>m,blocks=std::max(1u,w/4);offsets.push_back(uint32_t(start+data.size()));
  for(unsigned by=0;by<blocks;by++)for(unsigned bx=0;bx<blocks;bx++){
   int lo[3]={255,255,255},hi[3]={0,0,0};uint8_t px[16][3];
   for(unsigned k=0;k<16;k++){const unsigned x=std::min(w-1,bx*4+k%4),y=std::min(w-1,by*4+k/4);for(unsigned c=0;c<3;c++){px[k][c]=level[m][(size_t(y)*w+x)*4+c];lo[c]=std::min<int>(lo[c],px[k][c]);hi[c]=std::max<int>(hi[c],px[k][c]);}}
   auto pack=[](const int c[3]){return uint16_t(((c[0]*31+127)/255)<<11|((c[1]*63+127)/255)<<5|((c[2]*31+127)/255));};
   auto expand=[](uint16_t v,int out[3]){const int r=(v>>11)&31,g=(v>>5)&63,b=v&31;out[0]=(r<<3)|(r>>2);out[1]=(g<<2)|(g>>4);out[2]=(b<<3)|(b>>2);};
   int inset[3];for(int c=0;c<3;c++)inset[c]=(hi[c]-lo[c])/16;
   int top[3]={hi[0]-inset[0],hi[1]-inset[1],hi[2]-inset[2]},bottom[3]={lo[0]+inset[0],lo[1]+inset[1],lo[2]+inset[2]};
   uint16_t c0=pack(top),c1=pack(bottom);if(c0<c1)std::swap(c0,c1);
   int palette[4][3];expand(c0,palette[0]);expand(c1,palette[1]);
   for(int c=0;c<3;c++){palette[2][c]=(2*palette[0][c]+palette[1][c])/3;palette[3][c]=(palette[0][c]+2*palette[1][c])/3;}
   uint32_t bits=0;
   if(c0!=c1)for(unsigned k=0;k<16;k++){int best=0,score=1<<30;for(int p=0;p<4;p++){int d=0;for(int c=0;c<3;c++)d+=(px[k][c]-palette[p][c])*(px[k][c]-palette[p][c]);if(d<score){score=d;best=p;}}bits|=uint32_t(best)<<(2*k);}
   data.push_back(uint8_t(c0));data.push_back(uint8_t(c0>>8));data.push_back(uint8_t(c1));data.push_back(uint8_t(c1>>8));
   for(int k=0;k<4;k++)data.push_back(uint8_t(bits>>(8*k)));
  }
 }
 B out(16);put(out,0,0x00584554);put(out,4,0x20000098);put(out,8,(size<<6)|(size<<19)|mips);put(out,12,0x00011401);
 for(uint32_t o:offsets){word(out,o);}append(out,data);return out;
}
// Claire's own polygons, without the triangles lying wholly on transparent parts of the skin's textures
// (the original shoes or trousers the pieces replace). Strips are cut only around removed triangles.
B filter_polygons(const B& mdl,size_t from,size_t to,const skin_data::GameGeometry& g){
 B out;size_t at=from;unsigned material=0;size_t removed=0;
 auto transparent=[&](const skin_data::AlphaMap& map,float u,float v){
  u-=std::floor(u);v-=std::floor(v);
  const unsigned x=std::min(map.w-1,unsigned(u*map.w)),y=std::min(map.h-1,unsigned(v*map.h));return map.a[size_t(y)*map.w+x]<8;};
 while(at<to){
  const unsigned op=mdl[at];
  if(op==8){material=h(mdl,at+2)&0x1fff;out.insert(out.end(),mdl.begin()+at,mdl.begin()+at+4);at+=4;continue;}
  const size_t size=4+size_t(h(mdl,at+2))*2;bounds(mdl,at,size);
  const auto map=g.alpha.find(material);
  if((op!=65&&op!=66)||map==g.alpha.end()){out.insert(out.end(),mdl.begin()+at,mdl.begin()+at+size);at+=size;continue;}
  const float scale=op==65?256.f:1024.f;const unsigned header=h(mdl,at+4);const unsigned strips=header&0x3fff;
  B body;unsigned kept=0;size_t q=at+6;
  for(unsigned st=0;st<strips;st++){
   const int signed_count=int16_t(h(mdl,q));const unsigned n=unsigned(std::abs(signed_count));q+=2;
   auto uv=[&](unsigned j,float& u,float& v){u=float(int16_t(h(mdl,q+j*6+2)))/scale;v=float(int16_t(h(mdl,q+j*6+4)))/scale;};
   auto emit=[&](unsigned first_triangle,unsigned last_triangle){
    const unsigned start=first_triangle-2,count=last_triangle-start+1;const bool negative=(signed_count<0)!=bool(start&1);
    const int c=negative?-int(count):int(count);body.push_back(uint8_t(uint16_t(c)>>8));body.push_back(uint8_t(uint16_t(c)));
    body.insert(body.end(),mdl.begin()+q+start*6,mdl.begin()+q+(last_triangle+1)*6);++kept;
   };
   unsigned run=0;
   for(unsigned k=2;k<n;k++){
    float u[3],v[3];uv(k-2,u[0],v[0]);uv(k-1,u[1],v[1]);uv(k,u[2],v[2]);
    const float cu=(u[0]+u[1]+u[2])/3,cv=(v[0]+v[1]+v[2])/3;
    const bool gone=transparent(map->second,u[0],v[0])&&transparent(map->second,u[1],v[1])&&transparent(map->second,u[2],v[2])&&transparent(map->second,cu,cv);
    if(gone){++removed;if(run)emit(run,k-1);run=0;}else if(!run)run=k;
   }
   if(run)emit(run,n-1);
   q+=size_t(n)*6;
  }
  if(kept){
   if((body.size()+2)%4)body.insert(body.end(),{0,0});
   const unsigned words=unsigned((body.size()+2)/2);require(words<65536&&kept<0x4000,"Filtered strip chunk too large");
   out.push_back(uint8_t(op));out.push_back(mdl[at+1]);out.push_back(uint8_t(words>>8));out.push_back(uint8_t(words));
   const unsigned head=(header&0xc000)|kept;out.push_back(uint8_t(head>>8));out.push_back(uint8_t(head));out.insert(out.end(),body.begin(),body.end());
  }
  at+=size;
 }
 std::fprintf(stderr,"[appearance] skin hides %zu original triangles\n",removed);
 return out;
}
void add_pieces(B& mdl,B& sk,const skin_data::GameGeometry& g,unsigned material){   // material: index of the new entry in the texture list
 require(u(mdl,0)==0x4d444cbc&&h(mdl,6)==22&&u(mdl,8)==0,"Body model differs");
 auto nodes=rig(mdl,false);const size_t root=16+u(mdl,12);
 const uint32_t geometry=u(mdl,root+52+4);require(geometry!=0xffffffff,"Claire geometry node differs");
 const size_t gp=16+geometry,vp=16+u(mdl,gp),pp=16+u(mdl,gp+4);
 require(mdl[vp]==0x33&&h(mdl,vp+4)==0,"Claire vertex format differs");
 const unsigned count=h(mdl,vp+6),added=unsigned(g.vertices.size());
 require(u(sk,0)==0x534b494e&&u(sk,4)==0&&u(sk,8)==3&&u(sk,16)==count&&sk.size()>=20+size_t(count)*4,"Claire skin table differs");
 require(added&&count+added<60000,"Piece vertex count invalid");
 const V& hip=nodes[1].world;   // the geometry is stored relative to node 1; the pieces are placed in the rest pose
 B vertices=slice(mdl,vp,64+size_t(count)*32);
 const float center[3]={float(real(mdl,gp+8)),float(real(mdl,gp+12)),float(real(mdl,gp+16))};float radius=std::fabs(float(real(mdl,gp+20)));
 for(auto v:g.vertices){
  // Pieces on an arm were placed on the lowered arms of the still pose (lower_arm in cv_appearance_mesh.cpp): back to the open ones.
  if(const int side=v.bone>=7&&v.bone<=9?1:v.bone>=11&&v.bone<=13?-1:0;side&&v.arms_down){
   const V& shoulder=nodes[side>0?7:11].world;const double angle=side*1.36135682,cs=std::cos(angle),sn=std::sin(angle);
   const double x=v.p[0]-shoulder[0],y=v.p[1]-shoulder[1],nx=v.n[0],ny=v.n[1];
   v.p[0]=float(shoulder[0]+cs*x-sn*y);v.p[1]=float(shoulder[1]+sn*x+cs*y);v.n[0]=float(cs*nx-sn*ny);v.n[1]=float(sn*nx+cs*ny);
  }
  B b(32);float stored[3];
  for(int a=0;a<3;a++){stored[a]=float(v.p[a]-hip[a]);putf(b,size_t(a)*4,stored[a]);putf(b,16+size_t(a)*4,v.n[a]);}
  putf(b,12,1.0);putf(b,28,1.0);append(vertices,b);
  double d=0;for(int a=0;a<3;a++)d+=double(stored[a]-center[a])*(stored[a]-center[a]);radius=std::max(radius,float(std::sqrt(d)));
 }
 puth(vertices,2,unsigned((vertices.size())/4-1));puth(vertices,6,count+added);append(vertices,B{255,0,0,0});
 // Polygons: the original stream, then one material and the pieces (each triangle its own strip).
 size_t end=pp;bool ended=false;
 for(unsigned guard=0;guard<4096;guard++){bounds(mdl,end,4);const unsigned op=mdl[end];if(op==255){ended=true;break;}end+=op==8?4:4+size_t(h(mdl,end+2))*2;}
 require(ended,"Claire polygons unterminated");
 B polygons=filter_polygons(mdl,pp,end,g);append(polygons,B{8,0x34,0x40,uint8_t(material)});   // the pieces' texture
 // Triangles are chained into strips (one draw per strip): the game replays every strip for the muzzle-flash and
 // shadow passes, so one strip per triangle made big pieces cost thousands of draws and dropped the frame rate when shooting.
 std::vector<std::array<unsigned,3>> strips;
 {
  const size_t total=g.triangles.size();std::vector<char> used(total,0);
  std::map<std::pair<unsigned,unsigned>,std::vector<size_t>> edges;   // directed edge a->b of triangle t (as written)
  for(size_t t=0;t<total;t++){const auto& tri=g.triangles[t];for(int c=0;c<3;c++)edges[{tri[size_t(c)],tri[size_t((c+1)%3)]}].push_back(t);}
  auto take=[&](unsigned a,unsigned b,unsigned& third)->bool{   // an unused triangle holding the directed edge a->b
   auto it=edges.find({a,b});if(it==edges.end())return false;
   for(size_t t:it->second){if(used[t])continue;const auto& tri=g.triangles[t];for(int c=0;c<3;c++)if(tri[size_t(c)]==a&&tri[size_t((c+1)%3)]==b){third=tri[size_t((c+2)%3)];used[t]=1;return true;}}
   return false;
  };
  std::vector<std::vector<unsigned>> list;
  std::vector<size_t> claimed;   // triangles taken by the strip being tried (released again when another start is better)
  auto grow=[&](size_t t,int rotation,std::vector<unsigned>& strip){
   const auto& tri=g.triangles[t];strip={tri[size_t(rotation)],tri[size_t((rotation+1)%3)],tri[size_t((rotation+2)%3)]};
   used[t]=1;claimed.push_back(t);
   for(;;){
    const size_t k=strip.size()-2;const unsigned u=strip[strip.size()-2],w=strip[strip.size()-1];unsigned next=0;
    const size_t before=claimed.size();
    bool ok=false;{auto it=edges.find(k%2==0?std::make_pair(u,w):std::make_pair(w,u));
     if(it!=edges.end())for(size_t c:it->second){if(used[c])continue;const auto& q=g.triangles[c];
      for(int e=0;e<3;e++)if(q[size_t(e)]==(k%2==0?u:w)&&q[size_t((e+1)%3)]==(k%2==0?w:u)){next=q[size_t((e+2)%3)];used[c]=1;claimed.push_back(c);ok=true;break;}
      if(ok)break;}}
    (void)before;if(!ok||strip.size()>=240)break;strip.push_back(next);
   }
  };
  for(size_t t=0;t<total;t++){
   if(used[t])continue;
   std::vector<unsigned> best;size_t best_triangles=0;
   for(int rotation=0;rotation<3;rotation++){   // try the three ways to start from this triangle, keep the longest
    claimed.clear();std::vector<unsigned> strip;grow(t,rotation,strip);
    const size_t made=strip.size()-2;
    for(size_t c:claimed)used[c]=0;
    if(made>best_triangles){best_triangles=made;best=strip;}
   }
   claimed.clear();std::vector<unsigned> final_strip;
   // Claim the winning start again (same rotation found by matching its first vertex).
   {const auto& tri=g.triangles[t];int rotation=0;for(int r=0;r<3;r++)if(tri[size_t(r)]==best[0]){rotation=r;break;}grow(t,rotation,final_strip);}
   list.push_back(std::move(final_strip));
  }
  std::vector<unsigned> flat;(void)flat;
  B body;unsigned n=0;
  auto flush=[&](){
   if(!n)return;if((body.size()+2)%4)body.insert(body.end(),{0,0});
   const unsigned words=unsigned((body.size()+2)/2);require(words<65536&&n<0x4000,"Piece strip chunk too large");
   B chunk{66,2,uint8_t(words>>8),uint8_t(words),uint8_t(n>>8),uint8_t(n)};append(chunk,body);append(polygons,chunk);body.clear();n=0;
  };
  for(const auto& strip:list){
   if(n>=3000||body.size()>100000)flush();
   body.push_back(uint8_t(strip.size()>>8));body.push_back(uint8_t(strip.size()));
   for(unsigned vertex:strip){const unsigned index=count+vertex;
    body.push_back(uint8_t(index>>8));body.push_back(uint8_t(index));
    const auto& w=g.vertices[vertex];
    const int iu=int(std::lround(std::clamp(w.u,0.f,.999f)*1024)),iv=int(std::lround(std::clamp(w.v,0.f,.999f)*1024));
    body.push_back(uint8_t(iu>>8));body.push_back(uint8_t(iu));body.push_back(uint8_t(iv>>8));body.push_back(uint8_t(iv));}
   ++n;
  }
  flush();
  std::fprintf(stderr,"[appearance] pieces: %zu triangles in %zu strips\n",total,list.size());
 }
 append(polygons,B{255,0,0,0});
 auto names=texlist(mdl);names.push_back({B{'s','k','i','n'},0});
 const uint32_t vertices_at=block_place(mdl,vertices,16),polygons_at=block_place(mdl,polygons,4);
 const uint32_t table_at=block_place(mdl,B(8+12*names.size()),4);
 put(mdl,16+table_at,table_at+8);put(mdl,16+table_at+4,unsigned(names.size()));
 for(size_t j=0;j<names.size();j++){B n=names[j].name;n.push_back(0);const uint32_t at=block_place(mdl,n,1);putle(mdl,16+table_at+8+12*j,at);putle(mdl,16+table_at+12+12*j,names[j].attr);}
 mdl.resize((mdl.size()+3)&~size_t(3));
 put(mdl,8,table_at);put(mdl,gp,vertices_at);put(mdl,gp+4,polygons_at);putf(mdl,gp+20,-double(radius));
 // Bone weights: every piece vertex rigid on its bone (the game's default pair).
 B weights;for(const auto& v:g.vertices)append(weights,B{uint8_t(v.bone),9,uint8_t(v.bone),9});
 const size_t insert_at=20+size_t(count)*4;sk.insert(sk.begin()+insert_at,weights.begin(),weights.end());put(sk,16,count+added);
}
// Four characters taken from the skin itself, as long as the game's own stems (pl00). First letter t-z: no clash with the game's.
std::string skin_stem(unsigned choice){
 uint32_t tag=skin_data::slot_tag(choice-skin_first);require(tag!=0,"No skin pieces selected");
 std::string s(1,char('t'+tag%7));tag/=7;for(int i=0;i<3;i++){s+="0123456789abcdefghijklmnopqrstuvwxyz"[tag%36];tag/=36;}return s;
}
B skin_archive(const std::filesystem::path& system,unsigned choice,const skin_data::GameGeometry& g){
 require(is_skin_slot(choice)&&g.atlas_size==skin_data::kAtlasSize&&g.atlas_rgba.size()==size_t(g.atlas_size)*g.atlas_size*4,"Skin pieces invalid");
 auto claire=load(system/(is_chris_skin_slot(choice)?"pl01.arc":"pl00.arc"));auto bp=player(claire);auto blocks=parts(bp[0]);   // the body the skin's pieces ride on: Claire's, or Chris's for his slots
 require(blocks.size()>=4&&u(blocks[0],0)==0x534b494e&&u(blocks[1],0)==0x4d444cbc&&h(blocks[1],6)==22&&u(blocks[2],0)>>8==0x4d444c&&u(blocks[3],0)>>8==0x4d444c,"Claire model layout differs");
 // Claire's texture list has 5 entries and her DDS table a spare sixth (entry 5) that the atlas takes over.
 // Chris uses all six of his, so the atlas becomes a seventh entry (index 6) added to the tables below.
 const bool chris=is_chris_skin_slot(choice);const unsigned atlas=chris?6u:5u;
 add_pieces(blocks[1],blocks[0],g,atlas);blocks[2]=texlist_with_skin(blocks[2]);blocks[3]=texlist_with_skin(blocks[3]);
 B data;for(unsigned i=0;i<4;i++){word(data,unsigned(blocks[i].size()));append(data,blocks[i]);}word(data,0xffffffff);
 require(data.size()<0x30000,"Claire with pieces exceeds player allocation");
 const auto& primary=find(claire,ALD);const std::string dir=primary.name.substr(0,primary.name.find_last_of('\\')+1);
 std::vector<Resource> records;B ald;for(const auto* b:{&data,&bp[1],&bp[2]}){word(ald,unsigned(b->size()));append(ald,*b);}records.push_back({dir+appearance_resource_name(choice),ALD,std::move(ald)});
 auto dds=find(claire,DDS);const std::string donor=dds.name;
 // The game keeps every resource by name and hands back the one already in memory when a name repeats. The slots are
 // shared by all the skins, so what is the skin's own (material table, atlas) is named after the skin, never after the
 // slot: with slot names a skin came up wearing the atlas of the one that had used the slot before. The body textures
 // are the same bytes in every skin (the renderer swaps them by content) and share one name, so they are loaded once.
 // A texture shown only in gameplay is a marked copy with a name of its own, also shared by the skins that need it.
 const std::string prefix=dir+skin_stem(choice),body=dir+(chris?"sk01":"sk00"),own_body=dir+(chris?"sg01":"sg00");
 const auto own_texture=[&](unsigned i){return std::find(g.own_textures.begin(),g.own_textures.end(),i)!=g.own_textures.end();};
 require(prefix.size()==donor.size()&&body.size()==donor.size(),"Skin texture prefix length differs");
 B script{'S','C','R','A',0,8,0,uint8_t(atlas+2)};
 for(unsigned i=0;i<=atlas;i++){
  char tail[16];std::snprintf(tail,sizeof tail,"\\tex%04u_BM",i);const std::string name=(i==atlas?prefix:own_texture(i)?own_body:body)+tail;
  char from[16];std::snprintf(from,sizeof from,"\\tex%04u_BM",std::min(i,5u));   // Chris's seventh texture is modelled on his sixth
  Resource tex=find(claire,TEX,donor+from);tex.name=name;
  if(i==atlas)tex.bytes=encode_dxt1(g.atlas_rgba,g.atlas_size);
  else if(own_texture(i))require(mark_own_texture(tex.bytes),"Body texture could not be marked");
  records.push_back(std::move(tex));
  word(script,TEX);word(script,~uint32_t(crc32(0,(const Bytef*)name.data(),uInt(name.size()))));
 }
 word(script,DDS);word(script,~uint32_t(crc32(0,(const Bytef*)prefix.data(),uInt(prefix.size()))));
 if(chris){   // a seventh DDS entry: a copy of the sixth, renamed, carrying the atlas
  const unsigned entries=le(dds.bytes,8);size_t p=12,last=0;for(unsigned j=0;j<entries;j++){if(j==entries-1)last=p;p+=20+le(dds.bytes,p+8);}
  require(entries==6&&p<=dds.bytes.size(),"Chris material table differs");
  B copy=slice(dds.bytes,last,p-last);const std::string from="\\tex0005_BM",to="\\tex0006_BM";
  auto at=std::search(copy.begin(),copy.end(),from.begin(),from.end());require(at!=copy.end(),"Chris material table differs");std::copy(to.begin(),to.end(),at);
  dds.bytes.insert(dds.bytes.begin()+p,copy.begin(),copy.end());putle(dds.bytes,8,entries+1);
 }
 char own[16];std::snprintf(own,sizeof own,"\\tex%04u_BM",atlas);const std::string atlas_name=donor+own;size_t replaced=0,owned=0;
 for(size_t p=0;p+donor.size()<=dds.bytes.size();){if(std::equal(donor.begin(),donor.end(),dds.bytes.begin()+p)){
   const bool mine=p+atlas_name.size()<=dds.bytes.size()&&std::equal(atlas_name.begin(),atlas_name.end(),dds.bytes.begin()+p);
   const size_t digits=p+donor.size()+4;const unsigned number=digits+4<=dds.bytes.size()?unsigned(std::atoi(std::string(dds.bytes.begin()+digits,dds.bytes.begin()+digits+4).c_str())):0u;   // \texNNNN
   const std::string& to=mine?prefix:own_texture(number)?own_body:body;
   std::copy(to.begin(),to.end(),dds.bytes.begin()+p);p+=donor.size();++replaced;owned+=mine;}else ++p;}
 require(replaced==atlas+1&&owned==1,"Body material table differs");
 // Entry 5 (an unused flame texture in Claire's file) now carries the pieces. Texture ids are game-wide slots:
 // give it its own free one inside Claire's block (sharing entry 4's id made the boots and legs lose their texture).
 {const unsigned entries=le(dds.bytes,8);size_t p=12;for(unsigned j=0;j<entries;j++){const unsigned n=le(dds.bytes,p+8);if(j==atlas)putle(dds.bytes,p+4,chris?0x1a2u:0x6cu);p+=20+n;}}   // a free texture id inside the character's own block
 dds.name=prefix;records.push_back(std::move(dds));records.push_back({prefix+"_tex",SCRA,std::move(script)});
 return archive(records);
}
bool valid(const std::filesystem::path& p){std::vector<Resource> records;std::string error;return load_archive_resources(p,records,error)&&std::any_of(records.begin(),records.end(),[](const auto& r){return r.type==ALD;});}
}
namespace {
// Every version of every skin leaves its own small archive in the cache: only the 40 made last stay.
void keep_newest_skins(const std::filesystem::path& folder){
 std::error_code ec;std::vector<std::pair<std::filesystem::file_time_type,std::filesystem::path>> made;
 for(std::filesystem::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec)){
  const auto u8=it->path().filename().u8string();const std::string name(u8.begin(),u8.end());if(name.size()!=19||name.rfind("cvskin_",0)!=0||!name.ends_with(".arc"))continue;
  std::error_code e;const auto time=it->last_write_time(e);if(!e)made.push_back({time,it->path()});
 }
 if(made.size()<=40)return;std::sort(made.begin(),made.end());
 for(size_t i=0;i+40<made.size();i++){std::error_code e;auto stamp=made[i].second;stamp+=L".key";std::filesystem::remove(made[i].second,e);std::filesystem::remove(stamp,e);}
}
}
bool mark_own_texture(std::vector<uint8_t>& b){
 if(b.size()<20||u(b,0)!=0x00584554)return false;
 const uint32_t format=(u(b,12)>>8)&255;const size_t start=u(b,16),colors=start+(format==0x14||format==0x1e?4:12);   // DXT1 blocks hold the colours first; DXT3/5 the transparency
 if((format!=0x14&&format!=0x1e&&format!=0x16&&format!=0x18)||colors>=b.size())return false;
 b[colors]^=1;return true;
}
std::string appearance_resource_name(unsigned choice){
 if(choice>=appearance_count)return {};
 const uint32_t tag=is_skin_slot(choice)?skin_data::slot_tag(choice-skin_first):0;if(!tag)return catalog[choice].archive;
 char text[20];std::snprintf(text,sizeof text,"cvskin_%08x",tag);return text;
}
std::vector<uint8_t> skin_atlas_blocks(const skin_data::GameGeometry& g){
 if(!g.atlas_size||g.atlas_rgba.size()!=size_t(g.atlas_size)*g.atlas_size*4)return {};
 const B texture=encode_dxt1(g.atlas_rgba,g.atlas_size);const size_t start=u(texture,16),bytes=size_t(g.atlas_size)*g.atlas_size/2;
 return slice(texture,start,bytes);
}
std::filesystem::path appearance_system_directory(const std::filesystem::path& game_root){
 const auto disc=game_root/"USRDIR/BHCV/nativePS3/biocv_disc";
 for(const auto* lang:{"jpn","usa","eng","fra","ger","ita","spa"}){
  const auto system=disc/lang/"system";std::error_code ec;
  if(std::filesystem::is_regular_file(system/"pl00.arc",ec))return system;
 }
 throw std::runtime_error("Selected game's character system directory not found");
}
std::filesystem::path appearance_cache_root(const std::filesystem::path& system){
 wchar_t exe[32768]{};DWORD n=GetModuleFileNameW(nullptr,exe,32768);require(n&&n<32768,"Cannot locate port folder");
 // Separate installations and languages even when their filenames are equal.
 auto path=std::filesystem::absolute(system).lexically_normal().u8string();uint64_t hash=14695981039346656037ull;for(auto c:path){hash^=uint8_t(c);hash*=1099511628211ull;}std::ostringstream out;out<<std::hex<<hash;
 return std::filesystem::path(exe).parent_path()/"appearance_cache/v1"/out.str();
}
bool prepare_appearance_asset(const std::filesystem::path& system,const std::filesystem::path& root,unsigned choice,std::filesystem::path& result,std::string& error){
 static std::mutex mutex;std::lock_guard<std::mutex> guard(mutex);
 try{require(choice<appearance_count,"Invalid appearance selection");result=system/(std::string(catalog[choice].archive)+".arc");if(choice<original_appearance_count&&choice!=4){error.clear();return true;}
  std::vector<std::filesystem::path> sources;B blob;
  skin_data::GameGeometry pieces;
  if(is_skin_slot(choice)){
   require(skin_data::load_slot(choice-skin_first,pieces),"No skin pieces selected");
   const auto& f=pieces.fingerprint;blob=B(f.begin(),f.end());for(char c:std::string("-names2"))blob.push_back(uint8_t(c));   // archives made with the old slot names are made again
   sources={system/(is_chris_skin_slot(choice)?"pl01.arc":"pl00.arc")};
  }else if(choice==cj_choice){blob=cj_blob();sources={system/"pl01.arc"};}
  else if(choice==4)sources={system/"pl03.arc",system.parent_path()/"rdx_lnk/rm_1002.arc"};
  else sources={system/"pl00.arc",system/"pl01.arc",system.parent_path()/"rdx_lnk"/selections[choice-original_appearance_count].room};
  std::string expected=key(sources,blob);result=root/system.parent_path().filename()/(appearance_resource_name(choice)+".arc");auto stamp=result;stamp+=L".key";
  std::ifstream f(stamp);std::string saved;std::getline(f,saved);f.close();if(saved==expected&&valid(result)){error.clear();return true;}
  B generated=is_skin_slot(choice)?skin_archive(system,choice,pieces):choice==cj_choice?cj(system,choice,blob):choice==4?lens(system):humanoid(system,choice);atomic_write(result,generated);require(valid(result),"Generated appearance archive validation failed");atomic_write(stamp,B(expected.begin(),expected.end()));
  if(is_skin_slot(choice))keep_newest_skins(result.parent_path());
  std::fprintf(stderr,"[appearance] prepared %s from selected game in local cache\n",catalog[choice].archive);error.clear();return true;
 }catch(const std::exception& e){error=e.what();result.clear();return false;}
}
std::vector<uint8_t> encode_archive_resources(const std::vector<Resource>& records){return archive(records);}

}
