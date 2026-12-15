std::wstring quick_key_name(int key){
 wchar_t name[48]{};
 LONG scan=LONG(MapVirtualKeyW(key,MAPVK_VK_TO_VSC)<<16);
 if(key>=VK_PRIOR&&key<=VK_DOWN)scan|=1<<24;
 return key&&GetKeyNameTextW(scan,name,48)?name:L"—";
}

int quick_pad_layout(){
 const char* mode=std::getenv("CV_BUTTON_ICONS");
 if(mode){
  if(!std::strcmp(mode,"xbox"))return 1;
  if(!std::strcmp(mode,"switch"))return 2;
  if(!std::strcmp(mode,"ps"))return 0;
 }
 const int last=pad_last_input();
 if(last==PAD_KIND_XINPUT)return 1;
 if(last==PAD_KIND_SWITCH)return 2;
 if(last==PAD_KIND_DS4||last==PAD_KIND_DUALSENSE)return 0;
 for(int i=0;i<PAD_PHYS_MAX;i++){
  PadPhys p{};
  if(pad_phys_poll(i,&p)&&p.connected){
   if(p.kind==PAD_KIND_XINPUT)return 1;
   if(p.kind==PAD_KIND_SWITCH)return 2;
   if(p.kind==PAD_KIND_DS4||p.kind==PAD_KIND_DUALSENSE)return 0;
  }
 }
 return 0;
}

void quick_round_rect(GraphicsPath& path,float x,float y,float w,float h,float r){
 const float d=r*2.f;
 path.AddArc(x,y,d,d,180,90);path.AddArc(x+w-d,y,d,d,270,90);
 path.AddArc(x+w-d,y+h-d,d,d,0,90);path.AddArc(x,y+h-d,d,d,90,90);
 path.CloseFigure();
}

float quick_measure_keycap(Graphics& g,const std::wstring& label,const Font& font,float h){
 StringFormat sf(StringFormat::GenericTypographic());
 sf.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);
 RectF r;g.MeasureString(label.c_str(),-1,&font,PointF(0,0),&sf,&r);
 return std::max(h+1.f,std::ceil(r.Width)+9.f);
}

void quick_draw_keycap(Graphics& g,const std::wstring& label,const Font& font,float x,float y,float w,float h){
 GraphicsPath bg;quick_round_rect(bg,x,y,w,h,3.f);
 LinearGradientBrush fill(PointF(x,y),PointF(x,y+h),Color(235,44,54,48),Color(235,20,27,23));
 Pen border(Color(210,164,186,170),1.f);
 Pen bevel(Color(150,10,14,12),1.f);
 g.FillPath(&fill,&bg);g.DrawPath(&border,&bg);
 g.DrawLine(&bevel,x+2.f,y+h-1.2f,x+w-2.f,y+h-1.2f);
 SolidBrush ink(Color(250,224,240,228));
 StringFormat cf;cf.SetAlignment(StringAlignmentCenter);cf.SetLineAlignment(StringAlignmentCenter);cf.SetFormatFlags(StringFormatFlagsNoWrap);
 g.DrawString(label.c_str(),-1,&font,RectF(x,y-.5f,w,h+1.f),&cf,&ink);
}

std::wstring quick_pad_pill_text(int layout,int btn){
 static const wchar_t* const ps[18]={L"×",L"○",L"□",L"△",L"L1",L"R1",L"L2",L"R2",L"L3",L"R3",L"Select",L"Start",L"↑",L"↓",L"←",L"→",L"PS",L"Touch"};
 static const wchar_t* const xb[18]={L"A",L"B",L"X",L"Y",L"LB",L"RB",L"LT",L"RT",L"LS",L"RS",L"View",L"Menu",L"↑",L"↓",L"←",L"→",L"Xbox",L"Pad"};
 static const wchar_t* const sw[18]={L"B",L"A",L"Y",L"X",L"L",L"R",L"ZL",L"ZR",L"L3",L"R3",L"-",L"+",L"↑",L"↓",L"←",L"→",L"Home",L"Cap"};
 const int b=std::clamp(btn,0,17);
 return layout==2?sw[b]:layout==1?xb[b]:ps[b];
}

float quick_measure_pad(Graphics& g,int layout,int btn,const Font& font,float h){
 if(btn>=0&&btn<=3)return h+1.f;
 return quick_measure_keycap(g,quick_pad_pill_text(layout,btn),font,h);
}

void quick_draw_pad(Graphics& g,int layout,int btn,const Font& font,float x,float y,float w,float h){
 if(btn>=0&&btn<=3){
  const float d=h,cx=x+(w-d)*.5f,cy=y;
  SolidBrush fill(Color(240,22,28,25));
  Pen rim(Color(210,164,186,170),1.f);
  g.FillEllipse(&fill,cx,cy,d,d);g.DrawEllipse(&rim,cx,cy,d,d);
  const float mx=cx+d*.5f,my=cy+d*.5f,r=d*.27f;
  if(layout==0){
   // PlayStation colored vector symbols
   if(btn==0){Pen p(Color(255,122,174,255),1.5f);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);g.DrawLine(&p,mx-r,my-r,mx+r,my+r);g.DrawLine(&p,mx+r,my-r,mx-r,my+r);}
   else if(btn==1){Pen p(Color(255,255,116,116),1.45f);g.DrawEllipse(&p,mx-r,my-r,r*2.f,r*2.f);}
   else if(btn==2){Pen p(Color(255,240,144,214),1.4f);g.DrawRectangle(&p,mx-r*.92f,my-r*.92f,r*1.84f,r*1.84f);}
   else{Pen p(Color(255,88,228,166),1.4f);p.SetLineJoin(LineJoinRound);PointF t[3]={{mx,my-r*1.05f},{mx+r*1.05f,my+r*.85f},{mx-r*1.05f,my+r*.85f}};g.DrawPolygon(&p,t,3);}
  } else {
   // Xbox (colored A/B/X/Y) or Switch (clean B/A/Y/X)
   static const Color xb_c[4]={Color(255,108,220,120),Color(255,244,104,104),Color(255,106,178,255),Color(255,248,214,90)};
   const Color ink_c=(layout==1)?xb_c[btn]:Color(255,226,240,230);
   SolidBrush ink(ink_c);
   StringFormat cf;cf.SetAlignment(StringAlignmentCenter);cf.SetLineAlignment(StringAlignmentCenter);cf.SetFormatFlags(StringFormatFlagsNoWrap);
   g.DrawString(quick_pad_pill_text(layout,btn).c_str(),-1,&font,RectF(cx,cy-.4f,d,d+1.f),&cf,&ink);
  }
  return;
 }
 quick_draw_keycap(g,quick_pad_pill_text(layout,btn),font,x,y,w,h);
}

void quick_edit_tip(Graphics& g,const cv_quick::View& menu,int language){
 using namespace quick_edit_text;
 const int key=menu.editing?menu.config.confirm_key:menu.config.edit_key;
 const int btn=menu.editing?menu.config.confirm_button:menu.config.edit_button;
 if(key<=0&&btn<0)return;
 const int layout=quick_pad_layout();
 FontFamily family(cv_srt_i18n::font_face(cv_srt_i18n::Language(language)));
 Font font(&family,11,FontStyleRegular,UnitPixel);
 Font badge_font(&family,9.5f,FontStyleBold,UnitPixel);
 StringFormat sf(StringFormat::GenericTypographic());
 sf.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsMeasureTrailingSpaces);
 const std::wstring klabel=key>0?quick_key_name(key):L"";
 const std::wstring slash=L"/";
 const std::wstring action=std::wstring(L" ")+get(language,menu.editing?Confirm:Edit);
 const float bh=15.f;
 const float kw=key>0?quick_measure_keycap(g,klabel,badge_font,bh):0.f;
 const float bw=btn>=0?quick_measure_pad(g,layout,btn,badge_font,bh):0.f;
 RectF rs,ra;
 g.MeasureString(slash.c_str(),-1,&font,PointF(0,0),&sf,&rs);
 g.MeasureString(action.c_str(),-1,&font,PointF(0,0),&sf,&ra);
 const bool both=(key>0&&btn>=0);
 const float total=kw+(both?rs.Width+8.f:0.f)+bw+3.f+ra.Width;
 float cx=181.f-total*.5f;
 const float y=236.f;
 SolidBrush ink(Color(235,196,218,202)),dim(Color(180,150,174,158));
 StringFormat lf;lf.SetAlignment(StringAlignmentNear);lf.SetLineAlignment(StringAlignmentCenter);lf.SetFormatFlags(StringFormatFlagsNoWrap);
 if(key>0){quick_draw_keycap(g,klabel,badge_font,cx,y,kw,bh);cx+=kw;}
 if(both){g.DrawString(slash.c_str(),-1,&font,RectF(cx+4.f,y-1.f,rs.Width+2.f,bh+2.f),&lf,&dim);cx+=rs.Width+8.f;}
 if(btn>=0){quick_draw_pad(g,layout,btn,badge_font,cx,y,bw,bh);cx+=bw;}
 g.DrawString(action.c_str(),-1,&font,RectF(cx+3.f,y-1.f,ra.Width+6.f,bh+2.f),&lf,&ink);
}

void draw_quick_picker(Graphics& g,const cv_quick::View& menu,int language){
 using namespace quick_edit_text;const auto lang=cv_srt_i18n::Language(language);
 FontFamily family(cv_srt_i18n::font_face(lang));
 Font title(&family,14,FontStyleRegular,UnitPixel),body(&family,12,FontStyleRegular,UnitPixel),caption(&family,10,FontStyleRegular,UnitPixel),badge_font(&family,9.f,FontStyleBold,UnitPixel);
 SolidBrush dark(Color(235,10,16,12)),white(Color(255,215,233,219)),dim(Color(230,150,178,158));Pen edge(Color(160,125,155,134),.8f);RectF panel(51,2,260,230);g.FillRectangle(&dark,panel);g.DrawRectangle(&edge,panel);
 StringFormat text_format;text_format.SetLineAlignment(StringAlignmentCenter);text_format.SetTrimming(StringTrimmingEllipsisCharacter);text_format.SetFormatFlags(StringFormatFlagsNoWrap|(cv_srt_i18n::rtl_text(get(language,Pick))?StringFormatFlagsDirectionRightToLeft:0));
 g.DrawString(get(language,Pick),-1,&title,RectF(63,9,190,27),&text_format,&white);
 StringFormat right;right.SetAlignment(StringAlignmentFar);g.DrawString((std::to_wstring(menu.choice+1)+L"/"+std::to_wstring(menu.choice_count)).c_str(),-1,&caption,RectF(258,16,42,20),&right,&dim);
 const int first=std::clamp(menu.choice-1,0,std::max(0,menu.choice_count-3));
 for(int r=0;r<3;r++){
  const int choice=first+r;if(choice>=menu.choice_count)break;const int entry=menu.choices[choice],id=entry<0?-1:menu.inventory.id(entry);const bool selected=choice==menu.choice;const float y=43+r*49.f;RectF row(62,y,238,45);
  SolidBrush fill(selected?Color(220,75,99,81):Color(185,25,38,29));g.FillRectangle(&fill,row);Pen border(selected?Color(245,209,239,216):Color(100,84,111,92),selected?1.2f:.7f);g.DrawRectangle(&border,row);
  if(entry>=0){if(auto* art=icon(id)){const float fit=std::min(62.f/art->GetWidth(),31.f/art->GetHeight());g.DrawImage(art,RectF(69+(62-art->GetWidth()*fit)/2,y+(45-art->GetHeight()*fit)/2,art->GetWidth()*fit,art->GetHeight()*fit));}}
  const auto name=entry<0?std::wstring(get(language,Empty)):cv_srt_i18n::item(id,lang);
  g.DrawString(name.c_str(),-1,&body,RectF(139,y+1,153,43),&text_format,selected?&white:&dim);
 }
 // Bottom bar with crisp keycap badges for up/down keys + cancel hint
 const float bh=14.f,by=204.f;
 float cx=63.f;
 const std::wstring k0=quick_key_name(menu.config.keys[0]),k2=quick_key_name(menu.config.keys[2]);
 const float w0=quick_measure_keycap(g,k0,badge_font,bh),w2=quick_measure_keycap(g,k2,badge_font,bh);
 quick_draw_keycap(g,k0,badge_font,cx,by,w0,bh);cx+=w0+4.f;
 quick_draw_keycap(g,k2,badge_font,cx,by,w2,bh);cx+=w2+7.f;
 const std::wstring tail=std::wstring(L"·  ")+get(language,Cancel);
 g.DrawString(tail.c_str(),-1,&caption,RectF(cx,198,300.f-cx,25),&text_format,&dim);
}
