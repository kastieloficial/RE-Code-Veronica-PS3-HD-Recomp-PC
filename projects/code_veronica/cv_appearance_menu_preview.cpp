#include "cv_appearance_menu_preview.h"
#include "cv_appearance_prepare.h"
#include "cv_appearance_skins.h"
#include <iterator>
#include <fstream>
#include <cstring>
#include <cstdio>
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
#include <exception>
namespace cv_appearance {
const std::filesystem::path& AppearancePreview::photo(){
 if(photo_selected_!=int(selected_)||photo_skin_!=skin_||photo_chris_!=chris_skin_){
  photo_selected_=int(selected_);photo_skin_=skin_;photo_chris_=chris_skin_;
  photo_=selected_==0&&skin_>=0?skins::picture_file(skin_,0):selected_==2&&chris_skin_>=0?skins::picture_file(chris_skin_,1):std::filesystem::path();
 }
 return photo_;
}
bool AppearancePreview::open(const std::filesystem::path& directory) {
 if(ready_&&directory_==directory)return true;
 if(bg_thread_.joinable())bg_thread_.join();
 ready_=false;directory_=directory;error_.clear();pixels_.clear();
 {const char* old=std::getenv("CV_PREVIEW_3D");use_static_=!(old&&*old&&*old!='0');}
 key_.clear();failed_key_.clear();key_selected_=-1;key_skin_=key_chris_=-2;runs_.clear();have_runs_=false;
 {std::lock_guard<std::mutex> lock(bg_mu_);bg_has_result_=false;bg_done_key_.clear();bg_done_runs_.clear();}
 {std::lock_guard<std::mutex> lock(asset_mu_);for(unsigned i=0;i<appearance_count;i++){assets_[i]={};models_[i]={};}}
 try {
  cache_root_=appearance_cache_root(directory);
  _putenv_s("CV_APPEARANCE_ASSET_ROOT",cache_root_.string().c_str());
  _putenv_s("CV_WESKER_LENS_ARC","");
 } catch(const std::exception& e){error_=e.what();return false;}
 selected_=0;ready_=true;
 // In static preview mode, do NOT stall opening the tab by decoding the 3D baseline archive
 // synchronously — cached .pv2 images load in <0.2 ms and uncached ones build asynchronously.
 if(!use_static_&&!load(0)){ready_=false;return false;}
 epoch_=std::chrono::steady_clock::now();last_={};return true;
}
bool AppearancePreview::load_locked(unsigned index){
 if(!ready_||index>=appearance_count)return false;
 if(assets_[index].body_nodes){error_.clear();return true;}
 if(index!=0&&!assets_[0].body_nodes&&!load_locked(0))return false;
 PlayerAsset asset;PreviewModel model;std::string error;std::filesystem::path path;
 if(!prepare_appearance_asset(directory_,cache_root_,index,path,error)){
  error_=std::string(catalog[index].name)+": "+error;
  std::fprintf(stderr,"[appearance] %s\n",error_.c_str());return false;
 }
 if(index==4)_putenv_s("CV_WESKER_LENS_ARC",path.string().c_str());
 if(!load_player_asset(path,asset,error)||
    (index&&!compatible_player_skin(assets_[0],asset,error))||!make_preview(asset,model,error)||
    (index==4&&!add_preview_glasses(asset,model,error))){
  error_=std::string(catalog[index].name)+": "+error;
  std::fprintf(stderr,"[appearance] %s\n",error_.c_str());return false;
 }
 if(index<2){std::string hair_error;const size_t body=model.triangles.size();if(add_preview_ponytail(asset,model,hair_error)){model.hair_first=body;model.hair_end=model.triangles.size();}}   // Claire's ponytail; the preview works without it
 if(catalog[index].hands){
  std::vector<Resource> hands;
  if(!load_archive_resources(directory_/(std::string(catalog[index].hands)+".arc"),hands,error)||!add_preview_hands(asset,hands,model,error)){
   error_=std::string(catalog[index].name)+": "+error;return false;
  }
 }
 assets_[index]=std::move(asset);models_[index]=std::move(model);error_.clear();return true;
}
void AppearancePreview::select(unsigned index) {
 if(index<appearance_count&&selected_!=index){selected_=index;if(!use_static_)load(index);epoch_=std::chrono::steady_clock::now();pixels_.clear();last_={};}
}
void AppearancePreview::set_skin(int index){
 if(use_static_){skin_=index;return;}   // the still preview builds the skin's image only when it is not cached yet
 if(index==skin_&&(index<0||!skin_model_.triangles.empty()))return;   // already built (or already none)
 skin_=-1;skin_model_={};pixels_.clear();last_={};
 if(index<0||!ready_||!load(0))return;
 std::string error;
 if(skins::make_preview(index,models_[0],skin_model_,error))skin_=index;
 else {skin_model_={};std::fprintf(stderr,"[appearance] skin preview: %s\n",error.c_str());}
}
void AppearancePreview::set_chris_skin(int index){
 if(use_static_){chris_skin_=index;return;}
 if(index==chris_skin_&&(index<0||!chris_skin_model_.triangles.empty()))return;
 chris_skin_=-1;chris_skin_model_={};pixels_.clear();last_={};
 if(index<0||!ready_||!load(2))return;   // 2 = Chris in the catalog
 std::string error;
 if(skins::make_preview(index,models_[2],chris_skin_model_,error,1))chris_skin_=index;
 else {chris_skin_model_={};std::fprintf(stderr,"[appearance] Chris skin preview: %s\n",error.c_str());}
}
std::string AppearancePreview::current_key() const{
 if(selected_==0&&skin_>=0){const auto k=skins::preview_key(skin_,0);if(!k.empty())return "s0_"+k;}
 if(selected_==2&&chris_skin_>=0){const auto k=skins::preview_key(chris_skin_,1);if(!k.empty())return "s2_"+k;}
 return std::string("e_")+catalog[selected_].archive;   // by archive name, not by position: adding entries to the list never reuses an old picture
}
bool AppearancePreview::load_runs(const std::string& key){
 std::error_code ec;const auto path=cache_root_/"previews"/(key+".pv2");
 std::ifstream f(path,std::ios::binary);if(!f)return false;
 char head[8];f.read(head,8);if(!f||std::memcmp(head,"PV02",4)!=0)return false;
 uint32_t count=0;std::memcpy(&count,head+4,4);if(count==0||count>200000)return false;
 std::vector<StaticRun> runs(count);f.read(reinterpret_cast<char*>(runs.data()),std::streamsize(count*sizeof(StaticRun)));
 if(!f)return false;runs_=std::move(runs);return true;
}
bool AppearancePreview::build_runs_for(const std::string& key,unsigned sel,int sk,int csk,std::vector<StaticRun>& out_runs){
 PreviewModel model;std::string error;
 const bool claire=key.rfind("s0_",0)==0;const unsigned body=key[0]=='e'?sel:claire?0u:2u;
 {std::lock_guard<std::mutex> lock(asset_mu_);if(!load_locked(body))return false;model=models_[body];}
 {   // outside asset_mu_: choosing an appearance must not wait for a picture that is still being drawn
  const PreviewModel base=model;
  if(key[0]=='e'){}
  else if(claire){if(!skins::make_preview(sk,base,model,error,0)){std::fprintf(stderr,"[appearance] skin preview: %s\n",error.c_str());return false;}}
  else {if(!skins::make_preview(csk,base,model,error,1)){std::fprintf(stderr,"[appearance] Chris skin preview: %s\n",error.c_str());return false;}}
 }
 std::vector<StaticRun> runs;if(!render_static(model,.45f,runs))return false;
 std::error_code ec;std::filesystem::create_directories(cache_root_/"previews",ec);
 const auto path=cache_root_/"previews"/(key+".pv2");const auto tmp=cache_root_/"previews"/(key+".tmp");
 {std::ofstream f(tmp,std::ios::binary);if(f){const uint32_t count=uint32_t(runs.size());f.write("PV02",4);f.write(reinterpret_cast<const char*>(&count),4);f.write(reinterpret_cast<const char*>(runs.data()),std::streamsize(runs.size()*sizeof(StaticRun)));}}
 std::filesystem::rename(tmp,path,ec);if(ec){std::filesystem::remove(path,ec);std::filesystem::rename(tmp,path,ec);}
 out_runs=std::move(runs);
 return true;
}
void AppearancePreview::append(std::vector<rsx_ui_quad>& out,float x,float y,float w,float h) {
 if(use_static_){
  if(!ready_)return;
  if(selected_!=unsigned(key_selected_)||skin_!=key_skin_||chris_skin_!=key_chris_){
   key_selected_=int(selected_);key_skin_=skin_;key_chris_=chris_skin_;pixels_.clear();
   key_=current_key();have_runs_=load_runs(key_);
   key_changed_at_=std::chrono::steady_clock::now();
  }
  /* Pick up completed async preview build if it matches the currently highlighted entry. */
  if(!have_runs_&&!bg_busy_.load(std::memory_order_acquire)){
   bool got=false;std::string done_k;bool done_ok=false;std::vector<StaticRun> done_r;
   {
    std::lock_guard<std::mutex> lock(bg_mu_);
    if(bg_has_result_){
     got=true;done_k=std::move(bg_done_key_);done_ok=bg_done_ok_;done_r=std::move(bg_done_runs_);
     bg_has_result_=false;
    }
   }
   if(got&&done_k==key_){
    if(done_ok){runs_=std::move(done_r);have_runs_=true;pixels_.clear();}
    else failed_key_=key_;
   }
  }
  /* If uncached and user paused on this entry for >=140ms, build on a background thread (never stall UI!). */
  if(!have_runs_&&failed_key_!=key_&&!bg_busy_.load(std::memory_order_acquire)){
   const auto waited=std::chrono::steady_clock::now()-key_changed_at_;
   if(waited>=std::chrono::milliseconds(140)){
    if(bg_thread_.joinable())bg_thread_.join();
    const std::string want_key=key_;
    const unsigned want_sel=selected_;
    const int want_sk=skin_,want_csk=chris_skin_;
    bg_busy_.store(true,std::memory_order_release);
    bg_thread_=std::thread([this,want_key,want_sel,want_sk,want_csk](){
     std::vector<StaticRun> built;
     bool ok=false;try{ok=build_runs_for(want_key,want_sel,want_sk,want_csk,built);}   // no picture for that one; the game goes on
     catch(const std::exception& e){std::fprintf(stderr,"[appearance] picture not made: %s\n",e.what());}
     {
      std::lock_guard<std::mutex> lock(bg_mu_);
      bg_done_key_=want_key;bg_done_ok_=ok;bg_done_runs_=std::move(built);bg_has_result_=true;
     }
     bg_busy_.store(false,std::memory_order_release);
    });
   }
  }
  if(!have_runs_)return;
  if(pixels_.empty()||x!=px_||y!=py_||w!=pw_||h!=ph_){
   pixels_.clear();pixels_.reserve(runs_.size());
   for(const auto& r:runs_)pixels_.push_back({x+float(r.x)*w/static_w,y+float(r.y)*h/static_h,float(r.w)*w/static_w,float(r.h)*h/static_h,r.argb,0});
   px_=x;py_=y;pw_=w;ph_=h;
  }
  out.insert(out.end(),pixels_.begin(),pixels_.end());
  return;
 }
 if(!ready_||!assets_[selected_].body_nodes)return;
 auto now=std::chrono::steady_clock::now();
 if(pixels_.empty()||x!=px_||y!=py_||w!=pw_||h!=ph_||now-last_>=std::chrono::milliseconds(33)){
  const float angle=float(std::chrono::duration<double>(now-epoch_).count())*.7f;
  pixels_.clear();render_preview(selected_==0&&skin_>=0?skin_model_:selected_==2&&chris_skin_>=0?chris_skin_model_:models_[selected_],angle,pixels_,x,y,w,h);
  px_=x;py_=y;pw_=w;ph_=h;last_=now;
 }
 out.insert(out.end(),pixels_.begin(),pixels_.end());
}
}
