// Projectiles, resource chunks and visual effects (CProjectileOrEffect, 0x22C bytes) and the
// archetype table they are spawned from. Rebuilt from strat.exe v1.00, Phase 2 Milestone 67
// (0x00466590..0x00469e20). Every offset below was read from decomp/strat_all.asm; the field
// names are ours (the AI catalog in part_05-06-07 was used as a hint only, see the M067 row in
// docs/rebuild_progress.md for where it was wrong).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "../core/re.h"
#include "../data/globals.h"
#include "component.h"   // Milestone I5: the canonical CFortress / CFortressComponent /
                         // CAttackTarget / CProjectileOrEffect / CCameraController and the
                         // Vec3f from mathtypes.h all live there now; the partial copies that
                         // used to be in this header are deleted.

// Model descriptor data ([projectile+0xA0]); only the frame count at the unaligned +0x0A is used.
#pragma pack(push, 1)
struct ProjModelData {
    uint8_t unk_00[0x0a];
    float frames;  // +0x0A
};
#pragma pack(pop)
static_assert(offsetof(ProjModelData, frames) == 0x0a, "ProjModelData");

// Projectile / effect archetype, 0x9C bytes, table at 0x005acc70 (index = archetype id).
struct ProjArchetype {
    int8_t id;              // +0x00 (MOVSX at 0x466ede)
    int8_t modelId;         // +0x01 index into the 0x20-byte model table 0x005bb558
    int8_t physicsType;     // +0x02 0x467620 switch (1..12)
    uint8_t unk_03;
    uint32_t flags;         // +0x04 0x200200 = not rendered (0x469df9), 0x400000 = ignores decoys
    int16_t maxAgeTicks;    // +0x08
    int16_t unk_0a;
    float baseDamage;       // +0x0C
    uint8_t unk_10;         // +0x10
    uint8_t avoidFlag11;    // +0x11 nonzero = this projectile/effect is an AVOIDABLE
                            //      hazard for CFortress_CheckProjectileHazardAvoidance
                            //      0x00437d00 (I111 s112: offsets and meaning pinned by
                            //      the differential self-test of that function)
    uint8_t unk_12[2];      // +0x12
    float hazardRadius14;   // +0x14 hazard radius in the same scan (0x00437d00)
    float hazardSpeedScale18; // +0x18 scales the relative speed in the same scan
    float attract;          // +0x1C mine attraction / bounce factor (0x467a00, 0x468586)
    float f20;              // +0x20 cruise dive speed / spider leg speed
    float f24;              // +0x24 cruise climb height / spider detect radius
    float gravity;          // +0x28
    float speed;            // +0x2C horizontal speed (0x46949e)
    uint8_t unk_30[0x08];   // +0x30
    int8_t targetMode;      // +0x38 0x468c70 switch (1..6)
    uint8_t unk_39[3];
    float searchRadius;     // +0x3C compared squared (0x4693a3, 0x468ecc)
    int8_t animMode;        // +0x40 0x4699e0 switch (0..5)
    int8_t animChannel;     // +0x41
    uint8_t unk_42[2];
    float animSpeed;        // +0x44
    float animStart;        // +0x48
    float animMin;          // +0x4C
    float animMax;          // +0x50
    float animEnd;          // +0x54
    int8_t animLoops;       // +0x58
    uint8_t unk_59[3];
    uint32_t collisionMask; // +0x5C copied to projectile +0x148
    int8_t expireEffect;    // +0x60 archetype spawned at the end of life (0x46996b)
    uint8_t unk_61[0x0f];
    int16_t soundCue;       // +0x70 -1 = none
    uint8_t unk_72[2];
    uint8_t payload;        // +0x74 non-zero -> 0x46c840 at the end of life (payloads 1..7)
    uint8_t unk_75;
    int16_t payloadComp;    // +0x76 MOVSX'd: component-def index into g_unitRecordBlock_576988
                            //      (stride 0x268, 0x0046ca95..9e LEA chain); payload 3, 0x19
                            //      = replace-the-core variant (0x0046c9b3 CMP DX,0x19)
    float   payloadF78;     // +0x78 __ftol'd into component+0x43c / +0x440 (payloads 1 and 4)
    uint32_t payloadValue;  // +0x7C damage value handed to the hex-damage fns 0x0049ca70 /
                            //      0x0049ccb0 (payloads 2, 3, 5; raw dword at 0x0046c92d)
    uint32_t fortCheckMs;   // +0x80 power of two
    uint32_t terrCheckMs;   // +0x84 power of two
    uint32_t mineCheckMs;   // +0x88 power of two
    uint8_t unk_8c[0x10];
};
static_assert(sizeof(ProjArchetype) == 0x9c, "ProjArchetype");
static_assert(offsetof(ProjArchetype, attract) == 0x1c && offsetof(ProjArchetype, f24) == 0x24, "ProjArchetype");
static_assert(offsetof(ProjArchetype, avoidFlag11) == 0x11 && offsetof(ProjArchetype, hazardRadius14) == 0x14 &&
              offsetof(ProjArchetype, hazardSpeedScale18) == 0x18, "ProjArchetype hazard-avoidance fields I111 s112");
static_assert(offsetof(ProjArchetype, gravity) == 0x28 && offsetof(ProjArchetype, targetMode) == 0x38, "ProjArchetype");
static_assert(offsetof(ProjArchetype, animMode) == 0x40 && offsetof(ProjArchetype, animLoops) == 0x58, "ProjArchetype");
static_assert(offsetof(ProjArchetype, collisionMask) == 0x5c && offsetof(ProjArchetype, soundCue) == 0x70, "ProjArchetype");
static_assert(offsetof(ProjArchetype, payload) == 0x74 && offsetof(ProjArchetype, mineCheckMs) == 0x88, "ProjArchetype");
static_assert(offsetof(ProjArchetype, payloadComp) == 0x76 && offsetof(ProjArchetype, payloadF78) == 0x78 &&
              offsetof(ProjArchetype, payloadValue) == 0x7c, "ProjArchetype payload fields");

// CProjectile (0x22C bytes) is this batch's name for the class component.h calls
// CProjectileOrEffect; milestone I5 keeps ONE definition (in component.h) and this header
// only aliases the old name. The partial CFortress / CFortressComponent views that used to
// be here are gone; projectile.cpp now uses the canonical component.h names
// (flags014->flags, fort3f0->fortress, fort3f4->ownerFortress, ownerId->ownerPlayer,
// turret(+0x54c)->def, aim5c4->placementAngle).
typedef CProjectileOrEffect CProjectile;

// The CProjectile/CProjectileOrEffect layout and its static_asserts are in component.h
// (session 21 re-checked +0x1c8, the +0xa4 float block, +0x10c and the +0x110/+0x114 ->
// obj+0x28 id pairs against the save-record writer 0x004c3160). List heads below and
// projectile.cpp's field names are unchanged.

// ---- globals ----
// All moved to src/data/globals.h (D6). Names kept verbatim: the tick trio
// (g_TickInFrame / g_TicksThisFrame / g_TickCounter / g_GameMs), the hex floats
// (g_HexHalfW / g_HexZ0 / g_HexRowZ / g_GroundY), list heads g_EffectFree /
// g_ProjFree, the PROJ_* data (PROJ_TICK_MS, PROJ_ARCHETYPES, PROJ_ARCH_CLUSTER,
// PROJ_ARCH_EXPIRE_A/B, PROJ_MODEL_DESCS, PROJ_RAND_SCALE, PROJ_SKILL_DECOY,
// g_ExpireFlagMask) and the kF_*/kD_* .rdata constants.
// Renamed uses: g_FortressList -> g_pEntityListHead_574c80 (kept CFortress * body),
// g_NetSession -> g_NetSession_574644, g_SoundMgr -> g_SoundMgr_5b78c8,
// g_GameStats -> g_GameStats_5bc4a8, g_ScriptVM -> g_MissionScriptVM_5bdeac,
// g_ProjActive -> g_pObjListA_5acc40 (same class, component.h typedef),
// g_WaterY -> g_DefaultWeatherCamY_589a84, g_AttractRadius -> g_HorizonDist_5be624,
// g_574cb8 -> g_EffectResult_574cb8.

// ---- original functions called by this batch (convention from the call sites / callee asm) ----
typedef float(__stdcall *FastCosFn)(float);                                   // RET 4
typedef void(__thiscall *TargetNotifyFn)(CAttackTarget *, void *);            // RET 4
typedef void(__thiscall *ThisArg1Fn)(void *, void *);                         // RET 4
typedef void(__thiscall *ThisVoidFn)(void *);                                 // RET
typedef void(__thiscall *NetRegisterFn)(CProjectile *, int, int);             // RET 8
typedef void(__thiscall *Play3DFn)(void *, int32_t, float, float, float, int32_t); // RET 0x14
typedef void **(__thiscall *ModelDescGetFn)(void *);                          // RET
typedef int(__thiscall *AllocSubIdFn)(CFortress *, int32_t *);                // RET 4
typedef void(__thiscall *SendEffectFn)(void *, int32_t, int, const Vec3f *);   // RET 0xc
typedef int(__thiscall *StatsSlotFn)(void *, int32_t, int8_t);                // RET 8
typedef void(__thiscall *StatsAddShotsFn)(void *, int, int);                  // RET 8
typedef void(__thiscall *NetTickFn)(CProjectile *, int32_t);                  // RET 4
typedef void(__thiscall *DtorFn)(void *, int);                                // vtbl slot 0
typedef float *(__fastcall *Vec3NormFn)(float *);                             // ECX, RET
typedef void(__fastcall *Vec3CrossFn)(float *, const float *, const float *); // ECX,EDX,stack RET 4
typedef void(__fastcall *EulerMatrixFn)(const float *, const float *, float *); // ECX,EDX,stack RET 4
typedef void(__thiscall *RenderEnqueueFn)(void *, void *, int);               // RET 8
typedef void(__fastcall *AngleNormFn)(float *);                               // ECX, RET
typedef int(__fastcall *RandModFn)(int);                                      // ECX, RET
typedef uint32_t(__fastcall *AreEnemiesFn)(uint8_t, uint8_t);                  // CL, DL; AL = 0/1
typedef void(__thiscall *SpawnRadialFn)(CProjectile *, int, int, float, int, int); // RET 0x14
typedef void(__thiscall *ProjSpawnSubFn)(CProjectile *, ProjArchetype *, CProjectile *, const Vec3f *);
typedef float(__thiscall *ProjPredictFn)(CProjectile *, CFortress *, const Vec3f *);

// FastMath_Cos (0x004ada30) REBUILT in src/game/explore.cpp (I37 chunk 3):
// prototype with FastMath_Atan2 below; the original VA is patched by RE_REPLACE,
// so callers reach the rebuilt code either way (tacmap.cpp keeps its own macro).
#define Fort_OnProjDestroyed  RE_FUNC(ThisArg1Fn, 0x00435f80)
#define CScriptVM_ClearProjectileReferences RE_FUNC(ThisArg1Fn, 0x004bad50)
#define Target_OnEntityGone   RE_FUNC(TargetNotifyFn, 0x00444300)
#define Target_OnFortGone     RE_FUNC(TargetNotifyFn, 0x00444230)
#define Target_OnCompGone     RE_FUNC(TargetNotifyFn, 0x004441f0)
#define Proj_NetUnregister    RE_FUNC(ThisVoidFn, 0x00419f80)
#define Proj_NetRegister      RE_FUNC(NetRegisterFn, 0x00419e70)
#define Proj_NetSendState     RE_FUNC(ThisVoidFn, 0x0041a320)
#define Proj_NetReceive       RE_FUNC(NetTickFn, 0x0041a5f0)
// ExecuteSpecialPayload (0x0046c840) is REBUILT in projectile.cpp (I51 chunk 4): the
// original VA is patched, callers include projectile.h and call the C function.
#define SoundSetChannelPos           RE_FUNC(Play3DFn, 0x005223c0)
// H1 (2026-11-13): renamed from ModelDesc_GetOrLoad to the rebuilt name
// (CEditorModelDescriptor_GetOrLoadModelPtr, RE_REPLACE_SIG'd in world_editor.cpp).
#define CEditorModelDescriptor_GetOrLoadModelPtr   RE_FUNC(ModelDescGetFn, 0x004599d0)
#define CGameEntity_AllocateSubObjectNetId       RE_FUNC(AllocSubIdFn, 0x004070c0)
#define CNetEntityProxy_SendSequencedEffect_30   RE_FUNC(SendEffectFn, 0x00402b60)
#define CGameStatsScreen_GetActiveSlotOrDefault      RE_FUNC(StatsSlotFn, 0x0051bc00)
#define CGameStatsScreen_AddShotsFired        RE_FUNC(StatsAddShotsFn, 0x0051b060)
#define Vec3_Normalize        RE_FUNC(Vec3NormFn, 0x00427490)
#define Vec3_Cross            RE_FUNC(Vec3CrossFn, 0x00427520)
#define Euler_ToMatrixZXY        RE_FUNC(EulerMatrixFn, 0x004d3070)
#define Render_EnqueueModel   RE_FUNC(RenderEnqueueFn, 0x004c78f0)
// FastMath_NormalizeAngleRadians (0x004adac0) REBUILT in src/game/explore.cpp
// (I37 chunk 3): real prototype with FastMath_Atan2 below.
// 0x004ad920 is REBUILT in src/game/explore.cpp (I37 chunk 2, session 138):
// direct call from every TU that includes this header (RE_REPLACE patches the
// original VA, so component.cpp's own RE_FUNC macro keeps working too).
long double __attribute__((stdcall)) FastMath_Atan2(float y, float x);          // RET 8
float __attribute__((stdcall)) FastMath_Cos(float angle);                 // RET 4 (0x004ada30, rebuilt)
// FastMath_RandomMod (0x004adab0) REBUILT in src/game/explore.cpp (I37 chunk 3).
int   __attribute__((thiscall)) FastMath_RandomMod(int mod);              // ECX, RET 0
void  __attribute__((thiscall)) FastMath_NormalizeAngleRadians(float *pAngle); // ECX, RET 0 (0x004adac0, rebuilt)
// The other two rebuilt fast-math fns of this chunk (0x004ad9f0/0x004adb20),
// declared here so the later I37 camera bodies call them directly:
float __attribute__((stdcall)) FastMath_Tan(float angle);                 // RET 4
long double __attribute__((stdcall)) FastMath_AngleDeltaRadians(float a, float b); // RET 8
// FastMath_Vec2DotNormalized (0x004adb70) is rebuilt in explore.cpp (UNBLOCKED
// 2026-11-08, self-test 400/400); it returns long double (unrounded ST0).
#define Player_ArePlayersEnemies RE_FUNC(AreEnemiesFn, 0x0043caf0)
// Proj_SpawnRadialSubMunitions (0x0046e8f0) is REBUILT in src/game/projectile.cpp (I52 chunk
// 4), so the old RE_FUNC macro is gone; its ABI is the SpawnRadialFn typedef above (thiscall,
// RET 0x14). No TU called through the VA, so nothing else had to change.
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)

// Functions of this batch, called through their original VA (so a STRAT_RE_DISABLE of one hook
// still runs the original there).
typedef void(__thiscall *ProjInitFn)(CProjectile *, ProjArchetype *, const Vec3f *);
typedef int(__thiscall *ProjAnimChanFn)(CProjectile *, int, float, float, float *, int);
typedef CFortress *(__thiscall *ProjFindFortFn)(CProjectile *);
// H1 (2026-11-13): renamed from Proj_InitFromArchetype_VA to the rebuilt name
// (Proj_InitFromArchetype, RE_REPLACE_SIG'd in projectile.cpp; projectile.cpp
// #undef-s it right before the definition).
#define Proj_InitFromArchetype   RE_FUNC(ProjInitFn, 0x00466a90)
#define Proj_SpawnEffect            RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, const void *, void *, int32_t), 0x00466e50)
#define Proj_LinkActive_VA          RE_FUNC(ThisVoidFn, 0x00467020)
// H1 (2026-11-13): renamed from Proj_Simulate_VA to the rebuilt name
// (RE_REPLACE_SIG projectile.cpp:1050; projectile.cpp #undef-s it at the definition).
#define Proj_SimulateMovementStep   RE_FUNC(ThisVoidFn, 0x00467620)
#define Proj_FindNearestEnemyFortress_VA RE_FUNC(ProjFindFortFn, 0x004692e0)
#define Proj_SpawnSubMunition_VA    RE_FUNC(ProjSpawnSubFn, 0x00467380)
#define Proj_PredictInterceptTime_VA RE_FUNC(ProjPredictFn, 0x004693c0)
#define Proj_AcquireTargetHex_VA    RE_FUNC(ThisVoidFn, 0x00468c70)
#define Proj_StepAnimation_VA       RE_FUNC(ThisVoidFn, 0x004699e0)
#define Proj_AdvanceAnimChannel_VA  RE_FUNC(ProjAnimChanFn, 0x00469b10)

// The three M067 spawner/aim fns above are also called by the I51 weapon-fire functions
// (0x00469f80 / 0x0046a1b0); same call-through-original-VA convention. Signatures are the
// canonical M067 definitions in projectile.cpp.
typedef void(__thiscall *ProjSpawnWorldFn)(CProjectile *, ProjArchetype *, const Vec3f *, uint8_t *);
typedef void(__thiscall *ProjSpawnCompFn)(CProjectile *, ProjArchetype *, CFortressComponent *, const Vec3f *);
typedef void(__thiscall *ProjDecoyFn)(CProjectile *, CFortressComponent *, const Vec3f *, Vec3f *);
#define Proj_SpawnFromWorldEntity_VA RE_FUNC(ProjSpawnWorldFn, 0x00466d80)
#define Proj_SpawnFromComponent_VA   RE_FUNC(ProjSpawnCompFn, 0x004671d0)
#define Proj_ApplyDecoyAttraction_VA RE_FUNC(ProjDecoyFn, 0x00469e20)

// 0x00440c00 weapon min/max-range clamp of an aim point (asm 00440c00..00440f5d read in
// full I51 session 267: ECX = CFortressComponent - reads +0x5c4 placementAngle, +0x5b4
// minRange5b4, +0x5b8 maxRange5b8, +0x3f0 fortress->flags2e0, def +0xdc/+0x1bc/+0xe0/+0x200;
// target IN/OUT, origin, heading; RET 0xc at 00440f5d). Not rebuilt.
// 0x00470ad0 Beam_AddBeam (asm 00470ad0..00470b50 read THIS session: ECX = start pos,
// EDX = end pos, 1 stack float duration -> __ftol; writes the free-or-most-elapsed slot
// of the 64 x 0x20 beam records at 0x005b1248; RET 4 at 00470b50). Name kept from the
// M069 reply (docs/subsystems/terrain_map.md:304). REBUILT in projectile.cpp (I52
// chunk 3, Beam_ClearAll / Beam_UpdateTimers / Beam_AddBeam at the bottom of the file);
// Beam_AddBeam is forward-declared there and called in-TU, so no RE_FUNC macro here.
typedef void(__thiscall *ClampTargetFn)(CFortressComponent *, Vec3f *, const Vec3f *, float);
#define ClampTargetPoint RE_FUNC(ClampTargetFn, 0x00440c00)

// 0x00442930: extrapolate a fortress's motion f seconds ahead. Call site 0046a600..0c
// (I81, read THIS session): PUSH leadTime (float), PUSH &Vec3f out, MOV ECX,CFortress*,
// CALL; the float ST(0) return is the predicted heading (consumed by FSTP dword at
// 0046a611) and the caller does not clean the stack -> RET 8. Not rebuilt.
typedef float(__thiscall *FortPredictMotionFn)(CFortress *, Vec3f *, float);
#define Fort_PredictMotion RE_FUNC(FortPredictMotionFn, 0x00442930)

// ---- pure helpers (also used by tests/unit_tests.cpp) ----
// x87 FCOM/FNSTSW flag tests as the original branches on them: an unordered compare (NaN)
// sets C0, C2 and C3, so "C0 set" also fires on NaN, etc.
// long double: FCOM compares at 80-bit; a double parameter would re-round an 80-bit
// register operand (wrong under -fexcess-precision=standard, 2026-11-08).
static inline bool X87_C0(long double a, long double b) { return !(a >= b); }   // TEST AH,0x01 -> a < b or NaN
static inline bool X87_C3(long double a, long double b) { return !(a < b) && !(a > b); } // TEST AH,0x40 -> a == b or NaN
static inline bool X87_C0C3(long double a, long double b) { return !(a > b); }  // TEST AH,0x41 -> a <= b or NaN

// Bit-exact float moves (the original copies these fields with integer MOVs).
static inline void F32_SetBits(float *dst, uint32_t bits) { memcpy(dst, &bits, 4); }
static inline void F32_Copy(float *dst, const float *src) { memcpy(dst, src, 4); }
static inline float F32_FromBits(uint32_t bits) { float f; memcpy(&f, &bits, 4); return f; }

// Mine/attraction check timer (0x4678e6..0x46792c, same code for physics types 3, 5, 12):
// returns false while now < next; else advances next by one period (or, if now + period
// wrapped below next, by the number of whole periods elapsed + 1) and returns true. Unsigned.
static inline bool Proj_CheckTimerDue(uint32_t now, uint32_t *next, uint32_t period)
{
    uint32_t n = *next;
    if (now < n)
        return false;
    if (now + period < n)
        *next = ((now - n) / period + 1) * period + n;
    else
        *next = period + n;
    return true;
}

// Number of right shifts until a period is <= 1 (0x466bd2 loop; unsigned, JBE/JA).
static inline int32_t Proj_PeriodShift(uint32_t period)
{
    int32_t shift = 0;
    while (period > 1) {
        period >>= 1;
        shift++;
    }
    return shift;
}

// 0x469b10 core: *chan += *step, then checks the end of the range [mn, mx] in the direction of
// *step. Returns 1 when the end was hit (and applies loop mode 0 clamp / 1 wrap / 2 ping-pong /
// 3 bounce), else 0. `model` is only read in mode 2 (frame count at +0x0A); `negTwo` is the
// -2.0 at 0x53c428 (passed in so the unit tests run without the game image).
static inline int Proj_AnimChannelStep(float *chan, float *step, float mn, float mx, uint32_t mode,
                                       const ProjModelData *model, float negTwo)
{
    float v = *step + *chan;  // 0x469b1a FLD [step]; FADD [chan]
    *chan = v;                // 0x469b29 FSTP
    // 0x469b25 first FSTs v to a float frame slot and every later FLD reloads THAT rounded
    // value; GCC would keep the 80-bit excess sum. Without the round-trip the mode-2
    // cancellation v-(frames+step) leaves the added-on anim bits in the result (selftest
    // 0x00469b10 case 91 FAIL, session 218: rebuilt 31377139712.0, original 0.0).
    { volatile float t = v; v = t; }
    if (!X87_C0C3(*step, 0.0f)) {  // 0x469b3a: step > 0 -> forward
        if (X87_C0(v, mx))         // 0x469b49: not past the end yet
            return 0;
        switch (mode) {
        case 0: *chan = mx; *step = 0.0f; return 1;                   // clamp
        // M142-fix-3: mode 1: 00469b6f FLD mx; 00469b73 FSUB [mn] stays 80-bit,
        // 00469b7e FSUBR [v slot] and the FSTP at 00469b82 round ONCE; mode 2: 00469b99
        // FLD frames; FADD [step] raw, FSUBR [v slot] 00469ba0, one FSTP 00469ba4.
        // long double keeps that chain (float-typed locals would round under -ffloat-store).
        case 1: *chan = (long double)v - ((long double)mx - mn); return 1;  // wrap
        case 2: *chan = (long double)v - ((long double)model->frames + *step);
                *step = -*step; return 1;                             // ping-pong
        case 3: break;                                                // bounce, below
        default: return 0;
        }
    } else {
        if (!X87_C0(*step, 0.0f))  // 0x469bc3: step == 0 -> nothing
            return 0;
        if (!X87_C0(v, mn))        // 0x469bd6: not past the start yet
            return 0;
        switch (mode) {
        case 0: *chan = mn; *step = 0.0f; return 1;
        // M142-fix-3: mode 1: FLD mx; FSUB [mn] raw (00469c11), FADD [v slot] 00469c1c,
        // one FSTP 00469c20; mode 2: FLD frames; FADD [chan] 00469c44; FADD ST0,ST1 (the
        // register copy of -step, exact float) 00469c4b; one FSTP 00469c4d.
        case 1: *chan = ((long double)mx - mn) + v; return 1;
        case 2: {
            float s = -*step;
            *step = s;
            *chan = ((long double)model->frames + *chan) + s;
            return 1;
        }
        case 3: break;
        default: return 0;
        }
    }
    // M142-fix-3: mode 3: FLD step; FCHS; FMUL dword [0x0053c428] raw (00469c61) -> the
    // register keeps -step*negTwo 80-bit (step itself FSTPs rounded at 00469c69); FSUBR
    // [chan] 00469c70; one FSTP 00469c77.
    float s = -*step;  // 0x469c5b, shared by both directions
    *step = s;
    *chan = (long double)*chan - (long double)s * negTwo;
    return 1;
}
