#pragma once
#include "cv_appearance_preview.h"
#include "cv_appearance_catalog.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace cv_appearance {
// Owned by the guest menu thread. Selection is a preview index, not a change
// to CV_SRT_CHARACTER or a claim that the gameplay swap has been applied.
class AppearancePreview {
public:
 ~AppearancePreview(){if(bg_thread_.joinable())bg_thread_.join();}
 bool open(const std::filesystem::path& system_directory);
 void select(unsigned index);
 // Claire's skin shown in the preview of her original body (-1: none).
 void set_skin(int index);
 // Chris's skin shown in the preview of his own body (-1: none).
 void set_chris_skin(int index);
 // Forget the decoded archive of an entry (a skin slot whose pieces changed).
 void invalidate(unsigned index){
  std::lock_guard<std::mutex> lock(asset_mu_);
  if(index<appearance_count){assets_[index]={};models_[index]={};}
 }
 void append(std::vector<rsx_ui_quad>& out,float x,float y,float w,float h);
 bool is_static() const {return use_static_;}
 // The ready-made picture (previa.jpg) of the chosen skin, or an empty path: then append() draws the model.
 const std::filesystem::path& photo();
 const std::string& error() const {return error_;}
 unsigned selection() const {return selected_;}
 const PlayerAsset* asset(unsigned index) {
  std::lock_guard<std::mutex> lock(asset_mu_);
  return load_locked(index)?assets_+index:nullptr;
 }
private:
 bool load(unsigned index){std::lock_guard<std::mutex> lock(asset_mu_);return load_locked(index);}
 bool load_locked(unsigned index);
 std::mutex asset_mu_;
 std::filesystem::path cache_root_;
 PlayerAsset assets_[appearance_count];PreviewModel models_[appearance_count];std::vector<rsx_ui_quad> pixels_;
 std::string error_;std::filesystem::path directory_;unsigned selected_=0;
 int skin_=-1;PreviewModel skin_model_;
 int chris_skin_=-1;PreviewModel chris_skin_model_;
 // Still preview (default): the image of each appearance is made once, kept in the local cache and then only
 // read back. Missing cache entries are built asynchronously on a worker thread after a short debounce so
 // scrolling through appearances never stalls the menu or background animation.
 bool use_static_=true;std::string key_,failed_key_;int key_selected_=-1,key_skin_=-2,key_chris_=-2;std::vector<StaticRun> runs_;bool have_runs_=false;
 std::chrono::steady_clock::time_point key_changed_at_{};
 std::mutex bg_mu_;
 std::thread bg_thread_;
 std::atomic<bool> bg_busy_{false};
 std::string bg_done_key_;
 std::vector<StaticRun> bg_done_runs_;
 bool bg_done_ok_=false,bg_has_result_=false;
 std::filesystem::path photo_;int photo_selected_=-1,photo_skin_=-2,photo_chris_=-2;
 std::string current_key() const;bool load_runs(const std::string& key);
 bool build_runs_for(const std::string& key,unsigned sel,int sk,int csk,std::vector<StaticRun>& out_runs);
 bool ready_=false;float px_=0,py_=0,pw_=0,ph_=0;
 std::chrono::steady_clock::time_point epoch_{},last_{};
};
}
