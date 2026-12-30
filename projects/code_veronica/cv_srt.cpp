/* Original native SRT layout. Item art is read from the selected game copy;
 * it is never bundled with the port. */
#include "cv_srt.h"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <tuple>
#include <cstdlib>
#include <cstdio>
#include <mutex>
#include <condition_variable>
#include <thread>
#include "cv_srt_text.h"
#include "cv_srt_layout.h"
#include "cv_srt_icons.h"
#include "cv_srt_i18n.h"
#pragma comment(lib,"gdiplus.lib")
using namespace Gdiplus;
namespace {
struct Config {
    bool enabled=false,name=true,health=true,time=true,lrt=false,stats=true,hits=false,inventory=false,inventory_below=false,window=false,border=true;
    bool free=true,separate=true;
    int inventory_scale=100,main_x=0,main_y=0,inv_x=1000,inv_y=0;
    cv_srt_i18n::Language lang=cv_srt_i18n::EN;
    int enemies=3,scale=100,corner=0,opacity=70,boss_bar=0;   // boss_bar: 0 in the panel, 1 top centre, 2 bottom centre
    std::wstring credit=L"by Kastiel",game_root;
    std::array<std::wstring,18> words={L"Health",L"Game time",L"Saves",L"Retries",L"Enemies",L"Inventory",L"Equipped",L"Fine",L"Caution",L"Danger",L"Poison",L"Gas",L"Dead",L"Waiting for a game",L"Empty",L"Boss",L"Phase",L"LRT time"};
    bool operator==(const Config&) const=default;
};
SRWLOCK config_lock=SRWLOCK_INIT;Config config;uint64_t generation=0;
std::atomic<void(*)(void)> position_notify{nullptr};bool positions_pending=false;
int env_int(const char* key,int fallback) {const char* e=std::getenv(key);return e&&*e?std::atoi(e):fallback;}
std::wstring utf8(const char* s) {
    if(!s)return L"";const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,nullptr,0);
    if(n<=1)return L"";std::wstring w(size_t(n),0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,w.data(),n);w.pop_back();return w;
}
const wchar_t* character_name(int id) {
    static const wchar_t* names[]={L"CLAIRE REDFIELD",L"CHRIS REDFIELD",L"STEVE BURNSIDE",L"ALBERT WESKER"};
    return id>=0&&id<4?names[id]:L"—";
}
std::wstring number(int n) {return std::to_wstring(n);}
using cv_srt_text::upper;
struct Tile {int index,slot,wide;};
// Entry 0 is the fixed slot (lighter, lockpick...): drawn on its own above
// the equipped weapon, never in the grid.
std::vector<Tile> tiles(const cv_srt_state& state) {
    std::vector<Tile> out;int last=1;for(int i=1;i<CV_SRT_INVENTORY_SIZE;i++)if(state.inventory[i].id)last=i;
    int slot=0;
    for(int i=1;i<CV_SRT_INVENTORY_SIZE && slot<12;i++) {
        if(i>last&&slot>=10)break;
        const int wide=state.inventory[i].wide?2:1;if(wide==2&&(slot&1))slot++;
        if(slot+wide>12)break;out.push_back({i,slot,wide});slot+=wide;
    }
    return out;
}
struct ItemImages {
    cv_srt_icons::Library library;
    std::wstring root;
    std::map<int,std::unique_ptr<Bitmap>> images;
    void load(const std::wstring& selected) {
        if(root!=selected) {root=selected;images.clear();}
        library.load(selected);
    }
    Bitmap* get(int id) {
        auto cached=images.find(id);if(cached!=images.end())return cached->second.get();
        const auto* icon=library.get(id);if(!icon)return nullptr;
        auto image=std::make_unique<Bitmap>(icon->width,icon->height,PixelFormat32bppARGB);
        Rect rect(0,0,icon->width,icon->height);BitmapData data{};
        if(image->LockBits(&rect,ImageLockModeWrite,PixelFormat32bppARGB,&data)!=Ok)return nullptr;
        for(int y=0;y<icon->height;y++)std::memcpy(static_cast<uint8_t*>(data.Scan0)+y*data.Stride,icon->argb.data()+y*icon->width,icon->width*4);
        image->UnlockBits(&data);
        return images.emplace(id,std::move(image)).first->second.get();
    }
} item_images;
// An image embedded from launcher_art/ (RCDATA named after the file).
// Missing or unreadable: nullptr, remembered, and the layout goes without.
Bitmap* resource_image(const wchar_t* name) {
    static std::map<std::wstring,std::unique_ptr<Bitmap>> cache;
    auto found=cache.find(name);if(found!=cache.end())return found->second.get();
    auto& image=cache[name];
    const HMODULE module=GetModuleHandleW(nullptr);const HRSRC resource=FindResourceW(module,name,MAKEINTRESOURCEW(10));
    if(!resource)return nullptr;const DWORD size=SizeofResource(module,resource);
    const void* data=LockResource(LoadResource(module,resource));if(!data||!size||size>4*1024*1024)return nullptr;
    HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,size);if(!block)return nullptr;
    void* bytes=GlobalLock(block);if(!bytes) {GlobalFree(block);return nullptr;}
    std::memcpy(bytes,data,size);GlobalUnlock(block);
    IStream* stream=nullptr;if(CreateStreamOnHGlobal(block,TRUE,&stream)!=S_OK) {GlobalFree(block);return nullptr;}
    {
        Bitmap source(stream);const UINT w=source.GetWidth(),h=source.GetHeight();
        if(source.GetLastStatus()==Ok&&w&&h&&w<=4096&&h<=4096)image.reset(source.Clone(0,0,int(w),int(h),PixelFormat32bppARGB));
    }
    stream->Release();
    return image.get();
}
// A square photo (portraits, enemies).
Bitmap* art(const wchar_t* name) {
    Bitmap* image=resource_image(name);
    return image&&image->GetWidth()==image->GetHeight()&&image->GetWidth()<=512?image:nullptr;
}
Bitmap* portrait(int character) {
    const wchar_t* names[]={L"SRT_CLAIRE",L"SRT_CHRIS",L"SRT_STEVE",L"SRT_WESKER"};
    return character>=0&&character<4?art(names[character]):nullptr;
}
// Bosses, by enemy type: their photo (launcher_art/srt_boss_<name>.png) and,
// for Alexia, the phase. 21 is the small Albinoid, 22 the boss. The Anatomist
// zombie (26, 200 HP) is a sub-boss, shown and configured as the bosses.
struct Boss {int type;const wchar_t* photo;int phase;};
const Boss* boss(int type) {
    static const Boss bosses[]={{2,L"SRT_BOSS_GULP_WORM",0},{12,L"SRT_BOSS_ALEXIA",1},{13,L"SRT_BOSS_ALEXIA",2},
        {14,L"SRT_BOSS_ALEXIA",3},{15,L"SRT_BOSS_NOSFERATU",0},{17,L"SRT_BOSS_STEVE",0},{19,L"SRT_BOSS_TYRANT",0},
        {22,L"SRT_BOSS_ALBINOID",0},{23,L"SRT_BOSS_GIANT_SPIDER",0},{26,L"SRT_BOSS_ANATOMIST",0}};
    for(const auto& b:bosses)if(b.type==type)return &b;
    return nullptr;
}
// The small photo beside an ordinary enemy (launcher_art/srt_enemy_<name>.png).
Bitmap* enemy_photo(int type) {
    switch(type) {
    case 1:return art(L"SRT_ENEMY_ZOMBIE");case 3:return art(L"SRT_ENEMY_SPIDER");case 4:return art(L"SRT_ENEMY_DOG");
    case 5:return art(L"SRT_ENEMY_HUNTER");case 6:return art(L"SRT_ENEMY_MOTH");case 7:return art(L"SRT_ENEMY_BAT");
    case 9:return art(L"SRT_ENEMY_BANDERSNATCH");case 21:return art(L"SRT_ENEMY_ALBINOID");
    case 29:return art(L"SRT_ENEMY_TENTACLE");case 30:return art(L"SRT_ENEMY_ALEXIA_BABY");default:return nullptr;
    }
}
Bitmap* boss_photo(const Boss& b) {
    if(b.phase) {wchar_t name[48];swprintf(name,48,L"%s_%d",b.photo,b.phase);if(Bitmap* own=art(name))return own;}
    return art(b.photo);
}
// ---- The boss bar's art ----------------------------------------------------
// Per-boss frames (launcher_art/srt_bossbar[_<boss>][_small]_frame.png) plus
// shared life textures (srt_bossbar[_small]_fill/empty.png). Sizes are in the
// drawing's pixels; the channel is the rectangle the life fills.
struct BarArt {const wchar_t *frame,*fill,*empty;float w,h,cx,cy,cw,ch,gem_y,center_top;};
const BarArt& boss_wide_art(int type) {
    static const BarArt albinoid    {L"SRT_BOSSBAR_ALBINOID_FRAME",    L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,254,118,109,1124,73,72,13};
    static const BarArt alexia1     {L"SRT_BOSSBAR_ALEXIA1_FRAME",     L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,250,168,111,1024,64,72,3};
    static const BarArt alexia3     {L"SRT_BOSSBAR_ALEXIA3_FRAME",     L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,245,190,129, 980,64,92,30};
    static const BarArt anatomist   {L"SRT_BOSSBAR_ANATOMIST_FRAME",   L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,242,118,103,1124,69,52,18};
    static const BarArt nosferatu   {L"SRT_BOSSBAR_NOSFERATU_FRAME",   L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,225,128,116,1104,64,72,3};
    static const BarArt steve       {L"SRT_BOSSBAR_STEVE_FRAME",       L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,320,224,175, 912,63,142,96};
    static const BarArt tyrant      {L"SRT_BOSSBAR_TYRANT_FRAME",      L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,230,150, 77,1060,68,44,3};
    static const BarArt gulp_worm   {L"SRT_BOSSBAR_GULP_WORM_FRAME",   L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,210,136, 93,1088,68,68,27};
    static const BarArt giant_spider{L"SRT_BOSSBAR_GIANT_SPIDER_FRAME",L"SRT_BOSSBAR_FILL",L"SRT_BOSSBAR_EMPTY",1360,292,198,114, 964,67,72,15};
    switch(type) {
    case 2:  return gulp_worm;
    case 12: return alexia1;
    case 13: return alexia3;
    case 14: return alexia3;
    case 15: return nosferatu;
    case 17: return steve;
    case 19: return tyrant;
    case 22: return albinoid;
    case 23: return giant_spider;
    case 26: return anatomist;
    default: return alexia3;
    }
}
const BarArt& boss_small_art(int type) {
    static const BarArt albinoid    {L"SRT_BOSSBAR_ALBINOID_SMALL_FRAME",    L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,168, 80, 72,560,48,48,9};
    static const BarArt alexia1     {L"SRT_BOSSBAR_ALEXIA1_SMALL_FRAME",     L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,190,127, 84,466,48,55,3};
    static const BarArt alexia3     {L"SRT_BOSSBAR_ALEXIA3_SMALL_FRAME",     L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,180,144, 98,432,49,70,22};
    static const BarArt anatomist   {L"SRT_BOSSBAR_ANATOMIST_SMALL_FRAME",   L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,187, 87, 80,546,54,40,14};
    static const BarArt nosferatu   {L"SRT_BOSSBAR_NOSFERATU_SMALL_FRAME",   L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,172, 98, 88,524,49,55,3};
    static const BarArt steve       {L"SRT_BOSSBAR_STEVE_SMALL_FRAME",       L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,243,170,133,380,48,108,72};
    static const BarArt tyrant      {L"SRT_BOSSBAR_TYRANT_SMALL_FRAME",      L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,179,117, 60,486,53,35,3};
    static const BarArt gulp_worm   {L"SRT_BOSSBAR_GULP_WORM_SMALL_FRAME",   L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,165,107, 73,506,54,54,21};
    static const BarArt giant_spider{L"SRT_BOSSBAR_GIANT_SPIDER_SMALL_FRAME",L"SRT_BOSSBAR_SMALL_FILL",L"SRT_BOSSBAR_SMALL_EMPTY",720,214,146, 84,428,50,54,11};
    switch(type) {
    case 2:  return gulp_worm;
    case 12: return alexia1;
    case 13: return alexia3;
    case 14: return alexia3;
    case 15: return nosferatu;
    case 17: return steve;
    case 19: return tyrant;
    case 22: return albinoid;
    case 23: return giant_spider;
    case 26: return anatomist;
    default: return alexia3;
    }
}
float art_height(const BarArt& art,float width) {return width*art.h/art.w;}
// Active boss bar designs only, resized to the exact pixels they cover on
// screen and packed into one atlas, plus a tiny 32x32 soft radial glow sprite.
struct AtlasRect {int x=0,y=0,w=0,h=0;};
struct BarImages {AtlasRect frame,fill,empty;int cx=0,cy=0,gem_y=0;bool ok=false;};
std::atomic<uint64_t> atlas_gens{0};
struct Atlas {
    std::vector<uint32_t> rgba;uint32_t w=1,h=1;uint64_t gen=0;
    int small_w=-1,wide_w=-1,wide_type=-1;
    std::vector<int> small_types;
    std::map<int,BarImages> compact;
    BarImages wide;
    AtlasRect glow{};
    const BarImages* find_small(int type) const {auto it=compact.find(type);return it!=compact.end()&&it->second.ok?&it->second:nullptr;}
};thread_local Atlas atlas;
void prepare_atlas(int small_w,int wide_w,const std::vector<int>& small_types,int wide_type) {
    if(atlas.small_w==small_w&&atlas.wide_w==wide_w&&atlas.small_types==small_types&&atlas.wide_type==wide_type)return;
    atlas.small_w=small_w;atlas.wide_w=wide_w;atlas.small_types=small_types;atlas.wide_type=wide_type;
    atlas.compact.clear();atlas.wide={};atlas.glow={};
    struct Piece {Bitmap* source;int w,h;AtlasRect* at;};std::vector<Piece> pieces;
    auto plan=[&](const BarArt& art,const BarArt& fallback,int width,BarImages& out) {
        if(width<8)return;
        const BarArt* use=&art;
        Bitmap *frame=resource_image(use->frame);
        if(!frame&&use!=&fallback) {use=&fallback;frame=resource_image(use->frame);}
        Bitmap *fill=resource_image(use->fill),*empty=resource_image(use->empty);
        if(!frame||!fill||!empty)return;
        const float s=width/use->w;
        out.cx=int(std::lround(use->cx*s));out.cy=int(std::lround(use->cy*s));
        out.gem_y=int(std::lround(use->gem_y*s));
        const int cw=std::max(1,int(std::lround((use->cx+use->cw)*s))-out.cx),ch=std::max(1,int(std::lround((use->cy+use->ch)*s))-out.cy);
        pieces.push_back({frame,width,std::max(1,int(std::lround(use->h*s))),&out.frame});
        pieces.push_back({fill,cw,ch,&out.fill});pieces.push_back({empty,cw,ch,&out.empty});out.ok=true;
    };
    for(int t:small_types)plan(boss_small_art(t),boss_small_art(14),small_w,atlas.compact[t]);
    if(wide_w>=8&&wide_type>=0)plan(boss_wide_art(wide_type),boss_wide_art(14),wide_w,atlas.wide);
    int w=1,h=0;for(auto& p:pieces) {*p.at={0,h,p.w,p.h};w=std::max(w,p.w);h+=p.h+2;}
    if(!pieces.empty()) {atlas.glow={0,h,32,32};w=std::max(w,32);h+=34;}
    atlas.w=uint32_t(w);atlas.h=uint32_t(std::max(1,h));atlas.rgba.assign(size_t(atlas.w)*atlas.h,0);atlas.gen=++atlas_gens;
    for(const auto& p:pieces) {
        Bitmap out(p.w,p.h,PixelFormat32bppARGB);
        {
            Graphics g(&out);g.Clear(Color(0,0,0,0));g.SetCompositingMode(CompositingModeSourceCopy);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);g.SetPixelOffsetMode(PixelOffsetModeHalf);
            ImageAttributes edges;edges.SetWrapMode(WrapModeTileFlipXY);   // no dark rim at the edges
            g.DrawImage(p.source,Rect(0,0,p.w,p.h),0,0,int(p.source->GetWidth()),int(p.source->GetHeight()),UnitPixel,&edges);
        }
        BitmapData d{};Rect r(0,0,p.w,p.h);
        if(out.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&d)!=Ok)continue;
        for(int y=0;y<p.h;y++) {
            const auto* row=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(d.Scan0)+y*d.Stride);
            uint32_t* to=atlas.rgba.data()+size_t(p.at->y+y)*atlas.w+p.at->x;
            for(int x=0;x<p.w;x++) {const uint32_t v=row[x];to[x]=(v&0xff00ff00u)|(v>>16&255)|(v&255)<<16;}   // BGRA -> RGBA
        }
        out.UnlockBits(&d);
    }
    // Synthesize the 32x32 soft circular radial glow (white RGB, smooth Gaussian alpha -> 0 at edge).
    if(atlas.glow.w==32) {
        for(int y=0;y<32;y++) {
            uint32_t* to=atlas.rgba.data()+size_t(atlas.glow.y+y)*atlas.w+atlas.glow.x;
            const float dy=(y+0.5f-16.f)/14.5f;
            for(int x=0;x<32;x++) {
                const float dx=(x+0.5f-16.f)/14.5f;
                const float d2=dx*dx+dy*dy;
                if(d2>=1.f){to[x]=0;continue;}
                const float fall=(1.f-d2);
                const float g=std::exp(-d2*3.4f)*fall*fall;
                const uint32_t a=uint32_t(std::clamp(std::lround(255.f*g),0l,255l));
                to[x]=(a<<24)|0x00ffffffu;
            }
        }
    }
}
struct Canvas {
    cv_srt_i18n::Language lang;
    bool mute=false;   // follow the layout, paint nothing
    float scale,opacity;Bitmap bitmap;Graphics g;Color cream{255,216,207,192},dim{255,149,142,134},red{255,163,51,44},gold{255,201,162,74};
    Canvas(int w,int h,float scale,int background_opacity,cv_srt_i18n::Language language):lang(language),scale(scale),opacity(background_opacity/100.f),bitmap(int(std::ceil(w*scale)),int(std::ceil(h*scale)),PixelFormat32bppARGB),g(&bitmap) {g.Clear(Color(0,0,0,0));g.ScaleTransform(scale,scale);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);}
    void box(float x,float y,float w,float h,Color color) {if(mute)return;SolidBrush b(color);g.FillRectangle(&b,x,y,w,h);}
    void background(float x,float y,float w,float h,Color color) {box(x,y,w,h,Color(BYTE(std::lround(color.GetA()*opacity)),color.GetR(),color.GetG(),color.GetB()));}
    void line(float x,float y,float x2,float y2,Color c,float size=1) {if(mute)return;Pen p(c,size);g.DrawLine(&p,x,y,x2,y2);}
    void text(const std::wstring& value,float x,float y,float w,float size,Color c,bool bold=false,bool right=false,bool serif=false,float h=30,bool wrap=false,bool ellipsis=true,bool centred=false,bool shrink_to_fit=false) {
        if(mute)return;
        // Resolve text at 2x into a cached, native-pixel tile. Only the text is
        // supersampled: the panel, game and per-frame ECG keep their own cost.
        using Key=std::tuple<std::wstring,std::wstring,int,int,int,int,uint32_t>;
        static std::map<Key,std::unique_ptr<Bitmap>> cache;static size_t bytes=0;
        const int pw=std::max(1,int(std::ceil(w*scale))),ph=std::max(1,int(std::ceil(h*scale)));
        const bool rtl=cv_srt_i18n::rtl_text(value);
        bool has_digit=false,only_num=true;
        for(wchar_t ch:value) {
            if(ch>=L'0'&&ch<=L'9')has_digit=true;
            else if(ch!=L' '&&ch!=L'/'&&ch!=L':'&&ch!=L'%'&&ch!=L'.'&&ch!=L','&&ch!=L'-'&&ch!=L'+'&&ch!=L'\u2014')only_num=false;
        }
        const bool is_num=has_digit&&only_num;
        std::wstring face=is_num?L"Bahnschrift SemiBold":(serif?L"Georgia":cv_srt_i18n::font_face(lang,bold));
        const int fstyle=(is_num||bold||serif)?FontStyleBold:FontStyleRegular;
        const int flags=(bold?1:0)|(right?2:0)|(serif?4:0)|(wrap?8:0)|(ellipsis?16:0)|(rtl?32:0)|(centred?64:0)|(shrink_to_fit?128:0)|(is_num?256:0);
        Key key{value,face,pw,ph,int(std::lround(size*scale*64)),flags,c.GetValue()};
        auto found=cache.find(key);
        if(found==cache.end()) {
            const size_t cost=size_t(pw)*size_t(ph)*4;
            if(cache.size()>=96||bytes+cost>12*1024*1024) {cache.clear();bytes=0;}
            Bitmap high(pw*2,ph*2,PixelFormat32bppPARGB);Graphics hg(&high);
            hg.Clear(Color(0,0,0,0));hg.ScaleTransform(2,2);
            hg.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            FontFamily family(face.c_str());
            if(family.GetLastStatus()!=Ok)face=L"Segoe UI";
            FontFamily resolved(face.c_str());
            float fitted_size=size*scale;
            if(shrink_to_fit&&!value.empty()) {
                // Use the same family and GDI+ metrics as the cached tile.
                // Keep room for the shadow/halo at either edge of the slot.
                const float available=std::max(1.f,float(pw)-3.f);
                for(int pass=0;pass<3;pass++) {
                    Font probe(&resolved,fitted_size,fstyle,UnitPixel);
                    RectF bounds;hg.MeasureString(value.c_str(),-1,&probe,PointF(0,0),&bounds);
                    if(bounds.Width<=available||bounds.Width<=0)break;
                    fitted_size*=available/bounds.Width;
                }
            }
            Font font(&resolved,fitted_size,fstyle,UnitPixel);
            StringFormat format;format.SetLineAlignment(StringAlignmentCenter);
            // Under RTL, Near is the right edge: swap so Arabic keeps the same layout slots.
            format.SetAlignment(centred?StringAlignmentCenter:right!=rtl?StringAlignmentFar:StringAlignmentNear);
            format.SetTrimming(ellipsis?(wrap?StringTrimmingEllipsisWord:StringTrimmingEllipsisCharacter):StringTrimmingNone);format.SetFormatFlags((wrap?StringFormatFlagsLineLimit:StringFormatFlagsNoWrap)|(rtl?StringFormatFlagsDirectionRightToLeft:0));
            SolidBrush halo(Color(105,0,0,0)),shadow(Color(210,0,0,0)),ink(c);
            const float offsets[][2]={{-.65f,0},{.65f,0},{0,-.65f},{0,.65f}};
            for(const auto& d:offsets)hg.DrawString(value.c_str(),-1,&font,RectF(d[0],d[1],float(pw),float(ph)),&format,&halo);
            hg.DrawString(value.c_str(),-1,&font,RectF(1,1,float(pw),float(ph)),&format,&shadow);
            hg.DrawString(value.c_str(),-1,&font,RectF(0,0,float(pw),float(ph)),&format,&ink);
            hg.Flush(FlushIntentionSync);
            auto tile=std::make_unique<Bitmap>(pw,ph,PixelFormat32bppPARGB);
            {
                Graphics resolve(tile.get());resolve.SetCompositingMode(CompositingModeSourceCopy);
                resolve.SetInterpolationMode(InterpolationModeHighQualityBicubic);resolve.SetPixelOffsetMode(PixelOffsetModeHalf);
                resolve.DrawImage(&high,Rect(0,0,pw,ph),0,0,pw*2,ph*2,UnitPixel);
            }
            bytes+=cost;found=cache.emplace(std::move(key),std::move(tile)).first;
        }
        // Snap to physical pixels, including the inventory column transform.
        Matrix transform;g.GetTransform(&transform);PointF position(x,y);transform.TransformPoints(&position,1);
        const GraphicsState saved=g.Save();g.ResetTransform();
        g.DrawImage(found->second.get(),int(std::lround(position.X)),int(std::lround(position.Y)),pw,ph);
        g.Restore(saved);
    }
    bool character(int id,float x,float y) {
        Bitmap* image=portrait(id);if(!image)return false;
        photo(image,x,y,24,Color(200,0,0,0));
        return true;
    }
    // Every distinct pixel of a photo becomes a quad, so above ~44 screen
    // pixels the photo is resolved at 44x44 and enlarged in blocks: its cost
    // stays near 2000 quads at 4K and 200%, instead of tens of thousands.
    void photo(Bitmap* image,float x,float y,float size,Color frame) {
        if(mute)return;
        box(x-1,y-1,size+2,size+2,frame);
        const int detail=44;const GraphicsState saved=g.Save();g.SetPixelOffsetMode(PixelOffsetModeHalf);
        if(size*scale<=detail) {
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(image,RectF(x,y,size,size),0,0,REAL(image->GetWidth()),REAL(image->GetHeight()),UnitPixel);
        } else {
            Bitmap reduced(detail,detail,PixelFormat32bppARGB);
            {Graphics sg(&reduced);sg.SetInterpolationMode(InterpolationModeHighQualityBicubic);sg.SetPixelOffsetMode(PixelOffsetModeHalf);
             sg.DrawImage(image,Rect(0,0,detail,detail),0,0,int(image->GetWidth()),int(image->GetHeight()),UnitPixel);}
            g.SetInterpolationMode(InterpolationModeNearestNeighbor);
            g.DrawImage(&reduced,RectF(x,y,size,size),0,0,REAL(detail),REAL(detail),UnitPixel);
        }
        g.Restore(saved);
        // The half-pixel offset moves the photo half a pixel up and left; the
        // frame, drawn over it around where it really lands, is equally thick
        // on all four sides.
        const float b=1.5f,o=.5f/scale,px=x-o,py=y-o;
        box(px-b,py-b,size+2*b,b,frame);box(px-b,py+size,size+2*b,b,frame);
        box(px-b,py,b,size,frame);box(px+size,py,b,size,frame);
    }
    void diamond(float cx,float cy,float r,Color c,bool filled) {
        const PointF p[]={PointF(cx,cy-r),PointF(cx+r,cy),PointF(cx,cy+r),PointF(cx-r,cy)};
        if(filled) {SolidBrush b(c);g.FillPolygon(&b,p,4);} else {Pen pen(c,1);g.DrawPolygon(&pen,p,4);}
    }
    bool icon(int id,float x,float y,float w,float h) {
        if(mute)return true;
        Bitmap* image=item_images.get(id);if(!image)return false;
        const float fit=std::min(w/image->GetWidth(),h/image->GetHeight());
        const float iw=image->GetWidth()*fit,ih=image->GetHeight()*fit;
        const RectF target(x+(w-iw)*.5f,y+(h-ih)*.5f,iw,ih);
        const GraphicsState saved=g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);g.SetPixelOffsetMode(PixelOffsetModeHalf);
        // Shadow follows the icon's alpha, keeping holes and the keyed background clear.
        ColorMatrix matrix={};matrix.m[3][3]=.7f;matrix.m[4][4]=1;
        ImageAttributes shadow;shadow.SetColorMatrix(&matrix);
        g.DrawImage(image,RectF(target.X+1,target.Y+1,iw,ih),0,0,REAL(image->GetWidth()),REAL(image->GetHeight()),UnitPixel,&shadow);
        g.DrawImage(image,target,0,0,REAL(image->GetWidth()),REAL(image->GetHeight()),UnitPixel);
        g.Restore(saved);return true;
    }
    void item_text(const std::vector<std::wstring>& lines,float x,float y,float w,float size,Color ink,float line_height) {
        for(const auto& line:lines) {text(line,x,y,w,size,ink,false,false,false,line_height,false,false);y+=line_height;}
    }
    void heading(const std::wstring& label,float y) {
        text(upper(label),18,y,268,14.5f,red,true,false,false,22);line(18,y+23,286,y+23,Color(255,67,39,35));
    }
    void bar(float x,float y,float w,float h,float ratio,Color c) {
        if(mute)return;
        const float r=std::clamp(ratio,0.f,1.f),fw=w*r;
        // Dark outer shadow + subtle metallic rim + recessed channel gradient
        box(x+1,y+1,w+2,h+2,Color(150,0,0,0));
        box(x-1.5f,y-1.5f,w+3,h+3,Color(55,225,214,200));
        box(x-1,y-1,w+2,h+2,Color(225,10,9,11));
        {
            LinearGradientBrush ch(PointF(x,y),PointF(x,y+h),Color(255,18,15,18),Color(255,34,29,32));
            g.FillRectangle(&ch,x,y,w,h);
        }
        if(fw>0.5f) {
            auto scale_c=[](Color s,float k,int add){
                return Color(s.GetA(),
                    BYTE(std::clamp(int(s.GetR()*k+add),0,255)),
                    BYTE(std::clamp(int(s.GetG()*k+add),0,255)),
                    BYTE(std::clamp(int(s.GetB()*k+add),0,255)));
            };
            const Color dark=scale_c(c,0.48f,0),hi=scale_c(c,1.15f,36);
            LinearGradientBrush fg(PointF(x,y),PointF(x+std::max(1.f,w),y),dark,hi);
            const Color cols[3]={dark,c,hi};const REAL pos[3]={0.f,.38f,1.f};
            fg.SetInterpolationColors(cols,pos,3);
            g.FillRectangle(&fg,x,y,fw,h);
            // Top glass specular sheen + bottom depth
            LinearGradientBrush gl(PointF(x,y),PointF(x,y+h),Color(92,255,255,255),Color(86,0,0,0));
            const Color gcols[4]={Color(92,255,255,255),Color(14,255,255,255),Color(0,0,0,0),Color(86,0,0,0)};
            const REAL gpos[4]={0.f,.38f,.58f,1.f};
            gl.SetInterpolationColors(gcols,gpos,4);
            g.FillRectangle(&gl,x,y,fw,h);
            // Hot leading edge when partially filled
            if(r<0.995f) {
                const float ew=std::min(fw,6.f);
                LinearGradientBrush eg(PointF(x+fw-ew,y),PointF(x+fw,y),Color(0,255,255,255),Color(235,255,252,240));
                g.FillRectangle(&eg,x+fw-ew,y,ew,h);
            }
        }
        // Subtle 25% segment notches
        for(int q=1;q<4;q++)box(std::round(x+w*q*.25f),y,1,h,Color(95,0,0,0));
    }
};
// What one part of the SRT draws, in screen pixels: its cached quads, then
// its art (the channel under the animation, the frame over it), with the
// animated quads in between. The panel and the boss bar in the middle of the
// screen are separate, so the bar can stay over the game while the panel
// goes to its own window.
struct ArtSprite {float x,y,w,h;AtlasRect src;bool over;};
struct BossFx {
    float x,y,w,h,ratio,scale;        // channel rect and target HP ratio
    float fx,fy,fw,fh,gem_x,gem_y;    // full frame rect + centre emblem/heart coords
    AtlasRect fill_src;               // real fill texture rect in atlas
    int boss_type;
    bool wide;
};
struct Layer {std::vector<rsx_ui_quad> base;std::vector<rsx_ui_quad> over;std::vector<ArtSprite> art;std::vector<BossFx> fx;};
/* thread_local: the layout worker (below) builds its own set and hands it over. */
thread_local Layer panel_layer,centre_layer,inventory_layer;
struct PanelBounds {float x=0,y=0,w=0,h=0;bool contains(float px,float py) const {return w>0&&h>0&&px>=x&&py>=y&&px<x+w&&py<y+h;}};
thread_local PanelBounds panel_bounds[2];uint32_t layout_width=0,layout_height=0;
struct MouseDrag {int panel=-1;bool down=false,dirty=false;float grab_x=0,grab_y=0;} mouse_drag;
std::atomic<float> top_boss_bottom{0.f};
std::vector<rsx_ui_quad> quads;std::vector<rsx_ui_sprite> sprites;
size_t base_count=0;thread_local uint64_t base_gen=0;thread_local bool layout_worker=false;
struct PulseArea {float x=0,y=0,w=0,scale=1;uint32_t color=0;int condition=SRT_FINE;bool dead=false;};thread_local PulseArea pulse;
struct HealthBarFx {float x=0,y=0,w=0,h=0,ratio=0,scale=1;int condition=SRT_FINE;bool active=false;};thread_local HealthBarFx hp_fx;
static float s_hp_trail=1.f;
static ULONGLONG s_hp_trail_ms=0;
struct DamageChunk {float from,to;ULONGLONG t0;};
struct BossAnimState {
    float display_ratio=1.f,last_ratio=1.f;
    ULONGLONG flash_until=0,last_ms=0;
    std::vector<DamageChunk> chunks;
};
static std::map<int,BossAnimState> s_boss_anim;
static float boss_hash(uint32_t n) {
    n=(n^61u)^(n>>16);n=n+(n<<3);n=n^(n>>4);n=n*0x27d4eb2du;n=n^(n>>15);
    return float(n&0xffffu)/65535.f;
}
// Hardware-interpolated soft circular radial glow sprite (1 sprite = 1 smooth circle, ZERO squares).
static void push_soft_glow(float cx,float cy,float r,uint32_t rgb,float alpha) {
    if(r<1.f||alpha<2.f||atlas.glow.w!=32)return;
    const uint32_t a=uint32_t(std::clamp(std::lround(alpha),0l,255l));
    if(a<=1)return;
    const float u0=atlas.glow.x/float(atlas.w),v0=atlas.glow.y/float(atlas.h);
    const float u1=(atlas.glow.x+atlas.glow.w)/float(atlas.w),v1=(atlas.glow.y+atlas.glow.h)/float(atlas.h);
    sprites.push_back({cx-r,cy-r,r*2.f,r*2.f,u0,v0,u1,v1,(a<<24)|(rgb&0xffffffu),uint32_t(quads.size())});
}
// Thin jagged organic lightning bolt built from smooth circular glow dots along the polyline (ZERO squares).
static void push_lightning_bolt(float x0,float y0,float x1,float y1,uint32_t seed,float amp,float s,int depth) {
    float px[8],py[8];
    const int segs=7;
    px[0]=x0;py[0]=y0;px[segs]=x1;py[segs]=y1;
    for(int i=1;i<segs;i++) {
        const float f=float(i)/float(segs);
        const float rnd=boss_hash(seed*31u+uint32_t(i*17))-0.5f;
        px[i]=x0+(x1-x0)*f;
        py[i]=y0+(y1-y0)*f+rnd*amp*std::sin(f*3.14159f);
    }
    const float step=std::max(1.8f,2.4f*s);
    const float halo_r=(depth?2.6f:4.0f)*s;
    const float core_r=(depth?1.0f:1.6f)*s;
    for(int i=0;i<segs;i++) {
        const float dx=px[i+1]-px[i],dy=py[i+1]-py[i];
        const float len=std::sqrt(dx*dx+dy*dy);
        const int n=std::max(1,int(std::ceil(len/step)));
        for(int k=0;k<=n;k++) {
            const float f=float(k)/float(n);
            const float x=px[i]+dx*f,y=py[i]+dy*f;
            push_soft_glow(x,y,halo_r,0x28c8ffu,depth?95.f:125.f);
            push_soft_glow(x,y,core_r,0xeefaffu,depth?195.f:240.f);
        }
    }
    if(!depth) {
        const float dir=boss_hash(seed*47u+9u)>0.5f?1.f:-1.f;
        push_lightning_bolt(px[3],py[3],px[3]+(x1-x0)*0.28f,py[3]+dir*(10.f*s+std::fabs(amp)*0.35f),seed+97u,amp*0.55f,s,1);
    }
}
// Drawn BEHIND the boss frame (strictly inside the life channel):
// Style 3 ("Clarão + Dissolve Suave"): smooth eased life bar + dissolving bright
// textured damage chunks + living shimmer + soft cut-edge glow.
void animate_bosses(const std::vector<BossFx>& fx) {
    if(fx.empty())return;
    const ULONGLONG now_ms=GetTickCount64();
    const double t=double(now_ms%1000000)/1000.0;
    const float bright=float(.5+.5*std::sin(t*4.5));
    for(const auto& b:fx) {
        const float target=std::clamp(b.ratio,0.f,1.f);
        const int key=(b.boss_type<<1)|(b.wide?1:0);
        auto& st=s_boss_anim[key];
        const float dt=st.last_ms?std::min(0.1f,float(now_ms-st.last_ms)/1000.f):0.f;
        if(st.last_ms==0) {st.display_ratio=target;st.last_ratio=target;}
        st.last_ms=now_ms;
        if(target>st.last_ratio+0.002f) {
            st.display_ratio=target;st.chunks.clear();
        } else if(target<st.last_ratio-0.002f) {
            if(st.chunks.size()>=8)st.chunks.erase(st.chunks.begin());
            st.chunks.push_back({target,st.last_ratio,now_ms});
            st.flash_until=now_ms+260;
        }
        st.last_ratio=target;
        if(st.display_ratio>target) {
            const float diff=st.display_ratio-target;
            st.display_ratio=std::max(target,st.display_ratio-std::max(diff*11.f,0.12f)*dt);
        } else st.display_ratio=target;

        const float fill_u0=b.fill_src.x/float(atlas.w),fill_v0=b.fill_src.y/float(atlas.h);
        const float fill_uw=b.fill_src.w/float(atlas.w),fill_v1=(b.fill_src.y+b.fill_src.h)/float(atlas.h);

        // 1) Dissolving bright textured damage chunks (uses real cracked bar texture!)
        for(size_t i=0;i<st.chunks.size();) {
            const float age=float(now_ms-st.chunks[i].t0)/420.f;
            if(age>=1.f) {st.chunks.erase(st.chunks.begin()+ptrdiff_t(i));continue;}
            const float f0=std::clamp(st.chunks[i].from,0.f,1.f),f1=std::clamp(st.chunks[i].to,0.f,1.f);
            if(f1>f0+0.001f) {
                const float fade=(1.f-age)*(1.f-age);
                const uint32_t a=uint32_t(std::clamp(std::lround(fade*235.f),0l,255l));
                const float x0=b.x+b.w*f0,cw=b.w*(f1-f0);
                // Real bar texture tinted bright warm-white, dissolving smoothly
                sprites.push_back({x0,b.y,cw,b.h,fill_u0+fill_uw*f0,fill_v0,fill_u0+fill_uw*f1,fill_v1,(a<<24)|0xfff2eeu,uint32_t(quads.size())});
                // Subtle bright flash wash right at impact (first ~45% of fade)
                if(age<0.45f) {
                    const uint32_t fa=uint32_t(std::clamp(std::lround((1.f-age/0.45f)*135.f),0l,255l));
                    quads.push_back({x0,b.y,cw,b.h,(fa<<24)|0xfff5f0u,0});
                }
            }
            i++;
        }

        // 2) Main smooth-sliding red life texture
        const float filled=b.w*st.display_ratio;
        if(filled>=0.5f) {
            sprites.push_back({b.x,b.y,filled,b.h,fill_u0,fill_v0,fill_u0+fill_uw*st.display_ratio,fill_v1,0xffffffffu,uint32_t(quads.size())});
            // Living pulse + slow horizontal shimmer sweep
            quads.push_back({b.x,b.y,filled,b.h,uint32_t(std::lround(56*bright))<<24|0xff6e5a,0});
            const float band=40*b.scale,speed=55*b.scale,run=(filled+band)/speed,period=run+1.2f;
            const float centre=float(std::fmod(t,double(period)))*speed-band*.5f;
            for(int x=int(std::floor(centre-band*.5f));x<int(std::ceil(centre+band*.5f));x++) {
                if(x<0||x>=int(filled))continue;
                const float d=(x+.5f-centre)/(band*.28f);
                const uint32_t alpha=uint32_t(std::lround(140*std::exp(-d*d)));
                if(alpha)quads.push_back({b.x+x,b.y,1,b.h,alpha<<24|0xffebc8,0});
            }
            // Soft cut-edge glow (hidden at 100%)
            if(st.display_ratio<0.995f) {
                const float hit_k=now_ms<st.flash_until?float(st.flash_until-now_ms)/260.f:0.f;
                const float edge=std::max(1.f,std::round((1.5f+0.8f*hit_k)*b.scale)),glow=std::min(filled,edge*4.f);
                quads.push_back({b.x+filled-glow,b.y,glow,b.h,uint32_t(std::lround(50+35*bright+80*hit_k))<<24|0xff8078,0});
                quads.push_back({b.x+filled-edge,b.y,edge,b.h,(uint32_t(165+85*hit_k)<<24)|0xfff5f0u,0});
            }
        }
    }
}
// Drawn OVER the boss frame: smooth hardware-interpolated circular glow sprites
// & organic lightning/flames (ZERO squares, lightweight GPU sprites).
void animate_bosses_over(const std::vector<BossFx>& fx) {
    if(fx.empty()||atlas.glow.w!=32)return;
    const ULONGLONG now_ms=GetTickCount64();
    const double t=double(now_ms%1000000)/1000.0;
    for(const auto& b:fx) {
        const float ratio=std::clamp(b.ratio,0.f,1.f);
        const float s=b.wide?b.scale:b.scale*0.62f;
        const int key=(b.boss_type<<1)|(b.wide?1:0);
        const auto it=s_boss_anim.find(key);
        const float hit_k=(it!=s_boss_anim.end()&&now_ms<it->second.flash_until)?float(it->second.flash_until-now_ms)/260.f:0.f;
        const float fill_px=b.w*(it!=s_boss_anim.end()?it->second.display_ratio:ratio);

        // Soft glowing impact sparks flying off the cut edge when hit
        if(hit_k>0.02f&&fill_px>2.f&&fill_px<b.w-1.5f) {
            const float age=1.f-hit_k;
            const int n=b.wide?7:3;
            for(int i=0;i<n;i++) {
                const float h1=boss_hash(uint32_t(i*17+b.boss_type*31+(it->second.flash_until/260u)*7));
                const float h2=boss_hash(uint32_t(i*29+101));
                const float vx=(h1*26.f+8.f)*s,vy=(h2-0.5f)*32.f*s;
                const float px=b.x+fill_px+vx*age,py=b.y+b.h*h2+vy*age;
                push_soft_glow(px,py,(4.2f-1.8f*age)*s,0xffdcd0u,235.f*hit_k);
            }
        }

        switch(b.boss_type) {
        case 22: { // ALBINOID: thin organic branching lightning arcs + smooth blue crystal glow
            const float pulse_c=float(0.55+0.45*std::sin(t*6.5));
            push_soft_glow(b.gem_x,b.gem_y,26.f*s,0x28d2ffu,150.f*pulse_c);
            const uint32_t tick=uint32_t(now_ms/110);
            const int arcs=b.wide?2:1;
            for(int k=0;k<arcs;k++) {
                const float u=0.14f+0.58f*boss_hash(tick*17u+uint32_t(k*43));
                const bool top=((tick+uint32_t(k))%2u)==0u;
                const float bx=b.x+b.w*u;
                const float by=top?(b.y-2.5f*s):(b.y+b.h+2.5f*s);
                const float len=(b.wide?(68.f+58.f*boss_hash(tick*13u+uint32_t(k*29))):(44.f))*s;
                const float x1=std::min(b.x+b.w-14.f*s,bx+len);
                push_lightning_bolt(bx,by,x1,by+(top?-2.5f:2.5f)*s,tick+uint32_t(k*19),13.f*s,s,0);
            }
            break;
        }
        case 15: { // NOSFERATU: double-beat lub-dub circular heart pulse + drifting ice motes
            const float bpm=ratio<0.35f?1.5f:1.1f;
            const float ph=float(std::fmod(t*bpm,1.0));
            const float lub=std::exp(-std::pow((ph-0.14f)/0.055f,2.f));
            const float dub=0.72f*std::exp(-std::pow((ph-0.31f)/0.050f,2.f));
            const float beat=std::min(1.f,lub+dub);
            push_soft_glow(b.gem_x,b.gem_y,(16.f+18.f*beat)*s,0xff1437u,60.f+185.f*beat);
            if(beat>0.18f)push_soft_glow(b.gem_x,b.gem_y,(7.f+7.f*beat)*s,0xffb4c3u,165.f*beat);
            const int flakes=b.wide?7:3;
            for(int i=0;i<flakes;i++) {
                const float life=float(std::fmod(t*0.28+i*(1.0/flakes),1.0));
                const float px=b.x+b.w*boss_hash(uint32_t(i*41+11))+std::sin(t*2.0+i)*6.f*s;
                const float py=b.y-5.f*s+life*(b.h+24.f*s);
                push_soft_glow(px,py,3.4f*s,0xcdf0ffu,std::sin(life*3.14159f)*165.f);
            }
            break;
        }
        case 12:   // ALEXIA I: dancing organic fire wisps + rising embers
        case 13:   // ALEXIA II: uses Alexia III bar + fire
        case 14: { // ALEXIA III: intense dancing flames + rising embers
            const bool p3=(b.boss_type!=12);
            const float flicker=float(0.65+0.35*std::sin(t*(p3?10.0:7.0)));
            push_soft_glow(b.gem_x,b.gem_y,(p3?28.f:24.f)*s,p3?0xff300fu:0xff6e14u,170.f*flicker);
            const int flames=b.wide?(p3?12:9):(p3?5:4);
            for(int i=0;i<flames;i++) {
                const float u=0.08f+0.84f*(float(i)/std::max(1,flames-1));
                const float phase=float(t*(p3?6.5:4.8)+i*1.7);
                const float sway=std::sin(phase)*4.5f*s;
                const float fh=((p3?20.f:15.f)+std::sin(phase*1.6f+i)*6.f)*s;
                const float fx=b.x+b.w*u+sway,fy=b.y-1.f*s;
                push_soft_glow(fx,fy-fh*0.44f,fh*0.68f,p3?0xff2d0au:0xff500cu,105.f);
                push_soft_glow(fx+sway*0.25f,fy-fh*0.28f,fh*0.40f,0xffa51eu,142.f);
                push_soft_glow(fx,fy-fh*0.13f,fh*0.20f,0xfff096u,172.f);
            }
            const int embers=b.wide?(p3?11:7):(p3?4:3);
            for(int i=0;i<embers;i++) {
                const float life=float(std::fmod(t*(p3?0.70:0.46)+boss_hash(uint32_t(i*19+7)),1.0));
                const float u=0.07f+0.86f*boss_hash(uint32_t(i*37+3));
                const float px=b.x+b.w*u+std::sin(t*4.5+i*2.0)*8.f*s;
                const float py=b.y+3.f*s-life*(p3?42.f:28.f)*s;
                push_soft_glow(px,py,(1.f-life*0.45f)*3.8f*s,(i&1)?0xffcd4bu:0xff5514u,(1.f-life)*220.f);
            }
            break;
        }
        case 17: { // STEVE MONSTER: emerald gem pulse + falling soft blood drops
            const float g_p=float(0.55+0.45*std::sin(t*3.8));
            push_soft_glow(b.gem_x,b.gem_y,22.f*s,0x37dc5fu,160.f*g_p);
            const int drops=b.wide?5:3;
            for(int i=0;i<drops;i++) {
                const float life=float(std::fmod(t*0.38+boss_hash(uint32_t(i*29+5)),1.0));
                const float u=0.12f+0.76f*boss_hash(uint32_t(i*53+9));
                const float px=b.x+b.w*u,py=b.y+b.h+3.f*s+life*life*24.f*s;
                push_soft_glow(px,py,3.2f*s,0xd21218u,(1.f-life)*225.f);
            }
            break;
        }
        case 19: { // TYRANT: ominous dark crimson core pulse
            const float p=float(0.52+0.48*std::sin(t*4.5));
            push_soft_glow(b.gem_x,b.gem_y,24.f*s,0xeb1426u,165.f*p);
            break;
        }
        case 2: { // GULP WORM: amber gem pulse + soft rising golden sand motes
            const float p=float(0.55+0.45*std::sin(t*3.2));
            push_soft_glow(b.gem_x,b.gem_y,24.f*s,0xffa82au,155.f*p);
            const int dust=b.wide?6:3;
            for(int i=0;i<dust;i++) {
                const float life=float(std::fmod(t*0.32+boss_hash(uint32_t(i*23+1)),1.0));
                const float u=0.09f+0.82f*boss_hash(uint32_t(i*43+17));
                const float px=b.x+b.w*u+std::sin(t*2.0+i)*5.f*s;
                const float py=b.y+b.h-life*(b.h+18.f*s);
                push_soft_glow(px,py,3.6f*s,0xe1b469u,std::sin(life*3.14159f)*140.f);
            }
            break;
        }
        case 23: { // GIANT SPIDER: glowing hourglass ruby + soft glowing green venom drops
            const float p=float(0.55+0.45*std::sin(t*4.0));
            push_soft_glow(b.gem_x,b.gem_y,24.f*s,0xff182au,160.f*p);
            const int drops=b.wide?5:3;
            for(int i=0;i<drops;i++) {
                const float life=float(std::fmod(t*0.42+boss_hash(uint32_t(i*37+11)),1.0));
                const float u=0.16f+0.68f*boss_hash(uint32_t(i*61+3));
                const float px=b.x+b.w*u,py=b.y+b.h+5.f*s+life*life*28.f*s;
                push_soft_glow(px,py,4.4f*s,0x69ff37u,(1.f-life)*230.f);
            }
            break;
        }
        case 26:   // DOCTOR ZOMBIE: dark surgical ruby pulse + blood drops
        default: {
            const float p=float(0.54+0.46*std::sin(t*3.4));
            push_soft_glow(b.gem_x,b.gem_y,22.f*s,0xd2121cu,155.f*p);
            const int drops=b.wide?4:2;
            for(int i=0;i<drops;i++) {
                const float life=float(std::fmod(t*0.36+boss_hash(uint32_t(i*37+13)),1.0));
                const float u=0.14f+0.72f*boss_hash(uint32_t(i*59+7));
                const float px=b.x+b.w*u,py=b.y+b.h+3.f*s+life*life*22.f*s;
                push_soft_glow(px,py,3.0f*s,0xc31016u,(1.f-life)*215.f);
            }
            break;
        }
        }
    }
}
void draw_pulse() {
    const ULONGLONG now_ms=GetTickCount64();
    const double t_sec=double(now_ms%1000000)/1000.0;
    // Animated player health bar: smooth damage trail + subtle sweeping shimmer
    if(hp_fx.active&&hp_fx.w>1) {
        const float dt=s_hp_trail_ms?std::min(0.1f,float(now_ms-s_hp_trail_ms)/1000.f):0.f;
        s_hp_trail_ms=now_ms;
        if(hp_fx.ratio>s_hp_trail)s_hp_trail=hp_fx.ratio;
        else if(s_hp_trail>hp_fx.ratio)s_hp_trail=std::max(hp_fx.ratio,s_hp_trail-dt*0.32f);
        const float fw=hp_fx.w*hp_fx.ratio;
        if(s_hp_trail>hp_fx.ratio+0.004f) {
            const float tw=hp_fx.w*(s_hp_trail-hp_fx.ratio);
            quads.push_back({hp_fx.x+fw,hp_fx.y,tw,hp_fx.h,0xd8e88044u,0});
            quads.push_back({hp_fx.x+fw,hp_fx.y,tw,std::max(1.f,hp_fx.h*.35f),0xa0ffdca0u,0});
        }
        if(fw>2.f) {
            const float period=hp_fx.condition==SRT_DANGER?1.5f:2.8f;
            const float band=34.f*hp_fx.scale;
            const float centre=float(std::fmod(t_sec,double(period))/period)*(hp_fx.w+band*2.f)-band;
            const int x0=std::max(0,int(std::floor(centre-band*.5f)));
            const int x1=std::min(int(fw),int(std::ceil(centre+band*.5f)));
            for(int x=x0;x<x1;x++) {
                const float d=(x+.5f-centre)/(band*.28f);
                const uint32_t a=uint32_t(std::lround((hp_fx.condition==SRT_DANGER?95:62)*std::exp(-d*d)));
                if(a)quads.push_back({hp_fx.x+x,hp_fx.y,1.f,hp_fx.h,(a<<24)|0xfff5e8u,0});
            }
        }
    }
    if(pulse.w<=0)return;
    // CRT Phosphor Sweep ECG: smooth physiological P-QRS-T curve + dynamic BPM per condition
    const bool danger=pulse.condition==SRT_DANGER;
    const bool caution=pulse.condition==SRT_CAUTION||pulse.condition==SRT_WARNING;
    const bool poison=pulse.condition==SRT_POISON||pulse.condition==SRT_GAS;
    const float speed=pulse.dead?0.34f:danger?0.78f:caution?0.56f:poison?0.50f:0.42f;
    const float cycles=danger?1.55f:caution?1.25f:1.05f;
    const float amp=pulse.dead?0.f:danger?1.16f:caution?1.08f:poison?0.96f:1.0f;
    const float jitter=danger?0.42f:poison?0.58f:caution?0.12f:0.f;
    const float head=float(std::fmod(t_sec*speed,1.0));
    const float erase_gap=0.09f;
    const float jphase=float(std::floor(t_sec*6.0));
    auto gauss=[](float x,float mu,float sig) {
        const float d=(x-mu)/sig;return std::exp(-0.5f*d*d);
    };
    auto sample=[&](float u) {
        if(pulse.dead)return 0.f;
        float t=std::fmod(u*cycles,1.f);if(t<0.f)t+=1.f;
        const float p =-2.0f*gauss(t,0.16f,0.032f);
        const float q = 2.6f*gauss(t,0.295f,0.011f);
        const float r =-13.0f*gauss(t,0.33f,0.013f);
        const float s = 6.2f*gauss(t,0.365f,0.013f);
        const float tw=-3.5f*gauss(t,0.54f,0.048f);
        const float uw=-0.8f*gauss(t,0.67f,0.025f);
        const float jit=jitter?(std::sin(u*18.f+jphase*2.1f)*0.55f+std::cos(u*9.f+jphase*1.3f)*0.45f)*jitter:0.f;
        return (p+q+r+s+tw+uw)*amp*pulse.scale+jit*pulse.scale;
    };
    const uint32_t rgb=pulse.color&0xffffffu;
    const uint32_t cr=(rgb>>16)&0xffu,cg=(rgb>>8)&0xffu,cb=rgb&0xffu;
    const float core_hw=std::max(0.65f,0.72f*pulse.scale);
    const float halo_hw=std::max(2.0f,2.4f*pulse.scale);
    const int pw=int(pulse.w);
    auto push_aa_col=[&](float px,float top,float bot,uint32_t col_rgb,float max_a) {
        const float ctop=std::ceil(top),cbot=std::floor(bot);
        const float cov[3]={std::clamp(ctop-top,0.f,1.f),1.f,std::clamp(bot-cbot,0.f,1.f)};
        const float yy[3]={std::floor(top),ctop,cbot};
        const float hh[3]={1.f,std::max(0.f,cbot-ctop),1.f};
        for(int e=0;e<3;e++) {
            if(hh[e]<=0.f)continue;
            const uint32_t a=uint32_t(std::clamp(std::lround(max_a*cov[e]),0l,255l));
            if(a>1)quads.push_back({px,pulse.y+yy[e],1.f,hh[e],(a<<24)|col_rgb,0});
        }
    };
    float prev_v=sample(0.f);
    for(int x=0;x<pw;x++) {
        const float u=float(x)/std::max(1.f,pulse.w-1.f);
        const float val=sample(u);
        float age=head-u;if(age<0.f)age+=1.f;
        if(age<=1.f-erase_gap) {
            const float pers=std::exp(-age*2.9f);
            if(pers>0.035f) {
                const float lo=std::min(val,prev_v),hi=std::max(val,prev_v);
                // Soft wide phosphor halo (subpixel AA)
                push_aa_col(pulse.x+x,lo-halo_hw,hi+halo_hw,rgb,(danger?88.f:caution?76.f:66.f)*pers);
                // Crisp glowing core with subpixel AA (blends toward hot white near beam tip)
                const float hot=std::max(0.f,1.f-age*14.f);
                const uint32_t rr=cr+uint32_t((255u-cr)*hot*0.72f);
                const uint32_t gg=cg+uint32_t((255u-cg)*hot*0.72f);
                const uint32_t bb=cb+uint32_t((255u-cb)*hot*0.72f);
                push_aa_col(pulse.x+x,lo-core_hw,hi+core_hw,(rr<<16)|(gg<<8)|bb,255.f*std::min(1.f,pers*1.12f));
            }
        }
        prev_v=val;
    }
    // Smooth circular CRT phosphor beam tip (no square box!)
    const float hx=pulse.x+head*(pulse.w-1.f),hy=pulse.y+sample(head);
    const int rad=std::max(4,int(std::lround(5.0f*pulse.scale)));
    for(int dx=-rad;dx<=rad;dx++) {
        const float fx=hx+dx;
        if(fx<pulse.x||fx>=pulse.x+pulse.w)continue;
        for(int dy=-rad;dy<=rad;dy++) {
            const float d2=float(dx*dx+dy*dy)/float(rad*rad);
            if(d2>=1.f)continue;
            const float g=std::exp(-d2*3.6f);
            const float core=std::exp(-d2*14.0f);
            const uint32_t rr=cr+uint32_t((255u-cr)*core);
            const uint32_t gg=cg+uint32_t((255u-cg)*core);
            const uint32_t bb=cb+uint32_t((255u-cb)*core);
            const uint32_t a=uint32_t(std::clamp(std::lround(235.f*g),0l,255l));
            if(a>3)quads.push_back({std::floor(fx),std::floor(hy+dy),1.f,1.f,(a<<24)|(rr<<16)|(gg<<8)|bb,0});
        }
    }
}
// The frame's output: the chosen parts' cached quads, the art under the
// animation, the animation (the ECG last), then the art over it.
void compose(bool with_panel,bool with_centre,bool with_inventory) {
    quads.clear();sprites.clear();
    const Layer* parts[3]={with_panel?&panel_layer:nullptr,with_centre?&centre_layer:nullptr,with_inventory?&inventory_layer:nullptr};
    // Panel and inventory quads go first; centre boss bar text goes OVER the boss frame
    // so numbers (100% / HP) are NEVER hidden behind frame ornaments, webs, or claws.
    if(with_panel)quads.insert(quads.end(),panel_layer.base.begin(),panel_layer.base.end());
    if(with_inventory)quads.insert(quads.end(),inventory_layer.base.begin(),inventory_layer.base.end());
    base_count=quads.size();
    auto art=[&](bool over) {
        for(const Layer* l:parts)if(l)for(const auto& a:l->art)if(a.over==over)
            sprites.push_back({a.x,a.y,a.w,a.h,a.src.x/float(atlas.w),a.src.y/float(atlas.h),
                               (a.src.x+a.src.w)/float(atlas.w),(a.src.y+a.src.h)/float(atlas.h),0xffffffffu,uint32_t(quads.size())});
    };
    art(false);
    for(const Layer* l:parts)if(l)animate_bosses(l->fx);
    if(with_panel)draw_pulse();
    art(true);
    for(const Layer* l:parts)if(l)animate_bosses_over(l->fx);
    if(with_panel)quads.insert(quads.end(),panel_layer.over.begin(),panel_layer.over.end());
    if(with_centre)quads.insert(quads.end(),centre_layer.base.begin(),centre_layer.base.end());
}
// A canvas's pixels as cached quads at (x0, y0). Equal adjacent rows merge as
// well as horizontal runs, so solid areas do not cost one quad per pixel.
// Extra antialias/shadow shades can create many runs at large HUD scales:
// they are coarsened only when the result would not fit `budget`, instead of
// dropping the tail at the backend's 131072-quad limit.
bool rasterize(Bitmap& bitmap,float x0,float y0,std::vector<rsx_ui_quad>& out,size_t budget) {   // false: coarsened to fit
    const int pw=int(bitmap.GetWidth()),ph=int(bitmap.GetHeight());
    BitmapData pixels{};Rect r(0,0,pw,ph);out.clear();
    if(bitmap.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&pixels)!=Ok)return false;
    bool exact=true;
    struct Run {int x,end;uint32_t color;size_t quad;};
    for(unsigned step=0;;step=step?step*2:4) {
      out.clear();exact=step==0;
      auto color_at=[&](uint32_t color) {
        if(!step || !(color>>24) || (color&0xffffff)==0x0c0c0e ||
           color==0xffa3332c || color==0xff282322 || color==0xff000000)return color;
        uint32_t result=0;
        for(unsigned shift=0;shift<32;shift+=8) {
            const unsigned channel=(color>>shift)&255;
            result|=std::min(255u,((channel+step/2)/step)*step)<<shift;
        }
        return result;
      };
      std::vector<Run> previous,current;
      for(int row=0;row<ph;row++) {
        const auto* px=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(pixels.Scan0)+row*pixels.Stride);
        if(row&&!std::memcmp(px,reinterpret_cast<const uint8_t*>(px)-pixels.Stride,size_t(pw)*4)) {for(const Run& same:previous)out[same.quad].h+=1.f;continue;}
        current.clear();size_t search=0;
        for(int x=0;x<pw;) {
            const uint32_t color=color_at(px[x]);int end=x+1;while(end<pw&&color_at(px[end])==color)end++;
            if(color>>24) {
                while(search<previous.size()&&previous[search].x<x)search++;
                size_t index=out.size();
                if(search<previous.size()&&previous[search].x==x&&previous[search].end==end&&previous[search].color==color) {
                    index=previous[search].quad;out[index].h+=1.f;
                } else out.push_back({x0+x,y0+row,float(end-x),1.f,color,0});
                current.push_back({x,end,color,index});
            }
            x=end;
        }
        previous.swap(current);
      }
      if(out.size()<=budget || step>=256)break;
    }
    bitmap.UnlockBits(&pixels);
    return exact;
}
// The art of one bar, placed with its frame's top-left at (x, y) in screen
// pixels: the empty channel under, the animated life & chunks in between, and the frame on top.
void place_bar(Layer& layer,const BarImages& art,float x,float y,float ratio,float scale,int boss_type,bool wide) {
    const float cx=x+art.cx,cy=y+art.cy,cw=float(art.fill.w),ch=float(art.fill.h);
    layer.art.push_back({cx,cy,cw,ch,art.empty,false});
    layer.art.push_back({x,y,float(art.frame.w),float(art.frame.h),art.frame,true});
    layer.fx.push_back({cx,cy,cw,ch,std::clamp(ratio,0.f,1.f),scale,x,y,float(art.frame.w),float(art.frame.h),x+art.frame.w*.5f,y+art.gem_y,art.fill,boss_type,wide});
}
// Latin, Greek and Cyrillic names are tracked out like engraved capitals;
// other scripts keep their own spacing.
std::wstring engraved(const std::wstring& name) {
    for(wchar_t ch:name)if(ch>=0x0590)return name;
    std::wstring out;
    for(size_t i=0;i<name.size();i++) {out+=name[i];if(i+1<name.size())out+=name[i]==L' '?L" ":L" ";}
    return out;
}

/* What the last build drew, on this thread. Once a second only the clocks
 * change: the rest of the panel is then taken from here and they are drawn on
 * it, and the inventory is kept as it is while its own items are the same. The
 * result is the same to the pixel as drawing everything again (15 ms at 1440p,
 * enough to be felt by the frames drawn meanwhile). */
bool copy_pixels(Bitmap& from,Bitmap& to) {
    Rect r(0,0,int(from.GetWidth()),int(from.GetHeight()));BitmapData a{},b{};
    if(from.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&a)!=Ok)return false;
    const bool ok=to.LockBits(&r,ImageLockModeWrite,PixelFormat32bppARGB,&b)==Ok;
    if(ok) {
        for(int y=0;y<r.Height;y++)std::memcpy(static_cast<uint8_t*>(b.Scan0)+y*b.Stride,static_cast<const uint8_t*>(a.Scan0)+y*a.Stride,size_t(r.Width)*4);
        to.UnlockBits(&b);
    }
    from.UnlockBits(&a);return ok;
}
struct BuiltParts {
    cv_srt_state state{};Config cfg;uint32_t w=0,h=0;std::unique_ptr<Bitmap> panel;
    cv_srt_item items[CV_SRT_INVENTORY_SIZE]{};int equipped=0;uint32_t inventory_w=0,inventory_h=0;Config inventory_cfg;
    bool inventory_ok=false;std::vector<rsx_ui_quad> inventory;PanelBounds inventory_bounds;
};thread_local std::unique_ptr<BuiltParts> built_parts;

void build(const cv_srt_state& st,const Config& cfg,uint32_t width,uint32_t height) {
    if(!built_parts)built_parts=std::make_unique<BuiltParts>();
    BuiltParts& kept=*built_parts;
    cv_srt_state still=st;still.seconds=still.lrt_seconds=0;   // all the panel shows but its clocks
    const bool only_clocks=kept.panel&&st.valid&&kept.w==width&&kept.h==height&&!std::memcmp(&kept.state,&still,sizeof still)&&kept.cfg==cfg;
    panel_layer={};centre_layer={};inventory_layer={};panel_bounds[1]={};
    static ULONG_PTR token=0;if(!token) {GdiplusStartupInput input;GdiplusStartup(&token,&input,nullptr);}
    Bitmap measure_bitmap(1,1,PixelFormat32bppARGB);Graphics measure_graphics(&measure_bitmap);
    Font credit_font(L"Segoe UI",12,FontStyleRegular,UnitPixel);RectF credit_bounds;
    measure_graphics.MeasureString(cfg.credit.c_str(),-1,&credit_font,PointF(0,0),&credit_bounds);
    const bool credit_wrap=credit_bounds.Width>104;
    const auto grid=tiles(st);int gridrows=0;for(const auto& t:grid)gridrows=std::max(gridrows,t.slot/2+1);
    std::vector<cv_srt_enemy> shown(st.enemies,st.enemies+std::clamp(st.enemy_count,0,int(CV_SRT_MAX_ENEMIES)));
    // With the boss bar in the middle of the screen, bosses leave the list
    // and the first one gets the bar.
    cv_srt_enemy centre_boss{};bool centre=false;
    if(cfg.boss_bar&&st.valid) {
        for(const auto& e:shown)if(boss(e.type)) {centre_boss=e;centre=true;break;}
        shown.erase(std::remove_if(shown.begin(),shown.end(),[](const cv_srt_enemy& e){return boss(e.type)!=nullptr;}),shown.end());
    }
    // Bosses first, so a limit of one or two enemies still shows them.
    std::stable_partition(shown.begin(),shown.end(),[](const cv_srt_enemy& e){return boss(e.type)!=nullptr;});
    const int count=cfg.enemies==99?int(shown.size()):std::min(int(shown.size()),cfg.enemies);
    auto boss_card_h=[](int type) {
        const BarArt& sa=boss_small_art(type);
        const float ah=art_height(sa,268.f);
        const float under=46.f+ah*(sa.cy+sa.ch+22.f)/sa.h;
        return std::max(106.f,std::ceil(std::max(46.f+ah+6.f,under+20.f)));
    };
    std::vector<int> small_boss_types;
    int boss_extra_h=0;
    for(int i=0;i<count;i++)if(boss(shown[i].type)) {
        const int t=shown[i].type;
        boss_extra_h+=int(boss_card_h(t))+6-39;
        if(std::find(small_boss_types.begin(),small_boss_types.end(),t)==small_boss_types.end())small_boss_types.push_back(t);
    }
    const bool panel_on=cfg.name||cfg.health||cfg.time||cfg.lrt||cfg.stats||cfg.hits||cfg.enemies||cfg.inventory;
    int h=16+(cfg.name?28:0)+(cfg.health?104:0)+(cfg.time?(cfg.lrt?36:40):0)+(cfg.lrt?40:0)+(cfg.stats?45:0)+(cfg.hits?44:0);
    if(cfg.enemies)h+=28+std::max(1,count)*39+boss_extra_h;
    h+=credit_wrap?42:26;
    // The inventory goes beside the main panel, or under the enemies.
    const bool inventory=st.valid&&cfg.inventory,split=inventory&&cfg.free&&cfg.separate;
    const bool below=inventory&&!split&&cfg.inventory_below,side=inventory&&!split&&!below;
    if(inventory)item_images.load(cfg.game_root);
    const bool right=cfg.corner==1||cfg.corner==3;
    const float main_x=side&&right?316.f:0.f,inventory_x=below?main_x:right?0.f:316.f;
    // Measure labels once per snapshot, at the original font size. Reserve a
    // separate quantity line, and let both cells in a row share its max height.
    Font item_font(cv_srt_i18n::font_face(cfg.lang),13,FontStyleRegular,UnitPixel),equipped_font(cv_srt_i18n::font_face(cfg.lang),14,FontStyleRegular,UnitPixel);
    const float item_line=std::max(18.f,float(std::ceil(item_font.GetHeight(&measure_graphics)))),equipped_line=std::max(19.f,float(std::ceil(equipped_font.GetHeight(&measure_graphics))));
    auto label=[&](const std::wstring& value,float available,const Font& font) {
        return cv_srt_text::wrap(value,available,[&](const std::wstring& part) {
            RectF bounds;measure_graphics.MeasureString(part.c_str(),-1,&font,PointF(0,0),&bounds);
            return bounds.Width+2; // Room for the shadow and native-pixel rounding.
        });
    };
    struct ItemLabel {std::vector<std::wstring> lines;float icon=0;};
    std::array<ItemLabel,CV_SRT_INVENTORY_SIZE> labels;
    std::vector<float> row_height(size_t(gridrows),33),row_top(size_t(gridrows),0);
    const cv_srt_item equipped=st.equipped>0&&st.equipped<=CV_SRT_INVENTORY_SIZE?st.inventory[st.equipped-1]:cv_srt_item{};
    float equipped_icon=0,equipped_height=44;
    std::vector<std::wstring> equipped_lines;
    const cv_srt_item fixed=st.inventory[0];
    ItemLabel fixed_label;float fixed_height=0;
    if(inventory) {
        if(fixed.id) {
            fixed_label.icon=item_images.get(fixed.id)?34.f:0.f;
            fixed_label.lines=label(cv_srt_i18n::item(fixed.id,cfg.lang),256-fixed_label.icon,item_font);
            fixed_height=std::max(33.f,4.f+fixed_label.lines.size()*item_line+(fixed.counted?15.f:0.f));
        }
        equipped_icon=item_images.get(equipped.id)?(equipped.wide?66.f:42.f):0.f;
        equipped_lines=label(equipped.id?cv_srt_i18n::item(equipped.id,cfg.lang):cfg.words[14],250-equipped_icon,equipped_font);
        equipped_height=std::max(44.f,23.f+equipped_lines.size()*equipped_line);
        for(const auto& tile:grid) {
            const auto& item=st.inventory[tile.index];auto& name=labels[tile.index];
            name.icon=item_images.get(item.id)?(tile.wide==2?62.f:34.f):0.f;
            name.lines=label(item.id?cv_srt_i18n::item(item.id,cfg.lang):cfg.words[14],(tile.wide==2?268.f:130.f)-12-name.icon,item_font);
            const float content=4.f+name.lines.size()*item_line+(item.id&&item.counted?15.f:0.f);
            row_height[tile.slot/2]=std::max(row_height[tile.slot/2],content);
        }
    }
    float grid_height=0;
    for(int row=0;row<gridrows;row++) {row_top[row]=grid_height;grid_height+=row_height[row]+3;}
    const int inventory_height=int(std::ceil(12+30+(fixed.id?fixed_height+6:0)+equipped_height+8+grid_height+13));
    const int logical_width=!st.valid?260:side?620:304;
    if(!st.valid)h=44;else if(side)h=std::max(h,inventory_height);else if(below)h+=inventory_height-8;
    float scale=float(height)/900.f*cfg.scale/100.f;
    scale=std::min(scale,float(height-32)/float(h));scale=std::min(scale,float(width-32)/float(logical_width));
    // The boss bar in the middle: 774 units wide (~10% more compact), the
    // name above it, the percentage and the life cleanly below the lower rail.
    const BarArt& active_wide=centre?boss_wide_art(centre_boss.type):boss_wide_art(14);
    const float centre_w=774,centre_name=34,centre_h=centre_name+art_height(active_wide,centre_w)+34.f;
    float centre_scale=std::min(float(height)/900.f*cfg.scale/100.f,float(width)*.9f/centre_w);
    // Over the game, a panel on the same edge would sit under the bar: the bar
    // is then centred in the rest of that edge (when that leaves it room).
    float centre_left=0,centre_right=float(width);
    if(panel_on&&!cfg.window&&!cfg.free&&(cfg.boss_bar==1)==(cfg.corner<2)) {
        const float taken=std::ceil(logical_width*scale)+32,free=float(width)-taken;
        if((float(width)-centre_w*centre_scale)*.5f<taken&&free-16>=float(width)*.45f) {
            if(right)centre_right=free;else centre_left=taken;
            centre_scale=std::min(centre_scale,(free-16)/centre_w);
        }
    }
    // Only the active boss(es) are packed into the atlas (low memory, 1:1 sharp).
    prepare_atlas(cfg.enemies&&!cfg.boss_bar?int(std::lround(268*scale)):0,
                  centre?int(std::lround(centre_w*centre_scale)):0,
                  cfg.enemies&&!cfg.boss_bar?small_boss_types:std::vector<int>{},
                  centre?centre_boss.type:-1);
    struct PendingBar {float x,y,ratio;int type;};std::vector<PendingBar> panel_bars;
    struct PanelBossText {float under;std::wstring pct,life;};std::vector<PanelBossText> panel_boss_texts;
    Canvas c(logical_width,h,scale,cfg.opacity,cfg.lang);
    c.mute=only_clocks;
    struct Clock {std::wstring text;float y;Color ink;};std::vector<Clock> clocks;
    auto panel=[&](Canvas& c,float x,float ph,float pw=304) {
        c.background(x,0,pw,ph,Color(255,12,12,14));
        if(!cfg.border)return;
        c.line(x,0,x+pw,0,Color(190,163,51,44));c.line(x,ph-1,x+pw,ph-1,Color(100,93,68,52));
        c.line(x,0,x,ph,Color(100,103,91,74));c.line(x+pw-1,0,x+pw-1,ph,Color(100,103,91,74));
    };
    if(!only_clocks){panel(c,main_x,float(h),float(st.valid?304:logical_width));if(side)panel(c,inventory_x,float(inventory_height));}
    c.g.TranslateTransform(main_x,0);
    auto draw_inventory=[&](Canvas& c,float y) {
            c.heading(cfg.words[5],y);y+=30;
            if(fixed.id) {
                c.background(18,y,268,fixed_height,Color(90,31,28,28));c.line(18,y,286,y,Color(150,66,52,45));
                if(fixed_label.icon)c.icon(fixed.id,23,y+(fixed_height-25)*.5f,fixed_label.icon-6,25);
                const float tx=24+fixed_label.icon,available=256-fixed_label.icon;
                c.item_text(fixed_label.lines,tx,y+1,available,13,c.cream,item_line);
                if(fixed.counted)c.text(cv_srt_i18n::quantity(fixed),tx,y+1+fixed_label.lines.size()*item_line,available,12,c.dim,false,true,false,15);
                y+=fixed_height+6;
            }
            c.background(18,y,268,equipped_height,Color(100,55,43,23));c.line(18,y,286,y,c.gold);
            if(equipped_icon)c.icon(equipped.id,25,y+(equipped_height-32)*.5f,equipped_icon-8,32);
            const auto loaded=cv_srt_i18n::quantity(equipped);
            c.text(upper(cfg.words[6]),25+equipped_icon,y+1,250-equipped_icon-(loaded.empty()?0:66),13,c.gold,false,false,false,20);
            if(!loaded.empty())c.text(loaded,217,y+1,58,14,equipped.quantity==0&&!equipped.infinite?Color(255,227,100,97):c.gold,false,true,false,20);
            c.item_text(equipped_lines,25+equipped_icon,y+20,250-equipped_icon,14,c.cream,equipped_line);
            y+=equipped_height+8;
            for(const auto& tile:grid) {
                const auto& item=st.inventory[tile.index];const auto& name=labels[tile.index];
                const float x=18+(tile.slot%2)*138.f,top=y+row_top[tile.slot/2],th=row_height[tile.slot/2];
                const float tw=tile.wide==2?268.f:130.f;const bool selected=st.equipped==tile.index+1;
                c.background(x,top,tw,th,Color(90,31,28,28));c.line(x,top,x+tw,top,selected?c.gold:Color(150,66,52,45));
                if(name.icon)c.icon(item.id,x+5,top+(th-25)*.5f,name.icon-6,25);
                const float tx=x+6+name.icon,available=tw-12-name.icon;
                c.item_text(name.lines,tx,top+1,available,13,item.id?c.cream:c.dim,item_line);
                if(item.id&&item.counted)c.text(cv_srt_i18n::quantity(item),tx,top+1+name.lines.size()*item_line,available,12,selected?c.gold:c.dim,false,true,false,15);
            }
    };
    float ecg_y=-1,hp_y=-1,hp_ratio=0;uint32_t ecg_color=0;int ecg_cond=SRT_FINE;
    float y=12;
    if(!st.valid) {
        c.text(cfg.words[13],16,5,logical_width-32,14,c.cream,false,false,false,34);
    } else {
        if(cfg.name) {const float photo=c.character(st.character,18,y)?32.f:0.f;c.text(character_name(st.character),18+photo,y,268-photo,17,c.cream,true,false,false,24);c.line(18,y+25,286,y+25,Color(255,67,39,35));y+=28;}
        static const uint32_t colors[]={0xff2cd464,0xfff2c226,0xffff7a1a,0xffff1e26,0xffc428ff,0xffc428ff,0xffcc2222};
        const int condition=std::clamp(st.condition,0,6);const Color state_color(colors[condition]);
        if(cfg.health) {
            const float ratio=st.maximum>0?float(st.hp)/st.maximum:0;
            const int pct=int(std::clamp(ratio,0.f,1.f)*100+.5f);
            c.text(upper(cfg.words[0]),18,y,62,13,c.dim,true,false,false,28);
            c.text(number(st.hp)+L" / "+number(st.maximum),80,y,137,24,c.cream,false,true,true,28);
            c.text(number(pct)+L"%",222,y,64,17,state_color,false,true,false,28);
            c.bar(18,y+32,268,12,ratio,state_color);
            hp_y=y+32;hp_ratio=std::clamp(ratio,0.f,1.f);
            const int word=condition==SRT_FINE?7:condition<=SRT_WARNING?8:condition==SRT_DANGER?9:(condition==SRT_POISON||condition==SRT_GAS)?10:12;
            c.text(upper(cfg.words[word]),196,y+57,90,14,state_color,true,false,false,34,false,false,false,true);
            ecg_y=y+74;ecg_color=state_color.GetValue();ecg_cond=condition;
            // Recessed dark CRT screen + state-tinted oscilloscope grid + subtle scanlines
            c.box(17,y+54,168,38,Color(215,7,9,10));
            c.box(17,y+54,168,1,Color(45,225,214,200));c.box(17,y+91,168,1,Color(45,225,214,200));
            c.box(17,y+54,1,38,Color(45,225,214,200));c.box(184,y+54,1,38,Color(45,225,214,200));
            const Color grid_c(34,state_color.GetR(),state_color.GetG(),state_color.GetB());
            for(int row=-1;row<=1;row++)c.line(18,y+74+row*12.f,184,y+74+row*12.f,row==0?Color(48,state_color.GetR(),state_color.GetG(),state_color.GetB()):grid_c,.6f);
            for(int col=1;col<10;col++)c.line(18+col*16.6f,y+55,18+col*16.6f,y+91,grid_c,.5f);
            for(int sy=56;sy<91;sy+=3)c.box(18,y+float(sy),166,1,Color(42,0,0,0));
            y+=104;
        }
        if(cfg.time||cfg.lrt) {
            if(cfg.name||cfg.health)c.line(18,y,286,y,Color(255,67,39,35));
            if(cfg.time) {
                c.text(upper(cfg.words[1]),18,y+3,125,13,c.dim,true,false,false,30);
                wchar_t time[40];swprintf(time,40,L"%02u:%02u:%02u",st.seconds/3600,(st.seconds/60)%60,st.seconds%60);
                clocks.push_back({time,y+3,c.cream});y+=cfg.lrt?36:40;
            }
            if(cfg.lrt) {
                c.text(upper(cfg.words[17]),18,y+3,125,13,c.dim,true,false,false,30);
                wchar_t lrt[40];swprintf(lrt,40,L"%02u:%02u:%02u",st.lrt_seconds/3600,(st.lrt_seconds/60)%60,st.lrt_seconds%60);
                clocks.push_back({lrt,y+3,st.loading?c.dim:c.gold});y+=40;
            }
        }
        if(cfg.stats) {
            const int n[]={st.saves,st.retry,st.fas};const std::wstring names[]={cfg.words[2],cfg.words[3],L"F.A.S."};
            for(int i=0;i<3;i++) {float x=18+i*92.f;c.text(names[i],x,y,86,13,c.dim,false,false,false,19);c.text(number(n[i]),x,y+17,86,20,c.cream,false,false,true,25);}
            y+=45;
        }
        if(cfg.hits) {
            if(cfg.stats||cfg.time||cfg.lrt||cfg.health||cfg.name)c.line(18,y,286,y,Color(255,67,39,35));
            const int li=std::clamp(int(cfg.lang),0,12);
            static const wchar_t* const kHitsLbl[13]={L"Golpes",L"Hits",L"Golpes",L"\u88ab\u30c0\u30e1",L"Coups",L"Treffer",L"Colpi",L"Trafienia",L"Darbe",L"\u0636\u0631\u0628\u0627\u062a",L"\u53d7\u51fb",L"\ud53c\uaca9",L"\u0423\u0434\u0430\u0440\u044b"};
            static const wchar_t* const kNoDmgLbl[13]={L"SEM DANO",L"NO DAMAGE",L"SIN DA\u00d1O",L"\u30ce\u30fc\u30c0\u30e1",L"SANS D\u00c9G\u00c2T",L"KEIN SCHADEN",L"NESSUN DANNO",L"BEZ OBRA\u017bE\u0143",L"HASARSIZ",L"\u0628\u0644\u0627 \u0636\u0631\u0631",L"\u65e0\u4f24",L"\ub178 \ub370\ubbf8\uc9c0",L"\u0411\u0415\u0417 \u0423\u0420\u041e\u041d\u0410"};
            static const wchar_t* const kDmgLbl[13]={L"Dano",L"Damage",L"Da\u00f1o",L"\u30c0\u30e1\u30fc\u30b8",L"D\u00e9g\u00e2ts",L"Schaden",L"Danno",L"Obra\u017cenia",L"Hasar",L"\u0636\u0631\u0631",L"\u4f24\u5bb3",L"\ud53c\ud574",L"\u0423\u0440\u043e\u043d"};
            const Color ok_c(255,44,212,100), hit_c(255,232,74,70), dmg_c(255,227,100,97);
            c.text(kHitsLbl[li],18,y+3,110,13,c.dim,false,false,false,18);
            c.text(number(st.hits),18,y+19,110,20,st.hits==0?ok_c:hit_c,false,false,false,24);
            if(st.hits==0) {
                c.text(kNoDmgLbl[li],130,y+15,156,15,ok_c,true,true,false,24);
            } else {
                c.text(kDmgLbl[li],130,y+3,156,13,c.dim,false,true,false,18);
                c.text(L"-"+number(st.damage_taken),130,y+19,156,20,dmg_c,false,true,false,24);
            }
            y+=44;
        }
        if(cfg.enemies) {
            c.heading(cfg.words[4],y);y+=28;
            if(!count) {c.text(L"—",18,y,268,14,c.dim,false,false,false,24);y+=39;}
            for(int i=0;i<count;i++) {
                const auto& e=shown[i];
                if(const Boss* b=boss(e.type)) {
                    // Bosses have their own custom illustrated bar: skip the square portrait,
                    // centre BOSS (and Alexia's phase) + boss name right above the bar's centre emblem.
                    const Color gold(255,201,162,74);
                    const float card_h=boss_card_h(e.type);
                    c.background(18,y,268,card_h,Color(255,28,20,12));
                    const float ratio=e.maximum?std::clamp(float(e.hp)/e.maximum,0.f,1.f):0;
                    const std::wstring pct=number(int(ratio*100+.5f))+L"%",life=number(e.hp)+L" / "+number(e.maximum);
                    std::wstring title=upper(cfg.words[15]);
                    if(b->phase) {
                        static const wchar_t* roman[]={L"I",L"II",L"III"};
                        title+=L" · "+upper(cfg.words[16])+L" "+roman[b->phase-1];
                    }
                    c.text(title,18,y+3,268,11,gold,true,false,false,15,false,false,true);
                    c.text(upper(cv_srt_i18n::enemy(b->phase?12:e.type,cfg.lang)),18,y+18,268,17.5f,c.cream,false,false,true,24,false,true,true,true);
                    if(atlas.find_small(e.type)) {
                        const BarArt& sa=boss_small_art(e.type);
                        const float bar_y=y+44,under=bar_y+art_height(sa,268)*(sa.cy+sa.ch+20.f)/sa.h;
                        panel_bars.push_back({main_x+18,bar_y,ratio,e.type});
                        // Drawn in panel_layer.over so % and HP ALWAYS sit ABOVE the boss frame!
                        panel_boss_texts.push_back({under,pct,life});
                    } else {
                        c.bar(26,y+56,252,12,ratio,Color(255,184,50,42));
                        c.text(pct,26,y+72,80,12,gold,false,false,false,17);
                        c.text(life,168,y+72,110,12,Color(255,222,116,107),false,true,false,17);
                    }
                    y+=card_h+6.f;continue;
                }
                Bitmap* image=enemy_photo(e.type);const float ex=image?56.f:18.f;
                if(image)c.photo(image,18,y+1,32,Color(255,67,39,35));
                c.text(cv_srt_i18n::enemy(e.type,cfg.lang),ex,y,169-ex,14,c.cream,false,false,false,22);
                const std::wstring hp=number(e.hp)+L" / "+number(e.maximum);
                c.text(hp,171,y,115,14,Color(255,222,116,107),false,true,false,22);
                c.bar(ex,y+22,286-ex,11,e.maximum?float(e.hp)/e.maximum:0,Color(255,163,51,44));y+=39;
            }
        }
        if(inventory&&!split) {
            if(side) {y=12;c.g.TranslateTransform(inventory_x-main_x,0);} else y+=4;
            draw_inventory(c,y);
            if(side)c.g.TranslateTransform(main_x-inventory_x,0);
        }
        c.text(L"SRT · CODE:VERONICA",18,float(h-(credit_wrap?41:25)),credit_wrap?268:156,12,c.dim,false,false,false,22);
        c.text(cfg.credit,credit_wrap?18:178,float(h-25),credit_wrap?268:108,12,c.cream,false,true,false,22);
    }
    if(only_clocks) {copy_pixels(*kept.panel,c.bitmap);c.mute=false;}
    else if(st.valid) {
        c.g.Flush(FlushIntentionSync);
        kept.panel=std::make_unique<Bitmap>(int(c.bitmap.GetWidth()),int(c.bitmap.GetHeight()),PixelFormat32bppARGB);
        if(!copy_pixels(c.bitmap,*kept.panel))kept.panel.reset();
        kept.state=still;kept.cfg=cfg;kept.w=width;kept.h=height;
    } else kept.panel.reset();
    for(const auto& clock:clocks)c.text(clock.text,143,clock.y,143,23,clock.ink,false,true,true,30);
    // The boss bar in the middle of the screen: its words as cached quads, its
    // art as images, at the top or the bottom, centred.
    if(centre) {
        const Boss* b=boss(centre_boss.type);
        Canvas cc(int(centre_w),int(std::ceil(centre_h))+2,centre_scale,0,cfg.lang);
        const Color gold(255,201,162,74);
        const float ratio=centre_boss.maximum?std::clamp(float(centre_boss.hp)/centre_boss.maximum,0.f,1.f):0;
        const float art_h=art_height(active_wide,centre_w);
        const float under=centre_name+art_h*(active_wide.cy+active_wide.ch+28.f)/active_wide.h;
        const float name_y=std::clamp(2.f+art_h*active_wide.center_top/active_wide.h-2.f,0.f,centre_name+26.f);
        const float num_l=centre_w*0.22f,num_r=centre_w*0.78f;
        cc.text(engraved(upper(cv_srt_i18n::enemy(b->phase?12:centre_boss.type,cfg.lang))),0,name_y,centre_w,26.5f,cc.cream,false,false,true,centre_name,false,true,true);
        cc.text(number(int(ratio*100+.5f))+L"%",num_l,under,140,20.f,cc.cream,false,false,true,26);
        cc.text(number(centre_boss.hp)+L" / "+number(centre_boss.maximum),num_r-200,under,200,20.f,cc.cream,false,true,true,26);
        if(b->phase) {
            static const wchar_t* roman[]={L"I",L"II",L"III"};
            cc.text(upper(cfg.words[16])+L" "+roman[b->phase-1],centre_w*.5f-120,under,240,13,gold,true,false,false,26,false,true,true);
        }
        if(!atlas.wide.ok)cc.bar(centre_w*.1f,centre_name+art_h*.45f,centre_w*.8f,art_h*.2f,ratio,Color(255,184,50,42));
        const float cw=std::ceil(centre_w*centre_scale),ch=std::ceil(centre_h*centre_scale);
        const float cx=std::round(centre_left+(centre_right-centre_left-cw)*.5f);
        const float cy=cfg.boss_bar==2?std::round(float(height)-ch-12*centre_scale):std::round(12*centre_scale);
        top_boss_bottom.store(cfg.boss_bar==1?(cy+ch):0.f,std::memory_order_relaxed);
        rasterize(cc.bitmap,cx,cy,centre_layer.base,20000);
        if(atlas.wide.ok)place_bar(centre_layer,atlas.wide,cx,cy+std::round(centre_name*centre_scale),ratio,centre_scale,centre_boss.type,true);
    } else {
        top_boss_bottom.store(0.f,std::memory_order_relaxed);
    }
    // Rasterize at final back-buffer resolution: never point-scale the text.
    const int pw=int(c.bitmap.GetWidth()),ph=int(c.bitmap.GetHeight());
    const float x0=cfg.free?cv_srt_layout::position(float(width),float(pw),cfg.main_x):(cfg.corner==1||cfg.corner==3)?float(width)-16-pw:16.f;
    const float y0=cfg.free?cv_srt_layout::position(float(height),float(ph),cfg.main_y):cfg.corner>=2?float(height)-16-ph:16.f;
    const size_t budget=120000-size_t(166*scale)*6-centre_layer.base.size();
    if(panel_on) {
        rasterize(c.bitmap,x0,y0,panel_layer.base,split?budget/2:budget);
        if(!panel_boss_texts.empty()) {
            Canvas co(logical_width,h,scale,0,cfg.lang);
            co.g.TranslateTransform(main_x,0);
            for(const auto& bt:panel_boss_texts) {
                co.text(bt.pct,68,bt.under,80,12.5f,co.cream,false,false,true,18);
                co.text(bt.life,126,bt.under,110,12.5f,co.cream,false,true,true,18);
            }
            rasterize(co.bitmap,x0,y0,panel_layer.over,12000);
        }
    }
    const size_t inventory_budget=budget-panel_layer.base.size();
    if(split&&kept.inventory_ok&&kept.inventory.size()<=inventory_budget&&kept.inventory_w==width&&kept.inventory_h==height&&
       kept.equipped==st.equipped&&!std::memcmp(kept.items,st.inventory,sizeof kept.items)&&kept.inventory_cfg==cfg) {
        inventory_layer.base=kept.inventory;panel_bounds[1]=kept.inventory_bounds;
    } else if(split) {
        float iscale=float(height)/900.f*cfg.inventory_scale/100.f;
        iscale=std::min({iscale,float(height-32)/inventory_height,float(width-32)/304.f});
        Canvas ic(304,inventory_height,iscale,cfg.opacity,cfg.lang);
        panel(ic,0,float(inventory_height));draw_inventory(ic,12);
        const float ix=cv_srt_layout::position(float(width),float(ic.bitmap.GetWidth()),cfg.inv_x);
        const float iy=cv_srt_layout::position(float(height),float(ic.bitmap.GetHeight()),cfg.inv_y);
        kept.inventory_ok=rasterize(ic.bitmap,ix,iy,inventory_layer.base,inventory_budget);
        panel_bounds[1]={ix,iy,float(ic.bitmap.GetWidth()),float(ic.bitmap.GetHeight())};
        kept.inventory=inventory_layer.base;kept.inventory_bounds=panel_bounds[1];kept.inventory_w=width;kept.inventory_h=height;
        kept.equipped=st.equipped;std::memcpy(kept.items,st.inventory,sizeof kept.items);kept.inventory_cfg=cfg;
    }
    panel_bounds[0]={x0,y0,panel_on?float(pw):0.f,panel_on?float(ph):0.f};
    layout_width=width;layout_height=height;
    base_gen++;
    for(const auto& bar:panel_bars)   // on the same pixel grid as the cache
        if(const BarImages* img=atlas.find_small(bar.type))
            place_bar(panel_layer,*img,std::round(x0+bar.x*scale),std::round(y0+bar.y*scale),bar.ratio,scale,bar.type,false);
    pulse={};hp_fx={};
    if(ecg_y>=0&&panel_on)pulse={std::round(x0+(main_x+18)*scale),std::round(y0+ecg_y*scale),std::floor(166*scale),scale,ecg_color,ecg_cond,st.condition==SRT_DEAD};
    if(hp_y>=0&&panel_on)hp_fx={std::round(x0+(main_x+18)*scale),std::round(y0+hp_y*scale),std::floor(268*scale),std::max(1.f,std::round(12*scale)),hp_ratio,scale,ecg_cond,true};
    const size_t fx=panel_layer.fx.size()+centre_layer.fx.size();
    if(!layout_worker)quads.reserve(panel_layer.base.size()+centre_layer.base.size()+inventory_layer.base.size()+size_t(pulse.w)*6+size_t(48*scale)+fx*size_t(8+48*std::max(scale,centre_scale))+160);
}
}
// ---- The SRT in a window of its own (SRT_WINDOW=1) ------------------------
// The same quads, rasterised on the CPU into a premultiplied 32-bit image and
// shown by a borderless, always-on-top layered window that can be dragged
// anywhere. Its position is kept in cv_launcher.ini ([srt] janela_x/y).
// The render thread builds the image; the window's own thread shows it.
namespace srt_window {
constexpr UINT WM_SRT_SHOW=WM_APP+1,WM_SRT_HIDE=WM_APP+2,WM_SRT_RESET=WM_APP+3;
struct Presenter {
int index;
explicit Presenter(int index):index(index) {}
SRWLOCK lock=SRWLOCK_INIT;
std::vector<uint32_t> shared;int shared_w=0,shared_h=0;   // under lock
HWND hwnd=nullptr;volatile LONG started=0;
// Find only this process's game window: another running region must not own us.
HWND game_window() {
    HWND found=nullptr;
    EnumWindows([](HWND w,LPARAM data)->BOOL {
        DWORD pid=0;GetWindowThreadProcessId(w,&pid);
        if(pid!=GetCurrentProcessId())return TRUE;
        wchar_t name[64]{};GetClassNameW(w,name,64);
        if(wcscmp(name,L"ps3recomp_d3d12"))return TRUE;
        *reinterpret_cast<HWND*>(data)=w;return FALSE;
    },reinterpret_cast<LPARAM>(&found));
    return found;
}
void keep_above_game() {
    const HWND game=game_window();if(!game)return;
    // An owned top-level window stays above its owner when the game is raised
    // or switches between windowed/fullscreen. APPWINDOW keeps OBS discovery.
    if(GetWindow(hwnd,GW_OWNER)!=game)
        SetWindowLongPtrW(hwnd,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(game));
    if(GetForegroundWindow()!=game||IsIconic(game))return;
    if(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST) {
        for(HWND above=GetWindow(game,GW_HWNDPREV);above;above=GetWindow(above,GW_HWNDPREV))
            if(above==hwnd)return; // already in the right order; do not reorder every frame
    }
    SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
}
// The panel's border also turns off the thin rim Windows 11 draws around
// the window; applied by the window's thread when it changes.
volatile bool border=true;int border_shown=-1;
const wchar_t* xkey() const {return index?L"janela_inventario_x":L"janela_x";}
const wchar_t* ykey() const {return index?L"janela_inventario_y":L"janela_y";}
void apply_border() {
    if(border_shown==int(border))return;border_shown=int(border);
    using SetAttr=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
    static const SetAttr set=SetAttr(GetProcAddress(LoadLibraryW(L"dwmapi.dll"),"DwmSetWindowAttribute"));
    const DWORD colour=border?0xFFFFFFFFu:0xFFFFFFFEu;   // DWMWA_COLOR_DEFAULT / DWMWA_COLOR_NONE
    if(set)set(hwnd,34,&colour,sizeof colour);           // DWMWA_BORDER_COLOR
}
std::vector<uint32_t> base,frame;int bw=0,bh=0;float bx=0,by=0;uint64_t cached_gen=0;

std::wstring ini() {
    wchar_t exe[MAX_PATH];GetModuleFileNameW(nullptr,exe,MAX_PATH);
    std::wstring path(exe);const size_t slash=path.find_last_of(L"\\/");
#ifdef CV_MFC_STAGE_AB
    return (slash==std::wstring::npos?std::wstring():path.substr(0,slash+1))+L"cv_launcher_mfc_ab.ini";
#else
    return (slash==std::wstring::npos?std::wstring():path.substr(0,slash+1))+L"cv_launcher.ini";
#endif
}
void save_position() {
    RECT r;if(!GetWindowRect(hwnd,&r))return;
    const std::wstring path=ini();
    WritePrivateProfileStringW(L"srt",xkey(),std::to_wstring(r.left).c_str(),path.c_str());
    WritePrivateProfileStringW(L"srt",ykey(),std::to_wstring(r.top).c_str(),path.c_str());
}
POINT initial_position(int panel_w=304,int panel_h=400) {
    const std::wstring path=ini();wchar_t bx_[32],by_[32];
    GetPrivateProfileStringW(L"srt",xkey(),L"",bx_,32,path.c_str());GetPrivateProfileStringW(L"srt",ykey(),L"",by_,32,path.c_str());
    if(bx_[0]&&by_[0]) {
        POINT p{_wtoi(bx_),_wtoi(by_)};
        if(MonitorFromPoint(POINT{p.x+20,p.y+20},MONITOR_DEFAULTTONULL))return p;   // still on a monitor
    }
    // In free mode the launcher's preview is relative to the game's client
    // area. Explicit desktop positions from a hand-drag still take priority.
    bool free;int nx,ny;
    AcquireSRWLockShared(&config_lock);free=config.free;
    nx=index?config.inv_x:config.main_x;ny=index?config.inv_y:config.main_y;ReleaseSRWLockShared(&config_lock);
    const HWND game_area=game_window();RECT client{};POINT origin{};
    if(free&&game_area&&GetClientRect(game_area,&client)&&ClientToScreen(game_area,&origin))
        return POINT{origin.x+LONG(cv_srt_layout::position(float(client.right),float(panel_w),nx)),origin.y+LONG(cv_srt_layout::position(float(client.bottom),float(panel_h),ny))};
    // First time: just right of the game window, or its top-left corner.
    RECT g;HWND game=game_window();
    if(game&&GetWindowRect(game,&g)) {
        HMONITOR m=MonitorFromWindow(game,MONITOR_DEFAULTTONEAREST);MONITORINFO mi{sizeof mi};GetMonitorInfoW(m,&mi);
        if(g.right+340<=mi.rcWork.right)return POINT{g.right+8,g.top};
        return POINT{index?std::max(g.left+16,g.right-340):g.left+16,g.top+40};
    }
    return POINT{index?380:40,40};
}
bool needs_initial_position=true;
void show() {
    std::vector<uint32_t> px;int w,h;
    AcquireSRWLockShared(&lock);px=shared;w=shared_w;h=shared_h;ReleaseSRWLockShared(&lock);
    if(!w||!h)return;
    apply_border();
    if(needs_initial_position) {
        const POINT p=initial_position(w,h);SetWindowPos(hwnd,nullptr,p.x,p.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);needs_initial_position=false;
    }
    BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    void* bits=nullptr;HDC screen=GetDC(nullptr),mem=CreateCompatibleDC(screen);
    HBITMAP dib=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
    if(dib) {
        std::memcpy(bits,px.data(),size_t(w)*h*4);
        HGDIOBJ old=SelectObject(mem,dib);
        SIZE size{w,h};POINT src{0,0};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd,screen,nullptr,&size,mem,&src,0,&blend,ULW_ALPHA);
        SelectObject(mem,old);DeleteObject(dib);
    }
    DeleteDC(mem);ReleaseDC(nullptr,screen);
    keep_above_game();
    if(!IsWindowVisible(hwnd))ShowWindow(hwnd,SW_SHOWNOACTIVATE);
}
// Dragged by hand (button down anywhere, move, release): the system move
// loop would activate the window and take the keyboard from the game.
POINT grab{};bool dragging=false;
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    auto* self=reinterpret_cast<Presenter*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {
        self=static_cast<Presenter*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd=w;SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
    }
    return self?self->message(w,msg,wp,lp):DefWindowProcW(w,msg,wp,lp);
}
LRESULT message(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;         // never take the game's focus
    case WM_LBUTTONDOWN: {
        POINT c;GetCursorPos(&c);RECT r;GetWindowRect(w,&r);
        grab={c.x-r.left,c.y-r.top};dragging=true;SetCapture(w);return 0;
    }
    case WM_MOUSEMOVE:
        if(dragging) {POINT c;GetCursorPos(&c);SetWindowPos(w,nullptr,c.x-grab.x,c.y-grab.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}
        return 0;
    case WM_LBUTTONUP:case WM_CAPTURECHANGED:
        if(dragging) {dragging=false;if(msg==WM_LBUTTONUP)ReleaseCapture();save_position();}
        return 0;
    case WM_SRT_SHOW:show();return 0;
    case WM_SRT_HIDE:ShowWindow(w,SW_HIDE);return 0;
    case WM_SRT_RESET: {
        needs_initial_position=true;return 0;
    }
    case WM_CLOSE:return 0;                             // closes with the game
    }
    return DefWindowProcW(w,msg,wp,lp);
}
static DWORD WINAPI thread(LPVOID data) {return static_cast<Presenter*>(data)->run();}
DWORD run() {
    WNDCLASSEXW wc{sizeof wc};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
    wc.hCursor=LoadCursor(nullptr,IDC_SIZEALL);wc.lpszClassName=L"cv_srt_window";
    wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));RegisterClassExW(&wc);   // the game's icon, if any
    const POINT p=initial_position();
    // A normal top-level window (in the taskbar), so OBS's window capture
    // lists it as "SRT · Code: Veronica".
    hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_APPWINDOW|WS_EX_NOACTIVATE,L"cv_srt_window",index?L"SRT · Inventory · Code: Veronica":L"SRT · Code: Veronica",
                         WS_POPUP,p.x,p.y,16,16,game_window(),nullptr,wc.hInstance,this);
    MSG m;while(GetMessageW(&m,nullptr,0,0)>0) {TranslateMessage(&m);DispatchMessageW(&m);}
    return 0;
}
void hide() {if(hwnd&&IsWindowVisible(hwnd))PostMessageW(hwnd,WM_SRT_HIDE,0,0);}
// Over in premultiplied BGRA, one quad or one image at a time, in order.
void fill(std::vector<uint32_t>& img,int w,int h,const rsx_ui_quad& q) {
    const uint32_t a=q.argb>>24;if(!a)return;
    const int x0=std::max(0,int(std::floor(q.x-bx))),y0=std::max(0,int(std::floor(q.y-by)));
    const int x1=std::min(w,int(std::ceil(q.x-bx+q.w))),y1=std::min(h,int(std::ceil(q.y-by+q.h)));
    const uint32_t r=(q.argb>>16&255)*a/255,g=(q.argb>>8&255)*a/255,b=(q.argb&255)*a/255,inv=255-a;
    for(int y=y0;y<y1;y++) {
        uint32_t* row=img.data()+size_t(y)*w;
        for(int x=x0;x<x1;x++) {
            const uint32_t d=row[x];
            row[x]=(a+((d>>24)*inv)/255)<<24|(r+((d>>16&255)*inv)/255)<<16|(g+((d>>8&255)*inv)/255)<<8|(b+((d&255)*inv)/255);
        }
    }
}
// An image of the atlas, supporting both 1:1 sprites and scaled/tinted glow sprites.
void blit(std::vector<uint32_t>& img,int w,int h,const rsx_ui_sprite& s) {
    const int sx0=int(std::lround(s.u0*atlas.w)),sy0=int(std::lround(s.v0*atlas.h));
    const int src_w=std::max(1,int(std::lround((s.u1-s.u0)*atlas.w))),src_h=std::max(1,int(std::lround((s.v1-s.v0)*atlas.h)));
    const int dx=int(std::lround(s.x-bx)),dy=int(std::lround(s.y-by)),sw=int(std::lround(s.w)),sh=int(std::lround(s.h));
    if(sw<=0||sh<=0)return;
    const uint32_t ta=(s.argb>>24)&255,tr=(s.argb>>16)&255,tg=(s.argb>>8)&255,tb=s.argb&255;
    if(!ta)return;
    for(int y=std::max(0,-dy);y<sh&&dy+y<h;y++) {
        const int sy=sy0+(y*src_h)/sh;if(sy<0||sy>=int(atlas.h))continue;
        const uint32_t* src=atlas.rgba.data()+size_t(sy)*atlas.w;uint32_t* row=img.data()+size_t(dy+y)*w+dx;
        for(int x=std::max(0,-dx);x<sw&&dx+x<w;x++) {
            const int sx=sx0+(x*src_w)/sw;if(sx<0||sx>=int(atlas.w))continue;
            const uint32_t c=src[sx],a=((c>>24)*ta)/255;if(!a)continue;
            const uint32_t r=(((c&255)*tr)/255*a)/255,g=((((c>>8)&255)*tg)/255*a)/255,b=((((c>>16)&255)*tb)/255*a)/255,inv=255-a,d=row[x];
            row[x]=(a+((d>>24)*inv)/255)<<24|(r+((d>>16&255)*inv)/255)<<16|(g+((d>>8&255)*inv)/255)<<8|(b+((d&255)*inv)/255);
        }
    }
}
// The design's quads and images -> the window. The cached quads are
// rasterised again only when the layout was rebuilt; the images and the
// animated quads go over a copy each frame.
void present(const rsx_ui_quad* q,uint32_t count,const rsx_ui_sprite* s,uint32_t ns) {
    if(!InterlockedExchange(&started,1))CloseHandle(CreateThread(nullptr,0,thread,this,0,nullptr));
    if(!count&&!ns){hide();return;}
    if(!hwnd)return;
    if(cached_gen!=base_gen) {
        cached_gen=base_gen;
        float x0=1e9f,y0=1e9f,x1=0,y1=0;
        for(uint32_t i=0;i<count;i++) {x0=std::min(x0,q[i].x);y0=std::min(y0,q[i].y);x1=std::max(x1,q[i].x+q[i].w);y1=std::max(y1,q[i].y+q[i].h);}
        for(uint32_t i=0;i<ns;i++) {x0=std::min(x0,s[i].x);y0=std::min(y0,s[i].y);x1=std::max(x1,s[i].x+s[i].w);y1=std::max(y1,s[i].y+s[i].h);}
        bx=std::floor(x0);by=std::floor(y0);bw=std::max(1,int(std::ceil(x1-bx)));bh=std::max(1,int(std::ceil(y1-by)));
        base.assign(size_t(bw)*bh,0x01000000u);   // alpha 1: invisible, but the whole rectangle takes the mouse
        for(size_t i=0;i<std::min<size_t>(base_count,count);i++)fill(base,bw,bh,q[i]);
    }
    frame=base;size_t k=0;
    for(size_t i=base_count;i<=count;i++) {
        while(k<ns&&s[k].after<=i)blit(frame,bw,bh,s[k++]);
        if(i<count)fill(frame,bw,bh,q[i]);
    }
    AcquireSRWLockExclusive(&lock);shared.swap(frame);shared_w=bw;shared_h=bh;ReleaseSRWLockExclusive(&lock);
    PostMessageW(hwnd,WM_SRT_SHOW,0,0);
}
void reset() {
    const auto path=ini();WritePrivateProfileStringW(L"srt",xkey(),nullptr,path.c_str());WritePrivateProfileStringW(L"srt",ykey(),nullptr,path.c_str());
    if(hwnd)PostMessageW(hwnd,WM_SRT_RESET,0,0);
}
};
Presenter main_panel{0},inventory_panel{1};
void hide() {main_panel.hide();inventory_panel.hide();}
}
extern "C" void cv_srt_configure_env() {
    Config c;c.game_root=utf8(std::getenv("PS3_VFS_ROOT"));c.enabled=env_int("SRT",0)!=0;c.name=env_int("SRT_NAME",1)!=0;c.health=env_int("SRT_HEALTH",1)!=0;
    c.time=env_int("SRT_TIME",1)!=0;c.lrt=env_int("SRT_LRT",0)!=0;c.stats=env_int("SRT_STATS",1)!=0;c.hits=env_int("SRT_HITS",0)!=0;c.inventory=env_int("SRT_INVENTORY",0)!=0;
    if(const char* where=std::getenv("SRT_INVENTORY_POS"))c.inventory_below=!strcmp(where,"below");
    c.enemies=std::clamp(env_int("SRT_ENEMIES",3),0,99);if(c.enemies>5&&c.enemies!=99)c.enemies=5;
    c.opacity=std::clamp(env_int("SRT_OPACITY",70),0,100);
    c.scale=std::clamp(env_int("SRT_SCALE",100),50,200);
    const char* corner=std::getenv("SRT_CORNER");if(corner)c.corner=!strcmp(corner,"tr")?1:!strcmp(corner,"bl")?2:!strcmp(corner,"br")?3:0;
    // In its own window the panel starts at the window's corner; the corner
    // choice only applies over the game.
    c.window=env_int("SRT_WINDOW",0)!=0;if(c.window)c.corner=0;
    c.border=env_int("SRT_BORDER",1)!=0;srt_window::main_panel.border=c.border;srt_window::inventory_panel.border=c.border;
    c.free=env_int("SRT_FREE",1)!=0;c.separate=env_int("SRT_SEPARATE",1)!=0;
    c.inventory_scale=std::clamp(env_int("SRT_INVENTORY_SCALE",100),50,200);
    c.main_x=std::clamp(env_int("SRT_MAIN_X",0),0,1000);c.main_y=std::clamp(env_int("SRT_MAIN_Y",0),0,1000);
    c.inv_x=std::clamp(env_int("SRT_INV_X",1000),0,1000);c.inv_y=std::clamp(env_int("SRT_INV_Y",0),0,1000);
    if(const char* bar=std::getenv("SRT_BOSS_BAR"))c.boss_bar=!strcmp(bar,"top")?1:!strcmp(bar,"bottom")?2:0;
    c.lang=cv_srt_i18n::language(std::getenv("SRT_LANGUAGE"));c.words=cv_srt_i18n::labels(c.lang);
    c.credit=cv_srt_i18n::credit(c.lang);
    const auto credit=utf8(std::getenv("SRT_CREDIT"));if(!credit.empty())c.credit=credit;
    std::wstring words=utf8(std::getenv("SRT_TEXT"));size_t start=0;
    for(auto& word:c.words) {const auto end=words.find(L'|',start);if(start<words.size())word=words.substr(start,end==std::wstring::npos?end:end-start);if(end==std::wstring::npos)break;start=end+1;}
    AcquireSRWLockExclusive(&config_lock);config=std::move(c);generation++;ReleaseSRWLockExclusive(&config_lock);
    if(env_int("SRT_RESET_WINDOWS",0)) {srt_window::main_panel.reset();srt_window::inventory_panel.reset();}
}
namespace {
/* Drawing the panels (GDI+ text, then quads) takes about 7 ms at 1440p, and
 * the clock changes every second: on the render thread that was one late
 * frame a second. The game's overlay has it done here instead and keeps the
 * previous layout on screen until the new one is ready, a frame or two later. */
struct LayoutWorker {
    std::mutex lock;std::condition_variable wake,idle;bool busy=false,done=false,started=false;
    cv_srt_state state{};Config cfg;uint32_t w=0,h=0;uint64_t gen=0;
    Layer panel,centre,inventory;PanelBounds bounds[2];PulseArea pulse_area;HealthBarFx hp;decltype(atlas) art;
    void run() {
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        layout_worker=true;
        for(;;) {
            {std::unique_lock<std::mutex> l(lock);wake.wait(l,[&]{return busy&&!done;});}
            if(seed_atlas) {
                atlas.small_w=in_art.small_w;atlas.wide_w=in_art.wide_w;
                atlas.small_types=in_art.small_types;atlas.wide_type=in_art.wide_type;
                atlas.compact=in_art.compact;atlas.wide=in_art.wide;atlas.glow=in_art.glow;
                atlas.w=in_art.w;atlas.h=in_art.h;atlas.gen=in_art.gen;
                seed_atlas=false;
            }
            build(state,cfg,w,h);
            panel=std::move(panel_layer);centre=std::move(centre_layer);inventory=std::move(inventory_layer);
            bounds[0]=panel_bounds[0];bounds[1]=panel_bounds[1];pulse_area=pulse;hp=hp_fx;
            if(art.gen!=atlas.gen)art=atlas;
            {std::lock_guard<std::mutex> l(lock);done=true;}idle.notify_all();
        }
    }
    bool seed_atlas=false;
    decltype(atlas) in_art;
    bool working() {std::lock_guard<std::mutex> l(lock);return busy;}
    bool ready() {std::lock_guard<std::mutex> l(lock);return busy&&done;}
    void start(const cv_srt_state& st,const Config& c,uint32_t width,uint32_t height,uint64_t g,bool sync_atlas) {
        state=st;cfg=c;w=width;h=height;gen=g;
        if(sync_atlas) {
            in_art.small_w=atlas.small_w;in_art.wide_w=atlas.wide_w;
            in_art.small_types=atlas.small_types;in_art.wide_type=atlas.wide_type;
            in_art.compact=atlas.compact;in_art.wide=atlas.wide;in_art.glow=atlas.glow;
            in_art.w=atlas.w;in_art.h=atlas.h;in_art.gen=atlas.gen;
            seed_atlas=true;
        } else seed_atlas=false;
        {std::lock_guard<std::mutex> l(lock);busy=true;done=false;if(!started) {started=true;std::thread([this]{run();}).detach();}}
        wake.notify_one();
    }
    void finish() {std::lock_guard<std::mutex> l(lock);busy=done=false;}
    void drop() {std::unique_lock<std::mutex> l(lock);if(busy)idle.wait(l,[&]{return done;});busy=done=false;}
    void take() {
        panel_layer=std::move(panel);centre_layer=std::move(centre);inventory_layer=std::move(inventory);
        panel_bounds[0]=bounds[0];panel_bounds[1]=bounds[1];pulse=pulse_area;hp_fx=hp;
        if(art.gen&&art.gen!=atlas.gen&&art.small_w!=atlas.small_w)atlas=art;
        base_gen++;finish();
    }
};
LayoutWorker& worker() {static auto* w=new LayoutWorker;return *w;}
bool layout_async=false;   // only cv_srt_quads (the render thread) sets it, around its call
bool any_boss(const cv_srt_state& s) {for(int i=0;i<std::clamp(s.enemy_count,0,int(CV_SRT_MAX_ENEMIES));i++)if(boss(s.enemies[i].type))return true;return false;}
bool same_boss_types(const cv_srt_state& a,const cv_srt_state& b) {
    uint32_t ma=0,mb=0;
    for(int i=0;i<std::clamp(a.enemy_count,0,int(CV_SRT_MAX_ENEMIES));i++)if(boss(a.enemies[i].type)&&a.enemies[i].type>=0&&a.enemies[i].type<32)ma|=1u<<a.enemies[i].type;
    for(int i=0;i<std::clamp(b.enemy_count,0,int(CV_SRT_MAX_ENEMIES));i++)if(boss(b.enemies[i].type)&&b.enemies[i].type>=0&&b.enemies[i].type<32)mb|=1u<<b.enemies[i].type;
    return ma==mb;
}
// The layout for this state and size (rebuilt only when either changes),
// composed of the panel, the boss bar in the middle, or both.
const rsx_ui_quad* design(const cv_srt_state* state,uint32_t width,uint32_t height,uint32_t* count,bool with_panel,bool with_centre,bool with_inventory=true) {
    *count=0;sprites.clear();if(width<64||height<64)return nullptr;
    Config cfg;uint64_t gen;
    AcquireSRWLockShared(&config_lock);cfg=config;gen=generation;ReleaseSRWLockShared(&config_lock);
    if(!gen) {cv_srt_configure_env();return design(state,width,height,count,with_panel,with_centre,with_inventory);}
    if(!cfg.enabled||(!cfg.name&&!cfg.health&&!cfg.time&&!cfg.lrt&&!cfg.stats&&!cfg.hits&&!cfg.enemies&&!cfg.inventory&&!cfg.boss_bar))return nullptr;
    static cv_srt_state previous{};static uint64_t built=0;static uint32_t w=0,h=0;
    auto& job=worker();
    if(job.ready()) {   // not if anything it was drawn for changed meanwhile
        if(built==gen&&job.gen==gen&&w==width&&h==height&&job.w==w&&job.h==h&&mouse_drag.panel<0&&
           job.cfg.main_x==cfg.main_x&&job.cfg.main_y==cfg.main_y&&job.cfg.inv_x==cfg.inv_x&&job.cfg.inv_y==cfg.inv_y) {previous=job.state;job.take();}
        else job.finish();
    }
    const bool resized=built!=gen||w!=width||h!=height;
    if(resized||std::memcmp(&previous,state,sizeof previous)) {
        const bool boss_atlas_ready=atlas.gen!=0&&same_boss_types(previous,*state);
        const bool can_async=layout_async&&!resized&&mouse_drag.panel<0&&((!any_boss(previous)&&!any_boss(*state))||boss_atlas_ready);
        if(can_async) {
            if(!job.working())job.start(*state,cfg,width,height,gen,boss_atlas_ready&&any_boss(*state));
        } else {
            job.drop();build(*state,cfg,width,height);previous=*state;w=width;h=height;built=gen;
        }
    }
    compose(with_panel,with_centre,with_inventory);*count=uint32_t(quads.size());return quads.data();
}
}

namespace {
// Only the render thread changes these cached layers. Mouse moves translate
// them directly: no text rasterization, file I/O or guest writes while dragging.
void translate_panel(int which,float dx,float dy) {
    Layer& layer=which?inventory_layer:panel_layer;
    for(auto& q:layer.base){q.x+=dx;q.y+=dy;}
    for(auto& q:layer.over){q.x+=dx;q.y+=dy;}
    for(auto& a:layer.art){a.x+=dx;a.y+=dy;}
    for(auto& f:layer.fx){f.x+=dx;f.y+=dy;f.fx+=dx;f.fy+=dy;f.gem_x+=dx;f.gem_y+=dy;}
    if(!which){pulse.x+=dx;pulse.y+=dy;if(hp_fx.active){hp_fx.x+=dx;hp_fx.y+=dy;}}
    panel_bounds[which].x+=dx;panel_bounds[which].y+=dy;base_gen++;
}
void finish_pointer_drag() {
    if(mouse_drag.panel<0)return;
    mouse_drag.panel=-1;
    if(!mouse_drag.dirty)return;
    mouse_drag.dirty=false;
    int mx,my,ix,iy;
    AcquireSRWLockExclusive(&config_lock);
    mx=config.main_x;my=config.main_y;ix=config.inv_x;iy=config.inv_y;positions_pending=true;
    ReleaseSRWLockExclusive(&config_lock);
    _putenv_s("SRT_MAIN_X",std::to_string(mx).c_str());_putenv_s("SRT_MAIN_Y",std::to_string(my).c_str());
    _putenv_s("SRT_INV_X",std::to_string(ix).c_str());_putenv_s("SRT_INV_Y",std::to_string(iy).c_str());
    if(auto notify=position_notify.load())notify(); // launcher thread persists the positions
}
}
extern "C" void cv_srt_set_position_notify(void(*notify)(void)) {position_notify.store(notify);}
extern "C" int cv_srt_take_positions(int* mx,int* my,int* ix,int* iy) {
    AcquireSRWLockExclusive(&config_lock);
    const bool pending=positions_pending;positions_pending=false;
    if(pending){*mx=config.main_x;*my=config.main_y;*ix=config.inv_x;*iy=config.inv_y;}
    ReleaseSRWLockExclusive(&config_lock);return pending;
}
extern "C" void cv_srt_pointer(float x,float y,int down,int active) {
    bool allowed;
    AcquireSRWLockShared(&config_lock);allowed=config.enabled&&config.free&&!config.window&&(config.name||config.health||config.time||config.lrt||config.stats||config.hits||config.enemies||config.inventory);ReleaseSRWLockShared(&config_lock);
    if(!allowed||!active||!layout_width||!layout_height){finish_pointer_drag();mouse_drag.down=down!=0;return;}
    if(down&&!mouse_drag.down) {
        // Inventory is drawn last, so it also gets the click in an overlap.
        const int which=panel_bounds[1].contains(x,y)?1:panel_bounds[0].contains(x,y)?0:-1;
        if(which>=0){mouse_drag.panel=which;mouse_drag.grab_x=x-panel_bounds[which].x;mouse_drag.grab_y=y-panel_bounds[which].y;mouse_drag.dirty=false;}
    }
    if(mouse_drag.panel>=0) {
        const int which=mouse_drag.panel;const auto box=panel_bounds[which];
        const float left=std::round(std::clamp(x-mouse_drag.grab_x,0.f,std::max(0.f,float(layout_width)-box.w)));
        const float top=std::round(std::clamp(y-mouse_drag.grab_y,0.f,std::max(0.f,float(layout_height)-box.h)));
        if(left!=box.x||top!=box.y) {
            translate_panel(which,left-box.x,top-box.y);mouse_drag.dirty=true;
            const int nx=cv_srt_layout::normalized(left,float(layout_width),box.w),ny=cv_srt_layout::normalized(top,float(layout_height),box.h);
            AcquireSRWLockExclusive(&config_lock);
            (which?config.inv_x:config.main_x)=nx;(which?config.inv_y:config.main_y)=ny;
            ReleaseSRWLockExclusive(&config_lock);
        }
        if(!down)finish_pointer_drag();
    }
    mouse_drag.down=down!=0;
}
namespace {
bool game_pointer(float& x,float& y,bool& down) {
    static HWND game=nullptr;static ULONGLONG searched=0;
    if(!IsWindow(game)){
        const auto now=GetTickCount64();if(now-searched<500)return false;searched=now;
        game=srt_window::main_panel.game_window();
    }
    down=(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
    if(!game||GetForegroundWindow()!=game)return false;
    RECT client{};POINT cursor{};
    if(!GetClientRect(game,&client)||client.right<=0||client.bottom<=0||!GetCursorPos(&cursor)||!ScreenToClient(game,&cursor))return false;
    x=cursor.x*float(layout_width)/client.right;y=cursor.y*float(layout_height)/client.bottom;
    return true;
}
void pointer_cursor(float x,float y) {
    CURSORINFO cursor{sizeof cursor};if(!GetCursorInfo(&cursor)||(cursor.flags&CURSOR_SHOWING))return;
    // Borderless mode hides the OS cursor. Keep a small native arrow visible
    // while free placement is enabled, without changing the game's window proc.
    for(int row=0;row<13;row++) {
        const float w=float(row<10?row/2+2:3);
        quads.push_back({x,y+row,w+2,1,0xdd000000,0});
        if(row>0)quads.push_back({x+1,y+row,w,1,0xffe9dfcb,0});
    }
}
}
extern "C" const rsx_ui_quad* cv_srt_design(const cv_srt_state* state,uint32_t width,uint32_t height,uint32_t* count) {
    return design(state,width,height,count,true,true);
}
extern "C" float cv_srt_top_boss_bottom(void) { return top_boss_bottom.load(std::memory_order_relaxed); }
extern "C" int cv_srt_pause_poll(void) {
    bool allowed=false;uint64_t gen=0;
    AcquireSRWLockShared(&config_lock);
    gen=generation;
    allowed=config.enabled&&config.free&&!config.window&&(config.name||config.health||config.time||config.lrt||config.stats||config.enemies||config.inventory);
    ReleaseSRWLockShared(&config_lock);
    static uint64_t seen_gen=0;
    if(gen!=seen_gen) { seen_gen=gen; return 1; }
    if(!allowed||!layout_width||!layout_height)return 0;
    static bool was_active=false,was_down=false;
    static float prev_x=-1.f,prev_y=-1.f;
    static ULONGLONG last_move=0;
    float x=0,y=0;bool down=false;
    const bool active=game_pointer(x,y,down);
    if(!active&&!was_active&&mouse_drag.panel<0)return 0;
    const ULONGLONG now=GetTickCount64();
    const bool drag_change=(down!=was_down)||(mouse_drag.panel>=0&&(std::fabs(x-prev_x)>=0.5f||std::fabs(y-prev_y)>=0.5f));
    const bool hover_move=(active!=was_active)||(active&&now-last_move>=33&&(std::fabs(x-prev_x)>=2.f||std::fabs(y-prev_y)>=2.f));
    if(!drag_change&&!hover_move)return 0;
    was_active=active;was_down=down;prev_x=x;prev_y=y;last_move=now;
    return 1;
}
extern "C" const rsx_ui_sprite* cv_srt_sprites(uint32_t* count,const uint32_t** rgba,uint32_t* w,uint32_t* h,uint64_t* gen) {
    *count=uint32_t(sprites.size());*rgba=atlas.rgba.data();*w=atlas.w;*h=atlas.h;*gen=atlas.gen;
    return sprites.empty()?nullptr:sprites.data();
}
extern "C" const rsx_ui_quad* cv_srt_quads(uint32_t width,uint32_t height,uint32_t* count) {
    *count=0;
    struct Async {Async(){layout_async=true;}~Async(){layout_async=false;}} async;
    AcquireSRWLockShared(&config_lock);const bool enabled=config.enabled;const bool ready=generation!=0;ReleaseSRWLockShared(&config_lock);
    if(!ready) {cv_srt_configure_env();return cv_srt_quads(width,height,count);}
    AcquireSRWLockShared(&config_lock);const bool own_window=config.window,split=config.free&&config.separate&&config.inventory,free=config.free;ReleaseSRWLockShared(&config_lock);
    if(!enabled||!own_window)srt_window::hide();
    // Hidden: drop the images too (boss bar art), or the last ones stay drawn.
    if(!enabled){top_boss_bottom.store(0.f,std::memory_order_relaxed);if(mouse_drag.panel>=0)cv_srt_pointer(0,0,0,0);sprites.clear();return nullptr;}
    static cv_srt_state state{};static ULONGLONG last=0;
    const ULONGLONG now=GetTickCount64();if(!last||now-last>=33) {cv_srt_sample(&state);last=now;}
    if(own_window) {
        if(mouse_drag.panel>=0)cv_srt_pointer(0,0,0,0);
        // Laid out for the game window's size, so the panel keeps the size it
        // has over the game. Only the boss bar in the middle, when chosen,
        // stays over the game.
        uint32_t n=0;const rsx_ui_quad* q=design(&state,width,height,&n,true,false,!split);
        srt_window::main_panel.present(q,n,sprites.data(),uint32_t(sprites.size()));
        if(split) {
            q=design(&state,width,height,&n,false,false,true);
            srt_window::inventory_panel.present(q,n,sprites.data(),uint32_t(sprites.size()));
        } else srt_window::inventory_panel.hide();
        return design(&state,width,height,count,false,true,false);
    }
    const auto* q=cv_srt_design(&state,width,height,count);
    if(free&&q&&*count) {
        float x=0,y=0;bool down=false;const bool active=game_pointer(x,y,down);
        const auto before=base_gen;cv_srt_pointer(x,y,down,active);
        // Recompose only after a move; unchanged frames keep the normal path.
        if(base_gen!=before)compose(true,true,true);
        if(active&&x>=0&&y>=0&&x<float(width)-10&&y<float(height)-14)pointer_cursor(x,y);
        *count=uint32_t(quads.size());q=quads.data();
    } else if(mouse_drag.panel>=0)cv_srt_pointer(0,0,0,0);
    return q;
}
#else
extern "C" void cv_srt_configure_env() {}
extern "C" void cv_srt_set_position_notify(void(*)(void)) {}
extern "C" int cv_srt_take_positions(int*,int*,int*,int*) {return 0;}
extern "C" void cv_srt_pointer(float,float,int,int) {}
extern "C" float cv_srt_top_boss_bottom(void) { return 0.f; }
extern "C" const rsx_ui_quad* cv_srt_quads(uint32_t,uint32_t,uint32_t* n) {*n=0;return nullptr;}
extern "C" const rsx_ui_quad* cv_srt_design(const cv_srt_state*,uint32_t,uint32_t,uint32_t* n) {*n=0;return nullptr;}
extern "C" const rsx_ui_sprite* cv_srt_sprites(uint32_t* n,const uint32_t** rgba,uint32_t* w,uint32_t* h,uint64_t* gen) {*n=0;*rgba=nullptr;*w=*h=0;*gen=0;return nullptr;}
#endif
