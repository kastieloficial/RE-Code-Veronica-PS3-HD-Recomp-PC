#include "cv_recomp_screen.h"
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <thread>
namespace cv_recomp_screen {
using namespace cv_recomp_ui;
namespace {
struct Image {std::vector<uint32_t> rgba;int w=0,h=0;uint64_t generation=0;unsigned epoch=0;bool photo=false;std::wstring file;};
using ImagePtr=std::shared_ptr<const Image>;
struct Button {int lang=0,kind=0;std::wstring label;bool hover=false;int w=0,h=0;bool operator==(const Button&) const=default;};
enum {NOTHING,MENU,BUTTON};
// Made once and never destroyed: the worker may still wait on it while the program ends.
struct State {
    std::mutex lock;std::condition_variable wake;
    View view;int w=0,h=0;std::wstring asked;unsigned epoch=0;bool want_menu=false,want_button=false,drop=false;Button want;
    ImagePtr menu,button;int show=NOTHING;uint64_t generation=0;
};
State& state(){static State* s=new State;return *s;}
uint32_t rgba(uint32_t c){   // premultiplied ARGB -> straight RGBA bytes
    const uint32_t a=c>>24;if(a==255)return (c&0xFF00FF00u)|((c>>16)&255u)|((c&255u)<<16);
    if(!a)return 0;
    auto up=[&](uint32_t v){return (std::min)(255u,(v*255u+a/2)/a);};
    return (a<<24)|(up(c&255u)<<16)|(up((c>>8)&255u)<<8)|up((c>>16)&255u);
}
void worker(){
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput in;Gdiplus::GdiplusStartup(&token,&in,nullptr);cv_port_ui::fonts_available();
    static const bool timing=[]{const char* e=std::getenv("CV_RECOMP_UI_TIMES");return e&&*e=='1';}();
    LARGE_INTEGER f;QueryPerformanceFrequency(&f);auto now=[&]{LARGE_INTEGER t;QueryPerformanceCounter(&t);return double(t.QuadPart)*1000/double(f.QuadPart);};
    State& s=state();Painter painter;
    for(;;){
        View v;int w=0,h=0;unsigned epoch=0;bool menu=false,drop=false;Button b;bool button=false;ImagePtr last;
        {
            std::unique_lock<std::mutex> l(s.lock);s.wake.wait(l,[&]{return s.want_menu||s.want_button||s.drop;});
            drop=s.drop;s.drop=false;menu=s.want_menu;s.want_menu=false;button=s.want_button;s.want_button=false;
            if(menu){v=s.view;w=s.w;h=s.h;epoch=s.epoch;last=s.menu;}
            if(button)b=s.want;
        }
        if(drop&&!menu)painter.release();
        const double t0=timing?now():0;
        if(menu){
            std::vector<RECT> dirty;const bool changed=painter.paint(v,w,h,dirty);
            if(changed||!last||last->epoch!=epoch){
                auto made=std::make_shared<Image>();made->w=w;made->h=h;made->epoch=epoch;made->photo=painter.photo_shown();made->file=v.photo;
                if(!last||last->w!=w||last->h!=h||last->epoch!=epoch)dirty.assign(1,RECT{0,0,w,h});
                const auto& px=painter.pixels();
                if(dirty.size()==1&&dirty[0].right-dirty[0].left==w&&dirty[0].bottom-dirty[0].top==h)made->rgba.resize(px.size());else made->rgba=last->rgba;
                for(const RECT& r:dirty)for(LONG y=r.top;y<r.bottom;y++){const uint32_t* a=px.data()+size_t(y)*w;uint32_t* o=made->rgba.data()+size_t(y)*w;for(LONG x=r.left;x<r.right;x++)o[x]=rgba(a[x]);}
                {std::lock_guard<std::mutex> l(s.lock);if(epoch==s.epoch){made->generation=++s.generation;s.menu=std::move(made);}}
                if(timing)std::fprintf(stderr,"[recomp-ui] menu %dx%d: %.1f ms, %zu piece(s)\n",w,h,now()-t0,dirty.size());
            }
            last.reset();
        }
        if(button){
            auto made=std::make_shared<Image>();made->w=b.w;made->h=b.h;std::vector<uint32_t> px(size_t(b.w)*b.h);
            {Gdiplus::Bitmap to(b.w,b.h,b.w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(px.data()));Gdiplus::Graphics g(&to);g.ScaleTransform(b.w/BW,b.h/BH);draw_button(g,b.lang,b.kind,b.label,b.hover);}
            made->rgba.resize(px.size());for(size_t i=0;i<px.size();i++)made->rgba[i]=rgba(px[i]);
            {std::lock_guard<std::mutex> l(s.lock);made->generation=++s.generation;s.button=std::move(made);}
            if(timing)std::fprintf(stderr,"[recomp-ui] button: %.1f ms\n",now()-t0);
        }
    }
}
void start(){static const bool once=[]{std::thread(worker).detach();return true;}();(void)once;}
bool client(HWND game,int& w,int& h){RECT r{};if(!game||!GetClientRect(game,&r)||r.right<64||r.bottom<64)return false;w=int(r.right);h=int(r.bottom);return true;}
float shown(int cw,int ch){return (std::min)(ch/1080.f,cw/(W+30));}          // the menu's size on screen: a narrow window shrinks it
float scale(int cw,int ch){return std::clamp(shown(cw,ch),.5f,2.f);}          // painted at the window's own pixels, up to 4K
}
void open(){State& s=state();std::lock_guard<std::mutex> l(s.lock);s.epoch++;s.asked.clear();s.menu.reset();s.show=NOTHING;}
void close(){
    State& s=state();{std::lock_guard<std::mutex> l(s.lock);s.epoch++;s.asked.clear();s.menu.reset();s.button.reset();s.want=Button{};s.want_menu=false;s.show=NOTHING;s.drop=true;}s.wake.notify_one();
}
void menu(const View& v,HWND game){
    start();State& s=state();int cw=0,ch=0;if(!client(game,cw,ch))return;
    const float k=scale(cw,ch);const int w=int(std::lround(W*k)),h=int(std::lround(H*k));const std::wstring sign=signature(v);
    {std::lock_guard<std::mutex> l(s.lock);if(s.asked==sign&&s.w==w&&s.h==h)return;s.asked=sign;s.view=v;s.w=w;s.h=h;s.want_menu=true;}
    s.wake.notify_one();
}
void button(int lang,int kind,const std::wstring& label,bool hover,HWND game){
    start();State& s=state();int cw=0,ch=0;if(!client(game,cw,ch))return;
    const float k=148.f*(std::min)(ch,2160)/480.f/BW;Button b{lang,cv_port_ui::normalize_kind(kind),label,hover,(std::max)(1,int(std::lround(BW*k))),(std::max)(1,int(std::lround(BH*k)))};
    {std::lock_guard<std::mutex> l(s.lock);if(s.want==b)return;s.want=std::move(b);s.want_button=true;}
    s.wake.notify_one();
}
rsx_ui_quad menu_quad(HWND game,uint32_t before){
    State& s=state();std::lock_guard<std::mutex> l(s.lock);s.show=MENU;rsx_ui_quad q{20,38,600,404,RSX_UI_PICTURE,before};int cw=0,ch=0;
    if(client(game,cw,ch)){   // whole pixels, so the letters stay sharp
        const float u=480.f/ch,k=shown(cw,ch),w=std::lround(W*k)*u,h=std::lround(H*k)*u;
        const float left=std::floor((cw-std::lround(W*k))/2.f),top=std::floor((ch-std::lround(H*k))/2.f);
        q.x=320.f+(left-cw*.5f)*u;q.y=top*u;q.w=w;q.h=h;
    }
    return q;
}
rsx_ui_quad button_quad(float x,float y,float w,float h){State& s=state();std::lock_guard<std::mutex> l(s.lock);s.show=BUTTON;return {x,y,w,h,RSX_UI_PICTURE,1};}
Photo photo(){
    State& s=state();std::lock_guard<std::mutex> l(s.lock);
    if(!s.menu||s.menu->file!=s.view.photo)return Photo::WAIT;
    return s.menu->photo?Photo::SHOWN:Photo::NONE;
}
}
// The renderer's side (g_rsx_ui_picture_hook): the picture stays alive until the next call.
extern "C" int cv_recomp_picture(const uint32_t** rgba,uint32_t* w,uint32_t* h,uint64_t* generation){
    using namespace cv_recomp_screen;static ImagePtr& held=*new ImagePtr;State& s=state();
    {std::lock_guard<std::mutex> l(s.lock);if(!rgba){held.reset();return 0;}held=s.show==MENU?s.menu:s.show==BUTTON?s.button:nullptr;}
    if(!held||!held->generation)return 0;
    *rgba=held->rgba.data();*w=uint32_t(held->w);*h=uint32_t(held->h);*generation=held->generation;return 1;
}
