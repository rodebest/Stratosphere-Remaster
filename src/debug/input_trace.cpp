// Diagnostics: log mouse / activation messages reaching the game's window procedure (0x425900)
// together with the per-screen mouse handler (0x574b00). Enabled with STRAT_RE_TRACE_INPUT
// (any value). Since review 2.10 (2026-11-10) the wrap is registered only when the variable
// is set (RE_WRAP_ENV), so a normal run leaves the window procedure unpatched.
#include "../game/strat.h"
#include "../data/globals.h"   // D7: g_pMouseHandler_574b00, g_pKeyHandler_574a7c

namespace {

typedef LRESULT(CALLBACK *WndProcFn)(HWND, UINT, WPARAM, LPARAM);
WndProcFn g_origWndProc = 0;

LRESULT CALLBACK Trace_WndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if ((msg >= 0x200 && msg <= 0x20a && msg != 0x200) || msg == WM_ACTIVATE ||
        msg == WM_ACTIVATEAPP || msg >= 0xC000) {
        re_log("wndproc msg=%04x wp=%08lx lp=%08lx  mouseHandler=%08x keyHandler=%08x", msg, (unsigned long)wp,
               (unsigned long)lp, (unsigned)(uintptr_t)g_pMouseHandler_574b00,
               (unsigned)(uintptr_t)g_pKeyHandler_574a7c);
    }
    return g_origWndProc(w, msg, wp, lp);
}

} // namespace

// Prologue: SUB ESP,0x40 (3) + LEA EDX,[ESP+0x4c] (4)
RE_WRAP_ENV("STRAT_RE_TRACE_INPUT", 0x425900, Trace_WndProc, g_origWndProc, 7, "debug: input trace");

// RE_SELFTEST_SKIP(0x00425900): window procedure, needs a window; first run = Milestone 128a

// ---------------------------------------------------------------------------
// M127d-3: the FULL body of the window procedure, compiled for STRAT_STANDALONE only.
// The proxy build keeps the RE_WRAP_ENV above (the original bytes stay in place; a WndProc
// cannot be driven by the differential self-test), so the proxy DLL does not change here.
// In the standalone exe there is no 1998 code to wrap, so the body lives here; the
// strat_re_callee_0x00425900 pointer at the bottom is what RE_REPLACE would define.
//
// asm read THIS session (2026-11-15): decomp/strat_all.asm lines 50067..50251
// = 0x00425900..0x00425ac2 (extent 0x00425900..0x00425ac0, stdcall RET 0x10 at
// 0x0042594d/976/9d3/00425a1b/00425a36/00425a89/00425a9d/00425ac0). Branch targets read
// one by one: 0x00425950, 0x00425963/96b, 0x00425979, 0x0042598b/996/9a1, 0x004259aa,
// 0x004259d6/9ed, 0x00425aa0 (return-1 block), 0x00425a1e/00425a39/00425a5e,
// 0x00425a57 (key), 0x00425a70 (mouse), 0x00425a75, 0x00425a8c (DefWindowProcA).
// Dispatch table: ghidra read_memory 0x00425ac4 = {0x00425a70, 0x00425a70, 0x00425a8c,
// 0x00425a70, 0x00425a70} for msg-0x204 = 0..4 (0x90 pad after; setters 0x00425ae0/0x00425af0
// follow at 0x00425ac8+). Import names (ghidra read_memory 0x00600cb0/0x00600e00):
// IAT [0x00600710]=BeginPaint, [0x00600708]=EndPaint, [0x0060077c]=DefWindowProcA.
// The Q0024 section 2 draft is UNSAFE as flagged: `0042592a JNZ 0x00425950` leaves the
// first 80 bytes (EBX/EBP/ESI/EDI pushed and SUB ESP,0x40 still live at the target);
// its branch is the NORMAL path - EAX==0 is the fatal-error path.
// Canonical name `Stratosphere_WndProc` (M089d reply note 0x00425900..0x00425ac0 + table
// 0x00425ac4; the asm agrees with that extent).
#ifdef STRAT_STANDALONE

// All six callees are RE_REPLACE'd elsewhere; in standalone RE_FUNC binds them by name
// through src/core/rebuilt_callees.h (externs verified in this header THIS session).
#define WndProc_AppHandler RE_FUNC(int (__attribute__((fastcall)) *)(int *pHandled, LRESULT *pResult, HWND, UINT, WPARAM, LPARAM), 0x00422580) // RET 0x10 (d3dapp.cpp:8524)
#define WndProc_CursorMsg  RE_FUNC(void (__attribute__((thiscall)) *)(void *mgr, HWND, UINT, WPARAM, LPARAM), 0x004e1ff0) // thiscall ECX=[0x00574be0], RET 0x10
#define WndProc_Present    RE_FUNC(int (__attribute__((fastcall)) *)(int flags), 0x00425530)  // 0x004259ed MOV ECX,1 / CALL, RET 0
#define D3DApp_GetLastErrorString  RE_FUNC(const char *(__cdecl *)(void), 0x00422c90)                // -> g_D3DAppErrorBuf 0x005fd160
#define WndProc_FatalBox   RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)          // cdecl, ADD ESP,8 at 0x0042593c
#define WndProc_Shutdown   RE_FUNC(void (__cdecl *)(void), 0x00425b00)                       // App_Shutdown

typedef LRESULT (__attribute__((thiscall)) *PaintCbFn)(HWND hWnd);                  // 0x004259df MOV ECX,EBP / CALL EAX, RET 0
typedef int (__attribute__((fastcall)) *MsgHndFn)(int msg, WPARAM wParam, LPARAM lParam); // 0x00425a79-7e: ECX=msg EDX=wParam + 1 stack arg, RET 4

LRESULT __stdcall Stratosphere_WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    // The debug trace of the RE_WRAP_ENV wrap above, moved INSIDE the body for standalone,
    // behind the same env switch (same message filter as Trace_WndProc at the top).
    static int s_traceOn = -1;
    if (s_traceOn < 0) s_traceOn = (GetEnvironmentVariableA("STRAT_RE_TRACE_INPUT", 0, 0) != 0);
    if (s_traceOn && ((uMsg >= 0x200 && uMsg <= 0x20a && uMsg != 0x200) ||
                      uMsg == WM_ACTIVATE || uMsg == WM_ACTIVATEAPP || uMsg >= 0xC000)) {
        re_log("wndproc msg=%04x wp=%08lx lp=%08lx  mouseHandler=%08x keyHandler=%08x", uMsg,
               (unsigned long)wParam, (unsigned long)lParam,
               (unsigned)(uintptr_t)g_pMouseHandler_574b00, (unsigned)(uintptr_t)g_pKeyHandler_574a7c);
    }

    // 0x00425903-0x00425923: ECX/EDX are the ADDRESSES of the wParam/lParam stack slots of
    // this frame (LEA EDX,[ESP+0x4c], LEA ECX,[ESP+0x50] before the 4 PUSHes); the handler
    // writes the "handled" flag into the lParam slot and the LRESULT into the wParam slot.
    int handled = (int)lParam;          // initial content of the slot ECX points at
    LRESULT result = (LRESULT)wParam;   // initial content of the slot EDX points at
    if (WndProc_AppHandler(&handled, &result, hWnd, uMsg, wParam, lParam) == 0) {
        // 0x0042592c-0x0042594d: fatal error path. Format 0x005453a4 = "%s" (read_memory).
        WndProc_FatalBox(g_szFmtString_5453a4, D3DApp_GetLastErrorString());
        WndProc_Shutdown();
        return 0;
    }

    if (g_pSoftwareCursorManager) {     // 0x00425950-0x0042595e (0x00574be0)
        WndProc_CursorMsg((void *)g_pSoftwareCursorManager, hWnd, uMsg, wParam, lParam);
    }

    if (handled != 0) return result;    // 0x00425963 [ESP+0x60], 0x0042596b [ESP+0x5c]

    // 0x00425979-0x0042599b: the registered wheel message.
    if (uMsg == (UINT)g_MsgWheelRoll) {
        if (wParam == 0x78) g_nWorldState_5749d0 -= 1;             // 0x00425990 DEC [0x005749d0]
        if (wParam == (WPARAM)(int32_t)-0x78) g_nWorldState_5749d0 += 1; // 0x0042599b INC (CMP EDI,-0x78)
    } else if (uMsg == (UINT)g_MsgQueryCancelAutoPlay) {
        return 1;                                                 // 0x00425aa0-0x00425ac0
    }

    // 0x004259a1: CMP ESI,0xf chain (msg <= 0xf handled here)...
    if (uMsg <= 0xf) {
        if (uMsg == 2) {                // WM_DESTROY @0x004259b3
            g_hWnd = 0;
            WndProc_Shutdown();
            return DefWindowProcA(hWnd, uMsg, wParam, lParam);    // 0x004259c2-0x004259c6
        }
        if (uMsg == 0xf) {              // WM_PAINT @0x004259d6
            if (g_PaintCallback_574a80 != 0)
                return ((PaintCbFn)(uintptr_t)g_PaintCallback_574a80)(hWnd);
            WndProc_Present(1);
            // 0x004259f7-0x00425a09: BeginPaint/EndPaint on a local struct at [ESP+0x10]
            // (the original never initialises it; BeginPaint fills up to fIncUpdate only).
            PAINTSTRUCT ps;
            BeginPaint(hWnd, &ps);
            EndPaint(hWnd, &ps);
            return 1;
        }
        return DefWindowProcA(hWnd, uMsg, wParam, lParam);        // 0x00425a8c
    }
    // ... 0x00425a1e: msg > 0xf. CMP chain + the table at 0x00425a69.
    if (uMsg == 0x10) return 0;                                  // 0x00425a28-0x00425a36
    void *handler;
    if (uMsg == 0x100 || uMsg == 0x102 || uMsg == 0x104) {       // 0x00425a57: WM_KEYDOWN,
        handler = g_pKeyHandler_574a7c;                          // WM_CHAR, WM_SYSKEYDOWN
    } else if ((uMsg >= 0x200 && uMsg <= 0x202) || uMsg == 0x204 || uMsg == 0x205 ||
               uMsg == 0x207 || uMsg == 0x208) {
        // 0x00425a70 (0x200..0x202 via JNC) and the 0x00425a69 table: 0x204/0x205/0x207/
        // 0x208 -> 0x00425a70, while 0x203 (index -1) and 0x206 (table[2]) go to DefWindowProc.
        handler = g_pMouseHandler_574b00;
    } else {
        return DefWindowProcA(hWnd, uMsg, wParam, lParam);
    }
    if (handler == 0) return DefWindowProcA(hWnd, uMsg, wParam, lParam); // 0x00425a75 JZ
    ((MsgHndFn)(uintptr_t)handler)((int)uMsg, wParam, lParam);   // 0x00425a79-0x00425a7e
    return 0;                                                   // 0x00425a80 XOR EAX,EAX
}

// The pointer RE_REPLACE would define for this hook (re.h RE_FN_PTR_DEF_): RE_FUNC
// (and later Milestone 128a, which installs the window class) resolve 0x00425900 by name.
extern "C" void *const strat_re_callee_0x00425900 = (void *)&Stratosphere_WndProc;

#endif // STRAT_STANDALONE
