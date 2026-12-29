#pragma once
/* RECOMP SETTINGS and the title screen's Skins panel, drawn in the look of the F6/F7 menus (cv_port_ui.h).
 * Only the drawing: the menu fills a View and Painter keeps the picture of it. A Painter repaints just the pieces
 * whose content changed (moving the selection redraws two rows), over a kept backdrop. */
#include "cv_port_ui.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace cv_recomp_ui {
constexpr float W=1350,H=909;                 // 600 x 404 of the game's 640x480 menu, at 1080p
constexpr float BW=372,BH=58;                 // the title screen's Skins button
struct Row {std::wstring label,value;bool adjust=false;int bar=-1;};     // bar: 0..100 draws a level bar beside the value
struct Card {std::wstring name,skin,badge;int lang=-1;};                  // one character on the Appearance page; lang: the skin name's own (-1: the view's)
struct View {
    int lang=0,kind=0;                        // language of the texts, input kind of the hints
    std::wstring title;
    std::vector<std::wstring> tabs;int tab=0; // no tabs: the title screen's panel
    int row=0;
    std::vector<Row> rows;                    // on the Appearance page: only the rows under the cards
    std::vector<Card> cards;                  // not empty: the Appearance page
    int help_lines=1;                         // room kept for the help text, the same on every row of a page
    std::wstring help[2];
    std::vector<cv_port_ui::FooterGroup> footer;
    std::wstring photo,photo_note;            // the chosen skin's picture file; the text shown when there is none
};
std::wstring signature(const View& v);        // equal for views that look the same
Gdiplus::RectF photo_rect(const View& v);     // the inside of the picture frame, in design units
struct Hit {
    enum Kind { NONE, TAB, ROW, CARD, BUTTON } kind=NONE;
    enum Part { BODY, LEFT, RIGHT, SLIDER } part=BODY;
    int index=-1;
    float slider_t=0.f;                       // 0..1 along the gold level bar when part==SLIDER
};
Hit hit_test(const View& v,float dx,float dy);// hit-test in design units (0..W, 0..H)
class Painter {
public:
    // Brings the picture up to date. `dirty` receives the pixel rectangles that changed; false: nothing did.
    bool paint(const View& v,int width,int height,std::vector<RECT>& dirty);
    void release();
    const std::vector<uint32_t>& pixels() const {return now_;}   // premultiplied ARGB, width x height
    bool photo_shown() const {return photo_shown_;}
private:
    struct Photo {std::vector<uint32_t> px;bool ok=false;};
    int w_=0,h_=0;bool photo_shown_=false;std::wstring back_key_;std::vector<std::wstring> keys_;std::vector<uint32_t> now_,back_;
    std::map<std::wstring,Photo> photos_;
};
void draw_button(Gdiplus::Graphics& g,int lang,int kind,const std::wstring& label,bool hover);
}
