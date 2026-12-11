#include "cv_appearance_preview.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace cv_appearance {
namespace {
// Menu-only preview: quarter the raster work; gameplay assets stay original.
constexpr unsigned W=256,H=296;
struct Screen {float x,y,z,u,v,light;};
float edge(const Screen& a,const Screen& b,float x,float y){return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);}
uint32_t sample(const PreviewTexture& t,float u,float v,float light){
 if(!t.width||!t.height||t.argb.size()!=size_t(t.width)*t.height)return 0;
 // Repeat addressing with bilinear filtering, matching normal game texture
 // sampling rather than magnifying nearest-neighbour BC1 texels.
 const float fx=(u-std::floor(u))*t.width-.5f,fy=(v-std::floor(v))*t.height-.5f;
 const int x=int(std::floor(fx)),y=int(std::floor(fy));const float sx=fx-x,sy=fy-y;
 auto pixel=[&](int px,int py){px=(px%int(t.width)+int(t.width))%int(t.width);py=(py%int(t.height)+int(t.height))%int(t.height);return t.argb[size_t(py)*t.width+px];};
 const uint32_t colors[]={pixel(x,y),pixel(x+1,y),pixel(x,y+1),pixel(x+1,y+1)};
 const float weights[]={(1-sx)*(1-sy),sx*(1-sy),(1-sx)*sy,sx*sy};
 float alpha=0,channels[3]={};
 for(unsigned i=0;i<4;i++){const float a=float(colors[i]>>24)/255.f;alpha+=weights[i]*a;for(unsigned k=0;k<3;k++)channels[k]+=float((colors[i]>>(k*8))&255)*weights[i]*a;}
 if(alpha<.01f)return 0;
 uint32_t result=uint32_t(std::clamp(alpha*255.f,0.f,255.f))<<24;
 for(unsigned k=0;k<3;k++)result|=uint32_t(std::clamp(channels[k]/alpha*light,0.f,255.f))<<(k*8);
 return result;
}
}
void render_preview(const PreviewModel& model,float yaw,std::vector<rsx_ui_quad>& quads,float x,float y,float width,float height){
 if(model.triangles.empty()||!std::isfinite(yaw)||width<=0||height<=0)return;
 float lo[3]={INFINITY,INFINITY,INFINITY},hi[3]={-INFINITY,-INFINITY,-INFINITY};
 for(const auto& t:model.triangles)for(const auto& v:t.vertices){const float p[]={v.x,v.y,v.z};for(unsigned a=0;a<3;a++){lo[a]=std::min(lo[a],p[a]);hi[a]=std::max(hi[a],p[a]);}}
 const float radius=std::hypot(hi[0]-lo[0],hi[2]-lo[2])*.5f,body_height=hi[1]-lo[1];
 if(radius<=0||body_height<=0)return;
 const float scale=std::min((W-12)/(2*radius),(H-12)/body_height),cs=std::cos(yaw),sn=std::sin(yaw);
 static thread_local std::vector<float> depth(size_t(W)*H);
 static thread_local std::vector<uint32_t> image(size_t(W)*H);
 std::fill(depth.begin(),depth.end(),INFINITY);std::fill(image.begin(),image.end(),0);
 auto transform=[&](const PreviewVertex& v){
  const float px=v.x-(lo[0]+hi[0])*.5f,pz=v.z-(lo[2]+hi[2])*.5f;
  const float nx=v.nx*cs+v.nz*sn,nz=-v.nx*sn+v.nz*cs;
  const float nlen=std::sqrt(v.nx*v.nx+v.ny*v.ny+v.nz*v.nz);
  const float diffuse=nlen>1e-6f?std::max(0.f,(nx*-.4f+v.ny*.5f+nz*-.76f)/nlen):.5f;
  return Screen{W*.5f+(px*cs+pz*sn)*scale,H*.5f-(v.y-(lo[1]+hi[1])*.5f)*scale,-px*sn+pz*cs,v.u,v.v,.48f+.52f*diffuse};
 };
 for(const auto& t:model.triangles){
  if(t.texture>=model.textures.size())continue;Screen a=transform(t.vertices[0]),b=transform(t.vertices[1]),c=transform(t.vertices[2]);
  float area=edge(a,b,c.x,c.y);if(std::fabs(area)<1e-6f)continue;
  int x0=std::max(0,int(std::floor(std::min({a.x,b.x,c.x})))),x1=std::min(int(W)-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
  int y0=std::max(0,int(std::floor(std::min({a.y,b.y,c.y})))),y1=std::min(int(H)-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
  for(int py=y0;py<=y1;py++)for(int px=x0;px<=x1;px++){
   float wa=edge(b,c,px+.5f,py+.5f)/area,wb=edge(c,a,px+.5f,py+.5f)/area,wc=1-wa-wb;if(wa<0||wb<0||wc<0)continue;
   const size_t at=size_t(py)*W+px;const float z=wa*a.z+wb*b.z+wc*c.z;if(z>=depth[at])continue;
   uint32_t color=sample(model.textures[t.texture],wa*a.u+wb*b.u+wc*c.u,wa*a.v+wb*b.v+wc*c.v,wa*a.light+wb*b.light+wc*c.light);
   if(!color)continue;depth[at]=z;image[at]=color;
  }
 }
 // Horizontal runs keep the existing host UI protocol bounded to W*H quads.
 for(unsigned py=0;py<H;py++)for(unsigned px=0;px<W;){
  uint32_t color=image[size_t(py)*W+px];unsigned end=px+1;while(end<W&&image[size_t(py)*W+end]==color)end++;
  if(color)quads.push_back({x+float(px)*width/W,y+float(py)*height/H,float(end-px)*width/W,height/H,color,0});px=end;
 }
}

bool render_static(const PreviewModel& model,float yaw,std::vector<StaticRun>& runs){
 runs.clear();
 if(model.triangles.empty()||!std::isfinite(yaw))return false;
 constexpr unsigned S=2,HW=static_w*S,HH=static_h*S;
 float lo[3]={INFINITY,INFINITY,INFINITY},hi[3]={-INFINITY,-INFINITY,-INFINITY};
 for(const auto& t:model.triangles)for(const auto& v:t.vertices){const float p[]={v.x,v.y,v.z};for(unsigned a=0;a<3;a++){lo[a]=std::min(lo[a],p[a]);hi[a]=std::max(hi[a],p[a]);}}
 const float radius=std::hypot(hi[0]-lo[0],hi[2]-lo[2])*.5f,body_height=hi[1]-lo[1];
 if(radius<=0||body_height<=0)return false;
 // Leave room under the feet for the shadow.
 const float scale=std::min((HW-24.f*S)/(2*radius),(HH-48.f*S)/body_height),cs=std::cos(yaw),sn=std::sin(yaw);
 const float top=(HH-body_height*scale)*.5f-8.f*S;   // screen y of the head
 std::vector<float> depth(size_t(HW)*HH,INFINITY);std::vector<uint32_t> image(size_t(HW)*HH,0);
 // Floor shadow: a soft dark ellipse under the feet.
 {const float cx=HW*.5f,cy=top+body_height*scale+3.f*S,rx=std::max(radius*scale*1.15f,30.f*S),ry=rx*.2f;
  for(int py=int(cy-ry)-1;py<=int(cy+ry)+1;py++)for(int px=int(cx-rx)-1;px<=int(cx+rx)+1;px++){
   if(px<0||py<0||px>=int(HW)||py>=int(HH))continue;
   const float dx=(px+.5f-cx)/rx,dy=(py+.5f-cy)/ry,d=dx*dx+dy*dy;if(d>=1)continue;
   const float a=.5f*(1-d)*(1-d);image[size_t(py)*HW+px]=uint32_t(std::clamp(a*255.f,0.f,255.f))<<24;}}
 auto transform=[&](const PreviewVertex& v){
  const float px=v.x-(lo[0]+hi[0])*.5f,pz=v.z-(lo[2]+hi[2])*.5f;
  const float nx=v.nx*cs+v.nz*sn,nz=-v.nx*sn+v.nz*cs;
  const float nlen=std::sqrt(v.nx*v.nx+v.ny*v.ny+v.nz*v.nz);
  const float diffuse=nlen>1e-6f?std::max(0.f,(nx*-.4f+v.ny*.5f+nz*-.76f)/nlen):.5f;
  return Screen{HW*.5f+(px*cs+pz*sn)*scale,top+(hi[1]-v.y)*scale,-px*sn+pz*cs,v.u,v.v,.5f+.5f*diffuse};
 };
 for(const auto& t:model.triangles){
  if(t.texture>=model.textures.size())continue;Screen a=transform(t.vertices[0]),b=transform(t.vertices[1]),c=transform(t.vertices[2]);
  float area=edge(a,b,c.x,c.y);if(std::fabs(area)<1e-6f)continue;
  int x0=std::max(0,int(std::floor(std::min({a.x,b.x,c.x})))),x1=std::min(int(HW)-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
  int y0=std::max(0,int(std::floor(std::min({a.y,b.y,c.y})))),y1=std::min(int(HH)-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
  for(int py=y0;py<=y1;py++)for(int px=x0;px<=x1;px++){
   float wa=edge(b,c,px+.5f,py+.5f)/area,wb=edge(c,a,px+.5f,py+.5f)/area,wc=1-wa-wb;if(wa<0||wb<0||wc<0)continue;
   const size_t at=size_t(py)*HW+px;const float z=wa*a.z+wb*b.z+wc*c.z;if(z>=depth[at])continue;
   uint32_t color=sample(model.textures[t.texture],wa*a.u+wb*b.u+wc*c.u,wa*a.v+wb*b.v+wc*c.v,wa*a.light+wb*b.light+wc*c.light);
   if(!color)continue;depth[at]=z;image[at]=color;
  }
 }
 // Anti-aliasing: average each SxS block (weighted by alpha), then keep the colours few so that runs merge.
 for(unsigned bits=5;bits>=3;bits--){
  runs.clear();
  std::vector<uint32_t> row(static_w);
  struct Open{size_t index;};std::vector<size_t> previous,current;   // indexes into runs of the last row
  const unsigned keep=8-bits;
  for(unsigned y=0;y<static_h;y++){
   for(unsigned x=0;x<static_w;x++){
    float asum=0,c[3]={};
    for(unsigned j=0;j<S;j++)for(unsigned i=0;i<S;i++){const uint32_t v=image[size_t(y*S+j)*HW+x*S+i];const float a=float(v>>24);asum+=a;for(unsigned k=0;k<3;k++)c[k]+=float((v>>(k*8))&255)*a;}
    if(asum<S*S*255.f*.04f){row[x]=0;continue;}
    uint32_t out=uint32_t(std::clamp(asum/(S*S)/16.f,0.f,15.f)+.5f)*17u<<24;   // 16 alpha levels
    for(unsigned k=0;k<3;k++){unsigned v=unsigned(std::clamp(c[k]/asum,0.f,255.f)+.5f);v=(v>>keep)<<keep;v|=v>>bits;out|=uint32_t(std::min(255u,v))<<(k*8);}
    row[x]=out;
   }
   current.clear();
   for(unsigned x=0;x<static_w;){
    const uint32_t color=row[x];unsigned end=x+1;while(end<static_w&&row[end]==color)end++;
    if(color){
     bool merged=false;
     for(size_t pi:previous){auto& r=runs[pi];if(r.x==x&&r.w==end-x&&r.argb==color&&r.y+r.h==y){r.h++;current.push_back(pi);merged=true;break;}}
     if(!merged){runs.push_back({uint16_t(x),uint16_t(y),uint16_t(end-x),1,color});current.push_back(runs.size()-1);}
    }
    x=end;
   }
   previous.swap(current);
  }
  if(runs.size()<=90000)return true;
 }
 return !runs.empty();
}
}
