# Changelog — `v2.7.5` (Stable Release)

## In-Game Timer Fix at 60 FPS and Above (JP / US / EU)
At 60 FPS (and above, including Frame Generation) the in-game play time could step **back by one tick** for an instant. The original 30 FPS routine added two ticks a frame and the port corrected it down right after; a reader in between (LiveSplit) saw the counter go back.

- **Why it mattered for speedrunners:** the autosplitter's *Load Remover Time (IGT)* treats a timer going back as a new game or a loaded save, so it threw away all the door time it had removed. The run timer then jumped forward by several seconds, and comparisons against a PB looked like seconds gained or lost.
- **Fix:** the port now runs the same checks as the original routine (only counts while the game runs, stops on pause, respects the cap) and writes the play time **once a frame, never below the previous value**.
- **No change at 30 FPS** or with smooth animation off: the original routine runs exactly as before.
- Play time still advances 60 ticks per second at any frame rate (checked 15–240 FPS), so saves, rankings and the in-game LRT panel are unchanged.

## LiveSplit Autosplitter — *Resident Evil: Code: Veronica X (PS3 Recomp)*
Updated in the LiveSplit catalog (downloads automatically).

- A timer read taken by one thread but used after a newer one is ignored instead of being treated as the timer going back.
- A step back of one or two ticks holds the time instead of resetting the removed load time; a new game or a loaded save still resets it.
- Same settings as before, so existing split files keep their options.

Tested in a real run with LiveSplit: 22 doors with *Load Remover Time (IGT)* and no reset of the removed door time.
