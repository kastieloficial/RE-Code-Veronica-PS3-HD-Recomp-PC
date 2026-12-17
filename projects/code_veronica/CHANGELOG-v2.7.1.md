# Changelog — `v2.7.1` (Stable Release)

This hotfix release makes the native **Skip All Cutscenes** engine route-independent across all playthrough orders, item states, and speedrun routes.

## Cutscene Skip Reliability Improvements (JP / US / EU)
- **Route-Independent Cutscene Matching (19 Rooms Hardened):**
  - Removed overly strict `sys+0x78` bitmask equality checks that could vary depending on room visit order, collected items, or speedrun routes and occasionally block `Select` on already-supported cutscenes.
  - All affected cutscenes now match strictly on **exact room ID + active cutscene flag (`f74 & 4`) + no manual text box (`!(f70 & 0x200)`) + no sound load / unexpected timer + exact 20–45 byte script bytecode signature**, making skips reliable across every route without affecting subtitled cutscenes (`rm_312 v1`, `rm_30E`, `rm_10D`, `rm_009`, `rm_91F`).
  - Hardened rooms: **`rm_00B` (Doctor's room)**, **`rm_607` (Antarctica power/machine room)**, `rm_605 v2/v3`, `rm_602`, `rm_603`, `rm_604`, `rm_606`, `rm_501`, `rm_404`, `rm_403`, `rm_401`, `rm_206`, `rm_204/205`, `rm_10B`, `rm_10D`, `rm_00F`, `rm_008 v0/v1`, `rm_002 v1`, and Chapter 7 (`rm_700`, `rm_706`, `rm_708`).
- **`rm_00B v1` (Doctor's Room) Fix:** Now properly skips the second event when `TASK 1` is owned by the Doctor actor (`00BDEBF8`) rather than the player, with a wider 256-byte signature window.
- **`rm_607 v0` (Power/Machine Room) Fix:** Expanded the bytecode search window to 384 bytes and matched both event signatures directly regardless of room flags.
