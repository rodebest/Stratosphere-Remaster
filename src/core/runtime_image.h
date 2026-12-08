// Zero-asset runtime PE data & resource loader for standalone strat_re.exe.
//
// In zero-asset standalone builds (-DSTRAT_STANDALONE -DSTRAT_ZERO_ASSET), strat_re.exe
// embeds ZERO copyrighted bytes from the 1998 binary. Instead, Strat_LoadRuntimeImage()
// locates the user's own retail strat.exe (v1.00), verifies its SHA-256, maps its
// .rdata/.data sections into the reserved virtual address ranges (0x0053b000 / 0x0053f000),
// and loads its .rsrc section as a Win32 datafile handle (LOAD_LIBRARY_AS_DATAFILE |
// LOAD_LIBRARY_AS_IMAGE_RESOURCE) for dialogs, bitmaps, cursors, and strings.
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(STRAT_STANDALONE) && defined(STRAT_ZERO_ASSET)
void Strat_LoadRuntimeImage(void);
HINSTANCE Strat_GetResourceModule(HINSTANCE fallback);
#else
static inline void Strat_LoadRuntimeImage(void) {}
static inline HINSTANCE Strat_GetResourceModule(HINSTANCE fallback) { return fallback; }
#endif

#ifdef __cplusplus
}
#endif
