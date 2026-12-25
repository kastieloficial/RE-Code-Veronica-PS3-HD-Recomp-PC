#pragma once
#include <atomic>
#include <cstdint>
extern std::atomic<unsigned> cv_cheats_flags;
extern volatile unsigned cv_cheats_flags_fast;
enum { CV_CHEAT_HEALTH=1, CV_CHEAT_AMMO=2, CV_CHEAT_ONE_HIT=4 };
extern "C" void cv_cheats_set(bool health,bool ammo,bool one_hit=false);
extern "C" void cv_cheats_frame();
/* Frozen enemies: armed by the launcher's switch, then the shortcut turns it on and off in the game.
 * toggle: the new state, or -1 while the switch is off. */
extern "C" void cv_freeze_arm(bool armed);
extern "C" int cv_freeze_toggle();
extern "C" int cv_freeze_on();
/* asked by the game's actor loop for every actor, every frame (cv_native_menu_hooks.py, cv_test_tools.cpp): 1 = skip it */
extern "C" int cv_enemy_hold(unsigned actor,unsigned player_pointer);
uint32_t cv_cheats_filter(uint64_t address,uint32_t value,unsigned width,unsigned flags);
