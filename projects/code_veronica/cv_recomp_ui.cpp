#include "cv_recomp_ui.h"
#include "../../libs/input/pad_map.h"
#include <algorithm>
#include <cmath>
namespace cv_recomp_ui {
using namespace Gdiplus;
using namespace cv_port_ui;
namespace {
constexpr float PAD=22,TOP=78,FOOT=62;
void row_box(Graphics& g,RectF r,bool on){
    if(!on)return;
    auto path=round_path(r,5);
    LinearGradientBrush fill(PointF(r.X,0),PointF(r.X+r.Width,0),Color(150,58,112,214),Color(40,26,60,134));g.FillPath(&fill,path.get());
    Pen edge(col::SEL,1.8f);g.DrawPath(&edge,path.get());
    SolidBrush mark(col::SEL);g.FillRectangle(&mark,r.X+1,r.Y+7,4.f,r.Height-14);
}
void value_box(Graphics& g,int lang,RectF r,const std::wstring& value,bool on,float px){
    const float a=r.Height;
    stepper_arrow(g,RectF(r.X,r.Y,a,a),true,on?ButtonState::HOVER:ButtonState::NORMAL);
    stepper_arrow(g,RectF(r.X+r.Width-a,r.Y,a,a),false,on?ButtonState::HOVER:ButtonState::NORMAL);
    const RectF in(r.X+a+6,r.Y,r.Width-2*a-12,r.Height);
    auto path=round_path(in,4);SolidBrush dark(Color(200,7,12,28));g.FillPath(&dark,path.get());Pen edge(on?col::GOLD:col::BLUE_LINE,1.2f);g.DrawPath(&edge,path.get());
    float size=px;while(size>14&&text_width(g,value,font_cached(lang,Role::BODY600,size))>in.Width-12)size-=1;
    text(g,value,in,font_cached(lang,Role::BODY600,size),on?col::GOLD_HI:col::TXT,StringAlignmentCenter,StringAlignmentCenter);
}
void help_lines(Graphics& g,const View& v,RectF r){
    const bool two=!v.help[1].empty();const float h=two?r.Height/2:r.Height;
    for(int i=0;i<(two?2:1);i++){
        float size=22;while(size>15&&text_width(g,v.help[i],font_cached(v.lang,Role::BODY500,size))>r.Width-20)size-=1;
        text(g,v.help[i],RectF(r.X,r.Y+i*h,r.Width,h),font_cached(v.lang,Role::BODY500,size),i==0&&two?col::IVORY:col::MUTED,StringAlignmentCenter,StringAlignmentCenter);
    }
}
// Where everything goes. Rows, cards, the picture and the help never overlap: each is repainted alone.
struct Layout {
    float y,body,help_y,help_h;               // the page: its top and height, and the help lines under it
    float row_h=0,card_h=0,rows_y=0,list_w=0; // settings rows; or the cards, the buttons under them and the column's width
    RectF frame;                              // the picture's gold frame
    explicit Layout(const View& v){
        y=TOP+14+(v.tabs.empty()?0.f:62.f);const float bottom=H-FOOT-6;help_h=v.help_lines>1?64.f:40.f;help_y=bottom-help_h;body=help_y-8-y;
        if(v.cards.empty()){row_h=(std::min)(68.f,(body-20)/float((std::max)(size_t(1),v.rows.size())));return;}
        const float pw=body*3/4;frame=RectF(W-PAD-pw,y,pw,body);list_w=frame.X-16-PAD;
        const float rows=58.f*float(v.rows.size())+8;card_h=(body-rows-14)/float(v.cards.size());rows_y=y+body-rows;
    }
    RectF row(size_t i) const {return RectF(PAD+8,y+10+float(i)*row_h,W-2*PAD-16,row_h);}
    RectF card(size_t i) const {return RectF(PAD+6,y+6+float(i)*card_h,list_w-12,card_h);}
    RectF button(size_t i) const {return RectF(PAD+6,rows_y-4+58*float(i),list_w-12,58);}
};
void quality(Graphics& g){g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAlias);g.SetInterpolationMode(InterpolationModeHighQualityBicubic);}
void draw_back(Graphics& g,const View& v,const Layout& l){
    gold_frame(g,RectF(0,0,W,H));
    header_band(g,RectF(3,3,W-6,TOP-3));
    title_gold(g,v.title,RectF(0,4,W,TOP-6),v.lang,36,3,StringAlignmentCenter);
    if(!v.tabs.empty()){
        const float y=TOP+14,size=34;const bool keys=normalize_kind(v.kind)==PAD_INPUT_KEYBOARD;
        const Glyph a=keys?Glyph{GlyphKind::KEY,'Q',L""}:Glyph{GlyphKind::PAD,PB_L1,L""},b=keys?Glyph{GlyphKind::KEY,'E',L""}:Glyph{GlyphKind::PAD,PB_R1,L""};
        const float gw=draw_glyph(g,a,v.kind,PAD+6,y+7,size);draw_glyph(g,b,v.kind,W-PAD-6-gw,y+7,size);
        const float x0=PAD+gw+26,gap=10,w=(W-2*x0-gap*float(v.tabs.size()-1))/float(v.tabs.size());
        for(size_t i=0;i<v.tabs.size();i++)plate_label(g,RectF(x0+float(i)*(w+gap),y,w,48),int(i)==v.tab,v.tabs[i],v.lang,23,.6f);
    }
    if(v.cards.empty()){
        panel_blue(g,RectF(PAD,l.y,W-2*PAD,l.body));
        Pen line(Color(70,58,95,168),1);
        for(size_t i=1;i<v.rows.size();i++){const RectF r=l.row(i);g.DrawLine(&line,r.X+16,r.Y,r.X+r.Width-16,r.Y);}
    }else{panel_blue(g,RectF(PAD,l.y,l.list_w,l.body));panel_gold(g,l.frame);}
    draw_footer(g,RectF(3,H-FOOT-3,W-6,FOOT),v.lang,v.kind,v.footer);
}
void draw_row(Graphics& g,const View& v,const Layout& l,size_t i){
    const bool on=int(i)==v.row;const Row& r=v.rows[i];RectF box=l.row(i);box.X+=2;box.Width-=4;box.Y+=1.5f;box.Height-=3;
    const float px=(std::min)(26.f,l.row_h*.5f);
    row_box(g,box,on);
    text(g,r.label,RectF(box.X+24,box.Y,r.adjust?(r.bar>=0?460.f:760.f):box.Width-48,box.Height),font_cached(v.lang,on?Role::BODY700:Role::BODY600,px),on?col::GOLD_HI:col::TXT,StringAlignmentNear,StringAlignmentCenter);
    if(!r.adjust)return;
    const float vh=(std::min)(40.f,box.Height-9),vw=420,vx=box.X+box.Width-vw-14;
    if(r.bar>=0){
        const RectF rail(vx-330,box.Y+box.Height/2-5,300,10);auto p=round_path(rail,5);SolidBrush dark(Color(255,7,12,28));g.FillPath(&dark,p.get());Pen e(col::BLUE_LINE,1);g.DrawPath(&e,p.get());
        if(r.bar>3){RectF f=rail;f.Width*=(std::min)(1.f,r.bar/100.f);auto q=round_path(f,5);LinearGradientBrush gold(PointF(0,f.Y-1),PointF(0,f.Y+f.Height+1),col::GOLD_HI,col::GOLD);g.FillPath(&gold,q.get());}
    }
    value_box(g,v.lang,RectF(vx,box.Y+(box.Height-vh)/2,vw,vh),r.value,on,px);
}
void draw_card(Graphics& g,const View& v,const Layout& l,size_t i){
    const bool on=int(i)==v.row;const Card& c=v.cards[i];RectF box=l.card(i);box.X+=4;box.Width-=8;box.Y+=4;box.Height-=8;
    auto card=round_path(box,6);LinearGradientBrush fill(PointF(0,box.Y-1),PointF(0,box.Y+box.Height+1),on?Color(255,38,78,160):Color(255,18,42,98),on?Color(255,18,44,104):Color(255,10,24,62));
    g.FillPath(&fill,card.get());Pen edge(on?col::SEL:col::BLUE_LINE,on?2.f:1.2f);g.DrawPath(&edge,card.get());
    text(g,c.name,RectF(box.X+18,box.Y+8,box.Width-36,40),font_cached(v.lang,Role::BODY700,30),on?col::GOLD_HI:col::TXT,StringAlignmentNear,StringAlignmentCenter);
    if(!c.badge.empty()){const float bw=text_width(g,c.badge,font_cached(v.lang,Role::BODY700,16),.3f)+24;badge_gold(g,RectF(box.X+box.Width-bw-16,box.Y+15,bw,26),c.badge,v.lang,16);}
    const float vh=(std::min)(48.f,box.Height-62);
    value_box(g,c.lang>=0?c.lang:v.lang,RectF(box.X+14,box.Y+box.Height-vh-12,box.Width-28,vh),c.skin,on,25);
}
void glyph_key(std::wstring& s,const Glyph& g){s+=std::to_wstring(int(g.kind))+L","+std::to_wstring(g.value)+L","+g.label+L";";}
std::wstring back_key(const View& v){
    std::wstring s=std::to_wstring(v.lang)+L"/"+std::to_wstring(normalize_kind(v.kind))+L"/"+v.title+L"/"+std::to_wstring(v.tab)+L"/"+std::to_wstring(v.rows.size())+L"/"+std::to_wstring(v.cards.size())+L"/"+std::to_wstring(v.help_lines);
    for(const auto& t:v.tabs)s+=L"|"+t;
    for(const auto& f:v.footer){s+=L"|"+f.label+L":";for(const auto& g:f.keyboard)glyph_key(s,g);s+=L"~";for(const auto& g:f.pad)glyph_key(s,g);}
    return s;
}
// The pieces painted over the backdrop, in a fixed order: rows / cards, the buttons under the cards, the picture, the help.
std::vector<std::wstring> part_keys(const View& v){
    std::vector<std::wstring> k;
    for(size_t i=0;i<v.cards.size();i++){const Card& c=v.cards[i];k.push_back((int(i)==v.row?L"1|":L"0|")+c.name+L"|"+c.skin+L"|"+c.badge+L"|"+std::to_wstring(c.lang));}
    for(size_t i=0;i<v.rows.size();i++){const Row& r=v.rows[i];k.push_back((int(i+v.cards.size())==v.row?L"1|":L"0|")+r.label+L"|"+r.value+L"|"+std::to_wstring(r.adjust)+L"|"+std::to_wstring(r.bar));}
    if(!v.cards.empty())k.push_back(v.photo+L"|"+v.photo_note);
    k.push_back(v.help[0]+L"|"+v.help[1]);
    return k;
}
RectF inner(const RectF& f){return RectF(f.X+5,f.Y+5,f.Width-10,f.Height-10);}
RECT pixels_of(const RectF& r,float sx,float sy,int w,int h){
    auto at=[](float v,int top){return LONG(std::clamp(int(std::lround(v)),0,top));};
    return {at(r.X*sx,w),at(r.Y*sy,h),at((r.X+r.Width)*sx,w),at((r.Y+r.Height)*sy,h)};
}
}
std::wstring signature(const View& v){std::wstring s=back_key(v);for(const auto& k:part_keys(v))s+=L"\n"+k;return s;}
RectF photo_rect(const View& v){return inner(Layout(v).frame);}
Hit hit_test(const View& v,float dx,float dy){
    Hit h{};
    if(dx<0.f||dx>W||dy<0.f||dy>H)return h;
    auto in=[&](const RectF& r){return dx>=r.X&&dx<=r.X+r.Width&&dy>=r.Y&&dy<=r.Y+r.Height;};
    // Tabs (matching draw_back geometry)
    if(!v.tabs.empty()){
        const float ty=TOP+14,gw=34.f;
        const float x0=PAD+gw+26,gap=10,tw=(W-2*x0-gap*float(v.tabs.size()-1))/float(v.tabs.size());
        for(size_t i=0;i<v.tabs.size();i++){
            if(in(RectF(x0+float(i)*(tw+gap),ty,tw,48.f))){h.kind=Hit::TAB;h.index=int(i);return h;}
        }
    }
    const Layout l(v);
    if(v.cards.empty()){
        for(size_t i=0;i<v.rows.size();i++){
            RectF box=l.row(i);box.X+=2;box.Width-=4;box.Y+=1.5f;box.Height-=3;
            if(!in(box))continue;
            h.kind=Hit::ROW;h.index=int(i);h.part=Hit::BODY;
            const Row& r=v.rows[i];
            if(r.adjust){
                const float vh=(std::min)(40.f,box.Height-9),vw=420,vx=box.X+box.Width-vw-14;
                const float vy=box.Y+(box.Height-vh)/2,a=vh;
                if(in(RectF(vx-4,vy-4,a+8,a+8))){h.part=Hit::LEFT;return h;}
                if(in(RectF(vx+vw-a-4,vy-4,a+8,a+8))){h.part=Hit::RIGHT;return h;}
                if(r.bar>=0){
                    const RectF rail(vx-330,box.Y+box.Height/2-14,300,28);
                    if(in(rail)){h.part=Hit::SLIDER;h.slider_t=std::clamp((dx-(vx-330))/300.f,0.f,1.f);return h;}
                }
            }
            return h;
        }
    } else {
        for(size_t i=0;i<v.cards.size();i++){
            RectF box=l.card(i);box.X+=4;box.Width-=8;box.Y+=4;box.Height-=8;
            if(!in(box))continue;
            h.kind=Hit::CARD;h.index=int(i);h.part=Hit::BODY;
            const float vh=(std::min)(48.f,box.Height-62);
            const RectF vb(box.X+14,box.Y+box.Height-vh-12,box.Width-28,vh);
            const float a=vb.Height;
            if(in(RectF(vb.X-4,vb.Y-4,a+8,a+8))){h.part=Hit::LEFT;return h;}
            if(in(RectF(vb.X+vb.Width-a-4,vb.Y-4,a+8,a+8))){h.part=Hit::RIGHT;return h;}
            return h;
        }
        for(size_t i=0;i<v.rows.size();i++){
            RectF r=l.button(i);r.X+=4;r.Width-=8;r.Y+=4;r.Height-=8;
            if(in(r)){h.kind=Hit::BUTTON;h.index=int(v.cards.size()+i);return h;}
        }
    }
    return h;
}
void Painter::release(){w_=h_=0;photo_shown_=false;back_key_.clear();keys_.clear();std::vector<uint32_t>().swap(now_);std::vector<uint32_t>().swap(back_);photos_.clear();}
bool Painter::paint(const View& v,int width,int height,std::vector<RECT>& dirty){
    dirty.clear();if(width<=0||height<=0)return false;
    const Layout l(v);const float sx=float(width)/W,sy=float(height)/H;
    if(width!=w_||height!=h_){release();w_=width;h_=height;now_.resize(size_t(w_)*h_);back_.resize(now_.size());}
    const std::wstring back=back_key(v);const bool all=back!=back_key_;
    if(all){
        std::fill(back_.begin(),back_.end(),0u);
        Bitmap bitmap(w_,h_,w_*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(back_.data()));
        {Graphics g(&bitmap);quality(g);g.ScaleTransform(sx,sy);draw_back(g,v,l);}
        now_=back_;back_key_=back;keys_.clear();dirty.push_back({0,0,w_,h_});
    }
    const auto keys=part_keys(v);
    Bitmap bitmap(w_,h_,w_*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(now_.data()));Graphics g(&bitmap);
    const size_t cards=v.cards.size(),rows=v.rows.size(),photo=cards?cards+rows:size_t(-1);
    for(size_t i=0;i<keys.size();i++){
        if(!all&&i<keys_.size()&&keys_[i]==keys[i])continue;
        const RectF area=i<cards?l.card(i):i<cards+rows?(cards?l.button(i-cards):l.row(i)):i==photo?inner(l.frame):RectF(PAD,l.help_y,W-2*PAD,l.help_h);
        const RECT px=pixels_of(area,sx,sy,w_,h_);const int pw=px.right-px.left,ph=px.bottom-px.top;if(pw<=0||ph<=0)continue;
        if(!all){for(int y=px.top;y<px.bottom;y++)std::copy_n(back_.data()+size_t(y)*w_+px.left,pw,now_.data()+size_t(y)*w_+px.left);dirty.push_back(px);}
        if(i==photo){
            photo_shown_=false;
            if(!v.photo.empty()){
                if(photos_.size()>16)photos_.clear();
                auto found=photos_.find(v.photo);
                if(found==photos_.end()){   // once per skin: read, fitted to the frame and kept
                    Photo made;Bitmap file(v.photo.c_str());const float iw=float(file.GetWidth()),ih=float(file.GetHeight());
                    if(file.GetLastStatus()==Ok&&iw>0&&ih>0){
                        made.px.assign(size_t(pw)*ph,0xFF070A14u);Bitmap to(pw,ph,pw*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(made.px.data()));Graphics q(&to);quality(q);
                        const float s=(std::min)(pw/iw,ph/ih);float dw=iw*s,dh=ih*s;if(dw>pw-2)dw=float(pw);if(dh>ph-2)dh=float(ph);
                        ImageAttributes at;at.SetWrapMode(WrapModeTileFlipXY);q.SetPixelOffsetMode(PixelOffsetModeHalf);
                        made.ok=q.DrawImage(&file,RectF((pw-dw)/2,(ph-dh)/2,dw,dh),0,0,iw,ih,UnitPixel,&at)==Ok;
                    }
                    found=photos_.emplace(v.photo,std::move(made)).first;
                }
                if(found->second.ok&&found->second.px.size()==size_t(pw)*ph){
                    for(int y=0;y<ph;y++)std::copy_n(found->second.px.data()+size_t(y)*pw,pw,now_.data()+size_t(y+px.top)*w_+px.left);
                    photo_shown_=true;
                }
            }
            if(photo_shown_||v.photo_note.empty())continue;
        }
        const auto state=g.Save();g.SetClip(Rect(px.left,px.top,pw,ph));quality(g);g.ScaleTransform(sx,sy);
        if(i<cards)draw_card(g,v,l,i);
        else if(i<cards+rows){
            if(!cards)draw_row(g,v,l,i);
            else{RectF r=l.button(i-cards);r.X+=4;r.Width-=8;r.Y+=4;r.Height-=8;plate_label(g,r,int(i)==v.row,v.rows[i-cards].label,v.lang,22);}
        }
        else if(i==photo)text(g,v.photo_note,area,font_cached(v.lang,Role::BODY500,22),col::MUTED,StringAlignmentCenter,StringAlignmentCenter,true);
        else help_lines(g,v,area);
        g.Restore(state);
    }
    keys_=keys;
    return !dirty.empty();
}
void draw_button(Graphics& g,int lang,int kind,const std::wstring& label,bool hover){
    g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    gold_frame(g,RectF(0,0,BW,BH));
    if(hover){auto p=round_path(RectF(5,5,BW-10,BH-10),5);LinearGradientBrush f(PointF(0,0),PointF(0,BH),Color(160,58,112,214),Color(60,26,60,134));g.FillPath(&f,p.get());}
    const Glyph key=normalize_kind(kind)==PAD_INPUT_KEYBOARD?Glyph{GlyphKind::KEY,VK_TAB,L"Tab"}:Glyph{GlyphKind::PAD,PB_NORTH,L""};
    const float w=draw_glyph(g,key,kind,16,13,32);
    float px=24;while(px>14&&text_width(g,label,font_cached(lang,Role::BODY700,px),.5f)>BW-w-46)px-=1;
    text(g,label,RectF(16+w,0,BW-w-28,BH),font_cached(lang,Role::BODY700,px),hover?col::GOLD_HI:col::IVORY,StringAlignmentCenter,StringAlignmentCenter,false,.5f);
}
}
