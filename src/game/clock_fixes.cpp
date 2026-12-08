// x87.h requires this pragma (build.ps1 uses -std=gnu++17, default excess-precision=fast
// lets a float local stay unrounded in a register; M127d-1 seen from the self-test):
#pragma GCC optimize("excess-precision=standard")
// Milestone 5 hooks: frame limiter (MaxFPS), weather-particle dt guard, NoCD switch.
// Addresses reverse-engineered in Milestones 2-4 (RE_NOTES.md sections 2 and 4).
//
// 1. Frame limiter. The per-frame clock ticks are paced so [fps] maxfps from
//    modern_patch.ini sleeps the frame down to a cap (0 = stock, uncapped):
//      - Clock_MissionTick 0x004a3d40 (__fastcall, ECX = mission-state flag from
//        0x005be2f0; called exactly once per mission frame from the mission frame
//        Render_MasterFrameUpdate 0x004d0350's mutually exclusive branches). Since I95
//        (session 505)
//        this address is a FULL REBUILD (RE_REPLACE_SIG below, the original body
//        replaced by C); the Init/Wait calls live at the top of that body. The
//        earlier 11 B RE_WRAP_SIG wrapper is deleted (one hook per address).
//      - Clock_MenuTick 0x00450570 (__cdecl void, called once per world-editor
//        frame from WorldEditor_MainFrameLoop 0x00450360 at 0x0045042d). Since I122
//        (session 166) this
//        address is also a FULL REBUILD (RE_REPLACE_SIG below, the original body
//        replaced by C); the earlier 14 B RE_WRAP_SIG wrapper is deleted (one
//        hook per address) and its Init/Wait calls sit at the top of the body.
//    The game's dt comes from timeGetTime pinned at 30 ms (timeBeginPeriod(30),
//    LAB_004a3c40), so the limiter only paces the frame loop; the dt values the game
//    itself computes are left untouched.
//
// 2. Weather-particle FDIV guard (Milestone 8, [camera] cameradtfix = snap | skip |
//    nudge | off, default snap since review 2.7 (2026-11-10), skip before; asm model
//    and the exact rule of each mode in timing_fix.h / RE_NOTES.md 6.4 and 8).
//    Correction 2026-10-26: the two guarded updates are NOT cameras. They are the
//    rain (Cam2 = CRainWeatherSystem, vtable 0x0053d380, update 0x004d5ba0) and
//    snow (CamChase = CSnowWeatherSystem, vtable 0x0053d3f0, update 0x004d79b0)
//    particle systems of sky.cpp (RE_NOTES.md section 6 banner). The Cam*/camera
//    identifiers and the ini key are legacy names, kept so existing ini files and
//    Ghidra names still match. Read "camera" below as "weather particle system".
//    Both updates branch on cam+0x40, a frames-since-retarget counter
//    (byte-verified: Cam2 gate 0x004d5bb4..0x004d5bc2, CamChase 0x004d79c4..
//    0x004d79d2 - FLD [ESI+0x40] / FCOMP dword [0.0] / FNSTSW AX / TEST AH,0x40
//    / JZ). cam+0x40 == 0.0f = the snap path (no division at all); cam+0x40 !=
//    0.0f = the interpolation block, whose chain computes 1.0/(dt - [cam+0x38])
//    (FSUB dword [ESI+0x38] 0x004d5c0f/0x004d7a1f, then FDIV ST0,ST3
//    0x004d5c2a/0x004d7a3a over the constant 1.0) and multiplies the position
//    deltas by it (FMUL [ESP+0x10] x3). Two consecutive frames with the same dt
//    make the divisor exactly 0 -> INF -> the extrapolation corrupts the camera
//    (routine on fast CPUs: timeBeginPeriod(30) pins the tick). The only other
//    division, FDIV [ESI+0x40] 0x004d5c39/0x004d7a49, divides by the frame
//    counter (>= 1) and is harmless. Missions without weather never create the
//    object (the active-weather pointer g_camChasePtr 0x005e0a44 stays 0), so
//    these guards only matter in rain or snow missions.
//      snap  (default): on a division frame with dt == [cam+0x38], set cam+0x40
//            to 0 so the original takes its own snap path (no division, all the
//            other per-frame weather work runs), then store the counter and the
//            running average the interpolation block would have stored.
//      skip: on such a frame do not call the original - the particles keep
//            their previous state for that frame (the whole update is skipped).
//      nudge: substitute dt = dt+1e-5 for that pass (the Milestone-5 guard;
//            finite, but 1/(dt-prevDt) = 1e5 overshoots - audit F7's jump risk).
//      off:   stock behaviour (INF can corrupt the placement).
//
// 3. NoCD. VerifyCDROMContents 0x00522bd0 (__cdecl void, called once from
//    CFileManager_MountZprArchivesPass 0x004ddd90) scans for the CD and normally falls
//    back to .\fmv\intro.fmv by setting g_cdRomDriveReady_5f00bc = 1 (its own prologue
//    at 0x00522bdb). With [misc] nocd=1
//    the scan is skipped: the local-asset fallback flag is set and no CD paths
//    (g_CdDriveLetter, 0x005f00c0) are used - the game's No-CD fallback from M2.
//    Since I58 chunk 4 the 0x00522bd0 body is fully rebuilt (CDRom_InitAndVerifyGame-
//    Disc in smack_player.cpp) and carries that nocd branch itself; no hook for this
//    address is left in this file.
//
// Every hook carries a runtime byte signature (RE_*_SIG): re_install_all verifies the
// original image still holds these exact bytes before patching and skips the hook
// otherwise, so a wrong build or shifted offset can never corrupt the image.
#include "../core/re.h"
#include "../core/config.h"
#include "../core/timing_fix.h"
#include "../core/frame_pacer.h"
#include "../core/trace.h"    // M129a: per-tick trace (g_strat_tick_trace flag)
#include "../data/globals.h"
#include "cursor.h"   // imp_timeGetTime (M126a: direct timeGetTime call)
#include "explore.h"  // CGameClock fields + Clock_AdvanceTime (REBUILT 0x004a43e0)
#include "x87.h"      // ld + comparison helpers (M127d-1 Cam2_Update rebuild)
#include <string.h>

struct CProjectileOrEffect; // defined in component.h:1068; needed by the
                            // g_pObjListA/B/C_5acc40/08/d8 macros (globals.h:759-765)

namespace {
// ---------------- frame limiter ----------------
// Review 2.8 (2026-11-10): the pacing itself is FramePacer (src/core/frame_pacer.h:
// a deadline grid advanced by one interval per frame, a high-resolution waitable
// timer, Sleep fallback). Both clock ticks share this one pacer, as before.
int g_maxFps;
int g_limInited;
FramePacer g_pacer;

// Review 5.3 (2026-11-11): STRAT_RE_LOG_FPUCW=1 logs the x87 control word the game runs
// with, read at the top of every clock tick (mission and menu) and written to
// strat_re.log on the first tick, then once per second:
//   fpucw: 027f (precision 53-bit, rounding nearest) in mission; 61 ticks, 0 changes since the last line
// "changes" counts ticks whose value differs from the tick before, so a value that
// flips between frames shows even when the logged samples look steady. Off by
// default: one static test per tick. Direct3D of that era may switch the FPU to
// 24-bit precision; the self-test can then run under that value
// (STRAT_RE_SELFTEST_CW, selftest.ps1 -ControlWord).
void FpuCwLog_Tick(const char *where)
{
    static int state;          // 0 = env not read yet, 1 = on, -1 = off
    static DWORD lastLine;
    static unsigned lastCw = 0x10000u, ticks, changes;
    if (state < 0)
        return;
    if (state == 0) {
        char e[8];
        DWORD n = GetEnvironmentVariableA("STRAT_RE_LOG_FPUCW", e, sizeof e);
        state = (n > 0 && n < sizeof e && e[0] == '1') ? 1 : -1;
        if (state < 0)
            return;
    }
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    DWORD now = GetTickCount();
    int first = lastCw == 0x10000u;
    ticks++;
    if (!first && cw != lastCw)
        changes++;
    lastCw = cw;
    if (!first && now - lastLine < 1000)
        return;
    static const char *const pc[4] = {"24-bit", "reserved", "53-bit", "64-bit"};
    static const char *const rc[4] = {"nearest", "down", "up", "chop"};
    re_log("fpucw: %04x (precision %s, rounding %s) in %s; %u ticks, %u changes since the last line",
           (unsigned)cw, pc[(cw >> 8) & 3], rc[(cw >> 10) & 3], where, ticks, changes);
    lastLine = now;
    ticks = changes = 0;
}

void FrameLimit_Wait(const char *where)
{
    FpuCwLog_Tick(where);
    FramePacer_Wait(&g_pacer); // no-op when maxfps is 0
}

void FrameLimit_Init(void)
{
    g_limInited = 1;
    // 140-ini: the frame-rate cap is a deviation; strict-1998 = no cap, even against an
    // ini key (spinus/hirestimer only tune the pacer and stay as set).
    g_maxFps = Config_Strict1998() ? 0 : Config_Int("fps", "maxfps", 0);
    if (g_maxFps < 0)
        g_maxFps = 0;
    if (g_maxFps > 1000)
        g_maxFps = 1000;
    int spinUs = Config_Int("fps", "spinus", 0);
    if (spinUs < 0)
        spinUs = 0;
    if (spinUs > 2000)
        spinUs = 2000;
    int hires = Config_Bool("fps", "hirestimer", 1);
    int mode = FramePacer_Init(&g_pacer, g_maxFps, spinUs, hires);
    if (mode == FP_OFF)
        return; // 0 (stock, uncapped) or an absurd value
    re_log("fps: MaxFPS=%d (interval %.3f ms), wait=%s, spin %d us", g_maxFps,
           1000.0 / g_maxFps,
           mode == FP_TIMER_HIGHRES ? "high-res timer"
                                    : (hires ? "Sleep (high-res timer not available)"
                                             : "Sleep (hirestimer=0)"),
           spinUs);
}

} // namespace

// ---------------- I95 (M083_reply): the game clock, full rebuild ----------------
//
// 0x004a43c0 GameClock_GetElapsedTimeMs - canonical existing name (menu.cpp:2166
// RE_FUNC macro; RE_NOTES:176 early name Clock_GetGameMs; the reply's
// "Clock_GetElapsed" is NOT used). 0x004a3d40 Clock_MissionTick - canonical
// (RE_NOTES:182, renderqueue.cpp:3142). The 11 B RE_WRAP_SIG frame-limiter
// wrapper that stood here is DELETED: FrameLimit_Init/Wait (still behind
// [fps] maxfps, default 0 = stock uncapped) now runs at the top of the rebuilt
// body; the original 1653 B body is replaced by the C below.
//
// asm read IN FULL THIS session (python tools/scripts/fnctx.py 0x004a43c0 and
// 0x004a3d40 --no-c): 004a43c0..0x004a43db (28 B) and 004a3d40..0x004a43b3
// (1653 B). Every branch below cites its original address.
//
// ABI: every CALL 0x004a3d40 is inside MainLoop_Frame 0x004d0350 at
// 0x004d0439/0x004d04bc/0x004d052d/0x004d05cf: MOV ECX,[0x005be2f0]; CALL with
// no ADD ESP -> __fastcall ECX = mission-state flag; the body never reads EDX
// (scan of 004a3d40..0x004a43b3: EDX only written before use); plain RET.
//
// NOT self-testable: live timeGetTime via the IAT slot 0x006007b0, live VFS/
// sound/music state and the whole game object graph.

// ---- file-local globals (no globals.h entry; existing aliases noted) ----

// ---- callees (ABI per the call sites in this fn's asm: no ADD ESP after any
// CALL -> thiscall/fastcall or 0-arg cdecl; RET n = 4 per PUSHed arg; the
// function-pointer attribute form follows explore.cpp:998) ----
#define CDynArray_GetElementPtr RE_FUNC(void *(__attribute__((fastcall)) *)(void *, int32_t), 0x004352b0) // ECX=arr EDX=i plain RET; NULL arr -> NULL, i<0 -> last, i>=count -> NULL (scenevis.cpp:23)
#define CJumpgateObject_ResetStateAndTimers RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0048ecc0) // REBUILT world.cpp:18735 (patched VA = A/B)
#define CJumpgateObject_UpdateAnimationAndTeleportFortresses RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00491790) // REBUILT world.cpp:20041 (reply's shorter name NOT canonical)
#define Floatstone_ResetTimers  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00464420) // REBUILT entities.cpp:547
#define Floatstone_Update       RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00464480) // REBUILT entities.cpp:808
#define Input_ProcessGameHotkeys RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004e4c80)     // REBUILT menu.cpp:1061
#define CursorMgr_UpdateDemoPlaybackCursor RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004e6950) // REBUILT menu.cpp:1351
#define CNetTransport_UpdateAndDispatchQueues RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0040ffe0) // REBUILT net_transport.cpp:1291; ECX = *g_NetSession_574644 (004a4060/004a4066)
#define CScriptVM_ExecuteSlice  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004b10a0) // REBUILT scriptvm.cpp:1958; sky.h:395 same name; no NULL guard (004a406b)
#define CFortress_UpdateTick    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00432a90) // NOT rebuilt (fortress_ai.cpp:1355); plain RET (004a4082)
#define Proj_UpdatePhysicsStep  RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004675a0) // REBUILT projectile.cpp:440
#define Proj_UpdateLifetime     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00469840) // REBUILT projectile.cpp:1095
#define CollisionUpdate         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0046b8f0) // REBUILT projectile.cpp:2879; component.cpp:77 same name
#define Proj_DeactivateAndReturnToPool RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00466590) // REBUILT projectile.cpp:125; PUSH 0, RET 4, EAX = next (004a40c9-d1)
#define CCameraController_UpdateAndApplyMatrices RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x004ae220) // REBUILT camera.cpp:1143; ECX = [0x005bde80] VALUE (004a4164-6f)
#define Physics_CheckAllFortressHullPairCollisions RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x0049a120) // REBUILT world.cpp:19331 (reply's Physics_CheckAllFortressPairCollisions NOT canonical)
#define Physics_CheckAllFortressesAgainstTerrain RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00494790) // REBUILT world.cpp:21500
#define Explore_PurgeDisconnectedPlayerEntities RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004a4470) // REBUILT explore.cpp:149
#define CFortress_Shutdown      RE_FUNC(void *(*(__attribute__((thiscall)) *)(void *)), 0x0042d870) // NOT rebuilt; menu.cpp:337 name; EAX = next (004a4286-8b)
#define CFortress_RebuildFortressGeometryIfDirty RE_FUNC(void (__attribute__((thiscall)) *)(void *, int, int), 0x00430bd0) // NOT rebuilt; net_sync.cpp:210 name; PUSH 0,0 RET 8 (004a42a9-ad)
#define CNetWorldSyncManager_ShutdownAndDestroyGlobal RE_FUNC(void (__attribute__((fastcall)) *)(void **, int32_t), 0x0041ce00) // NOT rebuilt; mpsetup.cpp:2792: ECX = ADDRESS of 0x00574644 slot, EDX = 0 (004a4391-98)
#define Sound_Crossfade         RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *), 0x00520980) // NOT rebuilt; PUSH new then old -> (ECX=[0x5b78c8], old, new), RET 8 (004a401a-22)

// 0x004a43c0, size 28: __thiscall ECX = clock object (call sites always pass
// the .data instance g_GameClockObj_5bd928), plain RET. 004a43c3-c8:
// [obj+0x38] (pause counter) != 0 -> return [obj+0x3c] (frozen ms, 004a43ca);
// 004a43cf: CALL dword [0x006007b0] = timeGetTime IAT (imp_timeGetTime,
// cursor.h:178); 004a43d5-d9: return (int)(now - [obj+0x40]).
int __attribute__((thiscall)) GameClock_GetElapsedTimeMs(void *clockObj)
{
    CGameClock *cl = (CGameClock *)clockObj;
    if (cl->pausedFlag38 != 0)
        return (int)cl->pausedMs3c;                    // 004a43ca-43cd
    return (int)(imp_timeGetTime() - cl->epoch40);     // 004a43cf-43d9
}
RE_REPLACE_SIG(0x004a43c0, GameClock_GetElapsedTimeMs, "clock", "568bf18b46");

// 0x004a3d40 Clock_MissionTick, size 1653. Entry gates 004a3d48-63:
// CMP ECX,EBX / CMP [0x00574b1c],EBX / CMP [0x00574b20],EBX, each JNZ to
// 0x004a42c0 (the else path below).
void __attribute__((fastcall)) Clock_MissionTick(int32_t state)
{
    typedef void(__attribute__((thiscall)) *ObjVoidFn)(void *);

    if (!g_limInited)
        FrameLimit_Init();
    FrameLimit_Wait("mission");

    if (state == 0 && g_missionStateFlag1_574b1c == 0 && g_missionStateFlag2_574b20 == 0) {
        // ---------------- mission branch 004a3d69..0x004a42bf ----------------
        if (g_strat_seed_pending)                               // PT10 test aid, env STRAT_RE_SEED (trace.cpp)
            Strat_SeedOnce();
        if (g_5b9e5c != 0) {                                    // 004a3d69-76 JZ 004a3ece
            if (g_NetSession_574644 == NULL) {                  // 004a3d7c-82 JNZ 004a3ec8
                int32_t pc = g_ClockPauseCount_5bd960;          // 004a3d88
                while (pc != 0) {                               // 004a3d8d-8f JZ 004a3db2, back edge 004a3db0
                    pc--;                                       // 004a3d91 DEC EAX
                    g_ClockPauseCount_5bd960 = pc;              // 004a3d92
                    if (pc == 0)                                // 004a3d97 JNZ 004a3dae
                        Clock_AdvanceTime((CGameClock *)g_GameClockObj_5bd928,
                                          g_ClockPausedAt_5bd964); // 004a3d99-a4 PUSH EAX CALL (REBUILT explore.cpp:60, RET 4, no ADD ESP)
                }
                int32_t simOff = g_5b7e40;                      // 004a3db2 ESI
                // 004a3db8-3dc1: EAX (pause counter) is 0 here on BOTH loop exits,
                // so the ternary always takes the timeGetTime branch (kept verbatim).
                int32_t elapsed = (pc != 0) ? (int32_t)g_ClockPausedAt_5bd964
                                            : (int32_t)(imp_timeGetTime() - g_ClockBaseTick_5bd968); // 004a3dc3-c5
                int32_t adj6 = (int32_t)((uint32_t)g_ClockAdjust_5bd958 * 6u); // 004a3dcb-dd LEA ECX,[ECX+ECX*2]; SHL 1
                g_ClockBaseTick_5bd968 = (uint32_t)((int32_t)g_ClockBaseTick_5bd968 + elapsed - adj6 - simOff); // 004a3dd1-3def (base re-read at 3dd1)
                g_TickCounter = (int32_t)((uint32_t)GameClock_GetElapsedTimeMs(g_GameClockObj_5bd928) >> 5); // 004a3ded-dfa SHR 0x5 LOGICAL
                int32_t e2 = GameClock_GetElapsedTimeMs(g_GameClockObj_5bd928); // 004a3dff
                g_GameMs = e2 - (int32_t)((uint32_t)g_ClockAdjust_5bd958 * 6u); // 004a3e06-1c (adj re-read AFTER the call)
                // 004a3e22-e34: FILD qword [ESP+0x10] (v, high dword = EBX = 0 ->
                // the int32 is ZERO-extended) / FMUL float [0x0053cfb0] / FSTP.
                int32_t v = g_GameMs;
                g_ClockSeconds_5bd944 = (float)((long double)(uint32_t)v * (long double)kMsToSec_0053cfb0);
                {   // world objects -> vtable[1](obj), 004a3e26-e62
                    void *arr = *(void **)(uintptr_t)&g_ObjectArrayOwner_5acb90;          // 004a3e26
                    int32_t cnt = arr ? *(int32_t *)((char *)arr + 4) : 0; // 004a3e3a-e41 XOR idiom
                    for (int32_t i = 0; cnt > 0 && i < cnt; i++) { // 004a3e43-45 JLE / 3e60-62 JL
                        void *elem = CDynArray_GetElementPtr(arr, i); // 004a3e4f-51
                        void *obj = *(void **)elem;             // 004a3e56 MOV EAX,[EAX]
                        void *vt = *(void **)obj;               // 004a3e5a MOV EDX,[EAX]
                        ((ObjVoidFn)((void **)vt)[1])(obj);     // 004a3e5c CALL [EDX+0x4]
                        arr = *(void **)(uintptr_t)&g_ObjectArrayOwner_5acb90;            // 004a3e49 reload (back edge)
                    }
                }
                {   // jump gates -> CJumpgateObject_ResetStateAndTimers, 004a3e64-e94
                    void *arr = g_pJumpgateArr_5b74e0;          // 004a3e64
                    int32_t cnt = arr ? *(int32_t *)((char *)arr + 4) : 0; // 004a3e6c-e75
                    for (int32_t i = 0; cnt > 0 && i < cnt; i++) { // 004a3e77-79 / 3e91-94
                        void *elem = CDynArray_GetElementPtr(arr, i); // 004a3e83-85
                        CJumpgateObject_ResetStateAndTimers(*(void **)elem); // 004a3e8a-8c
                        arr = g_pJumpgateArr_5b74e0;            // 004a3e7d
                    }
                }
                {   // float stones -> Floatstone_ResetTimers, 004a3e96-ec6
                    void *arr = *(void **)(uintptr_t)&g_DynArrayOwner_5b7508;        // 004a3e96
                    int32_t cnt = arr ? *(int32_t *)((char *)arr + 4) : 0; // 004a3e9c-ea7
                    for (int32_t i = 0; cnt > 0 && i < cnt; i++) { // 004a3ea9-ab / 3ec3-c6
                        void *elem = CDynArray_GetElementPtr(arr, i); // 004a3eb5-b7
                        Floatstone_ResetTimers(*(void **)elem); // 004a3ebc-be
                        arr = *(void **)(uintptr_t)&g_DynArrayOwner_5b7508;          // 004a3eaf
                    }
                }
            }
            g_5b9e5c = 0;                                       // 004a3ec8 (both paths reach this store)
        }
        g_nVisFrameStamp_5bd92c++;                              // 004a3ece-edc (frame counter INC/store)
        uint32_t nowMs;
        if (g_ClockPauseCount_5bd960 != 0)
            nowMs = g_ClockPausedAt_5bd964;                     // 004a3ee4-e9
        else
            nowMs = imp_timeGetTime() - g_ClockBaseTick_5bd968; // 004a3eeb-3ef0 (base read once)
        int32_t curMs = (int32_t)nowMs;                         // [ESP+0x10] 004a3ef9, hi [ESP+0x14]=EBX=0
        int32_t prevMs = g_GameMs;                              // 004a3ef3 EDX
        long double nowSec = (long double)(uint32_t)curMs * (long double)kMsToSec_0053cfb0; // 004a3f03-19 FILD/FMUL
        g_GameMs = curMs;                                       // 004a3f07
        int32_t dtMs = curMs - prevMs;                          // 004a3f11 SUB ECX,EDX
        g_prevTimeMs_5bd930 = prevMs;                           // 004a3f13
        g_frameDeltaMs_5bd934 = dtMs;                           // 004a3f25
        g_prevTimeSec_5bd93c = g_ClockSeconds_5bd944;           // 004a3f1f load + 3f2d store
        int32_t acc = dtMs + g_simRemainderMs_5bd950;           // 004a3f0c load + 3f2b ADD
        g_ClockSeconds_5bd944 = (float)nowSec;                  // 004a3f35 FST (ST0 kept for the FSUB)
        int32_t ticks = (int32_t)((uint32_t)acc >> 5);          // 004a3f41 SHR LOGICAL
        g_TicksThisFrame = ticks;                               // 004a3f47
        g_fFrameDt_5bd940 = (float)(nowSec - (long double)g_prevTimeSec_5bd93c); // 004a3f3b FSUB [0x005bd93c] / 3f4c FSTP
        if (ticks > 20) {                                       // 004a3f44 CMP 0x14; 3f52 JBE keeps
            ticks = 6;
            g_TicksThisFrame = ticks;                           // 004a3f54-59
        }
        if (g_singleStepSim_56bc24 == 0) {                      // 004a3f5e-64 JNZ keeps; 0 -> force 1
            ticks = 1;
            g_TicksThisFrame = ticks;                           // 004a3f66-6b
        }
        g_TickCounter += ticks;                                 // 004a3f70-79 load/add, 3f82 store
        g_simRemainderMs_5bd950 = acc & 0x1f;                   // 004a3f76-88
        // checkTime: the original calls timeGetTime a SECOND time (004a3f8e-3fa1,
        // base re-read at 3f9c) - kept as a separate read.
        int32_t checkTime;
        if (g_ClockPauseCount_5bd960 != 0)
            checkTime = (int32_t)g_ClockPausedAt_5bd964;        // 004a3f90-96
        else
            checkTime = (int32_t)(imp_timeGetTime() - g_ClockBaseTick_5bd968); // 004a3f98-3fa1
        // music crossfade selection 004a3fa3-402d
        if (g_bMultiplayerMode_5b8868 == 0) {                   // 004a3fa3 CMP byte,BL JNZ skips
            void *cam = g_pCameraController_5bde80;             // 004a3faf
            if (*(int32_t *)cam != 0) {                         // 004a3fb5 CMP [ECX],EBX - NO NULL guard on the slot VALUE (AV quirk kept)
                if (checkTime > g_lastMusicChangeMs_5bdd88 + 10000) { // 004a3fb9-c7 ADD 0x2710, JLE skips
                    int32_t track = (g_bSelObjFlag_5b70c4 != 0) ? 2 : 1; // 004a3fc9-d5 MOV AL/CMP AL,BL
                    if (track != g_musicTrack_558fb8) {         // 004a3fdc-e2 JZ skips
                        // [0x005b85d4] holds a SLOT ADDRESS (SoundStreamObj **), not a
                        // handle: 004a400b/4001 store the immediates 0x005bb408/0x005b7a60.
                        void *oldS = g_hMusicStream;            // 004a3fe4
                        void *newS = oldS;                      // 004a3fed MOV EDX,ECX keeps old
                        if (track == 1) {                       // 004a3fec-fef DEC EAX JZ 004a4003
                            // globals.h body is the SLOT ADDRESS ((SoundStreamObj **)0x..): the
                            // test reads the CONTENT (CMP [0x5bb408],EBX at 004a4003), the store
                            // takes the ADDRESS itself (MOV ECX,0x5bb408 at 004a400b).
                            if (*g_hGameMusicA_5bb408 != 0)   // 004a4003
                                newS = (void *)g_hGameMusicA_5bb408;  // 004a400b
                        } else {                                // track is 1|2 only here (004a3ff1-4016)
                            if (*g_hGameMusicB_5b7a60 != 0)   // 004a3ff4
                                newS = (void *)g_hGameMusicB_5b7a60;  // 004a3ffc
                        }
                        if (newS != oldS)
                            g_hMusicStream = newS;              // 004a4010 (original stores unconditionally once a candidate was found; same value when unchanged)
                        if (oldS != newS)                       // 004a4016-18 JZ skips
                            Sound_Crossfade(g_SoundMgr_5b78c8, oldS, newS); // 004a401a-22 PUSH new then old -> (ECX=mgr, old, new)
                        g_musicTrack_558fb8 = track;            // 004a4027
                        g_lastMusicChangeMs_5bdd88 = checkTime; // 004a402d (EDI)
                    }
                }
            }
        }
        Input_ProcessGameHotkeys();                             // 004a4033
        int32_t numTicks = g_TicksThisFrame;                    // 004a4038 EDI
        g_QueuedLineCount = 0;                                  // 004a403e
        g_TickInFrame = 0;                                      // 004a4046
        // 004a4038 MOV EDI,[0x005bd948] / 004a4044 CMP EDI,EBX(0) / 004a404c JBE
        // 004a4191: skips ONLY when g_TicksThisFrame == 0 UNSIGNED - a negative
        // value enters the loop (the bottom test 004a4184 CMP EAX,EDI / JC is
        // unsigned too). The old signed `> 0` skipped it (M138h 0x004a3d40 fix).
        if (numTicks != 0) {
            do {
                CursorMgr_UpdateDemoPlaybackCursor();           // 004a4052
                void *netSess = g_NetSession_574644;            // 004a4057
                if (netSess != NULL && *(int32_t *)netSess != 0)// 004a405c-64
                    CNetTransport_UpdateAndDispatchQueues(*(void **)netSess); // 004a4066 ECX=[EAX]
                CScriptVM_ExecuteSlice(g_MissionScriptVM_5bdeac); // 004a406b-71 (no NULL guard)
                for (void *fort = g_pEntityListHead_574c80; fort != NULL; fort = *(void **)fort)
                    CFortress_UpdateTick(fort);                 // 004a4076-8b (+0 next walk)
                g_activeProjCount_5b9a24 = 0;                   // 004a4093
                for (void *proj = g_pObjListA_5acc40; proj != NULL; ) { // 004a408d/40d7-3bf3
                    Proj_UpdatePhysicsStep(proj);               // 004a409f
                    Proj_UpdateLifetime(proj);                  // 004a40a6
                    CollisionUpdate(proj);                      // 004a40ad
                    g_activeProjCount_5b9a24++;                 // 004a40b2-b9 re-read/inc/store
                    if (*(int32_t *)((char *)proj + 0x1c0) != 0)      // 004a40bf-c5
                        proj = Proj_DeactivateAndReturnToPool(proj, 0); // 004a40c9-d1 PUSH EBX=0, EAX=next
                    else
                        proj = *(void **)proj;                  // 004a40d5
                }
                for (void *proj = g_pObjListB_5acc08; proj != NULL; ) { // 004a40db/411f-21
                    Proj_UpdatePhysicsStep(proj);               // 004a40e7
                    Proj_UpdateLifetime(proj);                  // 004a40ee
                    CollisionUpdate(proj);                      // 004a40f5
                    g_activeProjCount_5b9a24++;                 // 004a40fa-4101
                    if (*(int32_t *)((char *)proj + 0x1c0) != 0)      // 004a4107-0d
                        proj = Proj_DeactivateAndReturnToPool(proj, 0); // 004a4111-19
                    else
                        proj = *(void **)proj;                  // 004a411d
                }
                for (void *proj = g_pObjListC_5acbd8; proj != NULL; ) { // 004a4123/4160-62 - NO CollisionUpdate (004a412f/36 only)
                    Proj_UpdatePhysicsStep(proj);               // 004a412f
                    Proj_UpdateLifetime(proj);                  // 004a4136
                    g_activeProjCount_5b9a24++;                 // 004a413b-42
                    if (*(int32_t *)((char *)proj + 0x1c0) != 0)      // 004a4148-4e
                        proj = Proj_DeactivateAndReturnToPool(proj, 0); // 004a4152-5a
                    else
                        proj = *(void **)proj;                  // 004a415e
                }
                void *cam = g_pCameraController_5bde80;         // 004a4164
                if (*(int32_t *)cam != 0)                       // 004a416a (no NULL guard, same AV quirk)
                    CCameraController_UpdateAndApplyMatrices(cam, 0); // 004a416e-72 PUSH EBX (ECX = slot VALUE)
                Physics_CheckAllFortressHullPairCollisions();   // 004a4174
                Physics_CheckAllFortressesAgainstTerrain();     // 004a4179
                g_TickInFrame++;                                // 004a417e-86 load/inc/store
                // M129a (NOT in the original, env-gated): one trace line per
                // COMPLETED sim tick, after g_TickInFrame's store - reads only,
                // never touches game state; flag off = one test. trace.cpp.
                if (g_strat_tick_trace)
                    Strat_TickTrace();
            } while ((uint32_t)g_TickInFrame < (uint32_t)numTicks); // 004a4184-8b CMP/JC (unsigned)
        }
        {   // world objects -> vtable[2](obj), 004a4191-1c3
            void *arr = *(void **)(uintptr_t)&g_ObjectArrayOwner_5acb90;                  // 004a4191
            int32_t cnt = arr ? *(int32_t *)((char *)arr + 4) : 0; // 004a4199-1a2
            for (int32_t i = 0; cnt > 0 && i < cnt; i++) {      // 004a41a4-a6 / 41c0-c3
                void *elem = CDynArray_GetElementPtr(arr, i);   // 004a41b0-b2
                void *obj = *(void **)elem;                     // 004a41b7
                void *vt = *(void **)obj;                       // 004a41bb
                ((ObjVoidFn)((void **)vt)[2])(obj);             // 004a41bd CALL [EDX+0x8]
                arr = *(void **)(uintptr_t)&g_ObjectArrayOwner_5acb90;                    // 004a41aa
            }
        }
        // jump gates -> CJumpgateObject_UpdateAnimationAndTeleportFortresses,
        // 004a41c5-20c. The original INLINES the 0x004352b0 getter (004a41e4-202 +
        // tail 004a43a5-3b0, same clamping) and derefs the element (004a4202);
        // NULL element (i>=count after shrink) would AV the same in both.
        {
            void *arr = g_pJumpgateArr_5b74e0;                  // 004a41c5
            int32_t cnt = arr ? *(int32_t *)((char *)arr + 4) : 0; // 004a41cd-1d6
            for (int32_t i = 0; cnt > 0 && i < cnt; i++) {      // 004a41d8-da / 4209-0c
                void *elem = CDynArray_GetElementPtr(arr, i);   // inlined 004a41fa-202
                CJumpgateObject_UpdateAnimationAndTeleportFortresses(*(void **)elem); // 004a4202-204
                arr = g_pJumpgateArr_5b74e0;                    // 004a41de
            }
        }
        // float stones -> Floatstone_Update, 004a420e-25c (inlined getter 004a422d-252)
        {
            void *arr = *(void **)(uintptr_t)&g_DynArrayOwner_5b7508;                // 004a420e
            int32_t cnt = arr ? *(int32_t *)((char *)arr + 4) : 0; // 004a4216-21f
            for (int32_t i = 0; cnt > 0 && i < cnt; i++) {      // 004a4221-23 / 4259-5c
                void *elem = CDynArray_GetElementPtr(arr, i);   // inlined 004a4237-252
                Floatstone_Update(*(void **)elem);              // 004a4252-54
                arr = *(void **)(uintptr_t)&g_DynArrayOwner_5b7508;                  // 004a4227
            }
        }
        if (g_NetSession_574644 != NULL && g_nDisconnectedPlayerCount != 0) // 004a425e-6c
            Explore_PurgeDisconnectedPlayerEntities();          // 004a426e (REBUILT explore.cpp:149)
        for (void *fort = g_pEntityListHead_574c80; fort != NULL; ) { // 004a4273-291
            if (*(int32_t *)((char *)fort + 0x1f4) != 0)
                fort = CFortress_Shutdown(fort);                // 004a4284-8b EAX = next node
            else
                fort = *(void **)fort;                          // 004a428d
        }
        for (void *fort = g_pEntityListHead_574c80; fort != NULL; fort = *(void **)fort) { // 004a4293-2b6
            if (*(int32_t *)((char *)fort + 0x4674) != 0)
                CFortress_RebuildFortressGeometryIfDirty(fort, 0, 0); // 004a42a9-ad PUSH EBX twice
        }
        return;                                                 // 004a42b8-3bf epilogue
    }

    // ---------------- else path 004a42c0-42bf ----------------
    g_nVisFrameStamp_5bd92c++;                                  // 004a42c0-2cc
    int32_t curMs = GameClock_GetElapsedTimeMs(g_GameClockObj_5bd928); // 004a42d2
    int32_t prevMs = g_GameMs;                                  // 004a42d7 EDX
    long double nowSec = (long double)(uint32_t)curMs * (long double)kMsToSec_0053cfb0; // 004a42e7/2fd FILD hi=EBX=0 / FMUL
    g_GameMs = curMs;                                           // 004a42eb
    int32_t dtMs = curMs - prevMs;                              // 004a42f5
    g_prevTimeMs_5bd930 = prevMs;                               // 004a42f7
    g_frameDeltaMs_5bd934 = dtMs;                               // 004a4309
    g_prevTimeSec_5bd93c = g_ClockSeconds_5bd944;               // 004a4303 load + 4311 store
    int32_t acc = dtMs + g_simRemainderMs_5bd950;               // 004a42f0 load + 430f ADD
    g_ClockSeconds_5bd944 = (float)nowSec;                      // 004a4319 FST
    int32_t ticks = (int32_t)((uint32_t)acc >> 5);              // 004a4325 SHR LOGICAL
    g_TicksThisFrame = ticks;                                   // 004a432b
    g_fFrameDt_5bd940 = (float)(nowSec - (long double)g_prevTimeSec_5bd93c); // 004a431f FSUB / 4330 FSTP
    if (ticks > 20) {                                           // 004a4328 CMP 0x14; 4336 JBE keeps
        ticks = 6;
        g_TicksThisFrame = ticks;                               // 004a4338-3d
    }
    if (g_singleStepSim_56bc24 == 0) {                          // 004a4342-48 JNZ keeps
        ticks = 1;
        g_TicksThisFrame = ticks;                               // 004a434a-4f
    }
    g_TickCounter += ticks;                                     // 004a4354-5d, 4365 store
    g_simRemainderMs_5bd950 = acc & 0x1f;                       // 004a435a-5f
    Input_ProcessGameHotkeys();                                 // 004a436b
    void *cam = g_pCameraController_5bde80;                     // 004a4370
    if (*(int32_t *)cam != 0)                                   // 004a4376 (no NULL guard)
        CCameraController_UpdateAndApplyMatrices(cam, 1);       // 004a437a-7c PUSH 0x1
    if (g_missionStateFlag1_574b1c != 0 && g_NetSession_574644 != NULL) // 004a4381-8f
        CNetWorldSyncManager_ShutdownAndDestroyGlobal((void **)&g_NetSession_574644, 0); // 004a4391-98 XOR EDX,EDX; MOV ECX,imm32 = SLOT ADDRESS (mpsetup.cpp:2792)
}
RE_REPLACE_SIG(0x004a3d40, Clock_MissionTick, "clock", "83ec085333");

// ---------------- I122 (session 166): Clock_MenuTick, full rebuild ----------------
//
// 0x00450570 Clock_MenuTick, 653 B, __cdecl void(void), plain RET (epilogue
// 004507f7-07fc POP EDI / POP ESI / ADD ESP,0x8 / RET c3). The 14 B RE_WRAP_SIG
// frame-limiter wrapper that stood here is DELETED (one hook per address): the
// original body 00450570..0x004507fc (read IN FULL THIS session via
// python tools/scripts/asm.py - complete, no truncation) is replaced by the C
// below, and FrameLimit_Init/Wait run at its top exactly as in
// Clock_MissionTick above - still behind [fps] maxfps, default 0 = stock
// uncapped, so the M1 pacing fix keeps its observable behaviour. This resolves
// the wrap-vs-replace question of FABLE_QUEUE Q22 by choosing replace: the
// I122 line asks for RE_REPLACE at this VA and the whole asm is present in
// decomp/strat_all.asm.
//
// What it is: the WORLD EDITOR's per-frame tick (only caller:
// WorldEditor_MainFrameLoop 0x00450360's CALL at 0x0045042d, RE_WRAP-visible today
// via world_editor.cpp:1933). Clock
// bookkeeping in the block shared with Clock_MissionTick (0x005bd92c..
// 0x005bd950, with the pause/timeGetTime pair 0x005bd960/64/68), then editor
// dispatch: list-box modal 0x004570a0 / text-input modal 0x00458680 (early
// returns), editor camera input 0x00450800 when VK_CONTROL (0x11) is NOT held
// (0045066f-85), mouse unprojection 0x004af9c0 into g_WE_CursorWorld_58be20
// plus the placement-offset adds (004506bb-f7), the placement ghost transform
// Euler_NonUniformScaleZXY 0x004d3870, the demand unit-model load for the
// selected g_aEditorModelDescriptors_58a0d8 entry through 0x004cc540 (00450787-
// 07cd), and finally WorldEditor_UpdateInputAndTools 0x00450f90.

// ---- callees (ABI per the call-site asm read THIS session; no ADD ESP after
// the thiscall/fastcall CALLs -> callee pops; REBUILT elsewhere: patched VA =
// our own code with the same ABI) ----
#define CInputMapper_UpdateMappedKeyTable RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004e46e0)               // 00450638; REBUILT input.cpp (st_input.cpp:105)
#define CInputMapper_IsKeyDown            RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e48e0)  // 00450676 CL=0x11 EDX=1; REBUILT input.cpp (camera.cpp:399)
#define CEditorListBoxModal_UpdateInput   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004570a0)           // 00450646-4b ECX=0x589ca8; REBUILT world_editor.cpp:4591
#define CEditorTextInputModal_UpdateInput RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00458680)           // 0045065f-64 ECX=0x58be40; REBUILT world_editor.cpp:511
#define CEditorCamera_UpdateInputAndMatrices RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00450800)        // 0045067f-85 ECX=[0x005bde84]; REBUILT world_editor.cpp:2212
#define CCameraController_UnprojectScreenToHorizontalPlane \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int, int, float *, float), 0x004af9c0)                    // 0045069d-b6, RET 0x10 (explore.cpp:793 same type); REBUILT camera.cpp:1318
#define Euler_NonUniformScaleZXY          RE_FUNC(void (__attribute__((fastcall)) *)(void *, void *, void *, void *), 0x004d3870) // 00450769-82 ECX/EDX + 2 stack, RET 8; REBUILT explore_render.cpp:1537
#define Stratosphere_FatalErrorBox        RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)                  // 004507c5-cd + ADD ESP,8; REBUILT d3dapp.cpp:12440
#define LoadUnit_LoadOrCompileUnitModel   RE_FUNC(void (__attribute__((fastcall)) *)(const char *, int32_t, void **, int32_t, int32_t, int32_t, int32_t), 0x004cc540) // 004507be ECX/EDX + 5 stack, RET 0x14 (world.cpp:1034); REBUILT renderqueue.cpp:4727
#define WorldEditor_UpdateInputAndTools   RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00450f90)                // 004507f2; REBUILT world_editor.cpp:2903
#define kMsToSec_0053c0ac                 RE_GLOBAL(float, 0x0053c0ac) // FMUL const, bytes 6f 12 83 3a = 0.001f (Ghidra read_memory THIS session)
// globals.h:3210 g_pEditorCameraCtrl types 0x005bde84 as SCameraCtrlM51 *, but that
// struct is only declared in explore.cpp:4162; void * view here (same address).
#define g_pWE_EditorCamera_5bde84         RE_GLOBAL(void *, 0x005bde84)
#define g_WE_TickPos_589e54               ((uint32_t *)(uintptr_t)0x00589e54)  // Unproject pos vec copy (00450731-0753 writes)
#define g_WE_TickRot_589e60               ((uint32_t *)(uintptr_t)0x00589e60)  // <- 0x0058a048..50 (0045071f-0747)
#define g_WE_TickScale_589e6c             ((uint32_t *)(uintptr_t)0x00589e6c)  // <- 0x0058a038..40 (00450741-077d)
#define g_WE_TickGhostModel_589f20        RE_GLOBAL(uint32_t, 0x00589f20)      // 004507e7
#define g_WE_TickSelIdx_589f94            RE_GLOBAL(uint32_t, 0x00589f94)      // 004507ed

void __cdecl Clock_MenuTick(void)
{
    if (!g_limInited)                 // pacing first, exactly as the old wrap (229-231)
        FrameLimit_Init();
    FrameLimit_Wait("menu");

    g_nVisFrameStamp_5bd92c++;                                    // 00450570-83 MOV/INC/MOV
    uint32_t now = (g_ClockPauseCount_5bd960 != 0)                // 00450576-98: TEST [0x5bd960],
                 ? (uint32_t)g_ClockPausedAt_5bd964               // 0045058b (paused) : timeGetTime
                 : (imp_timeGetTime() - g_ClockBaseTick_5bd968);  // 00450592-98 CALL [0x6007b0], SUB
    uint32_t lastMs = (uint32_t)g_GameMs;                         // 0045059e [0x5bd938] BEFORE 05b6
    uint32_t dtMs = now - lastMs;                                 // SUB 004505c0
    uint32_t acc = dtMs + (uint32_t)g_simRemainderMs_5bd950;      // EAX read 004505bb, ADD 004505da
    float prevSec = g_ClockSeconds_5bd944;                        // 004505ce [0x5bd944] BEFORE 05e4
    long double nowSec = (long double)now * (long double)kMsToSec_0053c0ac; // 004505a4/05a8 FILD qword [ESP+8] (hi dword 0) + FMUL
    g_GameMs = (int32_t)now;                                      // 004505b6
    g_prevTimeMs_5bd930 = (int32_t)lastMs;                        // 004505c2
    g_frameDeltaMs_5bd934 = (int32_t)dtMs;                        // 004505d4
    g_prevTimeSec_5bd93c = prevSec;                               // 004505dc (FSUB reads it at 05ea)
    g_ClockSeconds_5bd944 = (float)nowSec;                        // 004505e4 FST
    g_fFrameDt_5bd940 = (float)(nowSec - (long double)prevSec);   // 004505ea FSUB / 05fb FSTP
    int32_t ticks = (int32_t)(acc >> 5);                          // 004505f0 SHR LOGICAL
    g_TicksThisFrame = ticks;                                     // 004505f6
    if (ticks > 20) {                                             // 004505f3 CMP 0x14; 0601 JBE keeps
        ticks = 6;
        g_TicksThisFrame = ticks;                                 // 00450603-08
    }
    if (g_singleStepSim_56bc24 == 0) {                            // 0045060d-15 JNZ keeps
        ticks = 1;
        g_TicksThisFrame = ticks;                                 // 00450617-1c
    }
    g_TickCounter += ticks;                                       // ESI read 00450621, ADD 062a, 0632
    g_simRemainderMs_5bd950 = (int32_t)(acc & 0x1f);              // 00450627 AND / 062c

    CInputMapper_UpdateMappedKeyTable();                          // 00450638
    if (g_bListBoxModalOpen_589cd0 != 0) {                        // 0045063d-44
        CEditorListBoxModal_UpdateInput((void *)0x00589ca8);      // 00450646-4b
        return;                                                   // 00450650-55
    }
    if (g_bTextInputModalOpen_58beac != 0) {                      // 00450656-5d
        CEditorTextInputModal_UpdateInput((void *)0x0058be40);    // 0045065f-64
        return;                                                   // 00450669-6e
    }
    // Review 1126 CHECK 0x00450570: the 1998 site tests the BYTE only - 00450676 CALL
    // 0x004e48e0, 0045067b `84c0 TEST AL,AL`. The IsKeyDown scan-miss exit
    // 004e4902 `32 c0 XOR AL,AL` leaves EAX = 0x400 (loop counter 4 in AH), so a
    // full-width test would see "key down" where 1998 sees none (alt-buffer active,
    // VK 0x11 not in the 4-entry scan list). Mask to AL exactly like the asm.
    if ((uint8_t)CInputMapper_IsKeyDown(0x11, 1) == 0)            // 0045066f-7b (CL=VK_CONTROL, EDX=1)
        CEditorCamera_UpdateInputAndMatrices(g_pWE_EditorCamera_5bde84);// 0045067f-85 ECX=[0x005bde84]
    float ghostY = (g_WE_SnapGround_58a0b4 != 0)                  // 0045068a-9c: PUSH [0x589a84] : PUSH 0
                 ? g_DefaultWeatherCamY_589a84 : 0.0f;
    int32_t hit = CCameraController_UnprojectScreenToHorizontalPlane( // 0045069d-b6
        g_pWE_EditorCamera_5bde84, g_CursorX_5b7874, g_CursorY_5b7878,
        g_WE_CursorWorld_58be20, ghostY);                         // RET 0x10, no ADD ESP at 004506bb
    float *wp = g_WE_CursorWorld_58be20;
    // 004506bb-06f7: three independent FLD/FADD/FSTP chains (FXCH only reorders the
    // FPU stack; each component is rounded to a dword exactly once).
    wp[0] = (float)((long double)wp[0] + (long double)g_fPlacementOffsetX_58afd8); // FADD 06cf / FSTP 06e7
    wp[1] = (float)((long double)wp[1] + (long double)g_fPlacementOffsetY_58afdc); // 06d7 / 06ef
    wp[2] = (float)((long double)wp[2] + (long double)g_fPlacementOffsetZ_58afe0); // 06df / 06f7
    g_WE_Flag_589cdc = hit;                                       // 004506fd (EAX = Unproject return)
    if (hit != 0) {                                               // 00450702 JZ -> 004507f2
        // 00450708-077d: dword copies only (no float conversion), sources stay at
        // 0x58be20 (pos), 0x58a048 (rot), 0x58a038 (scale).
        memcpy(g_WE_TickPos_589e54,   (const void *)0x0058be20, 12);
        memcpy(g_WE_TickRot_589e60,   (const void *)0x0058a048, 12);
        memcpy(g_WE_TickScale_589e6c, (const void *)0x0058a038, 12);
        Euler_NonUniformScaleZXY(g_WE_TickPos_589e54, g_WE_TickRot_589e60,
                                 g_WE_TickScale_589e6c, g_PlacementGhostModel_589e90); // 00450769-82
        // Descriptor record at 0x0058a0d8, stride 0x20 (SHL ESI,5 at 0045078d);
        // dword fields per the [ESI+off] loads 00450796..004507da (world_editor.h:211
        // CEditorModelDescriptor: +0x00 default, +0x04 model file, +0x08 slot idx,
        // +0x0c loaded-model table, +0x10..0x1c load args). Non-const view: the
        // original RE-READS +0x0c/+0x08 after the load call (0045079d vs 004507d3/07da).
        uint32_t *entry = (uint32_t *)(uintptr_t)0x0058a0d8
                        + (uint32_t)g_WE_SelRecord_58a024 * 8u;   // 00450787-90
        void **table = (void **)(uintptr_t)entry[3];              // 00450796 [ESI+0x0c]
        if (table != NULL && table[(int32_t)entry[2]] == NULL) {  // 0045079d-a4 CMP,0 / JNZ
            if (entry[1] != 0) {                                  // 004507a6-ab TEST ECX
                LoadUnit_LoadOrCompileUnitModel(                  // CALL 004507be: ECX=[ESI+4],
                    (const char *)(uintptr_t)entry[1],            // EDX=[ESI+8], PUSH [ESI+0x0c],
                    (int32_t)entry[2], table,                     // +0x10, +0x14, +0x18, +0x1c
                    (int32_t)entry[4], (int32_t)entry[5],
                    (int32_t)entry[6], (int32_t)entry[7]);
            } else {
                Stratosphere_FatalErrorBox(g_StrUnableToLoadUnit_54229c,
                                           (int32_t)entry[2]);    // 004507c5-cd
            }
        }
        table = (void **)(uintptr_t)entry[3];                     // 004507d3 re-read after the load
        if (table != NULL)                                        // 004507d6-e7
            g_WE_TickGhostModel_589f20 = (uint32_t)(uintptr_t)table[(int32_t)entry[2]]; // 004507da-dd
        else
            g_WE_TickGhostModel_589f20 = entry[0];                // 004507e0: [ESI] = descriptor +0x00
        g_WE_TickSelIdx_589f94 = (uint32_t)g_WE_SelRecord_58a024; // 004507e2 re-read [0x58a024]
    }
    WorldEditor_UpdateInputAndTools();                            // 004507f2 (also hit == 0 path)
}
RE_REPLACE_SIG(0x00450570, Clock_MenuTick, "clock", "8b0d2cd95b");
// RE_SELFTEST_SKIP(0x00450570): every path runs live IAT timeGetTime (CALL
// [0x006007b0] at 00450592 unless paused) and mutates the shared 0x005bd92c..
// editor/clock global block; the modal and load paths call live editor objects
// and 0x004cc540 (renderer, st_world_editor.cpp:18). Body read IN FULL against
// decomp/strat_all.asm 00450570..0x004507fc THIS session (653 B, RET).

// ---------------- camera FDIV guard ----------------
//
// Real ABI (OPUS_MORNING_AUDIT.md 6.3): both camera updates are MSVC __thiscall
// with FOUR stack args and callee-pop 16:
//   chase:  fn(ECX=cam, dt, p1=0x558e08, p2=0x5b7598, p3=0x5be300), epilogue
//           RET 0x10 at 0x004d7dd0; call site 0x004d0755..0x004d078d pushes
//           0x5be300/0x5b7598/0x558e08/ECX (4 slots = 16 B, FSTP [ESP] overwrites
//           the cam slot with dt) and CALLs [EDX+0xc].
//   Cam2:   same shape, epilogue RET 0x10 at 0x004d618e.
// The wrapper must therefore be a callee-pops function with 4 stack args that
// forwards ALL of them. MinGW GCC's __attribute__((thiscall)) on a function
// definition compiles exactly that (empirically verified: thiscall(this, 4 stack
// args) emits RET $0x10; the earlier __fastcall(cam, edx, dt) form pushed/popped
// only 4 bytes and corrupted the stack on the first camera update).
namespace {
// g_origChaseUpdate removed (M127d-2): 0x004d79b0 is a full RE_REPLACE_SIG below,
// no wrap/trampoline left for it (g_origCam2Update went the same way in M127d-1).

// [camera] cameradtfix = snap (default) | skip | nudge | off, read once at first use.
int g_camDtMode = -1; // -1 = not parsed yet

void CamDt_Init(void)
{
    // 140-ini: strict-1998 = "off" (the stock divide-by-zero) even against an ini guard key.
    const char *v = Config_Strict1998() ? "off" : Config_String("camera", "cameradtfix", "snap");
    // Config_String keeps the case of the value (review 2.6): compare without case.
    if (_stricmp(v, "nudge") == 0)
        g_camDtMode = CAMFIX_DT_NUDGE;
    else if (_stricmp(v, "off") == 0)
        g_camDtMode = CAMFIX_DT_OFF;
    else if (_stricmp(v, "skip") == 0)
        g_camDtMode = CAMFIX_DT_SKIP;
    else
        g_camDtMode = CAMFIX_DT_SNAP; // default (review 2.7); unknown values fall back to snap
    re_log("camera: CameraDtFix=%s",
           g_camDtMode == CAMFIX_DT_OFF     ? "off"
           : g_camDtMode == CAMFIX_DT_NUDGE ? "nudge"
           : g_camDtMode == CAMFIX_DT_SKIP  ? "skip"
                                            : "snap");
}
} // namespace

// Shared body of the old weather wraps (M127d-1/d-2 replaced both wraps by full
// rebuilds: no hook calls this any more; the `wrapped` branch of
// st_weather_case in src/selftest/st_clock_fixes.cpp still passes the raw
// original address as orig, kept for that path only).
// cam+0x40 = frames since the last snap (0.0f = snap frame, never divides);
// cam+0x38 = the previous frame's dt - the FDIV ST0,ST3 divisor is
// dt - cam+0x38. Both are read BEFORE the call, i.e. exactly the state the
// original's own FCOMP gate and FSUB see.
void CamFix_RunUpdate(CamFixUpdateFn orig, int mode, void *cam, float dt, const void *p1,
                      const void *p2, void *p3)
{
    float cam40 = cam ? RE_GLOBAL(float, (uintptr_t)cam + 0x40) : 0.0f;
    float prevDt = cam ? RE_GLOBAL(float, (uintptr_t)cam + 0x38) : 0.0f;
    float avg = cam ? RE_GLOBAL(float, (uintptr_t)cam + 0x3c) : 0.0f;
    float dtOut;
    int act = CamFix_CameraDt(dt, cam40, prevDt, mode, &dtOut);
    if (act == 0)
        return; // CameraDtFix=skip: keep the previous state, defer the placement
    if (act == 2) {
        // CameraDtFix=snap: the original's own gate takes the snap path (no
        // division), then the counter and the running average get the values
        // the interpolation block stores for a zero divisor (timing_fix.h).
        RE_GLOBAL(float, (uintptr_t)cam + 0x40) = 0.0f;
        orig(cam, dtOut, p1, p2, p3);
        CamFix_SnapState(cam40, avg, &RE_GLOBAL(float, (uintptr_t)cam + 0x40),
                         &RE_GLOBAL(float, (uintptr_t)cam + 0x3c));
        return;
    }
    orig(cam, dtOut, p1, p2, p3);
}

// Hook_CamChase_UpdateFrame / RE_WRAP_SIG(0x004d79b0) removed in M127d-2:
// the full rebuild (CamChase_UpdateFrame, RE_REPLACE_SIG) is below the
// Cam2_Update section - the guard (g_camDtMode + CamFix_CameraDt /
// CamFix_SnapState) now sits at the top/bottom of the rebuilt body itself.

// ---------------- M127d-1: Cam2_Update (0x004d5ba0) full rebuild ----------------
//
// Replaces the RE_WRAP_SIG that used to sit here: the standalone exe holds no
// 1998 code to wrap, so the whole body is C now (TASKS.md 127d-1; same pattern
// as Clock_MenuTick above, session 166). asm read IN FULL THIS session
// (decomp/strat_all.asm lines 276305..276810 = 0x004d5ba0..0x004d618e, epilogue
// POP EDI/ESI/EBP/EBX + ADD ESP,0x30 + RET 0x10 at 0x004d6187..0x004d618e):
// Ghidra's function is only 1010 B (0x004d5ba0..0x004d5f91) because the
// software-path tail at 0x004d5f92 is reached ONLY by the rel32 jump
// `004d5d6a JZ 0x004d5f92`; the real span is 0x004d5ba0..0x004d6190 as
// docs/subsystems/sky_map.md:116 says. Every x87 order below comes from
// `python tools/scripts/x87expr.py 0x004d5ba0 --c` over the interp block, the
// respawn gates, the respawn computation and the particle tails (the
// software-path respawn 0x004d5ffe..0x004d60da was diffed instruction by
// instruction against the rain one 0x004d5ded..0x004d5ec9: identical pairing
// of the products, the differing FXCH order only permutes commutative FADDs).
// The file now carries #pragma GCC optimize("excess-precision=standard") at the
// top (x87.h rule): without it the case-43 FAIL showed the compiler keeping a
// float local (windA_dt) unrounded in the x87 stack one store too long.
//
// Structure (arg slots after SUB ESP,0x30 + 4 pushes: dt = [S+0x44],
// p1 = [S+0x48], p2 = [S+0x4c], p3 = [S+0x50] = new-target vector; p1/p2 are
// never read anywhere in the body):
//   0x004d5bae  [cam+0x04]==0 -> return.
//   0x004d5bb4  gate FLD [cam+0x40] / FCOMP [0.0f] (0x0053d374): interpolation
//               at 0x004d5c0b only when [cam+0x40] > 0.0f ordered; NaN takes
//               the snap path (plain FCOM sets C3 for unordered, so TEST AH,
//               0x40 + JZ is "interp iff strictly greater").
//   0x004d5c0b  interp: u = dt - [cam+0x38]; mult = 1.0f/u stored dword
//               [S+0x10] (0x004d5c44); [cam+0x40] += 1.0 (FSUB -1.0, 0x0053d378);
//               [cam+0x3c] = ((u-[cam+0x3c])/[cam+0x40](the OLD value, the FDIV
//               at 0x004d5c39 precedes the FSTP at 0x004d5c41)) + [cam+0x3c];
//               ext[k] = ((target[k]-cam+0x2c+4k)*mult)*newAvg + target[k],
//               then cam+0x38 = dt, cam+0x2c = target (dword MOVs).
//   0x004d5bc4  snap: [cam+0x40] += 1.0; cam+0x38 = dt (raw MOV EAX,[ESP+0x44]
//               0x004d5bd1/0x004d5bd7); cam+0x2c = target; ext = target.
//   0x004d5cd7  WindGrid_SampleAtWorldXZ this=&out2, args ext.x, ext.z (RET 8)
//               (0x0045cc30; its M063 reply note and Ghidra agree). The two
//               FLD/FMUL/FSTP pairs at 0x004d5cdc and 0x004d5cf6 scale BOTH
//               components by [cam+0x44]: [S+0x20] = out2[0]*cam44, [S+0x1c] =
//               out2[1]*cam44 (the FSTP/FLD use [ESP+0x2c]/[ESP+0x3c] with the
//               three arg PUSHes live: ESP = S-12, so the slots are S+0x20 and
//               S+0x30 - the entry frame, not the push frame).
//   0x004d5d03  0x004d61a0 (thiscall cam, src=&ext (reads src[0],src[2]),
//               RET 0xc): samples the wind grid at (ext.x,ext.z) internally and
//               writes [S+0x2c],[S+0x28] = the two grid components * [cam+0x44].
//               [cam+0xc0a0] = [S+0x2c]*0.5f (0x0053d368), [cam+0xc0a4] = the
//               dword store 0xbf800000 (-1.0f) at 0x004d5d1f, [cam+0xc0a8] =
//               [S+0x28]*0.5f.
//   0x004d5d12  respawn = bit 3 of [cam+0x64] read BEFORE [cam+0x64]++;
//   0x004d5d4c  tabupd  = bit 1 of [cam+0x90] read BEFORE [cam+0x90]++.
//   0x004d5d67  [cam+0x08] != 0 -> rain particle loop (no Direct3D; the path
//               the self-test runs). == 0 -> 0x004d5f92 software path:
//               GraphicsEngine_LockBackAndZBuffers 0x004721b0 (no args, RET
//               near - no ADD ESP after it), then the same loop shape, colour
//               indices from the BYTE table at cam+0x94 (0x004d60e1 MOV DL,
//               [EAX+ESI+0x94]) instead of the dword table at cam+0x70, and
//               the per-particle draws CALL 0x004d61f0 (thiscall cam,
//               [S+0x1c],[S+0x20] (= wind values, passed as the dwords the
//               original pushed), dt, &particle) twice + CALL 0x004d62d0
//               (cam, &particle, RET 4) + CALL 0x004d6230 for the bucket in
//               the table branch; finally 0x004d6182 CALL 0x00472250 unlock.
//   Both loops: count = (int32_t)[cam+0xc09c] (pre-test skips when <= 0, the
//   re-loop is signed JL); each iteration steps EDI by 0x40 and handles TWO
//   particles: p1 at EDI-4, p2 at EDI+0x1c (EDI starts at cam+0xa0). Fields
//   (EDI-relative, as the asm writes them): p1 x,y,z = EDI-4,EDI,EDI+4; the
//   colour dwords go to [EDI+0xc] and [EDI+0x2c] (= p1+0x10 and p2+0x10), the
//   camera-space triple to [EDI+0x1c..0x24] (= p2 x,y,z). Respawn/table processing
//   below covers p1 only; p2 only gets the tail below (the loop advance
//   counter [S+0x2c]/[S+0x24] counts p1+p2 pairs by 2).
//   Respawn gate (0x004d5db0): FLD [EDI] -- the particle y, not x -- FCOMP
//   [cam+0x58]; C0 set (y < that or unordered) -> respawn. Else d2 = dx*fl(dx)
//   + dz*dz with dx = target.x - p1.x, dz = target.z - p1.z; the FST at
//   0x004d5dcb rounds dx to float for the FIRST product only; respawn iff
//   d2 > [cam+0x4c] ordered (0x004d5de2 TEST AH,0x41 -> skip when <= or NaN).
//   Bucket helper 0x004d6290 (thiscall cam, vec, &p1, RET 8) -> colour =
//   [cam+0x70 + 4*bucket] and stored to p1+0xc and p1+0x2c in the rain path;
//   in the software respawn the same helper's bucket indexes the byte table.
//   0x004d5f1e tail (every particle of the rain loop, both per block):
//   p1.x += [S+0x24], p1.y -= dt*[cam+0x68], p1.z += [S+0x28] in that store
//   order (0x004d5f3f/0x004d5f46/0x004d5f4a); for p2 the FLD/FSTP order puts
//   the x and z stores first (0x004d5f6d/0x004d5f72) and the y store last
//   (0x004d5f79), and dt*[cam+0x68] is re-computed (FMUL at 0x004d5f53 -> the
//   same product, inputs identical).
// Respawn computation (0x004d5ded rain / 0x004d5ffe software, one C helper):
//   ang = rand % 360, r2 = rand & 0x7ff; rad = [cam+0x48] * (r2 * K) with
//   K = dword [0x00567b1c]; the angle table is the 360-entry pair array at
//   0x005e0a50 (component A = [EBP*8+0x5e0a54], B = [EBP*8+0x5e0a50]; .data,
//   filled at runtime - reads all zero in the image). p1.x = A*rad (FSTP
//   [EBX]); b = rad*B (80-bit, FST dword [S+0x10]); p1.z = b; yterm =
//   (rad*B * b + p1x*p1x) * [cam+0x50]; r3 = rand & 0x7ff; then
//   p1.x = ext.x + p1x, p1.z = ext.z + b, p1.y = [cam+0x5c]*yterm +
//   [cam+0x60]*(r3*K) + [cam+0x54]; then bucket via 0x004d6290 and finally
//   (both paths) camera-space pos p1+0x1c/0x20/0x24 = p1.x/y/z + cam
//   +0xc0a0/0xc0a4/0xc0a8 (0x004d5ed8/0x004d60f0).
// The guard: the [camera] cameradtfix modes stay OUTSIDE this arithmetic,
// behind the same ini switch (see timing_fix.h): off = exactly the original
// order; skip = no call at all on a division frame; snap = force the gate by
// zeroing [cam+0x40] (kept in CamFix_RunUpdate for the chase wrap, done inline
// here) and repair the counter/average afterwards with CamFix_SnapState, the
// values the interpolation block would have stored with a zero divisor; nudge
// = dt through CamFix_GuardDt. With mode=off CamFix_CameraDt only computes and
// returns 1, so the rebuild is bit-identical to the original (self-test).
namespace {

// Float constants read from the image this session (ghidra read_memory):
// 0x0053d368 = 0.5f, 0x0053d374 = 0.0f, 0x0053d378 = -1.0f, 0x0053d37c = 1.0f,
// 0x00567b1c = 0x3a001002.
#define Cam2_ONE RE_GLOBAL(const float, 0x0053d37c)
#define Cam2_N1 RE_GLOBAL(const float, 0x0053d378)
#define Cam2_HALF RE_GLOBAL(const float, 0x0053d368)
#define Cam2_RANDK RE_GLOBAL(const float, 0x00567b1c)
// the runtime-filled 360-entry angle pair table (.data): B at +0, A at +4.
#define Cam2_ANGTAB ((const float *)(uintptr_t)0x005e0a50)

// Unbuilt callees (conventions verified against the asm bodies at these
// addresses THIS session: RET n from their own epilogues / balanced caller ESP).
#define Cam2_SampleWindGrid \
    RE_FUNC(void(__attribute__((thiscall)) *)(float *out2, float x, float z), \
            0x0045cc30) // WindGrid_SampleAtWorldXZ, RET 8 (004d61c2 reads the out pair)
#define Cam2_WindVelocity \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cam, const float *src, \
                                              float *outA, float *outB), 0x004d61a0)
#define Cam2_BucketIndex \
    RE_FUNC(int(__attribute__((thiscall)) *)(void *cam, const void *vec, \
                                             const void *pt), 0x004d6290) // RET 8
#define Cam2_BucketColorByte \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cam, const void *vec, \
                                              const void *pt), 0x004d6230) // RET 8
// push order 0x004d613a..0x004d6140 is [S+0x1c], [S+0x20], dt, pt, so the last
// push (pt) is the first parameter: (pt, dt, [S+0x20], [S+0x1c]).
#define Cam2_DrawStreak \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cam, const void *pt, float dt, \
                                              float windB20, float windC1c), 0x004d61f0) // RET 0x10
#define Cam2_DrawDrip \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cam, const void *pt), 0x004d62d0) // RET 4
#define Cam2_LockBuffers RE_FUNC(void(__cdecl *)(void), 0x004721b0)
#define Cam2_UnlockBuffers RE_FUNC(void(__cdecl *)(void), 0x00472250)

// Respawn gate for one particle (EDI form of the asm: pt = EDI-4, y at EDI).
bool Cam2_ShouldRespawn(const uint8_t *pt, const uint8_t *cam, const float *tgt)
{
    if (!((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x04) >=
          (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x58)))
        return true; // 0x004d5dba C0: below the respawn height, or unordered
    ld dx = (ld)tgt[0] - (ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x00);
    ld dz = (ld)tgt[2] - (ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x08);
    ld d2 = dx * (ld)(float)dx + dz * dz; // FST dword at 0x004d5dcb rounds dx
    return d2 > (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x4c);
}

// Move one particle back into range around the target (0x004d5ded..0x004d5ec9
// rain / 0x004d5ffe..0x004d60da software; temporaries [S+0x1c]/[S+0x20]/
// [S+0x10] vs [S+0x28]/[S+0x2c]/[S+0x10] are local slots only).
// Returns the colour-bucket index the caller turns into the particle colour.
int Cam2_RespawnParticle(uint8_t *pt, uint8_t *cam, const float ext[3],
                         const void *vec)
{
    // the asm's EDI = pt + 4: x at EDI-4, y at EDI, z at EDI+4
    int ang = crt_rand() % 360; // 0x004d5ded CDQ/IDIV 0x168 (rand >= 0)
    int r2 = crt_rand() & 0x7ff;
    ld rad = (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x48) *
             ((ld)r2 * (ld)Cam2_RANDK); // 0x004d5e1d FMUL K then 0x004d5e25 FMUL ST1
    float r = (float)rad;               // FSTP dword [S+0x20] at 0x004d5e27: every later use
                                        // RE-LOADS this rounded float (FMUL/FLD dword operands),
                                        // the 80-bit rad never leaves the FSTP
    float nx = (float)((ld)Cam2_ANGTAB[2 * ang + 1] * (ld)r); // 0x004d5e37 FSTP [EBX]
    RE_GLOBAL(float, (uintptr_t)pt + 0x00) = nx;
    ld radB = (ld)r * (ld)Cam2_ANGTAB[2 * ang]; // 0x004d5e31 FLD [S+0x20], 0x004d5e39 FMUL tbl50
    float b = (float)radB;                    // 0x004d5e4c FST dword
    RE_GLOBAL(float, (uintptr_t)pt + 0x08) = b; // 0x004d5e60 FSTP [EDI+4]
    float yterm = (float)((radB * (ld)b + (ld)nx * (ld)nx) *
                          (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x50)); // 0x004d5e65 FADDP, 0x004d5e67 FMUL
    int r3 = crt_rand() & 0x7ff;
    RE_GLOBAL(float, (uintptr_t)pt + 0x00) =
        (float)((ld)ext[0] + (ld)nx);       // 0x004d5ebb FADD [EBX] then FSTP
    RE_GLOBAL(float, (uintptr_t)pt + 0x08) =
        (float)((ld)ext[2] + (ld)b);        // 0x004d5ebf
    RE_GLOBAL(float, (uintptr_t)pt + 0x04) =
        (float)((ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x5c) * (ld)yterm +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x60) *
                    ((ld)r3 * (ld)Cam2_RANDK) +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x54)); // 0x004d5ec5 FSTP [EDI]
    return Cam2_BucketIndex(cam, vec, pt);  // 0x004d6290 RET 8 (0x004d5ece / 0x004d60da)
}

// Camera-space position of the respawned particle: the tail at 0x004d5ed8
// (rain) == 0x004d60f0 (software). Addresses in asm terms are [EDI+0x1c],
// [EDI+0x20], [EDI+0x24] with the coords at [EDI-4], [EDI], [EDI+4]; in this
// file's convention (pt = EDI-4) that is pt+0x20, +0x24, +0x28.
void Cam2_StoreCamSpace(uint8_t *pt, const uint8_t *cam)
{
    RE_GLOBAL(float, (uintptr_t)pt + 0x20) =
        (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x00) +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0xc0a0));
    RE_GLOBAL(float, (uintptr_t)pt + 0x24) =
        (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x04) +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0xc0a4));
    RE_GLOBAL(float, (uintptr_t)pt + 0x28) =
        (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x08) +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0xc0a8));
}

} // namespace

__attribute__((thiscall)) void Cam2_Update(void *this_, float dt, const void *p1,
                                           const void *p2, void *p3)
{
    (void)p1;
    (void)p2; // [ESP+0x48]/[ESP+0x4c]: never read anywhere in the body (asm above)
    uint8_t *cam = (uint8_t *)this_;
#define CF(off) RE_GLOBAL(float, (uintptr_t)cam + (off))
#define CD(off) RE_GLOBAL(uint32_t, (uintptr_t)cam + (off))

    if (CD(0x04) == 0) // 0x004d5bae JZ 0x004d6187 (epilogue)
        return;

    if (g_camDtMode < 0)
        CamDt_Init();
    float dtUse;
    int act = CamFix_CameraDt(dt, CF(0x40), CF(0x38), g_camDtMode, &dtUse);
    if (act == 0)
        return; // CameraDtFix=skip on a division frame (wrap behaviour)
    float snapCnt = 0.0f, snapAvg = 0.0f;
    if (act == 2) {
        // CameraDtFix=snap: force the original's snap path (0x004d5bb4 gate),
        // repair [cam+0x40]/[cam+0x3c] after the whole update with the values
        // the interpolation block would have stored for divisor 0
        // (CamFix_RunUpdate/CamFix_SnapState, review 2.7).
        snapCnt = CF(0x40);
        snapAvg = CF(0x3c);
        CF(0x40) = 0.0f;
    }

    const float *tgt = (const float *)p3;
    float ext[3]; // asm slots [S+0x34],[S+0x38],[S+0x3c]
    if ((ld)CF(0x40) > 0.0L || (ld)CF(0x40) < 0.0L) {
        // interpolation 0x004d5c0b..0x004d5cb9: FCOMP dword [0x0053d374] (bytes
        // 00 00 00 00 = +0.0f, Ghidra read_memory THIS session) sets C3 for
        // EQUAL or UNORDERED only - x87 FCOM flags are CMP-style, NOT "<= 0" as
        // the old comment claimed - so TEST AH,0x40 / JZ 0x004d5c0b takes this
        // block for ANY ordered non-zero counter (negatives too); snap
        // (0x004d5bc4) runs only for +0.0f or NaN. F8/A980c; same gate form as
        // the CamChase 0x004d79c4 check below.
        ld u = (ld)dtUse - (ld)CF(0x38);                 // 0x004d5c0f
        ld cnt = (ld)CF(0x40);                           // FLD 0x004d5c18
        ld avg = (ld)CF(0x3c);                           // FSUB 0x004d5c25
        float mult = (float)((ld)Cam2_ONE / u);          // 0x004d5c2a FDIV ST0,ST3; FSTP [S+0x10]
        CF(0x40) = (float)(cnt - (ld)Cam2_N1);           // 0x004d5c41
        float newAvg = (float)(((u - avg) / cnt) + avg); // 0x004d5c39 FDIV [ESI+0x40] (old value!)
        CF(0x3c) = newAvg;                               // 0x004d5c4e
        for (int k = 0; k < 3; k++)
            ext[k] = (float)((( ((ld)tgt[k] - (ld)CF(0x2c + 4 * k)) * (ld)mult) *
                              (ld)newAvg) + (ld)tgt[k]); // FMUL [S+0x10] x3, FMUL [ESI+0x3c] x3, FADD [EAX+k*4]
        CF(0x38) = dtUse;                                // 0x004d5cb1 FSTP [ESI+0x38]
        const uint32_t *tw = (const uint32_t *)p3;       // 0x004d5ca2.. MOV dwords
        CD(0x2c) = tw[0];
        CD(0x30) = tw[1];
        CD(0x34) = tw[2];
    } else {
        // snap 0x004d5bc4..0x004d5c06: no division anywhere
        CF(0x40) = (float)((ld)CF(0x40) - (ld)Cam2_N1);  // 0x004d5bc4 FLD/FSUB/FSTP
        CF(0x38) = dtUse;                                // 0x004d5bd7 MOV (dword copy of dt)
        const uint32_t *tw = (const uint32_t *)p3;
        CD(0x2c) = tw[0];
        CD(0x30) = tw[1];
        CD(0x34) = tw[2];
        for (int k = 0; k < 3; k++)
            ext[k] = tgt[k];                             // dword MOVs to [S+0x34..], raw bits
    }

    // wind for this frame (0x004d5cbb..0x004d5d46)
    // M144-34 (review row on 0x004d5ba0): the asm PRE-SETS the two out dwords before the
    // call - 004d5cbb-d7 load EDX=[ESP+0x34]=ext[0], EAX=[ESP+0x3c]=ext[2]; 004d5cc3 MOV
    // [ESP+0x2c],EDX and 004d5cc7 MOV [ESP+0x30],EAX fill wOut[0]/wOut[1]; the pushes at
    // 004d5cd1/6 re-send ext[2]/ext[0]. Mirrored here (also the never-uninit-local rule).
    // Unobservable at 0x0045cc30 itself (WindGrid_SampleAtWorldXZ, Ghidra read THIS
    // session): it stores both dwords on every path, no early return.
    float wOut[2] = { ext[0], ext[2] };                  // [S+0x2c],[S+0x30]
    Cam2_SampleWindGrid(wOut, ext[0], ext[2]);           // 0x004d5cd7 RET 8
    // FSTP at 0x004d5cf2 sits at [ESP+0x2c] WITH THREE PUSHES live (ESP=S-12) ->
    // slot [S+0x20]; the 0x004d5cf6 FLD [ESP+0x3c] likewise reads [S+0x30] = the
    // SECOND out component (a slot-slice miscount made me think it re-read
    // [S+0x2c]; the 0x004d5ba0 case-1 FAIL named particle z as the culprit).
    float wa = (float)((ld)wOut[0] * (ld)CF(0x44));      // -> [S+0x20]
    float wb = (float)((ld)wOut[1] * (ld)CF(0x44));      // -> [S+0x1c]
    float weA, weB;                                      // [S+0x2c],[S+0x28] after the helper
    Cam2_WindVelocity(cam, ext, &weA, &weB);             // 0x004d5d03 RET 0xc
    CF(0xc0a0) = (float)((ld)weA * (ld)Cam2_HALF);       // 0x004d5d29
    CD(0xc0a4) = 0xbf800000u;                            // 0x004d5d1f MOV -1.0f dword
    CF(0xc0a8) = (float)((ld)weB * (ld)Cam2_HALF);       // 0x004d5d40
    uint32_t f64 = CD(0x64);
    int respawn = (f64 & 0x8u) != 0;
    CD(0x64) = f64 + 1u;                                 // 0x004d5d1c LEA/0x004d5d39 MOV
    uint32_t f90 = CD(0x90);
    int tabupd = (f90 & 2u) != 0;
    CD(0x90) = f90 + 1u;                                 // 0x004d5d58/0x004d5d5b

    int32_t count = (int32_t)CD(0xc09c);
    if (CD(0x08) != 0) {
        // rain loop 0x004d5d70..0x004d5f8f (no Direct3D, the self-test path)
        if (count > 0) { // 0x004d5d7c JLE 0x004d6187 skips everything
        float windA_dt = (float)((ld)wa * (ld)dtUse);    // 0x004d5d82..0x004d5d9a: hand-replay of
        float windB_dt = (float)((ld)wb * (ld)dtUse);    // the FXCH chain -> [S+0x24]=s20*dt (x),
                                                         // [S+0x28]=s1c*dt (z)
        int32_t i = 0; // [S+0x2c] loop counter (counts particle pairs+singletons by 2)
        for (uint8_t *edi = cam + 0xa0; i < count; i += 2, edi += 0x40) {
            uint8_t *pt = edi - 4;
            bool doRes = false;
            if (respawn) // 0x004d5daa JZ 0x004d5f00
                doRes = Cam2_ShouldRespawn(pt, cam, tgt); // 0x004d5db0..0x004d5de7
            if (doRes) {
                int bucket = Cam2_RespawnParticle(pt, cam, ext, p3);
                uint32_t color = CD(0x70 + 4 * (uint32_t)bucket); // 0x004d5ece dword table
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // 0x004d5ed2 [EDI+0xc]
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x30) = color; // 0x004d5ed5 [EDI+0x2c]
                Cam2_StoreCamSpace(pt, cam);             // 0x004d5ed8..0x004d5efb
            } else if (tabupd) {                         // 0x004d5f00..0x004d5f1b
                int bucket = Cam2_BucketIndex(cam, p3, pt);
                uint32_t color = CD(0x70 + 4 * (uint32_t)bucket);
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // [EDI+0xc]
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x30) = color; // [EDI+0x2c]
            }
            // tail 0x004d5f1e..0x004d5f79: move both particles of the block
            ld fall = (ld)dtUse * (ld)CF(0x68);          // 0x004d5f1e FLD dt / FMUL: stays 80-bit
            RE_GLOBAL(float, (uintptr_t)pt + 0x00) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x00) + (ld)windA_dt);
            RE_GLOBAL(float, (uintptr_t)pt + 0x04) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x04) - fall); // FSUBR [EDI]
            RE_GLOBAL(float, (uintptr_t)pt + 0x08) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x08) + (ld)windB_dt);
            uint8_t *p2p = edi + 0x1c;                   // second particle (EDI moved by 0x40)
            fall = (ld)dtUse * (ld)CF(0x68);             // 0x004d5f53 re-computed, same inputs
            RE_GLOBAL(float, (uintptr_t)p2p + 0x00) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)p2p + 0x00) + (ld)windA_dt); // 0x004d5f6d
            RE_GLOBAL(float, (uintptr_t)p2p + 0x08) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)p2p + 0x08) + (ld)windB_dt); // 0x004d5f72
            RE_GLOBAL(float, (uintptr_t)p2p + 0x04) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)p2p + 0x04) - fall);         // 0x004d5f79
        }
        }
    } else {
        // software path 0x004d5f92..0x004d6182 (needs the backbuffer; the
        // self-test never runs it: the test sets [cam+0x08] = 1)
        Cam2_LockBuffers();                              // 0x004d5f92 CALL 0x004721b0
        if (count > 0) {                                 // 0x004d5fa3 JLE 0x004d6182
            int32_t i = 0;                               // [S+0x24] loop counter
            for (uint8_t *edi = cam + 0xa0; i < count; i += 2, edi += 0x40) {
                uint8_t *pt = edi - 4;
                bool doRes = false;
                if (respawn)                             // 0x004d5fbb JZ 0x004d6114
                    doRes = Cam2_ShouldRespawn(pt, cam, tgt); // 0x004d5fc1..0x004d5ff8
                if (doRes) {
                    int bucket = Cam2_RespawnParticle(pt, cam, ext, p3);
                    uint32_t color = (uint32_t)RE_GLOBAL(
                        const uint8_t, (uintptr_t)cam + 0x94 + (uint32_t)bucket); // 0x004d60e1 byte table
                    RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // 0x004d60ea [EDI+0xc]
                    RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x30) = color; // 0x004d60ed [EDI+0x2c]
                    Cam2_StoreCamSpace(pt, cam);         // 0x004d60f0..0x004d610f
                } else if (tabupd) {                     // 0x004d6114..0x004d612b
                    Cam2_BucketColorByte(cam, p3, pt);   // 0x004d6230 writes pt+0x10 byte colour
                    RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x30) =
                        RE_GLOBAL(const uint32_t, (uintptr_t)pt + 0x10); // 0x004d6128/2b
                }
                // 0x004d612e: streak for the pair (args: &particle, dt, then
                // the wind values [S+0x20]=wa and [S+0x1c]=wb - equal), then
                // the drip for the first particle
                Cam2_DrawStreak(cam, pt, dtUse, wa, wb);        // 0x004d6143 RET 0x10
                Cam2_DrawStreak(cam, edi + 0x1c, dtUse, wa, wb); // 0x004d6159
                Cam2_DrawDrip(cam, pt);                  // 0x004d6161 RET 4
            }
        }
        Cam2_UnlockBuffers();                            // 0x004d6182 CALL 0x00472250
    }

    // the wrap's post-call snap repair ran after the original returned: same here
    if (act == 2)
        CamFix_SnapState(snapCnt, snapAvg, &CF(0x40), &CF(0x3c));
#undef CF
#undef CD
}
RE_REPLACE_SIG(0x004d5ba0, Cam2_Update, "camera: strategic FDIV guard", "83ec305355");
// 0x004d5ba0 has a self-test (src/selftest/st_clock_fixes.cpp): RE_SELFTEST
// with [camera] cameradtfix=off, the rain path, respawn off (the CRT rand
// locator hangs the self-test process, st_stats.cpp) and [cam+0x08]!=0 (the
// software path needs a backbuffer).

// ---------------- M127d-2: CamChase_UpdateFrame (0x004d79b0) full rebuild ----------------
//
// Replaces the RE_WRAP_SIG + trampoline that used to sit above (M127d-1 removed
// the rain one): the standalone exe holds no 1998 code to wrap, so the whole
// body is C now (TASKS.md 127d-2; same pattern as Cam2_Update above).
// asm read IN FULL THIS session (decomp/strat_all.asm lines 278634..279004 =
// 0x004d79b0..0x004d7dd0, epilogue POP EDI/ESI/EBP/EBX + ADD ESP,0x2c +
// RET 0x10 at 0x004d7ceb..0x004d7cf2 and 0x004d7dc9..0x004d7dd0): Ghidra's
// function is 837 B (0x004d79b0..0x004d7cf4) because the software-path tail at
// 0x004d7cf5 is reached ONLY by the rel32 jump `004d7b3a JZ 0x004d7cf5`; the
// real span is 0x004d79b0..0x004d7dd0 as docs/subsystems/sky_map.md:133 says.
// Every x87 chain below comes from the symbolic FPU-stack replay of
// scratch/tmp.py over the interp block (0x004d7a1b..0x004d7aca), the respawn
// gate (0x004d7b80..0x004d7bb7), the hard respawn (0x004d7bbd..0x004d7c88),
// the loop tail (0x004d7ca8..0x004d7cd7) and the software gate
// (0x004d7d14..0x004d7d4b). Same replay over the RAIN interp block reproduces
// the self-tested Cam2_Update C bit for bit, which is the control that makes
// the snow reading trustworthy (two hand traces of these FXCH chains were
// wrong; memory x87-fxch-chains).
// Frame: SUB ESP,0x2c / PUSH EBX,EBP,ESI / MOV ESI,ECX / XOR EBP,EBP / PUSH EDI
// -> S = ESP_entry - 0x3c; dt = [S+0x40], p1 = [S+0x44] (ONLY the software path
// reads it: arg 0 of 0x004d7de0), p2 = [S+0x48] (never read), p3 = [S+0x4c] =
// new-target vector. ext = [S+0x30..0x38]; wa = [S+0x20], wb = [S+0x18];
// wa*dt/wb*dt = [S+0x28]/[S+0x24]; respawn flag = [S+0x10], tab flag =
// [S+0x14]; hard loop counter [S+0x1c], software loop counter EBP.
// Differences from rain (every one from the asm lines above):
// - Wind: only the 0x0045cc30 grid sample (out pair into [S+0x28]/[S+0x2c],
//   this = ECX = &out, args ext.x/ext.z). No 0x004d61a0 call, NO cam+0xc0a0..
//   c0a8 stores, and no camera-space-position tail after a respawn.
// - Particles: ONE per loop iteration, stride 0x20 from cam+0x9c: x = pt+0,
//   y = pt+4, z = pt+8, colour dword at pt+0x10. The hard loop's EDI = pt+8
//   (starts at cam+0xa4, fields reached at [EDI-8/-4/+0]), the software loop's
//   EDI = pt directly (starts at cam+0x9c) - same walk, different register.
// - Respawn gate == rain's (y vs cam+0x58 -> C0; else dx*tR(dx) + dz*dz vs
//   cam+0x4c, FST at 0x004d7b9b/0x004d7d2f rounds only the first factor).
// - Respawn (0x004d7bbd..0x004d7c88): rad = (r2f*K)*cam+0x48 is NOT rounded
//   (rain FSTP/FLD-rounded it at 0x004d5e27 - no such pair here);
//   nx = R(tblA*rad) -> pt.x, prod = R(rad*tblB) -> pt.z;
//   yterm = (prod*prod + nx*nx)*cam+0x50 - prod SQUARED, the 80-bit value
//   (FLD ST1/FMUL ST2/FMUL [S+0x18] chain at 0x004d7c0a..0x004d7c1c), rain
//   used radB*b with the rounded b; then pt.x = ext0+nx, pt.z = ext2+prod,
//   pt.y = cam5c*yterm + cam60*(r3*K) + cam54; CRT rand = 0x005283a0 (same
//   CRT function as the rain code's crt_rand() bridge; the self-test keeps
//   the respawn gate cleared, so neither side of the test reaches it).
// - Software path (0x004d7cf5..0x004d7dc4): 0x004721b0 lock; per particle the
//   respawn is the method 0x004d7de0 (thiscall cam, RET 0xc: pushes EDI=pt,
//   EDX=&ext[0], EAX=p1 at 0x004d7d55..57, no ADD ESP at 0x004d7d5f); the
//   colour comes from 0x004d6290's bucket index into the BYTE table cam+0x94
//   (0x004d7d6a MOV CL,[EAX+ESI+0x94], 0x004d7d71 dword store pt+0x10); then
//   0x004d61f0 draws (thiscall cam, pt, dt, wa=[S+0x20], wb=[S+0x18]; RET
//   0x10 - four pushes at 0x004d7d9f..da2, no ADD ESP) and 0x004d7eb0 drops
//   (thiscall cam, pt; RET 4 - one push at 0x004d7daa, no ADD ESP at
//   0x004d7db2); finally 0x00472250 unlock at 0x004d7dc4.
// The [camera] cameradtfix guard is the same as in Cam2_Update: off = exactly
// the original order (the self-test), skip = no call, snap = force the gate
// and repair cam+0x40/0x3c with CamFix_SnapState, nudge = dt through
// CamFix_GuardDt.
namespace {

// Float constants read from the image THIS session (ghidra read_memory at
// 0x0053d3e0): 0x0053d3e4 = 0.0f (FCOMP gate), 0x0053d3e8 = -1.0f,
// 0x0053d3ec = 1.0f. Cam2_RANDK (0x00567b1c) and Cam2_ANGTAB (0x005e0a50,
// B at +0, A at +4) are shared with the rain code (same immediates in both
// bodies, seen in the asm lines above).
#define Snow_ONE RE_GLOBAL(const float, 0x0053d3ec)
#define Snow_N1 RE_GLOBAL(const float, 0x0053d3e8)

// Snow-only unbuilt callees; conventions verified from THIS body's pushes and
// the missing ADD ESP after the CALL (see the list above).
#define Snow_Respawn \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cam, const void *p1, \
                                              const float *ext0, void *pt), \
            0x004d7de0) // RET 0xc (0x004d7d5a)
#define Snow_DrawDrop \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cam, void *pt), \
            0x004d7eb0) // RET 4 (0x004d7db0)

// Respawn one particle of the HARD loop (0x004d7bbd..0x004d7c88; EDI = pt+8,
// EBX = pt after 0x004d7bd6). Returns the bucket index; the caller stores the
// colour from the dword table cam+0x70. The asm writes nx and prod to pt.x /
// pt.z early (0x004d7bf7/0x004d7c16) and re-reads those stored dwords when it
// adds ext0/ext2 (FADD [EBX] 0x004d7c5c, FADD [EDI] 0x004d7c64); those are
// round-trips of the same rounded values, so the C keeps them in locals and
// stores each field once.
int Snow_RespawnParticle(uint8_t *pt, uint8_t *cam, const float ext[3],
                         const void *vec)
{
    int ang = crt_rand() % 360;  // 0x004d7bbd CALL 0x005283a0; CDQ/IDIV 0x168
    int r2 = crt_rand() & 0x7ff; // 0x004d7bcc..bd1 (FILD via [S+0x44])
    ld rad = ((ld)r2 * (ld)Cam2_RANDK) * (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x48);
                                 // FMUL K 0x004d7bea, FMUL [ESI+0x48] 0x004d7bf0;
                                 // the 80-bit value is NEVER stored/reloaded here
    ld prod = rad * (ld)Cam2_ANGTAB[2 * ang]; // rad stays ST0; FMUL tbl50 0x004d7bfb
    float nx = (float)((ld)Cam2_ANGTAB[2 * ang + 1] * rad); // FMUL ST1 0x004d7bf5, FSTP [EBX]
    float b = (float)prod;       // FSTP [EDI] 0x004d7c16
    float yterm = (float)((prod * prod + (ld)nx * (ld)nx) *
                          (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x50));
                                 // 0x004d7c0a..0x004d7c1c: FLD ST1/FMUL ST2 = prod*prod
                                 // (80-bit, NOT the rounded b), + [S+0x18] = nx dword,
                                 // FMUL [ESI+0x50], FSTP [S+0x20] (one rounding point)
    int r3 = crt_rand() & 0x7ff; // 0x004d7c23..c28 (FILD via [S+0x44] again)
    RE_GLOBAL(float, (uintptr_t)pt + 0x00) =
        (float)((ld)ext[0] + (ld)nx);          // 0x004d7c5c FADD [EBX], FSTP [EBX] 0x004d7c6d
    RE_GLOBAL(float, (uintptr_t)pt + 0x08) =
        (float)((ld)ext[2] + (ld)b);           // 0x004d7c64 FADD [EDI], FSTP [EDI] 0x004d7c71
    RE_GLOBAL(float, (uintptr_t)pt + 0x04) =
        (float)((ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x5c) * (ld)yterm +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x60) *
                    ((ld)r3 * (ld)Cam2_RANDK) +
                (ld)RE_GLOBAL(const float, (uintptr_t)cam + 0x54)); // 0x004d7c76 FSTP [EDI-4]
    return Cam2_BucketIndex(cam, vec, pt);     // 0x004d7c7b CALL 0x004d6290 RET 8
}

} // namespace

__attribute__((thiscall)) void CamChase_UpdateFrame(void *this_, float dt,
                                                    const void *p1,
                                                    const void *p2, void *p3)
{
    (void)p2; // [S+0x48]: never read anywhere in the body (asm above); p1 is
              // read by the software path only (0x004d7d4d MOV EAX,[S+0x44])
    uint8_t *cam = (uint8_t *)this_;
#define CF(off) RE_GLOBAL(float, (uintptr_t)cam + (off))
#define CD(off) RE_GLOBAL(uint32_t, (uintptr_t)cam + (off))

    if (CD(0x04) == 0) // 0x004d79be JZ 0x004d7dc9 (epilogue)
        return;

    if (g_camDtMode < 0)
        CamDt_Init();
    float dtUse;
    int act = CamFix_CameraDt(dt, CF(0x40), CF(0x38), g_camDtMode, &dtUse);
    if (act == 0)
        return; // CameraDtFix=skip on a division frame (wrap behaviour)
    float snapCnt = 0.0f, snapAvg = 0.0f;
    if (act == 2) {
        // CameraDtFix=snap: force the original's gate (0x004d79c4), repair
        // cam+0x40/0x3c after the whole update (review 2.7; CamFix_SnapState
        // models the chase interp stores at 0x004d7a33..0x004d7a5e).
        snapCnt = CF(0x40);
        snapAvg = CF(0x3c);
        CF(0x40) = 0.0f;
    }

    const float *tgt = (const float *)p3;
    float ext[3]; // asm slots [S+0x30],[S+0x34],[S+0x38]
    // gate 0x004d79c4: interp iff cam+0x40 != 0.0f ORDERED (FCOMP sets C3 for
    // equal or NaN -> snap; a negative counter also goes to interp - Cam2_Update
    // 0x004d5bb4 now uses this same form, F8/A980c fixed its old > 0.0L test)
    if ((ld)CF(0x40) > 0.0L || (ld)CF(0x40) < 0.0L) {
        // interpolation 0x004d7a1b..0x004d7ac9
        ld u = (ld)dtUse - (ld)CF(0x38);               // 0x004d7a1f
        ld cnt = (ld)CF(0x40);                         // FLD 0x004d7a28
        ld avg = (ld)CF(0x3c);                         // FSUB 0x004d7a35
        float mult = (float)((ld)Snow_ONE / u);        // FDIV ST0,ST3 0x004d7a3a; FSTP [S+0x10]
        CF(0x40) = (float)(cnt - (ld)Snow_N1);         // FSTP 0x004d7a51
        float newAvg = (float)(((u - avg) / cnt) + avg); // FDIV [ESI+0x40] 0x004d7a49 (the OLD counter), FADD [ESI+0x3c]
        CF(0x3c) = newAvg;                             // FSTP 0x004d7a5e
        for (int k = 0; k < 3; k++)                    // replay SNOW interp: un-rotated,
            ext[k] = (float)((( ((ld)tgt[k] - (ld)CF(0x2c + 4 * k)) * (ld)mult) *
                              (ld)newAvg) + (ld)tgt[k]); // FMUL [S+0x10] x3, FMUL [ESI+0x3c] x3, FADD [EAX] x3, FSTP x3
        CF(0x38) = dtUse;                              // 0x004d7ac1 FSTP [ESI+0x38]
        const uint32_t *tw = (const uint32_t *)p3;     // 0x004d7aac.. MOV dwords
        CD(0x2c) = tw[0];
        CD(0x30) = tw[1];
        CD(0x34) = tw[2];
    } else {
        // snap 0x004d79d4..0x004d7a16: no division anywhere
        CF(0x40) = (float)((ld)CF(0x40) - (ld)Snow_N1); // 0x004d79d4 FLD/FSUB/FSTP
        CF(0x38) = dtUse;                               // 0x004d79e1/7e7 MOV (dword copy of dt)
        const uint32_t *tw = (const uint32_t *)p3;      // 0x004d79f0.. cam+0x2c = target
        CD(0x2c) = tw[0];
        CD(0x30) = tw[1];
        CD(0x34) = tw[2];
        for (int k = 0; k < 3; k++)
            ext[k] = tgt[k];                            // dword MOVs to [S+0x30..], raw bits
    }

    // wind for this frame (0x004d7acb..0x004d7b31); rain's 0x004d61a0 helper
    // and the cam+0xc0a0..a8 stores are ABSENT in this body (callees: only
    // 0x0045cc30, 0x005283a0, 0x004d6290 in the hard loop)
    // M144-34 (review row on 0x004d79b0): the asm pre-sets wOut here too - 004d7acb-d7
    // load EDX=[ESP+0x30]=ext[0], EAX=[ESP+0x38]=ext[2]; 004d7ad3 MOV [ESP+0x28],EDX and
    // 004d7ad7 MOV [ESP+0x2c],EAX fill the two out slots before the CALL at 004d7ae7.
    float wOut[2] = { ext[0], ext[2] };                 // [S+0x28],[S+0x2c]
    Cam2_SampleWindGrid(wOut, ext[0], ext[2]);          // 0x004d7ae7 CALL 0x0045cc30 RET 8
    float wa = (float)((ld)wOut[0] * (ld)CF(0x44));     // FLD [S+0x28] 0x004d7aec, FSTP [S+0x20]
    float wb = (float)((ld)wOut[1] * (ld)CF(0x44));     // FLD [S+0x2c] 0x004d7b08, FSTP [S+0x18]
    uint32_t f64 = CD(0x64);
    int respawn = (f64 & 0x8u) != 0;                    // TEST AL,0x8 at 0x004d7afb, BEFORE the inc
    CD(0x64) = f64 + 1u;                                // 0x004d7afd/0x004d7b0f
    uint32_t f90 = CD(0x90);
    int tabupd = (f90 & 2u) != 0;                       // TEST AL,0x2 at 0x004d7b26
    CD(0x90) = f90 + 1u;                                // 0x004d7b28/0x004d7b2b

    int32_t count = (int32_t)CD(0xc09c);
    if (CD(0x08) != 0) {
        // hard particle loop 0x004d7b37..0x004d7cf2 (no Direct3D; the path the
        // self-test runs). The asm re-loads [ESI+0xc09c] at EVERY iteration end
        // (004d7cd9 MOV EAX,[ESI+0xc09c] / 004d7ce3 CMP EDX,EAX / 004d7ce5 JL 0x004d7b74),
        // so the bound is re-read, not cached (M144-34 review row; mirrored below).
        // Equivalence evidence THIS session: the callee 0x004d6290 is a pure
        // ftol-clamp (Ghidra body, no writes to the object), and the only writers of
        // [cam+0xc09c] are the ctors/setters 0x004d5a34/3c, 0x004d5b5a/62 and
        // 0x004d7662/6a, each clamped to <= 0x600 (CMP 0x600 / JBE), so the particle
        // write at i=0x600 (cam+0x9c+0xC000 = cam+0xc09c) is unreachable.
        if (count > 0) { // 0x004d7b4c JLE skips everything
        float windA_dt = (float)((ld)wa * (ld)dtUse);   // 0x004d7b52..0x004d7b66 FXCH chain -> FSTP [S+0x28] (x)
        float windB_dt = (float)((ld)wb * (ld)dtUse);   //                                  -> FSTP [S+0x24] (z)
        int32_t i = 0;                                  // [S+0x1c] loop counter
        // bound re-read per iteration, as the asm does at 0x004d7cd9 (see comment above)
        for (uint8_t *pt = cam + 0x9c; i < (int32_t)CD(0xc09c); i++, pt += 0x20) {
            // asm EDI = pt + 8 (starts at cam+0xa4): x=[EDI-8], y=[EDI-4], z=[EDI], colour [EDI+8]
            bool doRes = false;
            if (respawn)                                // 0x004d7b7a JZ 0x004d7c8d
                doRes = Cam2_ShouldRespawn(pt, cam, tgt); // 0x004d7b80..0x004d7bb7 (gate on y=[EDI-4]=pt+4, same as rain)
            if (doRes) {
                int bucket = Snow_RespawnParticle(pt, cam, ext, p3);
                uint32_t color = CD(0x70 + 4 * (uint32_t)bucket); // 0x004d7c80 dword table
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // 0x004d7c88 [EDI+8]
            } else if (tabupd) {                        // 0x004d7c8d..0x004d7ca5
                int bucket = Cam2_BucketIndex(cam, p3, pt);
                uint32_t color = CD(0x70 + 4 * (uint32_t)bucket);
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // 0x004d7ca5
            }
            // tail 0x004d7ca8..0x004d7cd7: z += [S+0x24], y -= dt*cam68 (80-bit
            // fall, no intermediate rounding), x += [S+0x28]; store order z,y,x
            ld fall = (ld)dtUse * (ld)CF(0x68);         // 0x004d7ca8/0x004d7cac
            RE_GLOBAL(float, (uintptr_t)pt + 0x08) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x08) + (ld)windB_dt); // FADD [EDI], FSTP [EDI]
            RE_GLOBAL(float, (uintptr_t)pt + 0x04) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x04) - fall); // FSUBR [EDI-4], FSTP [ECX]
            RE_GLOBAL(float, (uintptr_t)pt + 0x00) =
                (float)((ld)RE_GLOBAL(const float, (uintptr_t)pt + 0x00) + (ld)windA_dt); // FADD [EDI-8], FSTP [EAX]
        }
        }
    } else {
        // software path 0x004d7cf5..0x004d7dc4 (needs the backbuffer; the
        // self-test sets [cam+0x08] = 1 and never runs it). Counter EBP, EDI =
        // the particle itself (starts at cam+0x9c), [ESI+0xc09c] re-read every
        // iteration (0x004d7db2) - kept faithful, the callees here (0x004d7de0,
        // 0x004d7eb0) are original code that could in principle change it.
        Cam2_LockBuffers();                             // 0x004d7cf5 CALL 0x004721b0
        for (int32_t i = 0; i < (int32_t)CD(0xc09c); i++) {
            uint8_t *pt = cam + 0x9c + 0x20 * (uintptr_t)i;
            bool doRes = false;
            if (respawn)                                // 0x004d7d12 JZ 0x004d7d76
                doRes = Cam2_ShouldRespawn(pt, cam, tgt); // 0x004d7d14..0x004d7d4b (gate on y=[EDI+4]=pt+4; FST [S+0x4c] rounds dx)
            if (doRes) {
                Snow_Respawn(cam, p1, ext, pt);         // 0x004d7d5a CALL 0x004d7de0 RET 0xc (its own rand/pos math)
                int bucket = Cam2_BucketIndex(cam, p3, pt); // 0x004d7d63
                uint32_t color = (uint32_t)RE_GLOBAL(
                    const uint8_t, (uintptr_t)cam + 0x94 + (uint32_t)bucket); // 0x004d7d6a byte table
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // 0x004d7d71
            } else if (tabupd) {                        // 0x004d7d76..0x004d7d90
                int bucket = Cam2_BucketIndex(cam, p3, pt);
                uint32_t color = (uint32_t)RE_GLOBAL(
                    const uint8_t, (uintptr_t)cam + 0x94 + (uint32_t)bucket); // 0x004d7d89
                RE_GLOBAL(uint32_t, (uintptr_t)pt + 0x10) = color; // 0x004d7d90
            }
            Cam2_DrawStreak(cam, pt, dtUse, wa, wb);    // 0x004d7da5 (pt, dt, [S+0x20]=wa, [S+0x18]=wb) RET 0x10
            Snow_DrawDrop(cam, pt);                     // 0x004d7db0 CALL 0x004d7eb0 RET 4
        }
        Cam2_UnlockBuffers();                           // 0x004d7dc4 CALL 0x00472250
    }

    // the wrap's post-call snap repair ran after the original returned: same here
    if (act == 2)
        CamFix_SnapState(snapCnt, snapAvg, &CF(0x40), &CF(0x3c));
#undef CF
#undef CD
}
RE_REPLACE_SIG(0x004d79b0, CamChase_UpdateFrame, "camera: chase FDIV guard", "83ec2c5355");
// 0x004d79b0 has a self-test (src/selftest/st_clock_fixes.cpp): RE_SELFTEST
// with [camera] cameradtfix=off, the hard (no-D3D) loop, respawn off (the CRT
// rand locator hangs the self-test process, st_stats.cpp) and [cam+0x08]!=0
// (the software path needs a backbuffer and original callees).

// Used by that self-test: forces the dt-guard mode without the ini (the
// self-test process starts no game, so Config would not have been read; the
// body of Cam2_Update only calls CamDt_Init when g_camDtMode < 0).
void CamFix_ForceDtMode(int mode) { g_camDtMode = mode; }

// ---------------- NoCD ----------------
// (moved) the [misc] nocd=1 branch now lives inside the full rebuild
// CDRom_InitAndVerifyGameDisc in smack_player.cpp (RE_REPLACE_SIG at 0x00522bd0, I58
// chunk 4); the old RE_WRAP_SIG guard here was removed so the two hooks do not collide.
// Same flag (g_cdRomDriveReady_5f00bc = 1) and the same re_log line as before.
