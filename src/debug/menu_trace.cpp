// Gutted 2026-10-30 (session 101, I32 chunk 2).
// This file used to RE_WRAP 0x00509850 (menu frame) and 0x00509300 (narration skip)
// for logging. Both VAs are now rebuilt in src/game/menu.cpp with RE_REPLACE_SIG rows
// (UpdateMainMenuLoop at 0x00509850, CMainMenuBackground_SkipTitleLogoAnim at 0x00509300);
// a VA cannot carry an RE_WRAP and an RE_REPLACE_SIG at the same time, so the wrappers
// and their RE_WRAP rows are gone. The trace snapshot helpers (choice/step/screen/speaking/
// leftPress) are documented in RE_NOTES session 9x notes if this is ever needed again:
// they read 0x5bc4ac+0xc, 0x5bc4d0, 0x5bd504, 0x5efd7c, 0x5ee710.
#include "../game/strat.h"
