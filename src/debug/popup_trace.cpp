// Diagnostics for the "tutorial popup active before drawn, click lost" bug (docs/tutorial_click_research.md).
// Enabled with STRAT_RE_TRACE_POPUP (any value).
//
// 2026-11-13 (milestone I122, session 164): the Trace_Dialog RE_WRAP_ENV at 0x5059a0 is
// GONE - 0x005059a0 CFileDialogScreen_UpdateAndRender is now RE_REPLACE'd in
// src/game/menu.cpp, and the identical before/after snapshot log (same env var, same
// format string) lives inside the rebuilt body there. Nothing else remains in this file.
// (The 0x4e9550 mengine trace was already dropped when 0x4e9550 was rebuilt in
// src/game/menu.cpp, milestone I20 session 55.)
