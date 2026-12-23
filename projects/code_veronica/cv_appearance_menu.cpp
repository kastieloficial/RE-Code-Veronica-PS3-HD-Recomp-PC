#include "modern_text.h"
/* Code Veronica (EU/JP/US 1.00; addresses in cv_version.h): extend the guest's OPTION menu using its own 2D queue.
 * Only the build-local lift is wrapped. EBOOT and original generated files stay intact.
 * New labels use serif glyphs rasterized by Windows at the menu's own scale (one
 * texel per UI unit, like the game's lettering) and drawn magnified the way the
 * game's text is, bilinearly, submitted as one GPU batch in the game
 * framebuffer (no additional window).
 */
#include "ppu_recomp.h"
#include "cv_version.h"
#include "cv_enhanced_settings.h"
#include "cv_enhanced_i18n.h"
#include "../../libs/input/pad_phys.h"
#include "../../libs/input/pad_keyboard_filter.h"
#include "cv_appearance_menu_preview.h"
#include "cv_appearance_prepare.h"
#include "cv_appearance_runtime.h"
#include "cv_appearance_skins.h"
#include "cv_save_outfit.h"
#include "cv_port_modal.h"
#include "../../libs/video/rsx_ui_batch.h"
#include "../../libs/video/rsx_ui_cadence.h"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

void CV_OG_MENU_RESET(ppu_context*);
void CV_OG_MENU_INPUT(ppu_context*);
void CV_OG_MENU_COLOR(ppu_context*);
extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
extern "C" PPU_THREAD_LOCAL ppu_context* g_active_ctx;
extern "C" uint8_t* vm_base;
extern "C" int cv_pc_settings_read(void);
extern "C" int cv_pc_settings_saturation_read(void);
extern "C" int cv_pc_settings_effects_read(void);
extern "C" void cv_pc_settings_change(int which, int value);
extern "C" uint32_t cellGcm_flip_submit_count(void);
extern "C" void* rsx_d3d12_window(void);
extern "C" int g_pad_block;

namespace {
constexpr uint32_t kCursor=CV_MENU_CURSOR, kInput=CV_MENU_INPUT, kRepeat=CV_MENU_REPEAT;
constexpr uint32_t kDialog=CV_MENU_DIALOG;
constexpr uint32_t kUp=0x10, kDown=0x40, kLeft=0x80, kRight=0x20;
#ifdef CV_REGION_JP
constexpr uint32_t kConfirm=0xA000, kCancel=0x4001; /* JP OPTION: Circle/Square confirm, Cross cancels */
#else
constexpr uint32_t kConfirm=0xC000, kCancel=0x2001; /* EU/US OPTION: Cross/Square confirm, Circle cancels */
#endif
/* The screen the OPTION menu shows (0 its rows, 3 MONITOR TUNING, -1 closed;
 * it switches at the darkest frame) and the black layer the game draws over
 * everything while changing screens (0 clear, 1 black), at the same offsets
 * from the cursor in the three versions. The menu is still called through
 * its sub-screens and transitions. */
constexpr uint32_t kScreen=CV_MENU_CURSOR+4, kFade=CV_MENU_CURSOR+0x4C;
bool pc_selected=false, pc_open=false, drawing_main=false;
int pc_row=0;
cv_appearance::AppearancePreview appearance_preview;
// Claire's chosen skin (-1: none). A skin is Claire's original body with other textures.
int skin_pick=-1;         // Claire's skin (index among her skins), -1 = none
int chris_skin_pick=-1;   // Chris's skin (index among his skins), -1 = none
int claire_chris_pick=-1; // a Chris skin Claire wears from her own row (same index), -1 = none
int steve_chris_pick=-1;  // the same for Steve's row
int chris_claire_pick=-1; // a Claire skin Chris wears from his row (index among her skins), -1 = none
int steve_claire_pick=-1; // the same for Steve's row
// Deferred Appearance tab selection: scrolling with Left/Right only updates this lightweight
// draft and its 2D preview image (0 ms, zero PS3 RAM allocation, zero archive loads). The
// actual 3D model / skin swap is requested ONCE when the player confirms, switches tabs, or
// closes Recomp Settings — preventing Issue #75 softlocks and PS3 memory exhaustion.
struct AppearanceDraft {
 bool active=false;
 bool dirty[3]={false,false,false};
 unsigned choice[3]={0,2,1};
 int skin_pick=-1;
 int chris_skin_pick=-1;
 int claire_chris_pick=-1;
 int steve_chris_pick=-1;
 int chris_claire_pick=-1;
 int steve_claire_pick=-1;
} draft;
void sync_appearance_draft(){
 for(unsigned r=0;r<3;++r){
  unsigned c=cv_appearance::choice_of(r);
  if(cv_appearance::is_skin_slot(c))c=cv_appearance::is_chris_skin_slot(c)?2u:0u;
  draft.choice[r]=c;
  draft.dirty[r]=false;
 }
 draft.skin_pick=skin_pick;
 draft.chris_skin_pick=chris_skin_pick;
 draft.claire_chris_pick=claire_chris_pick;
 draft.steve_chris_pick=steve_chris_pick;
 draft.chris_claire_pick=chris_claire_pick;
 draft.steve_claire_pick=steve_claire_pick;
 draft.active=true;
}
// Chris and Steve rows that wear a Claire skin follow her row (textures are shared by the whole game).
void claire_followers(ppu_context* ctx,unsigned choice){
 const unsigned target=skin_pick>=0?choice:0u;
 if(chris_claire_pick>=0){chris_claire_pick=skin_pick;cv_appearance::request(ctx,1,target,appearance_preview.asset(target));}
 if(steve_claire_pick>=0){steve_claire_pick=skin_pick;cv_appearance::request(ctx,2,target,appearance_preview.asset(target));}
}
bool apply_appearance_row(ppu_context* ctx,unsigned row){
 if(row>=3)return true;
 unsigned choice=draft.choice[row];
 if(row==0){
  const int chris_pick=draft.claire_chris_pick;
  const int pick=draft.skin_pick;
  if(chris_pick>=0){
   skin_pick=-1;cv_appearance::skins::select(-1);
   const bool applied=cv_appearance::skins::select(chris_pick,1);
   chris_skin_pick=applied?chris_pick:-1;claire_chris_pick=chris_skin_pick;
   appearance_preview.set_skin(-1);appearance_preview.set_chris_skin(chris_skin_pick);
   choice=2;
   if(applied){const unsigned slot=cv_appearance::skins::game_slot(chris_pick,1);if(slot){appearance_preview.invalidate(slot);choice=slot;}}
   const bool ok=cv_appearance::request(ctx,0,choice,appearance_preview.asset(choice))&&applied;
   if(!ok&&cv_appearance::is_skin_slot(choice)){choice=2;cv_appearance::request(ctx,0,2,appearance_preview.asset(2));}
   if(applied){cv_appearance::request(ctx,1,choice,appearance_preview.asset(choice));
    if(steve_chris_pick>=0){steve_chris_pick=chris_skin_pick;cv_appearance::request(ctx,2,choice,appearance_preview.asset(choice));}}
   claire_followers(ctx,choice);
   return ok;
  }
  claire_chris_pick=-1;
  const bool applied=cv_appearance::skins::select(pick);
  skin_pick=applied?pick:-1;appearance_preview.set_skin(skin_pick);
  if(applied&&pick>=0){const unsigned slot=cv_appearance::skins::game_slot(pick);if(slot){appearance_preview.invalidate(slot);choice=slot;}}
  const bool ok=cv_appearance::request(ctx,0,choice,appearance_preview.asset(choice))&&(pick<0||applied);
  if(!ok&&cv_appearance::is_skin_slot(choice)){choice=0;cv_appearance::request(ctx,0,0,appearance_preview.asset(0));}
  claire_followers(ctx,choice);
  return ok;
 }
 if(row==1){
  constexpr unsigned chris=2;
  if(draft.chris_claire_pick>=0){
   const int cp=draft.chris_claire_pick;choice=0;chris_claire_pick=-1;
   cv_appearance::skins::select(-1,1);chris_skin_pick=-1;appearance_preview.set_chris_skin(-1);
   const bool applied=cv_appearance::skins::select(cp,0);
   skin_pick=applied?cp:-1;chris_claire_pick=skin_pick;appearance_preview.set_skin(skin_pick);
   if(applied){const unsigned slot=cv_appearance::skins::game_slot(cp,0);if(slot){appearance_preview.invalidate(slot);choice=slot;}}
   const bool ok=cv_appearance::request(ctx,1,choice,appearance_preview.asset(choice))&&applied;
   if(!ok&&cv_appearance::is_skin_slot(choice)){choice=0;cv_appearance::request(ctx,1,0,appearance_preview.asset(0));}
   if(applied){cv_appearance::request(ctx,0,choice,appearance_preview.asset(choice));claire_followers(ctx,choice);}
   return ok;
  }
  chris_claire_pick=-1;
  const int pick=draft.chris_skin_pick;
  const bool applied=cv_appearance::skins::select(pick,1);
  chris_skin_pick=applied?pick:-1;appearance_preview.set_chris_skin(chris_skin_pick);
  if(applied&&pick>=0){const unsigned slot=cv_appearance::skins::game_slot(pick,1);if(slot){appearance_preview.invalidate(slot);choice=slot;}}
  const bool ok=cv_appearance::request(ctx,1,choice,appearance_preview.asset(choice))&&(pick<0||applied);
  if(!ok&&cv_appearance::is_skin_slot(choice)){choice=chris;cv_appearance::request(ctx,1,chris,appearance_preview.asset(chris));}
  if(claire_chris_pick>=0){claire_chris_pick=chris_skin_pick;cv_appearance::request(ctx,0,choice,appearance_preview.asset(choice));}
  if(steve_chris_pick>=0){steve_chris_pick=chris_skin_pick;cv_appearance::request(ctx,2,choice,appearance_preview.asset(choice));}
  return ok;
 }
 /* row == 2 (Steve) */
 if(draft.steve_claire_pick>=0){
  const int cp=draft.steve_claire_pick;choice=0;steve_chris_pick=-1;
  const bool applied=cv_appearance::skins::select(cp,0);
  skin_pick=applied?cp:-1;steve_claire_pick=skin_pick;appearance_preview.set_skin(skin_pick);
  if(applied){const unsigned slot=cv_appearance::skins::game_slot(cp,0);if(slot){appearance_preview.invalidate(slot);choice=slot;}}
  const bool ok=cv_appearance::request(ctx,2,choice,appearance_preview.asset(choice))&&applied;
  if(!ok&&cv_appearance::is_skin_slot(choice)){choice=0;cv_appearance::request(ctx,2,0,appearance_preview.asset(0));}
  if(applied){cv_appearance::request(ctx,0,choice,appearance_preview.asset(choice));claire_followers(ctx,choice);}
  return ok;
 }
 if(draft.steve_chris_pick>=0){
  const int pick=draft.steve_chris_pick;choice=2;steve_claire_pick=-1;
  const bool applied=cv_appearance::skins::select(pick,1);
  chris_skin_pick=applied?pick:-1;steve_chris_pick=chris_skin_pick;appearance_preview.set_chris_skin(chris_skin_pick);
  if(applied){const unsigned slot=cv_appearance::skins::game_slot(pick,1);if(slot){appearance_preview.invalidate(slot);choice=slot;}}
  const bool ok=cv_appearance::request(ctx,2,choice,appearance_preview.asset(choice))&&applied;
  if(!ok&&cv_appearance::is_skin_slot(choice)){choice=2;cv_appearance::request(ctx,2,2,appearance_preview.asset(2));}
  if(applied)cv_appearance::request(ctx,1,choice,appearance_preview.asset(choice));
  return ok;
 }
 steve_chris_pick=-1;steve_claire_pick=-1;
 return cv_appearance::request(ctx,2,choice,appearance_preview.asset(choice));
}
bool commit_appearance_draft(ppu_context* ctx){
 if(!draft.active)return true;
 const unsigned playing=cv_appearance::playing_character();
 bool all_ok=true;
 /* Apply non-playing slots first (instant, no async load), then the currently playing slot last. */
 for(unsigned r=0;r<3;++r){
  if(draft.dirty[r]&&r!=playing){
   if(!apply_appearance_row(ctx,r))all_ok=false;
   draft.dirty[r]=false;
  }
 }
 if(playing<3&&draft.dirty[playing]){
  if(!apply_appearance_row(ctx,playing))all_ok=false;
  draft.dirty[playing]=false;
 }
 return all_ok;
}
bool appearance_assets_attempted=false;
constexpr int kSettingCount=9, kResetColorsRow=kSettingCount;
constexpr int kBackRow=kResetColorsRow+1, kPcRowCount=kBackRow+1;
std::array<int,kSettingCount> values={1,0,0,80,50,100,0,1,1}; // neutral brightness, contrast and saturation
int pc_adjust_direction=0;
ULONGLONG pc_adjust_started=0;

bool enabled() {
    static const bool on=[] { const char* value=std::getenv("CV_NATIVE_PC_MENU"); return !value || std::strcmp(value,"0")!=0; }();
    return on;
}
ppu_context call_context(const ppu_context* caller) {
    ppu_context work=*caller;
    work.gpr[1]-=0x400;
    vm_write64(work.gpr[1],caller->gpr[1]);
    work.gpr[2]=CV_TOC;
    return work;
}
void finish(ppu_context* work) {
    // The lifted code may schedule a tail call instead of making it immediately.
    while(g_trampoline_fn) { auto next=g_trampoline_fn; g_trampoline_fn=nullptr; next(work); }
}
// Atomics and HLE callbacks consult this TLS pointer, not just the function arg.
// A copied context must be active for the entire guest call and its tail calls.
struct GuestCallScope {
    ppu_context* previous=g_active_ctx;
    void (*previous_tail)(void*)=g_trampoline_fn;
    explicit GuestCallScope(ppu_context* work) { g_active_ctx=work;g_trampoline_fn=nullptr; }
    ~GuestCallScope() { g_active_ctx=previous;g_trampoline_fn=previous_tail; }
};
void invoke(ppu_context* work,void (*function)(ppu_context*)) {
    GuestCallScope scope(work);
    function(work);finish(work);
}
void context_test_tail(void* raw) {
    auto* work=static_cast<ppu_context*>(raw);
    work->gpr[3]=(g_active_ctx==work)?0xC0FFEE:0;
}
void context_test_call(ppu_context* work) {
    if(g_active_ctx==work)g_trampoline_fn=context_test_tail;
}
void sound(const ppu_context* caller,int id) {
    auto work=call_context(caller); work.gpr[3]=0; work.gpr[4]=id;
    invoke(&work,CV_FN_MENU_SOUND);
}
void read_settings() {
    const int packed=cv_pc_settings_read(),effects=cv_pc_settings_effects_read();
    values={ (packed>>4)&7, (packed>>8)&3, packed&3, (packed>>10)&255, (packed>>18)&255, cv_pc_settings_saturation_read(), effects&127,cv_enhanced_get(11),cv_enhanced_get(12) };
    values[0]=std::clamp(values[0],0,4); values[1]=std::clamp(values[1],0,2); values[2]=std::clamp(values[2],0,2);
    values[3]=std::clamp(values[3],0,160); values[4]=std::clamp(values[4],0,130); values[5]=std::clamp(values[5],0,200);
    values[6]=std::clamp(values[6],0,100)/10*10;
}

// Values use the same offsets as read_settings and the existing settings bridge.
// Only color rows are written: display settings keep their current values.
void reset_colors() {
    values[3]=80; values[4]=50; values[5]=100;
    for(int row=3;row<=5;row++)cv_pc_settings_change(row,values[row]);
    pc_adjust_direction=0;pc_adjust_started=0;
}

}
#include "cv_menu_text.h"
#include "cv_menu_chrome.h"
namespace {
using TextBatch=cv_menu_text::TextBatch;
uint32_t selected_color(bool selected) {
    if(!selected)return 0x7FAFAFAF;
    const uint32_t pulse=vm_read32(CV_MENU_PULSE)&255;
    return ((pulse?pulse:255)<<24)|0xFFFFFF;
}

/* Rows inside RECOMP SETTINGS: the selected one pulses like the game's, the others are lighter
 * than selected_color(false) so they read on the contrast bands. */
uint32_t row_color(bool selected){return selected?selected_color(true):cv_menu_chrome::kUnselected;}

int pc_tab=0;
bool tab_q=false,tab_e=false;
bool pc_keyboard_tabs=false;
// Tabs follow the physical shoulder buttons, independent of guest remapping.
std::array<uint32_t,PAD_PHYS_MAX> tab_pad{};
uint32_t tab_buttons(unsigned port){
 PadPhys pad{};
 if(port>=PAD_PHYS_MAX||!pad_phys_poll(int(port),&pad))return 0;
 // pad_phys_poll already applies the optional Xbox-360 gameplay layout,
 // which swaps shoulders/triggers. Undo only that swap for fixed tab hints.
 const bool swapped=pad_phys_360_layout(pad.kind)!=0;
 const int left=swapped?PB_L2:PB_L1,right=swapped?PB_R2:PB_R1;
 return (((pad.buttons>>left)&1u)<<PB_L1)|(((pad.buttons>>right)&1u)<<PB_R1);
}
std::string tr(cv_enhanced_text::Id id){
    return cv_enhanced_text::utf8(cv_enhanced_language(),id);
}
// Tabs: 0 Graphics, 1 Audio, 2 Gameplay, 3 Appearance.
constexpr int kTabCount=4;
int menu_rows(){return pc_tab==0?kPcRowCount:5;}
// Audio tab: Music, Voices, Sound effects, Restore volumes, Back. Settings bridge ids 8, 15 and 9.
int audio_setting(int row){return row==0?8:row==1?15:9;}
bool menu_back(){return pc_row==menu_rows()-1;}
int tab_direction(uint32_t input,bool q,bool e){
 int direction=(input&(1u<<PB_L1))?-1:(input&(1u<<PB_R1))?1:0;
 if(q&&!tab_q){direction=-1;pc_keyboard_tabs=true;}else if(e&&!tab_e){direction=1;pc_keyboard_tabs=true;}else if(direction)pc_keyboard_tabs=false;
 tab_q=q;tab_e=e;return direction;
}
int keyboard_tab(unsigned port,bool interactive){
 uint32_t edge=0;
 if(interactive&&port<PAD_PHYS_MAX){
  const uint32_t buttons=tab_buttons(port);
  edge=buttons&~tab_pad[port];tab_pad[port]=buttons;
 }
 bool active=interactive&&GetForegroundWindow()==static_cast<HWND>(rsx_d3d12_window());
 return tab_direction(edge,active&&(GetAsyncKeyState('Q')&0x8000),active&&(GetAsyncKeyState('E')&0x8000));
}
// The same rule as the Arquivos screen: CV_BUTTON_ICONS (ps, xbox, switch, keyboard) wins; otherwise the last
// device used (a DualSense shows the PlayStation glyphs). Read every frame, so the launcher setting and a change
// of device take effect live.
int tab_hint_kind(){
 return cv_port_ui::hint_kind(pad_last_input());
}
void draw_tabs(cv_menu_text::TextBatch& batch){
 using namespace cv_enhanced_text;
 batch.text(cv_enhanced_language()==0?"CONFIGURA\xC3\x87\xC3\x95" "ES DO RECOMP":"RECOMP SETTINGS",320,65,0xDFFFFFFF,1.08f,true);
 const Id names[]={Graphics,Audio,Gameplay,Appearance};
 cv_menu_chrome::top_band(batch);
 cv_menu_chrome::tab_icons(batch,tab_hint_kind());
 // Active tab: solid gold plate (corners rounded by 2 units) with the label in dark ink, like the gold tab of the
 // Arquivos screen. The label is at most 93 units wide, so the plate (label + 14 each side) stays under the
 // 125-unit pitch: plates never touch each other or the Q/E icons (x 34..~56 and ~584..606).
 for(int i=0;i<kTabCount;i++){
  const std::string label=tr(names[i]);
  const float cx=132.5f+i*125,w=std::min(93.f,cv_menu_text::raster(label).width*.62f);
  if(pc_tab==i){
   using cv_menu_chrome::rect;
   const float x0=cx-w/2-14,x1=cx+w/2+14,y0=107,y1=131;
   rect(batch,x0+2,y0,x1-x0-4,y1-y0,0xFFD9B25F);rect(batch,x0,y0+2,x1-x0,y1-y0-4,0xFFD9B25F);rect(batch,x0+1,y0+1,x1-x0-2,y1-y0-2,0xFFD9B25F);
  }
  const size_t text_start=batch.quads.size();
  batch.text(label,cx,111,pc_tab==i?0xFF1A1206:0xFF9F9276,.62f,true,93);
  // The text batch draws a dark offset shadow first; on the gold plate the label must stay crisp, so drop it.
  if(pc_tab==i)batch.quads.erase(batch.quads.begin()+text_start,batch.quads.begin()+text_start+(batch.quads.size()-text_start)/2);
 }
}
void open_preview_assets(){
    if(appearance_assets_attempted)return;
    appearance_assets_attempted=true;
    if(const char* root=std::getenv("PS3_VFS_ROOT"))try{
        const auto system=cv_appearance::appearance_system_directory(std::filesystem::path(root));
        cv_appearance::skins::refresh(system);
        if(!appearance_preview.open(system))
            std::fprintf(stderr,"[appearance] Preview unavailable: %s\n",appearance_preview.error().c_str());
    }catch(const std::exception& e){std::fprintf(stderr,"[appearance] Preview unavailable: %s\n",e.what());}
}
// The outfits kept in the F7 saves (cv_save_outfit.h).
cv_save_outfit::Block outfit_capture(){
 cv_save_outfit::Outfit o;
 const int claire[3]={skin_pick,chris_claire_pick,steve_claire_pick},chris[3]={claire_chris_pick,chris_skin_pick,steve_chris_pick};
 for(unsigned r=0;r<3;r++){
  const unsigned c=cv_appearance::choice_of(r);
  if(claire[r]>=0){o.kind[r]=cv_save_outfit::CLAIRE_SKIN;o.skin[0]=cv_save_outfit::hash(cv_appearance::skins::name(unsigned(claire[r])));}
  else if(chris[r]>=0){o.kind[r]=cv_save_outfit::CHRIS_SKIN;o.skin[1]=cv_save_outfit::hash(cv_appearance::skins::name(unsigned(chris[r]),1));}
  else if(c!=cv_appearance::own_choice(r)&&c<cv_appearance::visible_appearance_count){
   o.kind[r]=cv_save_outfit::MODEL;o.model[r]=uint32_t(cv_save_outfit::hash(cv_appearance::catalog[c].archive));}
 }
 return cv_save_outfit::encode(o);
}
void outfit_apply(ppu_context* ctx,const cv_save_outfit::Block& block){
 using namespace cv_appearance;
 cv_save_outfit::Outfit o;
 if(!cv_save_outfit::decode(block,o)||block==outfit_capture()||cv_appearance::busy())return;   // none recorded, or already wearing it
 open_preview_assets();
 // One Claire skin and one Chris skin at a time (their textures are shared by the whole game).
 int pick[2]={-1,-1};unsigned body[2]={own_choice(0),own_choice(1)};
 for(unsigned who=0;who<2;who++){
  if(o.skin[who])pick[who]=skins::find([&](const std::string& n){return cv_save_outfit::hash(n)==o.skin[who];},who);
  if(o.skin[who]&&pick[who]<0)std::fprintf(stderr,"[appearance] the save's %s skin is not here any more: original outfit\n",who?"Chris":"Claire");
  if(!skins::select(pick[who],who))pick[who]=-1;
  if(pick[who]>=0)if(const unsigned slot=skins::game_slot(pick[who],who)){appearance_preview.invalidate(slot);body[who]=slot;}
 }
 int* const claire[3]={&skin_pick,&chris_claire_pick,&steve_claire_pick};int* const chris[3]={&claire_chris_pick,&chris_skin_pick,&steve_chris_pick};
 for(unsigned r=0;r<3;r++){
  *claire[r]=*chris[r]=-1;unsigned choice=own_choice(r);
  if(o.kind[r]==cv_save_outfit::CLAIRE_SKIN&&pick[0]>=0){*claire[r]=pick[0];choice=body[0];}
  else if(o.kind[r]==cv_save_outfit::CHRIS_SKIN&&pick[1]>=0){*chris[r]=pick[1];choice=body[1];}
  else if(o.kind[r]==cv_save_outfit::MODEL)
   for(unsigned c=0;c<visible_appearance_count;c++)if(uint32_t(cv_save_outfit::hash(catalog[c].archive))==o.model[r])choice=c;
  if(!request_for_load(ctx,r,choice,appearance_preview.asset(choice))&&choice!=own_choice(r)){
   std::fprintf(stderr,"[appearance] outfit of the save could not be used by character %u: original outfit\n",r);
   *claire[r]=*chris[r]=-1;request_for_load(ctx,r,own_choice(r),appearance_preview.asset(own_choice(r)));
  }
 }
 // Nobody wears it after all: its textures must not stay on.
 if(skin_pick<0&&chris_claire_pick<0&&steve_claire_pick<0)skins::select(-1,0);
 if(claire_chris_pick<0&&chris_skin_pick<0&&steve_chris_pick<0)skins::select(-1,1);
 appearance_preview.set_skin(skin_pick);appearance_preview.set_chris_skin(chris_skin_pick);
 sync_appearance_draft();
 std::fprintf(stderr,"[appearance] outfits of the save restored: Claire %u, Chris %u, Steve %u\n",choice_of(0),choice_of(1),choice_of(2));
}
const bool outfit_registered=(cv_save_outfit::capture=outfit_capture,cv_save_outfit::apply=outfit_apply,cv_save_outfit::busy=cv_appearance::busy,true);
// The runtime's status lines are English; the menu shows them in its own language (PT-BR or English).
std::string status_text(const char* status){
    using namespace cv_enhanced_text;
    const std::string s=status?status:"";
    if(s=="Select an appearance to apply")return tr(StatusSelect);
    if(s=="Appearance applied")return tr(StatusApplied);
    if(s=="Original appearance applied")return tr(StatusOriginal);
    if(s=="Incompatible model; original appearance retained")return tr(StatusIncompatible);
    if(s=="Loading appearance...")return tr(StatusLoading);
    if(s=="Selected; applies when gameplay starts")return tr(StatusWhenPlaying);
    if(s=="Selected; applies when that character enters")return tr(AppliesLater);
    if(s.find("retained")!=std::string::npos)return tr(StatusFailed);   // load/setup failures
    return s;
}
void draw_preview(cv_menu_text::TextBatch& batch,unsigned choice){
    appearance_preview.select(choice);
    appearance_preview.append(batch.quads,390,135,230,225);
    if(!appearance_preview.is_static()||!appearance_preview.error().empty())   // the still image does not turn: no "360°" caption
    batch.text(tr(appearance_preview.error().empty()?cv_enhanced_text::Preview:cv_enhanced_text::NoPreview),505,364,0xCFDCCEB1,.45f,true,230);
}
// The Appearance tab: one entry per playable character, applied as soon as it changes; the preview
// follows the selected entry. Help text goes above the legend band (R1), the list never reaches it.
void draw_appearance_tab(cv_menu_text::TextBatch& batch){
    using namespace cv_enhanced_text;
    static const char* const names[3]={"Claire","Chris","Steve"};
    open_preview_assets();
    if(!draft.active)sync_appearance_draft();
    const unsigned playing=cv_appearance::playing_character();
    cv_menu_chrome::band(batch,20,378,138,352);
    for(int row=0;row<5;row++){
        const float y=row<3?146.f+row*42:row==3?282.f:318.f,h=row<3?38.f:24.f;
        if(pc_row==row)cv_menu_chrome::row_highlight(batch,22,376,y-5,h);
        const auto color=row_color(pc_row==row);
        if(row<3){
            batch.text(names[row],32,y,color,.62f,false,200);
            if(playing==unsigned(row)){
                const std::string tag=tr(PlayingNow);
                const float width=std::min(160.f,cv_menu_text::raster(tag).width*.42f);
                batch.text(tag,370-width,y+3,0xFFE0BB6C,.42f,false,160);
            }
            const std::string label=
                (row==0&&draft.skin_pick>=0)?cv_appearance::skins::name(unsigned(draft.skin_pick)):
                (row==0&&draft.claire_chris_pick>=0)?cv_appearance::skins::name(unsigned(draft.claire_chris_pick),1):
                (row==2&&draft.steve_chris_pick>=0)?cv_appearance::skins::name(unsigned(draft.steve_chris_pick),1):
                (row==1&&draft.chris_claire_pick>=0)?cv_appearance::skins::name(unsigned(draft.chris_claire_pick)):
                (row==2&&draft.steve_claire_pick>=0)?cv_appearance::skins::name(unsigned(draft.steve_claire_pick)):
                (row==1&&draft.chris_skin_pick>=0)?cv_appearance::skins::name(unsigned(draft.chris_skin_pick),1):
                cv_appearance::catalog[draft.choice[row]].name;
            batch.text(std::string("< ")+label+" >",32,y+21,color,.43f,false,335);
        }else batch.text(tr(row==3?RestoreAll:Back),32,y,color,.62f,false,335);
    }
    const unsigned who=pc_row<3?unsigned(pc_row):(playing<3?playing:0u);
    unsigned shown=draft.choice[who];
    {
     const int own_claire=who==0?draft.skin_pick:who==1?draft.chris_claire_pick:draft.steve_claire_pick;
     const int own_chris=who==0?draft.claire_chris_pick:who==1?draft.chris_skin_pick:draft.steve_chris_pick;
     appearance_preview.set_skin(shown==0?own_claire:-1);
     appearance_preview.set_chris_skin(shown==2?own_chris:-1);
    }
    draw_preview(batch,shown);
    const std::string help=pc_row<3?(playing<4&&unsigned(pc_row)!=playing?tr(AppliesLater):status_text(cv_appearance::status())):pc_row==3?tr(AppearanceHelp):std::string();
    if(pc_row<3){
        // First line: what this row is for (each character keeps its own choice); second: the row's state.
        std::string row_help=tr(AppearanceRow);const size_t at=row_help.find("%s");
        if(at!=std::string::npos)row_help.replace(at,2,names[pc_row]);
        batch.text(row_help,320,cv_menu_chrome::kHelpY2,0xCFDCCEB1,.47f,true,590);
    }
    if(!help.empty())batch.text(help,320,cv_menu_chrome::kHelpY,0xCFDCCEB1,.47f,true,590);
}
void draw_extra(cv_menu_text::TextBatch& batch,const ppu_context* caller){
 using namespace cv_enhanced_text;
 if(pc_tab==3){draw_appearance_tab(batch);cv_menu_chrome::band(batch,20,620,418,444);cv_menu_chrome::legend(batch,tab_hint_kind());return;}
 if(pc_tab==1)cv_menu_chrome::band(batch,20,620,140,348);
 else cv_menu_chrome::band(batch,20,620,140,340);
 for(int row=0;row<menu_rows();row++){
  const float y=pc_tab==1?148.f+row*41:150.f+row*38;
  if(pc_row==row){if(pc_tab==1)cv_menu_chrome::row_highlight(batch,22,618,y-6,33);else cv_menu_chrome::row_highlight(batch,22,618,y-5,30);}
  const auto color=row_color(pc_row==row);
  if(pc_tab==1){
   const Id id=row==0?Music:row==1?Voices:row==2?Effects:row==3?Restore:Back;
   batch.text(tr(id),32,y,color,.66f,false,365);
   if(row<3){
    const int v=cv_enhanced_get(audio_setting(row));batch.text("< "+std::to_string(v)+"% >",456,y,color,.66f,false,145);
    batch.quads.push_back({40,y+30,520,3,0x6FAFAFAF,0xFFFFFFFF});
    if(v)batch.quads.push_back({40,y+30,520.f*v/100,3,0xFFDCCEB1,0xFFFFFFFF});
   }
  }else{
   // Gameplay: Movement style, Combat HUD, Manual reload, Battle Game, Back.
   const Id names[]={Back,CombatHUD,ManualReload,Battle,Back};
   batch.text(row==0?modern_text(0):tr(names[row]),32,y,color,.62f,false,219);
   if(row<4){
    const std::string v=row==0?modern_text(cv_modern_get()?2:1):tr(cv_enhanced_get(row==1?13:row==2?14:10)?On:Off);
    batch.text("< "+v+" >",255,y,color,.58f,false,125);
   }
  }
 }
 if(pc_tab==2){
  if(pc_row==0){batch.text(modern_text(3),320,cv_menu_chrome::kHelpY2,0xCFDCCEB1,.47f,true,590);batch.text(modern_text(4),320,cv_menu_chrome::kHelpY,0xCFDCCEB1,.45f,true,590);}
  else if(pc_row<4)batch.text(tr(pc_row==1?HUDHelp:pc_row==2?ReloadHelp:BattleHelp),320,cv_menu_chrome::kHelpY,0xCFDCCEB1,.47f,true,590);
 }else if(pc_row<3)batch.text(tr(pc_row==0?MusicHelp:pc_row==1?VoicesHelp:EffectsHelp),320,cv_menu_chrome::kHelpY,0xCFDCCEB1,.51f,true,570);
 cv_menu_chrome::band(batch,20,620,418,444);
 cv_menu_chrome::legend(batch,tab_hint_kind());
}
// Appearance tab input. Scrolling with Left/Right updates only the draft + 2D preview
// instantaneously (zero 3D model loading); Confirm / tab switch / Back applies the final choice once.
bool appearance_input(ppu_context* ctx,uint32_t input,uint32_t repeat){
 if(!draft.active)sync_appearance_draft();
 if(repeat&kUp){pc_row=(pc_row+4)%5;sound(ctx,2);}
 else if(repeat&kDown){pc_row=(pc_row+1)%5;sound(ctx,2);}
 else if(pc_row<3&&(repeat&(kLeft|kRight))){
  unsigned choice=draft.choice[pc_row];
  if(pc_row==0){
   const unsigned skins=cv_appearance::skins::count(),chris_skins=cv_appearance::skins::count(1),extra=skins+chris_skins,total=cv_appearance::visible_appearance_count+extra;
   unsigned at=draft.skin_pick>=0?1+unsigned(draft.skin_pick):draft.claire_chris_pick>=0?1+skins+unsigned(draft.claire_chris_pick):choice==0?0:extra+choice;
   at=(at+((repeat&kRight)?1:total-1))%total;
   const int pick=at>=1&&at<=skins?int(at-1):-1;
   const int chris_pick=at>skins&&at<=extra?int(at-skins-1):-1;
   if(chris_pick>=0){
    draft.skin_pick=-1;draft.claire_chris_pick=chris_pick;draft.choice[0]=2;
   }else{
    draft.claire_chris_pick=-1;draft.skin_pick=pick;draft.choice[0]=(pick>=0||at==0)?0u:(at-extra);
   }
  }else if(pc_row==1){
   constexpr unsigned chris=2;
   const unsigned skins=cv_appearance::skins::count(1),claire_skins=cv_appearance::skins::count(0),visible=cv_appearance::visible_appearance_count,total=visible+skins+claire_skins;
   unsigned at=draft.chris_claire_pick>=0?visible+skins+unsigned(draft.chris_claire_pick):draft.chris_skin_pick>=0?chris+1+unsigned(draft.chris_skin_pick):choice<=chris?choice:choice+skins;
   at=(at+((repeat&kRight)?1:total-1))%total;
   if(at>=visible+skins){
    draft.chris_skin_pick=-1;draft.chris_claire_pick=int(at-visible-skins);draft.choice[1]=0;
   }else if(at>chris&&at<=chris+skins){
    draft.chris_claire_pick=-1;draft.chris_skin_pick=int(at-chris-1);draft.choice[1]=chris;
   }else{
    draft.chris_claire_pick=-1;draft.chris_skin_pick=-1;draft.choice[1]=at<=chris?at:at-skins;
   }
  }else{
   const unsigned visible=cv_appearance::visible_appearance_count,chris_skins=cv_appearance::skins::count(1),claire_skins=cv_appearance::skins::count(0),total=visible+chris_skins+claire_skins;
   unsigned at=draft.steve_claire_pick>=0?visible+chris_skins+unsigned(draft.steve_claire_pick):draft.steve_chris_pick>=0?visible+unsigned(draft.steve_chris_pick):choice;
   at=(at+((repeat&kRight)?1:total-1))%total;
   if(at>=visible+chris_skins){
    draft.steve_chris_pick=-1;draft.steve_claire_pick=int(at-visible-chris_skins);draft.choice[2]=0;
   }else if(at>=visible){
    draft.steve_claire_pick=-1;draft.steve_chris_pick=int(at-visible);draft.choice[2]=2;
   }else{
    draft.steve_chris_pick=-1;draft.steve_claire_pick=-1;draft.choice[2]=at;
   }
  }
  draft.dirty[pc_row]=true;
  sound(ctx,2);
 }
 else if(pc_row<3&&(input&kConfirm)){
  if(!cv_appearance::busy()){
   draft.dirty[pc_row]=true;
   const bool ok=commit_appearance_draft(ctx);
   sound(ctx,ok?3:0);
  }
 }
 else if(pc_row==3&&(input&kConfirm)){
  cv_appearance::restore_all(ctx);cv_appearance::skins::select(-1);cv_appearance::skins::select(-1,1);
  skin_pick=-1;chris_skin_pick=-1;claire_chris_pick=-1;steve_chris_pick=-1;chris_claire_pick=-1;steve_claire_pick=-1;
  appearance_preview.set_skin(-1);appearance_preview.set_chris_skin(-1);
  sync_appearance_draft();
  sound(ctx,3);
 }
 return true;
}
bool extra_input(ppu_context* ctx,uint32_t input,uint32_t repeat){
 if(pc_tab==0)return false;
 if(pc_tab==3)return appearance_input(ctx,input,repeat);
 if(repeat&kUp){pc_row=(pc_row+menu_rows()-1)%menu_rows();sound(ctx,2);}
 else if(repeat&kDown){pc_row=(pc_row+1)%menu_rows();sound(ctx,2);}
 else if(pc_tab==1&&pc_row<3&&((repeat&(kLeft|kRight))||(input&kConfirm))){int which=audio_setting(pc_row);cv_pc_settings_change(which,std::clamp(cv_enhanced_get(which)+((repeat&kLeft)?-5:5),0,100));sound(ctx,2);}
 else if(pc_tab==1&&pc_row==3&&(input&kConfirm)){cv_pc_settings_change(8,100);cv_pc_settings_change(15,100);cv_pc_settings_change(9,100);sound(ctx,3);}
 else if(pc_tab==2&&pc_row==0&&((repeat&(kLeft|kRight))||(input&kConfirm))){cv_modern_change(!cv_modern_get());sound(ctx,2);}
 else if(pc_tab==2&&pc_row>=1&&pc_row<=3&&((repeat&(kLeft|kRight))||(input&kConfirm))){
  const int which=pc_row==1?13:pc_row==2?14:10;cv_pc_settings_change(which,!cv_enhanced_get(which));sound(ctx,2);
 }
 return true;
}

/* Our label is drawn after the game's whole frame, so nothing the game draws
 * can cover it; it takes on itself what the game's layers do to its rows. */
/* screen and fade_bits: what this frame's rows are drawn with, which is what
 * the menu found when it ran the frame before (see CV_FN_MENU_INPUT). The
 * backend draws our batch over this same frame of the game's. */
void draw_entry(const ppu_context* caller,uint32_t screen,uint32_t fade_bits) {
    if(screen!=0) { rsx_d3d12_set_ui_quads(nullptr,0); return; }
    TextBatch batch; batch.text(cv_enhanced_language()==0?"CONFIGURA\xC3\x87\xC3\x95" "ES DO RECOMP":"RECOMP SETTINGS",32,310,selected_color(pc_selected));
    /* The black layer: the rows darken under it as it thickens. */
    float fade; std::memcpy(&fade,&fade_bits,4);
    const float shade=1.f-std::clamp(fade,0.f,1.f);
    /* A confirmation box (RESET GAME) is open: the game draws it over its rows,
     * which show through faintly at their first letters and fade out under it. */
    const bool boxed=vm_read32(kDialog)!=0;
    if(shade<1.f || boxed)
        for(auto& q:batch.quads) {
            const float under=boxed?std::clamp((95.f-q.x)/55.f,0.f,1.f)*.5f:1.f;
            auto channel=[&](int s) { return uint32_t(float((q.argb>>s)&255)*shade)<<s; };
            q.argb=(uint32_t(float(q.argb>>24)*under)<<24)|channel(16)|channel(8)|channel(0);
        }
    batch.submit(caller);
}
void draw_settings(const ppu_context* caller) {
    static const char* resolution[]={"480P",cv_enhanced_language()==0?"720P (NATIVA)":"720P (NATIVE)","1080P","1440P","4K"};
    const std::string off=tr(cv_enhanced_text::Off);
    const char* aa[]={off.c_str(),"FXAA","SMAA"};
    const std::string modes[]={tr(cv_enhanced_text::Window),tr(cv_enhanced_text::Borderless),tr(cv_enhanced_text::Fullscreen)};
    const char* mode[]={modes[0].c_str(),modes[1].c_str(),modes[2].c_str()};
    rsx_d3d12_set_ui_retained(1);
    TextBatch batch;
    draw_tabs(batch);
    cv_appearance::frame(const_cast<ppu_context*>(caller),true);
    if(pc_tab){draw_extra(batch,caller);batch.submit(caller);auto work=call_context(caller);invoke(&work,CV_FN_MENU_FRAME);return;}
    using namespace cv_enhanced_text;
    const std::string labels[]={tr(Resolution),tr(AA),tr(Mode),tr(Brightness),tr(Contrast),tr(Saturation),tr(Sharpness),tr(FilmFilter),tr(DynamicShadows),tr(Reset),tr(Back)};
    char brightness[24],contrast[24],saturation[24],sharpness[24];
    std::snprintf(brightness,sizeof brightness,"%+d%%",-80+values[3]);
    std::snprintf(contrast,sizeof contrast,"%d%%",50+values[4]);
    std::snprintf(saturation,sizeof saturation,"%d%%",values[5]);
    if(values[6])std::snprintf(sharpness,sizeof sharpness,"%d%%",values[6]);
    else std::snprintf(sharpness,sizeof sharpness,"%s",off.c_str());
    const std::string on=tr(On);
    const char* current[]={resolution[values[0]],aa[values[1]],mode[values[2]],brightness,contrast,saturation,sharpness,values[7]?on.c_str():off.c_str(),values[8]?on.c_str():off.c_str()};
    cv_menu_chrome::band(batch,20,620,138,380);
    for(int row=0;row<kPcRowCount;row++) {
        const auto color=row_color(pc_row==row);const float y=142.f+row*21.f;
        if(pc_row==row)cv_menu_chrome::row_highlight(batch,22,618,y-1,20);
        batch.text(labels[row],32,y,color,.65f,false,305);
        if(row<kSettingCount)batch.text(std::string("< ")+current[row]+" >",350,y,color,.63f,false,250);
    }
    if(pc_row==7||pc_row==8)batch.text(tr(pc_row==7?RestartApply:ShadowHelp),320,cv_menu_chrome::kHelpY,0xCFDCCEB1,.45f,true,590);
    cv_menu_chrome::band(batch,20,620,418,444);
    cv_menu_chrome::legend(batch,tab_hint_kind());
    batch.submit(caller);
    auto work=call_context(caller);invoke(&work,CV_FN_MENU_FRAME);
}
bool move_extra_row(uint32_t& cursor, bool& selected, uint32_t repeat) {
    if(selected && (repeat&kDown)) { selected=false; return true; }
    if(selected && (repeat&kUp)) { selected=false;cursor=4;return true; }
    if(!selected && ((cursor==4&&(repeat&kDown)) || (cursor==5&&(repeat&kUp)))) {
        selected=true;cursor=5;return true;
    }
    return false;
}
void consume(uint32_t input,uint32_t repeat) {vm_write32(input,0);vm_write32(repeat,0);}
}

void CV_FN_MENU_RESET(ppu_context* ctx) {
    pad_keyboard_reserve(0,0);
    rsx_d3d12_set_ui_retained(0);
    pc_selected=pc_open=drawing_main=false; pc_row=0;pc_tab=0;tab_q=tab_e=pc_keyboard_tabs=false;tab_pad.fill(0);
    rsx_d3d12_set_ui_quads(nullptr,0);
    CV_OG_MENU_RESET(ctx);
}
void CV_FN_MENU_COLOR(ppu_context* ctx) {
    if(drawing_main && pc_selected && uint32_t(ctx->gpr[5])==CV_MENU_ROW_TEXT)ctx->gpr[4]=0x7FAFAFAF;
    CV_OG_MENU_COLOR(ctx);
}
static std::atomic<ULONGLONG> g_option_active_until{0};
void CV_FN_MENU_INPUT(ppu_context* ctx) {
    g_option_active_until.store(GetTickCount64() + 140, std::memory_order_relaxed);
    if(!enabled()) {pad_keyboard_reserve(0,0);rsx_d3d12_set_ui_retained(0);CV_OG_MENU_INPUT(ctx);return;}
    const uint32_t port=uint32_t(ctx->gpr[3]);
    if(port>6) {CV_OG_MENU_INPUT(ctx);return;}
    const bool interactive=ctx->gpr[4]!=0 && vm_read32(kDialog)==0;
    const uint32_t input_address=kInput+port*60,repeat_address=kRepeat+port*60;
    uint32_t input=interactive?vm_read32(input_address):0;
    uint32_t repeat=interactive?vm_read32(repeat_address):0;
    uint32_t cursor=vm_read32(kCursor);
    if(pc_selected && cursor!=5)pc_selected=false;

    if(pc_open) {
        int tab_change=keyboard_tab(port,interactive);
        if(input&kCancel || ((input&kConfirm)&&menu_back())) {
            if(pc_tab==3&&!cv_appearance::busy())commit_appearance_draft(ctx);
            draft.active=false;
            rsx_d3d12_set_ui_retained(0);
            rsx_d3d12_set_ui_quads(nullptr,0);
            pad_keyboard_reserve(0,0);
            pc_open=false;pc_selected=true;vm_write32(kCursor,5);sound(ctx,0);
            consume(input_address,repeat_address);input=0;repeat=0;ctx->gpr[4]=0;
        } else {
            if(tab_change) {
                if(pc_tab==3&&!cv_appearance::busy())commit_appearance_draft(ctx);
                pc_tab=(pc_tab+tab_change+kTabCount)%kTabCount;pc_row=0;pc_adjust_direction=0;
                if(pc_tab==3)sync_appearance_draft();
                sound(ctx,2);
            }
            else if(extra_input(ctx,input,repeat)) {}
            else if(repeat&kUp) {pc_row=(pc_row+kPcRowCount-1)%kPcRowCount;pc_adjust_direction=0;sound(ctx,2);}
            else if(repeat&kDown) {pc_row=(pc_row+1)%kPcRowCount;pc_adjust_direction=0;sound(ctx,2);}
            else if(pc_row==kResetColorsRow && (input&kConfirm)) { reset_colors();sound(ctx,3); }
            else if(pc_row>=0 && pc_row<kSettingCount && ((repeat&(kLeft|kRight)) || (input&kConfirm))) {
                const int setting=pc_row;
                if(setting<3||setting>=6) {
                    const int limit=setting==0?5:setting==6?11:setting>=7?2:3;
                    const int step=(repeat&kLeft)?-1:1,unit=setting==6?10:1;
                    values[setting]=((values[setting]/unit+step+limit)%limit)*unit;
                    pc_adjust_direction=0;pc_adjust_started=0;
                } else {
                    const int direction=(repeat&kLeft)?-1:1;
                    const ULONGLONG now=GetTickCount64();
                    if(pc_adjust_direction!=direction) {pc_adjust_direction=direction;pc_adjust_started=now;}
                    const ULONGLONG held=now-pc_adjust_started;
                    const int step=held>=1200?8:held>=500?3:1;
                    const int maximum=setting==3?160:setting==4?130:200;
                    values[setting]=std::clamp(values[setting]+direction*step,0,maximum);
                }
                cv_pc_settings_change(setting>=7?setting+4:setting,values[setting]);sound(ctx,2);
            } else pc_adjust_direction=0;
            consume(input_address,repeat_address);draw_settings(ctx);ctx->gpr[3]=0;return;
        }
    }
    if(!pc_open && interactive && !(input&(kCancel|kConfirm))) {
        if(move_extra_row(cursor,pc_selected,repeat)) {
            vm_write32(kCursor,cursor);consume(input_address,repeat_address);sound(ctx,2);
        }
    } else if(!pc_open && interactive && pc_selected && (input&kConfirm) && !(input&kCancel)) {
        pc_open=true;pc_selected=false;pc_row=0;pc_tab=0;
        pad_keyboard_reserve('Q','E');
        tab_pad.fill(0);if(port<PAD_PHYS_MAX)tab_pad[port]=tab_buttons(port);
        tab_q=(GetAsyncKeyState('Q')&0x8000)!=0;tab_e=(GetAsyncKeyState('E')&0x8000)!=0;pc_adjust_direction=0;read_settings();sound(ctx,3);
        consume(input_address,repeat_address);draw_settings(ctx);ctx->gpr[3]=0;return;
    }
    /* The rows lag the menu's state by a frame: keep it a frame, and when the
     * menu did not run the frame before (it was on a sub-screen), draw nothing
     * yet. */
    static uint32_t last_screen=~0u,last_fade=0,last_frame=0;
    const uint32_t frame=cellGcm_flip_submit_count();
    static const bool interpolated=[] {
        const char* fps=std::getenv("CV_FPS_TEST_60"),*pose=std::getenv("CV_RENDER_INTERPOLATION"),*smooth=std::getenv("CV_SMOOTH_ANIMATION");
        return fps&&std::strcmp(fps,"1")==0&&((pose&&std::strcmp(pose,"1")==0)||(smooth&&std::strcmp(smooth,"1")==0));
    }();
    const uint32_t screen=rsx_ui_menu_contiguous(frame,last_frame,interpolated)?last_screen:~0u,fade=last_fade;
    last_screen=vm_read32(kScreen);last_fade=vm_read32(kFade);last_frame=frame;
    drawing_main=true;CV_OG_MENU_INPUT(ctx);finish(ctx);drawing_main=false;
    draw_entry(ctx,screen,fade);
}

// Title-screen quick shortcut to the Appearance / Skins panel (Tab, Controller Y/Triangle, or Mouse click).
// Keeps the Appearance tab inside OPTIONS -> RECOMP SETTINGS untouched.
namespace {
bool title_skins_open=false;
bool title_hint_drawn=false;
bool title_tab_prev=false,title_mouse_prev=false,title_north_prev=false;
uint32_t title_prev_dir=0,title_prev_btn=0;
ULONGLONG title_dir_since=0,title_dir_last=0;

void close_title_skins(ppu_context* ctx,bool commit,bool play_sfx){
 if(!title_skins_open)return;
 if(commit&&ctx&&!cv_appearance::busy())commit_appearance_draft(ctx);
 draft.active=false;
 title_skins_open=false;
 rsx_d3d12_set_ui_retained(0);
 rsx_d3d12_set_ui_quads(nullptr,0);
 if(cv_port_modal::mask()==0)g_pad_block=0;
 if(play_sfx&&ctx)sound(ctx,0);
}

void draw_title_skins_button(const ppu_context* caller,float bx,bool hovered){
 using namespace cv_menu_text;
 TextBatch batch;
 const bool pt=(cv_enhanced_language()==0);
 const int last=pad_last_input();
 const bool is_ps=(last==PAD_KIND_DS4||last==PAD_KIND_DUALSENSE);
 const bool is_pad=(last==PAD_KIND_XINPUT||is_ps||last==PAD_KIND_SWITCH);
 const char* cap=is_ps?"\xE2\x96\xB3":is_pad?"Y":"TAB";
 const char* label=pt?"APAR\xC3\x8ANCIA / SKINS":"APPEARANCE / SKINS";
 const float by=446.f,bw=148.f,bh=22.f;
 const uint32_t bg=hovered?0xE41B2334u:0xCC0D1018u;
 const uint32_t border=hovered?0xFFF0D48Au:0xB8C8AE6Cu;
 const uint32_t accent=hovered?0xFFF6DF9Bu:0xE0D4B46Au;
 // Main pill background + gold frame + left accent bar
 batch.quads.push_back({bx,by,bw,bh,bg,0xFFFFFFFFu});
 batch.quads.push_back({bx,by,bw,1.1f,border,0xFFFFFFFFu});
 batch.quads.push_back({bx,by+bh-1.1f,bw,1.1f,border,0xFFFFFFFFu});
 batch.quads.push_back({bx,by,1.1f,bh,border,0xFFFFFFFFu});
 batch.quads.push_back({bx+bw-1.1f,by,1.1f,bh,border,0xFFFFFFFFu});
 batch.quads.push_back({bx+1.1f,by+1.1f,2.6f,bh-2.2f,accent,0xFFFFFFFFu});
 // Keycap badge on the left
 const float cw=is_pad?18.f:28.f,ch=14.f,cx=bx+9.f,cy=by+(bh-ch)*0.5f;
 batch.quads.push_back({cx,cy,cw,ch,0xFFE8E2D4u,0xFFFFFFFFu});
 batch.quads.push_back({cx,cy+ch-1.4f,cw,1.4f,0xFF9C9482u,0xFFFFFFFFu});
 batch.text(cap,cx+cw*0.5f,cy+1.f,0xFF14171Fu,is_pad?0.42f:0.36f,true,cw-2.f);
 // Label text
 batch.text(label,cx+cw+7.f,by+5.f,hovered?0xFFFFF6DEu:0xFFE6DECBu,0.41f,false,bw-(cw+22.f));
 batch.submit(caller);
}

void draw_title_skins_panel(const ppu_context* caller){
 using namespace cv_menu_text;
 rsx_d3d12_set_ui_retained(1);
 TextBatch batch;
 // Full-screen translucent dark backdrop over the title art
 batch.quads.push_back({0.f,0.f,640.f,480.f,0xDC080A10u,0xFFFFFFFFu});
 // Header bar matching RECOMP SETTINGS styling
 const bool pt=(cv_enhanced_language()==0);
 batch.quads.push_back({20.f,42.f,600.f,36.f,0xD011151Eu,0xFFFFFFFFu});
 batch.quads.push_back({20.f,78.f,600.f,1.5f,0xD8D4B46Au,0xFFFFFFFFu});
 batch.text(pt?"APAR\xC3\x8ANCIA / SKINS":"APPEARANCE / SKINS",320.f,48.f,0xFFF0DCACu,0.82f,true,560.f);
 cv_appearance::frame(const_cast<ppu_context*>(caller),true);
 draw_appearance_tab(batch);
 cv_menu_chrome::band(batch,20,620,418,444);
 cv_menu_chrome::legend(batch,3);
 batch.submit(caller);
}
}

extern "C" void cv_appearance_title_frame(ppu_context* ctx, bool title_ready){
 if(!enabled()||pc_open||cv_port_modal::mask()!=0){
  if(title_skins_open)close_title_skins(ctx,true,false);
  if(title_hint_drawn){rsx_d3d12_set_ui_quads(nullptr,0);title_hint_drawn=false;}
  return;
 }
 if(!title_ready){
  if(title_skins_open)close_title_skins(ctx,true,false);
  if(title_hint_drawn){rsx_d3d12_set_ui_quads(nullptr,0);title_hint_drawn=false;}
  title_tab_prev=title_mouse_prev=title_north_prev=false;
  return;
 }
 const HWND gw=static_cast<HWND>(rsx_d3d12_window());
 const bool front=(!gw||GetForegroundWindow()==gw);
 // Poll physical controllers for Y/Triangle (open) and navigation when open
 uint32_t pad_btns=0;
 for(int p=0;p<PAD_PHYS_MAX;++p){
  PadPhys pp{};
  if(pad_phys_poll(p,&pp)&&pp.connected){
   pad_btns|=pp.buttons;
   if(pp.ly<72)pad_btns|=(1u<<PB_UP);
   else if(pp.ly>184)pad_btns|=(1u<<PB_DOWN);
   if(pp.lx<72)pad_btns|=(1u<<PB_LEFT);
   else if(pp.lx>184)pad_btns|=(1u<<PB_RIGHT);
  }
 }
 // Compute real right edge in 4:3-centred virtual units so the button sits in the true bottom-right corner on 16:9/21:9/4:3
 float bx=586.f;
 bool hovered=false,clicked=false;
 const bool lbtn=front&&(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
 if(gw&&IsWindow(gw)){
  RECT cr{};
  if(GetClientRect(gw,&cr)&&cr.right>0&&cr.bottom>0){
   const float right_edge=320.f+(float(cr.right)*0.5f)*480.f/float(cr.bottom);
   bx=std::max(480.f,right_edge-148.f-10.f);
   POINT pt{};
   if(front&&GetCursorPos(&pt)&&ScreenToClient(gw,&pt)){
    const float vx=320.f+(float(pt.x)-float(cr.right)*0.5f)*480.f/float(cr.bottom);
    const float vy=float(pt.y)*480.f/float(cr.bottom);
    hovered=(vx>=bx&&vx<=bx+148.f&&vy>=446.f&&vy<=468.f);
    if(hovered&&lbtn&&!title_mouse_prev)clicked=true;
   }
  }
 }
 title_mouse_prev=lbtn;
 // Safety lock: ignore Alt+Tab, Ctrl+Tab, Shift+Tab, Win+Tab — only bare Tab opens/closes
 const bool mod_down=(GetAsyncKeyState(VK_MENU)&0x8000)||(GetAsyncKeyState(VK_CONTROL)&0x8000)||
                     (GetAsyncKeyState(VK_SHIFT)&0x8000)||(GetAsyncKeyState(VK_LWIN)&0x8000)||
                     (GetAsyncKeyState(VK_RWIN)&0x8000);
 const bool tab_raw=front&&(GetAsyncKeyState(VK_TAB)&0x8000)!=0;
 const bool tab_edge=tab_raw&&!title_tab_prev&&!mod_down;
 title_tab_prev=tab_raw;
 const bool north_down=front&&((pad_btns&(1u<<PB_NORTH))!=0);
 const bool north_edge=north_down&&!title_north_prev;
 title_north_prev=north_down;

 if(!title_skins_open){
  if(tab_edge||north_edge||clicked){
   title_skins_open=true;
   title_hint_drawn=false;
   pc_tab=3;pc_row=0;
   sync_appearance_draft();
   open_preview_assets();
   g_pad_block=1;
   title_prev_dir=0;title_prev_btn=0xFFFFFFFFu;title_dir_since=title_dir_last=0;
   sound(ctx,3);
   draw_title_skins_panel(ctx);
   return;
  }
  draw_title_skins_button(ctx,bx,hovered);
  title_hint_drawn=true;
  return;
 }

 // Panel is open on the title screen: keep game pad blocked and handle navigation
 g_pad_block=1;
 uint32_t cur_dir=0,cur_btn=0;
 if(front){
  if((GetAsyncKeyState(VK_UP)&0x8000)||(GetAsyncKeyState('W')&0x8000)||(pad_btns&(1u<<PB_UP)))cur_dir|=kUp;
  if((GetAsyncKeyState(VK_DOWN)&0x8000)||(GetAsyncKeyState('S')&0x8000)||(pad_btns&(1u<<PB_DOWN)))cur_dir|=kDown;
  if((GetAsyncKeyState(VK_LEFT)&0x8000)||(GetAsyncKeyState('A')&0x8000)||(pad_btns&(1u<<PB_LEFT)))cur_dir|=kLeft;
  if((GetAsyncKeyState(VK_RIGHT)&0x8000)||(GetAsyncKeyState('D')&0x8000)||(pad_btns&(1u<<PB_RIGHT)))cur_dir|=kRight;
  const bool k_ok=(GetAsyncKeyState(VK_RETURN)&0x8000)||(GetAsyncKeyState(VK_SPACE)&0x8000)||(GetAsyncKeyState('K')&0x8000)||(GetAsyncKeyState('Z')&0x8000);
  const bool k_back=(GetAsyncKeyState(VK_ESCAPE)&0x8000)||(GetAsyncKeyState(VK_BACK)&0x8000)||(GetAsyncKeyState('X')&0x8000)||tab_edge;
#ifdef CV_REGION_JP
  const bool p_ok=(pad_btns&(1u<<PB_EAST))!=0;
  const bool p_back=(pad_btns&(1u<<PB_SOUTH))!=0;
#else
  const bool p_ok=(pad_btns&(1u<<PB_SOUTH))!=0;
  const bool p_back=(pad_btns&(1u<<PB_EAST))!=0;
#endif
  if(k_ok||p_ok)cur_btn|=kConfirm;
  if(k_back||p_back)cur_btn|=kCancel;
 }
 const uint32_t input=(cur_btn&~title_prev_btn);
 title_prev_btn=cur_btn;
 uint32_t repeat=0;
 const ULONGLONG now=GetTickCount64();
 if(cur_dir!=title_prev_dir){
  repeat=cur_dir&~title_prev_dir;
  title_prev_dir=cur_dir;
  title_dir_since=now;title_dir_last=now;
 } else if(cur_dir&&(now-title_dir_since)>=300&&(now-title_dir_last)>=95){
  repeat=cur_dir;
  title_dir_last=now;
 }

 if((input&kCancel)||((input&kConfirm)&&pc_row==4)){
  close_title_skins(ctx,true,true);
  return;
 }
 appearance_input(ctx,input,repeat);
 draw_title_skins_panel(ctx);
}

extern "C" int cv_native_pc_menu_selftest(void) {
    int failures=0;
    auto check=[&](bool ok,const char* message) { if(!ok) {++failures;std::fprintf(stderr,"[pc-menu-test] FAIL: %s\n",message);} };
    ppu_context original{},scratch{};
    auto* previous=g_active_ctx;
    auto previous_tail=g_trampoline_fn;
    g_active_ctx=&original;g_trampoline_fn=context_test_tail;
    invoke(&scratch,context_test_call);
    check(scratch.gpr[3]==0xC0FFEE,"copied context active during guest and tail calls");
    check(g_active_ctx==&original && g_trampoline_fn==context_test_tail,"caller context and pending tail restored");
    g_active_ctx=previous;g_trampoline_fn=previous_tail;
    uint32_t cursor=4;bool selected=false;
    check(move_extra_row(cursor,selected,kDown)&&selected&&cursor==5,"DEFAULT -> RECOMP SETTINGS");
    check(move_extra_row(cursor,selected,kDown)&&!selected&&cursor==5,"RECOMP SETTINGS -> EXIT");
    check(move_extra_row(cursor,selected,kUp)&&selected&&cursor==5,"EXIT -> RECOMP SETTINGS");
    check(move_extra_row(cursor,selected,kUp)&&!selected&&cursor==4,"RECOMP SETTINGS -> DEFAULT");
    cursor=1;selected=false;
    check(!move_extra_row(cursor,selected,kDown)&&cursor==1&&!selected,"existing rows keep native navigation");
    cursor=5;
    check(!move_extra_row(cursor,selected,kDown)&&cursor==5&&!selected,"EXIT wrap remains native");
    pc_tab=1;check(menu_rows()==5&&audio_setting(0)==8&&audio_setting(1)==15&&audio_setting(2)==9,"audio tab: music, voices, effects, restore, back");
    pc_tab=2;check(menu_rows()==5,"gameplay tab: movement, HUD, reload, Battle Game, back");
    pc_tab=3;check(menu_rows()==5,"appearance tab: Claire, Chris, Steve, restore all, back");
    check(kTabCount==4,"four tabs");pc_tab=0;
    {TextBatch chrome;cv_menu_chrome::top_band(chrome);cv_menu_chrome::legend(chrome,PAD_INPUT_KEYBOARD);cv_menu_chrome::legend(chrome,PAD_KIND_XINPUT);
     check(!chrome.quads.empty()&&chrome.quads.size()<131072,"bands and legend fit single GPU batch");
     for(const auto& q:chrome.quads)check(q.x>=0&&q.x+q.w<=640&&q.y>=100&&q.y+q.h<=448,"bands and legend stay in the menu panel");}
    TextBatch text;text.text("RECOMP SETTINGS",32,310,0xFFFFFFFF);
    check(!text.quads.empty(),"serif glyphs available");
    check(text.quads.size()<131072,"entry fits single GPU batch");
    for(const auto& q:text.quads) {
        check(q.x>=0&&q.x+q.w<640&&q.y>=0&&q.y+q.h<384,"entry fits original menu panel");
        check(q.w>0&&q.h>0,"glyph cells retain positive area");
    }
    std::printf("[pc-menu-test] %s: navigation and %zu text cells\n",failures?"FAILED":"PASS",text.quads.size());
    return failures?1:0;
}
#endif
