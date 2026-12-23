#pragma once
/* Counts the saves loaded from the port's own menu, so the Speedrun Ghost knows
 * at once that the run starts again, whatever the game time of the save is. */
#include <atomic>
inline std::atomic<unsigned> g_cv_saves_loaded{0};
/* The ghost's own on/off key, for the launcher to follow and keep: 1 on, 0 off, -1 nothing new. */
inline std::atomic<int> g_cv_ghost_switched{-1};
