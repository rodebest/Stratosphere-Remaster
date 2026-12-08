// Shared header for Milestone I36: src/game/explore.cpp - the explore.cpp world-init /
// ray-picking / cursor / net-purge batch (reply M050). Structs that already live in
// component.h / projectile.h are NOT duplicated here.
#pragma once

#include <stddef.h>
#include <stdint.h>

// CGameClock - the fixed-timestep game clock object. The .data instance whose field
// aliases RE_NOTES 4.1 lists (clampTicks30 = 0x005bd958 holding 31, pausedFlag38 =
// 0x005bd960 pause counter, pausedMs3c = 0x005bd964 frozen ms, epoch40 = 0x005bd968
// clock epoch) implies base 0x005bd928; the receiver is passed in ECX (thiscall).
// Field offsets asm-checked in session 127 from Clock_AdvanceTime 0x004a43e0
// (decomp/strat_all.asm 004a43e0..004a4469, see RE_NOTES:176-181).
#pragma pack(push, 1)
struct CGameClock {
    uint8_t  unk_00[0x10];
    uint32_t elapsedMs10;    // 0x10: gameMs - clampTicks30*6 (186 in .data)
    uint8_t  unk_14[8];
    float    elapsedSec1c;   // 0x1c: (float)elapsedMs10 * [0x0053cfb0] = 0.001f
    uint8_t  unk_20[4];
    uint32_t ticks24;        // 0x24: gameMs >> 5 (32 ms fixed-step tick counter)
    uint8_t  unk_28[8];
    int32_t  clampTicks30;   // 0x30: 31 in .data (mask / 6-tick clamp constant)
    uint8_t  unk_34[4];
    int32_t  pausedFlag38;   // 0x38: pause counter (nonzero = paused)
    uint32_t pausedMs3c;     // 0x3c: frozen ms latched while paused
    uint32_t epoch40;        // 0x40: clock epoch (timeGetTime base)
};
#pragma pack(pop)
static_assert(sizeof(CGameClock) == 0x44, "CGameClock size");
static_assert(offsetof(CGameClock, elapsedMs10) == 0x10, "CGameClock::elapsedMs10");
static_assert(offsetof(CGameClock, elapsedSec1c) == 0x1c, "CGameClock::elapsedSec1c");
static_assert(offsetof(CGameClock, ticks24) == 0x24, "CGameClock::ticks24");
static_assert(offsetof(CGameClock, clampTicks30) == 0x30, "CGameClock::clampTicks30");
static_assert(offsetof(CGameClock, pausedFlag38) == 0x38, "CGameClock::pausedFlag38");
static_assert(offsetof(CGameClock, pausedMs3c) == 0x3c, "CGameClock::pausedMs3c");
static_assert(offsetof(CGameClock, epoch40) == 0x40, "CGameClock::epoch40");

// 0x004a43e0 (RE_NOTES:177 canonical name Clock_AdvanceTime; reply M050 called it
// CGameClock_SetElapsedMilliseconds): thiscall ECX = clock object, stack arg = ms,
// RET 0x4. Body verified against decomp/strat_all.asm this session; see explore.cpp.
void __attribute__((thiscall)) Clock_AdvanceTime(CGameClock *self, uint32_t deltaMs);
