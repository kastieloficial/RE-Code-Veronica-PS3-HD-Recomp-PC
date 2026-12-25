#pragma once
/* The free camera's box of tips: at the right edge while the player flies, gone a little after everything
 * stands still or with H (triangle / Y), so a picture of the scene comes out clean. Drawn once per language, size and key. */
#include "cv_free_camera.h"
#include "cv_keycap_style.h"
#include "cv_port_hotkeys.h"
#include "cv_ui_raster.h"
#include "cv_port_glyphs.h"
#include "cv_port_ui.h"
#include "launcher_cheats_i18n.h"
namespace cv_free_camera {
inline void mouse_art(Gdiplus::Graphics& g,float x,float y,bool wheel) {   /* a mouse; its wheel lit for the zoom */
    using namespace Gdiplus;
    GraphicsPath body;cv_keycap::rounded(body,x,y,18,26,9);
    SolidBrush fill(Color(255,232,236,241));g.FillPath(&fill,&body);
    Pen edge(Color(255,60,69,82),1.2f);g.DrawPath(&edge,&body);g.DrawLine(&edge,x,y+11.f,x+18,y+11.f);
    GraphicsPath w;cv_keycap::rounded(w,x+6.8f,y+3.2f,4.4f,7.2f,2.2f);
    SolidBrush lit(wheel?Color(255,214,8,46):Color(255,60,69,82));g.FillPath(&lit,&w);
}
inline void stick_art(Gdiplus::Graphics& g,float x,float y,float s,const wchar_t* label) {   /* the port's stick icon, every way */
    using namespace Gdiplus;using namespace cv_port_glyphs;
    const float cx=x+s/2,cy=y+s/2,k=s/26;
    SolidBrush disc(Color(255,40,34,34)),fill(G_FILL);g.FillEllipse(&disc,cx-12*k,cy-12*k,24*k,24*k);
    Pen ring(G_LINE,1.5f*k),inner(G_LINE,1.1f*k);g.DrawEllipse(&ring,cx-12*k,cy-12*k,24*k,24*k);g.DrawEllipse(&inner,cx-6*k,cy-6*k,12*k,12*k);
    g_label(g,label,RectF(cx-5*k,cy-5*k,10*k,10*k),7*k,G_FILL);
    for(int d=0;d<4;d++) {
        const float dx=d==2?-1.f:d==3?1.f:0.f,dy=d==0?-1.f:d==1?1.f:0.f;
        const PointF t[3]={PointF(cx+dx*10*k,cy+dy*10*k),PointF(cx+dx*7*k-dy*2*k,cy+dy*7*k+dx*2*k),PointF(cx+dx*7*k+dy*2*k,cy+dy*7*k-dx*2*k)};
        g.FillPolygon(&fill,t,3);
    }
}
inline void tips(uint32_t width,uint32_t height,int language,std::vector<rsx_ui_quad>& out) {
    using namespace Gdiplus;namespace t=cv_cheats_text;
    if(!flying.load(std::memory_order_relaxed)||hidden||width<480||height<320)return;
    const uint64_t still=GetTickCount64()-std::min<uint64_t>(moved.load(),GetTickCount64());
    constexpr uint64_t stay=2500,fade=400;
    if(still>=stay+fade)return;
    const int alpha=still<=stay?255:std::max(1,int(255-(still-stay)*255/fade));
    static std::vector<rsx_ui_quad> box;static float at_scale=0;static int at_language=-1,at_key=-1,at_device=-1;static float bw=0,bh=0;
    const float u=std::clamp(float(height)/1080.f,.65f,2.f);const int key=cv_port_hotkeys::get(cv_port_hotkeys::CAMERA);
    language=language>=0&&language<13?language:1;int with=device.load();
    if(with){const int wanted=cv_port_ui::hint_kind(with);if(wanted!=PAD_INPUT_KEYBOARD)with=wanted;}   /* the launcher's choice of icons */
    if(u!=at_scale||language!=at_language||key!=at_key||with!=at_device) {
        at_device=with;at_scale=u;at_language=language;at_key=key;
        const auto& text=t::texts[language];
        const bool right=language==9;   /* Arabic */
        FontFamily segoe(L"Segoe UI");Font head(&segoe,15.f,FontStyleBold,UnitPixel),body(&segoe,15.f,FontStyleRegular,UnitPixel);
        const int rows[6]={t::CAMERA_FLY,t::CAMERA_SLOW,t::CAMERA_TURN,t::CAMERA_ZOOM,t::CAMERA_HIDE,t::CAMERA_EXIT};
        float widest=0;
        {Bitmap one(1,1,PixelFormat32bppARGB);Graphics m(&one);RectF r;
         for(int id:rows){m.MeasureString(text[id],-1,&body,PointF(0,0),&r);widest=std::max(widest,r.Width);}
         m.MeasureString(text[t::CAMERA],-1,&head,PointF(0,0),&r);widest=std::max(widest,r.Width-112.f);}
        const float w=16+112+12+widest+14,h=40+6*34+8;
        bw=std::ceil(w*u);bh=std::ceil(h*u);
        Bitmap image(int(bw),int(bh),PixelFormat32bppARGB);
        Graphics g(&image);g.Clear(Color(0,0,0,0));g.ScaleTransform(u,u);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        GraphicsPath plate;cv_keycap::rounded(plate,.5f,.5f,w-1,h-1,7);
        SolidBrush back(Color(206,14,12,14)),ink(Color(255,236,228,218)),title(Color(255,196,168,118)),red(Color(255,214,8,46));
        g.FillPath(&back,&plate);Pen rim(Color(150,120,96,72),1);g.DrawPath(&rim,&plate);
        StringFormat f;f.SetLineAlignment(StringAlignmentCenter);f.SetFormatFlags(StringFormatFlagsNoWrap|(right?StringFormatFlagsDirectionRightToLeft:0));
        g.FillRectangle(&red,14.f,13.f,3.f,16.f);
        g.DrawString(text[t::CAMERA],-1,&head,RectF(22,6,w-34,30),&f,&title);
        Pen line(Color(90,196,168,118),1);g.DrawLine(&line,14.f,37.f,w-14,37.f);
        float y=43;
        for(int i=0;i<6;i++,y+=34) {
            if(with) {   /* a controller: its sticks, the d-pad up and down, circle / B / A */
                const int layout=cv_port_ui::glyph_layout(with);
                if(i==0||i==2)stick_art(g,55,y+2,28,i==0?L"L":L"R");
                else if(i==1)cv_port_glyphs::btn_glyph(g,layout,PB_L2,55,y+2,28);
                else if(i==3){cv_port_glyphs::btn_glyph(g,layout,PB_UP,39,y+2,28);cv_port_glyphs::btn_glyph(g,layout,PB_DOWN,70,y+2,28);}
                else cv_port_glyphs::btn_glyph(g,layout,i==4?PB_NORTH:PB_EAST,55,y+2,28);
            }
            else if(i==0){const wchar_t* k[4]={L"W",L"A",L"S",L"D"};for(int n=0;n<4;n++)cv_keycap::draw(g,k[n],16.f+27*n,y+4,25,25);}
            else if(i==2)mouse_art(g,58,y+3,false);
            else if(i==3)mouse_art(g,58,y+3,true);
            else {const std::wstring name=i==1?std::wstring(L"Shift"):cv_key_cap_label(i==4?int('H'):key);const float cap=std::min(104.f,std::max(27.f,13.f+9.f*name.size()));cv_keycap::draw(g,name,16+(107-cap)/2,y+3,cap,27);}
            g.DrawString(text[rows[i]],-1,&body,RectF(140,y,w-150,32),&f,&ink);
        }
        cv_ui_raster::raster(image,box,9000);
    }
    const float x=float(width)-bw-std::round(24*u),y=std::round((float(height)-bh)*.5f);
    for(auto q:box){q.x+=x;q.y+=y;if(alpha<255)q.corner_a=uint32_t(alpha)*0x01010101u;out.push_back(q);}
}
}
