// Wrap-safe timeout math for thread-stop waits (Milestone 11).
//
// The 1998 sound/input stop loops compare timeGetTime() against start+1500
// directly (e.g. 0x0051ed97 CMP EAX,ESI with ESI=start+0x5dc), which silently
// breaks when the 32 ms tick counter wraps at 49.7 days: start+timeout wraps
// before now does, so the loop exits early (or spins 1500 ms extra).
// The wrap-safe form subtracts first and compares the elapsed delta.
#pragma once
#include <stdint.h>

// 1 if the wait started at `start` has run `timeout_ms` or longer when the
// current tick is `now` (uint32_t subtraction, so a tick-counter wrap cannot
// shorten or extend the wait).
static inline int ThreadFix_TimeoutExpired(uint32_t start, uint32_t now,
                                           uint32_t timeout_ms)
{
    return (uint32_t)(now - start) >= timeout_ms;
}
