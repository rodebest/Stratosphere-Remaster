// Frame pacer for the [fps] maxfps limiter (review 2.8, 2026-11-10).
//
// Header-only and free of game state, so tools and tests can link it alone
// (the hook side is FrameLimit_Init/Wait in src/game/clock_fixes.cpp).
//
// Pacing: a fixed grid of deadlines. Each wait sleeps until `next`, then moves
// `next` on by exactly one interval (FramePacer_NextDeadline), so a late wake-up
// does not push every later frame back; when the caller is a whole interval or
// more behind (a slow frame, a load, a breakpoint) the grid is reset to now +
// interval instead of rushing frames to catch up.
//
// Waiting, in order of preference:
//   1. FP_TIMER_HIGHRES: a waitable timer created with
//      CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (Windows 10 1803 and later). It
//      wakes within a fraction of a millisecond of the due time without changing
//      the process timer resolution (the game pins it with timeBeginPeriod(30),
//      RE_NOTES.md line 154, and its timeGetTime dt must stay as it is).
//      The timer is aimed `spin` ticks before the deadline and the rest is
//      polled with YieldProcessor; spin 0 (the default) means no polling at all.
//   2. FP_SLEEP (fallback when the flag is refused, or hirestimer=0): Sleep(1)
//      while more than one system timer period (+1 ms) is left, then the rest
//      is polled with SwitchToThread. The poll is up to one timer period long
//      (15.6 ms at the default resolution), because Sleep cannot wake earlier
//      than the next timer tick; that is the price of not calling
//      timeBeginPeriod(1).
#pragma once
#include <windows.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

enum { FP_OFF = 0, FP_TIMER_HIGHRES = 1, FP_SLEEP = 2 };

struct FramePacer {
    long long freq;      // QPC ticks per second
    long long interval;  // QPC ticks per frame (0 = pacer off)
    long long next;      // QPC time the next frame is due (valid when have)
    long long spin;      // ticks before the deadline polled instead of slept
    long long sleepGran; // FP_SLEEP: ticks of one system timer period
    HANDLE timer;        // FP_TIMER_HIGHRES
    int mode;
    int have;
};

// The deadline after `due`, given the time `now` (>= due) the wait ended.
// On the grid: due + interval. A whole interval or more behind: now + interval.
static inline long long FramePacer_NextDeadline(long long due, long long now,
                                                long long interval)
{
    if (now - due >= interval)
        return now + interval;
    return due + interval;
}

// Current system timer period in QPC ticks (NtQueryTimerResolution, 100 ns
// units); 15.625 ms when it cannot be read.
static inline long long FramePacer_TimerPeriodTicks(long long freq)
{
    typedef LONG(WINAPI * QueryResFn)(PULONG, PULONG, PULONG);
    ULONG coarsest = 0, finest = 0, current = 0; // 100 ns units
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    QueryResFn q = nt ? (QueryResFn)(void *)GetProcAddress(nt, "NtQueryTimerResolution") : 0;
    if (!q || q(&coarsest, &finest, &current) != 0 || current == 0)
        current = 156250;
    return (long long)current * freq / 10000000LL;
}

// fps 0 (or a frequency that makes the interval 0) leaves the pacer off.
// spinUs: microseconds before each deadline that are polled (high-res mode).
// allowHighRes 0 forces the FP_SLEEP fallback. Returns the mode.
static inline int FramePacer_Init(FramePacer *p, int fps, int spinUs, int allowHighRes)
{
    LARGE_INTEGER f;
    p->timer = 0;
    p->have = 0;
    p->next = 0;
    p->mode = FP_OFF;
    QueryPerformanceFrequency(&f);
    p->freq = f.QuadPart;
    p->interval = fps > 0 ? f.QuadPart / fps : 0;
    if (spinUs < 0)
        spinUs = 0;
    p->spin = (long long)spinUs * f.QuadPart / 1000000LL;
    p->sleepGran = FramePacer_TimerPeriodTicks(f.QuadPart);
    if (!p->interval)
        return p->mode;
    if (allowHighRes)
        p->timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                          TIMER_ALL_ACCESS);
    p->mode = p->timer ? FP_TIMER_HIGHRES : FP_SLEEP;
    return p->mode;
}

static inline long long FramePacer_Now(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

// Called once per frame. The first call only starts the grid.
static inline void FramePacer_Wait(FramePacer *p)
{
    if (!p->interval)
        return;
    long long now = FramePacer_Now();
    if (!p->have) {
        p->next = now + p->interval;
        p->have = 1;
        return;
    }
    if (now < p->next) {
        if (p->mode == FP_TIMER_HIGHRES) {
            long long wake = p->next - p->spin - now;
            if (wake > 0) {
                LARGE_INTEGER due; // relative, 100 ns units, negative
                due.QuadPart = -(long long)(wake * 10000000LL / p->freq);
                if (due.QuadPart < 0 &&
                    SetWaitableTimerEx(p->timer, &due, 0, NULL, NULL, NULL, 0))
                    WaitForSingleObject(p->timer, INFINITE);
            }
            for (now = FramePacer_Now(); now < p->next; now = FramePacer_Now())
                YieldProcessor();
        } else {
            for (now = FramePacer_Now(); p->next - now > p->sleepGran + p->freq / 1000;
                 now = FramePacer_Now())
                Sleep(1);
            for (; now < p->next; now = FramePacer_Now())
                SwitchToThread();
        }
    }
    p->next = FramePacer_NextDeadline(p->next, now, p->interval);
}
