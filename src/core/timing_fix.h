// Pure math helpers for the Milestone-5 timing fixes. Header-only static inline so
// both the hook code (src/game/clock_fixes.cpp) and the unit tests
// (tests/unit_tests.cpp) share one implementation.
#pragma once

// ---- Milestone 8: CameraDtFix (skip | nudge | off) ----
//
// Correction 2026-10-26: the "camera" updates below are the rain (Cam2 =
// CRainWeatherSystem, 0x004d5ba0) and snow (CamChase = CSnowWeatherSystem,
// 0x004d79b0) weather particle systems of sky.cpp, not cameras (RE_NOTES.md
// section 6 banner). The names are legacy and kept so they match the ini key and
// Ghidra. Read "camera" here as "weather particle system".
//
// Asm model (decomp/strat_all.asm, byte-verified 2026-10-25; RE_NOTES.md 6.4/8):
// Both camera updates (CamChase_UpdateFrame 0x004d79b0, Cam2 entry 0x004d5ba0)
// branch on cam+0x40 with FLD [ESI+0x40] / FCOMP dword [0.0] / FNSTSW AX /
// TEST AH,0x40 / JZ (Cam2 gate 0x004d5bb4..0x004d5bc2 -> 0x004d5c0b, CamChase
// 0x004d79c4..0x004d79d2 -> 0x004d7a1b). cam+0x40 is a frames-since-retarget
// counter (every path adds 1 via FSUB dword [-1.0]; 0x0053d378/0x0053d3e8 hold
// -1.0), so exactly two cases exist:
//   cam+0x40 == 0.0f  ->  the JZ is not taken: the fall-through "snap" path
//     (Cam2 0x004d5bc4..0x004d5c06, CamChase 0x004d79d4..0x004d7a16) stores dt
//     into cam+0x38, copies the arg vector into cam+0x2c and jumps to the tail.
//     No division anywhere. (The other reading - division block on cam+0x40==0 -
//     is impossible: it would run FDIV [ESI+0x40] with the counter still 0 on
//     the first frame of every camera object and then never interpolate again.)
//   cam+0x40 != 0.0f  ->  the JZ target: the interpolation block. Its x87 chain
//     (Cam2 0x004d5c0b..0x004d5cae, CamChase 0x004d7a1b..0x004d7aca) computes
//     the position-delta extrapolation factor
//         mult = 1.0 / (dt - [cam+0x38])
//     as FSUB dword [ESI+0x38] (0x004d5c0f / 0x004d7a1f = dt - prevDt) then
//     FDIV ST0,ST3 (0x004d5c2a / 0x004d7a3a) dividing the constant 1.0
//     ([0x0053d37c] / [0x0053d3ec], both read from the image as 3f800000) by
//     that difference; FMUL dword [ESP+0x10] x3 (0x004d5c69../0x004d7a79..)
//     multiplies the (arg - cam+0x2c) deltas by mult, FADD [EAX] re-adds the
//     arg vector, and the result lands in the camera state the tail uses.
//     The only other division, FDIV dword [ESI+0x40] (0x004d5c39 / 0x004d7a49),
//     divides by the frame counter (>= 1) - harmless. cam+0x3c is updated to
//     ((dt-prevDt)-cam+0x3c)/cam+0x40 + cam+0x3c and converges toward dt-prevDt,
//     which is why the block's own factor mult*cam+0x3c stays ~1/cam+0x40 on
//     healthy frames.
//   => The only zero divisor is dt - [cam+0x38]: two consecutive frames with the
//      SAME dt give 1/0 = INF, which the FMULs spread over the camera placement
//      (0/0 NaN when the arg delta is 0 as well). Routine on fast CPUs because
//      timeBeginPeriod(30) pins the tick. dt == 0 alone is harmless unless the
//      previous frame's dt was 0 too - which the dt == prevDt test covers.
//      (An earlier M8 draft claimed "the hazard is dt == 0.0f, equal dt values
//      are harmless because dt/prevDt == 1"; it had misread the FSUB as FDIV -
//      the binary computes no dt/prevDt quotient.)
//
// Guard per mode (ini [camera] cameradtfix, default skip):
//   off   (0): pass dt through untouched (stock behaviour, INF possible).
//   nudge (1): on a division frame with dt == prevDt, substitute dt = dt+1e-5
//     (CamFix_GuardDt, the audited Milestone-5 guard). The divisor becomes
//     1e-5, so mult = 1e5 is finite but huge - audit F7's "can jump the
//     camera" (the extrapolation overshoots); kept for the A/B comparison.
//   skip  (2): on a division frame with dt == prevDt, do not call the original
//     at all. The camera keeps its previous state (audit F7's "skip the
//     smoothing, keep the previous position") and the next frame with
//     dt != prevDt interpolates normally. Review 2.7: not calling the original
//     also skips the rest of that frame's weather work (particle moves, wind,
//     respawns, the render-state calls 0x004721b0/0x00472250), so particles
//     stand still for that frame. Kept selectable for the A/B run.
//   snap  (3, review 2.7, 2026-11-10, the default since then): on a division
//     frame with dt == prevDt, store 0.0f into cam+0x40 and call the original.
//     Its own gate then takes the snap path (no division; the whole rest of the
//     per-frame weather work runs as on any frame), and afterwards
//     CamFix_SnapState writes the two fields the interpolation block would have
//     stored with a zero divisor: cam+0x40 = counter - (-1.0) and cam+0x3c =
//     avg + (0 - avg)/counter (same x87 order). cam+0x38 = dt and cam+0x2c =
//     target are stored by the snap path itself, the same values as the
//     interpolation block. The only difference from the original is the frame's
//     extrapolated point: the target itself instead of INF/NaN. That point feeds
//     the wind-grid lookups (0x0045cc30, 0x004d61a0) and the respawn positions
//     of particles (chase 0x004d7c48/0x004d7c56 and 0x004d7de0, rain
//     0x004d5e95/0x004d5ea3); with INF/NaN the original reads wind cell (0,0)
//     (__ftol indefinite -> low dword 0) and puts respawned particles at INF/NaN.
// Snap frames (cam+0x40 == 0, or NaN: FCOMP unordered also sets C3) never
// divide, so every mode passes them through untouched - the wrapper never skips
// the snap or any other per-frame work.
//
// "dt == prevDt" is tested as the original computes the divisor: the 80-bit
// difference dt - prevDt is exactly 0 (for finite floats the same as dt ==
// prevDt; INF - INF is NaN, not 0, so it is not a zero divisor).
//
// Returns 1 = call the original with *dtOut; 0 = skip the call entirely;
// 2 = snap mode: force the snap path, call with dt, then CamFix_SnapState.
#define CAMFIX_DT_OFF 0
#define CAMFIX_DT_NUDGE 1
#define CAMFIX_DT_SKIP 2
#define CAMFIX_DT_SNAP 3

// Both weather updates: MSVC __thiscall, four stack args, RET 0x10.
typedef void(__attribute__((thiscall)) *CamFixUpdateFn)(void *cam, float dt, const void *p1,
                                                         const void *p2, void *p3);
// The hook body (src/game/clock_fixes.cpp): applies `mode` around a call of orig.
void CamFix_RunUpdate(CamFixUpdateFn orig, int mode, void *cam, float dt, const void *p1,
                      const void *p2, void *p3);
// Force the [camera] cameradtfix mode without the ini (M127d-1 self-test: the
// full rebuild of 0x004d5ba0 branches on it; the self-test runs with OFF).
void CamFix_ForceDtMode(int mode);

// The state the interpolation block (0x004d7a1b.. / 0x004d5c0b..) stores when
// its divisor dt - prevDt is exactly 0: FLD [cam+0x40] / FSUB [-1.0] / FSTP
// [cam+0x40]; and ST0 = 0 - [cam+0x3c], FDIV [cam+0x40], FADD [cam+0x3c],
// FSTP [cam+0x3c] (chase 0x004d7a33..0x004d7a5e). cnt = the counter before the
// update, avg = the old [cam+0x3c]. long double keeps the 80-bit intermediates.
static inline void CamFix_SnapState(float cnt, float avg, float *cam40, float *cam3c)
{
    long double q = (0.0L - (long double)avg) / (long double)cnt;
    *cam3c = (float)(q + (long double)avg);
    *cam40 = (float)((long double)cnt - (long double)-1.0f);
}

// The Milestone-5 nudge core (audit F7's "1e-5 behaviour"): make the
// dt - prevDt divisor nonzero again while changing dt as little as possible.
static inline float CamFix_GuardDt(float dt, float prevDt)
{
    if (dt != prevDt)
        return dt;
    float nudged = dt + 1e-5f;
    if (nudged != dt)
        return nudged;
    nudged = dt + dt * 1e-5f;
    return nudged;
}

static inline int CamFix_CameraDt(float dt, float cam40, float prevDt, int mode,
                                  float *dtOut)
{
    // Snap frame = FCOMP C3 set: cam40 == 0 or unordered (NaN).
    int snapFrame = !(cam40 < 0.0f || cam40 > 0.0f);
    int zeroDivisor = ((long double)dt - (long double)prevDt) == 0.0L;
    *dtOut = dt;
    if (mode == CAMFIX_DT_OFF || snapFrame || !zeroDivisor)
        return 1;
    if (mode == CAMFIX_DT_SKIP)
        return 0; // defer: the next frame with dt != prevDt does the placement
    if (mode == CAMFIX_DT_SNAP)
        return 2;
    *dtOut = CamFix_GuardDt(dt, prevDt);
    return 1;
}

// Frame limiter: the pacing moved to src/core/frame_pacer.h (review 2.8,
// 2026-11-10). The old FrameLimit_SleepMs returned 0 ("due") for any remainder
// under 2 ms, so the limiter let every frame go up to 2 ms early (measured: 63.9
// fps at maxfps=60, 175 fps at maxfps=144).
