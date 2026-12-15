#pragma once
#include <atomic>
#include <cstdint>
extern std::atomic<unsigned> cv_cheats_flags;
extern volatile unsigned cv_cheats_flags_fast;
enum { CV_CHEAT_HEALTH=1, CV_CHEAT_AMMO=2, CV_CHEAT_ONE_HIT=4 };
extern "C" void cv_cheats_set(bool health,bool ammo,bool one_hit=false);
extern "C" void cv_cheats_frame();
uint32_t cv_cheats_filter(uint64_t address,uint32_t value,unsigned width,unsigned flags);
