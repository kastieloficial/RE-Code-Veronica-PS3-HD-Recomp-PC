#include "cv_options.h"
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <atomic>
#include <vector>
#include <map>
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <tuple>
#include <filesystem>
#include "cv_combat_hud.h"
#include "cv_ghost.h"
#include "cv_ghost_i18n.h"
#include "cv_combat_hud_model.h"
#include "cv_ui_raster.h"
#include "cv_srt_icons.h"
#include "cv_items.h"
#include "cv_version.h"
#include "cv_srt_i18n.h"
extern "C" int cv_hud_language(void);
#pragma comment(lib,"gdiplus.lib")
extern "C" uint32_t cv_combat_hud_pad(void);
extern "C" uint32_t vm_read32(uint64_t);
extern "C" uint16_t vm_read16(uint64_t);
extern "C" uint8_t vm_read8(uint64_t);
extern "C" int g_pad_block;
extern "C" int cv_pc_settings_read(void);
using namespace Gdiplus;
namespace cv_combat_hud {
std::atomic<int> enabled{0};std::atomic<unsigned> settings_generation{0};
cv_srt_icons::Library icons;
std::map<int,std::unique_ptr<Bitmap>> weapons;
void init(){static ULONG_PTR token=0;if(!token){GdiplusStartupInput input;GdiplusStartup(&token,&input,nullptr);}}
Bitmap* icon(int id){
 auto it=weapons.find(id);if(it!=weapons.end())return it->second.get();
 // HUD-only art. Inventory and SRT continue using the original game atlas.
 std::filesystem::path directory;
 wchar_t custom[MAX_PATH]{};
 if(GetEnvironmentVariableW(L"CV_HUD_ICON_ROOT",custom,MAX_PATH)>0)directory=custom;
 else {wchar_t executable[MAX_PATH]{};GetModuleFileNameW(nullptr,executable,MAX_PATH);directory=std::filesystem::path(executable).parent_path()/L"assets"/L"hud-weapons";if(!std::filesystem::exists(directory))directory=std::filesystem::path(executable).parent_path().parent_path()/L"assets"/L"hud-weapons";}
 const auto file=directory/(std::to_wstring(id)+L".png");
 if(std::filesystem::exists(file)){
  Bitmap art(file.c_str());
  if(art.GetLastStatus()==Ok&&art.GetWidth()>0&&art.GetHeight()>0&&art.GetWidth()<=4096&&art.GetHeight()<=4096){
   Rect r(0,0,art.GetWidth(),art.GetHeight());BitmapData data{};
   if(art.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&data)==Ok){
    int left=r.Width,top=r.Height,right=0,bottom=0;
    for(int y=0;y<r.Height;y++){const auto* row=(const uint32_t*)((const uint8_t*)data.Scan0+y*data.Stride);for(int x=0;x<r.Width;x++)if((row[x]>>24)>8){left=std::min(left,x);right=std::max(right,x+1);top=std::min(top,y);bottom=std::max(bottom,y+1);}}
    art.UnlockBits(&data);
    if(right>left&&bottom>top){
     // Resample once when this weapon is first used, not on each health change.
     const float fit=std::min(512.f/(right-left),384.f/(bottom-top));
     auto cropped=std::make_unique<Bitmap>(std::max(1,int(std::ceil((right-left)*fit))),std::max(1,int(std::ceil((bottom-top)*fit))),PixelFormat32bppARGB);
     {Graphics copy(cropped.get());copy.Clear(Color(0,0,0,0));copy.SetInterpolationMode(InterpolationModeHighQualityBicubic);copy.DrawImage(&art,Rect(0,0,cropped->GetWidth(),cropped->GetHeight()),left,top,right-left,bottom-top,UnitPixel);}
     if(cropped->GetLastStatus()==Ok)return weapons.emplace(id,std::move(cropped)).first->second.get();
    }
   }
  }
 }
 const auto* source=icons.get(id);if(!source)return nullptr;
 auto out=std::make_unique<Bitmap>(source->width,source->height,PixelFormat32bppARGB);
 Rect r(0,0,source->width,source->height);BitmapData pixels{};
 if(out->LockBits(&r,ImageLockModeWrite,PixelFormat32bppARGB,&pixels)!=Ok)return nullptr;
 for(int y=0;y<source->height;y++){
  auto* row=(uint32_t*)((uint8_t*)pixels.Scan0+y*pixels.Stride);
  for(int x=0;x<source->width;x++){
   const auto c=source->argb[size_t(y)*source->width+x];const unsigned luminance=(((c>>16)&255)*54+((c>>8)&255)*183+(c&255)*19)/256;
   const unsigned gray=72+luminance*183/255;row[x]=(c&0xff000000)|(gray<<16)|(gray<<8)|gray;
  }
 }
 out->UnlockBits(&pixels);return weapons.emplace(id,std::move(out)).first->second.get();
}
Color life_color(int hp,int maximum,int condition){
 switch(health_condition(maximum>0?hp:0,condition)){
 case SRT_FINE:return Color(255,147,203,158);case SRT_CAUTION:return Color(255,222,190,104);case SRT_WARNING:return Color(255,220,145,78);
 case SRT_POISON:case SRT_GAS:return Color(255,196,26,148);default:return Color(255,224,90,82);
 }
}
int health_word(int hp,int maximum,int condition){
 switch(health_condition(maximum>0?hp:0,condition)){
 case SRT_FINE:return 7;case SRT_CAUTION:case SRT_WARNING:return 8;case SRT_DANGER:return 9;case SRT_POISON:case SRT_GAS:return 10;default:return 12;
 }
}
void health_label(Graphics& g,int hp,int maximum,int condition,int language,Color color){
 const auto lang=cv_srt_i18n::Language(std::clamp(language,0,12));const int word=health_word(hp,maximum,condition);const auto label=lang==cv_srt_i18n::PT&&word==8?std::wstring(L"Cuidado"):cv_srt_i18n::labels(lang)[word];
 FontFamily family(cv_srt_i18n::font_face(lang,true));StringFormat format(StringFormat::GenericTypographic());
 format.SetFormatFlags(StringFormatFlagsNoWrap|(cv_srt_i18n::rtl_text(label)?StringFormatFlagsDirectionRightToLeft:0));
 format.SetAlignment(StringAlignmentCenter);format.SetLineAlignment(StringAlignmentCenter);
 Font measure_font(&family,14,FontStyleRegular,UnitPixel);RectF measured;g.MeasureString(label.c_str(),-1,&measure_font,PointF(0,0),&format,&measured);
 const float fit=std::min(1.f,std::min(82.f/std::max(1.f,measured.Width),20.f/std::max(1.f,measured.Height)));
 Font font(&family,14*fit,FontStyleRegular,UnitPixel);SolidBrush shadow(Color(220,0,0,0)),ink(color);
 const auto saved=g.Save();g.SetClip(RectF(43,69,86,30),CombineModeIntersect);
 g.DrawString(label.c_str(),-1,&font,RectF(46,73,82,26),&format,&shadow);
 g.DrawString(label.c_str(),-1,&font,RectF(45,72,82,26),&format,&ink);g.Restore(saved);
}
std::unique_ptr<Bitmap> render(int hp,int maximum,const Weapon& w,float scale=1,int layer=0,int condition=SRT_FINE,int language=0){
 init();auto image=std::make_unique<Bitmap>(int(std::ceil(240*scale)),int(std::ceil(190*scale)),PixelFormat32bppARGB);
 Graphics g(image.get());g.Clear(Color(0,0,0,0));g.ScaleTransform(scale,scale);
 g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHalf);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
 const float ratio=maximum>0?std::clamp(float(hp)/maximum,0.f,1.f):0;
 Color health=life_color(hp,maximum,condition);
 if(layer!=2){
 auto arc=[&](Color c,float thickness,float radius,float start,float sweep){Pen p(c,thickness);p.SetStartCap(LineCapFlat);p.SetEndCap(LineCapFlat);g.DrawArc(&p,86-radius,91-radius,radius*2,radius*2,start,sweep);};
 if(layer!=3){
 SolidBrush shade(Color(48,0,0,0));g.FillEllipse(&shade,17.f,20.f,144.f,144.f);
 arc(Color(170,0,0,0),5,72,56,298);
 arc(Color(190,168,175,171),1.1f,72,55,299);
 arc(Color(80,172,185,177),.7f,67,67,288);
 arc(Color(190,20,32,27),7,53,90,270);
 arc(Color(130,62,87,71),1,57,90,270);
 }
 if(layer!=1&&ratio>0){const bool poisoned=(condition==SRT_POISON||condition==SRT_GAS);arc(Color(poisoned?54:38,health.GetR(),health.GetG(),health.GetB()),11,53,90,270*ratio);arc(health,5,53,90,270*ratio);arc(poisoned?Color(115,245,145,220):Color(100,223,247,225),1,51,90,270*ratio);}
 if(layer!=3){
 // Short, subtle ring ticks; no melee icon or auxiliary lower bar.
 for(int i=0;i<4;i++){float a=(106+i*63)*3.14159265f/180.f;Pen tick(Color(110,123,138,130),.7f);g.DrawLine(&tick,86+std::cos(a)*65,91+std::sin(a)*65,86+std::cos(a)*70,91+std::sin(a)*70);}
 if(auto* weapon_image=icon(w.id)){
  const float factor=std::min(101.f/weapon_image->GetWidth(),75.f/weapon_image->GetHeight());
  const float iw=weapon_image->GetWidth()*factor,ih=weapon_image->GetHeight()*factor;
  const RectF box(111+(101-iw)*.5f,91+(75-ih)*.5f,iw,ih);
  g.SetInterpolationMode(InterpolationModeHighQualityBicubic);g.DrawImage(weapon_image,box);
 }
 else if(w.id){Pen fallback(Color(190,210,216,211),1);g.DrawLine(&fallback,133,116,186,116);}
 }
 }
 if(layer==0||layer==3)health_label(g,hp,maximum,condition,language,health);
 if((layer==0||layer==2)&&w.id&&w.id!=8&&w.id!=0x37){
  const std::wstring loaded=w.infinite?L"∞":std::to_wstring(std::max(0,w.loaded))+(w.percent?L"%":L"");
  const std::wstring reserve=w.infinite?std::wstring():L" / "+((w.id==1||w.id==11||w.id==0x21)?std::wstring(L"—"):std::to_wstring(w.reserve)+(w.percent?L"%":L""));
  // Bahnschrift is not installed in many Wine prefixes; GDI+ then draws
  // no glyphs. Use a conventional font with an explicit system fallback.
  FontFamily family(L"Arial");const auto* face=family.GetLastStatus()==Ok?&family:FontFamily::GenericSansSerif();
  StringFormat format(StringFormat::GenericTypographic());format.SetAlignment(StringAlignmentNear);format.SetLineAlignment(StringAlignmentNear);
  format.SetFormatFlags(format.GetFormatFlags()|StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);
  auto width=[&](const std::wstring& text,float size){if(text.empty())return 0.f;Font f(face,size,FontStyleRegular,UnitPixel);RectF r;g.MeasureString(text.c_str(),-1,&f,PointF(0,0),&format,&r);return r.Width;};
  const float total=width(loaded,24)+width(reserve,19);
  const float fit=total>120.f?120.f/total:1.f;
  const float big=24*fit,small_size=19*fit,wl=width(loaded,big),wr=width(reserve,small_size);
  // Share one baseline: place each part so that its ascent line lands there.
  const float em=float(face->GetEmHeight(FontStyleRegular));
  const float ascent_large=big*face->GetCellAscent(FontStyleRegular)/em,ascent_small=small_size*face->GetCellAscent(FontStyleRegular)/em;
  const float baseline=187.f-big*face->GetCellDescent(FontStyleRegular)/em;
  const float x0=164.f-(wl+wr)*.5f;
  // Both parts are filled as outlines of the same face (no hinting): DrawString's
  // grid fitting snapped the small reserve and its slash to whole pixels, which
  // read as blocky next to the loaded count.
  GraphicsPath front,rear_path;
  front.AddString(loaded.c_str(),-1,face,FontStyleRegular,big,PointF(x0,baseline-ascent_large),&format);
  if(!reserve.empty())rear_path.AddString(reserve.c_str(),-1,face,FontStyleRegular,small_size,PointF(x0+wl,baseline-ascent_small),&format);
  SolidBrush shadow(Color(230,0,0,0)),ink(w.loaded==0&&!w.infinite?Color(255,224,110,96):Color(255,195,229,196)),rear(Color(255,172,188,178));
  const auto saved=g.Save();g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.TranslateTransform(1,1);g.FillPath(&shadow,&front);g.FillPath(&shadow,&rear_path);g.TranslateTransform(-1,-1);
  g.FillPath(&ink,&front);g.FillPath(&rear,&rear_path);
  g.Restore(saved);
 }
 return image;
}
// Pre-rasterized ammo glyph cache: zero GDI+ allocations or bitmap scans on shots.
struct AmmoGlyphCache {
 float scale=0;
 float ascent_big=0,ascent_small=0,baseline=0;
 struct Glyph { std::vector<rsx_ui_quad> quads; float advance=0; };
 std::map<wchar_t,Glyph> big_ok,big_empty,small_g;

 void build_set(std::map<wchar_t,Glyph>& dst,const wchar_t* chars,float size_px,Color ink_col,const FontFamily* face){
  dst.clear();
  StringFormat fmt(StringFormat::GenericTypographic());
  fmt.SetAlignment(StringAlignmentNear);fmt.SetLineAlignment(StringAlignmentNear);
  fmt.SetFormatFlags(fmt.GetFormatFlags()|StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);
  Font meas_font(face,size_px,FontStyleRegular,UnitPixel);
  const int bh=std::max(8,int(std::ceil((size_px+10.f)*scale)));
  Bitmap meas_bmp(16,16,PixelFormat32bppARGB);Graphics mg(&meas_bmp);
  for(const wchar_t* p=chars;*p;++p){
   wchar_t one[2]={*p,0};
   RectF r;mg.MeasureString(one,1,&meas_font,PointF(0,0),&fmt,&r);
   Glyph gl;gl.advance=r.Width;
   if(*p!=L' '){
    const int bw=std::max(8,int(std::ceil((r.Width+8.f)*scale)));
    Bitmap bmp(bw,bh,PixelFormat32bppARGB);Graphics g(&bmp);
    g.Clear(Color(0,0,0,0));g.ScaleTransform(scale,scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHalf);
    GraphicsPath path;path.AddString(one,1,face,FontStyleRegular,size_px,PointF(2.f,2.f),&fmt);
    SolidBrush shadow(Color(230,0,0,0)),ink(ink_col);
    g.TranslateTransform(1,1);g.FillPath(&shadow,&path);g.TranslateTransform(-1,-1);
    g.FillPath(&ink,&path);
    cv_ui_raster::raster(bmp,gl.quads,2000);
    // Shift origin back by (-2*scale, -2*scale) so quad coords are relative to glyph (0,0)
    for(auto& q:gl.quads){q.x-=2.f*scale;q.y-=2.f*scale;}
   }
   dst.emplace(*p,std::move(gl));
  }
 }

 void ensure(float s){
  if(std::fabs(s-scale)<1e-4f&&!big_ok.empty())return;
  init();scale=s;
  FontFamily family(L"Arial");const auto* face=family.GetLastStatus()==Ok?&family:FontFamily::GenericSansSerif();
  const float em=float(face->GetEmHeight(FontStyleRegular));
  ascent_big=24.f*face->GetCellAscent(FontStyleRegular)/em;
  ascent_small=19.f*face->GetCellAscent(FontStyleRegular)/em;
  baseline=187.f-24.f*face->GetCellDescent(FontStyleRegular)/em;
  build_set(big_ok,L"0123456789%\x221E",24.f,Color(255,195,229,196),face);
  build_set(big_empty,L"0%",24.f,Color(255,224,110,96),face);
  build_set(small_g,L"0123456789%/\x2014 ",19.f,Color(255,172,188,178),face);
 }

 void emit(const Weapon& w,std::vector<rsx_ui_quad>& out){
  out.clear();
  if(!w.id||w.id==8||w.id==0x37)return;
  const std::wstring loaded=w.infinite?L"\x221E":std::to_wstring(std::max(0,w.loaded))+(w.percent?L"%":L"");
  const std::wstring reserve=w.infinite?std::wstring():L" / "+((w.id==1||w.id==11||w.id==0x21)?std::wstring(L"\x2014"):std::to_wstring(w.reserve)+(w.percent?L"%":L""));
  const auto& front_map=(w.loaded==0&&!w.infinite)?big_empty:big_ok;
  auto str_w=[&](const std::wstring& s,const std::map<wchar_t,Glyph>& m){float tw=0;for(wchar_t c:s){auto it=m.find(c);if(it!=m.end())tw+=it->second.advance;}return tw;};
  const float wl0=str_w(loaded,front_map),wr0=str_w(reserve,small_g);
  const float total=wl0+wr0,fit=total>120.f?120.f/total:1.f;
  const float x0=164.f-(total*fit)*.5f;
  const float y_big=baseline-ascent_big*fit,y_small=baseline-ascent_small*fit;
  auto push_str=[&](const std::wstring& s,const std::map<wchar_t,Glyph>& m,float x,float y){
   for(wchar_t c:s){
    auto it=m.find(c);if(it==m.end())continue;
    for(auto q:it->second.quads){
     q.x=x*scale+q.x*fit;q.y=y*scale+q.y*fit;q.w*=fit;q.h*=fit;
     out.push_back(q);
    }
    x+=it->second.advance*fit;
   }
  };
  push_str(loaded,front_map,x0,y_big);
  if(!reserve.empty())push_str(reserve,small_g,x0+wl0*fit,y_small);
 }
};

struct DamagePixel {rsx_ui_quad quad;float ratio;};
std::vector<DamagePixel> damage_ring(float scale){
 init();Bitmap image(int(std::ceil(240*scale)),int(std::ceil(190*scale)),PixelFormat32bppARGB);
 {Graphics g(&image);g.Clear(Color(0,0,0,0));g.ScaleTransform(scale,scale);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHalf);Pen p(Color(255,235,87,78),5);p.SetStartCap(LineCapFlat);p.SetEndCap(LineCapFlat);g.DrawArc(&p,33.f,38.f,106.f,106.f,90.f,270.f);}
 Rect r(0,0,image.GetWidth(),image.GetHeight());BitmapData data{};std::vector<DamagePixel> result;
 if(image.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&data)!=Ok)return result;
 for(int y=0;y<r.Height;y++){const auto* row=(const uint32_t*)((const uint8_t*)data.Scan0+y*data.Stride);for(int x=0;x<r.Width;x++)if(row[x]>>24){float a=std::atan2((y+.5f)/scale-91,(x+.5f)/scale-86)*180/3.14159265f-90;if(a<0)a+=360;result.push_back({{float(x),float(y),1,1,row[x],0},a/270});}}
 image.UnlockBits(&data);return result;
}
void raster(Bitmap& image,std::vector<rsx_ui_quad>& output,size_t budget=10000){cv_ui_raster::raster(image,output,budget);}
cv_srt_state sample(){
 cv_srt_state s{};const auto inventory=cv_items::read();if(!inventory.valid||!inventory.playing)return s;
 s.valid=1;s.character=inventory.character;s.equipped=inventory.equipped;
 s.hp=int32_t(vm_read32(CV_SRT_HEALTH));
 if(s.hp<=0||s.hp>10000)return {};
#ifdef CV_REGION_US
 const uint32_t sys=vm_read32(0x00A79BD0u);
#elif defined(CV_REGION_JP)
 const uint32_t sys=vm_read32(0x00A79C34u);
#else
 const uint32_t sys=vm_read32(0x00A89BD0u);
#endif
 if(sys&&(vm_read16(sys+0x2A6D6u)!=0||vm_read32(sys+0x2A6D8u)!=0))return {};
 const bool easy=vm_read8(CV_SRT_DIFFICULTY)==2;
#ifdef CV_REGION_JP
 s.maximum=easy?400:200;
#else
 s.maximum=easy?320:160;
#endif
 s.room=vm_read16(CV_SRT_ROOM);
 const unsigned status=vm_read8(CV_SRT_STATUS);s.condition=(status&0x20)?SRT_GAS:(status&8)?SRT_POISON:SRT_FINE;
 for(int i=0;i<CV_SRT_INVENTORY_SIZE;i++){const uint32_t v=inventory.entry[i];s.inventory[i]={int((v>>16)&255),int(v&65535),0,1,(v&0x08000000u)!=0};}
 if(vm_read8(CV_SRT_CHARACTER)!=s.character)return {};
 return s;
}
}
extern "C" void cv_combat_hud_set(int value){const int next=value!=0;if(cv_combat_hud::enabled.exchange(next)!=next){cv_combat_hud::settings_generation++;fprintf(stderr,"[COMBAT-HUD] %s; hide after 5s idle + 0.6s fade; no guest writes\n",next?"on":"off");}}
extern "C" int cv_combat_hud_get(){return cv_combat_hud::enabled.load();}
static const rsx_ui_quad* cv_combat_hud_base_quads(uint32_t width,uint32_t height,uint32_t* count){
 uint32_t n=0;const auto* normal=cv_srt_quads(width,height,&n);*count=n;
 using namespace cv_combat_hud;
 static Visibility visibility;static HealthTrail trail;static cv_srt_state state{};static uint64_t sampled=0;static unsigned config=~0u;
 static std::vector<rsx_ui_quad> cached,life,numbers,combined;static Weapon previous;static int hp=-1,maximum=-1;static float previous_scale=0;
 static AmmoGlyphCache ammo_glyphs;
 static std::vector<DamagePixel> damage;static int condition=-1,previous_language=-1,observed_condition=-1;
 static float previous_draw_scale=0;
 if(!enabled){visibility.reset();trail.reset();return normal;}
 if(settings_generation.load()!=config){visibility.reset();trail.reset();}
 const uint64_t now=GetTickCount64();
 if(now-sampled>=33||!sampled){state=sample();sampled=now;}
 const auto gun=weapon(state);const auto bits=cv_combat_hud_pad();
 if(state.valid&&observed_condition!=state.condition){visibility.reset();observed_condition=state.condition;}
 const float opacity=visibility.update(true,state.valid&&!g_pad_block,(bits&0x0a00)!=0,state.character,state.room,gun,state.hp,now);
 const float damage_end=trail.update(state.valid&&!g_pad_block,state.character,state.room,state.hp,state.maximum,now);
 if(opacity<=0||width<320||height<240)return normal;
 // Always render the HUD at native window/backbuffer resolution (no blurry upscaling when game is at 720p/1080p on 1440p/4K).
 const auto placement=layout(width,height);const float scale=placement.scale,draw_scale=scale;
 const bool size_changed=scale!=previous_scale||draw_scale!=previous_draw_scale;
 // Render at the actual target resolution; increase detail budget with area.
 const size_t budget=size_t(std::clamp(10000.f*draw_scale*draw_scale,10000.f,48000.f));
 const unsigned gen=settings_generation.load();const int language=std::clamp(cv_hud_language(),0,12);
 const bool base_changed=gen!=config||gun.id!=previous.id||size_changed;
 if(base_changed){
  if(const wchar_t* root=_wgetenv(L"PS3_VFS_ROOT")){icons.load(root);}
  else if(const char* root=getenv("PS3_VFS_ROOT")){int len=MultiByteToWideChar(CP_UTF8,0,root,-1,nullptr,0);std::wstring w(len,0);MultiByteToWideChar(CP_UTF8,0,root,-1,w.data(),len);if(len)w.pop_back();icons.load(w);}
  if(damage.empty()||size_changed)damage=damage_ring(draw_scale);
  const auto started=std::chrono::steady_clock::now();auto image=render(state.hp,state.maximum,gun,draw_scale,1,state.condition);raster(*image,cached,budget);
  if(getenv("CV_HUD_PROFILE"))fprintf(stderr,"[HUD-BUILD] layer=life-weapon %.3fms quads=%zu hp=%d/%d weapon=%d\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count(),cached.size(),state.hp,state.maximum,gun.id);
 }
 if(gen!=config||hp!=state.hp||maximum!=state.maximum||size_changed||condition!=state.condition||language!=previous_language){auto image=render(state.hp,state.maximum,gun,draw_scale,3,state.condition,language);raster(*image,life,budget);}
 if(gen!=config||gun!=previous||size_changed){
  ammo_glyphs.ensure(draw_scale);
  ammo_glyphs.emit(gun,numbers);
 }
 previous=gun;hp=state.hp;maximum=state.maximum;condition=state.condition;previous_language=language;previous_scale=scale;previous_draw_scale=draw_scale;config=gen;
 combined.clear();if(normal&&n)combined.insert(combined.end(),normal,normal+n);
 const float x=placement.x,y=placement.y;
 for(const auto* layer:{&cached,&life,&numbers})for(auto q:*layer){const float factor=scale/draw_scale;q.x=x+q.x*factor;q.y=y+q.y*factor;q.w*=factor;q.h*=factor;q.argb=(q.argb&0xffffffu)|(uint32_t(std::lround((q.argb>>24)*opacity))<<24);combined.push_back(q);}
 const float health_ratio=state.maximum>0?std::clamp(float(state.hp)/state.maximum,0.f,1.f):0;
 // Bright moving core along the remaining life. Cached pixel coverage
 // keeps the sweep animated without rebuilding the ring each frame.
 for(const auto& pixel:damage)if(pixel.ratio<=health_ratio){const float shine=life_sweep(pixel.ratio,health_ratio,now);if(shine<.01f)continue;auto q=pixel.quad;const float factor=scale/draw_scale;q.x=x+q.x*factor;q.y=y+q.y*factor;q.w*=factor;q.h*=factor;q.argb=(uint32_t(std::lround((q.argb>>24)*opacity*shine*245/255.f))<<24)|0xfffff2;combined.push_back(q);}
 if(damage_end>health_ratio+.001f)for(const auto& pixel:damage)if(pixel.ratio>health_ratio&&pixel.ratio<=damage_end){auto q=pixel.quad;const float factor=scale/draw_scale;q.x=x+q.x*factor;q.y=y+q.y*factor;q.w*=factor;q.h*=factor;q.argb=(q.argb&0xffffffu)|(uint32_t(std::lround((q.argb>>24)*opacity))<<24);combined.push_back(q);}
 // Respect the backend's shared UI capacity, retaining original SRT first.
 if(combined.size()>131072)combined.resize(131072);
 *count=uint32_t(combined.size());return combined.data();
}

// Four-slot cross, original vector/GDI+ design using our HUD-only weapon art.
#include "cv_quick_select.h"
#include "quick_edit_text.h"
#include "../../libs/input/pad_phys.h"
namespace cv_combat_hud {
#include "quick_edit_render.cpp.inc"
std::unique_ptr<Bitmap> render_quick(const cv_quick::View& menu,float scale,int language=-1){
 language=std::clamp(language<0?cv_hud_language():language,0,12);
 init();auto image=std::make_unique<Bitmap>(int(std::ceil(362*scale)),int(std::ceil(254*scale)),PixelFormat32bppARGB);
 Graphics g(image.get());g.Clear(Color(0,0,0,0));g.ScaleTransform(scale,scale);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetInterpolationMode(InterpolationModeHighQualityBicubic);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
 if(menu.editing){draw_quick_picker(g,menu,language);quick_edit_tip(g,menu,language);return image;}
 const float xs[]={125,248,125,2},ys[]={2,84,166,84};
 FontFamily family(L"Bahnschrift");Font font(&family,16,FontStyleRegular,UnitPixel),hint_font(&family,11,FontStyleRegular,UnitPixel);StringFormat right_align;right_align.SetAlignment(StringAlignmentFar);StringFormat center;center.SetAlignment(StringAlignmentCenter);center.SetLineAlignment(StringAlignmentCenter);
 cv_srt_state state{};for(int i=0;i<cv_items::kEntries;i++)state.inventory[i]={menu.inventory.id(i),menu.inventory.quantity(i),0,1,(menu.inventory.entry[i]&0x08000000)!=0};
 for(int d=0;d<4;d++){
  const int slot=menu.slots[d];const bool active=menu.selected==d,available=slot>=0;const float x=xs[d],y=ys[d];RectF box(x,y,112,66);
  if(active)for(int k=8;k>=1;k--){Pen glow(Color(BYTE(4+(8-k)*2),218,236,225),float(k));g.DrawRectangle(&glow,box);}
  LinearGradientBrush background(PointF(x,y),PointF(x,y+66),active?Color(205,109,119,113):Color(155,29,32,31),Color(active?205:150,8,11,10));g.FillRectangle(&background,box);
  Pen border(available?(active?Color(245,220,236,224):Color(120,116,127,120)):Color(65,102,110,104),active?1.3f:.8f);g.DrawRectangle(&border,box);
  int id=available?menu.inventory.id(slot):menu.wanted[d];
  if(auto* art=icon(id)){
   const bool icon_only=id==8||id==55;
   const float fit=std::min(88.f/art->GetWidth(),(icon_only?40.f:30.f)/art->GetHeight());
   const float iw=art->GetWidth()*fit,ih=art->GetHeight()*fit;
   RectF area(x+(112-iw)/2,y+33.f-ih/2,iw,ih);
   if(available)g.DrawImage(art,area);else{ColorMatrix matrix={{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,.18f,0},{0,0,0,0,1}}};ImageAttributes attrs;attrs.SetColorMatrix(&matrix);g.DrawImage(art,area,0,0,float(art->GetWidth()),float(art->GetHeight()),UnitPixel,&attrs);Pen slash(Color(100,130,137,131),1);g.DrawLine(&slash,x+35,y+52,x+76,y+11);}
  }
  if(available&&id!=8&&id!=55){state.equipped=slot+1;const auto gun=weapon(state);SolidBrush ammo(active?Color(255,192,229,192):Color(225,181,198,183));const auto amount=(gun.infinite?std::wstring(L"∞"):std::to_wstring(gun.loaded)) + L"/" + std::to_wstring(gun.reserve);g.DrawString(amount.c_str(),-1,&font,RectF(x+8,y+48,96,18),&right_align,&ammo);}
  SolidBrush direction(Color(155,183,192,185));const wchar_t* arrows[]={L"↑",L"→",L"↓",L"←"};g.DrawString(arrows[d],-1,&hint_font,PointF(x+5,y+3),&direction);
 }
 // Right-stick hint; keyboard users see their configured four keys.
 Pen ring(Color(200,166,183,170),1.2f);g.DrawEllipse(&ring,166.f,102.f,30.f,30.f);SolidBrush hint(Color(225,206,217,208));
 // Hand-drawn R: continuous strokes, independent of variable-font outlines.
 Pen letter_ink(Color(240,206,217,208),1.6f);letter_ink.SetStartCap(LineCapRound);letter_ink.SetEndCap(LineCapRound);letter_ink.SetLineJoin(LineJoinRound);
 g.DrawLine(&letter_ink,177.5f,111.f,177.5f,123.f);
 GraphicsPath bowl;bowl.AddLine(177.5f,111.f,181.f,111.f);bowl.AddBezier(181.f,111.f,185.6f,111.f,185.6f,117.f,181.f,117.f);bowl.AddLine(181.f,117.f,177.5f,117.f);g.DrawPath(&letter_ink,&bowl);
 g.DrawLine(&letter_ink,180.8f,117.f,184.5f,123.f);
 const float key_x[]={181,220,181,142},key_y[]={85,117,149,117};
 for(int d=0;d<4;d++){
  int k=menu.config.keys[d];wchar_t name[48]{};LONG scan=LONG(MapVirtualKeyW(k,MAPVK_VK_TO_VSC)<<16);if(k>=VK_PRIOR&&k<=VK_DOWN)scan|=1<<24;
  std::wstring label=k&&GetKeyNameTextW(scan,name,48)?name:L"—";
  GraphicsPath glyph;glyph.AddString(label.c_str(),-1,&family,FontStyleRegular,11,PointF(0,0),StringFormat::GenericTypographic());RectF visible;glyph.GetBounds(&visible);
  if(visible.Width>0&&visible.Height>0){const float fit=std::min(1.f,std::min(44.f/visible.Width,16.f/visible.Height));Matrix transform(fit,0,0,fit,key_x[d]-(visible.X+visible.Width/2)*fit,key_y[d]-(visible.Y+visible.Height/2)*fit);glyph.Transform(&transform);g.FillPath(&hint,&glyph);}
 }
 if(menu.selected>=0)quick_edit_tip(g,menu,language);
 return image;
}
}
extern "C" const rsx_ui_quad* cv_combat_hud_quads(uint32_t width,uint32_t height,uint32_t* count){
 uint32_t n=0;const auto* base=cv_combat_hud_base_quads(width,height,&n);*count=n;
 const auto menu=cv_quick::view();const uint64_t now=GetTickCount64();
 if(g_pad_block||width<320||height<240||(!menu.visible&&(!menu.closed||now-menu.closed>=220)))return base;
 float alpha=menu.visible?std::min(1.f,float(now-menu.opened)/90.f):std::max(0.f,1.f-float(now-menu.closed)/220.f);alpha=alpha*alpha*(3-2*alpha);
 using namespace cv_combat_hud;const auto place=layout(width,height);const float scale=place.scale,draw_scale=scale;
 static std::vector<rsx_ui_quad> cached,combined;static std::vector<int> previous;
 std::vector<int> key{menu.selected,int(draw_scale*1000),menu.inventory.equipped,menu.editing,menu.choice,cv_hud_language(),quick_pad_layout(),menu.config.edit_key,menu.config.edit_button,menu.config.confirm_key,menu.config.confirm_button};for(int i=0;i<cv_items::kEntries;i++)key.push_back(menu.inventory.entry[i]);for(int d=0;d<4;d++){key.push_back(menu.slots[d]);key.push_back(menu.wanted[d]);key.push_back(menu.config.keys[d]);}
 if(key!=previous){auto bitmap=render_quick(menu,draw_scale);raster(*bitmap,cached,size_t(std::clamp(16000.f*draw_scale*draw_scale,16000.f,60000.f)));previous=key;}
 combined.clear();if(n&&base)combined.insert(combined.end(),base,base+n);const float factor=scale/draw_scale;
 const float x=std::max(12.f,float(width)-670*scale),y=float(height)-357*scale;
 for(auto q:cached){q.x=x+q.x*factor;q.y=y+q.y*factor;q.w*=factor;q.h*=factor;q.argb=(q.argb&0xffffff)|(uint32_t(std::lround((q.argb>>24)*alpha))<<24);if(combined.size()<131072)combined.push_back(q);}
 *count=uint32_t(combined.size());return combined.data();
}

/* Self-destruct countdown and Battle Game clock in the port's design.
 * The game counts down as always; only its digit drawing call is replaced:
 * that call (at 640x480 position 222,76, style 7) records what the game would
 * show, and the overlay draws it in the same place and size, on every frame
 * at 30 and 60 FPS. Other numbers drawn by the routine are untouched. */
#include "cv_scene_region.h"
#include "ppu_recomp.h"
void CV_SCENE_FN_TIMER_DIGITS_ORIGINAL(ppu_context* ctx);
namespace {
std::atomic<uint32_t> timer_value{0},timer_groups{3};
std::atomic<uint64_t> timer_seen{0};
std::wstring countdown_text(uint32_t frames,uint32_t groups){
 const unsigned minutes=frames/3600,seconds=frames/60%60,hundredths=frames%60*100/60;
 wchar_t text[32];
 if(groups<3)swprintf(text,32,L"%02u”%02u",seconds,hundredths);
 else swprintf(text,32,L"%u’%02u”%02u",minutes,seconds,hundredths);
 return text;
}
extern "C" float cv_srt_top_boss_bottom(void);
void countdown_quads(uint32_t width,uint32_t height,std::vector<rsx_ui_quad>& out){
 static std::vector<rsx_ui_quad> glyph_cache[12];
 static std::vector<rsx_ui_quad> glyphs;
 static std::wstring drawn;
 static uint32_t drawn_w=0,drawn_h=0;
 static float drawn_f=0,drawn_y0=-1.f;
 // Shown while the game keeps asking for it (each logic tick, ~33 ms).
 if(GetTickCount64()-timer_seen.load(std::memory_order_relaxed)>150)return;
 const uint32_t shown=timer_value.load(std::memory_order_relaxed);
 if(shown>99u*3600u)return;
 const std::wstring text=countdown_text(shown,timer_groups.load(std::memory_order_relaxed));
 // The game's own placement: it draws the readout at (222,76) in its 640x480
 // 2D space, which the port scales by the window height and centres
 // horizontally (the cutscene bars span x -160..800 the same way). Digit size
 // about 25 of those 480 units, as the game's readout.
 const float unit=float(height)/480.f;
 const float digit=std::max(12.f,25.f*unit),advance=digit*0.82f;
 // Drawn at the game's render resolution and enlarged to the window, like the
 // combat HUD, so it is as sharp (or soft) as the game's own image.
 const float f=1.f;
 const float digit_r=digit*f,advance_r=advance*f;
 // Pre-rasterize the 12 possible timer glyphs ('0'..'9', '’', '”') ONLY when
 // resolution/height changes — zero GDI+ allocations or bitmap rasterization
 // per tick while the hundredths-of-a-second counter is running!
 if(drawn_h!=height||drawn_f!=f){
  using namespace cv_combat_hud;init();
  static const wchar_t kChars[12]={L'0',L'1',L'2',L'3',L'4',L'5',L'6',L'7',L'8',L'9',L'’',L'”'};
  const float pad=std::ceil(advance_r);
  const int cw=std::max(8,int(std::ceil(pad*2.f+4.f*f))),bh=std::max(8,int(digit_r*1.6f));
  Bitmap image(cw,bh,PixelFormat32bppARGB);
  Graphics g(&image);
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
  FontFamily family(L"Times New Roman");const auto* face=family.GetLastStatus()==Ok?&family:FontFamily::GenericSerif();
  Font font(face,digit_r*1.25f,FontStyleRegular,UnitPixel);
  SolidBrush shadow(Color(170,0,0,0)),ink(Color(255,64,214,64));
  StringFormat format(StringFormat::GenericTypographic());format.SetAlignment(StringAlignmentCenter);
  for(int i=0;i<12;++i){
   const wchar_t one[2]={kChars[i],0};
   g.Clear(Color(0,0,0,0));
   g.DrawString(one,1,&font,RectF(2*f,2*f,pad*2.f,float(bh)),&format,&shadow);
   g.DrawString(one,1,&font,RectF(0,0,pad*2.f,float(bh)),&format,&ink);
   raster(image,glyph_cache[i],2500);
   for(auto& q:glyph_cache[i]){q.x=(q.x-pad)/f;q.y/=f;q.w/=f;q.h/=f;}
  }
  drawn_h=height;drawn_f=f;drawn.clear();
 }
 const float boss_bot=cv_srt_top_boss_bottom();
 const float y0=boss_bot>0.f?std::max(76.f*unit,boss_bot-12.f*unit):76.f*unit;
 if(text!=drawn||drawn_w!=width||std::fabs(y0-drawn_y0)>0.5f){
  glyphs.clear();
  const float total_w=float(text.size())*advance;
  const float x0=float(width)*.5f-total_w*.5f;
  float cx=x0+advance*.5f;
  for(wchar_t c:text){
   int idx=-1;
   if(c>=L'0'&&c<=L'9')idx=c-L'0';
   else if(c==L'’')idx=10;
   else if(c==L'”')idx=11;
   if(idx>=0){
    for(auto q:glyph_cache[idx]){q.x+=cx;q.y+=y0;glyphs.push_back(q);}
   }
   cx+=advance;
  }
  drawn=text;drawn_w=width;drawn_y0=y0;
 }
 out.insert(out.end(),glyphs.begin(),glyphs.end());
}
}
void CV_SCENE_FN_TIMER_DIGITS(ppu_context* ctx){
 const uint32_t at=uint32_t(ctx->gpr[3]);
 if(uint32_t(ctx->gpr[4])==7&&at&&vm_read32(at)==0x435E0000u&&vm_read32(at+4)==0x42980000u){
  timer_value.store(uint32_t(ctx->gpr[5]),std::memory_order_relaxed);
  timer_groups.store(uint32_t(ctx->gpr[6]),std::memory_order_relaxed);
  timer_seen.store(GetTickCount64(),std::memory_order_relaxed);
  return;
 }
 CV_SCENE_FN_TIMER_DIGITS_ORIGINAL(ctx);
}
extern "C" void* rsx_d3d12_window(void);

static void ghost_panel_quads(uint32_t width, uint32_t height, std::vector<rsx_ui_quad>& out) {
 const auto& st = cv_ghost::state();
 if (!st.enabled || !st.show_panel || width < 480 || height < 320) return;
 const auto snap = cv_ghost::get_hud_snapshot();
 if (!snap.active) return;

 /* Free mouse-draggable position (normalized 0..1000, persisted in ghosts\panel_pos.txt). */
 static bool pos_loaded = false;
 static int pos_nx = 980, pos_ny = 780; /* default: lower-right above weapon HUD */
 static int last_reset_gen = 0, last_pos_gen = 0;
 static bool dragging = false, prev_down = false;
 static float grab_x = 0.f, grab_y = 0.f;
 static float box_w = 258.f, box_h = 84.f;
 static float cur_px = 0.f, cur_py = 0.f;

 if (!pos_loaded) {
  pos_loaded = true;
  const char* ex = std::getenv("CV_GHOST_POS_X");
  const char* ey = std::getenv("CV_GHOST_POS_Y");
  if (ex && ey && *ex && *ey) {
   pos_nx = std::clamp(std::atoi(ex), 0, 1000);
   pos_ny = std::clamp(std::atoi(ey), 0, 1000);
  }
  if (FILE* pf = std::fopen("ghosts\\panel_pos.txt", "r")) {
   int nx = pos_nx, ny = pos_ny;
   if (std::fscanf(pf, "%d %d", &nx, &ny) == 2) {
    pos_nx = std::clamp(nx, 0, 1000);
    pos_ny = std::clamp(ny, 0, 1000);
   }
   std::fclose(pf);
  }
 }
 if (const char* pg = std::getenv("CV_GHOST_POS_GEN")) {
  const int g = std::atoi(pg);
  if (g > last_pos_gen) {
   last_pos_gen = g;
   if (const char* ex = std::getenv("CV_GHOST_POS_X")) pos_nx = std::clamp(std::atoi(ex), 0, 1000);
   if (const char* ey = std::getenv("CV_GHOST_POS_Y")) pos_ny = std::clamp(std::atoi(ey), 0, 1000);
  }
 }
 if (const char* rg = std::getenv("CV_GHOST_POS_RESET")) {
  const int g = std::atoi(rg);
  if (g > last_reset_gen) {
   last_reset_gen = g;
   pos_nx = 980; pos_ny = 780;
   DeleteFileA("ghosts\\panel_pos.txt");
  }
 }

 static std::vector<rsx_ui_quad> local_quads;
 static ULONGLONG last_build = 0;
 static uint32_t last_w = 0, last_h = 0;
 static int last_max_rows = -1;
 static uint8_t last_stage = 0xFF, last_room = 0xFF;
 static uint16_t last_visit = 0xFFFF;
 static size_t last_hist = 0;
 static bool last_best = true, last_prac = false;
 static int last_lang = -1;

 int glang = 1; /* default EN */
 if (const char* el = std::getenv("CV_GHOST_LANG")) glang = cv_ghost_i18n::clamp_lang(std::atoi(el));
 else if (const char* sl = std::getenv("SRT_LANG")) glang = cv_ghost_i18n::clamp_lang(std::atoi(sl));

 const ULONGLONG now = GetTickCount64();
 const bool changed = (now - last_build >= 90) || width != last_w || height != last_h ||
     st.panel_rows != last_max_rows || snap.key.stage != last_stage ||
     snap.key.room != last_room || snap.key.visit != last_visit ||
     snap.recent.size() != last_hist || snap.show_best != last_best ||
     snap.practice_mode != last_prac || glang != last_lang;

 if (changed) {
  last_build = now; last_w = width; last_h = height; last_max_rows = st.panel_rows;
  last_stage = snap.key.stage; last_room = snap.key.room; last_visit = snap.key.visit;
  last_hist = snap.recent.size(); last_best = snap.show_best; last_prac = snap.practice_mode;
  last_lang = glang;

  using namespace cv_combat_hud;
  init();
  const float scale = std::clamp(float(height) / 1080.f, 0.65f, 1.5f);
  const int rows = std::min<int>(std::clamp(st.panel_rows, 0, 10), int(snap.recent.size()));
  const float pw = 272.f;
  const float ph = 92.f + (rows > 0 ? (24.f + rows * 21.f) : 0.f);
  box_w = pw * scale;
  box_h = ph * scale;
  auto img = std::make_unique<Bitmap>(int(std::ceil(box_w)), int(std::ceil(box_h)), PixelFormat32bppARGB);
  Graphics g(img.get());
  g.Clear(Color(0, 0, 0, 0));
  g.ScaleTransform(scale, scale);
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

  /* Match the native SRT panel aesthetic (cv_srt.cpp): deep obsidian, crimson top line,
   * antique bronze borders, mahogany dividers, warm cream & gold typography. */
  int srt_op = 88;
  if (const char* eop = std::getenv("SRT_OPACITY")) srt_op = std::clamp(std::atoi(eop), 0, 100);
  const BYTE bg_a = BYTE(std::lround(255.f * (srt_op / 100.f)));
  const bool show_border = !std::getenv("SRT_BORDER") || std::atoi(std::getenv("SRT_BORDER")) != 0;

  SolidBrush bg(Color(bg_a, 12, 12, 14));
  g.FillRectangle(&bg, RectF(0, 0, pw, ph));
  if (show_border) {
   Pen p_top(Color(210, 163, 51, 44), 1.5f);
   Pen p_bot(Color(110, 93, 68, 52), 1.0f);
   Pen p_side(Color(110, 103, 91, 74), 1.0f);
   g.DrawLine(&p_top, PointF(0.f, 0.75f), PointF(pw, 0.75f));
   g.DrawLine(&p_bot, PointF(0.f, ph - 0.5f), PointF(pw, ph - 0.5f));
   g.DrawLine(&p_side, PointF(0.5f, 0.f), PointF(0.5f, ph));
   g.DrawLine(&p_side, PointF(pw - 0.5f, 0.f), PointF(pw - 0.5f, ph));
  }

  /* Subtle SRT-style inner card behind the live clock block */
  SolidBrush card_bg(Color(BYTE(std::lround(90.f * (srt_op / 100.f))), 31, 28, 28));
  g.FillRectangle(&card_bg, RectF(12.f, 34.f, pw - 24.f, 48.f));
  Pen card_top(Color(150, 66, 52, 45), 1.0f);
  g.DrawLine(&card_top, PointF(12.f, 34.5f), PointF(pw - 12.f, 34.5f));

  FontFamily fam_ui(L"Segoe UI");
  FontFamily fam_num(L"Bahnschrift");
  Font f_hdr(&fam_ui, 12.5f, FontStyleBold, UnitPixel);
  Font f_big(&fam_num, 26.f, FontStyleBold, UnitPixel);
  Font f_sub(&fam_ui, 11.f, FontStyleRegular, UnitPixel);
  Font f_sub_b(&fam_ui, 11.f, FontStyleBold, UnitPixel);
  Font f_row(&fam_ui, 12.f, FontStyleRegular, UnitPixel);
  Font f_num(&fam_num, 12.5f, FontStyleRegular, UnitPixel);
  Font f_num_b(&fam_num, 12.5f, FontStyleBold, UnitPixel);
  StringFormat fmt_r; fmt_r.SetAlignment(StringAlignmentFar);
  StringFormat fmt_l; fmt_l.SetAlignment(StringAlignmentNear);

  const Color col_cream(255, 216, 207, 192);
  const Color col_dim(255, 149, 142, 134);
  const Color col_gold(255, 201, 162, 74);
  const Color col_gold_hi(255, 232, 192, 86);
  const Color col_green(255, 86, 212, 132);
  const Color col_red(255, 224, 78, 70);
  SolidBrush c_sh(Color(210, 0, 0, 0));

  auto draw_txt = [&](const wchar_t* s, const Font& f, RectF r, const StringFormat& fmt, Color col) {
   SolidBrush ink(col);
   RectF rs(r.X + 1.f, r.Y + 1.f, r.Width, r.Height);
   g.DrawString(s, -1, &f, rs, &fmt, &c_sh);
   g.DrawString(s, -1, &f, r, &fmt, &ink);
  };

  /* Header: real game room code (RM-0000, RM-0010...) + Visit | Mode */
  namespace gi = cv_ghost_i18n;
  wchar_t hdr[64], mode_s[48];
  if (snap.practice_mode) {
   std::swprintf(hdr, 64, L"RM-%02X%X0", (unsigned)snap.key.stage, (unsigned)snap.key.room);
   std::swprintf(mode_s, 48, L"%ls · %ls", snap.show_best ? L"BEST" : L"LAST", gi::get(glang, gi::HUD_PRAC));
  } else {
   std::swprintf(hdr, 64, L"RM-%02X%X0  #%u", (unsigned)snap.key.stage, (unsigned)snap.key.room, (unsigned)snap.key.visit);
   std::swprintf(mode_s, 48, L"%ls · %ls", snap.show_best ? L"BEST" : L"LAST", gi::get(glang, gi::HUD_RUN));
  }
  draw_txt(hdr, f_hdr, RectF(12.f, 9.f, 155.f, 18.f), fmt_l, col_gold);
  draw_txt(mode_s, f_sub, RectF(12.f, 10.f, pw - 24.f, 16.f), fmt_r, col_dim);
  Pen hdr_div(Color(255, 67, 39, 35), 1.0f);
  g.DrawLine(&hdr_div, PointF(12.f, 29.f), PointF(pw - 12.f, 29.f));

  /* Main LRT room clock + Reference Best/Last */
  wchar_t clk[32], ref_s[40];
  const float sec = snap.lrt_ms * 0.001f;
  if (sec >= 60.f) {
   const int m = int(sec) / 60;
   std::swprintf(clk, 32, L"%d:%05.2f", m, sec - m * 60.f);
  } else {
   std::swprintf(clk, 32, L"%.2fs", sec);
  }
  draw_txt(clk, f_big, RectF(18.f, 41.f, pw - 36.f, 34.f), fmt_r, col_cream);

  if (snap.has_ref) {
   const float rsec = snap.ref_ms * 0.001f;
   std::swprintf(ref_s, 40, L"%ls  %.2fs", snap.show_best ? L"Best" : L"Last", rsec);
   draw_txt(ref_s, f_sub, RectF(18.f, 41.f, 130.f, 16.f), fmt_l, col_dim);
   if (snap.lrt_ms > snap.ref_ms) {
    wchar_t live_d[32];
    std::swprintf(live_d, 32, L"+%.2fs", (snap.lrt_ms - snap.ref_ms) * 0.001f);
    draw_txt(live_d, f_num_b, RectF(18.f, 59.f, 130.f, 18.f), fmt_l, col_red);
   } else {
    draw_txt(gi::get(glang, gi::HUD_LRT_ACTIVE), f_sub_b, RectF(18.f, 60.f, 130.f, 16.f), fmt_l, col_green);
   }
  } else {
   draw_txt(gi::get(glang, gi::HUD_REC_FIRST), f_sub, RectF(18.f, 50.f, 145.f, 18.f), fmt_l, col_gold);
  }

  /* Recent rooms history table (LiveSplit style in SRT crimson/gold palette) */
  if (rows > 0) {
   g.DrawLine(&hdr_div, PointF(12.f, 89.f), PointF(pw - 12.f, 89.f));
   draw_txt(gi::get(glang, gi::HUD_COL_ROOM), f_sub, RectF(12.f, 94.f, 110.f, 16.f), fmt_l, col_dim);
   draw_txt(L"+/-", f_sub, RectF(126.f, 94.f, 66.f, 16.f), fmt_r, col_dim);
   draw_txt(gi::get(glang, gi::HUD_COL_TIME), f_sub, RectF(194.f, 94.f, pw - 206.f, 16.f), fmt_r, col_dim);

   const size_t start = snap.recent.size() - size_t(rows);
   for (int i = 0; i < rows; ++i) {
    const auto& e = snap.recent[start + size_t(i)];
    const float ry = 113.f + i * 21.f;
    if (i % 2 == 1) {
     SolidBrush zebra(Color(BYTE(std::lround(55.f * (srt_op / 100.f))), 31, 28, 28));
     g.FillRectangle(&zebra, RectF(12.f, ry - 1.f, pw - 24.f, 19.f));
    }
    wchar_t rn[32], ds[32], ts[32];
    if (e.key.visit > 0)
     std::swprintf(rn, 32, L"RM-%02X%X0 #%u", (unsigned)e.key.stage, (unsigned)e.key.room, (unsigned)e.key.visit);
    else
     std::swprintf(rn, 32, L"RM-%02X%X0", (unsigned)e.key.stage, (unsigned)e.key.room);
    std::swprintf(ts, 32, L"%.2fs", e.time_ms * 0.001f);
    draw_txt(rn, f_row, RectF(12.f, ry, 116.f, 18.f), fmt_l, col_cream);
    if (e.has_best) {
     const float dsec = e.delta_ms * 0.001f;
     std::swprintf(ds, 32, L"%+.2fs", dsec);
     const Color dc = e.is_new_best ? col_gold_hi : (dsec < 0.f ? col_green : col_red);
     draw_txt(ds, f_num_b, RectF(126.f, ry, 66.f, 18.f), fmt_r, dc);
    } else {
     draw_txt(L"NEW", f_sub_b, RectF(126.f, ry + 1.f, 66.f, 17.f), fmt_r, col_gold);
    }
    draw_txt(ts, f_num, RectF(194.f, ry, pw - 206.f, 18.f), fmt_r, col_dim);
   }
  }

  local_quads.clear();
  const size_t budget = size_t(std::clamp(14000.f * scale * scale, 12000.f, 36000.f));
  raster(*img, local_quads, budget);
 }

 const float max_x = std::max(0.f, float(width) - box_w);
 const float max_y = std::max(0.f, float(height) - box_h);
 cur_px = std::round(max_x * (float(pos_nx) / 1000.f));
 cur_py = std::round(max_y * (float(pos_ny) / 1000.f));

 /* Free drag directly on the game window (just like SRT free placement). */
 HWND gw = (HWND)rsx_d3d12_window();
 const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
 if (gw && IsWindow(gw) && GetForegroundWindow() == gw) {
  RECT cr{}; POINT pt{};
  if (GetClientRect(gw, &cr) && cr.right > 0 && cr.bottom > 0 && GetCursorPos(&pt) && ScreenToClient(gw, &pt)) {
   const float mx = float(pt.x) * float(width) / float(cr.right);
   const float my = float(pt.y) * float(height) / float(cr.bottom);
   if (down && !prev_down) {
    if (mx >= cur_px && mx <= cur_px + box_w && my >= cur_py && my <= cur_py + box_h) {
     dragging = true;
     grab_x = mx - cur_px;
     grab_y = my - cur_py;
    }
   }
   if (dragging) {
    if (down) {
     cur_px = std::round(std::clamp(mx - grab_x, 0.f, max_x));
     cur_py = std::round(std::clamp(my - grab_y, 0.f, max_y));
     pos_nx = (max_x > 1.f) ? std::clamp(int(std::lround(cur_px * 1000.f / max_x)), 0, 1000) : 0;
     pos_ny = (max_y > 1.f) ? std::clamp(int(std::lround(cur_py * 1000.f / max_y)), 0, 1000) : 0;
    } else {
     dragging = false;
     CreateDirectoryA("ghosts", NULL);
     if (FILE* pf = std::fopen("ghosts\\panel_pos.txt", "w")) {
      std::fprintf(pf, "%d %d\n", pos_nx, pos_ny);
      std::fclose(pf);
     }
    }
   }
  }
 } else {
  dragging = false;
 }
 prev_down = down;

 out.reserve(out.size() + local_quads.size());
 for (auto q : local_quads) { q.x += cur_px; q.y += cur_py; out.push_back(q); }
}

extern "C" const rsx_ui_quad* cv_hud_overlay_quads(uint32_t width,uint32_t height,uint32_t* count){
 const rsx_ui_quad* base=cv_combat_hud_quads(width,height,count);
 static std::vector<rsx_ui_quad> timer,combined;timer.clear();
 countdown_quads(width,height,timer);
 cv_ghost::tick_and_draw(width,height,timer);
 ghost_panel_quads(width,height,timer);
 if(timer.empty())return base;
 combined.assign(base,base+(base?*count:0));combined.insert(combined.end(),timer.begin(),timer.end());
 *count=uint32_t(combined.size());return combined.data();
}
