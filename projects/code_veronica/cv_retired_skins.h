#pragma once
// Ready-made skins that left the package. The updater never deletes files, so players who update would keep them
// (and the launcher would copy them again from assets/skins-incluidas). This removes them once.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace cv_retired_skins {
namespace fs=std::filesystem;
inline const wchar_t* const kNames[]={L"Claire - Bruxa Rubra",L"Claire Terno Scarpin",L"Chris Terno Preto",L"Kill Bill"};

inline bool is_retired(const fs::path& name){
    return std::any_of(std::begin(kNames),std::end(kNames),[&](const wchar_t* n){return name==fs::path(n);});
}
// Files of a skin folder by relative path; skin.cvskin counts as skin.ini and the updater's leftovers are ignored.
inline bool files_of(const fs::path& folder,std::map<std::wstring,fs::path>& out){
    std::error_code ec;
    for(auto it=fs::recursive_directory_iterator(folder,ec);!ec&&it!=fs::recursive_directory_iterator();it.increment(ec)){
        std::error_code e2;const bool file=it->is_regular_file(e2);if(e2)return false;
        if(!file||it->path().extension()==L".cvupd-old")continue;
        fs::path rel=fs::relative(it->path(),folder,e2);if(e2)return false;
        if(rel.filename()==L"skin.cvskin")rel.replace_filename(L"skin.ini");
        out[rel.generic_wstring()]=it->path();
    }
    return !ec;
}
enum class Same{yes,no,unreadable};
inline Same same_skin(const fs::path& a,const fs::path& b){
    std::map<std::wstring,fs::path> x,y;
    if(!files_of(a,x)||!files_of(b,y))return Same::unreadable;
    if(x.size()!=y.size())return Same::no;
    for(const auto& [rel,file]:x){
        const auto other=y.find(rel);if(other==y.end())return Same::no;
        std::ifstream f(file,std::ios::binary),g(other->second,std::ios::binary);if(!f||!g)return Same::unreadable;
        const std::vector<char> p((std::istreambuf_iterator<char>(f)),{}),q((std::istreambuf_iterator<char>(g)),{});
        if(f.bad()||g.bad())return Same::unreadable;
        if(p!=q)return Same::no;
    }
    return Same::yes;
}
/* `package` is assets/skins-incluidas, `skins` the player's skins folder. The player's copy goes only when it is still
 * exactly what the port installed: a skin the player changed, or made with the same name, stays. The package's copy goes
 * last, so a failure is tried again next time and a finished removal never runs twice. The folder is moved away whole
 * before it is deleted: with a file in use nothing moves, and a half-deleted skin never stays in the list. */
inline void remove_retired(const fs::path& package,const fs::path& skins){
    const fs::path out=package.parent_path()/L"skins-retiradas";
    {std::error_code ec;fs::remove_all(out,ec);}
    for(const wchar_t* name:kNames){
        std::error_code ec;const fs::path shipped=package/name,mine=skins/name;
        if(!fs::is_directory(shipped,ec))continue;
        if(fs::is_directory(mine,ec)){
            const Same same=same_skin(shipped,mine);
            if(same==Same::unreadable)continue;
            if(same==Same::yes){fs::create_directories(out,ec);fs::rename(mine,out/name,ec);if(ec)continue;}
        }
        fs::remove_all(shipped,ec);
    }
    std::error_code ec;fs::remove_all(out,ec);
}
}
