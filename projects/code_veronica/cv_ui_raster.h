#pragma once
/* Turns a GDI+ bitmap into solid rectangles for the UI quad batch (rsx_d3d12_set_ui_quads and the combat HUD
 * overlay): equal pixels of a row merge into one run, runs equal to the row above grow downwards, and colours
 * are quantised more coarsely (steps 4, 8, ... 256) until the quad count fits `budget`.
 * Moved unchanged from cv_combat_hud.cpp so other overlays can use it. */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdint>
#include <vector>
#include "../../libs/video/rsx_ui_batch.h"
namespace cv_ui_raster {
using namespace Gdiplus;
inline void raster(Bitmap& image,std::vector<rsx_ui_quad>& output,size_t budget=10000){
 Rect r(0,0,image.GetWidth(),image.GetHeight());BitmapData data{};output.clear();
 if(image.LockBits(&r,ImageLockModeRead,PixelFormat32bppARGB,&data)!=Ok)return;
 struct Run{int x,end;uint32_t color;size_t index;};std::vector<Run> old,row;
 for(unsigned step=4;step<=256;step*=2){
  old.clear();output.clear();
  auto color=[&](uint32_t c){if(!(c>>24))return uint32_t(0);uint32_t out=0;for(int shift=0;shift<32;shift+=8){unsigned v=(c>>shift)&255;v=std::min(255u,(v+step/2)/step*step);out|=v<<shift;}return out;};
  for(int y=0;y<r.Height;y++){
   const auto* p=(const uint32_t*)((const uint8_t*)data.Scan0+y*data.Stride);row.clear();size_t search=0;
   for(int x=0;x<r.Width;){auto c=color(p[x]);int end=x+1;while(end<r.Width&&color(p[end])==c)end++;
    if(c>>24){while(search<old.size()&&old[search].x<x)search++;size_t index=output.size();
     if(search<old.size()&&old[search].x==x&&old[search].end==end&&old[search].color==c){index=old[search].index;output[index].h++;}
     else output.push_back({float(x),float(y),float(end-x),1,c,0});row.push_back({x,end,c,index});}x=end;}
   old.swap(row);
  }
  if(output.size()<=budget)break;
 }
 image.UnlockBits(&data);
}
}
