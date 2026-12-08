// Milestone 11: sound-init race fix (audit F4), behind [misc] soundinitfix = 1.
//
// The msound streaming thread (SoundStream_ThreadBody 0x00521f40, created by
// Sys_ThreadCreate 0x005287c0 at sound init/reinit 0x0051ef20 and stopped at
// shutdown 0x0051ed50) is torn down by an unsynchronized stop block in both
// creators: a plain store of the stop flag (obj+0x880 = 1), SetEvent, then a
// bare CPU spin on the body's exited flag (obj+0x884) capped at 1500 ms
// (timeGetTime < start+0x5dc; asm 0x0051ed5b..0x0051eda1 and 0x0051f1f8..0x0051f246).
// The body sets obj+0x884 = 1 and obj+0x888 = -1 only after its loop ends
// (0x00521f7f), and its exit latency is one 200 ms WaitForSingleObject round
// PLUS the current pump (SoundStreamPump 0x0051fba0: DirectSound buffer locks, mmio/CD reads).
// If the ack passes 1500 ms the creator proceeds anyway: it closes the event
// handle under the still-running body (its WaitForSingleObject then fails
// instantly every round), and on reinit resets obj+0x880 to 0 so the old body
// never exits - two bodies pump one stream, and the old body's exit stores
// clobber the new thread's handle slot (obj+0x888). At shutdown the teardown
// releases the DirectSound buffers/object under the stuck body.
//
// The fix runs the stop properly before the stock stop block (which then sees the
// ack set and becomes a fast no-op): interlocked stop store, wake the body's wait
// immediately, then read the ack with a full barrier (InterlockedOr(x,0)) for up
// to 10 s, yielding every round - instead of the stock's unsynchronized bare
// spin. Guards mirror the original: no event handle or an exited thread
// (obj+0x888 == -1) means nothing to stop.
//
// Milestone I6 (2026-10-28): 0x0051ed50/0x0051ef20 are no longer RE_WRAP_SIGged
// here - the functions were rebuilt in msound.cpp (SoundShutdown/SoundInitDevice)
// and call Sound_StopThread(), which runs SoundFix_StopBody when the switch is on
// and the stock spin otherwise. The R4 log strings below are the handoff signal
// and must stay verbatim.
#include <windows.h>
#include "../core/re.h"
#include "../core/config.h"
#include "../core/thread_fix.h"

int g_soundInitFix = -1; // -1 = not parsed yet

void SoundFix_Init(void)
{
    // 140-ini: default 1 (Win11-safe: the 1500 ms stock spin loses the stop race on
    // modern schedulers); strict-1998 = the stock spin.
    g_soundInitFix = Config_Strict1998() ? 0 : Config_Bool("misc", "soundinitfix", 1);
    re_log("sound: SoundInitFix=%d", g_soundInitFix);
}

// Sound manager slots (decomp/strat_all.c 181002-181028, body asm 0x00521f40):
// +0x87c wait event, +0x880 stop flag, +0x884 body-exited ack, +0x888 thread handle.
// Budgets: the stock spin gives the body 1500 ms; the fix gives it 10 s and
// logs if the stock budget would already have been exceeded (that is the race
// firing - the log line is the R4 signal).
#define SOUNDFIX_STOCK_BUDGET_MS 1500u
#define SOUNDFIX_BUDGET_MS 10000u

int SoundFix_StopBody(uintptr_t obj)
{
    DWORD ev = *(DWORD *)(obj + 0x87c);
    DWORD thr = *(DWORD *)(obj + 0x888);
    if (ev == 0 || thr == 0xffffffffu)
        return 0; // mirrors the original's guards: no thread to stop
    volatile DWORD *stop = (volatile DWORD *)(obj + 0x880);
    volatile DWORD *ack = (volatile DWORD *)(obj + 0x884);
    DWORD start = timeGetTime();
    InterlockedExchange((LONG *)stop, 1); // full-barrier release store
    SetEvent((HANDLE)ev);                 // wake the body's 200 ms wait now
    int loggedLate = 0;
    while (InterlockedOr((LONG *)ack, 0) == 0) { // full-barrier acquire read
        uint32_t now = timeGetTime();
        if (!loggedLate && ThreadFix_TimeoutExpired(start, now, SOUNDFIX_STOCK_BUDGET_MS)) {
            loggedLate = 1;
            re_log("sound: stop wait passed the stock 1500 ms budget at %u ms "
                   "(body still pumping) - stock would have torn down early",
                   (unsigned)(now - start));
        }
        if (ThreadFix_TimeoutExpired(start, now, SOUNDFIX_BUDGET_MS)) {
            re_log("sound: stop wait gave up after 10000 ms (thread handle %p)",
                   (HANDLE)(uintptr_t)thr);
            return 0;
        }
        Sleep(1); // yield to the body (priority 1 = above normal) every round
    }
    return 1;
}
