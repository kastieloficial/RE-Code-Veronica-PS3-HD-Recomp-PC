// Launcher-only presentation; the catalog and local progress live in cv_trophies.
namespace tt=cv_trophy_text;
int trophy_filter=0;
std::shared_ptr<const cv_trophies::Catalog> trophy_images_catalog;
std::map<int,std::unique_ptr<Bitmap>> trophy_images;
const wchar_t* trophy_text(tt::Id id){return tt::get(g_lang,id);}
cv_trophies::Snapshot trophy_view(bool refresh=false){return cv_trophies::view(fs::path(g.s.game),g_lang,refresh);}
void trophy_wrap(Graphics& gr,const std::wstring& content,const RectF& r,const Font& font,Color color){
    StringFormat sf;sf.SetLineAlignment(StringAlignmentNear);sf.SetTrimming(StringTrimmingEllipsisWord);
    if(g_lang==LANG_AR)sf.SetFormatFlags(StringFormatFlagsDirectionRightToLeft);
    SolidBrush brush(color);gr.DrawString(content.c_str(),-1,&font,r,&sf,&brush);
}
Bitmap* trophy_image(const cv_trophies::Trophy& item){
    auto it=trophy_images.find(item.id);if(it!=trophy_images.end())return it->second.get();
    std::unique_ptr<Bitmap> image;
    if(!item.icon.empty()){
        HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,item.icon.size());
        if(block){void* p=GlobalLock(block);if(p){memcpy(p,item.icon.data(),item.icon.size());GlobalUnlock(block);IStream* input=nullptr;
            if(SUCCEEDED(CreateStreamOnHGlobal(block,TRUE,&input))){Bitmap decoded(input);if(decoded.GetLastStatus()==Ok)image.reset(decoded.Clone(0,0,INT(decoded.GetWidth()),INT(decoded.GetHeight()),PixelFormat32bppARGB));input->Release();}else GlobalFree(block);
        }else GlobalFree(block);}
    }
    auto* result=image.get();trophy_images.emplace(item.id,std::move(image));return result;
}
void draw_trophies(Graphics& gr,const Font& head,const Font& body,const Font& fsm){
    namespace pg=cv_pages_text;
    const float x=SIDE+32.f,w=W-SIDE-64.f,GAP=10.f;float y=26;
    Font small_f(&family_of(fsm),12.f,fsm.GetStyle(),UnitPixel),least(&family_of(fsm),11.f,fsm.GetStyle(),UnitPixel);
    const Color gold(255,196,168,118),line_c(255,68,54,42);
    auto upper=[](std::wstring s){CharUpperBuffW(s.data(),DWORD(s.size()));std::replace(s.begin(),s.end(),wchar_t(0x131),L'I');return s;};   /* Turkish dotless i */
    auto cell=[&](int col,float& cw){const float a=floorf(col*(w+GAP)/3);cw=floorf((col+1)*(w+GAP)/3)-GAP-a;return x+a;};
    section(gr,upper(trophy_text(tt::Title)),x,y,w,head);
    const std::wstring note=pg::get(g_lang,pg::TROPHY_NOTE);
    text(gr,note,x,y+32,*fit_font(gr,note,w,{&fsm,&small_f,&least}),C_DIM,StringAlignmentNear,w+4,20);y+=64;
    auto header=[&](const std::wstring& t,float right,float yy){
        RectF tb;gr.MeasureString(t.c_str(),-1,&fsm,PointF(0,0),&tb);
        text(gr,t,x,yy,fsm,gold,StringAlignmentNear,w,18);
        Pen lp(line_c,1);if(x+tb.Width+10<right)gr.DrawLine(&lp,x+tb.Width+10.f,yy+9.f,right,yy+9.f);
    };
    header(pg::get(g_lang,pg::OPTIONS),x+w,y);y+=26;
    float cw=0,cx=cell(0,cw);const float OH=80.f;
    patch_tile(gr,PatchTile{cx,y,cw,OH,ID_TROPHY_ENABLE,g.s.trophies,true,false,trophy_text(tt::Enable),trophy_text(tt::EnableHelp),nullptr},body,fsm,small_f);
    cx=cell(1,cw);patch_tile(gr,PatchTile{cx,y,cw,OH,ID_TROPHY_NOTIFY,g.s.trophy_notifications,true,false,trophy_text(tt::Notify),trophy_text(tt::NotifyHelp),nullptr},body,fsm,small_f);
    cx=cell(2,cw);patch_tile(gr,PatchTile{cx,y,cw,OH,-1,false,true,false,trophy_text(tt::Position),L"",nullptr,nullptr,0,true},body,fsm,small_f);
    dropdown(gr,RectF(cx+13,y+37,cw-26,32),T(S_SRT_TL+g.s.trophy_corner),ID_DD_TROPHY_CORNER,body);
    y+=OH+14;

    auto snapshot=trophy_view();
    if(snapshot.catalog!=trophy_images_catalog){trophy_images.clear();trophy_images_catalog=snapshot.catalog;}
    unsigned total=snapshot.catalog?unsigned(snapshot.catalog->items.size()):0,unlocked=0;
    if(snapshot.catalog)for(auto& item:snapshot.catalog->items)unlocked+=snapshot.unlocked[item.id]!=0;
    wchar_t progress[128];swprintf(progress,128,trophy_text(tt::Progress),unlocked,total);
    /* How many, the filter and the two buttons in one line */
    const float RW=200,FW=150,DW=160,fx=x+w-RW-10-FW-10-DW;
    header(upper(progress),fx-12,y+6);
    dropdown(gr,RectF(fx,y,DW,30),trophy_text(tt::Id(tt::All+trophy_filter)),ID_DD_TROPHY_FILTER,body);
    button(gr,RectF(fx+DW+10,y,FW,30),trophy_text(tt::Refresh),ID_TROPHY_REFRESH,fsm);
    button(gr,RectF(x+w-RW,y,RW,30),trophy_text(tt::Reset),ID_TROPHY_RESET,fsm,false,!g.running&&snapshot.catalog&&!snapshot.error.size());
    y+=40;
    if(!snapshot.error.empty()){
        trophy_wrap(gr,trophy_text(snapshot.catalog?tt::Error:tt::Missing),RectF(x,y,w,60),body,C_DIM);y+=68;
    }
    /* Three columns: picture, name, what to do, grade and state */
    unsigned shown=0;const float TH=104.f;
    if(snapshot.catalog)for(const auto& item:snapshot.catalog->items){
        const bool earned=snapshot.unlocked[item.id]!=0;if((trophy_filter==1&&!earned)||(trophy_filter==2&&earned))continue;
        cx=cell(int(shown%3),cw);if(shown&&shown%3==0)y+=TH+GAP;shown++;
        const RectF card(cx,y,cw,TH),pic(cx+12,y+13,78,78);
        LinearGradientBrush bg(RectF(card.X-1,card.Y-1,card.Width+2,card.Height+2),earned?Color(255,51,20,26):Color(255,24,18,19),earned?Color(255,26,18,19):Color(255,19,14,15),20.f);
        gr.FillRectangle(&bg,card);
        Pen edge(earned?Color(255,154,127,85):Color(255,47,39,38),1);gr.DrawRectangle(&edge,card.X+.5f,card.Y+.5f,card.Width-1,card.Height-1);
        if(auto* img=trophy_image(item)){
            if(earned)gr.DrawImage(img,pic);else{
                ColorMatrix matrix={{{.13f,.13f,.13f,0,0},{.25f,.25f,.25f,0,0},{.05f,.05f,.05f,0,0},{0,0,0,1,0},{0,0,0,0,1}}};
                ImageAttributes attrs;attrs.SetColorMatrix(&matrix);gr.DrawImage(img,pic,0,0,REAL(img->GetWidth()),REAL(img->GetHeight()),UnitPixel,&attrs);
            }
        }else nav_icon(gr,P_TROPHIES,cx+39,y+39,C_DIM);
        const Color name_c=earned?C_TEXT:Color(255,165,154,144),detail=earned?Color(255,176,165,157):Color(255,138,127,119);
        const Color grade_c=!earned?detail:item.grade==1?Color(255,170,205,225):item.grade==2?Color(255,227,185,79):item.grade==3?Color(255,195,201,207):Color(255,192,138,90);
        const float tx=cx+100,tw=cw-110;
        text(gr,item.name,tx,y+11,*fit_font(gr,item.name,tw,{&body,&fsm,&small_f,&least}),name_c,StringAlignmentNear,tw+6,20);
        std::wstring what=item.description;if(what.size()>2&&what.ends_with(L".."))what.pop_back();   /* "S.T.A.R.S." already ends in a dot */
        fit_note(gr,what.c_str(),tx,y+33,tw,34,detail,{&fsm,&small_f,&least});
        text(gr,trophy_text(item.grade==1?tt::Platinum:item.grade==2?tt::Gold:item.grade==3?tt::Silver:tt::Bronze),tx,y+76,small_f,grade_c,StringAlignmentNear,tw,18);
        text(gr,trophy_text(earned?tt::StatusUnlocked:tt::StatusLocked),tx,y+76,small_f,earned?C_OK:detail,StringAlignmentFar,tw,18);
    }
    if(shown)y+=TH+GAP;
    if(snapshot.catalog&&!shown){trophy_wrap(gr,trophy_text(tt::Empty),RectF(x,y,w,45),body,C_DIM);y+=54;}
    g_page_end=std::max(g_page_end,y);
}
