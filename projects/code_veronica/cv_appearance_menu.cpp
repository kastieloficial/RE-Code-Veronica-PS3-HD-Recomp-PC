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
#include "../../libs/input/pad_map.h"
#include "../../libs/input/pad_keyboard_filter.h"
#include "cv_appearance_menu_preview.h"
#include "cv_appearance_prepare.h"
#include "cv_appearance_runtime.h"
#include "cv_appearance_skins.h"
#include "cv_save_outfit.h"
#include "cv_port_modal.h"
#include "cv_options.h"
#include "cv_cheats.h"
#include "cv_free_camera.h"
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
extern "C" int cv_pc_settings_gamma_read(void);
extern "C" int cv_pc_settings_effects_read(void);
extern "C" void cv_pc_settings_change(int which, int value);
extern "C" uint32_t cellGcm_flip_submit_count(void);
extern "C" void* rsx_d3d12_window(void);
extern "C" int g_pad_block;
extern "C" void pad_mouse_pulse(uint16_t buttons, uint32_t duration_ms);
extern "C" void pad_mouse_hold(uint16_t buttons);
extern "C" volatile unsigned char* ps3_patch_flag(const char* name);
extern "C" int cv_get_fps_cap_hz(void);
extern "C" int cv_freeze_on(void);
extern "C" int cv_freeze_armed_get(void);
extern "C" int cv_launcher_language(void);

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
bool pc_selected=false, pc_open=false, drawing_main=false, option_session_active=false;
int pc_row=0;

// Mouse coordinate helper: maps Win32 cursor to 4:3-centred 640x480 virtual coordinates.
bool mouse_virtual(float& vx, float& vy, bool& front_out) {
    const HWND gw = static_cast<HWND>(rsx_d3d12_window());
    front_out = (!gw || GetForegroundWindow() == gw);
    if (!front_out || !gw || !IsWindow(gw)) return false;
    RECT cr{};
    if (!GetClientRect(gw, &cr) || cr.right <= 0 || cr.bottom <= 0) return false;
    POINT pt{};
    if (!GetCursorPos(&pt) || !ScreenToClient(gw, &pt)) return false;
    if (pt.x < 0 || pt.y < 0 || pt.x >= cr.right || pt.y >= cr.bottom) return false;
    vx = 320.f + (float(pt.x) - float(cr.right) * 0.5f) * 480.f / float(cr.bottom);
    vy = float(pt.y) * 480.f / float(cr.bottom);
    return true;
}

// Shared mouse state for RECOMP SETTINGS and Title Skins panel.
struct RecompMouseState {
    bool prev_l = false, prev_r = false;
    float prev_dx = -9999.f, prev_dy = -9999.f;
    int drag_row = -1;
    int hold_row = -1, hold_part = 0;
    ULONGLONG hold_since = 0, hold_last = 0;
    void reset() {
        prev_l = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        prev_r = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        prev_dx = prev_dy = -9999.f;
        drag_row = -1; hold_row = -1; hold_part = 0; hold_since = hold_last = 0;
    }
} pc_mouse, title_skins_mouse;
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
constexpr int kSettingCount=10, kResetColorsRow=kSettingCount;
constexpr int kBackRow=kResetColorsRow+1, kPcRowCount=kBackRow+1;
std::array<int,kSettingCount> values={1,0,0,80,50,50,100,0,1,1}; // neutral brightness, contrast, gamma (1.00) and saturation
int pc_adjust_direction=0;
ULONGLONG pc_adjust_started=0, pc_adjust_last=0;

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
    values={ (packed>>4)&7, (packed>>8)&3, packed&3, (packed>>10)&255, (packed>>18)&255, cv_pc_settings_gamma_read()-50, cv_pc_settings_saturation_read(), effects&127,cv_enhanced_get(11),cv_enhanced_get(12) };
    values[0]=std::clamp(values[0],0,4); values[1]=std::clamp(values[1],0,2); values[2]=std::clamp(values[2],0,2);
    values[3]=std::clamp(values[3],0,160); values[4]=std::clamp(values[4],0,130); values[5]=std::clamp(values[5],0,200);
    values[6]=std::clamp(values[6],0,200); values[7]=std::clamp(values[7],0,100)/10*10;
}

// Values use the same offsets as read_settings and the existing settings bridge.
// Only color rows are written: display settings keep their current values.
void reset_colors() {
    values[3]=80; values[4]=50; values[5]=50; values[6]=100;
    cv_pc_settings_change(3,values[3]);
    cv_pc_settings_change(4,values[4]);
    cv_pc_settings_change(16,values[5]);
    cv_pc_settings_change(5,values[6]);
    pc_adjust_direction=0;pc_adjust_started=0;
}

}
#include "cv_menu_text.h"
#include "cv_skin_names.h"
#include "cv_menu_chrome.h"
#include "cv_recomp_screen.h"
namespace {
using TextBatch=cv_menu_text::TextBatch;
uint32_t selected_color(bool selected) {
    if(!selected)return 0x7FAFAFAF;
    const uint32_t pulse=vm_read32(CV_MENU_PULSE)&255;
    return ((pulse?pulse:255)<<24)|0xFFFFFF;
}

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
// ---- The gold menu: what each page says. cv_recomp_screen paints it on its own thread and only when something changes.
using cv_port_ui::Glyph;using cv_port_ui::GlyphKind;
#ifdef CV_REGION_JP
constexpr int kConfirmActions[]={PA_CIRCLE,PA_SQUARE},kBackAction=PA_CROSS;
#else
constexpr int kConfirmActions[]={PA_CROSS,PA_SQUARE},kBackAction=PA_CIRCLE;
#endif
bool key_down(int key){return key>0&&(GetAsyncKeyState(key)&0x8000)!=0;}
// Whether the player gave this key to something the menus read (it then does that, not its fixed job).
bool menu_key(int key){
 for(int slot=0;slot<PAD_KEY_SLOTS;slot++)for(int a:{int(PA_CROSS),int(PA_CIRCLE),int(PA_SQUARE),int(PA_UP),int(PA_DOWN),int(PA_LEFT),int(PA_RIGHT)})if(pad_map_key(a,slot)==key)return true;
 return false;
}
// The hints turn to the keyboard with any key the menus read, mapped or not.
void note_keyboard(){
 for(int key:{VK_RETURN,VK_ESCAPE,VK_SPACE,VK_BACK,VK_TAB,VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,int('W'),int('A'),int('S'),int('D'),int('Q'),int('E')})if(key_down(key)){pad_used_keyboard();return;}
}
// Enter confirms and Esc goes back in RECOMP SETTINGS, beside the player's keys. false: only take note of what is held.
uint32_t fixed_keys(bool interactive){
 static bool enter=false,escape=false;
 const bool front=GetForegroundWindow()==static_cast<HWND>(rsx_d3d12_window());
 if(front)note_keyboard();
 const bool e=front&&key_down(VK_RETURN)&&!menu_key(VK_RETURN),x=front&&key_down(VK_ESCAPE)&&!menu_key(VK_ESCAPE);
 const uint32_t out=interactive?((e&&!enter)?0x8000u:0u)|((x&&!escape)?0x0001u:0u):0u;
 enter=e;escape=x;return out;
}
std::wstring wide(const std::string& s){
 if(s.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);std::wstring w(size_t(n),0);MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),n);return w;
}
std::wstring words(cv_enhanced_text::Id id){return cv_enhanced_text::get(cv_enhanced_language(),id);}
// The language whose font has the letters of a name (a player's skin may be called anything).
int script_of(const std::wstring& s,int lang){
 for(wchar_t c:s){
  if(c>=0x0400&&c<0x0530)return 12;
  if(c>=0x0600&&c<0x0700)return 9;
  if(c>=0x3040&&c<0x3100)return 3;
  if(c>=0xAC00&&c<0xD7A4)return 11;
 }
 for(wchar_t c:s)if(c>=0x4E00&&c<0xA000)return lang==3||lang==10?lang:10;
 return lang;
}
// The hints under the menu: the player's own keys and buttons, plus Enter and Esc, which always work.
std::vector<cv_port_ui::FooterGroup> footer(bool title){
 const bool pt=cv_enhanced_language()==0;
 auto usable=[&](int key){return key>0&&(title||(key!='Q'&&key!='E'));};   // Q and E change the tab
 auto pad=[](int action,int fallback){for(int k=0;k<PAD_BTN_SLOTS;k++){const int b=pad_map_button(action,k);if(b>=0&&b<PB_COUNT)return Glyph{GlyphKind::PAD,b,L""};}return Glyph{GlyphKind::PAD,fallback,L""};};
 auto directions=[&](int a,int b,int key_a,int key_b,int mask){
  const int x=pad_map_key(a,0),y=pad_map_key(b,0);
  if((x==key_a&&y==key_b)||!usable(x)||!usable(y))return std::vector<Glyph>{{GlyphKind::ARROWS,mask,L""}};
  return std::vector<Glyph>{{GlyphKind::KEY,x,L""},{GlyphKind::KEY,y,L""}};
 };
 auto action=[&](int fixed,int own){
  std::vector<Glyph> g;const int key=pad_map_key(own,0);
  if(!menu_key(fixed))g.push_back({GlyphKind::KEY,fixed,L""});
  if(usable(key)){if(!g.empty())g.push_back({GlyphKind::SLASH,0,L""});g.push_back({GlyphKind::KEY,key,L""});}
  return g;
 };
 return {
  {directions(PA_UP,PA_DOWN,VK_UP,VK_DOWN,3),{pad(PA_UP,PB_UP),pad(PA_DOWN,PB_DOWN)},words(cv_enhanced_text::Navigate)},
  {directions(PA_LEFT,PA_RIGHT,VK_LEFT,VK_RIGHT,12),{pad(PA_LEFT,PB_LEFT),pad(PA_RIGHT,PB_RIGHT)},pt?L"Mudar":L"Change"},
  {action(VK_RETURN,kConfirmActions[0]),{pad(kConfirmActions[0],k_pad_default_btn[kConfirmActions[0]])},words(cv_enhanced_text::ConfirmHint)},
  {action(VK_ESCAPE,kBackAction),{pad(kBackAction,k_pad_default_btn[kBackAction])},title?(pt?L"Voltar \u00e0 tela de t\u00edtulo":L"Back to the title screen"):words(cv_enhanced_text::Back)}};
}
cv_recomp_ui::View page(bool title){
 using namespace cv_enhanced_text;
 cv_recomp_ui::View v;const bool pt=cv_enhanced_language()==0;
 v.lang=pt?0:1;v.kind=tab_hint_kind();v.row=pc_row;v.footer=footer(title);
 if(title)v.title=pt?L"APAR\u00caNCIA / SKINS":L"APPEARANCE / SKINS";
 else{v.title=pt?L"CONFIGURA\u00c7\u00d5ES DO RECOMP":L"RECOMP SETTINGS";v.tabs={words(Graphics),words(Audio),words(Gameplay),words(Appearance)};v.tab=pc_tab;}
 return v;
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
// The Appearance page: one card per playable character; the picture follows the selected one. `over` receives what is
// drawn over the menu's picture: the model, for an appearance that brings no photo.
void appearance_page(cv_recomp_ui::View& v,std::vector<rsx_ui_quad>& over){
    using namespace cv_enhanced_text;
    static const char* const names[3]={"Claire","Chris","Steve"};
    open_preview_assets();
    if(!draft.active)sync_appearance_draft();
    const unsigned playing=cv_appearance::playing_character();
    for(int row=0;row<3;row++){
        const std::string own=
            (row==0&&draft.skin_pick>=0)?cv_appearance::skins::name(unsigned(draft.skin_pick)):
            (row==0&&draft.claire_chris_pick>=0)?cv_appearance::skins::name(unsigned(draft.claire_chris_pick),1):
            (row==2&&draft.steve_chris_pick>=0)?cv_appearance::skins::name(unsigned(draft.steve_chris_pick),1):
            (row==1&&draft.chris_claire_pick>=0)?cv_appearance::skins::name(unsigned(draft.chris_claire_pick)):
            (row==2&&draft.steve_claire_pick>=0)?cv_appearance::skins::name(unsigned(draft.steve_claire_pick)):
            (row==1&&draft.chris_skin_pick>=0)?cv_appearance::skins::name(unsigned(draft.chris_skin_pick),1):
            "";
        const std::string label=own.empty()?std::string(cv_appearance::catalog[draft.choice[row]].name):cv_skin_names::shown(own);
        cv_recomp_ui::Card card;card.name=wide(names[row]);card.skin=wide(label);
        card.lang=script_of(card.skin,label!=own&&!own.empty()?cv_skin_names::language():v.lang);
        if(playing==unsigned(row))card.badge=words(PlayingNow);
        v.cards.push_back(std::move(card));
    }
    v.rows={{words(RestoreAll)},{words(Back)}};v.help_lines=2;
    const unsigned who=pc_row<3?unsigned(pc_row):(playing<3?playing:0u),shown=draft.choice[who];
    appearance_preview.set_skin(shown==0?(who==0?draft.skin_pick:who==1?draft.chris_claire_pick:draft.steve_claire_pick):-1);
    appearance_preview.set_chris_skin(shown==2?(who==0?draft.claire_chris_pick:who==1?draft.chris_skin_pick:draft.steve_chris_pick):-1);
    appearance_preview.select(shown);
    v.photo=appearance_preview.photo().wstring();
    if(v.photo.empty()&&!appearance_preview.error().empty())v.photo_note=words(NoPreview);
    const std::string help=pc_row<3?(playing<4&&unsigned(pc_row)!=playing?tr(AppliesLater):status_text(cv_appearance::status())):pc_row==3?tr(AppearanceHelp):std::string();
    if(pc_row<3){
        // First line: what this row is for (each character keeps its own choice); second: the row's state.
        std::string row_help=tr(AppearanceRow);const size_t at=row_help.find("%s");
        if(at!=std::string::npos)row_help.replace(at,2,names[pc_row]);
        v.help[0]=wide(row_help);v.help[1]=wide(help);
    }else v.help[0]=wide(help);
    // The model only once the picture on screen has its frame empty: never over another skin's photo.
    const auto on_screen=cv_recomp_screen::photo();
    if(on_screen==cv_recomp_screen::Photo::NONE){
        const HWND game=static_cast<HWND>(rsx_d3d12_window());const auto at=cv_recomp_screen::menu_quad(game,1);const auto box=cv_recomp_ui::photo_rect(v);
        const float sx=at.w/cv_recomp_ui::W,sy=at.h/cv_recomp_ui::H,h=box.Height*sy,w=h*230.f/225.f;
        appearance_preview.append(over,at.x+(box.X+box.Width*.5f)*sx-w*.5f,at.y+box.Y*sy,w,h);
    }
}
void settings_page(cv_recomp_ui::View& v){
    using namespace cv_enhanced_text;
    const std::wstring on=words(On),off=words(Off);
    auto percent=[](int n){return std::to_wstring(n)+L"%";};
    if(pc_tab==1){
        for(int row=0;row<3;row++){const int n=cv_enhanced_get(audio_setting(row));v.rows.push_back({words(row==0?Music:row==1?Voices:Effects),percent(n),true,n});}
        v.rows.push_back({words(Restore)});v.rows.push_back({words(Back)});
        if(pc_row<3)v.help[0]=words(pc_row==0?MusicHelp:pc_row==1?VoicesHelp:EffectsHelp);
        return;
    }
    if(pc_tab==2){
        v.help_lines=2;
        v.rows={{wide(modern_text(0)),wide(modern_text(cv_modern_get()?2:1)),true},{words(CombatHUD),cv_enhanced_get(13)?on:off,true},
                {words(ManualReload),cv_enhanced_get(14)?on:off,true},{words(Battle),cv_enhanced_get(10)?on:off,true},{words(Back)}};
        if(pc_row==0){v.help[0]=wide(modern_text(3));v.help[1]=wide(modern_text(4));}
        else if(pc_row<4)v.help[0]=words(pc_row==1?HUDHelp:pc_row==2?ReloadHelp:BattleHelp);
        return;
    }
    const wchar_t* const resolution[]={L"480P",v.lang==0?L"720P (NATIVA)":L"720P (NATIVE)",L"1080P",L"1440P",L"4K"};
    const std::wstring aa[]={off,L"FXAA",L"SMAA"},mode[]={words(Window),words(Borderless),words(Fullscreen)};
    wchar_t gamma_text[16];std::swprintf(gamma_text,16,L"%.2f",(50+values[5])/100.0);
    v.rows={{words(Resolution),resolution[values[0]],true},{words(AA),aa[values[1]],true},{words(Mode),mode[values[2]],true},
            {words(Brightness),(values[3]>=80?L"+":L"")+percent(values[3]-80),true,values[3]*100/160},{words(Contrast),percent(50+values[4]),true,values[4]*100/130},
            {words(Gamma),gamma_text,true,values[5]/2},
            {words(Saturation),percent(values[6]),true,values[6]/2},{words(Sharpness),values[7]?percent(values[7]):off,true,values[7]},
            {words(FilmFilter),values[8]?on:off,true},{words(DynamicShadows),values[9]?on:off,true},{words(Reset)},{words(Back)}};
    if(pc_row==8||pc_row==9)v.help[0]=words(pc_row==8?RestartApply:ShadowHelp);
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
    rsx_d3d12_set_ui_retained(1);
    cv_appearance::frame(const_cast<ppu_context*>(caller),true);
    const HWND game=static_cast<HWND>(rsx_d3d12_window());
    TextBatch batch;batch.quads.push_back({});
    auto v=page(false);
    if(pc_tab==3)appearance_page(v,batch.quads);else settings_page(v);
    cv_recomp_screen::menu(v,game);
    batch.quads[0]=cv_recomp_screen::menu_quad(game,1);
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
    if(pc_open)cv_recomp_screen::close();
    pc_selected=pc_open=drawing_main=option_session_active=false; pc_row=0;pc_tab=0;tab_q=tab_e=pc_keyboard_tabs=false;tab_pad.fill(0);
    pad_mouse_hold(0);
    rsx_d3d12_set_ui_quads(nullptr,0);
    CV_OG_MENU_RESET(ctx);
}
void CV_FN_MENU_COLOR(ppu_context* ctx) {
    if(drawing_main && pc_selected && uint32_t(ctx->gpr[5])==CV_MENU_ROW_TEXT)ctx->gpr[4]=0x7FAFAFAF;
    CV_OG_MENU_COLOR(ctx);
}
static std::atomic<ULONGLONG> g_option_active_until{0};
static uint32_t g_opt_state_base = 0;
// Apply mouse interaction to RECOMP SETTINGS (title_mode=false) or Title Skins panel (title_mode=true).
// Feeds clicks/drags cleanly into tab_change, input, repeat, or direct slider value updates.
void recomp_panel_mouse(ppu_context* ctx, bool title_mode, RecompMouseState& ms, int& tab_change, uint32_t& input, uint32_t& repeat) {
    const HWND gw = static_cast<HWND>(rsx_d3d12_window());
    float vx = 0.f, vy = 0.f; bool front = false;
    const bool in_win = mouse_virtual(vx, vy, front);
    const bool l_down = front && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool r_down = front && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const bool l_edge = l_down && !ms.prev_l;
    const bool r_edge = r_down && !ms.prev_r;
    ms.prev_l = l_down; ms.prev_r = r_down;
    if (!l_down) { ms.drag_row = -1; ms.hold_row = -1; ms.hold_part = 0; }
    if (!front) return;
    if (r_edge) { input |= kCancel; return; }
    if (!in_win) return;

    const auto q = cv_recomp_screen::menu_quad(gw, title_mode ? 2u : 1u);
    if (q.w <= 1.f || q.h <= 1.f) return;
    const float dx = (vx - q.x) * (cv_recomp_ui::W / q.w);
    const float dy = (vy - q.y) * (cv_recomp_ui::H / q.h);
    const bool moved = (std::fabs(dx - ms.prev_dx) > 1.5f || std::fabs(dy - ms.prev_dy) > 1.5f);
    ms.prev_dx = dx; ms.prev_dy = dy;

    // Active slider drag (continues smoothly even if cursor leaves the narrow rail vertically)
    if (!title_mode && l_down && ms.drag_row >= 0) {
        const float t = std::clamp((dx - 554.f) / 300.f, 0.f, 1.f);
        if (pc_tab == 0 && ms.drag_row >= 3 && ms.drag_row <= 7) {
            const int s = ms.drag_row;
            int nv = 0;
            if (s == 3) nv = int(std::lround(t * 160.f));
            else if (s == 4) nv = int(std::lround(t * 130.f));
            else if (s == 5 || s == 6) nv = int(std::lround(t * 200.f));
            else nv = int(std::lround(t * 10.f)) * 10;
            if (nv != values[s]) {
                values[s] = nv;
                static constexpr int bridge_id[kSettingCount] = {0,1,2,3,4,16,5,6,11,12};
                cv_pc_settings_change(bridge_id[s], nv);
                sound(ctx, 2);
            }
        } else if (pc_tab == 1 && ms.drag_row >= 0 && ms.drag_row < 3) {
            const int which = audio_setting(ms.drag_row);
            const int nv = int(std::lround(t * 20.f)) * 5;
            if (nv != cv_enhanced_get(which)) {
                cv_pc_settings_change(which, nv);
                sound(ctx, 2);
            }
        }
        return;
    }

    // Build lightweight View (same layout as painted) for exact hit-testing
    auto v = page(title_mode);
    if (title_mode || pc_tab == 3) {
        v.cards.resize(3);
        v.rows.resize(2);
        v.help_lines = 2;
    } else {
        settings_page(v);
    }
    const auto hit = cv_recomp_ui::hit_test(v, dx, dy);

    // Hold-to-repeat on < / > stepper arrows
    if (l_down && ms.hold_row >= 0 && ms.hold_part != 0) {
        const ULONGLONG now = GetTickCount64();
        if (now - ms.hold_since >= 300 && now - ms.hold_last >= 95) {
            ms.hold_last = now;
            pc_row = ms.hold_row;
            repeat |= (ms.hold_part < 0) ? kLeft : kRight;
        }
        return;
    }

    if (hit.kind == cv_recomp_ui::Hit::TAB && !title_mode) {
        if (l_edge && hit.index >= 0 && hit.index < kTabCount && hit.index != pc_tab) {
            tab_change = hit.index - pc_tab;
        }
        return;
    }

    if (hit.kind == cv_recomp_ui::Hit::ROW || hit.kind == cv_recomp_ui::Hit::CARD || hit.kind == cv_recomp_ui::Hit::BUTTON) {
        const int target_row = hit.index;
        if (target_row >= 0 && target_row < menu_rows()) {
            if (moved && pc_row != target_row) {
                pc_row = target_row;
                pc_adjust_direction = 0;
                sound(ctx, 2);
            }
            if (l_edge) {
                pc_row = target_row;
                if (hit.part == cv_recomp_ui::Hit::LEFT) {
                    input |= kLeft; repeat |= kLeft;
                    ms.hold_row = target_row; ms.hold_part = -1;
                    ms.hold_since = ms.hold_last = GetTickCount64();
                } else if (hit.part == cv_recomp_ui::Hit::RIGHT) {
                    input |= kRight; repeat |= kRight;
                    ms.hold_row = target_row; ms.hold_part = 1;
                    ms.hold_since = ms.hold_last = GetTickCount64();
                } else if (hit.part == cv_recomp_ui::Hit::SLIDER && !title_mode) {
                    ms.drag_row = target_row;
                    const float t = hit.slider_t;
                    if (pc_tab == 0 && target_row >= 3 && target_row <= 7) {
                        const int s = target_row;
                        int nv = (s == 3) ? int(std::lround(t * 160.f))
                               : (s == 4) ? int(std::lround(t * 130.f))
                               : (s == 5 || s == 6) ? int(std::lround(t * 200.f))
                               : int(std::lround(t * 10.f)) * 10;
                        values[s] = nv;
                        static constexpr int bridge_id[kSettingCount] = {0,1,2,3,4,16,5,6,11,12};
                        cv_pc_settings_change(bridge_id[s], nv);
                        sound(ctx, 2);
                    } else if (pc_tab == 1 && target_row >= 0 && target_row < 3) {
                        const int which = audio_setting(target_row);
                        const int nv = int(std::lround(t * 20.f)) * 5;
                        cv_pc_settings_change(which, nv);
                        sound(ctx, 2);
                    }
                } else {
                    input |= kConfirm;
                }
            }
        }
    }
}

void CV_FN_MENU_INPUT(ppu_context* ctx) {
    option_session_active = true;
    g_option_active_until.store(GetTickCount64() + 140, std::memory_order_relaxed);
    if (g_opt_state_base >= 0x00100000u && g_opt_state_base < 0x60000000u) {
        const uint32_t tasks = vm_read32(g_opt_state_base + 0x64u);
        if ((tasks & 0x80u) != 0 && (tasks & 0xCu) == 0 && vm_read8(kCursor + 0x7Du) == 0) {
            vm_write8(kCursor + 0x7Du, 1);
        }
    }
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
        input|=fixed_keys(interactive);
        if(interactive) recomp_panel_mouse(ctx, false, pc_mouse, tab_change, input, repeat);
        if(input&kCancel || ((input&kConfirm)&&menu_back())) {
            if(pc_tab==3&&!cv_appearance::busy())commit_appearance_draft(ctx);
            draft.active=false;
            rsx_d3d12_set_ui_retained(0);
            rsx_d3d12_set_ui_quads(nullptr,0);
            pad_keyboard_reserve(0,0);
            cv_recomp_screen::close();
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
                if(setting<3||setting>=7) {
                    const int limit=setting==0?5:setting==7?11:setting>=8?2:3;
                    const int step=(repeat&kLeft)?-1:1,unit=setting==7?10:1;
                    values[setting]=((values[setting]/unit+step+limit)%limit)*unit;
                    pc_adjust_direction=0;pc_adjust_started=0;
                } else {
                    const int direction=(repeat&kLeft)?-1:1;
                    const ULONGLONG now=GetTickCount64();
                    const bool fresh_tap=(input&(kLeft|kRight))!=0;
                    if(fresh_tap || pc_adjust_direction!=direction || now-pc_adjust_last>500) {
                        pc_adjust_direction=direction;pc_adjust_started=now;
                    }
                    pc_adjust_last=now;
                    const ULONGLONG held=now-pc_adjust_started;
                    const int step=held>=3000?10:held>=2000?5:1;
                    const int maximum=setting==3?160:setting==4?130:200;
                    values[setting]=std::clamp(values[setting]+direction*step,0,maximum);
                }
                static constexpr int bridge_id[kSettingCount]={0,1,2,3,4,16,5,6,11,12};
                cv_pc_settings_change(bridge_id[setting],values[setting]);sound(ctx,2);
            } else if(pc_adjust_direction && GetTickCount64()-pc_adjust_last>450) pc_adjust_direction=0;
            consume(input_address,repeat_address);draw_settings(ctx);ctx->gpr[3]=0;return;
        }
    }
    // Mouse support for the native OPTION menu (kScreen == 0)
    if(!pc_open && interactive && vm_read32(kScreen)==0) {
        static bool opt_prev_l=false, opt_prev_r=false;
        static float opt_prev_vx=-9999.f, opt_prev_vy=-9999.f;
        float vx=0.f, vy=0.f; bool front=false;
        const bool in_win=mouse_virtual(vx,vy,front);
        const bool l_down=front && (GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
        const bool r_down=front && (GetAsyncKeyState(VK_RBUTTON)&0x8000)!=0;
        const bool l_edge=l_down && !opt_prev_l;
        const bool r_edge=r_down && !opt_prev_r;
        opt_prev_l=l_down; opt_prev_r=r_down;
        if(r_edge) {
            vm_write32(input_address, vm_read32(input_address) | kCancel);
            input |= kCancel;
        } else if(in_win && vx>=20.f && vx<=610.f && vy>=155.f && vy<155.f+7.f*31.f) {
            const int row=int((vy-155.f)/31.f);
            const bool reset_enabled = (vm_read8(kCursor + 0x7Du) != 0);
            const bool moved=(std::fabs(vx-opt_prev_vx)>1.5f || std::fabs(vy-opt_prev_vy)>1.5f);
            opt_prev_vx=vx; opt_prev_vy=vy;
            if(row==0 && !reset_enabled) {
                // GAME RESET is natively disabled when OPTION is opened from the Title Screen
            } else {
            auto select_opt_row=[&](int r, bool play_sfx){
                if(r==5) {
                    if(!pc_selected || cursor!=5) { pc_selected=true; cursor=5; vm_write32(kCursor,5); if(play_sfx)sound(ctx,2); }
                } else {
                    const uint32_t target=(r==6)?5u:uint32_t(r);
                    if(pc_selected || cursor!=target) { pc_selected=false; cursor=target; vm_write32(kCursor,target); if(play_sfx)sound(ctx,2); }
                }
            };
            if(moved) select_opt_row(row, true);
            if(l_edge) {
                select_opt_row(row, false);
                if(row==3) {
                    // VIBRATION row: func_0002EF38 reads LEFT/RIGHT from input_address (CV_MENU_INPUT)
                    if(vx>=330.f && vx<475.f) {
                        vm_write32(input_address, vm_read32(input_address) | kLeft);
                        input |= kLeft;
                    } else if(vx>=475.f && vx<=620.f) {
                        vm_write32(input_address, vm_read32(input_address) | kRight);
                        input |= kRight;
                    }
                } else if(row==5) {
                    input |= kConfirm;
                } else {
                    vm_write32(input_address, vm_read32(input_address) | kConfirm);
                    input |= kConfirm;
                }
            }
            }
        }
    }
    if(!pc_open && interactive && !(input&(kCancel|kConfirm))) {
        if(move_extra_row(cursor,pc_selected,repeat)) {
            vm_write32(kCursor,cursor);consume(input_address,repeat_address);sound(ctx,2);
        }
    } else if(!pc_open && interactive && pc_selected && (input&kConfirm) && !(input&kCancel)) {
        pc_open=true;pc_selected=false;pc_row=0;pc_tab=0;
        pc_mouse.reset();
        cv_recomp_screen::open();fixed_keys(false);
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
ULONGLONG title_dir_since=0,title_dir_last=0,title_since=0;

void close_title_skins(ppu_context* ctx,bool commit,bool play_sfx){
 if(!title_skins_open)return;
 if(commit&&ctx&&!cv_appearance::busy())commit_appearance_draft(ctx);
 draft.active=false;
 title_skins_open=false;
 cv_recomp_screen::close();
 rsx_d3d12_set_ui_retained(0);
 rsx_d3d12_set_ui_quads(nullptr,0);
 if(cv_port_modal::mask()==0)g_pad_block=0;
 if(play_sfx&&ctx)sound(ctx,0);
}

struct StatusSeg { std::string text; uint32_t color; };

void append_title_status_footer(TextBatch& batch){
 constexpr uint32_t kGold  = 0xFFE8C86Eu;
 constexpr uint32_t kWhite = 0xFFE6E8ECu;
 constexpr uint32_t kRed   = 0xFFFF5A5Au;
 const bool pt=(cv_launcher_language()==0);

 // Compute real right edge in 4:3-centred virtual units so it sits cleanly
 // in the bottom-right corner on 16:9 / 21:9 / 4:3 without touching ©CAPCOM.
 float right_edge=630.f;
 const HWND gw=static_cast<HWND>(rsx_d3d12_window());
 if(gw&&IsWindow(gw)){
  RECT cr{};
  if(GetClientRect(gw,&cr)&&cr.right>0&&cr.bottom>0){
   right_edge=320.f+(float(cr.right)*0.5f)*480.f/float(cr.bottom)-10.f;
  }
 }

 std::vector<StatusSeg> lines;
 const int fps_hz=cv_get_fps_cap_hz();
 lines.push_back({fps_hz>=1000?(pt?"FPS: ILIMITADO":"FPS: UNLOCKED"):("FPS: "+std::to_string(fps_hz)),kGold});

 static volatile unsigned char *f_sup=nullptr,*f_fast=nullptr,*f_skip=nullptr;
 if(!f_sup)f_sup=ps3_patch_flag("cv_door_supreme");
 if(!f_fast)f_fast=ps3_patch_flag("cv_door_fast");
 if(!f_skip)f_skip=ps3_patch_flag("cv_door_skip");
 if(f_sup&&*f_sup)lines.push_back({pt?"PULAR PORTAS: SUPREMO":"DOOR SKIP: SUPREME",kWhite});
 else if(f_fast&&*f_fast)lines.push_back({pt?"PULAR PORTAS: R\xC3\x81PIDO":"DOOR SKIP: FAST",kWhite});
 else if(f_skip&&*f_skip)lines.push_back({pt?"PULAR PORTAS: CL\xC3\x81SSICO":"DOOR SKIP: CLASSIC",kWhite});

 if(cv_options::enabled("CV_SKIP_ALL_CUTSCENES"))lines.push_back({pt?"PULAR CUTSCENES: ON":"CUTSCENE SKIP: ON",kWhite});
 if(cv_options::enabled("CV_SKIP_EVENTS"))lines.push_back({pt?"PULAR ELEVADORES: ON":"ELEVATOR SKIP: ON",kWhite});
 if(cv_options::enabled("CV_HOLD_DOOR"))lines.push_back({pt?"SEGURAR PORTA: ON":"HOLD DOOR: ON",kWhite});
 if(cv_options::enabled("CV_FAST_INVENTORY"))lines.push_back({pt?"INVENT\xC3\x81RIO R\xC3\x81PIDO: ON":"FAST INVENTORY: ON",kWhite});
 if(cv_options::enabled("CV_INVENTORY_EDGES"))lines.push_back({pt?"TRAVAR BORDAS: ON":"EDGE LOCK: ON",kWhite});
 if(cv_options::enabled("CV_TERMINAL_KEYBOARD"))lines.push_back({pt?"SENHAS TECLADO: ON":"PC PASSWORDS: ON",kWhite});

 const unsigned cf=cv_cheats_flags.load(std::memory_order_relaxed);
 std::vector<std::string> cheats;
 if(cf&CV_CHEAT_HEALTH)cheats.push_back(pt?"VIDA INFINITA: ON":"INFINITE HEALTH: ON");
 if(cf&CV_CHEAT_AMMO)cheats.push_back(pt?"MUNI\xC3\x87\xC3\x83O INFINITA: ON":"INFINITE AMMO: ON");
 if(cf&CV_CHEAT_ONE_HIT)cheats.push_back(pt?"MATAR 1 GOLPE: ON":"ONE HIT KILL: ON");
 if(cv_freeze_on()||cv_freeze_armed_get())cheats.push_back(pt?"INIMIGOS PARADOS: ON":"FREEZE ENEMIES: ON");
 if(cv_free_camera::armed.load(std::memory_order_relaxed))cheats.push_back(pt?"C\xC3\x82MERA LIVRE: ON":"FREE CAMERA: ON");

 const size_t cheat_sep_idx=cheats.empty()?size_t(-1):lines.size();
 if(!cheats.empty()){
  lines.push_back({"CHEATS",0xFFFF3838u});
  for(const auto& c:cheats)lines.push_back({c,kRed});
 }

 // Stack upward from y = 438 so it always stays cleanly above the bottom-right
 // "Carregando shaders" toast (~y 446..472) and well below the top-right FPS overlay.
 const float scale=0.20f;
 const float step=6.8f;
 const float sep_gap=cheats.empty()?0.f:3.8f;
 const float max_w=175.f;
 const float pad_x=5.f, pad_y=3.f;
 float max_line_w=0.f;
 std::vector<float> line_s(lines.size(),scale), line_w(lines.size(),0.f);
 for(size_t i=0;i<lines.size();++i){
  const float rw=cv_menu_text::raster(lines[i].text,9).width;
  const float s=(rw*scale>max_w)?(max_w/rw):scale;
  line_s[i]=s;
  line_w[i]=rw*s;
  if(line_w[i]>max_line_w)max_line_w=line_w[i];
 }
 const float box_w=max_line_w+pad_x*2.f;
 const float box_h=float(lines.size())*step+sep_gap+pad_y*2.f;
 const float box_x=right_edge-box_w;
 const float box_y=438.f-box_h;
 const float bdr=0.9f;
 constexpr uint32_t kBg  = 0xCC0D0E12u; // matches Skins button dark translucent panel
 constexpr uint32_t kBdr = 0xCC9E8654u; // matches Skins button thin gold border
 batch.quads.push_back({box_x,box_y,box_w,box_h,kBg,0});
 batch.quads.push_back({box_x,box_y,box_w,bdr,kBdr,0});
 batch.quads.push_back({box_x,box_y+box_h-bdr,box_w,bdr,kBdr,0});
 batch.quads.push_back({box_x,box_y,bdr,box_h,kBdr,0});
 batch.quads.push_back({box_x+box_w-bdr,box_y,bdr,box_h,kBdr,0});

 const float text_right=box_x+box_w-pad_x;
 float y_cur=box_y+pad_y-1.f;
 for(size_t i=0;i<lines.size();++i){
  if(i==cheat_sep_idx){
   batch.quads.push_back({box_x+pad_x,y_cur+2.5f,box_w-pad_x*2.f,0.75f,0x88FF4A4Au,0});
   y_cur+=sep_gap;
  }
  const float x=text_right-line_w[i];
  batch.text(lines[i].text,x,y_cur,lines[i].color,line_s[i],false,max_w,9);
  y_cur+=step;
 }
}

void draw_title_skins_button(const ppu_context* caller,float bx,bool hovered,bool with_status){
 const bool pt=(cv_launcher_language()==0);
 cv_recomp_screen::button(pt?0:1,tab_hint_kind(),pt?L"APAR\u00caNCIA / SKINS":L"APPEARANCE / SKINS",hovered,static_cast<HWND>(rsx_d3d12_window()));
 TextBatch batch;
 batch.quads.push_back(cv_recomp_screen::button_quad(bx,446.f,148.f,148.f*cv_recomp_ui::BH/cv_recomp_ui::BW));
 if(with_status)append_title_status_footer(batch);
 batch.submit(caller);
}

void draw_title_status_only(const ppu_context* caller){
 TextBatch batch;
 append_title_status_footer(batch);
 batch.submit(caller);
}

void draw_title_skins_panel(const ppu_context* caller){
 rsx_d3d12_set_ui_retained(1);
 cv_appearance::frame(const_cast<ppu_context*>(caller),true);
 const HWND game=static_cast<HWND>(rsx_d3d12_window());
 TextBatch batch;
 batch.quads.push_back({});
 batch.quads.push_back({-960.f,0.f,2560.f,480.f,0x99080A10u,0});   // the title art darkens behind the menu, whatever the window's shape
 auto v=page(true);
 appearance_page(v,batch.quads);
 cv_recomp_screen::menu(v,game);
 batch.quads[0]=cv_recomp_screen::menu_quad(game,2);
 batch.submit(caller);
}
}

static bool blue_dialog_open();

extern "C" void cv_appearance_title_frame(ppu_context* ctx, bool title_ready){
 // The launcher in front does not close the skins: they stay as they are, without input, until the game is in front again.
 if(!enabled()||pc_open||(cv_port_modal::mask()&~unsigned(cv_port_modal::LAUNCHER))!=0){
  if(title_skins_open)close_title_skins(ctx,true,false);
  if(title_hint_drawn){cv_recomp_screen::close();rsx_d3d12_set_ui_quads(nullptr,0);title_hint_drawn=false;}
  return;
 }
 const uint32_t ts = title_ready ? vm_read32(CV_TITLE_STATE) : 0u;
 const bool list_open = title_ready && (ts == 0xFu);
 const bool status_screen = title_ready && (ts == 0xAu || ts == 0xFu || ts == 0x12u) && !blue_dialog_open();
 if(!list_open){
  if(title_skins_open)close_title_skins(ctx,true,false);
  title_tab_prev=title_mouse_prev=title_north_prev=false;title_since=0;
  if(status_screen){
   draw_title_status_only(ctx);
   title_hint_drawn=true;
  } else if(title_hint_drawn){
   cv_recomp_screen::close();rsx_d3d12_set_ui_quads(nullptr,0);title_hint_drawn=false;
  }
  return;
 }
 // The title is up for a moment before its opening fade: the button waits until it stays.
 if(!title_since)title_since=GetTickCount64();
 if(!title_skins_open&&GetTickCount64()-title_since<400){
  if(status_screen){draw_title_status_only(ctx);title_hint_drawn=true;}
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
 // Real left edge in 4:3-centred virtual units, so the button sits in the true bottom-left corner on 16:9/21:9/4:3
 float bx=10.f;
 bool hovered=false,clicked=false;
 const bool lbtn=front&&(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
 if(gw&&IsWindow(gw)){
  RECT cr{};
  if(GetClientRect(gw,&cr)&&cr.right>0&&cr.bottom>0){
   const float left_edge=320.f-(float(cr.right)*0.5f)*480.f/float(cr.bottom);
   bx=std::min(10.f,left_edge+10.f);
   POINT pt{};
   if(front&&GetCursorPos(&pt)&&ScreenToClient(gw,&pt)){
    const float vx=320.f+(float(pt.x)-float(cr.right)*0.5f)*480.f/float(cr.bottom);
    const float vy=float(pt.y)*480.f/float(cr.bottom);
    hovered=(vx>=bx&&vx<=bx+148.f&&vy>=446.f&&vy<=469.f);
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
 if(front&&(title_skins_open||tab_edge))note_keyboard();
 const bool north_down=front&&((pad_btns&(1u<<PB_NORTH))!=0);
 const bool north_edge=north_down&&!title_north_prev;
 title_north_prev=north_down;

 if(!title_skins_open){
  if(tab_edge||north_edge||clicked){
   title_skins_open=true;
   title_skins_mouse.reset();
   cv_recomp_screen::open();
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
  draw_title_skins_button(ctx,bx,hovered,status_screen);
  title_hint_drawn=true;
  return;
 }

 // Panel is open on the title screen: keep game pad blocked and handle navigation
 g_pad_block=1;
 uint32_t cur_dir=0,cur_btn=0;
 if(front){
  if((!menu_key(VK_UP)&&key_down(VK_UP))||(!menu_key('W')&&key_down('W'))||(pad_btns&(1u<<PB_UP)))cur_dir|=kUp;
  if((!menu_key(VK_DOWN)&&key_down(VK_DOWN))||(!menu_key('S')&&key_down('S'))||(pad_btns&(1u<<PB_DOWN)))cur_dir|=kDown;
  if((!menu_key(VK_LEFT)&&key_down(VK_LEFT))||(!menu_key('A')&&key_down('A'))||(pad_btns&(1u<<PB_LEFT)))cur_dir|=kLeft;
  if((!menu_key(VK_RIGHT)&&key_down(VK_RIGHT))||(!menu_key('D')&&key_down('D'))||(pad_btns&(1u<<PB_RIGHT)))cur_dir|=kRight;
  // The player's own keys and buttons first; the fixed ones (Enter, Space, Esc, Backspace, Tab) unless they were given to something else here.
  for(int slot=0;slot<PAD_KEY_SLOTS;slot++){
   for(int a:kConfirmActions)if(key_down(pad_map_key(a,slot)))cur_btn|=kConfirm;
   if(key_down(pad_map_key(kBackAction,slot)))cur_btn|=kCancel;
   if(key_down(pad_map_key(PA_UP,slot)))cur_dir|=kUp;
   if(key_down(pad_map_key(PA_DOWN,slot)))cur_dir|=kDown;
   if(key_down(pad_map_key(PA_LEFT,slot)))cur_dir|=kLeft;
   if(key_down(pad_map_key(PA_RIGHT,slot)))cur_dir|=kRight;
  }
  for(int key:{VK_RETURN,VK_SPACE})if(!menu_key(key)&&key_down(key))cur_btn|=kConfirm;
  for(int key:{VK_ESCAPE,VK_BACK})if(!menu_key(key)&&key_down(key))cur_btn|=kCancel;
  if(tab_edge&&!menu_key(VK_TAB))cur_btn|=kCancel;
  for(int slot=0;slot<PAD_BTN_SLOTS;slot++){
   auto held=[&](int action){const int b=pad_map_button(action,slot);return b>=0&&b<PB_COUNT&&(pad_btns&(1u<<b));};
   for(int a:kConfirmActions)if(held(a))cur_btn|=kConfirm;
   if(held(kBackAction))cur_btn|=kCancel;
  }
 }
 uint32_t input=(cur_btn&~title_prev_btn);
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
 {
  int dummy_tab=0;
  recomp_panel_mouse(ctx, true, title_skins_mouse, dummy_tab, input, repeat);
 }

 if((input&kCancel)||((input&kConfirm)&&pc_row==4)){
  close_title_skins(ctx,true,true);
  return;
 }
 appearance_input(ctx,input,repeat);
 draw_title_skins_panel(ctx);
}

extern "C" void cv_blue_dialog_mouse(int button_count, int cur_choice);
extern "C" void cv_notice_dialog_track(uint32_t unit, uint32_t pane, uint32_t settings, int button_count);
static std::atomic<ULONGLONG> g_blue_dialog_until{0};
static uint32_t g_notice_unit = 0, g_notice_pane = 0, g_notice_settings = 0;
static int g_notice_buttons = 0;

static bool blue_dialog_open() {
    if (GetTickCount64() < g_blue_dialog_until.load(std::memory_order_relaxed)) return true;
    if (g_notice_pane >= 0x00100000u && g_notice_pane < 0x60000000u &&
        g_notice_unit >= 0x00100000u && g_notice_unit < 0x60000000u) {
        if ((vm_read32(g_notice_pane + 0x34) & 4u) && vm_read32(g_notice_unit + 0x54) == 0) return true;
    }
    return false;
}

extern "C" void cv_notice_dialog_track(uint32_t unit, uint32_t pane, uint32_t settings, int button_count) {
    g_notice_unit = unit;
    g_notice_pane = pane;
    g_notice_settings = settings;
    g_notice_buttons = button_count;
}

extern "C" void cv_blue_dialog_mouse(int button_count, int cur_choice) {
    if (!enabled() || pc_open || title_skins_open || cv_port_modal::mask() != 0) return;
    const ULONGLONG now = GetTickCount64();
    g_blue_dialog_until.store(now + 120, std::memory_order_relaxed);

    static bool dlg_prev_l = false, dlg_prev_r = false;
    static float dlg_prev_vx = -9999.f, dlg_prev_vy = -9999.f;
    static ULONGLONG dlg_nav_ms = 0, dlg_last_call_ms = 0;
    static bool dlg_pending_confirm = false;
    static int dlg_pending_target = 0;
    static int dlg_want_row = -1;

    if (now - dlg_last_call_ms > 250) {
        // Fresh dialog opened: reset edge state so the click that opened it never fires into it
        dlg_prev_l = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        dlg_prev_r = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        dlg_pending_confirm = false;
        dlg_want_row = -1;
        dlg_nav_ms = now;
    }
    dlg_last_call_ms = now;

    float vx = 0.f, vy = 0.f; bool front = false;
    const bool in_win = mouse_virtual(vx, vy, front);
    const bool l_down = front && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool r_down = front && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const bool l_edge = l_down && !dlg_prev_l;
    const bool r_edge = r_down && !dlg_prev_r;
    dlg_prev_l = l_down; dlg_prev_r = r_down;

    constexpr uint16_t PAD_UP   = 0x0010u;
    constexpr uint16_t PAD_DOWN = 0x0040u;
#ifdef CV_REGION_JP
    constexpr uint16_t PAD_CONFIRM = 0x2000u;
    constexpr uint16_t PAD_CANCEL  = 0x4000u;
#else
    constexpr uint16_t PAD_CONFIRM = 0x4000u;
    constexpr uint16_t PAD_CANCEL  = 0x2000u;
#endif

    if (dlg_pending_confirm) {
        if (cur_choice == dlg_pending_target || now - dlg_nav_ms > 120) {
            dlg_pending_confirm = false;
            pad_mouse_pulse(PAD_CONFIRM, 55);
        }
        return;
    }

    if (!front || !in_win) return;
    const bool moved = (std::fabs(vx - dlg_prev_vx) > 1.0f || std::fabs(vy - dlg_prev_vy) > 1.0f);
    dlg_prev_vx = vx; dlg_prev_vy = vy;

    if (button_count == 1) {
        // Single-button OK dialog (e.g. Autosave notice: OK at vy ~ 347..363)
        if (l_edge && vx >= 150.f && vx <= 490.f && vy >= 325.f && vy <= 390.f) {
            pad_mouse_pulse(PAD_CONFIRM, 55);
        } else if (r_edge) {
            pad_mouse_pulse(PAD_CONFIRM, 55);
        }
        return;
    }

    if (button_count == 2) {
        // Two-button Yes/No dialog (aligned directly over NORMAL vy~322 and EASY vy~354; midpoint 338)
        if (r_edge) {
            pad_mouse_pulse(PAD_CANCEL, 55);
            return;
        }
        int hover_row = -1;
        if (vx >= 150.f && vx <= 490.f) {
            if (vy >= 292.f && vy < 328.f) hover_row = 0;
            else if (vy >= 328.f && vy <= 380.f) hover_row = 1;
        }
        if (moved) dlg_want_row = hover_row;
        if (dlg_want_row >= 0) {
            if (cur_choice == dlg_want_row) {
                dlg_want_row = -1;
            } else if (now - dlg_nav_ms > 110) {
                dlg_nav_ms = now;
                pad_mouse_pulse(dlg_want_row == 0 ? PAD_UP : PAD_DOWN, 55);
            }
        }
        if (hover_row >= 0 && l_edge) {
            dlg_want_row = -1;
            if (cur_choice == hover_row) {
                pad_mouse_pulse(PAD_CONFIRM, 55);
            } else {
                dlg_nav_ms = now;
                dlg_pending_confirm = true;
                dlg_pending_target = hover_row;
                pad_mouse_pulse(hover_row == 0 ? PAD_UP : PAD_DOWN, 50);
            }
        }
    }
}

// Mouse support for Title Screen (PRESS START, Main Menu, MODE SELECT), OPTION sub-screens
// (MONITOR TUNING and SCREEN SETTINGS), and Battle Game (PLAYER SELECT and VIEW SELECT).
// Runs once per frame from TEST_FRAME().
extern "C" void cv_menu_mouse_frame(ppu_context* ctx, bool title_ready, bool gameplay, uint32_t state_base) {
    g_opt_state_base = state_base;
    // Active Autosave / Save / Ending notice dialog (tracked from CV_SCENE_FN_NOTICE until confirmed or closed)
    if (g_notice_pane >= 0x00100000u && g_notice_pane < 0x60000000u &&
        g_notice_unit >= 0x00100000u && g_notice_unit < 0x60000000u) {
        const uint32_t ts = title_ready ? vm_read32(CV_TITLE_STATE) : 0u;
        const bool in_title_menus = (ts == 0xFu || ts == 0x12u);
        const uint32_t pf = vm_read32(g_notice_pane + 0x34);
        const uint32_t done = vm_read32(g_notice_unit + 0x54);
        if (!in_title_menus && (pf & 4u) && done == 0) {
            const int cur = (g_notice_buttons == 2 && g_notice_settings >= 0x00100000u && g_notice_settings < 0x60000000u)
                ? int(vm_read16(g_notice_settings + 0x14)) : 0;
            cv_blue_dialog_mouse(g_notice_buttons, cur);
            pad_mouse_hold(0);
            return;
        } else {
            g_notice_unit = g_notice_pane = g_notice_settings = 0;
            g_notice_buttons = 0;
        }
    }
    // Active Ending / Ranking / Reset blue dialog (CV_SCREEN_SETTINGS_PTR - 0xA0, verified JP/US/EU)
    {
        const uint32_t edlg = vm_read32(CV_SCREEN_SETTINGS_PTR - 0xA0u);
        if (edlg >= 0x00100000u && edlg < 0x60000000u) {
            const uint32_t epane = vm_read32(edlg + 0x40);
            const uint32_t est = vm_read32(edlg + 0x30);
            if (epane >= 0x00100000u && epane < 0x60000000u && est == 1) {
                const uint32_t ekind = vm_read32(edlg + 0x38); // 0 or 2 = Yes/No, 1 = OK
                const int ecur = int(vm_read32(edlg + 0x34));
                cv_blue_dialog_mouse(ekind == 1 ? 1 : 2, ecur);
                pad_mouse_hold(0);
                return;
            }
        }
    }
    const bool in_option_dialog = option_session_active && vm_read32(kDialog) != 0;
    if (!enabled() || (gameplay && !in_option_dialog) || pc_open || title_skins_open || cv_port_modal::mask() != 0 ||
        GetTickCount64() < g_blue_dialog_until.load(std::memory_order_relaxed)) {
        if (gameplay && !in_option_dialog) option_session_active = false;
        pad_mouse_hold(0);
        return;
    }

    static bool prev_l = false, prev_r = false;
    static float prev_vx = -9999.f, prev_vy = -9999.f;
    static bool screen_drag = false;
    static bool pending_screen_exit = false;
    static ULONGLONG last_nav_ms = 0;

    float vx = 0.f, vy = 0.f; bool front = false;
    const bool in_win = mouse_virtual(vx, vy, front);
    const bool l_down = front && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool r_down = front && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const bool l_edge = l_down && !prev_l;
    const bool r_edge = r_down && !prev_r;
    prev_l = l_down; prev_r = r_down;
    if (!l_down) screen_drag = false;

    const bool moved = in_win && (std::fabs(vx - prev_vx) > 1.5f || std::fabs(vy - prev_vy) > 1.5f);
    if (in_win) { prev_vx = vx; prev_vy = vy; }

    constexpr uint16_t PAD_SELECT = 0x0001u;
    constexpr uint16_t PAD_START  = 0x0008u;
    constexpr uint16_t PAD_UP     = 0x0010u;
    constexpr uint16_t PAD_RIGHT  = 0x0020u;
    constexpr uint16_t PAD_DOWN   = 0x0040u;
    constexpr uint16_t PAD_LEFT   = 0x0080u;
#ifdef CV_REGION_JP
    constexpr uint16_t PAD_CONFIRM = 0x2000u; /* Circle */
    constexpr uint16_t PAD_CANCEL  = 0x4000u; /* Cross */
#else
    constexpr uint16_t PAD_CONFIRM = 0x4000u; /* Cross */
    constexpr uint16_t PAD_CANCEL  = 0x2000u; /* Circle */
#endif

    // 1. OPTION sub-screens: GAME RESET dialog (kDialog != 0), MONITOR TUNING (kScreen == 3), SCREEN SETTINGS (kScreen == 2)
    static int gr_hover_row = -1;
    static ULONGLONG gr_nav_ms = 0;
    static bool gr_pending_confirm = false;
    if (!option_session_active || vm_read32(kDialog) == 0) {
        gr_hover_row = -1;
        gr_pending_confirm = false;
    }
    if (option_session_active) {
        const uint32_t scr = vm_read32(kScreen);
        if (scr == 0xFFFFFFFFu) {
            option_session_active = false;
            pending_screen_exit = false;
            screen_drag = false;
            pad_mouse_hold(0);
        } else if (vm_read32(kDialog) != 0) {
            // GAME RESET blue Yes/No confirmation box: UP/DOWN never wrap (starts on row 1 = No)
            const ULONGLONG now = GetTickCount64();
            pad_mouse_hold(0);
            if (gr_pending_confirm) {
                if (now - gr_nav_ms > 90) {
                    gr_pending_confirm = false;
                    pad_mouse_pulse(PAD_CONFIRM, 55);
                }
                return;
            }
            if (!front || !in_win) return;
            int hover_row = -1;
            if (vx >= 150.f && vx <= 490.f) {
                if (vy >= 292.f && vy < 328.f) hover_row = 0;
                else if (vy >= 328.f && vy <= 380.f) hover_row = 1;
            }
            if (moved && hover_row >= 0 && hover_row != gr_hover_row && now - gr_nav_ms > 80) {
                gr_hover_row = hover_row;
                gr_nav_ms = now;
                pad_mouse_pulse(hover_row == 0 ? PAD_UP : PAD_DOWN, 50);
            }
            if (r_edge) {
                pad_mouse_pulse(PAD_CANCEL, 55);
            } else if (l_edge && hover_row >= 0) {
                if (hover_row != gr_hover_row) {
                    gr_hover_row = hover_row;
                    gr_nav_ms = now;
                    gr_pending_confirm = true;
                    pad_mouse_pulse(hover_row == 0 ? PAD_UP : PAD_DOWN, 50);
                } else {
                    pad_mouse_pulse(PAD_CONFIRM, 55);
                }
            }
            return;
        } else if (scr == 3) {
            // MONITOR TUNING: any mouse click exits cleanly
            pad_mouse_hold(0);
            if (front && (l_edge || r_edge)) {
                pad_mouse_pulse(PAD_CONFIRM | PAD_CANCEL, 50);
            }
            return;
        } else if (scr == 2) {
            // SCREEN SETTINGS: drag the - ... + horizontal gauge, hover/click EXIT, right-click back
            const uint32_t unit = vm_read32(CV_SCREEN_SETTINGS_PTR);
            if (unit >= 0x00100000u && unit < 0x60000000u) {
                const uint8_t focus = vm_read8(unit + 0x50); // 0 = gauge, 1 = EXIT
                const uint32_t val = vm_read32(unit + 0x34); // 0 .. 20
                const ULONGLONG now = GetTickCount64();

                if (pending_screen_exit) {
                    if (focus == 1) {
                        pending_screen_exit = false;
                        pad_mouse_pulse(PAD_CONFIRM, 55);
                    } else if (now - last_nav_ms > 90) {
                        last_nav_ms = now;
                        pad_mouse_pulse(PAD_DOWN, 45);
                    }
                    pad_mouse_hold(0);
                    return;
                }

                if (front && r_edge) {
                    pad_mouse_hold(0);
                    pad_mouse_pulse(PAD_CANCEL, 55);
                    return;
                }

                const bool on_bar = in_win && vx >= 135.f && vx <= 505.f && vy >= 165.f && vy <= 222.f;
                const bool on_exit = in_win && vx >= 250.f && vx <= 390.f && vy >= 372.f && vy <= 422.f;

                if (l_edge && on_bar) screen_drag = true;

                if (screen_drag && l_down && in_win) {
                    const float t = std::clamp((vx - 159.f) / (481.f - 159.f), 0.f, 1.f);
                    // 0 = + (full screen, right), 20 = - (smallest, left)
                    const uint32_t target = uint32_t(std::clamp(int(std::lround((1.f - t) * 20.f)), 0, 20));
                    if (focus != 0 && now - last_nav_ms > 80) {
                        last_nav_ms = now;
                        pad_mouse_pulse(PAD_UP, 45);
                    }
                    if (val != target) {
                        vm_write32(unit + 0x34, target);
                        const uint32_t panel = vm_read32(unit + 0x5C);
                        if (panel >= 0x00100000u && panel < 0x60000000u && vm_read32(panel + 0x50) != 0) {
                            const float f = float(target);
                            uint32_t bits = 0;
                            std::memcpy(&bits, &f, 4);
                            vm_write32(panel + 0x34, bits);
                        }
                        sound(ctx, 2);
                    }
                    pad_mouse_hold(0);
                    return;
                }

                pad_mouse_hold(0);
                if (on_exit) {
                    if (moved && focus == 0 && now - last_nav_ms > 90) {
                        last_nav_ms = now;
                        pad_mouse_pulse(PAD_DOWN, 45);
                    }
                    if (l_edge) {
                        if (focus == 1) {
                            pad_mouse_pulse(PAD_CONFIRM, 55);
                        } else {
                            pending_screen_exit = true;
                            last_nav_ms = now;
                            pad_mouse_pulse(PAD_DOWN, 45);
                        }
                    }
                } else if (on_bar && moved && focus == 1 && now - last_nav_ms > 90) {
                    last_nav_ms = now;
                    pad_mouse_pulse(PAD_UP, 45);
                }
                return;
            }
            pad_mouse_hold(0);
            return;
        } else {
            pending_screen_exit = false;
            screen_drag = false;
            pad_mouse_hold(0);
            return;
        }
    }

    pending_screen_exit = false;
    pad_mouse_hold(0);

    // 2. Battle Game PLAYER SELECT & VIEW SELECT (room rm_532: area 5, room 0x32)
    static bool in_battle_prev = false;
    static int battle_stage = 0; // 0 = PLAYER SELECT, 1 = VIEW SELECT
    static uint32_t battle_prev_pressed = 0;
    static ULONGLONG battle_entered_ms = 0, battle_stage_ms = 0, battle_nav_ms = 0;
    static bool pending_battle_confirm = false;
    static bool battle_mouse_hover_armed = false;

    const bool in_battle_select = (!title_ready && state_base >= 0x00100000u &&
        vm_read8(state_base + 0x95) == 5 && vm_read8(state_base + 0x96) == 0x32);
    if (in_battle_select) {
        const ULONGLONG now = GetTickCount64();
        if (!in_battle_prev) {
            in_battle_prev = true;
            battle_stage = 0;
            battle_prev_pressed = 0xFFFFFFFFu;
            battle_entered_ms = battle_stage_ms = now;
            pending_battle_confirm = false;
            battle_mouse_hover_armed = false;
        }
        const uint32_t pressed = vm_read32(state_base + 0x1B0C8);
        const uint32_t p_edge = pressed & ~battle_prev_pressed;
        battle_prev_pressed = pressed;

        if (now - battle_entered_ms > 450) {
            if (battle_stage == 0) {
                if (p_edge & 0x0800u) { // CONFIRM -> VIEW SELECT
                    battle_stage = 1;
                    battle_stage_ms = now;
                    battle_mouse_hover_armed = false;
                }
            } else {
                if (p_edge & 0x1000u) { // CANCEL -> PLAYER SELECT
                    battle_stage = 0;
                    battle_stage_ms = now;
                    pending_battle_confirm = false;
                    battle_mouse_hover_armed = false;
                } else if ((p_edge & 0x000Cu) && now - battle_nav_ms > 120) {
                    // Keyboard/controller navigation: disarm hover until mouse moves again
                    battle_mouse_hover_armed = false;
                }
            }
        }

        // Real hardware cursor state in rm_532 VIEW SELECT (identical across JP/US/EU):
        // state_base+0x78 byte: bit 0x80 = 0 (THIRD PERSON) / 1 (FIRST PERSON), bit 0x20 = animating.
        const uint8_t f78 = vm_read8(state_base + 0x78);
        const int real_view_sel = (f78 & 0x80u) ? 1 : 0;
        const bool view_anim = (f78 & 0x20u) != 0;

        if (pending_battle_confirm && battle_stage == 1) {
            if (!view_anim && now - battle_nav_ms > 60) {
                pending_battle_confirm = false;
                pad_mouse_pulse(PAD_CONFIRM, 55);
            }
            return;
        }

        const ULONGLONG stage_wait = (battle_stage == 1) ? 450 : 250;
        if (!front || !in_win || now - battle_entered_ms <= 450 || now - battle_stage_ms <= stage_wait) return;

        if (r_edge) {
            pad_mouse_pulse(PAD_CANCEL, 55);
            return;
        }

        if (battle_stage == 0) {
            // PLAYER SELECT: green < / > arrows switch character, center card confirms
            if (l_edge) {
                if (vx >= 30.f && vx <= 120.f && vy >= 210.f && vy <= 300.f) {
                    pad_mouse_pulse(PAD_LEFT, 55);
                } else if (vx >= 525.f && vx <= 615.f && vy >= 210.f && vy <= 300.f) {
                    pad_mouse_pulse(PAD_RIGHT, 55);
                } else if (vx >= 170.f && vx <= 470.f && vy >= 65.f && vy <= 455.f) {
                    pad_mouse_pulse(PAD_CONFIRM, 55);
                }
            }
        } else {
            // VIEW SELECT: read real selection from state_base+0x78 (0x80 bit), never desyncs
            if (moved) battle_mouse_hover_armed = true;
            int hover_side = -1;
            if (vy >= 95.f && vy <= 430.f) {
                if (vx >= 15.f && vx <= 316.f) hover_side = 0;
                else if (vx >= 324.f && vx <= 625.f) hover_side = 1;
            }
            if (hover_side >= 0) {
                if (battle_mouse_hover_armed && real_view_sel != hover_side && !view_anim && now - battle_nav_ms > 65) {
                    battle_nav_ms = now;
                    pad_mouse_pulse(hover_side == 0 ? PAD_LEFT : PAD_RIGHT, 50);
                }
                if (l_edge) {
                    if (real_view_sel == hover_side && !view_anim) {
                        pad_mouse_pulse(PAD_CONFIRM, 55);
                    } else if (real_view_sel != hover_side) {
                        battle_nav_ms = now;
                        pending_battle_confirm = true;
                        pad_mouse_pulse(hover_side == 0 ? PAD_LEFT : PAD_RIGHT, 50);
                    }
                }
            }
        }
        return;
    }
    in_battle_prev = false;
    pending_battle_confirm = false;
    battle_mouse_hover_armed = false;

    // 2b. HOW TO PLAY (task bit 24 in state_base+0x64):
    //     top-left/top-right green arrows flip pages 1..6, right-click exits.
    if (!gameplay && state_base >= 0x00100000u && (vm_read32(state_base + 0x64) & 0x01000000u) != 0) {
        if (!front || !in_win) return;
        if (r_edge) {
            pad_mouse_pulse(PAD_CANCEL, 55);
            return;
        }
        if (l_edge && vy >= 15.f && vy <= 80.f) {
            if (vx >= 60.f && vx <= 120.f) {
                pad_mouse_pulse(PAD_LEFT, 55);
            } else if (vx >= 510.f && vx <= 570.f) {
                pad_mouse_pulse(PAD_RIGHT, 55);
            }
        }
        return;
    }

    // 2c. CREDITS (task bit 25 in state_base+0x64):
    //     right-click sends SELECT to skip credits and return to the title menu.
    if (!gameplay && state_base >= 0x00100000u && (vm_read32(state_base + 0x64) & 0x02000000u) != 0) {
        if (front && in_win && r_edge) {
            pad_mouse_pulse(PAD_SELECT, 55);
        }
        return;
    }

    // 3. Ending Rank Screen (CONGRATULATIONS!!) and its PSN/Save blue dialogs:
    //    UP/DOWN never wrap in 2-button dialogs and are no-ops on the rank screen / OK dialog.
    if (!title_ready && !in_battle_select && vm_read8(CV_SRT_SCREEN) == 4 && front && in_win) {
        static int end_hover_row = -1;
        static ULONGLONG end_nav_ms = 0;
        const ULONGLONG now = GetTickCount64();
        int hover_row = -1;
        if (vx >= 150.f && vx <= 490.f) {
            if (vy >= 292.f && vy < 328.f) hover_row = 0;
            else if (vy >= 328.f && vy <= 380.f) hover_row = 1;
        }
        if (moved && hover_row >= 0 && hover_row != end_hover_row && now - end_nav_ms > 90) {
            end_hover_row = hover_row;
            end_nav_ms = now;
            pad_mouse_pulse(hover_row == 0 ? PAD_UP : PAD_DOWN, 50);
        }
        if (r_edge) {
            pad_mouse_pulse(PAD_CANCEL, 55);
        } else if (l_edge) {
            if (hover_row >= 0 && hover_row != end_hover_row) {
                end_hover_row = hover_row;
                pad_mouse_pulse(hover_row == 0 ? PAD_UP : PAD_DOWN, 50);
            }
            pad_mouse_pulse(PAD_CONFIRM, 55);
        }
        return;
    }

    // 4. Title Screen: PRESS START (0xA), Main Menu List (0xF), MODE SELECT (0x12)
    if (!title_ready || !front || !in_win) return;
    const uint32_t state = vm_read32(CV_TITLE_STATE);
    const uint32_t base = CV_TITLE_STATE - 4u;

    if (state == 0xAu) {
        // PRESS START
        if (l_edge) pad_mouse_pulse(PAD_START | PAD_CONFIRM, 55);
        return;
    }

    if (state == 0xFu) {
        // Main Title Menu List (LOAD GAME, NEW GAME, BATTLE GAME, LEADERBOARDS, HOW TO PLAY, OPTION, CREDITS)
        // Ignore clicks on the bottom-left APPEARANCE / SKINS button
        const HWND gw = static_cast<HWND>(rsx_d3d12_window());
        float bx = 10.f;
        if (gw && IsWindow(gw)) {
            RECT cr{};
            if (GetClientRect(gw, &cr) && cr.bottom > 0) {
                const float left_edge = 320.f - (float(cr.right) * 0.5f) * 480.f / float(cr.bottom);
                bx = (std::min)(10.f, left_edge + 10.f);
            }
        }
        if (vx >= bx && vx <= bx + 148.f && vy >= 446.f && vy <= 469.f) return;

        if (r_edge) { pad_mouse_pulse(PAD_CANCEL, 55); return; }

        const uint8_t count = vm_read8(base + 0xBF);
        if (count >= 1 && count <= 8) {
            const float y0 = (count == 5) ? 256.f : 208.f;
            const float step = 32.f;
            if (vx >= 170.f && vx <= 470.f && vy >= y0 && vy < y0 + float(count) * step) {
                const uint8_t row = uint8_t((vy - y0) / step);
                if (moved && vm_read8(base + 0xBC) != row) {
                    vm_write8(base + 0xBC, row);
                    sound(ctx, 2);
                }
                if (l_edge) {
                    vm_write8(base + 0xBC, row);
                    pad_mouse_pulse(PAD_CONFIRM, 55);
                }
            }
        }
        return;
    }

    if (state == 0x12u) {
        // MODE SELECT (NORMAL, EASY, VERY EASY)
        if (r_edge) { pad_mouse_pulse(PAD_CANCEL, 55); return; }
        constexpr float y0 = 307.f, step = 32.f;
        if (vx >= 185.f && vx <= 455.f && vy >= y0 && vy < y0 + 3.f * step) {
            const uint8_t row = uint8_t((vy - y0) / step);
            if (moved && vm_read8(base + 0xBD) != row) {
                vm_write8(base + 0xBD, row);
                sound(ctx, 2);
            }
            if (l_edge) {
                vm_write8(base + 0xBD, row);
                pad_mouse_pulse(PAD_CONFIRM, 55);
            }
        }
    }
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
