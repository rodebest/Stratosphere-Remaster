// Shared declarations for the rebuilt Stratosphere code: original globals (by address) and
// original functions that are not rebuilt yet (called through their 1998 addresses).
// Names are ours; addresses refer to strat.exe v1.00.
#pragma once
#include "../core/re.h"
#include "options.h"
// NOTE: deliberately does NOT include ../data/globals.h - many TUs include strat.h
// and keep their own typed views of the same slots (savegame.h's g_pSaveGameManager);
// pulling globals.h in here redefines them with void* bodies and breaks conversions.
// Users of globals.h names include it themselves.

struct IDirectDraw2;

struct DisplayMode {
    int width, height, bpp, refresh;
};

// ---- globals ----
// In src/data/globals.h (D6): g_DDResult and g_InModeSwitch keep these names;
// g_DirectDraw -> g_pSfcFactory_5fe224 (cast to IDirectDraw2 * where methods are
// called), g_CurrentMode -> g_CurrentMode_5fe354 (DisplayMode body, the struct
// defined above).

// ---- original functions (not rebuilt yet) ----
// 0x422d60: __fastcall, HRESULT in ECX -> human readable DirectDraw error text
#define DD_ErrorString     RE_FUNC(const char *(__fastcall *)(HRESULT), 0x422d60)
// 0x429470: cdecl printf-style error report
#define Strat_ReportError  RE_FUNC(void (__cdecl *)(const char *, ...), 0x429470)
// 0x523420: cdecl game memory allocator
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
// 0x523220: cdecl game memory free
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
