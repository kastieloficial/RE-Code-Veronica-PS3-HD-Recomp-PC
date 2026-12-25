#pragma once
/* The gold RECOMP SETTINGS menu inside the game's own frame. The menu describes what it wants (a View); a worker thread
 * paints it, only when something changed, and the renderer shows the finished picture through g_rsx_ui_picture_hook.
 * The game's thread never draws, never reads a picture file and never waits. Nothing is kept once the menu closes. */
#include "cv_recomp_ui.h"
#include "../../libs/video/rsx_ui_batch.h"
namespace cv_recomp_screen {
void open();                                  // a menu opens: nothing of the last one may show
void close();                                 // it closed: its pictures are freed
void menu(const cv_recomp_ui::View& v,HWND game);                                    // called every frame; an unchanged view costs a comparison
void button(int lang,int kind,const std::wstring& label,bool hover,HWND game);     // the title screen's Skins button
// The batch's first quad (rsx_ui_batch.h): the menu centred in the window, or the button at (x,y). `before`: how many
// quads of the batch, this one included, go under the picture.
rsx_ui_quad menu_quad(HWND game,uint32_t before);
rsx_ui_quad button_quad(float x,float y,float w,float h);
enum class Photo {WAIT,SHOWN,NONE};           // the picture frame of the menu on screen against the last view asked for
Photo photo();
}
