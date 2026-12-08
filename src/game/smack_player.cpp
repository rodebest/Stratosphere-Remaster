// Rebuilt from strat.exe v1.00: Smacker full-motion-video player (class at 0x51d2f0..0x51e3d0).
//
// Player object layout (partial, from the original code):
//   +0x00 HWND window           +0x04 IDirectDraw2*        +0x08 Smack* (open video)
//   +0x24 primary surface        +0x28 back/offscreen surf  +0x2c IDirectDrawPalette*
//
// BUG: SmackPlayer::Init (0x51d320) switches to 640x480x8 and returns 0 if that or any surface /
// palette creation fails, but both callers (intro at 0x425f9c, cutscenes at 0x50b211) ignore the
// result and call Play (0x51d880). The first frame then calls palette->SetEntries through a NULL
// pointer (crash at 0x51de3a). FIX: Play refuses to run when Init did not complete; the game
// simply skips the movie.
//
// I58 chunk 1 (P110a/P110b, this session): loading-bar Blt helpers (0x0051ce50, 0x0051cf50),
// RGB->surface-pixel conversion (0x0051ced0) and the player ctor/dtor/init/blit functions
// (0x0051d2f0, 0x0051d310, 0x0051d320, 0x0051d740). COM call slots verified against the asm /
// Ghidra this session: surface Blt +0x14, BltFast +0x1c, Flip +0x2c, GetAttachedSurface +0x30,
// IsLost +0x60, Restore +0x6c, SetPalette +0x7c; palette SetEntries +0x18; IDirectDraw2
// CreatePalette +0x14, CreateSurface +0x18, SetDisplayMode +0x54 (3 args pushed, raw slot call).
#include "strat.h"
#include "../core/config.h"    // Config_Bool("misc","nocd") in CDRom_InitAndVerifyGameDisc
#include "../data/globals.h"   // g_CdDriveLetter (0x005f00c0) for the CD check below
#include <ddraw.h>
#include <stddef.h>
#include <string.h>

// 0x004d67e0: FindClosestPaletteIndexRGB, rebuilt in sky.cpp (prototype sky.h:436):
// __fastcall(uint8_t r in CL, uint8_t g in DL, uint8_t b on stack), RET 4, result in AL.
uint8_t __fastcall FindClosestPaletteIndexRGB(uint8_t r, uint8_t g, uint8_t b);

// ---- player object (full layout; verified 0x0051d320/0x0051d740 field offsets in asm) ----
struct CSmackMoviePlayer {
    HWND hWnd;                         // +0x00
    IDirectDraw2 *pDD;                 // +0x04
    void *pSmack;                      // +0x08
    RECT rcDest;                       // +0x0C
    int32_t xOffset;                   // +0x1C
    int32_t yOffset;                   // +0x20
    IDirectDrawSurface *pPrimary;      // +0x24
    IDirectDrawSurface *pBack;         // +0x28
    IDirectDrawPalette *pPalette;      // +0x2C
    DDSURFACEDESC ddsd;                // +0x30 (0x6C bytes, ends +0x9C)
    PALETTEENTRY palEntries[256];      // +0x9C
    int32_t frameRendered;             // +0x49C
    int32_t movieFinished;             // +0x4A0
    int32_t userInterrupted;           // +0x4A4
    int32_t isCleanedUp;               // +0x4A8
    LONG origWndProc;                  // +0x4AC
    int32_t isSubclassed;              // +0x4B0
    RECT rects1[256];                  // +0x4B4
    RECT rects2[256];                  // +0x14B4
    RECT mergedRects[256];             // +0x24B4
    uint32_t numRects;                 // +0x34B4
    RECT *pCurRects;                   // +0x34B8
    RECT *pOldRects;                   // +0x34BC
};
static_assert(sizeof(CSmackMoviePlayer) == 0x34c0, "CSmackMoviePlayer size");
static_assert(offsetof(CSmackMoviePlayer, hWnd) == 0x00, "hWnd offset");
static_assert(offsetof(CSmackMoviePlayer, pDD) == 0x04, "pDD offset");
static_assert(offsetof(CSmackMoviePlayer, pSmack) == 0x08, "pSmack offset");
static_assert(offsetof(CSmackMoviePlayer, rcDest) == 0x0c, "rcDest offset");
static_assert(offsetof(CSmackMoviePlayer, xOffset) == 0x1c, "xOffset offset");
static_assert(offsetof(CSmackMoviePlayer, yOffset) == 0x20, "yOffset offset");
static_assert(offsetof(CSmackMoviePlayer, pPrimary) == 0x24, "pPrimary offset");
static_assert(offsetof(CSmackMoviePlayer, pBack) == 0x28, "pBack offset");
static_assert(offsetof(CSmackMoviePlayer, pPalette) == 0x2c, "pPalette offset");
static_assert(offsetof(CSmackMoviePlayer, ddsd) == 0x30, "ddsd offset");
static_assert(offsetof(CSmackMoviePlayer, palEntries) == 0x9c, "palEntries offset");
static_assert(offsetof(CSmackMoviePlayer, isCleanedUp) == 0x4a8, "isCleanedUp offset");
static_assert(offsetof(CSmackMoviePlayer, origWndProc) == 0x4ac, "origWndProc offset");
static_assert(offsetof(CSmackMoviePlayer, isSubclassed) == 0x4b0, "isSubclassed offset");
static_assert(offsetof(CSmackMoviePlayer, numRects) == 0x34b4, "numRects offset");
static_assert(sizeof(DDSURFACEDESC) == 0x6c, "DDSURFACEDESC size (ddsd +0x30..+0x9c)");
static_assert(sizeof(DDBLTFX) == 0x64, "DDBLTFX size (0051ce50 zero-fills 0x19 dwords)");

// 0x005eff18: window->player lookup slots; the scan at 0x0051d379..0x0051d38b only checks the
// slot at 0x005eff18 (do-while: piVar += 8; while piVar < 0x005eff20 -> exactly one slot).
struct SmackWindowSlot {
    HWND hWnd;                         // +0x00
    CSmackMoviePlayer *player;         // +0x04
};
static_assert(sizeof(SmackWindowSlot) == 0x08, "SmackWindowSlot size");

#ifndef g_pBackBuffer_5fe230
#endif
#ifndef g_IsPalettizedMode
#endif
#ifndef g_GreenBitMask_574ae4
#endif

typedef void (__stdcall *SleepFn)(DWORD);
#ifndef imp_Sleep
#define imp_Sleep                  Sleep              // 0051ceaf CALL [0x600570] (Sleep(8))
#endif
typedef LONG (__stdcall *SetWindowLongAFn)(HWND, int, LONG);
#define imp_SetWindowLongA         SetWindowLongA     // 0051dd3f CALL [0x6006c0]
typedef int (__stdcall *ShowCursorFn)(BOOL);
#define imp_ShowCursor             ShowCursor         // 0051dd6d CALL [0x600734]
typedef HWND (__stdcall *GetFocusFn)(void);
#define imp_GetFocus               GetFocus           // 0051dde9 CALL [0x600748]

// Smacker DLL (smackw32.dll) import slots used by the player (verified in 0x0051dde0's asm:
// ToBuffer [0x6007f0] 0051de9c, DoFrame [0x6007e0] 0051dea6, NextFrame [0x6007e4] 0051e145,
// ToBufferRect [0x6007e8] 0051dec9).
// M127d-8 (standalone): the nine Smack* macros below read smackw32.dll import-table slots
// 0x006007d0..0x006007f0. scratch/scan.py over original/strat.exe prints their decorated
// export names, and every @n matches the argument bytes of the typedefs here:
// _SmackSoundUseDirectSound@4, _SmackWait@4, _SmackOpen@12, _SmackUseMMX@4, _SmackDoFrame@4,
// _SmackNextFrame@4, _SmackToBufferRect@8, _SmackClose@4, _SmackToBuffer@28. In the exe build
// the imports are called by name through hand extern "C" __stdcall prototypes (no MinGW
// library declares them and libsmackw32.a does not exist: M126a's proposal is a dlltool
// import lib over game/smackw32.dll with exactly these nine names, landed by HC8). Until
// then these nine undefined references at the exe link are expected.
#ifdef STRAT_STANDALONE
extern "C" {
void __stdcall SmackDoFrame(void *);
void __stdcall SmackNextFrame(void *);
int __stdcall SmackToBufferRect(void *, uint32_t);
void __stdcall SmackToBuffer(void *, uint32_t, uint32_t, uint32_t, uint32_t, void *, uint32_t);
void __stdcall SmackSoundUseDirectSound(void *);
void __stdcall SmackUseMMX(int);
void *__stdcall SmackOpen(const char *, uint32_t, int);
int __stdcall SmackWait(void *);
void __stdcall SmackClose(void *);
}
// Self-referential macros: expansion stops at the second (painted) token, so each call
// binds to the extern prototype of the same name above.
#define SmackDoFrame               SmackDoFrame
#define SmackNextFrame             SmackNextFrame
#define SmackToBufferRect          SmackToBufferRect
#define SmackToBuffer              SmackToBuffer
#define SmackSoundUseDirectSound   SmackSoundUseDirectSound
#define SmackUseMMX                SmackUseMMX
#define SmackOpen                  SmackOpen
#define SmackWait                  SmackWait
#define SmackClose                 SmackClose
#else
typedef void (__stdcall *SmackDoFrameFn)(void *);
#define SmackDoFrame               RE_GLOBAL(SmackDoFrameFn, 0x006007e0)
typedef void (__stdcall *SmackNextFrameFn)(void *);
#define SmackNextFrame             RE_GLOBAL(SmackNextFrameFn, 0x006007e4)
typedef int (__stdcall *SmackToBufferRectFn)(void *, uint32_t);
#define SmackToBufferRect          RE_GLOBAL(SmackToBufferRectFn, 0x006007e8)
typedef void (__stdcall *SmackToBufferFn)(void *, uint32_t, uint32_t, uint32_t, uint32_t, void *, uint32_t);
#define SmackToBuffer              RE_GLOBAL(SmackToBufferFn, 0x006007f0)
#ifndef g_SmackWindows
// 0x005eff18 IS the array itself, not a pointer to one: the scan 0x0051d377-38b
// walks it in place (MOV EAX,0x5eff18; CMP dword [EAX],0 / JZ; ADD EAX,0x8;
// CMP EAX,0x5eff20; JL) and the slot store writes [ECX*8 + 0x5eff18] /
// [ECX*8 + 0x5eff1c] straight into it (0x0051d396/9e). RE_GLOBAL(SmackWindowSlot*)
// made this a load-and-dereference of the first slot's hWnd -> NULL deref.
#endif

// Import slots used by PlayMovieFile 0x0051d880 (CALL sites seen in its asm this session):
typedef void (__stdcall *SmackSoundUseDirectSoundFn)(void *);
#define SmackSoundUseDirectSound   RE_GLOBAL(SmackSoundUseDirectSoundFn, 0x006007d0) // 0051d8d0 PUSH 0 / 0051d8e3
typedef void (__stdcall *SmackUseMMXFn)(int);
#define SmackUseMMX                RE_GLOBAL(SmackUseMMXFn, 0x006007dc)             // 0051d8e9 PUSH 1
typedef void * (__stdcall *SmackOpenFn)(const char *, uint32_t, int);
#define SmackOpen                  RE_GLOBAL(SmackOpenFn, 0x006007d8)               // 0051d8f8 PUSH -1; 0051d8fa PUSH 0xfe000; 0051d900
typedef int (__stdcall *SmackWaitFn)(void *);
#define SmackWait                  RE_GLOBAL(SmackWaitFn, 0x006007d4)               // 0051d98a
typedef void (__stdcall *SmackCloseFn)(void *);
#define SmackClose                 RE_GLOBAL(SmackCloseFn, 0x006007ec)              // 0051d9ae
#endif
typedef DWORD (__stdcall *TimeGetTimeFn)(void);
#define imp_timeGetTime            timeGetTime             // 0051d9c5 (0051d9cf ADD EDI,0x3e8 = +1000 ms spin)
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
typedef BOOL (__stdcall *PeekMessageAFn)(LPMSG, HWND, UINT, UINT, UINT);
#define imp_PeekMessageA           PeekMessageA            // 0051d940 MOV EDI,[0x600724]; CALL EDI 0051d969
typedef BOOL (__stdcall *TranslateMessageFn)(const MSG *);
#define imp_TranslateMessage       TranslateMessage        // 0051d946; CALL EBX 0051d97b
typedef LRESULT (__stdcall *DispatchMessageAFn)(const MSG *);
#define imp_DispatchMessageA       DispatchMessageA        // 0051d94c; CALL EBP 0051d982

// Only the header fields PlayMovieFile reads (0051d91f MOV EDX,[EAX+4] width,
// 0051d92c MOV EDI,[EAX+8] height; SmackOpen's returned context, first dwords).
struct SmackVideoInfo {
    uint32_t flags;   // +0x00
    uint32_t width;   // +0x04
    uint32_t height;  // +0x08
};
static_assert(sizeof(SmackVideoInfo) == 0x0c, "SmackVideoInfo size");

// Player methods rebuilt further down in this file (forward declarations so the Init
// call sites at 0x0051d320's body and the Destructor can call them directly; each VA
// gets an RE_REPLACE_SIG hook so original code calling it lands here too).
IDirectDrawSurface *__attribute__((thiscall)) CSmackMoviePlayer_AcquirePrimarySurface(CSmackMoviePlayer *self);
int __attribute__((thiscall)) CSmackMoviePlayer_Cleanup(CSmackMoviePlayer *self, int restoreMode);
void __attribute__((thiscall)) CSmackMoviePlayer_UpdatePaletteFromSmack(CSmackMoviePlayer *self);
void __attribute__((thiscall)) CSmackMoviePlayer_RenderNextFrame(CSmackMoviePlayer *self, HWND hWnd);
void __attribute__((thiscall)) CSmackMoviePlayer_CoalesceDirtyRects(
    CSmackMoviePlayer *self, RECT *pOldRects, uint32_t numOldRects,
    RECT *pCurRects, uint32_t numCurRects, RECT **ppOutRects, uint32_t *pOutNumRects);

// PlayMovieFile's lost-surface retry (0051d9fc/da03, identical in both present passes):
// GetAttachedSurface(+0x30) of the primary; while DDERR_SURFACELOST:
// Restore(+0x6c) != DD_OK -> out-surface = 0 and stop; else SetPalette(+0x7c),
// UpdatePaletteFromSmack if pSmack, then GetAttachedSurface again. Returns 0 on failure.
// (Original writes caps and the out pointer into overlapping stack slots, 0051d9e4-0051d9ed;
// that is a compiler artifact: caps.dwCaps=4=DDSCAPS_BACKBUFFER, out = caps+4.)
static IDirectDrawSurface *smack_GetAttachedBackBuffer(CSmackMoviePlayer *self)
{
    DDSCAPS caps;
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    IDirectDrawSurface *attached = NULL;
    HRESULT hr = self->pPrimary->GetAttachedSurface(&caps, &attached);   // vtable +0x30
    while (hr == DDERR_SURFACELOST) {
        if (self->pPrimary->Restore() != DD_OK) {
            return NULL;
        }
        self->pPrimary->SetPalette(self->pPalette);
        if (self->pSmack) {
            CSmackMoviePlayer_UpdatePaletteFromSmack(self);
        }
        hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    }
    return (hr == DD_OK) ? attached : NULL;
}

// ---------------------------------------------------------------- loading-bar helpers

// 0x0051ce50: __stdcall(RECT *, DWORD), RET 0x8.
// Zeroes a 0x64-byte DDBLTFX (0051ce5b REP STOSD 0x19 dwords), sets dwSize (0051ce7c) and
// dwFillColor at +0x50 (0051ce6e), checks the rect (0051ce7a/ce8a JGE), then retries
// g_pBackBuffer_5fe230->Blt(rc, NULL, NULL, DDBLT_WAIT|DDBLT_COLORFILL, &fx) at vtable +0x14
// (0051cea4) up to 100 times, Sleep(8) (via IAT [0x00600570], 0051ceaf) between failures.
void __stdcall CLoadingProgressBar_FillSurfaceRect(RECT *rc, DWORD fillColor)
{
    DDBLTFX fx;
    memset(&fx, 0, sizeof(fx));
    fx.dwSize = sizeof(DDBLTFX);
    fx.dwFillColor = fillColor;

    if (rc->left >= rc->right || rc->top >= rc->bottom) {
        return;
    }

    IDirectDrawSurface *surf = (IDirectDrawSurface *)g_pBackBuffer_5fe230; // globals.h view is IDirectDrawSurface3*
    int retries = 100;
    do {
        HRESULT hr = surf->Blt(rc, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        if (hr == DD_OK) {
            return;
        }
        imp_Sleep(8);
        if (hr == DD_OK) {
            return;
        }
        retries--;
    } while (retries > 0);
}
RE_REPLACE_SIG(0x0051ce50, CLoadingProgressBar_FillSurfaceRect, "src/game/smack_player.cpp", "83ec64538b");

// 0x0051ced0: __fastcall(ECX = 0x00RRGGBB), RET 0. Paletted: fastcall call to
// FindClosestPaletteIndexRGB (sky.cpp, 0x004d67e0) with CL = (uint8_t)rgb (low byte, blue),
// DL = green (0051cee1 MOV DL,CH), b on stack = low byte of rgb>>16 (0051cee3 MOV [ESP+4],AL
// then PUSH EAX at 0051cee9) -> r=blue, g=green, b=red; MOVSX EAX,AL (0051cef3).
// 0x00574ae4 == 0x7e0: 16-bit 5-6-5 pack (0051cf05..cf21), else 5-5-5 (0051cf26..cf41).
uint32_t __fastcall CLoadingProgressBar_ConvertRgbToSurfacePixel(uint32_t rgb)
{
    uint32_t r = rgb >> 16;
    uint32_t g = (rgb >> 8) & 0xFF;

    if (g_IsPalettizedMode) {
        return (uint32_t)(int32_t)(int8_t)FindClosestPaletteIndexRGB(
            (uint8_t)rgb, (uint8_t)g, (uint8_t)r);
    }

    if (g_GreenBitMask_574ae4 == 0x7E0) {
        return ((((rgb & 0xF8u) << 5) | (g & 0xFCu)) << 3) | ((r >> 3) & 0x1Fu);
    }
    return ((((rgb & 0xF8u) << 5) | (g & 0xF8u)) << 2) | ((r >> 3) & 0x1Fu);
}
RE_REPLACE_SIG(0x0051ced0, CLoadingProgressBar_ConvertRgbToSurfacePixel, "src/game/smack_player.cpp", "51568b3568");

// 0x0051cf50: __stdcall(dest, destRect, src, srcRect, flags, fx), RET 0x18.
// dest->Blt at vtable +0x14 retried up to 100 times with Sleep(8) (imp_Sleep) between
// failures; result BOOL (hr == DD_OK).
BOOL __stdcall CLoadingProgressBar_SafeBltWithRetry(
    IDirectDrawSurface *dest, LPRECT destRect,
    IDirectDrawSurface *src, LPRECT srcRect,
    DWORD flags, LPDDBLTFX fx)
{
    int retries = 100;
    HRESULT hr;
    do {
        hr = dest->Blt(destRect, src, srcRect, flags, fx);
        if (hr == DD_OK) {
            break;
        }
        imp_Sleep(8);
        if (hr == DD_OK) {
            break;
        }
        retries--;
    } while (retries > 0);
    return (hr == DD_OK);
}
RE_REPLACE_SIG(0x0051cf50, CLoadingProgressBar_SafeBltWithRetry, "src/game/smack_player.cpp", "51538b5c24");

// ---------------------------------------------------------------- player init / blit

#ifdef STRAT_STANDALONE
// 128-fix-12b: the subclassed Smack window procedure, LAB_0051e160 (0x0051e160..0x0051e3c5),
// installed at SetWindowLongA(GWL_WNDPROC) 0x0051d393 (InitDisplayAndSurfaces below). It is a
// mid-block LAB_ (not in functions.tsv), so check_hooks rule (a) forbids RE_REPLACE: the proxy
// build keeps RE_FUNC into the 1998 code, standalone gets this rebuild. __stdcall 4 args,
// RET 0x10 at every exit (SUB ESP,0x50 + 4 pushes, slots E+4/E+8/E+C/E+10 = hwnd/msg/wParam/lParam).
// IAT slots verified this session with scratch/scan.py over original/strat.exe:
//   [0x0060077c]=DefWindowProcA, [0x00600710]=BeginPaint, [0x00600708]=EndPaint,
//   [0x00600744]=CallWindowProcA.
// The status constant 0x887601c2 is DDERR_SURFACELOST (this file:406/560, d3dapp.cpp:9943).
// Surface/palette calls go through RAW vtable byte offsets exactly as the ff5x/ff15 sites do
// (this file's ddVtbl[0x54/4] idiom, line 344); slot identities beyond the byte offsets are
// only inferred (the +0x6c/+0x7c pair matches the "Restore / SetPalette" note at line 406).
typedef uint32_t (__attribute__((stdcall)) *SmkSurf30Fn)(void *, uint32_t *, uint32_t *); // +0x30
typedef void     (__attribute__((stdcall)) *SmkSurf7cFn)(void *, void *);                 // +0x7c
typedef uint32_t (__attribute__((stdcall)) *SmkSurf6cFn)(void *);                         // +0x6c
typedef uint32_t (__attribute__((stdcall)) *SmkSurf60Fn)(void *);                         // +0x60
typedef uint32_t (__attribute__((stdcall)) *SmkSurf1cFn)(void *, int32_t, int32_t, void *, RECT *, uint32_t); // +0x1c
typedef void     (__attribute__((stdcall)) *SmkSurf2cFn)(void *, uint32_t, uint32_t);     // +0x2c
typedef void     (__attribute__((stdcall)) *SmkPal18Fn)(void *, uint32_t, uint32_t, uint32_t, PALETTEENTRY *); // +0x18
#define SMK_VT(obj, off, type) ((type)(*(void ***)((void *)(obj))))[(off) / 4]
static LRESULT __stdcall SmackWindowProc_0051e160(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // 0051e163-81: player = ([0x5eff1c]) if ([0x5eff18] == hwnd) else 0 (SETNZ/DEC/AND).
    CSmackMoviePlayer *pl =
        (g_SmackWindows[0].hWnd == hwnd) ? g_SmackWindows[0].player : NULL;
    if (pl == NULL) {                                       // 0051e183 JNZ 0051e1a5 else path
        return DefWindowProcA(hwnd, msg, wParam, lParam);   // 0051e191-1a2 (RET 0x10)
    }
    if (msg == 0x14)                                        // WM_ERASEBKGND: 0051e1b9 JZ
        return 1;                                           // 0051e337 MOV EAX,1 / RET 0x10
    if (msg < 0x14) {
        if (msg != 0xf) {                                   // WM_PAINT only; 0051e1c2 JNZ
            return CallWindowProcA((WNDPROC)(UINT_PTR)pl->origWndProc,  // 0051e3a9-1c5
                                   hwnd, msg, wParam, lParam);
        }
        PAINTSTRUCT ps;                                     // LEA ECX,[ESP+0x20] 0051e1c8 (never read)
        BeginPaint(hwnd, &ps);                              // 0051e1ce CALL [0x00600710]
        EndPaint(hwnd, &ps);                                // 0051e1da CALL [0x00600708] (immediately:
                                                            // only validates the update region)
        if (pl->frameRendered != 0) {                       // 0051e1e0 TEST [ESI+0x49c] / JZ 0051e384
            uint32_t a4 = *(const uint32_t *)((char *)pl->pSmack + 0x4); // [[ESI+8]+4] 0051e1f9 ->
                                                            // cell E+0x10 at 0051e202 (MOV [ESP+0x70]);
                                                            // read at 0051e2c1 as rc.right (F9a audit
                                                            // A985h fix: the store is NOT dead)
            uint32_t a8 = *(const uint32_t *)((char *)pl->pSmack + 0x8); // [[ESI+8]+8] 0051e1fc ->
                                                            // cell E+0x4 at 0051e20a; read at
                                                            // 0051e2ad as rc.bottom (0051e2c5)
            uint32_t out1 = msg;                            // cell E+8 = the msg argument cell itself
                                                            // (msg == 0xf on this path): the surface
                                                            // OUT, read at 0051e2a1 [ESP+0x68]
            uint32_t out2 = 4;                              // cell E+0xC (wParam arg cell), seeded 4
                                                            // at 0x0051e1f1 (MOV [ESP+0x6c],4)
            // Push order 0x0051e210 (LEA E+8) / 0x0051e211 (LEA E+0xC after the first PUSH) /
            // 0x0051e216 (PUSH EAX = pPrimary, [ESI+0x24]): stdcall args are
            // (pPrimary, &out2, &out1) - F9a audit A985h fix, the pointers were swapped.
            uint32_t st = SMK_VT(pl->pPrimary, 0x30, SmkSurf30Fn)(pl->pPrimary, &out2, &out1);
            if (st == 0x887601c2u) {                        // 0051e21f JNZ -> 0051e29d gate
                for (;;) {                                  // 0051e221 loop
                    st = SMK_VT(pl->pPrimary, 0x6c, SmkSurf6cFn)(pl->pPrimary);
                    if (st != 0) break;                     // 0051e22c JNZ -> gate (EDI=0 via EAX)
                    SMK_VT(pl->pPrimary, 0x7c, SmkSurf7cFn)(pl->pPrimary, pl->pPalette); // 0051e238
                    if (pl->pSmack != NULL) {               // 0051e23e JZ 0051e283
                        const uint8_t *src = (const uint8_t *)pl->pSmack + 0x8a; // 0051e242
                        for (int i = 0; i < 0xec; ++i) {    // 0051e252-68: 3 bytes/entry ->
                            PALETTEENTRY *e = &pl->palEntries[10 + i]; // palEntries[10..245],
                            e->peRed   = *src++;            // peFlags untouched (0xc4+4i..)
                            e->peGreen = *src++;
                            e->peBlue  = *src++;
                        }
                        SMK_VT(pl->pPalette, 0x18, SmkPal18Fn)(pl->pPalette, 0, 0, 0x100,
                                                               pl->palEntries);   // 0051e26a-80
                    }
                    st = SMK_VT(pl->pPrimary, 0x30, SmkSurf30Fn)(pl->pPrimary, &out2, &out1); // 0051e286..93: identical PUSH order (E+8, E+0xC, EAX) = (pPrimary, &out2, &out1)
                    if (st != 0x887601c2u) break;           // 0051e29b JZ 0051e221
                }
            }
            // 0051e29d-2ab: frame surface = (st == 0) ? out1 : NULL.
            void *surf = (st == 0) ? (void *)(uintptr_t)out1 : NULL;
            if (surf != NULL) {
                RECT rc = { 0, 0, (LONG)a4, (LONG)a8 };     // 0051e2b9..cc (cell E-0x50..): left 0, top 0, right = [ESP+0x70] = pSmack+4 (0051e2c1/2cc), bottom = [ESP+0x64] = pSmack+8 (0051e2ad/2c5) - F9a audit A985h fix
                if (SMK_VT(surf, 0x1c, SmkSurf1cFn)(surf, pl->xOffset, pl->yOffset,
                                                    pl->pBack, &rc, 0x10) == 0x887601c2u) {
                    for (;;) {                              // 0051e2e7
                        if (SMK_VT(pl->pBack, 0x60, SmkSurf60Fn)(pl->pBack) != 0x887601c2u)
                            break;
                        if (SMK_VT(pl->pBack, 0x6c, SmkSurf6cFn)(pl->pBack) != 0)
                            break;
                        if (SMK_VT(surf, 0x1c, SmkSurf1cFn)(surf, pl->xOffset, pl->yOffset,
                                                            pl->pBack, &rc, 0x10) != 0x887601c2u)
                            break;
                    }
                }
            }
            SMK_VT(pl->pPrimary, 0x2c, SmkSurf2cFn)(pl->pPrimary, 0, 1); // 0051e31e-28
        }
        return 0;                                           // 0051e32b XOR EAX / RET 0x10
    }
    // msg > 0x14: 0051e346-5b chain (msg-0x102; -0x20d; -2) -> 0x102 / 0x30f / 0x311.
    switch (msg) {
    case 0x102: {                                           // WM_CHAR -> 0051e390
        uint32_t key = (uint32_t)wParam;
        if (key == 0x20 || key == 0x1b || key == 0xd)       // space / ESC / enter (0051e390-39d)
            pl->userInterrupted = 1;                        // 0051e39f MOV [ESI+0x4a4],1
        break;                                              // always -> CallWindowProcA
    }
    case 0x311:                                             // 0051e35b JZ-fall 0051e35d
        if ((uintptr_t)wParam == (uintptr_t)hwnd)
            return 0;                                       // 0051e363-36c XOR EAX / RET 0x10
        /* fall through */                                  // -> 0051e36f
    case 0x30f:                                             // 0051e356 JZ 0051e36f
        if (pl->pPalette != NULL && pl->pPrimary != NULL)   // 0051e372/0051e37b
            SMK_VT(pl->pPrimary, 0x7c, SmkSurf7cFn)(pl->pPrimary, pl->pPalette); // 0051e381
        return 0;                                           // 0051e384-8d
    default:
        break;
    }
    return CallWindowProcA((WNDPROC)(UINT_PTR)pl->origWndProc,   // 0051e3a9-1c5
                           hwnd, msg, wParam, lParam);
}
#define kSmackWndProcLong_0051e160 ((LONG)(UINT_PTR)&SmackWindowProc_0051e160)
#else
#define kSmackWndProcLong_0051e160 RE_FUNC(LONG, 0x0051e160)
#endif

void __attribute__((thiscall)) CSmackMoviePlayer_BltOffscreenRectToPrimary(
    CSmackMoviePlayer *self, int x, int y, int width, int height);
int __attribute__((thiscall)) CSmackMoviePlayer_Cleanup(CSmackMoviePlayer *self, int restoreMode);

// 0x0051d320: __thiscall(ECX=self, +4 HWND, +8 IDirectDraw2*, +C width, +10 height), RET 0x10.
int __attribute__((thiscall)) CSmackMoviePlayer_InitDisplayAndSurfaces(
    CSmackMoviePlayer *self, HWND hWnd, IDirectDraw2 *pDD, int width, int height)
{
    // 0x0051d320..0x0051d348: field init and window/DD pointers
    self->pBack = NULL;        // 0051d326 MOV [ECX+0x28],0
    self->pPrimary = NULL;     // 0051d32d (+0x24)
    self->pPalette = NULL;     // 0051d334 (+0x2c)
    self->yOffset = 0;         // (+0x20)
    self->xOffset = 0;         // (+0x1c)
    self->hWnd = hWnd;
    self->pDD = pDD;

    // 0x0051d34b..0x0051d352
    ShowCursor(FALSE);
    SetCursor(NULL);

    // 0x0051d358..0x0051d3b1: subclass the window once; the scan loop checks ONLY the slot at
    // 0x005eff18 = g_SmackWindows (Ghidra: piVar=&0x005eff18, piVar+=8, while (int)piVar < 0x005eff20).
    if (self->isSubclassed == 0) {
        LONG prevWndProc = GetWindowLongA(self->hWnd, GWL_WNDPROC); // -4
        self->origWndProc = prevWndProc;
        if (prevWndProc != 0) {
            for (int i = 0; i < 1; ++i) {
                if (g_SmackWindows[i].hWnd == NULL) {
                    g_SmackWindows[i].hWnd = self->hWnd;
                    g_SmackWindows[i].player = self;
                    // 0051d393 SetWindowLongA(hwnd, GWL_WNDPROC, 0x0051e160)
                    LONG res = SetWindowLongA(self->hWnd, GWL_WNDPROC, kSmackWndProcLong_0051e160);
                    self->isSubclassed = (res != 0) ? 1 : 0;
                    break;
                }
            }
        }
    }

    // 0x0051d3b7..0x0051d3df: raw slot call, IDirectDraw vtbl +0x54, three args pushed
    // (the original does NOT call the 5-arg IDirectDraw2::SetDisplayMode form).
    typedef HRESULT (__stdcall *DDSetDisplayMode3Fn)(IDirectDraw2 *, DWORD, DWORD, DWORD);
    void **ddVtbl = *(void ***)self->pDD;
    if (((DDSetDisplayMode3Fn)ddVtbl[0x54 / 4])(self->pDD, width, height, 8) != DD_OK) {
        if (!Config_Strict1998()) {
            // Undo WndProc subclass before returning 0; otherwise Cleanup skips it (isCleanedUp==1)
            // and the caller frees self while g_SmackWindows[0].player still dangles.
            self->isCleanedUp = 0;
            CSmackMoviePlayer_Cleanup(self, 0);
        }
        return 0;
    }

    // 0x0051d3e2..0x0051d409: flags PUSH 0x2 = SWP_NOMOVE (0051d3e4)
    self->isCleanedUp = 0;     // 0051d3e2 MOV [ECX+0x4a8],0
    SetWindowPos(self->hWnd, NULL, 0, 0, width, height, SWP_NOMOVE);
    SetRect(&self->rcDest, 0, 0, width, height);

    // 0x0051d40f..0x0051d46d: system palette, peFlags: 0..9 = 0, 10..245 = PC_NOCOLLAPSE(4),
    // 246..255 = 0 (three byte-stride-4 loops at +0x9f/+0xc7/+0x477).
    HDC hdc = GetDC(self->hWnd);
    GetSystemPaletteEntries(hdc, 0, 256, self->palEntries);
    for (int i = 0; i < 10; ++i) {
        self->palEntries[i].peFlags = 0;
    }
    for (int i = 10; i < 246; ++i) {
        self->palEntries[i].peFlags = PC_NOCOLLAPSE;
    }
    for (int i = 246; i < 256; ++i) {
        self->palEntries[i].peFlags = 0;
    }
    ReleaseDC(self->hWnd, hdc);

    // 0x0051d473..0x0051d498: IDirectDraw2 vtbl +0x14 CreatePalette(DDPCAPS_8BIT, ...)
    if (self->pDD->CreatePalette(DDPCAPS_8BIT, self->palEntries, &self->pPalette, NULL) != DD_OK) {
        if (!Config_Strict1998()) CSmackMoviePlayer_Cleanup(self, 1);
        return 0;
    }

    // 0x0051d49b..0x0051d4e1: complex flipping primary with 1 backbuffer; ddsd zero-filled
    // 0x1b dwords (0051d49f), dwSize=0x6c, dwFlags=0x21, backbuffer count 1 at +0x14,
    // caps 0x218 at ddsCaps+0x68; CreateSurface at vtbl +0x18.
    memset(&self->ddsd, 0, sizeof(DDSURFACEDESC));
    self->ddsd.dwSize = sizeof(DDSURFACEDESC);
    self->ddsd.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    self->ddsd.dwBackBufferCount = 1;
    self->ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    if (self->pDD->CreateSurface(&self->ddsd, &self->pPrimary, NULL) != DD_OK) {
        if (!Config_Strict1998()) CSmackMoviePlayer_Cleanup(self, 1);
        return 0;
    }

    // 0x0051d4e4..0x0051d4ee: primary->SetPalette at vtbl +0x7c
    self->pPrimary->SetPalette(self->pPalette);

    // 0x0051d4f1..0x0051d55f: offscreen surface: caps 0x4040
    // (DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY) first (0051d525
    // `MOV dword ptr [ESI + 0x98],0x4040`), on failure retry with 0x840
    // (DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY, 0051d540
    // `MOV dword ptr [ESI + 0x98],0x840`) and CreateSurface vtbl +0x18 again (0051d54f).
    memset(&self->ddsd, 0, sizeof(DDSURFACEDESC));
    self->ddsd.dwSize = sizeof(DDSURFACEDESC);
    self->ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH;
    self->ddsd.dwWidth = width;
    self->ddsd.dwHeight = height;
    self->ddsd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;
    if (self->pDD->CreateSurface(&self->ddsd, &self->pBack, NULL) != DD_OK) {
        self->ddsd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
        if (self->pDD->CreateSurface(&self->ddsd, &self->pBack, NULL) != DD_OK) {
            return 0;
        }
    }

    // 0x0051d562..0x0051d648 pass 1: GetAttachedSurface(BACKBUFFER=4) at vtbl +0x30, retry on
    // DDERR_SURFACELOST (0x887601c2) via Restore +0x6c, SetPalette +0x7c and palette update
    // 0x0051dd90 when pSmack set; then pBack->Blt fill, blit 0x0051d740, Flip(NULL, 1) at +0x2c.
    DDSCAPS caps;
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    IDirectDrawSurface *attached;
    HRESULT hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    while (hr == DDERR_SURFACELOST) {
        if (self->pPrimary->Restore() != DD_OK) {
            attached = NULL;
            break;
        }
        self->pPrimary->SetPalette(self->pPalette);
        if (self->pSmack) {
            CSmackMoviePlayer_UpdatePaletteFromSmack(self);
        }
        hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    }
    if (hr != DD_OK) {
        attached = NULL;
    }

    DDBLTFX fx;
    if (attached) {
        // 0x0051d5ff: DDBLTFX on stack; the original writes ONLY dwSize (0x64) and
        // dwFillColor (0) - no zeroing of the rest.
        fx.dwSize = sizeof(DDBLTFX);
        fx.dwFillColor = 0;
        self->pBack->Blt(&self->rcDest, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        int h = self->rcDest.bottom - self->rcDest.top - (self->yOffset << 1);
        int w = self->rcDest.right - (self->xOffset << 1) - self->rcDest.left;
        CSmackMoviePlayer_BltOffscreenRectToPrimary(self, 0, 0, w, h);
        self->pPrimary->Flip(NULL, DDFLIP_WAIT);
    }

    // 0x0051d64b..0x0051d71d pass 2: same acquire/fill/blit without the flip.
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    while (hr == DDERR_SURFACELOST) {
        if (self->pPrimary->Restore() != DD_OK) {
            attached = NULL;
            break;
        }
        self->pPrimary->SetPalette(self->pPalette);
        if (self->pSmack) {
            CSmackMoviePlayer_UpdatePaletteFromSmack(self);
        }
        hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    }
    if (hr != DD_OK) {
        attached = NULL;
    }

    if (attached) {
        fx.dwSize = sizeof(DDBLTFX);
        fx.dwFillColor = 0;
        self->pBack->Blt(&self->rcDest, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        int h = self->rcDest.bottom - self->rcDest.top - (self->yOffset << 1);
        int w = self->rcDest.right - (self->xOffset << 1) - self->rcDest.left;
        CSmackMoviePlayer_BltOffscreenRectToPrimary(self, 0, 0, w, h);
    }

    // 0x0051d722..0x0051d739
    Sleep(2000);
    return 1;
}
RE_REPLACE_SIG(0x0051d320, CSmackMoviePlayer_InitDisplayAndSurfaces, "src/game/smack_player.cpp", "83ec648b44");

// 0x0051d740: __thiscall(ECX=self, +4 x, +8 y, +C width, +10 height), RET 0x10.
// GetAttachedSurface(+0x30) retry loop as in Init, but on DDERR_SURFACELOST the palette
// update is INLINED (0051d785..0051d7cd): 236 (0xec) RGB triples from (uint8_t*)pSmack+0x8a
// into palEntries[10..245] (writes +0xc4/-1/+1 around the peGreen cursor), then
// pPalette->SetEntries(0, 0, 0x100, palEntries) at vtbl +0x18 - NOT a call to 0x0051dd90.
// Then attached->BltFast(xOff+x, yOff+y, pBack, &srcRect, DDBLTFAST_WAIT) at vtbl +0x1c;
// on DDERR_SURFACELOST: pBack->IsLost (+0x60) must STILL be DDERR_SURFACELOST (else exit),
// then pBack->Restore (+0x6c) must succeed (else exit), else retry BltFast (0051d848..).
void __attribute__((thiscall)) CSmackMoviePlayer_BltOffscreenRectToPrimary(
    CSmackMoviePlayer *self, int x, int y, int width, int height)
{
    DDSCAPS caps;
    IDirectDrawSurface *attached;
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    HRESULT hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    while (hr == DDERR_SURFACELOST) {
        if (self->pPrimary->Restore() != DD_OK) {
            attached = NULL;
            break;
        }
        self->pPrimary->SetPalette(self->pPalette);
        if (self->pSmack) {
            const uint8_t *src = (const uint8_t *)self->pSmack + 0x8a;
            uint8_t *dst = &self->palEntries[10].peGreen;   // 0051d79a LEA -> +0xc5
            int count = 0xec;
            do {
                dst[-1] = *src++;
                dst += 4;
                dst[-4] = *src++;
                dst[-3] = *src++;
            } while (--count != 0);
            self->pPalette->SetEntries(0, 0, 256, self->palEntries);
        }
        hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    }
    if (hr != DD_OK) {
        attached = NULL;
    }

    if (attached) {
        RECT srcRect;
        int dstX = self->xOffset + x;
        srcRect.left = x;
        srcRect.right = x + width;
        srcRect.bottom = y + height;
        int dstY = self->yOffset + y;
        srcRect.top = y;

        HRESULT bltHr = attached->BltFast(dstX, dstY, self->pBack, &srcRect, DDBLTFAST_WAIT);
        while (bltHr == DDERR_SURFACELOST) {
            if (self->pBack->IsLost() != DDERR_SURFACELOST) {
                break;
            }
            if (self->pBack->Restore() != DD_OK) {
                break;
            }
            bltHr = attached->BltFast(dstX, dstY, self->pBack, &srcRect, DDBLTFAST_WAIT);
        }
    }
}
RE_REPLACE_SIG(0x0051d740, CSmackMoviePlayer_BltOffscreenRectToPrimary, "src/game/smack_player.cpp", "83ec185355");

// ---------------------------------------------------------------- ctor / dtor

// 0x0051d2f0: __thiscall(ECX=self), RET 0. EAX=ECX; MOV [EAX+4],0; [EAX] = 0;
// [EAX+0x4b0]=0; [EAX+0x4a8]=1 (Ghidra: XOR ECX then 4 stores).
CSmackMoviePlayer * __attribute__((thiscall)) CSmackMoviePlayer_Constructor(CSmackMoviePlayer *self)
{
    self->pDD = NULL;
    self->hWnd = NULL;
    self->isSubclassed = 0;
    self->isCleanedUp = 1;
    return self;
}
RE_REPLACE_SIG(0x0051d2f0, CSmackMoviePlayer_Constructor, "src/game/smack_player.cpp", "8bc133c989");

// 0x0051d310: __thiscall(ECX=self), RET 0. PUSH 1; CALL 0x0051dcd0; RET.
void __attribute__((thiscall)) CSmackMoviePlayer_Destructor(CSmackMoviePlayer *self)
{
    CSmackMoviePlayer_Cleanup(self, 1);
}
RE_REPLACE_SIG(0x0051d310, CSmackMoviePlayer_Destructor, "src/game/smack_player.cpp", "6a01e8b909");

// ---------------------------------------------------------------- I58 chunk 2 (P110c/P110d/P110e)

// 0x0051dc10: __thiscall(ECX=self), RET 0 (0051dcbf ADD ESP,8 before RET). Gets the backbuffer
// attached to pPrimary: GetAttachedSurface vtable +0x30 (0051dc2f) with caps.dwCaps = 4 =
// DDSCAPS_BACKBUFFER (0051dc23). On DDERR_SURFACELOST (CMP 0x887601c2, 0051dc32): primary
// Restore vtable +0x6c (0051dc3f; TEST/JNZ 0051dc42 -> failure path returns NULL), primary
// SetPalette(pPalette) +0x7c (0051dc50), then if pSmack != 0 an INLINED palette copy from
// pSmack+0x8a (ADD EAX,0x8a 0051dc5a) into palEntries[10..245] with dst cursor ECX = self+0xc5
// (0051dc5f), 0xec iterations writing [ECX-1],[ECX-4],[ECX-3] and ECX+=4 (0051dc6a..80), then
// pPalette->SetEntries(0,0,256,self+0x9c) vtable +0x18 (0051dc98); retry GetAttachedSurface and
// re-enter the loop while still LOST (JZ 0051dc39, 0051dcb3). Returns the attached surface on
// DD_OK (MOV EAX,[ESP+0xc] 0051dcb9), NULL otherwise (XOR EAX 0051dcc4).
IDirectDrawSurface *__attribute__((thiscall)) CSmackMoviePlayer_AcquirePrimarySurface(CSmackMoviePlayer *self)
{
    DDSCAPS caps;
    IDirectDrawSurface *attached;
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    HRESULT hr = self->pPrimary->GetAttachedSurface(&caps, &attached);

    while (hr == DDERR_SURFACELOST) {
        if (self->pPrimary->Restore() != DD_OK) {
            return NULL;
        }
        self->pPrimary->SetPalette(self->pPalette);
        if (self->pSmack) {
            const uint8_t *smkPal = (const uint8_t *)self->pSmack + 0x8a;
            uint8_t *dst = (uint8_t *)self + 0xc5; // &palEntries[10].peGreen
            for (int i = 0xec; i != 0; --i) {
                dst[-1] = smkPal[0];
                dst += 4;
                dst[-4] = smkPal[1];
                dst[-3] = smkPal[2];
                smkPal += 3;
            }
            self->pPalette->SetEntries(0, 0, 256, self->palEntries);
        }
        hr = self->pPrimary->GetAttachedSurface(&caps, &attached);
    }

    if (hr != DD_OK) {
        return NULL;
    }
    return attached;
}
RE_REPLACE_SIG(0x0051dc10, CSmackMoviePlayer_AcquirePrimarySurface, "src/game/smack_player.cpp", "83ec08568b");

// 0x0051dcd0: __thiscall(ECX=self, stack arg restoreMode), RET 0x4 (0051dd85). Release
// pBack/pPalette/pPrimary (IUnknown Release vtable +0x8 at 0051dcf0/dd00/dd10, field zeroed
// after each), IDirectDraw2 RestoreDisplayMode vtable +0x4c (0051dd26) only when pDD != 0 AND
// restoreMode != 0 (CMP [ESP+0x10] at 0051dd1d), restore the subclassed wndproc with
// SetWindowLongA(hWnd, GWL_WNDPROC, [self+0x4ac]) via IAT [0x006006c0] (0051dd3f; PUSH -0x4 =
// GWL_WNDPROC, MinGW winuser.h:974), then scan the window->player table: EAX starts at
// 0x005eff18 (0051dd47), match EDI=[self] vs [EAX], on hit zero both dwords at ECX*8+0x5eff18
// and +0x5eff1c (0051dd5d/64), else ADD EAX,8 / INC ECX / CMP EAX,0x005eff20 / JL (0051dd50..59)
// -> exactly ONE slot is ever checked. ShowCursor(TRUE) unconditional (PUSH 1; CALL [0x00600734],
// 0051dd6d..), set [ESI+0x4a8]=1, return 1 (MOV EAX,1).
int __attribute__((thiscall)) CSmackMoviePlayer_Cleanup(CSmackMoviePlayer *self, int restoreMode)
{
    if (self->isCleanedUp != 0) {
        return 0;
    }

    if (self->pBack != NULL) {
        self->pBack->Release();
        self->pBack = NULL;
    }
    if (self->pPalette != NULL) {
        self->pPalette->Release();
        self->pPalette = NULL;
    }
    if (self->pPrimary != NULL) {
        self->pPrimary->Release();
        self->pPrimary = NULL;
    }
    if (self->pDD != NULL && restoreMode != 0) {
        self->pDD->RestoreDisplayMode();
    }

    HWND hWnd = self->hWnd;
    if (self->isSubclassed != 0) {
        imp_SetWindowLongA(hWnd, GWL_WNDPROC, self->origWndProc);
        int idx = 0;
        SmackWindowSlot *slot = &g_SmackWindows[0];
        do {
            if (hWnd == slot->hWnd) {
                g_SmackWindows[idx].hWnd = NULL;
                g_SmackWindows[idx].player = NULL;
                break;
            }
            ++slot;
            ++idx;
        } while (slot < &g_SmackWindows[1]);
    }

    imp_ShowCursor(TRUE);
    self->isCleanedUp = 1;
    return 1;
}
RE_REPLACE_SIG(0x0051dcd0, CSmackMoviePlayer_Cleanup, "src/game/smack_player.cpp", "53568bf133");

// 0x0051dd90: __thiscall(ECX=self), RET 0. No pSmack NULL check here (callers guard).
// Copies 0xec = 236 RGB triples from pSmack+0x8a (ADD EAX,0x8a, 0051dd99/9c) to
// palEntries[10..245] (dst EDX = self+0xc5, 0051dd9c; [EDX-1],+0x4,[EDX-4],[EDX-3] loop
// 0051dda7..ddbd), then pPalette->SetEntries(0, 0, 0x100, self+0x9c) at vtable +0x18
// (0051ddd5).
void __attribute__((thiscall)) CSmackMoviePlayer_UpdatePaletteFromSmack(CSmackMoviePlayer *self)
{
    const uint8_t *smkPal = (const uint8_t *)self->pSmack + 0x8a;
    uint8_t *dst = (uint8_t *)self + 0xc5; // &palEntries[10].peGreen
    for (int i = 0xec; i != 0; --i) {
        dst[-1] = smkPal[0];
        dst += 4;
        dst[-4] = smkPal[1];
        dst[-3] = smkPal[2];
        smkPal += 3;
    }
    self->pPalette->SetEntries(0, 0, 256, self->palEntries);
}
RE_REPLACE_SIG(0x0051dd90, CSmackMoviePlayer_UpdatePaletteFromSmack, "src/game/smack_player.cpp", "56578bf9be");

// ---------------------------------------------------------------- Smacker frame state

// Smack structure (smackw32.dll open-video handle) as used by the player code. Offsets seen
// in 0x0051dde0's asm: NewPalette +0x68 (0051ddfc), palette triples +0x8a (0051de03 ADD
// EAX,0x8a), Frames +0x0C and FrameIndex +0x374 (0051e122/25), dirty-rect x/y/w/h +0x380..
// +0x38c (0051dee2/def2/df08/df1b/df2e); Height +0x8 used for SmackToBuffer (0051de8f).
struct SmackHeader {
    uint32_t Flags;               // +0x00
    uint32_t Width;               // +0x04
    uint32_t Height;              // +0x08
    uint32_t Frames;              // +0x0C
    uint32_t FrameNum;            // +0x10
    uint32_t pad14[21];           // +0x14..+0x67
    uint32_t NewPalette;          // +0x68
    uint8_t  pad6c[30];           // +0x6C..+0x89
    uint8_t  Palette[236 * 3];    // +0x8A..+0x34D (236 RGB triplets)
    uint8_t  pad34e[38];          // +0x34E..+0x373
    uint32_t FrameIndex;          // +0x374
    uint8_t  pad378[8];           // +0x378..+0x37F
    int32_t  RectLeft;            // +0x380
    int32_t  RectTop;             // +0x384
    int32_t  RectWidth;           // +0x388
    int32_t  RectHeight;          // +0x38C
};
static_assert(sizeof(SmackHeader) == 0x390, "SmackHeader size");
static_assert(offsetof(SmackHeader, Height) == 0x08, "SmackHeader::Height");
static_assert(offsetof(SmackHeader, Frames) == 0x0c, "SmackHeader::Frames");
static_assert(offsetof(SmackHeader, NewPalette) == 0x68, "SmackHeader::NewPalette");
static_assert(offsetof(SmackHeader, Palette) == 0x8a, "SmackHeader::Palette");
static_assert(offsetof(SmackHeader, FrameIndex) == 0x374, "SmackHeader::FrameIndex");
static_assert(offsetof(SmackHeader, RectLeft) == 0x380, "SmackHeader::RectLeft");
static_assert(offsetof(SmackHeader, RectWidth) == 0x388, "SmackHeader::RectWidth");
static_assert(offsetof(SmackHeader, RectHeight) == 0x38c, "SmackHeader::RectHeight");
static_assert(offsetof(DDSURFACEDESC, lPitch) == 0x10, "ddsd lPitch (ddsd+0x10 = self+0x40, 0051de89)");
static_assert(offsetof(DDSURFACEDESC, lpSurface) == 0x24, "ddsd lpSurface (ddsd+0x24 = self+0x54, 0051deb2)");

// 0x0051dde0: __thiscall(ECX=self, stack arg hWnd), RET 0x4 (0051e152).
// GetFocus (IAT [0x00600748], 0051dde9) must equal hWnd, else return (0051ddf3 JNZ).
// If SmackHeader::NewPalette (+0x68) is set: inlined 0xec-triple copy from pSmack+0x8a to
// palEntries[10..245] + pPalette->SetEntries(0,0,0x100,palEntries) (0051de03..de41).
// pBack->Lock(NULL, &ddsd, DDLOCK_WAIT(1), NULL) at vtable +0x64 (0051de54, PUSH 1 at
// 0051de4c/de70); on DDERR_SURFACELOST: Restore +0x6c (fail -> skip decompress) and re-Lock,
// loop while still LOST (JZ 0051de5e, 0051de80). On DD_OK: SmackToBuffer(smk,0,0,ddsd.lPitch,
// smk->Height,ddsd.lpSurface,0) via [0x006007f0], SmackDoFrame [0x006007e0], frameRendered
// (+0x49c)=1, Unlock(ddsd.lpSurface) vtable +0x80 (0051deb2/dea6..dec0).
// Dirty rects: while SmackToBufferRect(smk,0) != 0 ([0x006007e8], 0051ded3/df3e) store
// (RectLeft,RectTop,RectWidth,RectHeight) into pOldRects (+0x34bc) and count in EBX.
// Coalesce via CALL 0x0051e3d0 (0051df6a) with (pOldRects,count,pCurRects,numRects,&out,&n).
// For each out rect (top of list to bottom): acquire primary's attached backbuffer exactly
// like 0x0051dc10 but INLINED (0051dfbe..e03a), then attached->BltFast(xOffset+left,
// yOffset+top, pBack, &srcRect, DDBLTFAST_WAIT=0x10) at vtable +0x1c (0051e097); retry while
// LOST only if pBack->IsLost()+0x60 == DDERR_SURFACELOST (JNZ 0051e0d9 breaks otherwise,
// 0051e0aa/af) and Restore()+0x6c succeeds. Then primary->Flip(NULL, DDFLIP_WAIT=1) +0x2c
// (0051e0f8). Swap pCurRects/pOldRects and numRects=rectCount (0051e0fd..e11c; the original
// reloads the count from a stack slot at 0051e0ec, which holds the current count on every
// path where rects were collected; we use the variable directly).
// If FrameIndex == Frames-1 (0051e122..2e): movieFinished (+0x4a0)=1 and return; else
// SmackNextFrame [0x006007e4] (0051e145).
void __attribute__((thiscall)) CSmackMoviePlayer_RenderNextFrame(CSmackMoviePlayer *self, HWND hWnd)
{
    if (imp_GetFocus() != hWnd) {
        return;
    }

    SmackHeader *smk = (SmackHeader *)self->pSmack;
    if (smk->NewPalette) {
        const uint8_t *smkPal = smk->Palette;
        PALETTEENTRY *dst = &self->palEntries[10];
        for (int i = 0; i < 236; ++i) {
            dst[i].peRed = smkPal[0];
            dst[i].peGreen = smkPal[1];
            dst[i].peBlue = smkPal[2];
            smkPal += 3;
        }
        self->pPalette->SetEntries(0, 0, 256, self->palEntries);
    }

    HRESULT hr = self->pBack->Lock(NULL, &self->ddsd, DDLOCK_WAIT, NULL);
    while (hr == DDERR_SURFACELOST) {
        if (self->pBack->Restore() != DD_OK) {
            break;
        }
        hr = self->pBack->Lock(NULL, &self->ddsd, DDLOCK_WAIT, NULL);
    }

    if (hr == DD_OK) {
        smk = (SmackHeader *)self->pSmack;
        SmackToBuffer(smk, 0, 0, (uint32_t)self->ddsd.lPitch, smk->Height, self->ddsd.lpSurface, 0);
        SmackDoFrame(self->pSmack);
        self->frameRendered = 1;
        self->pBack->Unlock(self->ddsd.lpSurface);
    }

    uint32_t rectCount = 0;
    if (SmackToBufferRect(self->pSmack, 0)) {
        uint32_t idx = 0;
        do {
            smk = (SmackHeader *)self->pSmack;
            if (smk->RectWidth != 0) {
                rectCount++;
                self->pOldRects[idx].left = smk->RectLeft;
                self->pOldRects[idx].top = smk->RectTop;
                self->pOldRects[idx].right = smk->RectWidth;
                self->pOldRects[idx].bottom = smk->RectHeight;
                idx++;
            }
        } while (SmackToBufferRect(self->pSmack, 0));
    }

    RECT *outRects;
    uint32_t outCount;
    CSmackMoviePlayer_CoalesceDirtyRects(
        self, self->pOldRects, rectCount, self->pCurRects, self->numRects, &outRects, &outCount);

    while (outCount != 0) {
        outCount--;
        RECT *r = &outRects[outCount];
        int32_t rh = r->bottom;
        int32_t rw = r->right;
        int32_t rx = r->left;
        int32_t ry = r->top;

        DDSCAPS caps;
        caps.dwCaps = DDSCAPS_BACKBUFFER;
        IDirectDrawSurface *attached;
        HRESULT ghr = self->pPrimary->GetAttachedSurface(&caps, &attached);
        while (ghr == DDERR_SURFACELOST) {
            if (self->pPrimary->Restore() != DD_OK) {
                ghr = -1;
                break;
            }
            self->pPrimary->SetPalette(self->pPalette);
            if (self->pSmack) {
                const uint8_t *smkPal = (const uint8_t *)self->pSmack + 0x8a;
                PALETTEENTRY *dst = &self->palEntries[10];
                for (int i = 0; i < 236; ++i) {
                    dst[i].peRed = smkPal[0];
                    dst[i].peGreen = smkPal[1];
                    dst[i].peBlue = smkPal[2];
                    smkPal += 3;
                }
                self->pPalette->SetEntries(0, 0, 256, self->palEntries);
            }
            ghr = self->pPrimary->GetAttachedSurface(&caps, &attached);
        }
        IDirectDrawSurface *target = (ghr == DD_OK) ? attached : NULL;

        if (target) {
            RECT src;
            src.left = rx;
            src.top = ry;
            src.right = rx + rw;
            src.bottom = ry + rh;

            int32_t dstX = self->xOffset + rx;
            int32_t dstY = self->yOffset + ry;

            HRESULT bhr = target->BltFast((DWORD)dstX, (DWORD)dstY, self->pBack, &src, DDBLTFAST_WAIT);
            while (bhr == DDERR_SURFACELOST) {
                if (self->pBack->IsLost() != DDERR_SURFACELOST) {
                    break;
                }
                if (self->pBack->Restore() != DD_OK) {
                    break;
                }
                bhr = target->BltFast((DWORD)dstX, (DWORD)dstY, self->pBack, &src, DDBLTFAST_WAIT);
            }
        }
    }

    self->pPrimary->Flip(NULL, DDFLIP_WAIT);

    RECT *cur = self->pCurRects;
    RECT *old = self->pOldRects;
    self->pOldRects = cur;
    self->pCurRects = old;
    self->numRects = rectCount;

    smk = (SmackHeader *)self->pSmack;
    if (smk->FrameIndex == smk->Frames - 1) {
        self->movieFinished = 1;
        return;
    }

    SmackNextFrame(smk);
}
RE_REPLACE_SIG(0x0051dde0, CSmackMoviePlayer_RenderNextFrame, "src/game/smack_player.cpp", "83ec305355");

// 0x0051e3d0: __thiscall(ECX=self, RECT* pOld, u32 numOld, RECT* pCur, u32 numCur,
// RECT** ppOut, u32* pOutNum), RET 0x18 (0051e9xx epilogue). Greedily merges the two dirty
// rect lists into self->mergedRects (+0x24b4). RECT.right is used as WIDTH; consuming a rect
// negates its width in place (restored at the end for pOldRects and pCurRects).
// Fast paths: numOld==0 -> *ppOut=pCur,*pOutNum=numCur (0051e3dd..e40c); numCur==0 ->
// *ppOut=pOld,*pOutNum=numOld (0051e40f..e43a). Seed current rect from pOldRects[0] and
// negate it (0051e43d..e493); remaining = numCur+numOld-1. Each pass: pick the candidate
// (positive-width, from pOld then pCur) whose union with the current rect wastes the fewest
// pixels (wasted = overlapArea - candArea - curArea + unionArea, computed unsigned); DIV
// ECX / CMP EAX,0x14 unsigned at 0x0051e7ec (minWasted==0 never reaches the DIV: the scans
// jump straight to the merge when a perfect fit is found). Merge if bestUnionArea/minWasted
// >= 20, else emit the current rect to merged[] and (if a candidate was found) start a new
// current rect from it. Final rect emitted at 0051e895..e8c6; then restore the negated
// widths (CDQ/XOR/SUB) over pOld (0051e8c8..e8dc) and pCur (0051e8de..e901).
// Landed from P110e and verified by the differential self-test (0x0051e3d0, 300 cases).
void __attribute__((thiscall)) CSmackMoviePlayer_CoalesceDirtyRects(
    CSmackMoviePlayer *self,
    RECT *pOldRects, uint32_t numOldRects,
    RECT *pCurRects, uint32_t numCurRects,
    RECT **ppOutRects, uint32_t *pOutNumRects)
{
    if (numOldRects == 0) {
        *ppOutRects = pCurRects;
        *pOutNumRects = numCurRects;
        return;
    }
    if (numCurRects == 0) {
        *ppOutRects = pOldRects;
        *pOutNumRects = numOldRects;
        return;
    }

    RECT *merged = self->mergedRects;
    *ppOutRects = merged;

    int32_t curX = pOldRects[0].left;
    int32_t curY = pOldRects[0].top;
    int32_t curW = pOldRects[0].right;
    int32_t curH = pOldRects[0].bottom;
    pOldRects[0].right = (LONG)(-(uint32_t)curW);

    uint32_t remaining = numCurRects + numOldRects - 1;
    uint32_t outCount = 0;

    int32_t bestUnionX = 0, bestUnionY = 0, bestUnionW = 0, bestUnionH = 0;
    uint32_t bestUnionArea = 0;
    RECT *bestRect = NULL;

    while (remaining != 0) {
        uint32_t minWasted = 0x1000000;
        int32_t curArea = curW * curH;

        for (uint32_t i = 0; i < numOldRects; ++i) {
            int32_t cw = pOldRects[i].right;
            if (cw > 0) {
                int32_t cx = pOldRects[i].left;
                int32_t cy = pOldRects[i].top;
                int32_t ch = pOldRects[i].bottom;

                int32_t ux, max_x, uw, ow;
                if (cx > curX) {
                    ux = curX;
                    max_x = cx;
                    uw = (cx + cw) - curX;
                    ow = cw;
                } else {
                    ux = cx;
                    max_x = curX;
                    ow = (cx + cw) - curX;
                    uw = cw;
                }

                int32_t uy, max_y, uh, oh;
                if (cy > curY) {
                    uy = curY;
                    max_y = cy;
                    uh = (cy + ch) - curY;
                    oh = ch;
                } else {
                    uy = cy;
                    max_y = curY;
                    oh = (cy + ch) - curY;
                    uh = ch;
                }

                if ((cx + cw) < (curX + curW)) {
                    uw = (curX - ux) + curW;
                } else {
                    ow = (curX - max_x) + curW;
                }

                if ((cy + ch) < (curY + curH)) {
                    uh = (curY - uy) + curH;
                } else {
                    oh = (curY - max_y) + curH;
                }

                if (ow <= 0 || oh <= 0) {
                    ow = 0;
                    oh = 0;
                }

                int32_t overlapArea = ow * oh;
                int32_t unionArea = uw * uh;
                int32_t candArea = ch * cw;
                uint32_t wasted = (uint32_t)(overlapArea - candArea - curArea + unionArea);

                if (wasted < minWasted) {
                    minWasted = wasted;
                    bestRect = &pOldRects[i];
                    bestUnionX = ux;
                    bestUnionY = uy;
                    bestUnionW = uw;
                    bestUnionH = uh;
                    bestUnionArea = (uint32_t)unionArea;
                    if (wasted == 0) {
                        goto merge_best;
                    }
                }
            }
        }

        for (uint32_t i = 0; i < numCurRects; ++i) {
            int32_t cw = pCurRects[i].right;
            if (cw > 0) {
                int32_t cx = pCurRects[i].left;
                int32_t cy = pCurRects[i].top;
                int32_t ch = pCurRects[i].bottom;

                int32_t ux, max_x, uw, ow;
                if (cx > curX) {
                    ux = curX;
                    max_x = cx;
                    uw = (cx + cw) - curX;
                    ow = cw;
                } else {
                    ux = cx;
                    max_x = curX;
                    ow = (cx + cw) - curX;
                    uw = cw;
                }

                int32_t uy, max_y, uh, oh;
                if (cy > curY) {
                    uy = curY;
                    max_y = cy;
                    uh = (cy + ch) - curY;
                    oh = ch;
                } else {
                    uy = cy;
                    max_y = curY;
                    oh = (cy + ch) - curY;
                    uh = ch;
                }

                if ((cx + cw) < (curX + curW)) {
                    uw = (curX - ux) + curW;
                } else {
                    ow = (curX - max_x) + curW;
                }

                if ((cy + ch) < (curY + curH)) {
                    uh = (curY - uy) + curH;
                } else {
                    oh = (curY - max_y) + curH;
                }

                if (ow <= 0 || oh <= 0) {
                    ow = 0;
                    oh = 0;
                }

                int32_t overlapArea = ow * oh;
                int32_t unionArea = uw * uh;
                int32_t candArea = ch * cw;
                uint32_t wasted = (uint32_t)(overlapArea - candArea - curArea + unionArea);

                if (wasted < minWasted) {
                    minWasted = wasted;
                    bestRect = &pCurRects[i];
                    bestUnionX = ux;
                    bestUnionY = uy;
                    bestUnionW = uw;
                    bestUnionH = uh;
                    bestUnionArea = (uint32_t)unionArea;
                    if (wasted == 0) {
                        goto merge_best;
                    }
                }
            }
        }

        if (minWasted == 0 || (bestUnionArea / minWasted >= 20u)) {
        merge_best:
            curX = bestUnionX;
            curY = bestUnionY;
            curW = bestUnionW;
            curH = bestUnionH;
            bestRect->right = (LONG)(-(uint32_t)bestRect->right);
        } else {
            merged[outCount].left = curX;
            merged[outCount].top = curY;
            merged[outCount].right = curW;
            merged[outCount].bottom = curH;
            outCount++;

            if (minWasted != 0x1000000) {
                curX = bestRect->left;
                curY = bestRect->top;
                curW = bestRect->right;
                curH = bestRect->bottom;
                bestRect->right = (LONG)(-(uint32_t)bestRect->right);
            }
        }

        remaining--;
    }

    merged[outCount].left = curX;
    merged[outCount].top = curY;
    merged[outCount].right = curW;
    merged[outCount].bottom = curH;
    outCount++;
    *pOutNumRects = outCount;

    for (uint32_t i = 0; i < numOldRects; ++i) {
        int32_t v = pOldRects[i].right;
        pOldRects[i].right = (v < 0) ? (LONG)(-(uint32_t)v) : v;
    }
    for (uint32_t i = 0; i < numCurRects; ++i) {
        int32_t v = pCurRects[i].right;
        pCurRects[i].right = (v < 0) ? (LONG)(-(uint32_t)v) : v;
    }
}
RE_REPLACE_SIG(0x0051e3d0, CSmackMoviePlayer_CoalesceDirtyRects, "src/game/smack_player.cpp", "83ec6c5355");

// ---------------------------------------------------------------- existing wrapper

// 0x0051d880: __thiscall(CSmackMoviePlayer * in ECX, const char *file, int skippable), RET 0x8
// (0051d919 / 0x0051dc06 c20800, callee pops both stack args; ADD ESP,0xa8 at 0051d913/0051dc00
// undoes SUB ESP,0xa8). Full-body rebuild, replaces the old RE_WRAP guard here: the
// setup-failure guard below is NOT in the original asm - it is the documented fix from this
// file's header (Init 0x0051d320 fails -> both callers ignore the result -> the first frame
// dereferences a NULL palette at 0x0051de3a). Keeping the guard preserves that behaviour.
//
// Original flow (all sites from decomp/strat_all.asm, read this session):
//   state clear 0x0051d88d..0x0051d8dd: pSmack/frameRendered(+0x49c)/userInterrupted(+0x4a4)/
//   movieFinished(+0x4a0) = 0; three 0x400-dword STOSD zeroing rects1/rects2/mergedRects;
//   numRects=0, pCurRects=rects1, pOldRects=rects2.
//   SmackSoundUseDirectSound(0) 0x0051d8e3, SmackUseMMX(1) 0x0051d8eb,
//   pSmack = SmackOpen(file,0xFE000,-1) 0x0051d8f1..0x0051d90b; NULL -> return 0 (0051d90d).
//   xOffset = (rcDest.right - [smk+4]) >> 1 0x0051d91c, yOffset = (rcDest.bottom - [smk+8]) >> 1
//   0x0051d92c (logical SHR); loop test movieFinished==0 0x0051d939, userInterrupted 0x0051d952;
//   PeekMessageA(&msg,NULL,0,0,PM_REMOVE) 0x0051d95c, WM_QUIT(0x12) -> break 0x0051d96f, else
//   TranslateMessage/DispatchMessageA 0x0051d97b/0x0051d982; no message: SmackWait(pSmack)==0 ->
//   RenderNextFrame(self, self->hWnd) 0x0051d994 (PUSH [ESI]; CALL 0x0051dde0); re-test
//   movieFinished 0x0051d99e.
//   SmackClose(pSmack) 0x0051d9aa; skippable && !userInterrupted -> spin timeGetTime until
//   start+1000 0x0051d9c5..0x0051d9df.
//   present/clear pass 1 0x0051d9e1..0x0051db31: attached = GetAttachedBackBuffer (above);
//   if attached: pBack->Blt(&rcDest,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL(0x1000400),&fx) with
//   fx.dwSize=0x64 (0051da68) and fx.dwFillColor(+0x50)=0 (0051da70; DDBLTFX +0x50 per the
//   static_assert at the top - original leaves the other fields stack garbage); w/h per below;
//   back = CSmackMoviePlayer_AcquirePrimarySurface(self) (CALL 0x0051dc10); if back:
//   back->BltFast(xOffset, yOffset, pBack, &src, DDBLTFAST_WAIT 0x10), src = {?} left, top=0
//   (0051dac6), right=w (0051daca), bottom=h (0051dab3); the RECT left is never written by the
//   original (stale stack; BltFast clips a rect that reaches outside the surface to a no-op).
//   Retry only while BltFast==DDERR_SURFACELOST && pBack->IsLost(+0x60)==LOST &&
//   pBack->Restore(+0x6c)==DD_OK (0x0051dae5..0x0051db22); then pPrimary->Flip(NULL,
//   DDFLIP_WAIT) 0x0051db24 (vtable +0x2c, 0x0051db2c).
//   pass 2 0x0051db33..0x0051dbf2: GetAttachedBackBuffer again; if attached: pBack->Blt clear
//   again (same fx layout, 0051dbb6/0051dbbe) and CSmackMoviePlayer_BltOffscreenRectToPrimary
//   (self, 0, 0, w, h) (0x0051dbf2 CALL 0x0051d740, RET 0x10). return 1 (0x0051dbfa).
//   w = rcDest.right - 2*xOffset - rcDest.left, h = rcDest.bottom - 2*yOffset - rcDest.top
//   (0x0051da7f..0x0051da9c; pass-2 recomputes at 0x0051dbcd..0x0051dbec).
int __attribute__((thiscall)) CSmackMoviePlayer_PlayMovieFile(CSmackMoviePlayer *self,
                                                              const char *file, int skippable)
{
    if (!self->pPrimary || !self->pBack || !self->pPalette) {   // NOT original; the Init fix
        re_log("video '%s' skipped: player setup failed (primary=%p back=%p palette=%p)",
               file ? file : "?", self->pPrimary, self->pBack, self->pPalette);
        return 0;
    }

    self->pSmack = NULL;              // 0x0051d89d MOV [ESI+0x8],EBP
    self->frameRendered = 0;          // 0x0051d8a0
    self->userInterrupted = 0;        // 0x0051d8a6
    self->movieFinished = 0;          // 0x0051d8ac
    memset(self->rects1, 0, sizeof(self->rects1));          // 0x0051d8b8 STOSD 0x400
    memset(self->rects2, 0, sizeof(self->rects2));          // 0x0051d8c1
    memset(self->mergedRects, 0, sizeof(self->mergedRects)); // 0x0051d8ce
    self->numRects = 0;               // 0x0051d8d1
    self->pCurRects = self->rects1;   // 0x0051d8d7
    self->pOldRects = self->rects2;   // 0x0051d8dd

    SmackSoundUseDirectSound(NULL);   // 0x0051d8e3
    SmackUseMMX(1);                   // 0x0051d8eb
    self->pSmack = SmackOpen(file, 0xFE000, -1);   // 0x0051d8f1..0x0051d908
    if (!self->pSmack) {              // 0x0051d906 CMP EAX,EBP -> JZ path returns 0
        return 0;
    }

    const SmackVideoInfo *smk = (const SmackVideoInfo *)self->pSmack;
    self->xOffset = (int)(((uint32_t)self->rcDest.right - smk->width) >> 1);    // 0x0051d91c SHR
    self->yOffset = (int)(((uint32_t)self->rcDest.bottom - smk->height) >> 1);  // 0x0051d92c SHR

    while (!self->movieFinished) {    // 0x0051d939 / 0x0051d99e JZ loop
        if (self->userInterrupted) {  // 0x0051d952 TEST [ESI+0x4a4] / JNZ 0x0051d9a8
            break;
        }
        MSG msg;
        if (imp_PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {   // 0x0051d95c..0x0051d96b
            if (msg.message == WM_QUIT) {                     // 0x0051d96f CMP 0x12 / JZ
                break;
            }
            imp_TranslateMessage(&msg);   // 0x0051d97b
            imp_DispatchMessageA(&msg);   // 0x0051d982
        } else if (SmackWait(self->pSmack) == 0) {            // 0x0051d986..0x0051d992
            CSmackMoviePlayer_RenderNextFrame(self, self->hWnd);   // 0x0051d994 PUSH [ESI]; CALL 0x0051dde0
        }
    }

    SmackClose(self->pSmack);         // 0x0051d9aa..0x0051d9ae

    if (skippable && !self->userInterrupted) {   // 0x0051d9b4 / 0x0051d9bd
        DWORD deadline = imp_timeGetTime() + 1000;            // 0x0051d9cb + 0x0051d9cf ADD 0x3e8
        while (imp_timeGetTime() < deadline) {                // 0x0051d9d5..0x0051d9df JC
            // (empty spin loop, as in the original)
        }
    }

    int w = self->rcDest.right - 2 * self->xOffset - self->rcDest.left;   // (0x0051da7f..0x0051da95)
    int h = self->rcDest.bottom - 2 * self->yOffset - self->rcDest.top;   // (0x0051da93..0x0051da9c)

    // ---- present/clear pass 1 (0x0051d9e1..0x0051db31) ----
    IDirectDrawSurface *attached = smack_GetAttachedBackBuffer(self);
    if (attached) {
        DDBLTFX fx;
        fx.dwSize = sizeof(DDBLTFX);  // 0x0051da68 MOV [ESP+0x60],0x64
        fx.dwFillColor = 0;           // 0x0051da70 MOV [ESP+0xb0],EBP (+0x50)
        self->pBack->Blt(&self->rcDest, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &fx); // 0x0051da7c

        IDirectDrawSurface *back = CSmackMoviePlayer_AcquirePrimarySurface(self);  // 0x0051daa0
        if (back) {                  // 0x0051daab CMP EDI,0
            RECT src;                // original: left is stack garbage (never written),
            src.left = 0;            // top=0 (0051dac6), right=w (0051daca), bottom=h (0051dab3)
            src.top = 0;
            src.right = w;
            src.bottom = h;
            HRESULT bhr = back->BltFast(self->xOffset, self->yOffset, self->pBack, &src,
                                        DDBLTFAST_WAIT);          // 0x0051dadf (vtable +0x1c)
            while (bhr == DDERR_SURFACELOST
                   && self->pBack->IsLost() == DDERR_SURFACELOST   // 0x0051dae5 (+0x60)
                   && self->pBack->Restore() == DD_OK) {           // 0x0051daf5 (+0x6c)
                bhr = back->BltFast(self->xOffset, self->yOffset, self->pBack, &src,
                                    DDBLTFAST_WAIT);               // 0x0051db1a
            }
        }
        self->pPrimary->Flip(NULL, DDFLIP_WAIT);   // 0x0051db2c (vtable +0x2c)
    }

    // ---- clear pass 2 (0x0051db33..0x0051dbf2) ----
    attached = smack_GetAttachedBackBuffer(self);
    if (attached) {
        DDBLTFX fx2;
        fx2.dwSize = sizeof(DDBLTFX);   // 0x0051dbb6
        fx2.dwFillColor = 0;            // 0x0051dbbe
        self->pBack->Blt(&self->rcDest, NULL, NULL, DDBLT_WAIT | DDBLT_COLORFILL, &fx2); // 0x0051dbca
        CSmackMoviePlayer_BltOffscreenRectToPrimary(self, 0, 0, w, h);   // 0x0051dbf2
    }

    return 1;                          // 0x0051dbfa MOV EAX,1
}
// First 5 bytes 81 EC A8 00 00 (SUB ESP,0xa8 at 0x0051d880).
RE_REPLACE_SIG(0x0051d880, CSmackMoviePlayer_PlayMovieFile, "src/game/smack_player.cpp", "81eca80000");

// ======================= I58 chunk 3 (P110f): CD check, CRT/bitmap =======================

// 0x00537be0's object: 8-bit bitmap. Width +0x00, height +0x04, pixel buffer +0x10
// (MOV EAX,[ESI] / [ESI+4] / MOV ECX,[ESI+0x10] in the asm below). +0x08/+0x0c unused here.
struct CBitmapImage {
    int m_nWidth;             // +0x00
    int m_nHeight;            // +0x04
    uint32_t unk_08;          // +0x08
    uint32_t unk_0c;          // +0x0C
    uint8_t *m_pPixels;       // +0x10 (row-major 8-bit)
};
static_assert(sizeof(CBitmapImage) == 0x14, "CBitmapImage size");
static_assert(offsetof(CBitmapImage, m_nWidth) == 0x00, "CBitmapImage::m_nWidth");
static_assert(offsetof(CBitmapImage, m_nHeight) == 0x04, "CBitmapImage::m_nHeight");
static_assert(offsetof(CBitmapImage, m_pPixels) == 0x10, "CBitmapImage::m_pPixels");

#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // game heap (fortfile.cpp:73); PUSH n; ADD ESP,4 at 0x00537c15
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)  // // fortfile.cpp:74; PUSH p; ADD ESP,4 at 0x00537cb5
#define Strat_Printf crt_printf  // M124i bridge (was RE_FUNC at 0x0053ab30)  // // game log printf; PUSH 0x5737ec; ADD ESP,4 (0x00537c9b/0x00537ca8)

// 0x00537be0: __thiscall(CBitmapImage* in ECX, newWidth, newHeight), RET 8.
// Nearest-neighbor resize of the 8-bit buffer via a 2D Bresenham step (two error
// accumulators). Guard 0x00537be9..0x00537c02: ECX != NULL and newWidth*newHeight > 0
// (IMUL + JLE). Mem_Alloc(newWidth*newHeight) at 0x00537c09. dstIdx (EDI) accumulates
// across the WHOLE call; errY starts = newHeight (0x00537c1a) and curY = 0 (0x00537c1e).
// The body reloads self->m_nWidth/m_nHeight from memory at every step (MOV ECX,[ESI] /
// MOV EAX,[ESI+4]) - kept below so field values stay exactly as the original reads them.
// At 0x00537c9b: Strat_Printf("..." at 0x005737ec), Mem_Free(old pixels), then
// +0x10 = newBuf, +0x00 = newWidth (EBX reloaded at 0x00537c5a), +0x04 = newHeight.
void __attribute__((thiscall)) CBitmapImage_ScaleNearestNeighbor(CBitmapImage *self, int newWidth, int newHeight)
{
    // 0x00537be9..0x00537c02
    if (!self || newWidth * newHeight <= 0) {
        return;
    }

    // 0x00537c08..0x00537c12
    uint8_t *newBuf = (uint8_t *)Mem_Alloc((size_t)(newWidth * newHeight));
    int oldHeight = self->m_nHeight;   // 0x00537c12 MOV EAX,[ESI+4]
    int errY = newHeight;              // 0x00537c1a [ESP+0x10] = EBP = newHeight
    int curY = 0;                      // 0x00537c1e [ESP+0x14] = 0
    int dstIdx = 0;                    // EDI (0x00537be9 XOR EDI,EDI)

    // 0x00537c22..0x00537c99: outer Y loop (curY < oldHeight, EAX reloaded from [ESI+4])
    if (oldHeight > 0) {
        while (curY < oldHeight) {
            while (errY >= oldHeight) {   // 0x00537c28 CMP [ESP+0x10],EAX / JL 0x00537c7d
                int oldWidth = self->m_nWidth;   // 0x00537c2e MOV ECX,[ESI]
                int srcIdx = curY * oldWidth;    // 0x00537c34 IMUL EDX,ECX
                int curX = 0;                    // 0x00537c37 XOR EBP,EBP
                int errX = newWidth;             // 0x00537c39 MOV EAX,EBX
                if (oldWidth > 0) {              // 0x00537c3b TEST ECX,ECX / JLE 0x00537c68
                    while (curX < oldWidth) {    // 0x00537c64 CMP EBP,ECX / JL 0x00537c3f
                        while (errX >= oldWidth) {  // 0x00537c3f CMP EAX,ECX / JL 0x00537c5e
                            dstIdx++;               // 0x00537c4a INC EDI
                            newBuf[dstIdx - 1] = self->m_pPixels[srcIdx]; // 0x00537c43..0x00537c4e
                            oldWidth = self->m_nWidth;                    // 0x00537c52 MOV ECX,[ESI]
                            errX -= oldWidth;                             // 0x00537c54 SUB EAX,ECX
                        }
                        oldWidth = self->m_nWidth; // 0x00537c5e MOV ECX,[ESI]
                        errX += newWidth;          // 0x00537c60 ADD EAX,EBX
                        srcIdx++;                  // 0x00537c62 INC EDX
                        curX++;                    // 0x00537c63 INC EBP
                    }
                }
                oldHeight = self->m_nHeight;       // 0x00537c68 MOV EAX,[ESI+4]
                errY -= oldHeight;                 // 0x00537c6f SUB ECX,EAX
            }
            errY += newHeight;             // 0x00537c83 ADD EAX,EBP (EBP restored 0x00537c79)
            oldHeight = self->m_nHeight;   // 0x00537c8f MOV EAX,[ESI+4]
            curY++;                        // 0x00537c92 INC ECX
        }
    }

    // 0x00537c9b..0x00537cbd
    Strat_Printf(kStr_5737ec);
    Mem_Free(self->m_pPixels);
    self->m_pPixels = newBuf;
    self->m_nWidth = newWidth;
    self->m_nHeight = newHeight;
}
RE_REPLACE_SIG(0x00537be0, CBitmapImage_ScaleNearestNeighbor, "src/game/smack_player.cpp", "83ec0c5355");

// CD-check globals: g_cdRomDriveReady_5f00bc 0x005f00bc (byte), g_CdDriveLetter 0x005f00c0
// (byte, MOVSX at 0x00522e99; already in globals.h), setup-file name table 0x005f0058
// (char* x20) and expected-size table 0x0056f898 (int x20).
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // callers pop (ADD ESP,0x10 at 0x00522eba)

// 0x00522e80: __cdecl(void), RET 0. Re-verifies the 20 setup files on the CD between missions
// (menu.cpp:5573, stats.cpp:461 call it through this VA). Guard 0x00522e80/8b/91:
// MOV AL,[0x5f00bc]; TEST; JZ out. Loop EBX=0, step 4, exits at EBX>=0x50 (20 entries).
// Per entry: CRT_sprintf(path, "%c:\setup\%s" @0x00567d28, (int)(signed char)[0x5f00c0],
// [EBX+0x5f0058]); of.cBytes=0x88 (low byte store only at 0x00522ec8); OpenFile via
// [0x0060054c] with OF_EXIST (0x4000); EAX==-1 -> set 0x5f00bc=1, return. Then
// expected=[EBX+0x56f898]; CreateFileA(GENERIC_READ,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,
// NULL) via [0x00600590]; INVALID -> flag+return. GetFileSize [0x00600500], CloseHandle
// [0x00600584]. tol = SAR(expected,8): fileSize <= expected-tol (JLE 0x00522f2a) or
// fileSize >= expected+tol (JGE 0x00522f2e) -> flag (0x00522f3d) + return.
void __cdecl CDRom_ReverifySetupFiles(void)
{
    if (!g_cdRomDriveReady_5f00bc) {   // 0x00522e80..0x00522e91
        return;
    }

    const char **decryptedNames = kStr_5f0058;
    int32_t *sizesRaw = g_p_56f898;

    for (int i = 0; i < 20; ++i) {   // 0x00522e97 XOR EBX; step 4; CMP 0x50 (0x00522f33)
        char filePath[260];
        // 0x00522e99..0x00522eba
        CRT_sprintf(filePath, STR_CdSetupPathFmt, (int)g_CdDriveLetter, decryptedNames[i]);

        // 0x00522ebd..0x00522edd: OpenFile(..., OF_EXIST); -1 -> fail
        OFSTRUCT of;
        of.cBytes = sizeof(OFSTRUCT);   // original stores only byte 0x88 at 0x00522ec8
        HFILE hf = OpenFile(filePath, &of, OF_EXIST);
        if (hf == HFILE_ERROR) {
            g_cdRomDriveReady_5f00bc = 1;     // 0x00522f3d
            return;
        }

        // 0x00522edf..0x00522f0a
        int32_t expected = sizesRaw[i];
        HANDLE hFile = CreateFileA(filePath, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile == INVALID_HANDLE_VALUE) {
            g_cdRomDriveReady_5f00bc = 1;
            return;
        }

        // 0x00522f0c..0x00522f18
        DWORD fileSize = GetFileSize(hFile, NULL);
        CloseHandle(hFile);

        // 0x00522f1e..0x00522f2e: SAR EAX,0x8; fileSize outside (expected-tol, expected+tol)
        int32_t tol = expected >> 8;
        if ((int32_t)fileSize <= expected - tol || (int32_t)fileSize >= expected + tol) {
            g_cdRomDriveReady_5f00bc = 1;
            return;
        }
    }
}
RE_REPLACE_SIG(0x00522e80, CDRom_ReverifySetupFiles, "src/game/smack_player.cpp", "a0bc005f00");

char __fastcall CDRom_FindNextCDDriveLetter(char startLetter);   // defined below (0x00522b20)

// 0x00522bd0: __cdecl(void), RET 0. VerifyCDROMContents (RE_NOTES §2.2), called once at
// startup from CFileManager_MountZprArchivesPass (0x004ddd90; 0x004dddb3 CALL). All addresses/sites from decomp/strat_all.asm
// read this session:
//   0x00522bdb MOV byte [0x5f00bc],1 (fallback flag set on entry - the clock_fixes §3 note);
//   0x00522be6..0x00522c0b: strcpy the local-FMV template @0x56f924 into the path buffer
//   @0x5f0000; 0x00522c01/0x00522c0d: [0x574b24]==0 -> epilogue (flag stays 1);
//   0x00522c13..0x00522c5d: per entry i (ESI step 4, exit CMP 0x50): sizes[i]^=0xABACADAF
//   (0x00522c2e/0x00522c38), name pointer -> [ESI+0x5f0058] (0x00522c32), then XOR 0xAF
//   decrypt of the name at 0x56f750 IN PLACE (0x00522c40..0x00522c54), skip NUL (0x00522c59);
//   0x00522c5f: CL='B'; CALL 0x00522b20 -> first CD letter after B; loop 0x00522c76..
//   0x00522d6e: testPath = "<L>:" (00522c8d/00522c9a MOV ':' =0x3a) + tail @0x56f90c,
//   OpenFile(OF_EXIST 0x4000, via [0x60054c], of.cBytes byte 0x88 at 00522cbe); found ->
//   0x00522d76; else the inline "next CD letter" scan 0x00522cd4..0x00522d68 is exactly
//   CDRom_FindNextCDDriveLetter's logic (toupper via 0x52a2e0, INC, GetDriveTypeA [0x60055c]
//   == 5 on "<L>:"+template@0x56f8e8, while BL<'Z'), then re-test the new letter (00522d6e
//   JNZ 0x00522c76); exhausted -> BL=0; 0x00522d78 MOV [0x5f00c0],BL, JZ -> epilogue;
//   verify loop 0x00522d86..0x00522e27: CRT_sprintf(buf, "%c:\setup\%s" @0x567d28,
//   MOVSX [0x5f00c0], [EBP+0x5f0058]) + ADD ESP,0x10 (0x00522da2/0x00522da7); OpenFile OF_EXIST
//   -1 -> epilogue return (0x00522dca JZ); CreateFileA(GENERIC_READ 0x80000000,0,0,3,0x80,0)
//   via [0x600590] (0x00522def), INVALID -> epilogue; GetFileSize [0x600500], CloseHandle
//   [0x600584]; tol = SAR(expected,8), fail if size<=exp-tol (JLE 0x00522e1b) or
//   size>=exp+tol (JGE 0x00522e1f); 0x00522e2d..0x00522e69: OpenFile(".\fmv\intro.fmv"
//   @0x56f8fc, OF_EXIST): ==-1 -> CRT_sprintf(0x5f0000, "%c:\fmv\" @0x56f8ec, MOVSX letter)
//   + ADD ESP,0xc; 0x00522e6c MOV [0x5f00bc],1 again; epilogue 0x00522e73.
//   Every mid-function failure return goes straight to the epilogue WITHOUT touching the
//   flag or the intro path - the flag was already 1 from 0x00522bdb, so g_cdRomDriveReady_5f00bc
//   ends up 1 in every path (only the clock_fixes nocd wrapper skipped all of this, and that
//   branch now lives in this body; the old RE_WRAP_SIG at 0x00522bd0 in clock_fixes.cpp was
//   removed because this hook replaces the whole function).
void __cdecl CDRom_InitAndVerifyGameDisc(void)
{
    // not original; the NoCD switch (clock_fixes section 3). 140-ini: strict-1998 always
    // runs the stock CD scan, even against an ini nocd key.
    if (!Config_Strict1998() && Config_Bool("misc", "nocd", 0)) {
        g_cdRomDriveReady_5f00bc = 1;
        re_log("nocd: CD scan skipped, local-asset fallback active (DAT_005f00bc=1)");
        return;
    }

    g_cdRomDriveReady_5f00bc = 1;                 // 0x00522bdb

    // 0x00522be6..0x00522c0b: strcpy(@0x5f0000, ".\fmv\"-style template @0x56f924)
    {
        char *destPath = g_szCdPrefix_5f0000;
        const char *localFmv = kStr_56f924;
        int n = 0;
        while ((destPath[n] = localFmv[n]) != 0) {
            n++;
        }
    }

    if (!g_hasCdCheck) {                // 0x00522c01 / 0x00522c0d
        return;
    }

    char *namesRaw = kStr_56f750;
    int32_t *sizesRaw = g_p_56f898;
    const char **decryptedNames = kStr_5f0058;

    int nameOffset = 0;
    for (int i = 0; i < 20; ++i) {          // 0x00522c1c, ESI step 4 / CMP 0x50 (00522c5a)
        sizesRaw[i] ^= (int32_t)0xABACADAF; // 0x00522c2e XOR EBP,EDI / 0x00522c38 store
        char *entryName = &namesRaw[nameOffset];   // 0x00522c28 LEA EAX,[EDX+0x56f750]
        decryptedNames[i] = entryName;      // 0x00522c32 MOV [ESI+0x5f0058],EAX
        while (namesRaw[nameOffset] != '\0') {     // 0x00522c40..0x00522c54
            namesRaw[nameOffset] ^= (char)0xAF;
            nameOffset++;
        }
        nameOffset++;                       // skip the NUL (0x00522c59 INC EDX)
    }

    char drive = CDRom_FindNextCDDriveLetter('B');   // 0x00522c5f MOV CL,0x42 / CALL 0x522b20
    while (drive != '\0') {
        char testPath[520];                 // original slot [ESP+0x224] in the 0x414 frame
        testPath[0] = drive;                // 0x00522c8d
        testPath[1] = ':';                  // 0x00522c9a MOV 0x3a
        const char *tail = kStr_56f90c;
        int t = 0;
        while ((testPath[2 + t] = tail[t]) != 0) {
            t++;
        }

        OFSTRUCT of;
        of.cBytes = sizeof(OFSTRUCT);       // byte 0x88 at 0x00522cbe
        if (OpenFile(testPath, &of, OF_EXIST) != HFILE_ERROR) {   // [0x60054c], PUSH 0x4000
            break;                          // 0x00522cce JNZ 0x00522d76
        }
        // 0x00522cd4..0x00522d6a: inline next-CD-ROM-letter scan == the helper below
        drive = CDRom_FindNextCDDriveLetter(drive);
    }

    g_CdDriveLetter = drive;                // 0x00522d78 MOV byte [0x5f00c0],BL
    if (drive == '\0') {                    // 0x00522d7e JZ 0x00522e73
        return;
    }

    for (int i = 0; i < 20; ++i) {          // 0x00522d86, EBP step 4 / CMP 0x50
        char filePath[276];                 // original slot [ESP+0x124]
        CRT_sprintf(filePath, STR_CdSetupPathFmt, (int)g_CdDriveLetter, decryptedNames[i]); // 0x00522d86..0x00522da7

        OFSTRUCT of;
        of.cBytes = sizeof(OFSTRUCT);       // 0x00522db5
        if (OpenFile(filePath, &of, OF_EXIST) == HFILE_ERROR) {   // 0x00522dc7 JZ epilogue
            return;
        }

        int32_t expected = sizesRaw[i];     // 0x00522dd0
        HANDLE hFile = CreateFileA(filePath, GENERIC_READ, 0, NULL, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, NULL);  // 0x00522dd6..0x00522df0
        if (hFile == INVALID_HANDLE_VALUE) { // 0x00522df8 JZ epilogue
            return;
        }

        DWORD fileSize = GetFileSize(hFile, NULL);   // 0x00522e00
        CloseHandle(hFile);                          // 0x00522e09

        int32_t tol = expected >> 8;                 // 0x00522e11 SAR EAX,0x8
        if ((int32_t)fileSize <= expected - tol      // 0x00522e19/0x00522e1b JLE
            || (int32_t)fileSize >= expected + tol) { // 0x00522e1d/0x00522e1f JGE
            return;
        }
    }

    // 0x00522e2d..0x00522e69: no local intro FMV -> point the fmv path at the disc
    OFSTRUCT ofIntro;
    ofIntro.cBytes = sizeof(OFSTRUCT);      // 0x00522e3f
    if (OpenFile(kStr_56f8fc, &ofIntro, OF_EXIST) == HFILE_ERROR) {   // 0x00522e4d
        CRT_sprintf(g_szCdPrefix_5f0000, kStr_56f8ec, (int)g_CdDriveLetter); // 0x00522e52..0x00522e69
    }

    g_cdRomDriveReady_5f00bc = 1;                 // 0x00522e6c
}
// First 5 bytes 81 EC 14 04 00 (SUB ESP,0x414 at 0x00522bd0).
RE_REPLACE_SIG(0x00522bd0, CDRom_InitAndVerifyGameDisc, "src/game/smack_player.cpp", "81ec140400");

// CRT locale globals (this function's private cache, not the game's):
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // CRT heap (font.cpp:23)

// 0x00537720: __cdecl(LCID, LCTYPE, LPSTR, int cchData, UINT codePage), RET 0. CRT locale
// wrapper (only caller: FUN_00537210 at 0x00537253/271/29c). g_LocaleSupport==0: probe
// GetLocaleInfoW(0,1,NULL,0) via [0x00600690] (0x0053773b) -> 1, else GetLocaleInfoA
// (ESI=[0x0060069c], 0x00537754) -> 2, else return 0; store [0x005f0700] (0x00537763).
// ==2: tail-JMP return value of GetLocaleInfoA(Locale,LCType,lp,cch) (0x0053776d..0x00537787).
// !=1: return g_LocaleSupport as-is (JNZ 0x0053785a at 0x0053778b).
// ==1: codePage 0 -> g_DefaultCodePage written INTO the arg slot (MOV [ESP+0x24] 0x0053779f);
// wlen=GetLocaleInfoW(Locale,LCType,NULL,0); 0 -> return 0; buf=CRT_malloc(wlen*2)
// (0x005377c6); GetLocaleInfoW(...,buf,wlen); then WideCharToMultiByte(codePage, 0x220, buf,
// -1, cchData ? lpLCData : NULL, cchData, NULL, NULL) (both branches push the two trailing
// NULLs early at 0x005377eb/ed); free buf on every path, return 0 when the conversion or
// fetch failed, else the converted length.
int __cdecl crtGetLocaleInfoA(LCID Locale, LCTYPE LCType, LPSTR lpLCData, int cchData, UINT codePage)
{
    // 0x00537720..0x00537763
    if (g_LocaleSupport == 0) {
        if (GetLocaleInfoW(0, 1, NULL, 0) != 0) {
            g_LocaleSupport = 1;
        } else if (GetLocaleInfoA(0, 1, NULL, 0) != 0) {
            g_LocaleSupport = 2;
        } else {
            return 0;   // 0x00537848 (EAX=0 from the failed probe)
        }
    }

    // 0x00537768..0x00537787
    if (g_LocaleSupport == 2) {
        return GetLocaleInfoA(Locale, LCType, lpLCData, cchData);
    }

    // 0x00537788..0x0053778b: CMP EAX,1 / JNZ 0x0053785a (returns EAX = g_LocaleSupport)
    if (g_LocaleSupport != 1) {
        return g_LocaleSupport;
    }

    // 0x00537791..0x0053779f
    if (codePage == 0) {
        codePage = g_DefaultCodePage;
    }

    // 0x005377a3..0x005377c1
    int wlen = GetLocaleInfoW(Locale, LCType, NULL, 0);
    if (wlen == 0) {
        return 0;
    }

    // 0x005377c2..0x005377d8
    LPWSTR wbuf = (LPWSTR)CRT_malloc(wlen * sizeof(WCHAR));   // LEA EDX,[EDI+EDI] = wlen*2
    if (!wbuf) {
        return 0;
    }

    // 0x005377d9..0x005377e5
    if (GetLocaleInfoW(Locale, LCType, wbuf, wlen) == 0) {
        Mem_Free(wbuf);
        return 0;
    }

    // 0x005377e7..0x00537858: convert (flags 0x220), free buf on all paths, 0 on failure
    int result;
    if (cchData == 0) {
        result = WideCharToMultiByte(codePage, 0x220, wbuf, -1, NULL, 0, NULL, NULL);
    } else {
        result = WideCharToMultiByte(codePage, 0x220, wbuf, -1, lpLCData, cchData, NULL, NULL);
    }

    Mem_Free(wbuf);
    return result;
}
RE_REPLACE_SIG(0x00537720, crtGetLocaleInfoA, "src/game/smack_player.cpp", "a100075f00");

#define CRT_toupper crt_toupper  // M124i bridge (was RE_FUNC at 0x0052a2e0)  // // dialogs.cpp:755 (0x0052a2ed CMP 'a'/'z', -0x20)

// 0x00522b20: __fastcall(char startLetter in CL), RET 0, result AL = next CD-ROM drive
// letter or 0 (RE_NOTES:830 "CD-audio check", digest 2533).
// 0x00522b25 TEST CL,CL / JZ out. startLetter >= 'A' (signed CMP CL,0x41) -> MOVSX EAX,CL
// (0x00522b36) + CRT_toupper, else 'A'. Then BL++ and probe "<letter>:\\..." using the
// template at 0x0056f8e8 (appended after the letter), GetDriveTypeA; DRIVE_CDROM -> return
// the letter. Loop while BL < 'Z' (0x00522b82..bbf) repeating the probe; else return 0.
char __fastcall CDRom_FindNextCDDriveLetter(char startLetter)
{
    if (startLetter == '\0') {   // 0x00522b25..0x00522b27
        return '\0';
    }

    char bl;
    if (startLetter < 'A') {     // 0x00522b2d..0x00522b34 CMP CL,0x41 / JGE
        bl = 'A';
    } else {
        bl = (char)CRT_toupper((int)(signed char)startLetter);   // 0x00522b36 MOVSX EAX,CL
    }

    bl++;                        // "NEXT" drive after startLetter
    char path[16];
    path[0] = bl;
    const char *tmpl = kStr_56f8e8;
    int len = 0;
    while (tmpl[len]) {
        path[1 + len] = tmpl[len];
        len++;
    }
    path[1 + len] = '\0';

    if (GetDriveTypeA(path) == DRIVE_CDROM) {   // 0x00522b44..0x00522b80
        return bl;
    }

    while (bl < 'Z') {           // 0x00522b82..0x00522bbf (signed)
        bl++;
        path[0] = bl;
        int l = 0;
        while (tmpl[l]) {
            path[1 + l] = tmpl[l];
            l++;
        }
        path[1 + l] = '\0';
        if (GetDriveTypeA(path) == DRIVE_CDROM) {
            return bl;
        }
    }

    return '\0';                 // 0x00522bc7..0x00522bce
}
RE_REPLACE_SIG(0x00522b20, CDRom_FindNextCDDriveLetter, "src/game/smack_player.cpp", "5153555657");
