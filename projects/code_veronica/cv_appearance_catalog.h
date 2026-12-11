#pragma once
namespace cv_appearance {
struct AppearanceEntry { const char* name;const char* archive;const char* hands;unsigned file_id;bool male_motion=false; };
inline constexpr AppearanceEntry catalog[]={
 {"CLAIRE - ORIGINAL","pl00","pl00w00",10},
 {"CLAIRE - ALTERNATE","pl04","pl00w00",14},
 {"CHRIS","pl01","pl01w00",11,true},
 {"STEVE","pl02","pl02w00",12,true},
 {"WESKER","pl03","pl03w00",13,true},
 {"ZOMBIE - PRISONER 1","cvskin05",nullptr,14,true},
 {"ZOMBIE - PRISONER 2","cvskin06",nullptr,14,true},
 {"ZOMBIE - SOLDIER 1","cvskin07",nullptr,14,true},
 {"ZOMBIE - SOLDIER 2","cvskin08",nullptr,14,true},
 {"ZOMBIE - SOLDIER 3","cvskin09",nullptr,14,true},
 {"ZOMBIE - LAB COAT 1","cvskin10",nullptr,14,true},
 {"ZOMBIE - LAB COAT 2","cvskin11",nullptr,14,true},
 {"ZOMBIE - WORKER 1","cvskin12",nullptr,14,true},
 {"ZOMBIE - WORKER 2","cvskin13",nullptr,14,true},
 {"ZOMBIE - FROZEN 1","cvskin14",nullptr,14,true},
 {"ZOMBIE - FROZEN 2","cvskin15",nullptr,14,true},
 {"ZOMBIE - SOLDIER 4","cvskin16",nullptr,14,true},
 {"ZOMBIE - PRISONER 3","cvskin17",nullptr,14,true},
 {"ZOMBIE - SOLDIER 5","cvskin18",nullptr,14,true},
 {"ZOMBIE - SOLDIER 6","cvskin19",nullptr,14,true},
 {"ZOMBIE - SOLDIER 7","cvskin20",nullptr,14,true},
 {"ZOMBIE - BASE STAFF 1","cvskin21",nullptr,14,true},
 {"ZOMBIE - BASE STAFF 2","cvskin22",nullptr,14,true},
 {"ZOMBIE - CIVILIAN 1","cvskin23",nullptr,14,true},
 {"ZOMBIE - CIVILIAN 2","cvskin24",nullptr,14,true},
 {"ZOMBIE - HAZMAT SUIT","cvskin25",nullptr,14,true},
 {"ZOMBIE - DARK UNIFORM 1","cvskin26",nullptr,14,true},
 {"ZOMBIE - DARK UNIFORM 2","cvskin27",nullptr,14,true},
 {"ZOMBIE - BASE STAFF 3","cvskin28",nullptr,14,true},
 {"ZOMBIE - ANATOMIST","cvskin29",nullptr,14,true},
 {"ZOMBIE - PRISONER (SCENE)","cvskin30",nullptr,14,true},
 {"ALEXIA - FIRST FORM","cvskin31",nullptr,14,false},
 {"ALEXIA - HUMAN","cvskin32","pl00w00",14,false},
 // Alfred Ashford (the game's own model, moving with Chris's male motions), then the bonus below.
 {"ALFRED","cvskin42","pl01w00",14,true},
 {"ALFRED - WOUNDED","cvskin43","pl01w00",14,true},
 {"RODRIGO","cvskin44","pl01w00",14,true},
 // Hidden: Claire's own body with a skin's 3D pieces added (generated at runtime, never listed in the menu).
 {"CLAIRE - SKIN","cvskin34",nullptr,14,false},
 {"CLAIRE - SKIN","cvskin35",nullptr,14,false},
 {"CLAIRE - SKIN","cvskin36",nullptr,14,false},
 {"CLAIRE - SKIN","cvskin37",nullptr,14,false},
 // Hidden: Chris's own body with a skin's 3D pieces added (same idea, built from his pl01.arc).
 {"CHRIS - SKIN","cvskin38",nullptr,14,true},
 {"CHRIS - SKIN","cvskin39",nullptr,14,true},
 {"CHRIS - SKIN","cvskin40",nullptr,14,true},
 {"CHRIS - SKIN","cvskin41",nullptr,14,true},
};
inline constexpr unsigned appearance_count=sizeof(catalog)/sizeof(catalog[0]);
inline constexpr unsigned original_appearance_count=5;
inline constexpr unsigned skin_slot_count=8;          // 4 for Claire's skins, then 4 for Chris's
inline constexpr unsigned visible_appearance_count=appearance_count-skin_slot_count;   // what the menu lists
inline constexpr unsigned skin_first=visible_appearance_count;                          // first hidden skin-with-pieces slot (Claire's four, then Chris's four)
inline constexpr unsigned cj_choice=~0u;   // the CJ bonus model was withdrawn (its code stays dormant)
inline constexpr bool is_skin_slot(unsigned choice){return choice>=skin_first&&choice<appearance_count;}
inline constexpr unsigned chris_skin_first=skin_first+4;
inline constexpr bool is_chris_skin_slot(unsigned choice){return choice>=chris_skin_first&&choice<appearance_count;}
}
