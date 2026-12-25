#pragma once
/* The load-removed time (LRT): the game's own clock without the doors, the rule
 * of the LiveSplit script. One clock for everybody: the SRT panel and the Ghost
 * read it here, so they can never tell different times.
 *
 * It is counted where the game's clock is advanced (cv_play_time.cpp), tick by
 * tick: nothing is lost when a picture takes long to draw. */
#include <cstdint>
#include <mutex>

namespace cv_lrt {
struct Counter {
    std::mutex lock;
    bool started = false;       /* the game's clock was seen running */
    bool whole = false;         /* it was followed from a new game on, without a save in between */
    uint32_t clock = 0;         /* the game's clock after its last step */
    uint32_t removed = 0;       /* its ticks that went by in doors */
    uint32_t door = 0;          /* the LRT at the last door */
    uint32_t old_clock = 0, old_removed = 0, old_door = 0;   /* before the last jump */
    bool old_whole = false, jumped = false;

    /* The game's clock goes from `before` to `after`; `loading`: behind a door. */
    void step(uint32_t before, uint32_t after, bool loading) {
        std::lock_guard<std::mutex> hold(lock);
        if (!started || before != clock) {
            /* Not where it was left: a new game or a save. A clock that only blinked goes on as it was. */
            const bool back = jumped && before >= old_clock && before - old_clock <= 120u;
            const uint32_t r = removed, c = clock, d = door; const bool w = whole;
            if (back) { removed = old_removed; whole = old_whole; door = old_door; }
            else { removed = 0; whole = before < 60u; door = before; }
            old_clock = c; old_removed = r; old_whole = w; old_door = d;
            jumped = started; started = true;
        }
        if (after > before && loading) removed += after - before;
        clock = after;
        if (removed > clock) removed = clock;
        if (loading) door = clock - removed;
    }
    /* The LRT in ticks (60 a second), for the clock now in the game's memory. */
    uint32_t value(uint32_t now) {
        std::lock_guard<std::mutex> hold(lock);
        const uint32_t apart = now > clock ? now - clock : clock - now;
        return started && apart <= 120u ? clock - removed : now;   /* far away: a save was just put in place */
    }
    uint32_t at_door() { std::lock_guard<std::mutex> hold(lock); return door; }
    bool from_new_game() { std::lock_guard<std::mutex> hold(lock); return started && whole; }
};
inline Counter& counter() { static Counter c; return c; }
}
