// Rebuilt from strat.exe v1.00: mouse-cursor hide/restore (0x427830, 0x4278d0).
//
// Original HideCursor: SetCursor(NULL), drive the ShowCursor counter to -1, then - if the option at
// 0x5fe364 is set - replace three *system-wide* cursors (OCR_NORMAL, OCR_WAIT, OCR_APPSTARTING) with
// the game's blank "BLANK" cursor via SetSystemCursor.
// Original RestoreCursor: put LoadCursor(NULL, IDC_*) defaults back with SetSystemCursor and drive
// the ShowCursor counter to 0.
//
// BUGS:
//  1. If the game crashes or is killed, every program on the PC keeps an invisible mouse pointer
//     (the reason the Zomb's Lair repack ships a separate "mouse fix" Launch.exe).
//  2. Even on a clean exit the user's own cursor scheme is replaced with the Windows defaults.
// FIX: never change system cursors. Hiding the pointer inside the game only needs the ShowCursor
// counter (it is per-thread/window and is undone automatically when the process ends).
// RestoreCursor reloads the user's cursor scheme only if original code replaced the cursors in
// this process (g_SystemCursorsReplaced); the startup repair after a crashed run is
// Cursor_RepairSystemCursors below.
#include "strat.h"
#include "cursor.h"
#include "../data/globals.h"   // D5: g_SystemCursorsReplaced, g_szFastMouseSyncAcquire, g_GUID_SysMouse
#include "../core/config.h"
#include <stdlib.h>
#include <string.h>

namespace {
// W11 close-out: prevent AB-BA deadlock between cursor worker csLock and DirectDraw's
// internal lock on alt-tab / surface loss (0x004e20ef WM_MOVE/WM_SIZE vs 0x00427e10
// WaitForVerticalBlank/Blt/GetDC). Default 1; off in selftest and strict-1998 mode.
static volatile LONG s_bAppInactiveOrMinimized = 0;
static volatile LONG s_bPendingBoundsRecalc = 0;

static int CursorAltTabFix(void)
{
    // 140-ini: the strict-1998 rule (env STRAT_RE_SELFTEST / STRAT_RE_STRICT_1998 /
    // ini [misc] strict1998) lives in Config_Strict1998(); precedence: env override
    // of this switch > strict > ini key > default (1 = the guard).
    const char *e = getenv("STRAT_RE_CURSOR_ALTTAB_FIX");
    if (e != NULL) return atoi(e) != 0;
    if (Config_Strict1998()) return 0;
    return Config_Bool("misc", "cursoralttabfix", 1);
}

static BOOL TryEnterCsCompat(CRITICAL_SECTION *lpcs)
{
    typedef BOOL (WINAPI *TryEnterCsFn)(LPCRITICAL_SECTION);
    static TryEnterCsFn s_fn = NULL;
    static LONG s_init = 0;
    if (!s_init) {
        HMODULE hK32 = GetModuleHandleA("kernel32.dll");
        if (hK32 != NULL) {
            s_fn = (TryEnterCsFn)(void *)GetProcAddress(hK32, "TryEnterCriticalSection");
        }
        s_init = 1;
    }
    if (s_fn != NULL) {
        return s_fn(lpcs);
    }
    EnterCriticalSection(lpcs);
    return TRUE;
}

static void RecomputeScaledBoundsLocked(CSoftwareCursorManager *self, int32_t shift)
{
    self->nCoordShift = shift;
    self->rcScaledBounds.left = 0;
    self->rcScaledBounds.top = 0;
    int32_t right = self->rcClipBounds.right;
    if (shift < 0) {
        right >>= -shift;
    } else if (shift > 0) {
        right <<= shift;
    }
    self->rcScaledBounds.right = right;

    int32_t bottom = self->rcClipBounds.bottom;
    if (shift < 0) {
        bottom >>= -shift;
    } else if (shift > 0) {
        bottom <<= shift;
    }
    self->rcScaledBounds.bottom = bottom;
}
} // namespace

#ifdef STRAT_STANDALONE
// M128-fix-2: own copy of c_dfDIMouse (0x005378e0) + rgodf (0x00537870), whose original
// bytes sit in the zero-filled .o_resv of strat_re.exe (cursor.h has the why). Values are
// the image bytes read with Ghidra in session 307; dwType bit 0x80000000 set on the Z axis
// and buttons 3/4 exactly as in the exe. The call site cursor.cpp DIDev_SetDataFormat(
// self->pDIDevice, &g_c_dfDIMouse) is textually unchanged: &st_c_dfDIMouse is the copy.
const St_DIObjectDataFormat st_rgodf_c_dfDIMouse[7] = {
    {(const void *)0x0053ba90, 0x00, 0x00ffff03, 0}, // GUID_XAxis, DIMOUSESTATE.ldx
    {(const void *)0x0053baa0, 0x04, 0x00ffff03, 0}, // GUID_YAxis, .ldy
    {(const void *)0x0053bab0, 0x08, 0x80ffff03, 0}, // GUID_ZAxis, .ldz
    {0, 0x0c, 0x00ffff0c, 0},                        // rgbButtons[0]
    {0, 0x0d, 0x00ffff0c, 0},                        // rgbButtons[1]
    {0, 0x0e, 0x80ffff0c, 0},                        // rgbButtons[2]
    {0, 0x0f, 0x80ffff0c, 0},                        // rgbButtons[3]
};
const St_IDataFormat st_c_dfDIMouse = {0x18, 0x10, 0x02, 0x10, 7, st_rgodf_c_dfDIMouse};
#endif

static void set_show_count(int target)
{
    int c = ShowCursor(TRUE);
    while (c > target)
        c = ShowCursor(FALSE);
    while (c < target)
        c = ShowCursor(TRUE);
}

// 0x427830
// The ShowCursor drive here is NOT set_show_count(-1): the original DECREMENTED the
// counter first (00427840 PUSH 0x0 / CALL [0x00600734]) and only then compensated in
// whichever direction the result landed - CMP EAX,-1 / JGE (00427844-47): while the
// result is < -1 it shows again (00427849 PUSH 1 / CALL / CMP / JL), and 00427852
// TEST EAX,EAX / JL skips the second loop when the count is already negative: while
// the result is >= 0 it hides again (00427856-5c, JGE back-edge). set_show_count()
// calls ShowCursor(TRUE) first - that is Cursor_Restore's order (0042792a PUSH 0x1),
// not this one; both converge to -1, but the argument of call #1 differs (M144-16
// review row 0x00427830 #2, "ShowCursor arg#0 differs on call #1"). The BLANK-cursor
// SetSystemCursor block at 0x0042785e-0x004278bd is the documented intentional fix
// from the header above (A904a closed in session 188): kept omitted.
void __cdecl Cursor_Hide(void)
{
    SetCursor(NULL);
    int c = ShowCursor(FALSE);             // 00427840-42
    if (c < -1) {                          // 00427844 CMP EAX,-1 / JGE 0x00427852
        do { c = ShowCursor(TRUE); }       // 00427849-4b
        while (c < -1);                    // 0042784d-50
    } else if (c >= 0) {                   // 00427852-54 TEST EAX,EAX / JL 0x0042785e
        do { c = ShowCursor(FALSE); }      // 00427856-58
        while (c >= 0);                    // 0042785a-5c
    }
}
RE_REPLACE(0x427830, Cursor_Hide, "cursor");

// 0x4278d0
void __cdecl Cursor_Restore(void)
{
    if (g_SystemCursorsReplaced) {
        // only possible if original code ran earlier in this process; reload the user's scheme
        SystemParametersInfoA(SPI_SETCURSORS, 0, NULL, 0);
        g_SystemCursorsReplaced = 0;
    }
    set_show_count(0);
}
RE_REPLACE(0x4278d0, Cursor_Restore, "cursor");

// Repair blank system cursors left behind by a run that did not exit cleanly (the
// original Cursor_Hide replaces system cursors when it runs: STRAT_RE_DISABLE, or a
// crash of the 1998 code). Since review 2.10 (2026-11-10) re_startup calls this only
// when the run marker shows the previous run did not end cleanly (or with
// STRAT_RE_CURSOR_REPAIR=1), not on every start. re_startup runs inside DllMain, so the
// reload runs on its own thread: a new thread starts only after the loader lock is
// released, so SystemParametersInfo never runs under it.
static DWORD WINAPI cursor_repair_thread(LPVOID)
{
    BOOL ok = SystemParametersInfoA(SPI_SETCURSORS, 0, NULL, 0);
    re_log("cursor: system cursor scheme reloaded (SPI_SETCURSORS %s)", ok ? "ok" : "failed");
    return 0;
}

void Cursor_RepairSystemCursors(void)
{
    HANDLE h = CreateThread(0, 0, cursor_repair_thread, 0, 0, 0);
    if (h)
        CloseHandle(h);
}

// =====================================================================================
// Software cursor manager (M033, 0x004e1a50..0x004e2a90). Rebuilt from the original
// v1.00 code, every body re-verified against decomp/strat_all.asm in session 43.
//
// CSoftwareCursorManager (0x178 bytes; the global at 0x00574be0 holds a pointer to the
// heap object, e.g. 0x4e46fe MOV EAX,[0x00574be0]; TEST EAX,EAX) draws the animated
// cursor sprites (CCursorSprite, 0xB0 bytes, via Mem_Alloc) by hand: it saves the
// background under the sprite into two offscreen save-under surfaces, restores it before
// moving, and blits the current animation frame. A DirectInput worker thread
// (0x004e3300, not rebuilt here) polls the mouse and drives the sprite position; this
// batch is the main-thread side: construct/init, shutdown, window messages, sprite
// load/destroy/activate, and the update/blit path.
//
// The graceful worker-thread stop from [misc] inputthreadfix (previously two RE_WRAP
// hooks on 0x004e1f00/0x004e1c20 in input_fixes.cpp) now lives inside the rebuilt
// Shutdown and InitializeDirectInputAndThread below, as InputFix_GracefulStop.
// =====================================================================================

// 0x004e1a50: __thiscall(CSoftwareCursorManager *self), RET 0. Initializes CSoftwareCursorManager, critical section, and sync window message.
CSoftwareCursorManager * __attribute__((thiscall)) CSoftwareCursorManager_Ctor(CSoftwareCursorManager *self) {
    self->pDD = NULL;
    self->pPrimarySurface = NULL;
    self->pBackBuffer = NULL;
    SetRect(&self->rcSurface, 0, 0, 0, 0);
    self->unk_20 = 0;
    self->bSaveUnderBothBuffers = 0;
    self->hWakeEvent = NULL;
    self->hWorkerThread = (HANDLE)-1;
    self->bThreadExited = 1;
    self->dwWaitTimeout = 0xffffffffu;
    self->unk_8c = 0;
    self->unk_90 = 0;
    InitializeCriticalSection(&self->csLock);
    self->nLastPixelY = -1;
    self->nLastPixelX = -1;
    self->pDI = NULL;
    self->pDIDevice = NULL;
    self->nCoordShift = 0;
    self->unk_50 = 600;
    self->bCursorHidden = 1;
    self->nFixedY = 0;
    self->nFixedX = 0;
    self->pExportPixelY = 0;
    self->pExportPixelX = 0;
    self->pActiveCursor = NULL;
    self->bSaveUnder1Valid = 0;
    self->pSaveUnderSurface1 = NULL;
    SetRect(&self->rcSaveUnder1Alloc, 0, 0, 0, 0);
    self->nSaveUnder1Page = 0;
    self->pSaveUnderSurface2 = NULL;
    self->bSaveUnder2Valid = 0;
    self->nCurrentPage = 0;
    self->uSyncAcquireMsg = RegisterWindowMessageA(&g_szFastMouseSyncAcquire);
    self->nAcquireCount = 0;
    self->hWndClip = NULL;
    self->ptClientScreenOrigin.y = 0;
    self->ptClientScreenOrigin.x = 0;
    self->rcClipBounds = self->rcSurface;

    int32_t shift = self->nCoordShift;
    EnterCriticalSection(&self->csLock);
    self->nCoordShift = shift;
    self->rcScaledBounds.left = 0;
    self->rcScaledBounds.top = 0;
    int32_t right = self->rcClipBounds.right;
    if (shift < 0) {
        right >>= -shift;
    } else if (shift > 0) {
        right <<= shift;
    }
    self->rcScaledBounds.right = right;

    int32_t bottom = self->rcClipBounds.bottom;
    if (shift < 0) {
        bottom >>= -shift;
    } else if (shift > 0) {
        bottom <<= shift;
    }
    self->rcScaledBounds.bottom = bottom;
    LeaveCriticalSection(&self->csLock);

    self->unk_15c[0] = 0;
    self->unk_15c[1] = 0;
    self->unk_15c[2] = 0;
    // original: word store zeroes +0x158..+0x159, byte store zeroes +0x15A;
    // the byte at +0x15B (bButtonStates[3]) is never written by the ctor
    self->bButtonStates[0] = 0;
    self->bButtonStates[1] = 0;
    self->bButtonStates[2] = 0;
    self->unk_168[0] = 0;
    self->unk_168[1] = 0;
    self->unk_168[2] = 0;
    self->szFilenameSuffix[0] = '\0';
    return self;
}
RE_REPLACE_SIG(0x004e1a50, CSoftwareCursorManager_Ctor, "cursor", "53555633db");

// 0x004e1c00: __thiscall(CSoftwareCursorManager *self), RET 0. Shuts down CSoftwareCursorManager and deletes its critical section.
void __attribute__((thiscall)) CSoftwareCursorManager_Dtor(CSoftwareCursorManager *self) {
    CSoftwareCursorManager_Shutdown(self);
    DeleteCriticalSection(&self->csLock);
}
RE_REPLACE_SIG(0x004e1c00, CSoftwareCursorManager_Dtor, "cursor", "568bf1e8f8");

// 0x004e1c20: __thiscall(CSoftwareCursorManager *self, HINSTANCE hInst, HWND hWnd, IDirectDraw2 *pDD, IDirectDrawSurface2 *pPrimarySurface), RET 0x10. Initializes DirectInput mouse device, wake event, and cursor worker thread.
int __attribute__((thiscall)) CSoftwareCursorManager_InitializeDirectInputAndThread(
    CSoftwareCursorManager *self,
    HINSTANCE hInst,
    HWND hWnd,
    IDirectDraw2 *pDD,
    IDirectDrawSurface2 *pPrimarySurface)
{
    // [misc] inputthreadfix: stop a still-running old worker thread before the stop
    // block below (was an RE_WRAP hook on this VA in input_fixes.cpp).
    InputFix_GracefulStop((uintptr_t)self);
    InterlockedExchange(&s_bAppInactiveOrMinimized, 0);
    InterlockedExchange(&s_bPendingBoundsRecalc, 0);

    self->hWndMain = hWnd;
    self->pDD = pDD;
    EnterCriticalSection(&self->csLock);
    self->pPrimarySurface = pPrimarySurface;
    if (pPrimarySurface == NULL) {
        SetRect(&self->rcSurface, 0, 0, 0, 0);
    } else {
        DDrawUtil_GetSurfaceRect(pPrimarySurface, &self->rcSurface);
    }

    if (self->hWndClip == NULL) {
        self->ptClientScreenOrigin.y = 0;
        self->ptClientScreenOrigin.x = 0;
        self->rcClipBounds = self->rcSurface;
    } else {
        GetClientRect(self->hWndClip, &self->rcClipBounds);
        self->ptClientScreenOrigin.y = self->rcClipBounds.top;
        self->ptClientScreenOrigin.x = self->rcClipBounds.left;
        ClientToScreen(self->hWndClip, &self->ptClientScreenOrigin);
    }

    CSoftwareCursorManager_SetCoordinateShiftScale(self, self->nCoordShift);
    LeaveCriticalSection(&self->csLock);

    self->bSaveUnder1Valid = 0;
    if (self->pDD == NULL) {
        return 0;
    }

    if (DirectInputCreateA_Thunk(hInst, 0x0500, (void **)&self->pDI, NULL) != 0) {
        return 0;
    }

    ShowCursor(FALSE);
    CSoftwareCursorManager_SetActiveCursorSprite(self, NULL);
    SetCursorPos(0x1000, 0x1000);

    if (DInput_CreateDevice(self->pDI, &g_GUID_SysMouse, &self->pDIDevice, NULL) != 0) {
        return 0;
    }
    if (DIDev_SetDataFormat(self->pDIDevice, &g_c_dfDIMouse) != 0) {
        return 0;
    }
    if (DIDev_SetCooperativeLevel(self->pDIDevice, hWnd, 5) != 0) {
        return 0;
    }

    ShowCursor(FALSE);
    CSoftwareCursorManager_SetActiveCursorSprite(self, NULL);
    SetCursorPos(0x1000, 0x1000);

    if (self->pDD == NULL) {
        return 0;
    }

    if (self->hWakeEvent != NULL) {
        if (self->hWorkerThread != (HANDLE)-1) {
            DWORD deadline = imp_timeGetTime() + 1500;
            self->bStopThread = 1;
            SetEvent(self->hWakeEvent);
            if (self->bThreadExited == 0) {
                do {
                    if (imp_timeGetTime() >= deadline) {
                        break;
                    }
                } while (self->bThreadExited == 0);
            }
        }
        if (self->hWakeEvent != NULL) {
            CloseHandle(self->hWakeEvent);
            self->hWakeEvent = NULL;
        }
    }

    HANDLE hEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    self->hWakeEvent = hEvent;
    if (hEvent == NULL) {
        return 0;
    }

    if (DIDev_SetEventNotification(self->pDIDevice, hEvent) != 0) {
        return 0;
    }

    if (self->pDIDevice != NULL) {
        DIDev_Acquire(self->pDIDevice);
        self->nAcquireCount++;
    }

    self->bStopThread = 0;
    self->bThreadExited = 0;
    if (g_cursor_headless_lockstep) {
        extern CSoftwareCursorManager *volatile g_headless_cursor_mgr;
        InterlockedExchangePointer((void *volatile *)&g_headless_cursor_mgr, self);
    }
    HANDLE hThread = (HANDLE)CRT_beginthread(CSoftwareCursorManager_WorkerThreadProc, 0, self);
    self->hWorkerThread = hThread;
    if (hThread == (HANDLE)-1) {
        return 0;
    }

    SetThreadPriority(hThread, THREAD_PRIORITY_ABOVE_NORMAL);
    return 1;
}
RE_REPLACE_SIG(0x004e1c20, CSoftwareCursorManager_InitializeDirectInputAndThread, "cursor", "8b44240853");

// M127d-4: 0x004e3300 CSoftwareCursorManager_WorkerThreadProc - the DirectInput worker
// thread body, rebuilt from decomp/strat_all.asm read IN FULL this session (asm.py slices
// 0x004e3300-0x3358, 0x004e3350-0x3548, 0x004e3548-0x3579). NO HOOK (check_hooks.py rule
// (a) - Ghidra has only LAB_004e3300; extra_entries.tsv is owner-only, RE_NOTES "Checker
// proposals"): the create site above calls this C body through crt_beginthread (the old
// Sys_ThreadCreate 0x005287c0 bridge, cursor.h:216), so the M033/M16 stop protocol
// (bStopThread / hWakeEvent / bThreadExited + the input_fixes.cpp graceful stop) meets a
// body that reads the flags with ordinary C loads, like the original's plain CMPs.
// Body map (every branch from the asm):
//   004e330d: stop flag set -> straight to the exit; loop head 004e3319:
//   WaitForSingleObject(IAT [0x00600574]; handle +0x130, timeout +0x088 - import names
//   per docs/subsystems/msound_map.md line 173); 004e332d stop re-check; WAIT_TIMEOUT
//   (0x102, 004e3339) and NULL pDIDevice (004e3347) jump to the draw block 004e346b;
//   004e334f-59: vtable slot +0x24 (index 9) as stdcall-with-pushed-this
//   (dev, 0x10, 16-byte DIMOUSESTATE at [ESP+0x1c]; the PUSH ECX / LEA ECX pair leaves
//   ECX = buffer, not dev - the repo's COM model, cursor.h:227); 004e335c:
//   g_bUseAltInputBuffer [0x005eeffc] == 0 -> accumulate dx/dy into nFixedX/Y (+0x70/74,
//   004e3364-7d), SIGNED clamp to [0, rcScaledBounds.right/bottom (+0x120/+0x124)]
//   (004e3380 JGE / 004e338f JLE / 004e3396 / 004e33a5), then SyncSharedPosition
//   (0x00428260, rebuilt in d3dapp.cpp, CALL 004e33aa); 004e33b1: timeGetTime
//   (IAT [0x006007b0]) into the prologue's ARG slot (ESP0+4: 3 pushes precede the
//   [ESP+0x2c] arg load, so the frame's arg slot is the 1998 compiler's private scratch
//   here - a local in C); 004e33c6-0x438: buttons b=0,1,2 (left/right/middle): new byte
//   from DIMOUSESTATE buttons[b] ([ESP+0x28+b]) vs old at +0x158+b: on change post
//   kButtonMsgUpDown[(pressed?1:0)+b*2] via CSoftwareCursorManager_PostMouseEventToWindow
//   (0x004e3580, thiscall RET 4 - no ADD ESP at 004e33ec); the tables' contents
//   (WM_* messages) were read from the image this session (Ghidra read_memory
//   0x0056bbc8: 0202,0201,0205,0204,0208,0207 / 0x0056bbe0: 0203,0206,0209);
//   new!=0 (004e33f2): dwNow < (unsigned) click deadline unk_168[b] -> post the DBLCLK
//   message and clear the deadline (004e340b-15), else deadline = dwNow + unk_50
//   (600 at init, cursor.h:74); new!=0 -> click flag unk_15c[b] = 1 (004e341c-24);
//   004e343a-4a: store buttons word [0,1] + byte [2] at +0x158 (byte 3 untouched);
//   004e3450-65: fresh timeGetTime; (unsigned) now < unk_8c -> jump to the loop tail
//   004e354e (draw skipped), else unk_8c = now + 100; draw block 004e346b-0x3548:
//   EnterCriticalSection (IAT [0x0060058c], msound_map.md line 174) on &csLock(+0x140);
//   arg slot := unk_90 read at 004e347e (the dwNow above is dead past the buttons loop);
//   pixX/pixY = FixedToPixel(0x00428220) of nFixedX/nFixedY (004e348f/0x349e);
//   pActiveCursor(+0x5c) != 0 (004e34aa) + fresh timeGetTime (004e34b0): while
//   nNumFrames(+0x9c) > 1 (004e34bc JLE): now >= dwNextFrameTime(+0xac) advances
//   nCurrentFrame(+0xa0) with the wrap ONLY at == nNumFrames (004e34d2 JNZ / 004e34dc)
//   and dwNextFrameTime += dwFrameDelayMs(+0xa8) (004e34e6-ec), flag EBX=1 (004e34f4),
//   and the loop exits only via the now < next test (a zero delay spins there in the
//   original too - kept); EBX set (004e34fd JNZ) skips the idle test: else draw when
//   unk_90 != 0 (004e3505) or pixX/pixY differ from nLastPixelX/Y(+0x78/7c) (004e3509-
//   0x351d); draw = SaveUnderAndDraw(self, pPrimarySurface(+0x08), 1, 1) (0x00427e10
//   RET 0xc, 004e351f-2a) + record nLastPixelX/Y (004e352f-3a); both paths: unk_90 = 0
//   (004e353e) and LeaveCriticalSection (IAT [0x00600618]); loop tail 004e354e-58: stop
//   flag 0 -> back to the wait; exit 004e355e-79: bThreadExited(+0x138)=1,
//   hWorkerThread(+0x134)=-1, epilogue + bare RET (cdecl).
// RE_SELFTEST_SKIP(0x004e3300): thread body waiting on a real DirectInput device event
// and a CRITICAL_SECTION; not testable headless. First real check = a runtime run with
// STRAT_RE_TRACE... / the W11 close-out (owner); never "self-tested".
void __attribute__((thiscall)) CSoftwareCursorManager_SyncSharedPosition(CSoftwareCursorManager *self); // 0x00428260, d3dapp.cpp:12494

static const uint32_t kButtonMsgUpDown[6] = {  // 0x0056bbc8, Ghidra read_memory 2026-11-15
    WM_LBUTTONUP,     WM_LBUTTONDOWN,
    WM_RBUTTONUP,     WM_RBUTTONDOWN,
    WM_MBUTTONUP,     WM_MBUTTONDOWN,
};
static const uint32_t kButtonMsgDblClk[3] = {  // 0x0056bbe0, same read
    WM_LBUTTONDBLCLK, WM_RBUTTONDBLCLK, WM_MBUTTONDBLCLK,
};

extern "C" volatile int g_cursor_headless_lockstep = 0;
CSoftwareCursorManager *volatile g_headless_cursor_mgr = NULL;

static void CSoftwareCursorManager_RunDrawBlock(CSoftwareCursorManager *self)
{
    EnterCriticalSection(&self->csLock);                // 004e3471-72
    if (InterlockedExchange(&s_bPendingBoundsRecalc, 0) != 0) {
        RecomputeScaledBoundsLocked(self, self->nCoordShift);
    }
    uint32_t dwNow = (uint32_t)self->unk_90;            // 004e347e + 004e348b
    int32_t pixX = CSoftwareCursorManager_FixedToPixel(self, self->nFixedX); // 004e348f
    int32_t pixY = CSoftwareCursorManager_FixedToPixel(self, self->nFixedY); // 004e349e
    bool bDraw = false;                                 // EBX (004e34ae XOR)
    CCursorSprite *spr = self->pActiveCursor;           // 004e34a3
    if (spr != NULL) {
        uint32_t now = imp_timeGetTime();               // 004e34b0
        if (spr->nNumFrames > 1) {                      // 004e34bc JLE 0x34fd
            for (;;) {                                  // 004e34c1
                if (now < spr->dwNextFrameTime) break;  // 004e34c7 JC
                ++spr->nCurrentFrame;                   // 004e34cb-d4
                if (spr->nCurrentFrame == spr->nNumFrames)
                    spr->nCurrentFrame = 0;             // 004e34dc (only ==)
                spr->dwNextFrameTime += spr->dwFrameDelayMs; // 004e34e6-ec
                bDraw = true;                           // 004e34f4
                if (spr->nNumFrames <= 1) break;        // 004e34f9 JG loops
            }
        }
    }
    if (!bDraw) {                                       // 004e34fd
        if (dwNow != 0) bDraw = true;                   // 004e3505
        else if (pixX != self->nLastPixelX ||
                 pixY != self->nLastPixelY) bDraw = true; // 004e3509-1d
    }
    if (bDraw) {                                        // 004e351f
        bool skipDraw = false;
        if (CursorAltTabFix()) {
            if (s_bAppInactiveOrMinimized != 0 ||
                self->pPrimarySurface == NULL ||
                (self->hWndMain != NULL && IsIconic(self->hWndMain)) ||
                DDSurf_IsLost(self->pPrimarySurface) != 0) {
                skipDraw = true;
            }
        }
        if (skipDraw) {
            self->nLastPixelX = -1;
            self->bSaveUnder1Valid = 0;
        } else {
            CSoftwareCursorManager_SaveUnderAndDraw(self, self->pPrimarySurface, 1, 1);
            self->nLastPixelX = pixX;                   // 004e352f-3a
            self->nLastPixelY = pixY;
        }
    }
    self->unk_90 = 0;                                   // 004e353e
    LeaveCriticalSection(&self->csLock);                // 004e353d/0x3548
}

extern "C" void CSoftwareCursorManager_HeadlessStep(void)
{
    CSoftwareCursorManager *mgr = g_headless_cursor_mgr;
    if (mgr != NULL && mgr->bStopThread == 0) {
        CSoftwareCursorManager_RunDrawBlock(mgr);
    }
}

extern "C" void __cdecl CSoftwareCursorManager_WorkerThreadProc(void *arg)
{
    CSoftwareCursorManager *self = (CSoftwareCursorManager *)arg;  // 004e3306 (3 pushes in flight)
    if (g_cursor_headless_lockstep) {
        InterlockedExchangePointer((void *volatile *)&g_headless_cursor_mgr, self);
        while (self->bStopThread == 0) {
            WaitForSingleObject(self->hWakeEvent, INFINITE);
        }
        InterlockedCompareExchangePointer((void *volatile *)&g_headless_cursor_mgr, NULL, self);
        self->bThreadExited = 1;
        self->hWorkerThread = (HANDLE)(uintptr_t)0xffffffff;
        return;
    }
    struct { int32_t dx, dy, dz; uint8_t buttons[4]; } ms;         // 0x10 at [ESP+0x1c]
    uint32_t dwNow;                    // arg-slot local: 004e33b7 (time) / 004e348b (unk_90)

    if (self->bStopThread == 0) {                                   // 004e330d
        for (;;) {                                                  // 004e3319
            DWORD wait = WaitForSingleObject(self->hWakeEvent, self->dwWaitTimeout);
            if (self->bStopThread != 0) break;                      // 004e332d
            if (wait != WAIT_TIMEOUT && self->pDIDevice != NULL) {  // 004e3339 / 004e3347
                ((HRESULT (__stdcall *)(IDirectInputDeviceA *, DWORD, void *))
                    (*(void ***)self->pDIDevice)[0x24 / 4])(self->pDIDevice, 0x10, &ms); // 004e3359
                if (g_bUseAltInputBuffer == 0) {                    // 004e335c
                    self->nFixedX += ms.dx;
                    self->nFixedY += ms.dy;                         // 004e3364-7d
                    if (self->nFixedX < 0) self->nFixedX = 0;       // 004e3380
                    else if (self->nFixedX > self->rcScaledBounds.right)
                        self->nFixedX = self->rcScaledBounds.right; // 004e3387-91
                    if (self->nFixedY < 0) self->nFixedY = 0;       // 004e3394
                    else if (self->nFixedY > self->rcScaledBounds.bottom)
                        self->nFixedY = self->rcScaledBounds.bottom;// 004e339d-a7
                    CSoftwareCursorManager_SyncSharedPosition(self);// 004e33aa
                }
                dwNow = imp_timeGetTime();                          // 004e33b1
                for (int b = 0; b < 3; b++) {                       // EBX 0x56bbe0..ec
                    uint8_t neu = ms.buttons[b];
                    if (neu != self->bButtonStates[b]) {            // 004e33d1
                        CSoftwareCursorManager_PostMouseEventToWindow(self,
                            (UINT)kButtonMsgUpDown[(neu != 0 ? 1 : 0) + b * 2]);
                        if (neu != 0) {                             // 004e33f2
                            if (dwNow < self->unk_168[b]) {         // 004e33fd JC
                                CSoftwareCursorManager_PostMouseEventToWindow(
                                    self, (UINT)kButtonMsgDblClk[b]);
                                self->unk_168[b] = 0;               // 004e3415
                            } else {
                                self->unk_168[b] = dwNow + (uint32_t)self->unk_50;
                            }
                        }
                    }
                    if (neu != 0) self->unk_15c[b] = 1;             // 004e341c-24
                }
                self->bButtonStates[0] = ms.buttons[0];             // word 004e343a-44
                self->bButtonStates[1] = ms.buttons[1];
                self->bButtonStates[2] = ms.buttons[2];             // byte 004e344a
                uint32_t now2 = imp_timeGetTime();                  // 004e3450
                if (now2 < (uint32_t)self->unk_8c) goto loopTail;   // 004e345c JC
                self->unk_8c = (int32_t)(now2 + 100);               // 004e3462-65
            }
            CSoftwareCursorManager_RunDrawBlock(self);
        loopTail:                                                   // 004e354e
            if (self->bStopThread != 0) break;                      // 004e3556
        }
    }
    self->bThreadExited = 1;                                        // 004e355e
    self->hWorkerThread = (HANDLE)(uintptr_t)0xffffffff;            // 004e3568
}

// 0x004e1e80: __thiscall(CSoftwareCursorManager *self, int shift), RET 0x4. Sets fixed-point coordinate shift factor and updates scaled bounds.
int __attribute__((thiscall)) CSoftwareCursorManager_SetCoordinateShiftScale(CSoftwareCursorManager *self, int shift) {
    EnterCriticalSection(&self->csLock);
    int32_t right = self->rcClipBounds.right;
    self->nCoordShift = shift;
    self->rcScaledBounds.left = 0;
    self->rcScaledBounds.top = 0;
    if (shift < 0) {
        right >>= -shift;
    } else if (shift > 0) {
        right <<= shift;
    }
    self->rcScaledBounds.right = right;

    int32_t bottom = self->rcClipBounds.bottom;
    if (shift < 0) {
        bottom >>= -shift;
    } else if (shift > 0) {
        bottom <<= shift;
    }
    self->rcScaledBounds.bottom = bottom;
    LeaveCriticalSection(&self->csLock);
    return 1;
}
RE_REPLACE_SIG(0x004e1e80, CSoftwareCursorManager_SetCoordinateShiftScale, "cursor", "53568bf18d");

// 0x004e1f00: __thiscall(CSoftwareCursorManager *self), RET 0. Stops worker thread, unacquires DirectInput mouse, and releases save-under surfaces.
void __attribute__((thiscall)) CSoftwareCursorManager_Shutdown(CSoftwareCursorManager *self) {
    // [misc] inputthreadfix: graceful worker-thread stop before the stock spin below
    // (was an RE_WRAP hook on this VA in input_fixes.cpp).
    InputFix_GracefulStop((uintptr_t)self);

    CSoftwareCursorManager_SetActiveCursorSprite(self, NULL);

    if (self->pSaveUnderSurface1 != NULL) {
        COM_Release(self->pSaveUnderSurface1);
    }
    self->pSaveUnderSurface1 = NULL;
    self->bSaveUnder1Valid = 0;

    if (self->pSaveUnderSurface2 != NULL) {
        COM_Release(self->pSaveUnderSurface2);
    }
    self->pSaveUnderSurface2 = NULL;

    if (self->hWorkerThread != (HANDLE)-1) {
        DWORD deadline = imp_timeGetTime() + 1500;
        self->bStopThread = 1;
        SetEvent(self->hWakeEvent);
        if (self->bThreadExited == 0) {
            do {
                if (imp_timeGetTime() >= deadline) {
                    break;
                }
            } while (self->bThreadExited == 0);
        }
    }
    InterlockedCompareExchangePointer((void *volatile *)&g_headless_cursor_mgr, NULL, self);

    if (self->hWakeEvent != NULL) {
        CloseHandle(self->hWakeEvent);
        self->hWakeEvent = NULL;
    }

    while (self->nAcquireCount != 0) {
        if (self->pDIDevice != NULL) {
            DIDev_Unacquire(self->pDIDevice);
            self->nAcquireCount--;
        }
    }

    if (self->pDIDevice != NULL) {
        COM_Release(self->pDIDevice);
        self->pDIDevice = NULL;
    }
    if (self->pDI != NULL) {
        COM_Release(self->pDI);
        self->pDI = NULL;
    }
}
RE_REPLACE_SIG(0x004e1f00, CSoftwareCursorManager_Shutdown, "cursor", "53555633ed");

// 0x004e1ff0: __thiscall(CSoftwareCursorManager *self, HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam), RET 0x10. Handles window messages for mouse clipping and acquire/unacquire.
void __attribute__((thiscall)) CSoftwareCursorManager_HandleWindowMessage(
    CSoftwareCursorManager *self,
    HWND hWnd,
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam)
{
    if (self->pDD == NULL) {
        return;
    }

    if (uMsg == self->uSyncAcquireMsg) {
        if (self->pDIDevice == NULL) {
            return;
        }
        if (lParam != 0) {
            DIDev_Acquire(self->pDIDevice);
            self->nAcquireCount++;
        } else {
            DIDev_Unacquire(self->pDIDevice);
            self->nAcquireCount--;
        }
        return;
    }

    if (uMsg <= 0x0112) {
        if (uMsg == 0x0112) { // WM_SYSCOMMAND
            if (IsWindow(hWnd) && self->nAcquireCount == 0) {
                if (self->pDIDevice != NULL) {
                    DIDev_Acquire(self->pDIDevice);
                    self->nAcquireCount++;
                }
                return;
            }
            if (!IsWindow(hWnd) && self->nAcquireCount != 0) {
                if (self->pDIDevice != NULL) {
                    DIDev_Unacquire(self->pDIDevice);
                    self->nAcquireCount--;
                }
            }
            return;
        }

        if (uMsg == 0x0003 || uMsg == 0x0005) { // WM_MOVE or WM_SIZE
            if (CursorAltTabFix() && uMsg == 0x0005) {
                if (wParam == SIZE_MINIMIZED) {
                    InterlockedExchange(&s_bAppInactiveOrMinimized, 1);
                } else if (!IsIconic(hWnd) &&
                           (GetActiveWindow() == hWnd || GetForegroundWindow() == hWnd)) {
                    InterlockedExchange(&s_bAppInactiveOrMinimized, 0);
                }
            }
            if (self->hWndClip == NULL) {
                self->ptClientScreenOrigin.y = 0;
                self->ptClientScreenOrigin.x = 0;
                self->rcClipBounds = self->rcSurface;
            } else {
                GetClientRect(self->hWndClip, &self->rcClipBounds);
                self->ptClientScreenOrigin.y = self->rcClipBounds.top;
                self->ptClientScreenOrigin.x = self->rcClipBounds.left;
                ClientToScreen(self->hWndClip, &self->ptClientScreenOrigin);
            }

            int32_t shift = self->nCoordShift;
            if (CursorAltTabFix()) {
                if (!TryEnterCsCompat(&self->csLock)) {
                    InterlockedExchange(&s_bPendingBoundsRecalc, 1);
                    if (self->hWakeEvent != NULL) {
                        SetEvent(self->hWakeEvent);
                    }
                    return;
                }
                InterlockedExchange(&s_bPendingBoundsRecalc, 0);
                RecomputeScaledBoundsLocked(self, shift);
                LeaveCriticalSection(&self->csLock);
                return;
            }
            EnterCriticalSection(&self->csLock);
            RecomputeScaledBoundsLocked(self, shift);
            LeaveCriticalSection(&self->csLock);
            return;
        }

        if (uMsg == 0x0006) { // WM_ACTIVATE
            uint16_t fActive = (uint16_t)wParam;
            int bActive = (fActive == 1 || fActive == 2) ? 1 : 0;
            if (CursorAltTabFix()) {
                if (HIWORD(wParam) != 0) {
                    bActive = 0; // minimized: do not acquire while minimized
                }
                InterlockedExchange(&s_bAppInactiveOrMinimized, bActive ? 0 : 1);
            }
            if (self->pDIDevice == NULL) {
                return;
            }
            if (bActive != 0) {
                DIDev_Acquire(self->pDIDevice);
                self->nAcquireCount++;
            } else {
                DIDev_Unacquire(self->pDIDevice);
                self->nAcquireCount--;
            }
        }
        return;
    }

    switch (uMsg) {
    case 0x0211: // WM_ENTERMENULOOP
    case 0x0231: // WM_ENTERSIZEMOVE
        if (self->pDIDevice != NULL) {
            DIDev_Unacquire(self->pDIDevice);
            self->nAcquireCount--;
        }
        break;

    case 0x0212: // WM_EXITMENULOOP
    case 0x0232: // WM_EXITSIZEMOVE
        {
            HWND hActive = GetActiveWindow();
            PostMessageA(hWnd, self->uSyncAcquireMsg, 0, (LPARAM)(hActive == hWnd));
        }
        break;

    default:
        break;
    }
}
RE_REPLACE_SIG(0x004e1ff0, CSoftwareCursorManager_HandleWindowMessage, "cursor", "5355568bf1");

// 0x004e2240: __thiscall(CSoftwareCursorManager *self, const char *suffix), RET 0x4. Sets optional filename suffix (+0x24) for cursor sprite loading.
void __attribute__((thiscall)) CSoftwareCursorManager_SetCursorFilenameSuffix(CSoftwareCursorManager *self, const char *suffix) {
    if (suffix == NULL) {
        self->szFilenameSuffix[0] = '\0';
        return;
    }
    CRT_strncpy(self->szFilenameSuffix, suffix, 0x1f);
    self->szFilenameSuffix[0x1f] = '\0';
}
RE_REPLACE_SIG(0x004e2240, CSoftwareCursorManager_SetCursorFilenameSuffix, "cursor", "8b44240456");

// 0x004e2270: __thiscall(CSoftwareCursorManager *self, const char *filename, COLORREF colorKey, int numFrames, int frameDelayMs, int hotspotX, int hotspotY), RET 0x18. Allocates CCursorSprite and loads its bitmap surface and hotspot.
CCursorSprite * __attribute__((thiscall)) CSoftwareCursorManager_LoadAnimatedCursor(
    CSoftwareCursorManager *self,
    const char *filename,
    COLORREF colorKey,
    int numFrames,
    int frameDelayMs,
    int hotspotX,
    int hotspotY)
{
    if (self->pDD == NULL) {
        return NULL;
    }

    char suffixedName[128];
    strcpy(suffixedName, filename);
    strcat(suffixedName, self->szFilenameSuffix);

    CCursorSprite *pSprite = (CCursorSprite *)Mem_Alloc(sizeof(CCursorSprite));
    if (pSprite != NULL) {
        pSprite->pSurface = NULL;
        if (self->pDD != NULL) {
            IDirectDrawSurface2 *pSurf = DDrawUtil_LoadBitmapSurface(self->pDD, suffixedName, 1, 0, 0);
            pSprite->pSurface = pSurf;
            if (pSurf != NULL) {
                DDrawUtil_GetSurfaceRect(pSurf, &pSprite->rcFrame);
                CRT_strncpy(pSprite->szFilename, suffixedName, 0x7f);
                pSprite->szFilename[0x7f] = '\0';
                DDrawUtil_SetColorKey(pSprite->pSurface, colorKey);
                pSprite->nNumFrames = numFrames;
                int32_t frameH = pSprite->rcFrame.bottom / numFrames;
                pSprite->nCurrentFrame = 0;
                pSprite->rcFrame.bottom = frameH;
                pSprite->nFrameHeight = frameH;
                pSprite->dwFrameDelayMs = (uint32_t)frameDelayMs;
                pSprite->dwNextFrameTime = imp_timeGetTime() + pSprite->dwFrameDelayMs;
                pSprite->nHotspotX = (hotspotX >= 0) ? hotspotX : (pSprite->rcFrame.right >> 1);
                pSprite->nHotspotY = (hotspotY >= 0) ? hotspotY : (pSprite->rcFrame.bottom >> 1);
            }
        }
    }

    if (pSprite != NULL) {
        if (pSprite->pSurface == NULL) {
            Mem_Free(pSprite);
            pSprite = NULL;
        }
        if (pSprite != NULL) {
            return pSprite;
        }
    }

    if (self->szFilenameSuffix[0] == '\0') {
        return pSprite;
    }

    pSprite = (CCursorSprite *)Mem_Alloc(sizeof(CCursorSprite));
    if (pSprite != NULL) {
        pSprite->pSurface = NULL;
        if (self->pDD != NULL) {
            IDirectDrawSurface2 *pSurf = DDrawUtil_LoadBitmapSurface(self->pDD, filename, 1, 0, 0);
            pSprite->pSurface = pSurf;
            if (pSurf != NULL) {
                DDrawUtil_GetSurfaceRect(pSurf, &pSprite->rcFrame);
                CRT_strncpy(pSprite->szFilename, filename, 0x7f);
                pSprite->szFilename[0x7f] = '\0';
                DDrawUtil_SetColorKey(pSprite->pSurface, colorKey);
                pSprite->nNumFrames = numFrames;
                int32_t frameH = pSprite->rcFrame.bottom / numFrames;
                pSprite->nCurrentFrame = 0;
                pSprite->dwFrameDelayMs = (uint32_t)frameDelayMs;
                pSprite->rcFrame.bottom = frameH;
                pSprite->nFrameHeight = frameH;
                pSprite->dwNextFrameTime = imp_timeGetTime() + pSprite->dwFrameDelayMs;
                pSprite->nHotspotX = (hotspotX >= 0) ? hotspotX : (pSprite->rcFrame.right >> 1);
                pSprite->nHotspotY = (hotspotY >= 0) ? hotspotY : (pSprite->rcFrame.bottom >> 1);
            }
        }
    }

    if (pSprite != NULL) {
        if (pSprite->pSurface != NULL) {
            return pSprite;
        }
        Mem_Free(pSprite);
    }

    return NULL;
}
RE_REPLACE_SIG(0x004e2270, CSoftwareCursorManager_LoadAnimatedCursor, "cursor", "81ec840000");

// 0x004e24f0: __thiscall(CSoftwareCursorManager *self, CCursorSprite *pSprite), RET 0x4. Deselects and frees a CCursorSprite and its surface.
int __attribute__((thiscall)) CSoftwareCursorManager_DestroyCursorSprite(CSoftwareCursorManager *self, CCursorSprite *pSprite) {
    if (pSprite != NULL) {
        if (pSprite == self->pActiveCursor) {
            CSoftwareCursorManager_SetActiveCursorSprite(self, NULL);
        }
        if (pSprite->pSurface != NULL) {
            COM_Release(pSprite->pSurface);
        }
        Mem_Free(pSprite);
    }
    return 1;
}
RE_REPLACE_SIG(0x004e24f0, CSoftwareCursorManager_DestroyCursorSprite, "cursor", "568b742408");

// 0x004e2530: __thiscall(CSoftwareCursorManager *self, CCursorSprite *pSprite), RET 0x4. Switches active cursor sprite and reallocates save-under surfaces if needed.
int __attribute__((thiscall)) CSoftwareCursorManager_SetActiveCursorSprite(CSoftwareCursorManager *self, CCursorSprite *pSprite) {
    EnterCriticalSection(&self->csLock);

    if (self->pActiveCursor != NULL && self->pActiveCursor == pSprite) {
        CSoftwareCursorManager_SetHidden(self, 0);
        LeaveCriticalSection(&self->csLock);
        return 1;
    }

    if (self->pActiveCursor != NULL && self->bCursorHidden != 1) {
        self->bCursorHidden = 1;
        EnterCriticalSection(&self->csLock);
        self->nLastPixelX = -1;
        CSoftwareCursorManager_UpdateAndBlitCursor(self, self->pPrimarySurface, 0, 1);
        LeaveCriticalSection(&self->csLock);
    }

    self->pActiveCursor = pSprite;
    if (pSprite == NULL) {
        self->dwWaitTimeout = 0xffffffffu;
        SetEvent(self->hWakeEvent);
        if (self->bCursorHidden != 1) {
            self->bCursorHidden = 1;
            EnterCriticalSection(&self->csLock);
            self->nLastPixelX = -1;
            CSoftwareCursorManager_UpdateAndBlitCursor(self, self->pPrimarySurface, 0, 1);
            LeaveCriticalSection(&self->csLock);
        }
        LeaveCriticalSection(&self->csLock);
        return 1;
    }

    if (pSprite->pSurface != NULL && DDSurf_IsLost(pSprite->pSurface) != 0) {
        DDrawUtil_ReLoadBitmapSurface(pSprite->pSurface, pSprite->szFilename);
    }

    pSprite->nCurrentFrame = 0;
    pSprite->dwNextFrameTime = imp_timeGetTime() + pSprite->dwFrameDelayMs;

    CCursorSprite *pCur = self->pActiveCursor;
    uint32_t timeout = (pCur->nNumFrames == 1) ? 0xffffffffu : pCur->dwFrameDelayMs;
    self->dwWaitTimeout = timeout;
    if (timeout != 0xffffffffu) {
        if ((timeout & 0xfffffffeu) <= 0x42u) {
            timeout = 0x21u;
        } else {
            timeout >>= 1;
        }
        self->dwWaitTimeout = timeout;
    }

    self->rcCursorFrame = pCur->rcFrame;
    if (self->pSaveUnderSurface1 == NULL || !EqualRect(&self->rcSaveUnder1Alloc, &self->rcCursorFrame)) {
        if (self->bSaveUnder1Valid != 0) {
            if ((self->nCurrentPage == self->nSaveUnder1Page || self->bSaveUnderBothBuffers != 0) &&
                self->pSaveUnderSurface1 != NULL)
            {
                IDirectDrawSurface2 *pTarget = (self->nCurrentPage == self->nSaveUnder1Page)
                    ? self->pPrimarySurface
                    : self->pBackBuffer;
                if (DDSurf_IsLost(self->pSaveUnderSurface1) != 0) {
                    DDSurf_Restore(self->pSaveUnderSurface1);
                } else if (pTarget != NULL) {
                    // original inlines the 16-try Blt loop here (0x004e2710..0x004e2745);
                    // 0x004e2880 uses the shared CSoftwareCursorManager_RetryBltSurface.
                    int retries = 16;
                    do {
                        if (DDSurf_Blt(pTarget, &self->rcSaveUnder1Dst, self->pSaveUnderSurface1, &self->rcSaveUnder1Src, 0x01000000, NULL) == 0) {
                            break;
                        }
                        retries--;
                    } while (retries > 0);
                }
            }
            self->bSaveUnder1Valid = 0;
        }

        if (self->pSaveUnderSurface1 != NULL) {
            COM_Release(self->pSaveUnderSurface1);
        }
        self->pSaveUnderSurface1 = DDrawUtil_CreateOffscreenSurface(self->pDD, self->rcCursorFrame.right, self->rcCursorFrame.bottom, 1);
        self->bSaveUnder1Valid = 0;
        self->rcSaveUnder1Alloc = self->rcCursorFrame;

        if (self->pSaveUnderSurface2 != NULL) {
            COM_Release(self->pSaveUnderSurface2);
        }
        self->pSaveUnderSurface2 = DDrawUtil_CreateOffscreenSurface(self->pDD, self->rcCursorFrame.right, self->rcCursorFrame.bottom, 1);
        self->bSaveUnder2Valid = 0;
    }

    if (self->bCursorHidden != 0) {
        self->bCursorHidden = 0;
        EnterCriticalSection(&self->csLock);
        IDirectDrawSurface2 *pPrimary = self->pPrimarySurface;
        self->nLastPixelX = -1;
        POINT pt;
        CSoftwareCursorManager_GetPixelPosition(self, &pt);
        if ((self->pActiveCursor != NULL && CSoftwareCursorSprite_AdvanceAnimation(self->pActiveCursor) != 0) ||
            self->nLastPixelX != pt.x ||
            self->nLastPixelY != pt.y)
        {
            CSoftwareCursorManager_SaveUnderAndDraw(self, pPrimary, 1, 1);
            self->nLastPixelX = pt.x;
            self->nLastPixelY = pt.y;
        }
        LeaveCriticalSection(&self->csLock);
    }

    LeaveCriticalSection(&self->csLock);
    self->unk_8c = 0;
    self->unk_90 = 1;
    SetEvent(self->hWakeEvent);
    return self->pSaveUnderSurface1 != NULL ? 1 : 0;
}
RE_REPLACE_SIG(0x004e2530, CSoftwareCursorManager_SetActiveCursorSprite, "cursor", "83ec085355");

// 0x004e2880: __thiscall(CSoftwareCursorManager *self, IDirectDrawSurface2 *pSurface, int bForce, int bWaitForVBlank), RET 0xc. Restores background, saves new background, and blits active cursor sprite.
void __attribute__((thiscall)) CSoftwareCursorManager_UpdateAndBlitCursor(
    CSoftwareCursorManager *self,
    IDirectDrawSurface2 *pSurface,
    int bForce,
    int bWaitForVBlank)
{
    int32_t shift = self->nCoordShift;
    int32_t pixelX = self->nFixedX;
    if (shift < 0) {
        pixelX <<= -shift;
    } else if (shift > 0) {
        pixelX >>= shift;
    }

    int32_t pixelY = self->nFixedY;
    if (shift < 0) {
        pixelY <<= -shift;
    } else if (shift > 0) {
        pixelY >>= shift;
    }

    CCursorSprite *pSprite = self->pActiveCursor;
    int bAdvanced = 0;
    if (pSprite != NULL) {
        DWORD now = imp_timeGetTime();
        if (pSprite->nNumFrames > 1) {
            while (now >= pSprite->dwNextFrameTime) {
                int32_t nextFrame = pSprite->nCurrentFrame + 1;
                pSprite->nCurrentFrame = nextFrame;
                if (nextFrame == pSprite->nNumFrames) {
                    pSprite->nCurrentFrame = 0;
                }
                pSprite->dwNextFrameTime += pSprite->dwFrameDelayMs;
                bAdvanced = 1;
                if (pSprite->nNumFrames <= 1) {
                    break;
                }
            }
        }
    }

    if (bAdvanced == 0 && bForce == 0 && self->nLastPixelX == pixelX && self->nLastPixelY == pixelY) {
        return;
    }

    if (pSurface != NULL) {
        if (bWaitForVBlank != 0) {
            DDraw2_WaitForVerticalBlank(self->pDD, 1, NULL);
        }

        if (self->bSaveUnder1Valid != 0) {
            if ((self->nCurrentPage == self->nSaveUnder1Page || self->bSaveUnderBothBuffers != 0) &&
                self->pSaveUnderSurface1 != NULL)
            {
                IDirectDrawSurface2 *pTarget = (self->nCurrentPage == self->nSaveUnder1Page)
                    ? self->pPrimarySurface
                    : self->pBackBuffer;
                if (DDSurf_IsLost(self->pSaveUnderSurface1) != 0) {
                    DDSurf_Restore(self->pSaveUnderSurface1);
                } else if (pTarget != NULL) {
                    CSoftwareCursorManager_RetryBltSurface(
                        self,
                        pTarget,
                        &self->rcSaveUnder1Dst,
                        self->pSaveUnderSurface1,
                        &self->rcSaveUnder1Src,
                        0x01000000,
                        NULL);
                }
            }
            self->bSaveUnder1Valid = 0;
        }

        CCursorSprite *pCur = self->pActiveCursor;
        if (pCur != NULL && self->bCursorHidden == 0) {
            int32_t s = self->nCoordShift;
            int32_t curX = self->nFixedX;
            if (s < 0) {
                curX <<= -s;
            } else if (s > 0) {
                curX >>= s;
            }

            int32_t curY = self->nFixedY;
            if (s < 0) {
                curY <<= -s;
            } else if (s > 0) {
                curY >>= s;
            }

            int32_t drawX = (self->ptClientScreenOrigin.x + curX) - pCur->nHotspotX;
            int32_t drawY = (self->ptClientScreenOrigin.y - pCur->nHotspotY) + curY;

            RECT rcSaveUnder;
            RECT rcScreen;
            if (CSoftwareCursorManager_ClipCursorRects(self, drawX, drawY, &rcSaveUnder, &rcScreen) != 0) {
                CSoftwareCursorManager_SaveBackgroundUnderCursor(self, pSurface, &rcSaveUnder, &rcScreen);
                CSoftwareCursorFrame_BltToSurface(self->pActiveCursor, pSurface, &rcScreen, &rcSaveUnder);
            }
        }
    }

    self->nLastPixelX = pixelX;
    self->nLastPixelY = pixelY;
}
RE_REPLACE_SIG(0x004e2880, CSoftwareCursorManager_UpdateAndBlitCursor, "cursor", "83ec285355");

// 0x004e2a90: __thiscall(CSoftwareCursorManager *self, IDirectDrawSurface2 *pSurface, RECT *pSaveUnderRect, RECT *pScreenRect), RET 0xc. Blits screen region under cursor into pSaveUnderSurface1.
void __attribute__((thiscall)) CSoftwareCursorManager_SaveBackgroundUnderCursor(
    CSoftwareCursorManager *self,
    IDirectDrawSurface2 *pSurface,
    RECT *pSaveUnderRect,
    RECT *pScreenRect)
{
    if (self->pSaveUnderSurface1 == NULL) {
        return;
    }

    if (DDSurf_IsLost(self->pSaveUnderSurface1) != 0) {
        DDSurf_Restore(self->pSaveUnderSurface1);
    }

    IDirectDrawSurface2 *pSaveSurf = self->pSaveUnderSurface1;
    int retries = 16;
    do {
        if (DDSurf_Blt(pSaveSurf, pSaveUnderRect, pSurface, pScreenRect, 0x01000000, NULL) == 0) {
            break;
        }
        retries--;
    } while (retries > 0);

    self->rcSaveUnder1Src = *pSaveUnderRect;
    self->rcSaveUnder1Dst = *pScreenRect;
    self->bSaveUnder1Valid = 1;
    self->nSaveUnder1Page = self->nCurrentPage;
}
RE_REPLACE_SIG(0x004e2a90, CSoftwareCursorManager_SaveBackgroundUnderCursor, "cursor", "83ec08568b");

// ============================================================================
// M034 chunk 1 (session 44): 0x004e2b60..0x004e3580 clip / retry-blt / clip-window /
// flip / dirty-rect blit / hotspot offset / mouse-message functions. Every body
// re-verified line-by-line against decomp/strat_all.asm this session.
// ============================================================================

// 0x004e2b60: __thiscall(this, x, y, pSrcRect, pDstRect), RET 0x10. Clips the cursor
// frame rect (manager +0x060 shifted by x/y) against the surface bounds (+0x010);
// pDstRect gets the clipped screen rect, pSrcRect the clipped rect minus x/y (cursor
// coordinates). Returns 1 when the rects intersect, 0 otherwise.
int __attribute__((thiscall)) CSoftwareCursorManager_ClipCursorRects(
    CSoftwareCursorManager *self, int x, int y, RECT *pSrcRect, RECT *pDstRect)
{
    int left   = self->rcCursorFrame.left   + x;
    int right  = self->rcCursorFrame.right  + x;
    int top    = self->rcCursorFrame.top    + y;
    int bottom = self->rcCursorFrame.bottom + y;

    if (self->rcSurface.right < left)
        return 0;
    int surfLeft = self->rcSurface.left;
    if (surfLeft > right)
        return 0;
    if (self->rcSurface.top > bottom)
        return 0;
    if (self->rcSurface.bottom < top)
        return 0;

    if (surfLeft <= left)
        surfLeft = left;
    pDstRect->left = surfLeft;

    int clippedTop = self->rcSurface.top;
    if (clippedTop <= top)
        clippedTop = top;
    pDstRect->top = clippedTop;

    int clippedRight = self->rcSurface.right;
    if (clippedRight >= right)
        clippedRight = right;
    pDstRect->right = clippedRight;

    int clippedBottom = self->rcSurface.bottom;
    if (clippedBottom >= bottom)
        clippedBottom = bottom;
    pDstRect->bottom = clippedBottom;

    pSrcRect->left   = surfLeft - x;
    pSrcRect->top    = pDstRect->top - y;
    pSrcRect->right  = pDstRect->right - x;
    pSrcRect->bottom = pDstRect->bottom - y;
    return 1;
}
RE_REPLACE_SIG(0x004e2b60, CSoftwareCursorManager_ClipCursorRects, "cursor", "8b41608b54");

// 0x004e2c10: __thiscall(this, pDst, pDstRect, pSrc, pSrcRect, dwFlags, lpDDBltFx),
// RET 0x18. Retries IDirectDrawSurface2::Blt (vtable +0x14) up to 16 times. The
// original PUSHes ECX (this) as a scratch retry counter and loops while JG; its EAX
// carries no meaningful value and no call site uses a return value, hence void.
void __attribute__((thiscall)) CSoftwareCursorManager_RetryBltSurface(
    CSoftwareCursorManager *self,
    IDirectDrawSurface2 *pDst,
    RECT *pDstRect,
    IDirectDrawSurface2 *pSrc,
    RECT *pSrcRect,
    DWORD dwFlags,
    void *lpDDBltFx)
{
    (void)self;
    int retries = 16;
    const int fix = CursorAltTabFix();
    do {
        HRESULT hr = DDSurf_Blt(pDst, pDstRect, pSrc, pSrcRect, dwFlags, lpDDBltFx);
        if (hr == 0)
            return;
        if (fix && hr == (HRESULT)0x887601c2) // DDERR_SURFACELOST
            return;
        --retries;
    } while (retries > 0);
}
RE_REPLACE_SIG(0x004e2c10, CSoftwareCursorManager_RetryBltSurface, "cursor", "51538b5c24");

// 0x004e2c60: __thiscall(this, hWnd), RET 0x4. Sets the clipping window (+0x0FC);
// NULL uses the whole surface as clip bounds with a (0,0) origin, otherwise the
// client rect + ClientToScreen origin. Scales rcScaledBounds (+0x118) from
// rcClipBounds right/bottom using nCoordShift: shift < 0 -> SHR, shift > 0 -> SHL
// (opposite direction to the flip-path FixedToPixel scaling). Returns 1.
int __attribute__((thiscall)) CSoftwareCursorManager_SetClipWindow(CSoftwareCursorManager *self, HWND hWnd)
{
    self->hWndClip = hWnd;
    if (hWnd == NULL) {
        self->ptClientScreenOrigin.y = 0;
        self->ptClientScreenOrigin.x = 0;
        self->rcClipBounds = self->rcSurface;
    } else {
        GetClientRect(hWnd, &self->rcClipBounds);
        LONG left = self->rcClipBounds.left;
        self->ptClientScreenOrigin.y = self->rcClipBounds.top;
        self->ptClientScreenOrigin.x = left;
        ClientToScreen(self->hWndClip, &self->ptClientScreenOrigin);
    }

    int32_t shift = self->nCoordShift;   // read BEFORE EnterCriticalSection (0x004e2c9f)
    EnterCriticalSection(&self->csLock);

    int32_t rightFixed = self->rcClipBounds.right;
    self->nCoordShift = shift;           // redundant re-store, present in the asm
    self->rcScaledBounds.left = 0;
    self->rcScaledBounds.top = 0;
    if (shift < 0) {
        rightFixed >>= (-shift);
    } else if (shift > 0) {
        rightFixed <<= shift;
    }
    self->rcScaledBounds.right = rightFixed;

    int32_t bottomFixed = self->rcClipBounds.bottom;
    if (shift < 0) {
        bottomFixed >>= (-shift);
    } else if (shift > 0) {
        bottomFixed <<= shift;
    }
    self->rcScaledBounds.bottom = bottomFixed;

    LeaveCriticalSection(&self->csLock);
    return 1;
}
RE_REPLACE_SIG(0x004e2c60, CSoftwareCursorManager_SetClipWindow, "cursor", "8b44240453");

// 0x004e32e0: __thiscall(pSprite, pPoint), RET 0x4 (29-byte function; the
// LAB_004e3300 label after its RET is the separate WorkerThreadProc 0x004e3300).
void __attribute__((thiscall)) CCursorSprite_OffsetByHotspot(CCursorSprite *self, POINT *pPoint)
{
    pPoint->x -= self->nHotspotX;
    pPoint->y -= self->nHotspotY;
}
RE_REPLACE_SIG(0x004e32e0, CCursorSprite_OffsetByHotspot, "cursor", "8b4424048b");

// 0x004e2d50: __thiscall(this, pTargetOverride, dwFlipFlags), RET 0x8. Copies the
// save-under-1 pair to the save-under-2 pair (full-screen path), draws the software
// cursor on the back buffer, flips with up to 16 retries (Sleep(0x14) between, the
// original's redundant second hr == 0 check after the Sleep reproduced), toggles the
// page parity and restores the saved background on the newly-visible page.
HRESULT __attribute__((thiscall)) CSoftwareCursorManager_FlipWithSoftwareCursor(
    CSoftwareCursorManager *self,
    IDirectDrawSurface2 *pTargetOverride,
    DWORD dwFlipFlags)
{
    if (self->pPrimarySurface == NULL)
        return 0;

    EnterCriticalSection(&self->csLock);

    IDirectDrawSurface2 *pBackSurface = (pTargetOverride != NULL) ? pTargetOverride : self->pBackBuffer;

    if (self->bSaveUnderBothBuffers != 0 && self->unk_20 == 0) {
        self->bSaveUnder2Valid = self->bSaveUnder1Valid;   // stored before its own test (asm)
        if (self->bSaveUnder1Valid != 0) {
            self->rcSaveUnder2Src = self->rcSaveUnder1Src;
            self->rcSaveUnder2Dst = self->rcSaveUnder1Dst;
            if (DDSurf_IsLost(self->pSaveUnderSurface2) != 0) {
                DDSurf_Restore(self->pSaveUnderSurface2);
            }
            // inline 16-try Blt (0x004e2e5f..): rcSaveUnder1Src as BOTH rects (asm quirk)
            IDirectDrawSurface2 *pSrc = self->pSaveUnderSurface1;
            IDirectDrawSurface2 *pDst = self->pSaveUnderSurface2;
            int retries = 16;
            do {
                if (DDSurf_Blt(pDst, &self->rcSaveUnder1Src, pSrc, &self->rcSaveUnder1Src, 0x01000000, NULL) == 0)
                    break;
                --retries;
            } while (retries > 0);
        }
    }

    if (pBackSurface != NULL && self->pActiveCursor != NULL && self->bCursorHidden == 0) {
        int32_t shift = self->nCoordShift;
        int32_t x = self->nFixedX;
        if (shift < 0) {
            x <<= (-shift);
        } else if (shift > 0) {
            x >>= shift;
        }
        int32_t screenX = self->ptClientScreenOrigin.x + x;
        int32_t screenY = CSoftwareCursorManager_FixedToPixel(self, self->nFixedY)
                        + self->ptClientScreenOrigin.y;

        RECT rcSrc;
        RECT rcDst;
        if (CSoftwareCursorManager_ClipCursorRects(
                self,
                screenX - self->pActiveCursor->nHotspotX,
                screenY - self->pActiveCursor->nHotspotY,
                &rcSrc,
                &rcDst) != 0)
        {
            CSoftwareCursorManager_SaveBackgroundUnderCursor(self, pBackSurface, &rcSrc, &rcDst);
            CSoftwareCursorFrame_BltToSurface(self->pActiveCursor, pBackSurface, &rcDst, &rcSrc);
        }
    }

    if (self->bSaveUnderBothBuffers != 0)
        dwFlipFlags |= 1;

    int flipRetries = 16;
    HRESULT hr;
    do {
        hr = DDSurf_Flip(self->pPrimarySurface, pTargetOverride, dwFlipFlags);
        if (hr == 0)
            break;
        Sleep(0x14);
        if (hr == 0)   // redundant second check, present in the asm
            break;
        --flipRetries;
    } while (flipRetries > 0);

    if (hr == 0) {
        int32_t newParity = (self->nCurrentPage == 0) ? 1 : 0;
        self->nCurrentPage = newParity;

        if (self->bSaveUnderBothBuffers != 0) {
            if (self->unk_20 != 0) {
                if (self->bSaveUnder1Valid != 0) {
                    IDirectDrawSurface2 *pSave1 = self->pSaveUnderSurface1;
                    if (pSave1 != NULL) {
                        IDirectDrawSurface2 *pTarget = (newParity == self->nSaveUnder1Page)
                            ? self->pPrimarySurface
                            : self->pBackBuffer;
                        if (DDSurf_IsLost(pSave1) != 0) {
                            DDSurf_Restore(self->pSaveUnderSurface1);
                        } else if (pTarget != NULL) {
                            // inline 16-try Blt (0x004e2f67..0x004e2f9c)
                            IDirectDrawSurface2 *pSrc = self->pSaveUnderSurface1;
                            int bltRetries = 16;
                            do {
                                if (DDSurf_Blt(pTarget, &self->rcSaveUnder1Dst, pSrc, &self->rcSaveUnder1Src, 0x01000000, NULL) == 0)
                                    break;
                                --bltRetries;
                            } while (bltRetries > 0);
                        }
                    }
                    self->bSaveUnder1Valid = 0;
                }
                self->bSaveUnder1Valid = 1;   // unconditional inside the windowed branch (0x004e2ff2)
            } else {
                if (self->bSaveUnder2Valid != 0) {
                    if (DDSurf_IsLost(self->pSaveUnderSurface2) != 0) {
                        DDSurf_Restore(self->pSaveUnderSurface2);
                    } else {
                        CSoftwareCursorManager_RetryBltSurface(
                            self,
                            pBackSurface,
                            &self->rcSaveUnder2Dst,
                            self->pSaveUnderSurface2,
                            &self->rcSaveUnder2Src,
                            0x01000000,
                            NULL);
                    }
                }
            }
        }

        self->nSaveUnder1Page = self->nCurrentPage;
    }

    LeaveCriticalSection(&self->csLock);
    return hr;
}
RE_REPLACE_SIG(0x004e2d50, CSoftwareCursorManager_FlipWithSoftwareCursor, "cursor", "83ec2c568b");

// 0x004e3080: __thiscall(this, pDstRects, pSrcSurface, pSrcRects, nRectCount), RET 0x10.
// Restores save-under-1 (inline loop), blits each dirty rect to the primary surface
// (16 retries each), toggles the page parity, waits for vertical blank, restores
// save-under-1 again (via CSoftwareCursorManager_RetryBltSurface) and redraws the
// cursor. Returns 0.
int __attribute__((thiscall)) CSoftwareCursorManager_BlitDirtyRectsWithSoftwareCursor(
    CSoftwareCursorManager *self,
    RECT *pDstRects,
    IDirectDrawSurface2 *pSrcSurface,
    RECT *pSrcRects,
    int nRectCount)
{
    EnterCriticalSection(&self->csLock);

    if (self->bSaveUnder1Valid != 0) {
        if ((self->nCurrentPage == self->nSaveUnder1Page || self->bSaveUnderBothBuffers != 0) &&
            self->pSaveUnderSurface1 != NULL)
        {
            IDirectDrawSurface2 *pTarget = (self->nCurrentPage == self->nSaveUnder1Page)
                ? self->pPrimarySurface
                : self->pBackBuffer;
            if (DDSurf_IsLost(self->pSaveUnderSurface1) != 0) {
                DDSurf_Restore(self->pSaveUnderSurface1);
            } else if (pTarget != NULL) {
                // inline 16-try Blt (0x004e3102..0x004e3137)
                IDirectDrawSurface2 *pSrc = self->pSaveUnderSurface1;
                int retries = 16;
                do {
                    if (DDSurf_Blt(pTarget, &self->rcSaveUnder1Dst, pSrc, &self->rcSaveUnder1Src, 0x01000000, NULL) == 0)
                        break;
                    --retries;
                } while (retries > 0);
            }
        }
        self->bSaveUnder1Valid = 0;
    }

    if (nRectCount > 0) {
        for (int i = 0; i < nRectCount; ++i) {
            IDirectDrawSurface2 *pPrimary = self->pPrimarySurface;
            int retries = 16;
            do {
                // asm computes src = dst + delta (0x004e3162); &pSrcRects[i] is equivalent
                if (DDSurf_Blt(pPrimary, &pDstRects[i], pSrcSurface, &pSrcRects[i], 0x01000000, NULL) == 0)
                    break;
                --retries;
            } while (retries > 0);
        }
    }

    IDirectDrawSurface2 *pPrimary = self->pPrimarySurface;
    self->nCurrentPage = (self->nCurrentPage == 0) ? 1 : 0;   // parity flip BEFORE the NULL test (asm)

    if (pPrimary != NULL) {
        DDraw2_WaitForVerticalBlank(self->pDD, 1, NULL);

        if (self->bSaveUnder1Valid != 0) {
            if ((self->nCurrentPage == self->nSaveUnder1Page || self->bSaveUnderBothBuffers != 0) &&
                self->pSaveUnderSurface1 != NULL)
            {
                IDirectDrawSurface2 *pTarget = (self->nCurrentPage == self->nSaveUnder1Page)
                    ? self->pPrimarySurface
                    : self->pBackBuffer;
                if (DDSurf_IsLost(self->pSaveUnderSurface1) != 0) {
                    DDSurf_Restore(self->pSaveUnderSurface1);
                } else if (pTarget != NULL) {
                    CSoftwareCursorManager_RetryBltSurface(
                        self,
                        pTarget,
                        &self->rcSaveUnder1Dst,
                        self->pSaveUnderSurface1,
                        &self->rcSaveUnder1Src,
                        0x01000000,
                        NULL);
                }
            }
            self->bSaveUnder1Valid = 0;
        }

        if (self->pActiveCursor != NULL && self->bCursorHidden == 0) {
            POINT pt;
            pt.x = CSoftwareCursorManager_FixedToPixel(self, self->nFixedX) + self->ptClientScreenOrigin.x;
            pt.y = CSoftwareCursorManager_FixedToPixel(self, self->nFixedY) + self->ptClientScreenOrigin.y;
            CCursorSprite_OffsetByHotspot(self->pActiveCursor, &pt);

            RECT rcSrc;
            RECT rcDst;
            if (CSoftwareCursorManager_ClipCursorRects(self, pt.x, pt.y, &rcSrc, &rcDst) != 0) {
                CSoftwareCursorManager_SaveBackgroundUnderCursor(self, pPrimary, &rcSrc, &rcDst);
                CSoftwareCursorFrame_BltToSurface(self->pActiveCursor, pPrimary, &rcDst, &rcSrc);
            }
        }
    }

    LeaveCriticalSection(&self->csLock);
    return 0;
}
RE_REPLACE_SIG(0x004e3080, CSoftwareCursorManager_BlitDirtyRectsWithSoftwareCursor, "cursor", "83ec2c538b");

// 0x004e3580: __thiscall(this, uMsg), RET 0x4. If a mouse callback (+0x174) is set,
// calls it as __fastcall(ECX = uMsg, EDX = &packet) (Ghidra missed the register args
// at 0x004e35aa..0x004e35e5; the packet's x/y are the fixed coords scaled SHL/SAR by
// nCoordShift like the flip path). Then posts a synthesized Win32 mouse message to
// hWndMain with GetAsyncKeyState + bButtonStates (+0x158) modifier bits and a
// (y << 16 | x) packed lParam.
void __attribute__((thiscall)) CSoftwareCursorManager_PostMouseEventToWindow(CSoftwareCursorManager *self, UINT uMsg)
{
    MouseEventCallbackFn pfnCallback = self->pfnMouseCallback;
    if (pfnCallback != NULL) {
        int32_t shift = self->nCoordShift;
        int32_t x = self->nFixedX;
        if (shift < 0) {
            x <<= (-shift);
        } else if (shift > 0) {
            x >>= shift;
        }

        int32_t y = self->nFixedY;
        if (shift < 0) {
            y <<= (-shift);
        } else if (shift > 0) {
            y >>= shift;
        }

        MouseCallbackEvent ev;
        ev.x      = x;
        ev.y      = y;
        ev.hWnd   = self->hWndMain;
        ev.unk_0c = 0;
        ev.unk_10 = 0;
        pfnCallback(uMsg, &ev);
    }

    WPARAM wParam = 0;
    if (GetAsyncKeyState(VK_CONTROL) < 0)
        wParam = MK_CONTROL;                 // assignment, not |= (asm: MOV EAX,8)
    if (GetAsyncKeyState(VK_SHIFT) < 0)
        wParam |= MK_SHIFT;
    if (self->bButtonStates[0] != 0)
        wParam |= MK_LBUTTON;
    if (self->bButtonStates[1] != 0)
        wParam |= MK_RBUTTON;
    if (self->bButtonStates[2] != 0)
        wParam |= MK_MBUTTON;

    int32_t shift = self->nCoordShift;
    int32_t x = self->nFixedX;
    if (shift < 0) {
        x <<= (-shift);
    } else if (shift > 0) {
        x >>= shift;
    }

    int32_t y = self->nFixedY;
    if (shift < 0) {
        y <<= (-shift);
    } else if (shift > 0) {
        y >>= shift;
    }

    LPARAM lParam = (LPARAM)(((uint32_t)(y & 0xFFFF) << 16) | (uint32_t)(x & 0xFFFF));
    PostMessageA(self->hWndMain, uMsg, wParam, lParam);
}
RE_REPLACE_SIG(0x004e3580, CSoftwareCursorManager_PostMouseEventToWindow, "cursor", "83ec145556");
