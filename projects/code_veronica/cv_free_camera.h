#pragma once
/* The free camera (Cheats page, "-" key). Off, nothing here runs but one flag test.
 * The launcher and the window set the switches; the game thread flies (cv_free_camera_fly.h) and holds the controls. */
#include <atomic>
#include <cstdint>
namespace cv_free_camera {
inline std::atomic<bool> armed{false}, on{false};   /* the launcher's switch; the key in the game */
inline std::atomic<bool> flying{false};             /* on, and in a room where the camera can leave the game's */
inline std::atomic<uint64_t> moved{0};              /* GetTickCount64 of the last thing the player did with it */
inline std::atomic<int> device{0};                  /* what the player flies with: 0 keyboard and mouse, else a PAD_KIND_* */
inline std::atomic<int> language{1};                /* the launcher's, for the box of tips */
inline std::atomic<bool> hidden{false};             /* H, triangle / Y: no box of tips until pressed again */
inline void arm(bool value) { armed = value; if (!value) on = false; }
inline int toggle(int with) { if (!armed) return -1; const bool next = !on.load(); if (next) device = with; on = next; return next; }
}
