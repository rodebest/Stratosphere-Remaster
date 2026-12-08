// Software cursor manager structures and original-callee declarations (M033/M034,
// 0x004e1a50..0x004e2a90 session 43, extended by M034 chunk 1 0x004e2b60..0x004e3580
// session 44: clip rects, retry blit, clip window, flip, dirty-rect blit, hotspot
// offset, mouse-message posting). Layouts and callees verified against decomp/strat_all.asm:
// every field offset below was seen as a load/store in the asm of the twelve rebuilt
// functions; callee RET n / register args were re-checked at every call site.
// Names are ours (one canonical name per VA across src/ and the rebuild replies).
#pragma once

#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include "strat.h"

struct IDirectDrawSurface2;
struct IDirectInputA;
struct IDirectInputDeviceA;

// Stack event packet passed in EDX to the mouse callback at CSoftwareCursorManager
// +0x174 (set externally at 0x00427a75; invoked __fastcall(ECX = uMsg, EDX = &event)
// by 0x004e3580 at 0x004e35aa..0x004e35e5).
struct MouseCallbackEvent {
    int32_t x;       // +0x00 (scaled by nCoordShift)
    int32_t y;       // +0x04 (scaled by nCoordShift)
    HWND    hWnd;    // +0x08 (manager +0x000)
    int32_t unk_0c;  // +0x0c (always 0)
    int32_t unk_10;  // +0x10 (always 0)
};
static_assert(sizeof(MouseCallbackEvent) == 0x14, "MouseCallbackEvent size");
typedef void (__fastcall *MouseEventCallbackFn)(uint32_t uMsg, MouseCallbackEvent *pEvent);

// 0xB0-byte animated software cursor sprite structure allocated in 0x004e2270
struct CCursorSprite {
    IDirectDrawSurface2 *pSurface;       // +0x00
    RECT                 rcFrame;        // +0x04 (left, top, right=width, bottom=frameHeight)
    int32_t              nHotspotX;      // +0x14
    int32_t              nHotspotY;      // +0x18
    char                 szFilename[128];// +0x1C (null-terminated at +0x9B)
    int32_t              nNumFrames;     // +0x9C
    int32_t              nCurrentFrame;  // +0xA0
    int32_t              nFrameHeight;   // +0xA4
    uint32_t             dwFrameDelayMs; // +0xA8
    uint32_t             dwNextFrameTime;// +0xAC
};

static_assert(offsetof(CCursorSprite, pSurface)        == 0x00, "CCursorSprite::pSurface offset");
static_assert(offsetof(CCursorSprite, rcFrame)         == 0x04, "CCursorSprite::rcFrame offset");
static_assert(offsetof(CCursorSprite, nHotspotX)       == 0x14, "CCursorSprite::nHotspotX offset");
static_assert(offsetof(CCursorSprite, nHotspotY)       == 0x18, "CCursorSprite::nHotspotY offset");
static_assert(offsetof(CCursorSprite, szFilename)      == 0x1C, "CCursorSprite::szFilename offset");
static_assert(offsetof(CCursorSprite, nNumFrames)      == 0x9C, "CCursorSprite::nNumFrames offset");
static_assert(offsetof(CCursorSprite, nCurrentFrame)   == 0xA0, "CCursorSprite::nCurrentFrame offset");
static_assert(offsetof(CCursorSprite, nFrameHeight)    == 0xA4, "CCursorSprite::nFrameHeight offset");
static_assert(offsetof(CCursorSprite, dwFrameDelayMs)  == 0xA8, "CCursorSprite::dwFrameDelayMs offset");
static_assert(offsetof(CCursorSprite, dwNextFrameTime) == 0xAC, "CCursorSprite::dwNextFrameTime offset");
static_assert(sizeof(CCursorSprite)                    == 0xB0, "CCursorSprite size");

// 0x178-byte software cursor manager structure. The global at 0x00574be0 is a POINTER to
// a heap object of this type (0x427a66 MOV [0x00574be0],EAX stores the 0x178-byte
// Mem_Alloc(0x427a37) + Ctor 0x4e1a50(0x427a45) result; 0x427a24 MOV [0x00574be0],EBP
// is the NULL reset after Dtor 0x4e1c00 + Mem_Free; 0x425628 MOV ECX,[0x00574be0] then
// a thiscall), not the object itself - see g_pSoftwareCursorManager in input.h.
struct CSoftwareCursorManager {
    HWND                 hWndMain;             // +0x000
    IDirectDraw2        *pDD;                  // +0x004
    IDirectDrawSurface2 *pPrimarySurface;      // +0x008
    IDirectDrawSurface2 *pBackBuffer;          // +0x00C
    RECT                 rcSurface;            // +0x010
    uint32_t             unk_20;               // +0x020
    char                 szFilenameSuffix[32]; // +0x024 (null-terminated at +0x43)
    IDirectInputA       *pDI;                  // +0x044
    IDirectInputDeviceA *pDIDevice;            // +0x048
    int32_t              nCoordShift;          // +0x04C
    int32_t              unk_50;               // +0x050 (initialized to 600 / 0x258)
    int32_t              bSaveUnderBothBuffers;// +0x054
    int32_t              bCursorHidden;        // +0x058
    CCursorSprite       *pActiveCursor;        // +0x05C
    RECT                 rcCursorFrame;        // +0x060
    int32_t              nFixedX;              // +0x070
    int32_t              nFixedY;              // +0x074
    int32_t              nLastPixelX;          // +0x078
    int32_t              nLastPixelY;          // +0x07C
    LONG                *pExportPixelX;        // +0x080: when non-NULL, CursorMgr_UpdateDemoPlayback-
    LONG                *pExportPixelY;        // +0x084:  Cursor(0x004e6950) InterlockedExchange the
                                               // pixel coords into them (0x004e6acc..0x004e6aec)
    uint32_t             dwWaitTimeout;        // +0x088
    int32_t              unk_8c;               // +0x08C
    int32_t              unk_90;               // +0x090
    int32_t              bSaveUnder1Valid;     // +0x094
    IDirectDrawSurface2 *pSaveUnderSurface1;   // +0x098
    RECT                 rcSaveUnder1Alloc;    // +0x09C
    RECT                 rcSaveUnder1Src;      // +0x0AC
    RECT                 rcSaveUnder1Dst;      // +0x0BC
    int32_t              nSaveUnder1Page;      // +0x0CC
    int32_t              bSaveUnder2Valid;     // +0x0D0
    IDirectDrawSurface2 *pSaveUnderSurface2;   // +0x0D4
    RECT                 rcSaveUnder2Src;      // +0x0D8 (copied from rcSaveUnder1Src in 0x004e2d50)
    RECT                 rcSaveUnder2Dst;      // +0x0E8 (copied from rcSaveUnder1Dst in 0x004e2d50)
    int32_t              nCurrentPage;         // +0x0F8
    HWND                 hWndClip;             // +0x0FC
    POINT                ptClientScreenOrigin; // +0x100
    RECT                 rcClipBounds;         // +0x108
    RECT                 rcScaledBounds;       // +0x118
    int32_t              nAcquireCount;        // +0x128
    UINT                 uSyncAcquireMsg;      // +0x12C
    HANDLE               hWakeEvent;           // +0x130
    HANDLE               hWorkerThread;        // +0x134
    int32_t              bThreadExited;        // +0x138
    int32_t              bStopThread;          // +0x13C
    CRITICAL_SECTION     csLock;               // +0x140
    uint8_t              bButtonStates[4];     // +0x158: [0]=left, [1]=right, [2]=middle set by
                                               // WorkerThreadProc; [3] at +0x15B never written
    uint32_t             unk_15c[3];           // +0x15C
    uint32_t             unk_168[3];           // +0x168
    MouseEventCallbackFn pfnMouseCallback;     // +0x174 (set externally at 0x00427a75)
};

static_assert(offsetof(CSoftwareCursorManager, hWndMain)              == 0x000, "hWndMain offset");
static_assert(offsetof(CSoftwareCursorManager, pDD)                   == 0x004, "pDD offset");
static_assert(offsetof(CSoftwareCursorManager, pPrimarySurface)       == 0x008, "pPrimarySurface offset");
static_assert(offsetof(CSoftwareCursorManager, pBackBuffer)           == 0x00C, "pBackBuffer offset");
static_assert(offsetof(CSoftwareCursorManager, rcSurface)             == 0x010, "rcSurface offset");
static_assert(offsetof(CSoftwareCursorManager, unk_20)                == 0x020, "unk_20 offset");
static_assert(offsetof(CSoftwareCursorManager, szFilenameSuffix)      == 0x024, "szFilenameSuffix offset");
static_assert(offsetof(CSoftwareCursorManager, pDI)                   == 0x044, "pDI offset");
static_assert(offsetof(CSoftwareCursorManager, pDIDevice)             == 0x048, "pDIDevice offset");
static_assert(offsetof(CSoftwareCursorManager, nCoordShift)           == 0x04C, "nCoordShift offset");
static_assert(offsetof(CSoftwareCursorManager, unk_50)                == 0x050, "unk_50 offset");
static_assert(offsetof(CSoftwareCursorManager, bSaveUnderBothBuffers) == 0x054, "bSaveUnderBothBuffers offset");
static_assert(offsetof(CSoftwareCursorManager, bCursorHidden)         == 0x058, "bCursorHidden offset");
static_assert(offsetof(CSoftwareCursorManager, pActiveCursor)         == 0x05C, "pActiveCursor offset");
static_assert(offsetof(CSoftwareCursorManager, rcCursorFrame)         == 0x060, "rcCursorFrame offset");
static_assert(offsetof(CSoftwareCursorManager, nFixedX)               == 0x070, "nFixedX offset");
static_assert(offsetof(CSoftwareCursorManager, nFixedY)               == 0x074, "nFixedY offset");
static_assert(offsetof(CSoftwareCursorManager, nLastPixelX)           == 0x078, "nLastPixelX offset");
static_assert(offsetof(CSoftwareCursorManager, nLastPixelY)           == 0x07C, "nLastPixelY offset");
static_assert(offsetof(CSoftwareCursorManager, pExportPixelX)         == 0x080, "pExportPixelX offset");
static_assert(offsetof(CSoftwareCursorManager, pExportPixelY)         == 0x084, "pExportPixelY offset");
static_assert(offsetof(CSoftwareCursorManager, dwWaitTimeout)         == 0x088, "dwWaitTimeout offset");
static_assert(offsetof(CSoftwareCursorManager, unk_8c)                == 0x08C, "unk_8c offset");
static_assert(offsetof(CSoftwareCursorManager, unk_90)                == 0x090, "unk_90 offset");
static_assert(offsetof(CSoftwareCursorManager, bSaveUnder1Valid)      == 0x094, "bSaveUnder1Valid offset");
static_assert(offsetof(CSoftwareCursorManager, pSaveUnderSurface1)    == 0x098, "pSaveUnderSurface1 offset");
static_assert(offsetof(CSoftwareCursorManager, rcSaveUnder1Alloc)     == 0x09C, "rcSaveUnder1Alloc offset");
static_assert(offsetof(CSoftwareCursorManager, rcSaveUnder1Src)       == 0x0AC, "rcSaveUnder1Src offset");
static_assert(offsetof(CSoftwareCursorManager, rcSaveUnder1Dst)       == 0x0BC, "rcSaveUnder1Dst offset");
static_assert(offsetof(CSoftwareCursorManager, nSaveUnder1Page)       == 0x0CC, "nSaveUnder1Page offset");
static_assert(offsetof(CSoftwareCursorManager, bSaveUnder2Valid)      == 0x0D0, "bSaveUnder2Valid offset");
static_assert(offsetof(CSoftwareCursorManager, pSaveUnderSurface2)    == 0x0D4, "pSaveUnderSurface2 offset");
static_assert(offsetof(CSoftwareCursorManager, rcSaveUnder2Src)       == 0x0D8, "rcSaveUnder2Src offset");
static_assert(offsetof(CSoftwareCursorManager, rcSaveUnder2Dst)       == 0x0E8, "rcSaveUnder2Dst offset");
static_assert(offsetof(CSoftwareCursorManager, nCurrentPage)          == 0x0F8, "nCurrentPage offset");
static_assert(offsetof(CSoftwareCursorManager, hWndClip)              == 0x0FC, "hWndClip offset");
static_assert(offsetof(CSoftwareCursorManager, ptClientScreenOrigin)  == 0x100, "ptClientScreenOrigin offset");
static_assert(offsetof(CSoftwareCursorManager, rcClipBounds)          == 0x108, "rcClipBounds offset");
static_assert(offsetof(CSoftwareCursorManager, rcScaledBounds)        == 0x118, "rcScaledBounds offset");
static_assert(offsetof(CSoftwareCursorManager, nAcquireCount)         == 0x128, "nAcquireCount offset");
static_assert(offsetof(CSoftwareCursorManager, uSyncAcquireMsg)       == 0x12C, "uSyncAcquireMsg offset");
static_assert(offsetof(CSoftwareCursorManager, hWakeEvent)            == 0x130, "hWakeEvent offset");
static_assert(offsetof(CSoftwareCursorManager, hWorkerThread)         == 0x134, "hWorkerThread offset");
static_assert(offsetof(CSoftwareCursorManager, bThreadExited)         == 0x138, "bThreadExited offset");
static_assert(offsetof(CSoftwareCursorManager, bStopThread)           == 0x13C, "bStopThread offset");
static_assert(offsetof(CSoftwareCursorManager, csLock)                == 0x140, "csLock offset");
static_assert(offsetof(CSoftwareCursorManager, bButtonStates)         == 0x158, "bButtonStates offset");
static_assert(offsetof(CSoftwareCursorManager, unk_15c)               == 0x15C, "unk_15c offset");
static_assert(offsetof(CSoftwareCursorManager, unk_168)               == 0x168, "unk_168 offset");
static_assert(offsetof(CSoftwareCursorManager, pfnMouseCallback)      == 0x174, "pfnMouseCallback offset");
static_assert(sizeof(CSoftwareCursorManager)                          == 0x178, "CSoftwareCursorManager size");

// ---- Globals and constants (data seen this session) ----
// D5: g_GUID_SysMouse (0x0053bb40) and g_szFastMouseSyncAcquire (0x0056bbec) are now
// in src/data/globals.h. 0x005378e0 is below the .rdata range data_symbols.py scans
// (0x0053b000..), so g_c_dfDIMouse stays here.
#ifdef STRAT_STANDALONE
// M128-fix-2: in strat_re.exe the DIDATAFORMAT at 0x005378e0 AND its rgodf array at
// 0x00537870 lie inside .o_resv (0x00401000, zero-filled address reservation - build.ps1
// linker script, docs/standalone_link.md), so the original bytes are not in the exe.
// Provide our own copy, built from the verified image bytes (Ghidra read_memory of
// 0x00537870, 144 bytes, session 307): DIDATAFORMAT dwSize 0x18, dwObjSize 0x10,
// dwFlags 2, dwDataSize 0x10 (= DIMOUSESTATE), dwNumDataObjects 7, rgodf; then 7 x
// DIOBJECTDATAFORMAT (0x10 each). Entries 0..2 keep pguid = the GUID_XAxis/YAxis/ZAxis
// bytes at 0x0053ba90/a0/b0 - those ARE in the exe (.o_rdata starts at 0x0053b000;
// objdump -s -j .o_rdata build/strat_re.exe shows e0026da3 f3c9cf11 bfc74445 53540000).
// POD twins of the DINPUT structs: this header must not include dinput.h (the proxy
// build never links -ldinput, see the DirectInputCreateA note below, and the standalone
// links libdinput.a: naming these types or the object c_dfDIMouse would clash).
// The object itself is defined in cursor.cpp (cursor.h is included by 13 TUs).
typedef struct { const void *pguid; uint32_t dwOfs; uint32_t dwType; uint32_t dwFlags; } St_DIObjectDataFormat;
typedef struct { uint32_t dwSize; uint32_t dwObjSize; uint32_t dwFlags; uint32_t dwDataSize;
                 uint32_t dwNumDataObjects; const St_DIObjectDataFormat *rgodf; } St_IDataFormat;
extern const St_DIObjectDataFormat st_rgodf_c_dfDIMouse[7];
extern const St_IDataFormat st_c_dfDIMouse;
#define g_c_dfDIMouse            st_c_dfDIMouse // own copy (bytes of 0x005378e0/0x00537870)
#else
#define g_c_dfDIMouse            RE_GLOBAL(const uint8_t, 0x005378e0) // c_dfDIMouse device data format
#endif
// M126a: timeGetTime is called DIRECTLY (this DLL's own winmm import; build.ps1 links
// -lwinmm). The original reached it through CALL/JMP [0x006007b0] (objdump -p
// original/strat.exe: WINMM.dll import table, timeGetTime at 0x006007b0).
#include <mmsystem.h>
#define imp_timeGetTime          timeGetTime

// ---- Callees outside this batch (conventions verified at their call sites) ----
// 0x00421dc0: __fastcall (ECX = pDD, EDX = width, stack = height, tryVideoMem), RET 8
#define DDrawUtil_CreateOffscreenSurface RE_FUNC(IDirectDrawSurface2 *(__fastcall *)(IDirectDraw2 *, int, int, int), 0x00421dc0)
// 0x00421ea0: __fastcall (ECX = pDD, EDX = filename, stack = tryVideoMem, width, height), RET 0xc
#define DDrawUtil_LoadBitmapSurface      RE_FUNC(IDirectDrawSurface2 *(__fastcall *)(IDirectDraw2 *, const char *, int, int, int), 0x00421ea0)
// 0x00421f50: __fastcall (ECX = pSurface, EDX = filename), RET 0
#define DDrawUtil_ReLoadBitmapSurface    RE_FUNC(HRESULT (__fastcall *)(IDirectDrawSurface2 *, const char *), 0x00421f50)
// 0x00422100: __fastcall (ECX = pSurface, EDX = pRect), RET 0
#define DDrawUtil_GetSurfaceRect         RE_FUNC(HRESULT (__fastcall *)(IDirectDrawSurface2 *, RECT *), 0x00422100)
// 0x00422230: __fastcall (ECX = pSurface, EDX = colorKey), RET 0
#define DDrawUtil_SetColorKey            RE_FUNC(HRESULT (__fastcall *)(IDirectDrawSurface2 *, COLORREF), 0x00422230)

// 0x00427d10: __thiscall (ECX = this, stack = bHidden), RET 4
#define CSoftwareCursorManager_SetHidden        RE_FUNC(void (__attribute__((thiscall)) *)(CSoftwareCursorManager *, int), 0x00427d10)
// 0x00427e10: __thiscall (ECX = this, stack = pSurface, bForce, bWaitForVBlank), RET 0xc
#define CSoftwareCursorManager_SaveUnderAndDraw RE_FUNC(void (__attribute__((thiscall)) *)(CSoftwareCursorManager *, IDirectDrawSurface2 *, int, int), 0x00427e10)
// 0x00428070: __thiscall (ECX = pSprite, stack = pDstSurf, pDstRect, pSrcRect), RET 0xc
#define CSoftwareCursorFrame_BltToSurface       RE_FUNC(void (__attribute__((thiscall)) *)(CCursorSprite *, IDirectDrawSurface2 *, RECT *, RECT *), 0x00428070)
// 0x00428470: __thiscall (ECX = pSprite), RET 0
#define CSoftwareCursorSprite_AdvanceAnimation  RE_FUNC(int (__attribute__((thiscall)) *)(CCursorSprite *), 0x00428470)
// 0x004284d0: __thiscall (ECX = this, stack = pOutPoint), RET 4
#define CSoftwareCursorManager_GetPixelPosition RE_FUNC(void (__attribute__((thiscall)) *)(CSoftwareCursorManager *, POINT *), 0x004284d0)

// 0x004e2b60 ClipCursorRects and 0x004e2c10 RetryBltSurface are now rebuilt bodies
// (declared below; session 44), so the old extern RE_FUNC prototypes are gone.
// 0x00428220: __thiscall (ECX = this, stack = fixedValue), RET 4. Shift by nCoordShift:
// shift < 0 -> SHL(-shift), shift > 0 -> SAR(shift) (the flip/blit-path convention).
#define CSoftwareCursorManager_FixedToPixel     RE_FUNC(int32_t (__attribute__((thiscall)) *)(CSoftwareCursorManager *, int), 0x00428220)
// 0x004e3300: __cdecl worker thread proc. M127d-4: the body is rebuilt in cursor.cpp.
// It gets NO hook: Ghidra left only LAB_004e3300 (the address is referenced solely by
// the create-site PUSH imm at 0x004e1e3e) and check_hooks.py rule (a) rejects a hook at
// a VA with no functions.tsv / extra_entries.tsv row (that TSV is owner-only; see
// RE_NOTES "Checker proposals"). The rebuilt create site calls the C body by name; the
// original 0x004e3300 machine code still serves any never-rebuilt original caller.
extern "C" {
extern volatile int g_cursor_headless_lockstep;
void __cdecl CSoftwareCursorManager_WorkerThreadProc(void *arg);
void CSoftwareCursorManager_HeadlessStep(void);
}

// CRT & DirectInput imports. ThreadProcFn typedef: GCC rejects a nested thiscall
// fn-pointer type-id inside the RE_FUNC cast, and a named typedef keeps it safe here too.
typedef void (__cdecl *ThreadProcFn)(void *);
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)
#define CRT_beginthread crt_beginthread  // M124i bridge (was RE_FUNC at 0x005287c0)
// M126a: the original call went through the import thunk 0x005378f8
// (`ff25b0046000 JMP dword ptr [0x006004b0]`, strat_all.asm line 406298) -> the
// DINPUT.dll import of strat.exe. Our DLL IS the dinput.dll that supplies that slot,
// and its export (src/loader/dinput_proxy.cpp) forwards to the real system dinput.dll.
// So a direct call to that export is the same function with one less indirection, and
// the standalone build (M127a) links libdinput.a for it. (Never add -ldinput to the
// proxy build: that would make dinput.dll import itself.)
extern "C" HRESULT __stdcall DirectInputCreateA(HINSTANCE a, DWORD b, void **c, void *d);
#define DirectInputCreateA_Thunk DirectInputCreateA

// ---- COM vtable call helpers (original code calls through lpVtbl in C form:
// PUSH this, args..., CALL [obj->vtable + off]; callee pops, i.e. __stdcall) ----
static inline ULONG COM_Release(void *p) {
    return ((ULONG (__stdcall *)(void *))(*(void ***)p)[0x08 / 4])(p);
}
static inline HRESULT DDraw2_WaitForVerticalBlank(IDirectDraw2 *p, DWORD dwFlags, HANDLE hEvent) {
    return ((HRESULT (__stdcall *)(IDirectDraw2 *, DWORD, HANDLE))(*(void ***)p)[0x58 / 4])(p, dwFlags, hEvent);
}
static inline HRESULT DDSurf_Blt(IDirectDrawSurface2 *p, RECT *pDstRect, IDirectDrawSurface2 *pSrcSurf, RECT *pSrcRect, DWORD dwFlags, void *pBltFx) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *, RECT *, IDirectDrawSurface2 *, RECT *, DWORD, void *))(*(void ***)p)[0x14 / 4])(p, pDstRect, pSrcSurf, pSrcRect, dwFlags, pBltFx);
}
static inline HRESULT DDSurf_IsLost(IDirectDrawSurface2 *p) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *))(*(void ***)p)[0x60 / 4])(p);
}
static inline HRESULT DDSurf_Restore(IDirectDrawSurface2 *p) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *))(*(void ***)p)[0x6c / 4])(p);
}
static inline HRESULT DDSurf_Flip(IDirectDrawSurface2 *p, IDirectDrawSurface2 *pTargetOverride, DWORD dwFlags) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *, IDirectDrawSurface2 *, DWORD))(*(void ***)p)[0x2c / 4])(p, pTargetOverride, dwFlags);
}
static inline HRESULT DInput_CreateDevice(IDirectInputA *p, const GUID *rguid, IDirectInputDeviceA **ppDev, void *pUnkOuter) {
    return ((HRESULT (__stdcall *)(IDirectInputA *, const GUID *, IDirectInputDeviceA **, void *))(*(void ***)p)[0x0c / 4])(p, rguid, ppDev, pUnkOuter);
}
static inline HRESULT DIDev_Acquire(IDirectInputDeviceA *p) {
    return ((HRESULT (__stdcall *)(IDirectInputDeviceA *))(*(void ***)p)[0x1c / 4])(p);
}
static inline HRESULT DIDev_Unacquire(IDirectInputDeviceA *p) {
    return ((HRESULT (__stdcall *)(IDirectInputDeviceA *))(*(void ***)p)[0x20 / 4])(p);
}
static inline HRESULT DIDev_SetDataFormat(IDirectInputDeviceA *p, const void *lpdf) {
    return ((HRESULT (__stdcall *)(IDirectInputDeviceA *, const void *))(*(void ***)p)[0x2c / 4])(p, lpdf);
}
static inline HRESULT DIDev_SetEventNotification(IDirectInputDeviceA *p, HANDLE hEvent) {
    return ((HRESULT (__stdcall *)(IDirectInputDeviceA *, HANDLE))(*(void ***)p)[0x30 / 4])(p, hEvent);
}
static inline HRESULT DIDev_SetCooperativeLevel(IDirectInputDeviceA *p, HWND hWnd, DWORD dwFlags) {
    return ((HRESULT (__stdcall *)(IDirectInputDeviceA *, HWND, DWORD))(*(void ***)p)[0x34 / 4])(p, hWnd, dwFlags);
}

// ---- Functions rebuilt in this batch (src/game/cursor.cpp) ----
CSoftwareCursorManager * __attribute__((thiscall)) CSoftwareCursorManager_Ctor(CSoftwareCursorManager *self);
void __attribute__((thiscall)) CSoftwareCursorManager_Dtor(CSoftwareCursorManager *self);
int __attribute__((thiscall)) CSoftwareCursorManager_InitializeDirectInputAndThread(CSoftwareCursorManager *self, HINSTANCE hInst, HWND hWnd, IDirectDraw2 *pDD, IDirectDrawSurface2 *pPrimarySurface);
int __attribute__((thiscall)) CSoftwareCursorManager_SetCoordinateShiftScale(CSoftwareCursorManager *self, int shift);
void __attribute__((thiscall)) CSoftwareCursorManager_Shutdown(CSoftwareCursorManager *self);
void __attribute__((thiscall)) CSoftwareCursorManager_HandleWindowMessage(CSoftwareCursorManager *self, HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
void __attribute__((thiscall)) CSoftwareCursorManager_SetCursorFilenameSuffix(CSoftwareCursorManager *self, const char *suffix);
CCursorSprite * __attribute__((thiscall)) CSoftwareCursorManager_LoadAnimatedCursor(CSoftwareCursorManager *self, const char *filename, COLORREF colorKey, int numFrames, int frameDelayMs, int hotspotX, int hotspotY);
int __attribute__((thiscall)) CSoftwareCursorManager_DestroyCursorSprite(CSoftwareCursorManager *self, CCursorSprite *pSprite);
int __attribute__((thiscall)) CSoftwareCursorManager_SetActiveCursorSprite(CSoftwareCursorManager *self, CCursorSprite *pSprite);
void __attribute__((thiscall)) CSoftwareCursorManager_UpdateAndBlitCursor(CSoftwareCursorManager *self, IDirectDrawSurface2 *pSurface, int bForce, int bWaitForVBlank);
void __attribute__((thiscall)) CSoftwareCursorManager_SaveBackgroundUnderCursor(CSoftwareCursorManager *self, IDirectDrawSurface2 *pSurface, RECT *pSaveUnderRect, RECT *pScreenRect);
// M034 chunk 1 (session 44):
int __attribute__((thiscall)) CSoftwareCursorManager_ClipCursorRects(CSoftwareCursorManager *self, int x, int y, RECT *pSrcRect, RECT *pDstRect);
void __attribute__((thiscall)) CSoftwareCursorManager_RetryBltSurface(CSoftwareCursorManager *self, IDirectDrawSurface2 *pDst, RECT *pDstRect, IDirectDrawSurface2 *pSrc, RECT *pSrcRect, DWORD dwFlags, void *lpDDBltFx);
int __attribute__((thiscall)) CSoftwareCursorManager_SetClipWindow(CSoftwareCursorManager *self, HWND hWnd);
HRESULT __attribute__((thiscall)) CSoftwareCursorManager_FlipWithSoftwareCursor(CSoftwareCursorManager *self, IDirectDrawSurface2 *pTargetOverride, DWORD dwFlipFlags);
int __attribute__((thiscall)) CSoftwareCursorManager_BlitDirtyRectsWithSoftwareCursor(CSoftwareCursorManager *self, RECT *pDstRects, IDirectDrawSurface2 *pSrcSurface, RECT *pSrcRects, int nRectCount);
void __attribute__((thiscall)) CCursorSprite_OffsetByHotspot(CCursorSprite *self, POINT *pPoint);
void __attribute__((thiscall)) CSoftwareCursorManager_PostMouseEventToWindow(CSoftwareCursorManager *self, UINT uMsg);

// Graceful worker-thread stop from src/game/input_fixes.cpp ([misc] inputthreadfix;
// no-op when the switch is off). The rebuilt Shutdown / InitializeDirectInputAndThread
// call it at entry, replacing the RE_WRAP hooks that used to sit on those VAs.
void InputFix_GracefulStop(uintptr_t obj);
