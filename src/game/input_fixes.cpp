// Milestone 16: mouse/cursor-thread stop race fix, behind [misc] inputthreadfix = 1.
//
// The software-cursor manager (CSoftwareCursorManager, 0x178 bytes; the global
// g_pSoftwareCursorManager (0x00574be0) holds a pointer to the heap object, not the object itself)
// runs a DirectInput worker thread (CSoftwareCursorManager_WorkerThreadProc 0x004e3300,
// created by CSoftwareCursorManager::InitializeDirectInputAndThread 0x004e1c20 through
// Sys_ThreadCreate 0x005287c0). Both teardown sites stop it with the same unsynchronized
// bare-spin block as the sound thread (RE_NOTES 10.2 / Milestone 11): a plain store of
// the stop flag (obj+0x13c = 1), SetEvent, then a CPU spin on the body's exited flag
// (obj+0x138) capped at 1500 ms (timeGetTime < start+0x5dc):
//   - Shutdown 0x004e1f00 (thiscall, ECX = manager, no stack args, RET at 0x004e1fe6),
//     reached via ~CSoftwareCursorManager 0x004e1c00 from SoftwareCursor_Destroy
//     0x00428320 and SoftwareCursor_InitAndLoadCursors 0x00427950;
//   - Re-acquire 0x004e1c20 (thiscall, ECX = manager, 4 stack args, RET 0x10 at
//     0x004e1e6c), called from 0x00427950 after the destroy above (its own stop block
//     then usually sees the event slot already 0 and is skipped - but it runs when
//     0x004e1c20 is reached without the destroy, e.g. a failed earlier init).
// The body's exit (0x004e355e) sets obj+0x138 = 1 and obj+0x134 = -1 only after its
// loop ends, and its latency is one WaitForSingleObject round (timeout = obj+0x88)
// PLUS the current device poll. Past 1500 ms the teardown proceeds anyway: it closes
// the event handle under the still-running body, and on re-acquire the old body's
// eventual exit clobbers obj+0x134 = -1 - the NEW thread's handle slot - so the new
// thread can never be stopped (Milestone 11's defect 3, same shape).
//
// The fix wraps both stop sites and runs the stop properly before the original block
// (which then sees the ack set and exits immediately): interlocked stop store, wake
// the body's wait with SetEvent, then read the ack with a full barrier
// (InterlockedOr(x,0)) for up to 10 s, yielding every round - instead of the
// original's unsynchronized bare spin. Guards mirror the original: no event handle or
// an exited thread (obj+0x134 == -1) means nothing to stop.
//
// Phase-2 rebuild (M033, landed in src/game/cursor.cpp): the RE_REPLACE hooks for
// 0x004e1a50/0x004e1c00/0x004e1c20/0x004e1f00 replace the two functions this file used
// to WRAP, so those WRAP hooks are gone; the rebuilt Shutdown 0x004e1f00 and
// InitializeDirectInputAndThread 0x004e1c20 call InputFix_GracefulStop() (below) at
// entry instead. Same guards, same 10 s budget, same log lines - the R5 signals are
// unchanged, they just fire from inside the rebuilt body now.
#include <windows.h>
#include <stdint.h>
#include "../core/re.h"
#include "../core/config.h"
#include "../core/thread_fix.h"

int g_inputThreadFix = -1; // -1 = not parsed yet

static void InputFix_Init(void)
{
    // 140-ini: default 1 (Win11-safe: the 1500 ms stock spin loses the stop race on
    // modern schedulers); strict-1998 = the stock spin.
    g_inputThreadFix = Config_Strict1998() ? 0 : Config_Bool("misc", "inputthreadfix", 1);
    re_log("input: InputThreadFix=%d", g_inputThreadFix);
}

// CSoftwareCursorManager slots (asm 0x004e1f3a..0x004e1f88 shutdown, 0x004e1c20 create,
// body 0x004e3300/0x004e355e): +0x130 wait event, +0x134 thread handle, +0x138
// body-exited ack, +0x13c stop flag. Budgets: the stock spin gives the body 1500 ms;
// the fix gives it 10 s and logs if the stock budget would already have been exceeded
// (that is the race firing - the log line is the R5 signal).
#define INPUTFIX_STOCK_BUDGET_MS 1500u
#define INPUTFIX_BUDGET_MS 10000u

static int InputFix_StopThread(uintptr_t obj)
{
    DWORD ev = *(DWORD *)(obj + 0x130);
    DWORD thr = *(DWORD *)(obj + 0x134);
    if (ev == 0 || thr == 0 || thr == 0xffffffffu)
        return 0; // mirrors the original's guards: no thread to stop
    volatile DWORD *stop = (volatile DWORD *)(obj + 0x13c);
    volatile DWORD *ack = (volatile DWORD *)(obj + 0x138);
    DWORD start = timeGetTime();
    InterlockedExchange((LONG *)stop, 1); // full-barrier release store
    SetEvent((HANDLE)ev);                 // wake the body's wait now
    int loggedLate = 0;
    while (InterlockedOr((LONG *)ack, 0) == 0) { // full-barrier acquire read
        uint32_t now = timeGetTime();
        if (!loggedLate && ThreadFix_TimeoutExpired(start, now, INPUTFIX_STOCK_BUDGET_MS)) {
            loggedLate = 1;
            re_log("input: stop wait passed the stock 1500 ms budget at %u ms "
                   "(thread still polling) - stock would have torn down early",
                   (unsigned)(now - start));
        }
        if (ThreadFix_TimeoutExpired(start, now, INPUTFIX_BUDGET_MS)) {
            re_log("input: stop wait gave up after 10000 ms (thread handle %p)",
                   (HANDLE)(uintptr_t)thr);
            return 0;
        }
        Sleep(1); // yield to the body (priority 1 = above normal) every round
    }
    return 1;
}

// Entry point called from the rebuilt CSoftwareCursorManager bodies
// (src/game/cursor.cpp: Shutdown 0x004e1f00 and InitializeDirectInputAndThread
// 0x004e1c20, at function entry - exactly where the old RE_WRAP hooks intercepted).
// Lazy-parses the ini switch and runs the graceful stop only when it is on; the
// original's own spin then sees the ack and exits immediately.
void InputFix_GracefulStop(uintptr_t obj)
{
    if (g_inputThreadFix < 0)
        InputFix_Init();
    if (g_inputThreadFix)
        InputFix_StopThread(obj);
}
