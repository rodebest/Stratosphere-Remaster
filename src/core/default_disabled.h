// Rebuilt functions that stay OFF in the game by default: the original 1998 code runs
// at these addresses until the rebuilt body is fixed. re_install_all (re.cpp) skips them
// and logs each one with its reason. The rebuilt code stays in the source and keeps its
// RE_REPLACE registration, so the self-test can still compare it.
//
// STRAT_RE_FORCE_ENABLE=<va> (hex VAs, any separator) or =all installs listed
// entries anyway, for testing a fix in the game.
//
// One line per entry: RE_DEFAULT_OFF(va, "function: reason"). Rebuilt callers must call
// such a function through its original address (RE_FUNC), not by its C name, or they
// bypass this list. Remove the line when the self-test passes. Added for review
// 2026-11-09, section 2.3.

// (no entries: 0x004d1ba0 ShadowRenderer_ComputeBoundaryRays was fixed and taken off the
// list on 2026-11-11, review work log 11.30)
