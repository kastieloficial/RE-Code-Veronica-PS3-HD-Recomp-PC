#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include "cv_test_tools.h"
struct ppu_context;
void cv_save_library_show(bool saving,int language);
void cv_save_library_close();
void cv_archives_show(int page,int language,int opening_input=0);
bool cv_archives_visible();
void cv_archives_maps(const std::vector<cv_test::Room>& rooms,unsigned current,bool (*travel)(unsigned,unsigned));
bool cv_save_library_message(MSG* message);
// gameplay: a controllable game; title: the main menu is ready; cutscene: in-engine cutscene (load allowed, save blocked).
void cv_save_library_frame(ppu_context* ctx,bool gameplay,bool title,bool cutscene=false);
void cv_archives_release();   // the window, its fonts and the shared menu fonts: before GdiplusShutdown
#endif
