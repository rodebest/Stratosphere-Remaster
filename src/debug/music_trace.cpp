// Diagnostics for the "music sometimes stops on some missions" bug.
// The trace wraps of 0x5208a0 Sound_Play, 0x520980 Sound_Crossfade and 0x520bb0 Sound_DestroyStream
// moved into the rebuilt functions in src/game/msound.cpp (enabled with STRAT_RE_TRACE_MUSIC=1).
// Sound_FillStream (0x51f6f0) is hooked in src/game/music.cpp.
// Nothing is hooked here any more: never two hooks at one address.
#include "../game/strat.h"
