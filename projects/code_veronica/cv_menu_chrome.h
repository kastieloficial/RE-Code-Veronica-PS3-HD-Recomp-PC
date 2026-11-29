#pragma once
/* RECOMP SETTINGS: sepia contrast bands, the bottom legend and the tab-side button icons.
 * Included after cv_menu_text.h by the menu translation units. Solid rectangles go into the same
 * batch as the text and are drawn in order, so bands are added before the text that sits on them.
 * The icons are the port's own (cv_port_ui::draw_glyph: silver keycaps and the PlayStation, Xbox and
 * Switch buttons, as in the Arquivos footer and the item menu), drawn by GDI+ at 3x the menu scale,
 * turned into quads by cv_ui_raster and cached per (input kind, glyph). */
#include "../../libs/input/pad_map.h"
#include "cv_enhanced_i18n.h"
#include "cv_port_ui.h"
#include "cv_ui_raster.h"
#include <algorithm>
#include <map>
#include <string>
#include <vector>
std::wstring cv_key_cap_label(int vk);
extern "C" int cv_key_for_action(int action);
namespace cv_menu_chrome {
using cv_menu_text::TextBatch;
constexpr uint32_t kBand=0xBD120D07,kLine=0xFFE0BB6C,kSelect=0x47C9A45C,kUnselected=0xD0D8CCB0;
constexpr uint32_t kLegendText=0xEFDCCEB1;
constexpr float kIconScale=3.f,kIconSize=18.f;   // render scale and the icon height in menu units
constexpr int kIconPad=3;                        // transparent margin around the drawing, in render pixels
// Where the help text of every page sits: it must end above the legend band (418) with a gap.
constexpr float kHelpY=397.f,kHelpY2=380.f;      // one line / first of two lines (the second is kHelpY)
inline void rect(TextBatch& b,float x,float y,float w,float h,uint32_t argb){b.quads.push_back({x,y,w,h,argb,0xFFFFFFFF});}
inline void band(TextBatch& b,float x0,float x1,float y0,float y1){
 rect(b,x0,y0,x1-x0,y1-y0,kBand);rect(b,x0,y0,x1-x0,1,kLine);rect(b,x0,y1-1,x1-x0,1,kLine);
}
inline void row_highlight(TextBatch& b,float x0,float x1,float y,float h){rect(b,x0,y,x1-x0,h,kSelect);rect(b,x0,y,3,h,kLine);}
inline std::string utf8(const std::wstring& w){
 if(w.empty())return {};
 int n=WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);
 std::string out(n,0);WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),out.data(),n,nullptr,nullptr);return out;
}
/* The band behind the tab row, shared by every page. */
inline void top_band(TextBatch& b){band(b,20,620,104,134);}

struct Icon {std::vector<rsx_ui_quad> quads;float width=0;};
using cv_port_ui::Glyph;
using cv_port_ui::GlyphKind;
inline const Icon& icon(const Glyph& glyph,int kind){
 static std::map<std::string,Icon> cache;
 static const bool started=[]{static ULONG_PTR token=0;Gdiplus::GdiplusStartupInput in;Gdiplus::GdiplusStartup(&token,&in,nullptr);cv_port_ui::fonts_available();return true;}();
 (void)started;
 kind=cv_port_ui::normalize_kind(kind);
 const std::string key=std::to_string(kind)+"/"+std::to_string(int(glyph.kind))+"/"+std::to_string(glyph.value)+"/"+utf8(glyph.label)+"/"+
  (glyph.kind==GlyphKind::KEY&&glyph.value>0?utf8(cv_key_cap_label(glyph.value)):std::string());
 auto found=cache.find(key);if(found!=cache.end())return found->second;
 Icon out;
 const int height=int(kIconSize*kIconScale)+2*kIconPad,width=int(kIconSize*kIconScale*8)+2*kIconPad;
 Gdiplus::Bitmap bitmap(width,height,PixelFormat32bppARGB);
 {
  Gdiplus::Graphics g(&bitmap);g.Clear(Gdiplus::Color(0,0,0,0));
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
  out.width=cv_port_ui::draw_glyph(g,glyph,kind,float(kIconPad),float(kIconPad),kIconSize*kIconScale)/kIconScale;
 }
 cv_ui_raster::raster(bitmap,out.quads,3500);
 for(auto& q:out.quads){q.x=(q.x-kIconPad)/kIconScale;q.y=(q.y-kIconPad)/kIconScale;q.w/=kIconScale;q.h/=kIconScale;}
 return cache.emplace(key,std::move(out)).first->second;
}
// Appends an icon whose top-left corner is (x,y) in menu units.
inline void draw_icon(TextBatch& b,const Icon& i,float x,float y){
 for(auto q:i.quads){q.x+=x;q.y+=y;b.quads.push_back(q);}
}
/* The shoulder / Q-E icons beside the tab row. */
inline void tab_icons(TextBatch& b,int kind){
 const bool keyboard=cv_port_ui::normalize_kind(kind)==PAD_INPUT_KEYBOARD;
 const Icon& left=icon(keyboard?Glyph{GlyphKind::KEY,'Q',L""}:Glyph{GlyphKind::PAD,PB_L1,L""},kind);
 const Icon& right=icon(keyboard?Glyph{GlyphKind::KEY,'E',L""}:Glyph{GlyphKind::PAD,PB_R1,L""},kind);
 const float y=119.f-kIconSize/2;
 draw_icon(b,left,34,y);draw_icon(b,right,606-right.width,y);   // the same 14-unit inset from both ends of the band (20..620)
}

struct Item {std::vector<const Icon*> icons;std::string label;};
inline void legend(TextBatch& b,int kind){
 using namespace cv_enhanced_text;
 const int lang=cv_enhanced_language();
 const bool keyboard=cv_port_ui::normalize_kind(kind)==PAD_INPUT_KEYBOARD;
 std::vector<Item> items;
 auto key=[&](int action)->const Icon*{const int vk=cv_key_for_action(action);return vk>0?&icon(Glyph{GlyphKind::KEY,vk,L""},kind):nullptr;};
 auto pad=[&](int button)->const Icon*{return &icon(Glyph{GlyphKind::PAD,button,L""},kind);};
 auto add=[&](std::vector<const Icon*> icons,Id id){
  std::vector<const Icon*> kept;for(auto* i:icons)if(i)kept.push_back(i);
  if(!kept.empty())items.push_back({kept,cv_enhanced_text::utf8(lang,id)});
 };
 if(keyboard){
  add({key(PA_UP),key(PA_DOWN)},Navigate);add({key(PA_LEFT),key(PA_RIGHT)},AdjustShort);
  add({key(PA_CROSS)},ConfirmHint);   // no Back hint: the list's own Back row returns, and E is the next-tab key here
 }else{
  add({pad(PB_UP),pad(PB_DOWN)},Navigate);add({pad(PB_LEFT),pad(PB_RIGHT)},AdjustShort);
  add({pad(PB_SOUTH)},ConfirmHint);   // Cross: A on Xbox, B on Switch. No Back hint: the list has its own Back row
 }
 if(items.empty())return;
 constexpr float kIconGap=3,kLabelGap=5,kItemGap=22;
 float scale=.46f,fixed=0;
 for(size_t i=0;i<items.size();i++){
  for(auto* ic:items[i].icons)fixed+=ic->width+kIconGap;
  fixed+=kLabelGap-kIconGap+(i+1<items.size()?kItemGap:0);
 }
 auto labels=[&](float s){float w=0;for(auto& it:items)w+=cv_menu_text::raster(it.label).width*s;return w;};
 if(fixed+labels(scale)>590)scale=std::max(.2f,scale*(590-fixed)/labels(scale));
 const float mid=431.f,icon_y=mid-kIconSize/2,text_y=mid-15*scale;
 float x=320-(fixed+labels(scale))/2;
 for(size_t i=0;i<items.size();i++){
  for(auto* ic:items[i].icons){draw_icon(b,*ic,x,icon_y);x+=ic->width+kIconGap;}
  x+=kLabelGap-kIconGap;
  const float lw=cv_menu_text::raster(items[i].label).width*scale;
  b.text(items[i].label,x,text_y,kLegendText,scale,false,lw+2);
  x+=lw;
  if(i+1<items.size()){rect(b,x+9,mid-2,4,4,kLine);x+=kItemGap;}
 }
}
}
