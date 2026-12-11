#pragma once
#include "cv_appearance_preview.h"
#include "cv_appearance_catalog.h"
#include <chrono>
#include <string>
#include <vector>
namespace cv_appearance {
// Owned by the guest menu thread. Selection is a preview index, not a change
// to CV_SRT_CHARACTER or a claim that the gameplay swap has been applied.
class AppearancePreview {
public:
 bool open(const std::filesystem::path& system_directory);
 void select(unsigned index);
 // Claire's skin shown in the preview of her original body (-1: none).
 void set_skin(int index);
 // Chris's skin shown in the preview of his own body (-1: none).
 void set_chris_skin(int index);
 // Forget the decoded archive of an entry (a skin slot whose pieces changed).
 void invalidate(unsigned index){if(index<appearance_count){assets_[index]={};models_[index]={};}}
 void append(std::vector<rsx_ui_quad>& out,float x,float y,float w,float h);
 bool is_static() const {return use_static_;}
 const std::string& error() const {return error_;}
 unsigned selection() const {return selected_;}
 const PlayerAsset* asset(unsigned index) {return load(index)?assets_+index:nullptr;}
private:
 bool load(unsigned index);
 std::filesystem::path cache_root_;
 PlayerAsset assets_[appearance_count];PreviewModel models_[appearance_count];std::vector<rsx_ui_quad> pixels_;
 std::string error_;std::filesystem::path directory_;unsigned selected_=0;
 int skin_=-1;PreviewModel skin_model_;
 int chris_skin_=-1;PreviewModel chris_skin_model_;
 // Still preview (default): the image of each appearance is made once, kept in the local cache and then only
 // read back. CV_PREVIEW_3D=1 brings back the rotating 3D preview.
 bool use_static_=true;std::string key_,failed_key_;int key_selected_=-1,key_skin_=-2,key_chris_=-2;std::vector<StaticRun> runs_;bool have_runs_=false;
 std::string current_key() const;bool load_runs(const std::string& key);bool build_runs(const std::string& key);
 bool ready_=false;float px_=0,py_=0,pw_=0,ph_=0;
 std::chrono::steady_clock::time_point epoch_{},last_{};
};
}
