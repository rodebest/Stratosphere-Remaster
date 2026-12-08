// src/core/trace.h - Milestone 129a: per-simulation-tick trace (STRAT_RE_TRACE).
//
// Off unless the environment variable STRAT_RE_TRACE is set (any value) when the
// DLL/image loads - the same rule as RE_WRAP_ENV in src/core/re.h. With the
// variable unset the cost at the call site is one int test.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Set to 1 at load time when STRAT_RE_TRACE is present; trace.cpp owns it.
extern int g_strat_tick_trace;

// Appends one line for the simulation tick that has just completed. Called from
// the end of the tick-loop body of the rebuilt Clock_MissionTick (0x004a3d40)
// in src/game/clock_fixes.cpp - mission thread only, no locking. Every game
// state read inside is NULL-guarded; it never changes game state.
void Strat_TickTrace(void);

// Plan step 4 (headless_verification_plan.md H2): STRAT_RE_TRACE_AV (any value) makes the
// null backend in src/debug/headless_sim.cpp hash every draw call, blit, presented frame
// and sound call into these accumulators; each trace line prints and then clears them as
//   rh=<render hash> rc=<render calls> sh=<sound hash> sc=<sound calls>
// trace.cpp owns them; headless_sim.cpp only adds (Strat_AvMix).
extern int g_strat_trace_av;
extern uint32_t g_strat_trace_line;   // tick= of the trace line the current calls go into
extern uint32_t g_strat_render_hash, g_strat_render_calls;
extern uint32_t g_strat_sound_hash, g_strat_sound_calls;
// DirectPlay Send/Receive hashes (140n): mixed by headless_sim.cpp under a CS.
extern uint32_t g_strat_net_hash, g_strat_net_calls;
// FNV-1a over n bytes into *h (start value 2166136261 after each clear).
void Strat_AvMix(uint32_t *h, const void *p, uint32_t n);
void Strat_NetAvMix(uint32_t tag, uint32_t hr, uint32_t norm_from, uint32_t norm_to,
                    uint32_t flags, const void *data, uint32_t size);

// PT10: STRAT_RE_SEED test aid (trace.cpp): pending = 1 until the first mission tick.
extern int g_strat_seed_pending;
extern uint32_t g_strat_seed_value;
void Strat_SeedOnce(void);

#ifdef __cplusplus
}
#endif
