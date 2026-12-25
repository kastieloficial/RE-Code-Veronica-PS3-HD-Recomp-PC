#pragma once
// The port's own skins, named in the launcher's language on the game's Appearance tab. Only what is shown changes:
// the folder, skin.ini and the saves keep the original name, and a player's own skin keeps the name its author gave.
// Languages in the launcher's order: pt, en, es, ja, fr, de, it, pl, tr, ar, zh, ko, ru.
#include <cstdlib>
#include <string>
namespace cv_skin_names {
inline int language(){const char* e=std::getenv("CV_GHOST_LANG");const int v=e&&*e?std::atoi(e):1;return v>=0&&v<13?v:1;}
inline std::string shown(const std::string& name){
 static const char* const outfits[][13]={
  {"Agente Secreto","Secret Agent","Agente Secreto","秘密諜報員","Agent secret","Geheimagent","Agente segreto","Tajny agent","Gizli Ajan","عميل سري","特工","비밀 요원","Секретный агент"},
  {"Fantasia de Natal","Christmas Costume","Disfraz de Navidad","クリスマス衣装","Costume de Noël","Weihnachtskostüm","Costume di Natale","Strój świąteczny","Noel Kostümü","زي عيد الميلاد","圣诞装","크리스마스 의상","Рождественский костюм"},
  {"Halloween","Halloween","Halloween","ハロウィン","Halloween","Halloween","Halloween","Halloween","Cadılar Bayramı","هالوين","万圣节","할로윈","Хэллоуин"},
  {"Smoking","Tuxedo","Esmoquin","タキシード","Smoking","Smoking","Smoking","Smoking","Smokin","بدلة توكسيدو","燕尾服","턱시도","Смокинг"},
  {"Kill Bill","Kill Bill","Kill Bill","キル・ビル","Kill Bill","Kill Bill","Kill Bill","Kill Bill","Kill Bill","كيل بيل","杀死比尔","킬 빌","Убить Билла"},
  {"Traje Listrado","Striped Outfit","Traje de rayas","ストライプ衣装","Tenue à rayures","Gestreiftes Outfit","Completo a righe","Strój w paski","Çizgili Kıyafet","زي مخطط","条纹装","줄무늬 의상","Полосатый костюм"},
 };
 for(const char* who:{"Claire ","Chris "}){
  const std::string first=who;if(name.compare(0,first.size(),first))continue;
  for(const auto& o:outfits)if(name.compare(first.size(),std::string::npos,o[0])==0)return first+o[language()];
 }
 return name;
}
}
