#pragma once
namespace cv_appearance {
struct AppearanceEntry { const char* name;const char* archive;const char* hands;unsigned file_id;bool male_motion=false; };
inline constexpr AppearanceEntry catalog[]={
 {"CLAIRE - ORIGINAL","pl00","pl00w00",10},
 {"CLAIRE - ALTERNATE","pl04","pl00w00",14},
 {"CHRIS","pl01","pl01w00",11,true},
 {"STEVE","pl02","pl02w00",12,true},
 {"WESKER","pl03","pl03w00",13,true},
 // The 26 zombies were taken out of the list on 2026-12-22 (nobody played as them). The archive names keep their old numbers.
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
