// Rebuilt from strat.exe v1.00: fortress components - target queue, screen bounds and the
// behaviour-slot initialisers (Milestone 102, 0x00445110..0x0044dc90, 25 functions).
// Layouts: component.h. Every function was mapped from decomp/strat_all.asm; all are
// __thiscall (ECX = CFortressComponent*) unless noted, and each keeps the original RET n.
//
// Behaviour slots: a component has up to 6 behaviour slots (CComponentDef +0x140: [type, sub]
// byte pairs, +0x14c: 4 params each). 0x00449f50 points slotData (+0x1d4) at the slot's
// 0x40-byte block, sets curSlot (+0x3d8) and calls the type's initialiser from the table at
// 0x005477e8 as init(this, sub, params, net). An initialiser stores the slot's tick callback
// VA in behaviorTick[curSlot] (+0x1b4) and fills the data block. Most tick callbacks are
// code labels inside the original blocks (no function object) and keep running as the
// original: we store their original VAs unchanged. 0x00448500 and 0x0044a8b0 are both a
// tick callback and a function of this batch; they are rebuilt here, and every call to them
// (and to the other rebuilt functions) still goes through the original VA, so a
// STRAT_RE_DISABLE of one hook falls back to the original code consistently.
//
// Network: 0x0041f580 (thiscall: slot, kind, arg) configures the slot's net parameter,
// 0x0041f710 (cdecl, variadic: component, slot, values...) sets it, 0x0041fff0 (cdecl:
// component, slot, float*, float*) reads it on non-authority machines.
//
// Float notes: comparisons copy the x87 status-flag tests exactly. "TEST AH,0x41 / JNZ" skips
// unless x > k (so a NaN never clamps); "TEST AH,0x01" is true for x < k or unordered
// (written !(x >= k)); "TEST AH,0x40" is true for x == k or unordered (FpuEq).
#include <math.h>
#include <string.h>
#include "../core/re.h"
#include "../data/globals.h"
#include "strat.h"
#include "component.h"
#include "containers.h"
#include "mpsetup.h"   // CNetWorldSyncManager / CNetIdPool / CNetIdHash / CNetIdHashNode (I115)
#include "x87.h"       // x87_ftol for the two __ftol sites (0x0043f8eb / 0x00440155)
#include "shared_structs.h" // H2 (session 186): CPtrSet - one definition there

// Forward declarations for rebuilt component functions (M103)
long double __attribute__((thiscall)) CFortressComponent_EvaluateSensorInput(CFortressComponent *this_ptr, uint32_t nSensorType);
int __attribute__((thiscall)) CFortressComponent_StepAnimChannel(
    CFortressComponent *this_ptr,
    float *pChannelVal,
    int nChannelIdx,
    float fMin,
    float fMax,
    float *pVel,
    uint32_t nWrapMode);
void __attribute__((thiscall)) CFortressComponent_TickBehavior_LinearChannelRamp(CFortressComponent *this_ptr);
void __attribute__((thiscall)) CFortressComponent_ExecuteTriggerAction(CFortressComponent *this_ptr, uint32_t nActionType);
ld __attribute__((thiscall)) CFortressComponent_GetDistanceToNearestTerrainFeature(CFortressComponent *this_ptr);
void __attribute__((thiscall)) CFortressComponent_ApplyRadialTerrainEffect(
    CFortressComponent *this_ptr,
    float fUnusedRadius,
    float fRadius,
    float fStrength);

namespace {

typedef CFortressComponent Comp;

// ---- original functions (not rebuilt yet) ----
typedef void(__fastcall *MatMulFn)(float *dst, const float *a, const float *b);       // RET 4
typedef void(__fastcall *ProjectFn)(const float *mat, const float *v, int32_t *out,
                                    const void *viewport);                            // RET 8
typedef void(__thiscall *NetConfigFn)(Comp *self, int slot, int kind, int arg);       // RET 0xc
typedef void(__cdecl *NetSetFn)(Comp *self, int slot, ...);
// M143u (ledger F7): ONE macro name per original VA. Net_SetParamValue 0x0041f710 and
// Net_GetParamValue 0x0041fff0 are cdecl with a PER-SITE arg count (each caller does its
// own ADD ESP; callees RET 0 - the old per-arity Net_GetParam{1,3,4,5,6} and
// Net_SetParam{1} macros are merged into these two variadic ones: every pushed arg is one dword, so
// the call sites compile to identical PUSH sequences; double args already push qwords via
// the explicit (double) casts).
typedef void(__cdecl *NetGetFn)(Comp *self, int slot, ...);
typedef float(__thiscall *SensorFn)(Comp *self, int sensor);                          // RET 4
typedef void(__thiscall *StepAnimFn)(Comp *self, float *val, int ch, float lo, float hi,
                                     float *vel, int mode);                           // RET 0x18
typedef long double(__stdcall *Atan2Fn)(float a, float b);                            // RET 8, result in ST(0)
typedef float(__fastcall *FortDistFn)(CFortress *a, CFortress *b);
typedef void(__thiscall *SoundFn)(void *snd, int32_t cue, float x, float y, float z, int32_t net);
typedef int(__cdecl *RandFn)(void);
typedef void(__thiscall *ThisFn)(void *obj);
typedef void(__thiscall *EffectInitFn)(void *obj, int a, int b);                      // RET 8
typedef void(__thiscall *ToggleFn)(Comp *self, int sub, const BehaviorWord *p, int net);
typedef void(__thiscall *BehaviorInitFn)(Comp *self, int sub, const float *params, int net);
typedef void(__fastcall *DrawLineFn)(int x0, int y0, int x1, int y1, uint32_t color,
                                     const void *clip);                               // RET 0x10
typedef void(__fastcall *DrawSpriteFn)(int x, int y, const void *sprite, const void *clip,
                                       int flag);                                     // RET 0xc
typedef HRESULT(__stdcall *SurfLockFn)(void *surf, void *rect, void *desc, DWORD flags,
                                       HANDLE ev);
typedef HRESULT(__stdcall *SurfUnlockFn)(void *surf, void *ptr);

#define Mat4_Multiply       RE_FUNC(MatMulFn, 0x00427560)
#define CMatrix4x4_ProjectPointToScreen   RE_FUNC(ProjectFn, 0x004a6cd0)
#define Net_ConfigParam     RE_FUNC(NetConfigFn, 0x0041f580)
#define Net_SetParam        RE_FUNC(NetSetFn, 0x0041f710)
#define Net_GetParam        RE_FUNC(NetGetFn, 0x0041fff0)
#define Comp_EvaluateSensor ::CFortressComponent_EvaluateSensorInput
#define Comp_StepAnimChannel ::CFortressComponent_StepAnimChannel
#define Comp_TickLinearRamp ::CFortressComponent_TickBehavior_LinearChannelRamp
#define FastMath_Atan2           RE_FUNC(Atan2Fn, 0x004ad920)
#define CFortress_GetHorizontalDistanceTo       RE_FUNC(FortDistFn, 0x004af820)
#define SoundSetChannelPos         RE_FUNC(SoundFn, 0x005223c0)
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)
#define Stratosphere_FatalErrorBox      RE_FUNC(void(__cdecl *)(const char *, ...), 0x00425cb0)
#define App_Shutdown        RE_FUNC(void(__cdecl *)(void), 0x00425b00)
#define SWeaponImpactParams_Clear        RE_FUNC(ThisFn, 0x00403850)
#define SWeaponImpactParams_ClearOffset8    RE_FUNC(ThisFn, 0x00405950)
#define Proj_Destroy      RE_FUNC(ThisFn, 0x00466620)
#define Proj_InitFromArchetype         RE_FUNC(EffectInitFn, 0x00466a90)
#define CollisionUpdate      RE_FUNC(ThisFn, 0x0046b8f0)
// rebuilt here, called through the original VA (see header comment)
#define Comp_ToggleConsumer RE_FUNC(ToggleFn, 0x00448260)
#define Comp_TickSingleSensor RE_FUNC(ThisFn, 0x0044a8b0)

// ---- original globals: src/data/globals.h (D6). Conflict renames:
// g_BackBuffer -> g_BackBufferSurface_5fe234, g_CameraFortress -> g_pCameraController_5bde80,
// g_ViewRadius -> g_HorizonDist_5be624, g_ClipLeft/Right -> g_ClipLeft_5b6d50/g_ClipRight_5b6d58,
// g_SoundSystem -> g_SoundMgr_5b78c8, g_SoundHeight -> g_DefaultWeatherCamY_589a84,
// g_NoFloatstoneUse -> g_pGameModeState_5b78d0, g_EffectsGate -> g_NetSession_574644,
// g_EffectResult -> g_EffectResult_574cb8 (was g_574cb8 in projectile.h).

static const void *const kClipRect = (const void *)&g_ClipLeft_5b6d50; // clip RECT at 0x005b6d50 "L T R B"
static BehaviorInitFn *const kBehaviorInit =
    (BehaviorInitFn *)(uintptr_t)g_BehaviorInitTable_5477e8;

// tick callback VAs stored into behaviorTick[] (original code labels / functions)
#ifdef STRAT_STANDALONE
// M128-fix-4: enum values must be constant expressions, so the standalone build
// resolves each tick VA by name through RE_FUNC/rebuilt_callees.h instead. SetTick
// and *tick both take/stores uint32_t, hence the (uint32_t)(uintptr_t) form.
#define kTickCompass      ((uint32_t)(uintptr_t)&Comp_TickBehavior_Compass)
#define kTickOscillate    ((uint32_t)(uintptr_t)&Comp_TickBehavior_Oscillate)
#define kTickTwoParam     ((uint32_t)(uintptr_t)&Comp_TickBehavior_TwoParam)
#define kTickConsumer     ((uint32_t)(uintptr_t)RE_FUNC(void *, 0x00448500))
#define kTickStepSequence ((uint32_t)(uintptr_t)&Comp_TickBehavior_StepSequence)
#define kTickActuator     ((uint32_t)(uintptr_t)&Comp_TickBehavior_Actuator)
#define kTickDualSensor   ((uint32_t)(uintptr_t)&Comp_TickBehavior_DualSensor)
#define kTickSingleSensor ((uint32_t)(uintptr_t)RE_FUNC(void *, 0x0044a8b0))
#define kTickThreeAxis    ((uint32_t)(uintptr_t)&Comp_TickBehavior_ThreeAxis)
#define kTickTwoChannel   ((uint32_t)(uintptr_t)&Comp_TickBehavior_TwoChannel)
#define kTickPerimeter    ((uint32_t)(uintptr_t)&Comp_TickBehavior_Perimeter)
#define kTickCyclic       ((uint32_t)(uintptr_t)&Comp_TickBehavior_Cyclic)
#define kTickPeriodic     ((uint32_t)(uintptr_t)&Comp_TickBehavior_Periodic)
#define kTickDualSequence ((uint32_t)(uintptr_t)&Comp_TickBehavior_DualSequence)
#define kTickTimedPulse   ((uint32_t)(uintptr_t)&Comp_TickBehavior_TimedPulse)
#define kTickProximity    ((uint32_t)(uintptr_t)&Comp_TickBehavior_Proximity)
#define kTickLinearRamp   ((uint32_t)(uintptr_t)RE_FUNC(void *, 0x0044dd10))
#define kTickChannelRelay ((uint32_t)(uintptr_t)&Comp_TickBehavior_ChannelRelay)
#define kTickMuzzleFlash  ((uint32_t)(uintptr_t)&Comp_TickBehavior_MuzzleFlash)
#define kTickType15       ((uint32_t)(uintptr_t)&Comp_TickBehavior_Type15)
#define kTickWeaponShot   ((uint32_t)(uintptr_t)&Comp_TickBehavior_WeaponShot)
#define kTickArtilleryBurst ((uint32_t)(uintptr_t)&Comp_TickBehavior_ArtilleryBurst)
#define kTickVelocityDamp   ((uint32_t)(uintptr_t)&Comp_TickBehavior_VelocityDamp)
#define kTickSlotToggle     ((uint32_t)(uintptr_t)&Comp_TickBehavior_SlotToggle)
#define kTickOscillateSpawn ((uint32_t)(uintptr_t)&Comp_TickBehavior_OscillateSpawn)
#define kTickChannelTorque  ((uint32_t)(uintptr_t)&Comp_TickBehavior_ChannelTorque)
#define kTickShield         ((uint32_t)(uintptr_t)&Comp_TickBehavior_Shield)
#define kTickRepairBeam     ((uint32_t)(uintptr_t)&Comp_TickBehavior_RepairBeam)
#define kTickRotaryGun      ((uint32_t)(uintptr_t)&Comp_TickBehavior_RotaryGun)
#define kTickChannelTorque2 ((uint32_t)(uintptr_t)&Comp_TickBehavior_ChannelTorque2)
#define kTickType10         ((uint32_t)(uintptr_t)&Comp_TickBehavior_Type10)
#define kTickType8          ((uint32_t)(uintptr_t)&Comp_TickBehavior_Type8)
#define kTickRingSpawn      ((uint32_t)(uintptr_t)&Comp_TickBehavior_RingSpawn)
#define kTickMuzzleLead     ((uint32_t)(uintptr_t)&Comp_TickBehavior_MuzzleLead)
#define kTickType14         ((uint32_t)(uintptr_t)&Comp_TickBehavior_Type14)
#define kTickPulseChannel   ((uint32_t)(uintptr_t)&Comp_TickBehavior_PulseChannel)
// M128-fix-10: forward declarations of the 14 LAB_ tick handlers rebuilt in the
// STRAT_STANDALONE block at the end of this file; each kTick* macro switches to the
// "&Comp_TickBehavior_..." form as its body is written (the RE_FUNC lines still
// holding raw VAs are the M127d bucket). All __thiscall(Comp *self), plain RET
// unless a body notes otherwise.
extern "C" {
void __thiscall Comp_TickBehavior_Compass(Comp *self);      // 0x00446860
void __thiscall Comp_TickBehavior_Oscillate(Comp *self);    // 0x00446c10
void __thiscall Comp_TickBehavior_TwoParam(Comp *self);     // 0x00446fa0
void __thiscall Comp_TickBehavior_StepSequence(Comp *self); // 0x00448ef0
void __thiscall Comp_TickBehavior_Actuator(Comp *self);     // 0x00449900
void __thiscall Comp_TickBehavior_DualSensor(Comp *self);   // 0x0044a540
void __thiscall Comp_TickBehavior_ThreeAxis(Comp *self);    // 0x0044aaf0
void __thiscall Comp_TickBehavior_TwoChannel(Comp *self);   // 0x0044ad10
void __thiscall Comp_TickBehavior_Perimeter(Comp *self);    // 0x0044ba10
void __thiscall Comp_TickBehavior_Cyclic(Comp *self);       // 0x0044c5e0
void __thiscall Comp_TickBehavior_Periodic(Comp *self);     // 0x0044ca90
void __thiscall Comp_TickBehavior_DualSequence(Comp *self); // 0x0044d080
void __thiscall Comp_TickBehavior_TimedPulse(Comp *self);   // 0x0044d330
void __thiscall Comp_TickBehavior_Proximity(Comp *self);    // 0x0044dac0
void __thiscall Comp_TickBehavior_ChannelRelay(Comp *self); // 0x0044ac10 (M142l-2)
void __thiscall Comp_TickBehavior_MuzzleFlash(Comp *self);  // 0x00449780 (M142l-2)
void __thiscall Comp_TickBehavior_Type15(Comp *self);       // 0x0044da30 (M142l-2)
void __thiscall Comp_TickBehavior_WeaponShot(Comp *self);   // 0x00449b30 (M142l-2)
void __thiscall Comp_TickBehavior_ArtilleryBurst(Comp *self); // 0x004481a0 (M142l-2)
void __thiscall Comp_TickBehavior_VelocityDamp(Comp *self);   // 0x00447ce0 (M142l-2)
void __thiscall Comp_TickBehavior_SlotToggle(Comp *self);     // 0x00447f70 (M142l-2)
void __thiscall Comp_TickBehavior_OscillateSpawn(Comp *self); // 0x00448720 (M142l-2)
void __thiscall Comp_TickBehavior_ChannelTorque(Comp *self);  // 0x004477e0 (M142l-2)
void __thiscall Comp_TickBehavior_ChannelTorque2(Comp *self); // 0x00447ab0 (M142l-2)
void __thiscall Comp_TickBehavior_Shield(Comp *self);          // 0x0044b2e0 (M142l-2)
void __thiscall Comp_TickBehavior_RepairBeam(Comp *self);      // 0x00445ae0 (M142l-2)
void __thiscall Comp_TickBehavior_RotaryGun(Comp *self);       // 0x004494b0 (M142l-2)
void __thiscall Comp_TickBehavior_Type10(Comp *self);          // 0x0044c770 (M142l-2)
void __thiscall Comp_TickBehavior_Type8(Comp *self);           // 0x0044c180 (M142l-2)
void __thiscall Comp_TickBehavior_RingSpawn(Comp *self);       // 0x004472d0 (M142l-2)
void __thiscall Comp_TickBehavior_MuzzleLead(Comp *self);      // 0x004488a0 (M142l-2)
void __thiscall Comp_TickBehavior_Type14(Comp *self);          // 0x0044d410 (M142l-2)
void __thiscall Comp_TickBehavior_PulseChannel(Comp *self);    // 0x00445f90 (M142l-2)
}
#else
enum : uint32_t {
    kTickCompass = 0x00446860,
    kTickOscillate = 0x00446c10,
    kTickTwoParam = 0x00446fa0,
    kTickConsumer = 0x00448500,
    kTickStepSequence = 0x00448ef0,
    kTickActuator = 0x00449900,
    kTickDualSensor = 0x0044a540,
    kTickSingleSensor = 0x0044a8b0,
    kTickThreeAxis = 0x0044aaf0,
    kTickTwoChannel = 0x0044ad10,
    kTickPerimeter = 0x0044ba10,
    kTickCyclic = 0x0044c5e0,
    kTickPeriodic = 0x0044ca90,
    kTickDualSequence = 0x0044d080,
    kTickTimedPulse = 0x0044d330,
    kTickProximity = 0x0044dac0,
    kTickLinearRamp = 0x0044dd10,
    kTickChannelRelay = 0x0044ac10,
    kTickMuzzleFlash = 0x00449780,
    kTickType15 = 0x0044da30,
    kTickWeaponShot = 0x00449b30,
    kTickArtilleryBurst = 0x004481a0,
    kTickVelocityDamp = 0x00447ce0,
    kTickSlotToggle = 0x00447f70,
    kTickOscillateSpawn = 0x00448720,
    kTickChannelTorque = 0x004477e0,
    kTickChannelTorque2 = 0x00447ab0,
    kTickShield = 0x0044b2e0,
    kTickRepairBeam = 0x00445ae0,
    kTickRotaryGun = 0x004494b0,
    kTickType10 = 0x0044c770,
    kTickType8 = 0x0044c180,
    kTickRingSpawn = 0x004472d0,
    kTickMuzzleLead = 0x004488a0,
    kTickType14 = 0x0044d410,
    kTickPulseChannel = 0x00445f90,
};
#endif

static const float kPi = 0x1.921fb6p+1f;   // 0x0053bf50 / 0x0053bfd8 (0x40490fdb)

inline bool FpuEq(float a, float b)
{
    return !(a < b) && !(a > b);
}

// model hierarchy +0x0a: unaligned float scale (read fresh each time, like the original)
inline float ModelScale(const Comp *self)
{
    float f;
    memcpy(&f, self->model + 0x0a, 4);
    return f;
}
inline uint32_t ModelScaleRaw(const Comp *self)
{
    uint32_t u;
    memcpy(&u, self->model + 0x0a, 4);
    return u;
}

inline float TableF(const uint8_t *t, int off)
{
    float f;
    memcpy(&f, t + off, 4);
    return f;
}

// raw dword copies of animation channels (MOV, not FLD/FSTP, in the original)
inline uint32_t ChanGet(const Comp *self, int ch)
{
    uint32_t u;
    memcpy(&u, &self->animChannel[ch], 4);
    return u;
}
inline void ChanSet(Comp *self, int ch, uint32_t u)
{
    memcpy(&self->animChannel[ch], &u, 4);
}

inline void SetTick(Comp *self, uint32_t va)
{
    self->behaviorTick[self->curSlot] = va;
}

// clamp used by most initialisers: FCOMP qword 1.0 (0x0053bff0), store 1.0f if above
inline void ClampToOne(BehaviorWord &w)
{
    if ((double)w.f > 1.0)
        w.u = 0x3f800000;
}

} // namespace

// ============================================================================
// Target queue
// ============================================================================

// 0x00445110 (73 B, RET 4): remove a component from the 8-slot target queue (+0x160).
void __thiscall Comp_RemoveFromTargetQueue(Comp *self, Comp *target)
{
    Comp_QueueRemove((void **)self->targetQueue, target);
}
RE_REPLACE_SIG(0x00445110, Comp_RemoveFromTargetQueue, "component", "538b5c2408");

// 0x00445160 (37 B, RET 4): push a target at the front of the queue, dropping entry 7.
void __thiscall Comp_PushTargetQueueFront(Comp *self, Comp *target)
{
    Comp_QueuePushFront((void **)self->targetQueue, target);
}
RE_REPLACE_SIG(0x00445160, Comp_PushTargetQueueFront, "component", "568d817c01");

// ============================================================================
// Screen position / bounds
// ============================================================================

// 0x00445190 (157 B, RET): project the def centre (+0x74) to screen (+0x510) once per frame.
void __thiscall Comp_UpdateScreenPos(Comp *self)
{
    if (self->screenPosValid != 0)
        return;
    if (self->aimMatrixValid == 0) {
        Mat4_Multiply(self->matWorld, self->matLocal, self->parentMatrix);
        Mat4_Multiply(self->matScreen, self->matWorld, (const float *)g_ViewProjMatrix);
        self->aimMatrixValid = 1;
    }
    float v[3];
    memcpy(v, self->def->centre, sizeof v);
    CMatrix4x4_ProjectPointToScreen(self->matScreen, v, self->screenPos, g_ViewportParams);
    self->screenPosValid = 1;
}
RE_REPLACE_SIG(0x00445190, Comp_UpdateScreenPos, "component", "83ec0c568b");

// 0x00445230 (1613 B, RET 8): screen bounding rect {x0,y0,x1,y1} of the component's centre
// and hex-footprint corners, padded by the projected radius and grown to >= 14x14 px.
// *pSize receives min(h, w). Returns 0 when the camera fortress is missing or out of view
// range, or any projected point has z < 0. With the debug overlay on (0x574a60/0x5b75d8)
// it locks back and z buffer around the work and draws axes, corner sprites and lines.
// Kept as in the original: the early returns after the locks skip the Unlock calls.
int __thiscall Comp_ComputeScreenBounds(Comp *self, int32_t *rect, int32_t *pSize)
{
    if (g_DebugDraw != 0 && g_DebugDrawReady != 0) {
        g_LockDescSize = 0x6c;
        void **surf = (void **)g_BackBufferSurface_5fe234;
        HRESULT hr = ((SurfLockFn)((void **)*surf)[0x64 / 4])(surf, 0, (void *)&g_LockDescSize, 1, 0);
        if (hr != 0) {
            Stratosphere_FatalErrorBox(kStrLockBackBufferFailed, DD_ErrorString(hr)); // "Lock back buffer failed.\n%s"
            App_Shutdown();
            return 0;
        }
        g_BackBufferBits = g_LockDescSurface;
        surf = g_ZBuffer;
        hr = ((SurfLockFn)((void **)*surf)[0x64 / 4])(surf, 0, (void *)&g_LockDescSize, 1, 0);
        if (hr != 0) {
            Stratosphere_FatalErrorBox(kStrLockZBufferFailed, DD_ErrorString(hr)); // "Lock z buffer failed.\n%s"
            App_Shutdown();
            return 0;
        }
        g_ZBufferBits = g_LockDescSurface;
    }

    // 0x00445302..21: TWO-level global: EAX = [0x005bde80] is the CCameraController,
    // ECX = [EAX] is its targetFortress (+0x00); that is NULL-checked, never EAX
    // (the controller slot is always live, like explore.cpp 0x004a4e40).
    CFortress *cam = ((CCameraController *)g_pCameraController_5bde80)->targetFortress;
    if (cam == 0)
        return 0;
    CFortress *fort = self->fortress;
    if (fort == 0)
        return 0;
    if (cam != fort) {   // 0x0044531f CMP ECX,EAX; JZ 0x00445372 skips the horizon check
        long double dx = (long double)cam->posX - fort->posX;
        long double dz = (long double)cam->posZ - fort->posZ;
        volatile float dxF32 = (float)dx;               // 00445345 FST [ESP+0x10]
        volatile float dzF32 = (float)dz;               // 0044534b FST [ESP+0x20]
        long double r = g_HorizonDist_5be624;
        long double distSq = dx * (long double)dxF32 + dz * (long double)dzF32; // 00445351..61
        if (x87_c0(r * r, distSq))                      // 00445363..6c FCOMPP; TEST AH,1; JNZ 0
            return 0;
    }

    float mWorld[16], mScreen[16];
    Mat4_Multiply(mWorld, self->localMatrix, self->parentMatrix);
    Mat4_Multiply(mScreen, mWorld, (const float *)g_ViewProjMatrix);

    float v[3];
    int32_t org[3];   // line origin: axes origin, later the projected centre
    if (g_DebugDraw != 0 && g_DebugDrawReady != 0 && (self->selectionFlags & 1) != 0) {
        int32_t ax[3], ay[3], az[3];
        v[0] = 0.0f; v[1] = 0.0f; v[2] = 0.0f;
        CMatrix4x4_ProjectPointToScreen(mScreen, v, org, g_ViewportB_5b71d8);
        v[0] = 10.0f;
        CMatrix4x4_ProjectPointToScreen(mScreen, v, ax, g_ViewportB_5b71d8);
        v[0] = 0.0f; v[1] = 10.0f;
        CMatrix4x4_ProjectPointToScreen(mScreen, v, ay, g_ViewportB_5b71d8);
        v[1] = 0.0f; v[2] = 10.0f;
        CMatrix4x4_ProjectPointToScreen(mScreen, v, az, g_ViewportB_5b71d8);
        if (org[2] > 0) {
            // the colour byte is loaded into AL of the just-tested z; the upper bytes ride along
            if (ax[2] > 0)
                g_DrawLine(org[0], org[1], ax[0], ax[1],
                           ((uint32_t)ax[2] & 0xffffff00u) | g_uColor4_576959, kClipRect);
            if (ay[2] > 0)
                g_DrawLine(org[0], org[1], ay[0], ay[1],
                           ((uint32_t)ay[2] & 0xffffff00u) | g_uColor8_576961, kClipRect);
            if (az[2] > 0)
                g_DrawLine(org[0], org[1], az[0], az[1],
                           ((uint32_t)az[2] & 0xffffff00u) | g_uColor6_57695d, kClipRect);
        }
    }

    *pSize = 0;
    CComponentDef *def = self->def;
    v[0] = def->centre[0];
    v[1] = def->centre[1];
    v[2] = def->centre[2];
    int32_t c[3];
    CMatrix4x4_ProjectPointToScreen(mScreen, v, c, g_ViewportB_5b71d8);
    int32_t halfW = (g_ClipRight_5b6d58 - g_ClipLeft_5b6d50) / 2;
    *pSize = Comp_Ftol(((long double)halfW * self->def->radius * 0x1.47ae14p-5f) /
                       (((long double)v[0] * mScreen[3] + (long double)v[1] * mScreen[7]
                         + (long double)v[2] * mScreen[11]) + mScreen[15]));
    if (c[2] < 0)
        return 0;
    rect[3] = c[1];
    rect[1] = c[1];
    rect[2] = c[0];
    rect[0] = c[0];
    org[0] = c[0];
    org[1] = c[1];
    int count = 1;
    if (g_DebugDraw != 0 && g_DebugDrawReady != 0)
        g_DrawSprite(c[0], c[1], g_SpriteBase + 0x47c, kClipRect, 1);

    int spriteOff = 0x498;
    for (int k = 0; k < 4; ++k) {
        if (self->def->cornerMask[k] != 0) {
            for (int b = 0; b <= 7; ++b) {
                if (b != 0 && (self->def->cornerMask[k] & (uint32_t)b) != (uint32_t)b)
                    continue;
                def = self->def;
                if (b & 1)
                    v[0] = def->centre[0] - def->cornerOffset[k][0];
                else
                    v[0] = def->centre[0] + def->cornerOffset[k][0];
                if (b & 2)
                    v[1] = 0.0f;
                else
                    v[1] = def->cornerOffset[k][1] + def->centre[1];
                if (b & 4)
                    v[2] = def->centre[2] - def->cornerOffset[k][2];
                else
                    v[2] = def->centre[2] + def->cornerOffset[k][2];
                CMatrix4x4_ProjectPointToScreen(mScreen, v, c, g_ViewportB_5b71d8);
                if (c[2] < 0)
                    return 0;
                if (count != 0) {
                    rect[1] = (rect[1] < c[1]) ? rect[1] : c[1];
                    rect[3] = (rect[3] > c[1]) ? rect[3] : c[1];
                    rect[0] = (rect[0] < c[0]) ? rect[0] : c[0];
                    rect[2] = (rect[2] > c[0]) ? rect[2] : c[0];
                } else {
                    rect[3] = c[1];
                    rect[1] = c[1];
                    rect[2] = c[0];
                    rect[0] = c[0];
                }
                ++count;
                if (g_DebugDraw != 0 && g_DebugDrawReady != 0 && (self->selectionFlags & 1) != 0 &&
                    b == 0) {
                    g_DrawSprite(c[0], c[1], g_SpriteBase + spriteOff, kClipRect, 1);
                    // CL = colour; the upper ECX bytes are whatever the sprite call left
                    g_DrawLine(org[0], org[1], c[0], c[1], g_uColor5_57695f, kClipRect);
                }
            }
        }
        spriteOff += 0x1c;
    }

    if (*pSize != 0) {
        int32_t y0 = rect[1], y1 = rect[3], x0 = rect[0];
        rect[1] = y0 - *pSize;
        y1 += *pSize;
        int32_t x1 = rect[2];
        rect[3] = y1;
        rect[0] = x0 - *pSize;
        rect[2] = x1 + *pSize;
    }
    *pSize = Comp_EnforceMinBox(rect);

    if (g_DebugDraw != 0 && g_DebugDrawReady != 0) {
        void **zb = g_ZBuffer;
        ((SurfUnlockFn)((void **)*zb)[0x80 / 4])(zb, 0);
        void **bb = (void **)g_BackBufferSurface_5fe234;
        ((SurfUnlockFn)((void **)*bb)[0x80 / 4])(bb, 0);
    }
    return 1;
}
RE_REPLACE_SIG(0x00445230, Comp_ComputeScreenBounds, "component", "81ecd80000");

// ============================================================================
// Behaviour initialisers (init(this, sub, params, net), RET 0xc unless noted)
// ============================================================================

// 0x004466e0 (381 B): compass - turn sub-object channel 2 towards the fortress at
// fortress+0x1c38. data: [0] distance, [1] bearing - heading, [2..5] p1, 1-p1, p2, 1-p2
// each * p3, [6] p0, [7] channel (2), [8] model scale, [9] 1 - scale.
void __thiscall Comp_InitBehavior_Compass(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    if (net == 0) {
        SetTick(self, kTickCompass);
        CFortress *target = self->fortress->primaryFortress;
        float dist = CFortress_GetHorizontalDistanceTo(self->fortress, target);
        BehaviorWord *d = self->slotData;
        d[0].f = dist;
        float dz = target->posZ - self->fortress->posZ;
        float dx = target->posX - self->fortress->posX;
        long double bearing = FastMath_Atan2(dx, dz);   // 00446743 RET 8 leaves 80-bit ST(0)
        self->slotData[1].f = (float)(bearing - self->fortress->heading);
        d = self->slotData;
        d[6].u = p[0].u;
        d[2].u = p[1].u;
        // 00446786 FSUB [chan+8]; 00446789 FSTP [chan+0xc]: the 1-p1 value is stored
        // rounded and 004467c2 FMUL [chan+0xc] reads the ROUNDED slot back. GCC folded
        // both steps into one 80-bit product, so keep the float32 rounding in a volatile
        // slot (x87 rule K4, M140i-1). Same for 1-p2 at 004467a4/a7 read at 004467e0.
        volatile float oneMinusP1 = 1.0f - d[2].f;   // 00446786-89
        d[3].f = oneMinusP1;
        d[4].u = p[2].u;
        volatile float oneMinusP2 = 1.0f - d[4].f;   // 004467a4-a7
        d[5].f = oneMinusP2;
        d[2].f = p[3].f * d[2].f;                    // 004467b3 FMUL [chan+8]
        d[3].f = p[3].f * oneMinusP1;                // 004467c2 FMUL [chan+0xc] (round trip)
        d[4].f = p[3].f * d[4].f;                    // 004467d1 FMUL [chan+0x10]
        d[5].f = p[3].f * oneMinusP2;                // 004467e0 FMUL [chan+0x14] (round trip)
        d[7].i = 2;
        d[8].u = ModelScaleRaw(self);
        d[9].f = 1.0f - ModelScale(self);
        self->animChannel[d[7].i] = 1.0f;
    } else {
        Net_ConfigParam(self, self->curSlot, 6, 1);
    }
    Net_SetParam(self, self->curSlot, 1);
}
RE_REPLACE_SIG(0x004466e0, Comp_InitBehavior_Compass, "component", "538b5c2410");

// 0x00446af0 (285 B): oscillator. data: [0] 0, [1] period p0, [2] 1/p0, [3] 2pi/p0,
// [4] scale*5, [5] scale, [6] scale*5, [7] scale, [8] p1, [9] p2, [10] shot energy (+0x598).
void __thiscall Comp_InitBehavior_Oscillate(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    if (net == 0) {
        SetTick(self, kTickOscillate);
        self->stateFlags &= ~1u;
    }
    BehaviorWord *d = self->slotData;
    d[1].u = p[0].u;
    d[8].u = p[1].u;
    d[9].u = p[2].u;
    memcpy(&d[10].u, &self->shotEnergy, 4);
    d[0].i = 0;
    d[2].f = 1.0f / d[1].f;
    d[3].f = (float)(((long double)kPi + kPi) / d[1].f);
    d[4].f = ModelScale(self) * 5.0f;
    d[5].u = ModelScaleRaw(self);
    d[6].f = ModelScale(self) * 5.0f;
    d[7].u = ModelScaleRaw(self);
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 0, 1);
    Net_SetParam(self, self->curSlot, 1.0, 0, 0);
}
RE_REPLACE_SIG(0x00446af0, Comp_InitBehavior_Oscillate, "component", "568bf18b4c");

// 0x00446f20 (114 B): two-parameter behaviour (tick 0x446fa0). data: [0] p0, [1] p1.
void __thiscall Comp_InitBehavior_TwoParam(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    if (net == 0) {
        SetTick(self, kTickTwoParam);
        self->stateFlags &= ~1u;
    }
    self->slotData[0].u = p[0].u;
    self->slotData[1].u = p[1].u;
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);
    Net_SetParam(self, self->curSlot, 1);
}
RE_REPLACE_SIG(0x00446f20, Comp_InitBehavior_TwoParam, "component", "568bf18b4c");

// 0x00448260 (658 B): toggle the consumer behaviour (tick 0x448500). Running -> stop:
// clear the tick, restore channel(s) to data[1]; sub 0 also clears specialFlags bit 1.
// Idle -> start: tick (unless net), data[0..3] = p, [4] 0, [5] sub, stateFlags |= 1, then
// sub 0: specialFlags |= 2 (authority), [0..3] = 1, 0, 1000, 1;  sub 1: same plus [4] = 3.
// [1..3] are then scaled by the model scale and clamped to 1.0.
void __thiscall Comp_ToggleBehavior_Consumer(Comp *self, int sub, const BehaviorWord *p, int net)
{
    uint32_t *tick = &self->behaviorTick[self->curSlot];
    if (*tick != 0) {
        *tick = 0;
        BehaviorWord *d = self->slotData;
        int32_t kind = d[5].i;
        if (kind == 0) {
            if (self->isAuthority != 0)
                self->specialFlags &= ~2u;
            int ch = Comp_Ftol(d[0].f);
            ChanSet(self, ch, d[1].u);
        } else if (kind == 1) {
            int ch = Comp_Ftol(d[0].f);
            ChanSet(self, ch, d[1].u);
            d = self->slotData;
            ch = Comp_Ftol(d[4].f);
            ChanSet(self, ch, d[1].u);
        }
        return;
    }
    if (net == 0)
        *tick = kTickConsumer;
    BehaviorWord *d = self->slotData;
    d[0].u = p[0].u;
    d[1].u = p[1].u;
    d[2].u = p[2].u;
    d[3].u = p[3].u;
    d[4].i = 0;
    d[5].i = sub;
    self->stateFlags |= 1u;
    int32_t kind = self->slotData[5].i;
    if (kind == 0) {
        if (self->isAuthority != 0)
            self->specialFlags |= 2u;
    } else if (kind != 1) {
        return;
    }
    d = self->slotData;
    d[0].u = 0x3f800000;   // 1.0f
    d[1].i = 0;
    d[2].u = 0x447a0000;   // 1000.0f
    d[3].u = 0x3f800000;
    if (kind == 1)
        d[4].u = 0x40400000;   // 3.0f
    d = self->slotData;
    d[1].f = ModelScale(self) * d[1].f;
    if (d[1].f > 1.0f)
        d[1].u = 0x3f800000;
    d[2].f = ModelScale(self) * d[2].f;
    if (d[2].f > 1.0f)
        d[2].u = 0x3f800000;
    d[3].f = ModelScale(self) * d[3].f;
    if (d[3].f > 1.0f)
        d[3].u = 0x3f800000;
}
RE_REPLACE_SIG(0x00448260, Comp_ToggleBehavior_Consumer, "component", "568bf133d2");

// 0x00448500 (311 B, RET, tick callback): consumer tick. sub 0 (authority only): every
// 50 ticks burn 1.0 floatstone (fortress+0x1d70) unless 0x5b78d0 is set; then step the
// channel. sub 1: step channel data[0], mirror it to channel data[4], drain +0x57c from the
// energy (+0x558) and toggle off when the energy is <= 0.
void __thiscall Comp_TickBehavior_Consumer(Comp *self)
{
    BehaviorWord *d = self->slotData;
    int32_t kind = d[5].i;
    if (kind == 1) {
        int ch = Comp_Ftol(d[0].f);
        Comp_StepAnimChannel(self, &self->animChannel[ch], ch, d[1].f, d[2].f, &d[3].f, 1);
        d = self->slotData;
        int src = Comp_Ftol(d[0].f);
        int dst = Comp_Ftol(d[4].f);
        ChanSet(self, dst, ChanGet(self, src));
        // 0x00448568 FLD [ESI+0x558], 6e FSUB [ESI+0x57c], 74 FST [ESI+0x558]:
        // the store rounds, the 80-bit difference stays in ST0 for the FCOMP
        // 0.0f at 0x0044857a (JZ -> RET only when strictly > 0; <= or NaN falls
        // through), so the compare must see the unrounded value.
        long double e = (long double)self->energy - (long double)self->abilityDrain;
        self->energy = (float)e;
        if (e > 0.0f)
            return;
        self->energy = 0.0f;
        Comp_ToggleConsumer(self, self->slotData[5].i, 0, 0);
        return;
    }
    if (kind != 0)
        return;
    if (self->isAuthority != 0) {
        // 142-fix-2: 004485b8 FLD dword [d+0x10], 004485bb FSUB dword [0x0053bf70]
        // (1.0f), 004485c1 FSTP dword [d+0x10]: the subtract happens at 80-bit and
        // the ONLY rounding is the final store. The float-typed expression under
        // -ffloat-store double-rounds when d[4].f is an odd integer >= 2^24
        // (16777217.0f-1 -> 16777216.0f instead of 16777218.0f), which flips the
        // 004485ca gate and the 00448608 __ftol(d[0].f) channel index (lane case 0,
        // +0xe0). The reload at 004485ca reads the stored dword on both engines.
        d[4].f = (float)((long double)d[4].f - 1.0f);
        if (!(self->slotData[4].f > 0.0f)) {
            if (g_pGameModeState_5b78d0 == 0)
                self->fortress->floatstone = self->fortress->floatstone - 1.0f;
            self->slotData[4].u = 0x42480000;   // 50.0f
        }
    }
    d = self->slotData;
    int ch = Comp_Ftol(d[0].f);
    Comp_StepAnimChannel(self, &self->animChannel[ch], ch, d[1].f, d[2].f, &d[3].f, 1);
}
RE_REPLACE_SIG(0x00448500, Comp_TickBehavior_Consumer, "component", "53568bf157");

// 0x00448df0 (242 B): step sequence. net == 0: tick 0x448ef0, data[7] = 1. Otherwise:
// stepCounter (+0x524) = 0, [5] = (int)p0, [1] = min(scale*p1, 1), [2] p2, [3] p3, [6] 1,
// [8] 0. Always [4] = 4 (net kind 4, arg data[4]).
void __thiscall Comp_InitBehavior_StepSequence(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    if (net == 0) {
        SetTick(self, kTickStepSequence);
        self->slotData[7].i = 1;
    } else {
        self->stepCounter = 0;
        self->slotData[5].i = Comp_Ftol(p[0].f);
        BehaviorWord *d = self->slotData;
        d[1].f = ModelScale(self) * p[1].f;
        volatile float d1f = d[1].f;                    // 00448e4f FSTP [ECX+0x4]; 00448e58 FLD [ECX+0x4]
        if (d1f > 1.0f)
            self->slotData[1].u = 0x3f800000;
        self->slotData[2].u = p[2].u;
        self->slotData[3].u = p[3].u;
        self->slotData[6].i = 1;
        self->slotData[8].i = 0;
    }
    self->slotData[4].i = 4;
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 4, self->slotData[4].i);
    Net_SetParam(self, self->curSlot);
}
RE_REPLACE_SIG(0x00448df0, Comp_InitBehavior_StepSequence, "component", "538b5c2410");

// 0x004497e0 (276 B): deployable actuator. net == 0: tick 0x449900, stateFlags &= ~1 and on
// the authority play cue 0x4c (sub 0) / 0x5a (sub 1) at the fortress. data: [0] p0,
// [1] (int)p1, [2] p2*scale, [3] sub, [4] -(p3*scale).
void __thiscall Comp_InitBehavior_Actuator(Comp *self, int sub, const BehaviorWord *p, int net)
{
    if (net == 0) {
        SetTick(self, kTickActuator);
        self->stateFlags &= ~1u;
        if (self->isAuthority != 0) {
            int cue = (sub == 0) ? 0x4c : (sub == 1) ? 0x5a : 0;
            if (cue != 0) {
                CFortress *f = self->fortress;
                SoundSetChannelPos(g_SoundMgr_5b78c8, cue, f->posX, g_DefaultWeatherCamY_589a84, f->posZ, 0);
            }
        }
    }
    self->slotData[0].u = p[0].u;
    self->slotData[1].i = Comp_Ftol(p[1].f);
    self->slotData[2].f = p[2].f * ModelScale(self);
    self->slotData[4].f = -(p[3].f * ModelScale(self));
    self->slotData[3].i = sub;
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);
    Net_SetParam(self, self->curSlot, 1);
}
RE_REPLACE_SIG(0x004497e0, Comp_InitBehavior_Actuator, "component", "538b5c2408");

// 0x00449be0 (454 B, RET 0x14): build a temporary projectile/effect object on the stack
// (0x22c bytes; the original inlines its constructor), run its archetype init (0x466a90)
// and collision pass (0x46b8f0) from pos, copy the resulting position to outPos and destroy
// it. Returns the global 0x574cb8 read before the destructor (0 when 0x574644 is set and
// the fortress exists but is inactive). Bytes the inlined constructor does not set are
// uninitialised stack in the original as well.
int __thiscall Comp_SpawnAttachedEffect(Comp *self, int type, const float *pos, int arg3,
                                        int arg4, float *outPos)
{
    uint32_t objWords[0x22c / 4];
    uint8_t *obj = (uint8_t *)objWords;
#define OBJ32(off) (objWords[(off) / 4])
    OBJ32(0x0c) = 0;
    OBJ32(0x08) = 0;
    OBJ32(0x04) = 0;
    OBJ32(0x00) = 0;
    SWeaponImpactParams_Clear(obj + 0x10);
    OBJ32(0xa0) = 0;
    OBJ32(0xe8) = 0;
    OBJ32(0xf0) = 0;
    OBJ32(0xf4) = 0;
    OBJ32(0xec) = 0;
    OBJ32(0xf8) = 0xffffffffu;
    OBJ32(0xfc) = 0;
    OBJ32(0x100) = 0;
    OBJ32(0x104) = 0;
    OBJ32(0x108) = 0;
    OBJ32(0x1e0) = 0;
    OBJ32(0x1e4) = 0;
    OBJ32(0x1e8) = 0;
    OBJ32(0x1f8) = 0;
    OBJ32(0x1fc) = 0;
    OBJ32(0x200) = 0;
    OBJ32(0x208) = 0;
    OBJ32(0x20c) = 0;
    OBJ32(0x210) = 0;
    SWeaponImpactParams_ClearOffset8(obj + 0x21c);
    if (g_NetSession_574644 != 0 && self->fortress != 0 && self->fortress->isActive == 0) {
        Proj_Destroy(obj);
        return 0;
    }
    Proj_InitFromArchetype(obj, arg3, type);
    obj[0x10c] = self->ownerPlayer;
    OBJ32(0x1bc) = (uint32_t)arg4;
    memcpy(obj + 0x16c, pos, 12);
    OBJ32(0x130) = 1;
    OBJ32(0x134) = (uint32_t)(uintptr_t)self;
    OBJ32(0x114) = (uint32_t)(uintptr_t)self->fortress;
    OBJ32(0x110) = (uint32_t)(uintptr_t)self->ownerFortress;
    OBJ32(0x214) = 1;
    OBJ32(0x218) = 0;
    CollisionUpdate(obj);
    memcpy(outPos, obj + 0x16c, 12);
    int result = g_EffectResult_574cb8;
    Proj_Destroy(obj);
    return result;
#undef OBJ32
}
RE_REPLACE_SIG(0x00449be0, Comp_SpawnAttachedEffect, "component", "81ec2c0200");

// 0x00449f50 (433 B, RET 4): run the initialiser of each of the 6 behaviour slots whose
// type byte (def+0x140+2i) is non-zero, via the table at 0x005477e8.
void __thiscall Comp_InitAllBehaviorSlots(Comp *self, int net)
{
    for (int i = 0; i < 6; ++i) {
        CComponentDef *def = self->def;
        if (def->slotDesc[i][0] != 0) {
            self->curSlot = i;
            self->slotData = (BehaviorWord *)self->slotBlock[i];
            kBehaviorInit[def->slotDesc[i][0]](self, def->slotDesc[i][1], def->slotParams[i], net);
        }
    }
}
RE_REPLACE_SIG(0x00449f50, Comp_InitAllBehaviorSlots, "component", "568bf1578b");

// 0x0044a190 (746 B): animation driven by two sensors, preset = 28-byte entry at 0x00547928.
// data: [0] channel, [1] p0*scale, [2]/[3]/[7]/[8] preset floats*scale (clamped to 1),
// [4]/[5]/[6]/[9] preset bytes ([5]/[6] = sensors, [9] != 0 disables sensor 2).
void __thiscall Comp_InitBehavior_DualSensorAnim(Comp *self, int preset, const BehaviorWord *p, int net)
{
    SetTick(self, kTickDualSensor);
    const uint8_t *t = g_PresetDualSensor_547928 + preset * 28;
    self->slotData[0].i = (int8_t)t[0];
    self->slotData[1].f = ModelScale(self) * p[0].f;
    self->slotData[2].f = TableF(t, 0x08) * ModelScale(self);
    ClampToOne(self->slotData[2]);
    self->slotData[3].f = TableF(t, 0x0c) * ModelScale(self);
    ClampToOne(self->slotData[3]);
    self->slotData[7].f = TableF(t, 0x10) * ModelScale(self);
    ClampToOne(self->slotData[7]);
    self->slotData[8].f = TableF(t, 0x14) * ModelScale(self);
    ClampToOne(self->slotData[8]);
    self->slotData[4].i = (int8_t)t[1];
    self->slotData[5].i = (int8_t)t[2];
    self->slotData[6].i = (int8_t)t[3];
    self->slotData[9].i = (int8_t)t[0x18];
    long double start = (long double)TableF(t, 0x04) * ModelScale(self);
    if (start > 1.0L)
        start = 1.0L;
    BehaviorWord *d = self->slotData;
    // 0044a30e FLD d[1].f; 0044a311 FMUL dword [0x0053bffc] = -0.5f (Ghidra read_memory
    // 2026-11-06: 00 00 00 bf -> 0xBF000000); 0044a319 FSUBR ST(0),ST(1) = start - (d1f*-0.5)
    self->animChannel[d[0].i] = (float)(start - (long double)d[1].f * -0.5f);

    d = self->slotData;
    int32_t s1 = d[5].i;
    int c1 = Comp_SensorClass(s1);
    int c2 = Comp_SensorClass(d[6].i);
    volatile float aSlot = (c1 == 2) ? Comp_EvaluateSensor(self, s1) : 1.0f; // 0044a375 FSTP
    volatile float bSlot = (c2 == 2) ? Comp_EvaluateSensor(self, self->slotData[6].i) : 0.0f; // 0044a399 FSTP
    float a = aSlot, b = bSlot;
    if (self->slotData[9].i != 0) {
        c2 = 2;
        b = 0.0f;
    }
    int code = -1;
    if (c1 == 2) {
        if (FpuEq(a, 0.0f)) {
            code = (c2 == 2) ? 7 : 6;
            if (FpuEq(b, 1.0f))
                ++code;
        } else {
            code = 9;
        }
    } else if (c1 == 0 || c1 == 1) {
        code = (c1 == 1) ? 3 : 0;
        if (c2 == 2)
            ++code;
        if (FpuEq(b, 1.0f))
            ++code;
    }
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, (code != -1) ? 0 : -1, code);
    Net_SetParam(self, self->curSlot, (double)a, (double)b);
}
RE_REPLACE_SIG(0x0044a190, Comp_InitBehavior_DualSensorAnim, "component", "53568bf157");

// 0x0044a670 (484 B): animation driven by one sensor, preset = 12-byte entry at 0x00548208.
// data: [0] channel, [1] sensor, [2]/[3] range (clamped), [4] p0 (speed), [5] preset,
// [6..9] 0. Preset 14 is the flip-flop: [2] = [3]/2, [6] = 2.0, [7] = channel[2].
// Ends by running the tick (0x44a8b0) once.
void __thiscall Comp_InitBehavior_SingleSensorAnim(Comp *self, int preset, const BehaviorWord *p, int net)
{
    SetTick(self, kTickSingleSensor);
    const uint8_t *t = g_PresetSingleSensor_548208 + preset * 12;
    self->slotData[0].i = (int8_t)t[0];
    self->slotData[2].f = TableF(t, 0x04) * ModelScale(self);
    ClampToOne(self->slotData[2]);
    self->slotData[3].f = TableF(t, 0x08) * ModelScale(self);
    ClampToOne(self->slotData[3]);
    self->slotData[1].i = (int8_t)t[1];
    self->slotData[4].u = p[0].u;
    self->slotData[5].i = preset;
    self->slotData[9].i = 0;
    self->slotData[8].i = 0;
    self->slotData[7].i = 0;
    self->slotData[6].i = 0;
    BehaviorWord *d = self->slotData;
    if (d[5].i == 14) {
        d[2].f = d[3].f * 0.5f;
        self->slotData[6].u = 0x40000000;   // 2.0f
        d = self->slotData;
        d[7].u = ChanGet(self, Comp_Ftol(d[6].f));
    }
    int32_t s = self->slotData[1].i;
    int cls = Comp_SensorClass(s);
    // 0x0044a84b FSTP dword [ESP+0x10]: the sensor value is rounded to 32-bit
    // before BOTH users - the FCOMP 1.0f reload at 0x0044a7c1 and the
    // FSTP qword (double arg of Net_SetParam) reload at 0x0044a80b.
    volatile float aSlot = (cls == 2) ? Comp_EvaluateSensor(self, s) : 0.0f;
    float a = aSlot;
    int code = -1;
    if (cls == 0)
        code = 1;
    else if (cls == 1)
        code = 4;
    else if (cls == 2)
        code = FpuEq(a, 1.0f) ? 7 : 9;
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, (code != -1) ? 0 : -1, code);
    Net_SetParam(self, self->curSlot, (double)a, 0, 0);
    Comp_TickSingleSensor(self);
}
RE_REPLACE_SIG(0x0044a670, Comp_InitBehavior_SingleSensorAnim, "component", "5356578b7c");

// 0x0044a8b0 (398 B, RET, tick callback): single-sensor animation tick. value = sensor
// (authority) or net param; target = [2] + ([3]-[2])*value; step channel [0] towards it at
// speed [4] (sign of the difference). Preset 14 flips [3] and the channel when channel[2]
// fell below its last value.
void __thiscall Comp_TickBehavior_SingleSensorAnim(Comp *self)
{
    // M140h-7 (140h-6 replay, snap 1191): the 1998 getter 0x0041fff0 bails at its
    // "MOV EAX,[arg1+0x69c]; TEST EAX,EAX; JZ RET" guard when the component has no
    // net-param block, and leaves the caller's output slots E-0xc/E-0x8 untouched
    // (0044a8de-e2 LEA args; nothing zeroes them 0044a8b0..0044a8ef). So value is a
    // stack read the original never wrote; per the repo rule both are pinned to a
    // named 0.0f instead (the 1998 frames hold 0 at that slot in the recorded runs).
    float value = 0.0f;
    float netSecond = 0.0f;
    if (self->isAuthority != 0) {
        // 0x0044a8d2 FSTP dword [ESP+0xc]: the sensor value rounds to 32-bit
        // before every use (FMUL at 0x0044a969 reads that slot back).
        volatile float vSlot = Comp_EvaluateSensor(self, self->slotData[1].i);
        value = vSlot;
    } else {
        Net_GetParam(self, self->curSlot, &value, &netSecond);
    }

    BehaviorWord *d = self->slotData;
    if (d[5].i == 14) {
        int ch = Comp_Ftol(d[6].f);
        if (!(self->animChannel[ch] >= d[7].f)) {
            d[3].f = 1.0f - d[3].f;
            int c0 = self->slotData[0].i;
            self->animChannel[c0] = 1.0f - self->animChannel[c0];
        }
        d = self->slotData;
        d[7].u = ChanGet(self, Comp_Ftol(d[6].f));
    }
    d = self->slotData;
    // 0x0044a961..0x0044a96d: target is (d3-d2)*value + d2 in 80-bit; 0x0044a970
    // FST dword [ESP+8] rounds a COPY to the slot but ST0 keeps the 80-bit value:
    // 0x0044a974 FSUB chan subtracts from that, so diff and the sign compares
    // (0x0044a97b/0x0044a992 against [0x0053c000]) see the unrounded target,
    // while the hi/lo compares (0x0044a9c1/0x0044a9e5) see the rounded slot.
    long double target80 = ((long double)d[3].f - (long double)d[2].f) * (long double)value + (long double)d[2].f;
    volatile float targetSlot = (float)target80;
    float target = targetSlot;
    long double diff = target80 - (long double)self->animChannel[d[0].i];
    float sign;
    if (!(diff < 0.0L) && !(diff > 0.0L))   // 0x0044a97b FCOM 0.0f + TEST AH,0x40: == or NaN -> 0
        sign = 0.0f;
    else if (!(diff >= 0.0L))               // 0x0044a992 FCOMP + TEST AH,0x1: < -> -1.0f
        sign = -1.0f;
    else
        sign = 1.0f;                        // else +1.0f
    float vel = d[4].f * sign;              // sign is 0/+-1: product exact; &vel forces the dword store
    int c = d[0].i;
    float *chan = &self->animChannel[c];
    float hi = (*chan > target) ? *chan : target;
    float lo = !(*chan >= target) ? *chan : target;
    Comp_StepAnimChannel(self, chan, c, lo, hi, &vel, 0);
    Net_SetParam(self, self->curSlot, (double)value, 0, 0);
}
RE_REPLACE_SIG(0x0044a8b0, Comp_TickBehavior_SingleSensorAnim, "component", "83ec10568b");

// 0x0044aa40 (175 B): three-axis animation. data: [0..3] p0..p3, [4..6] channel bytes
// from the 3-byte entry at 0x00548388.
void __thiscall Comp_InitBehavior_ThreeAxisAnim(Comp *self, int preset, const BehaviorWord *p, int net)
{
    SetTick(self, kTickThreeAxis);
    self->slotData[0].u = p[0].u;
    self->slotData[1].u = p[1].u;
    self->slotData[2].u = p[2].u;
    self->slotData[3].u = p[3].u;
    const uint8_t *t = g_PresetThreeAxis_548388 + preset * 3;
    self->slotData[4].i = (int8_t)t[0];
    self->slotData[5].i = (int8_t)t[1];
    self->slotData[6].i = (int8_t)t[2];
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 2, 0);
    Net_SetParam(self, self->curSlot, 0, 0);
}
RE_REPLACE_SIG(0x0044aa40, Comp_InitBehavior_ThreeAxisAnim, "component", "568bf18b86");

// 0x0044ac80 (134 B): two-channel toggle. data: [0]/[1] channel bytes from the 2-byte
// entry at 0x00548480, [2] preset; stateFlags |= 1.
void __thiscall Comp_InitBehavior_TwoChannelToggle(Comp *self, int preset, const BehaviorWord *p, int net)
{
    (void)p;
    SetTick(self, kTickTwoChannel);
    const uint8_t *t = g_PresetTwoChToggle_548480 + preset * 2;
    self->slotData[0].i = (int8_t)t[0];
    self->slotData[1].i = (int8_t)t[1];
    self->stateFlags |= 1u;
    self->slotData[2].i = preset;
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 4, self->slotData[0].i);
    Net_SetParam(self, self->curSlot);
}
RE_REPLACE_SIG(0x0044ac80, Comp_InitBehavior_TwoChannelToggle, "component", "568bf18b86");

// 0x0044b5b0 (1113 B): perimeter sweep, preset = 40-byte entry at 0x00548520. The sweep
// window [2]..[3] (fractions of a turn, wrapped to [0,1]) is centred on the outward bearing
// of the component's hex (gridX, gridZ) from the fortress centre.
void __thiscall Comp_InitBehavior_PerimeterSweep(Comp *self, int preset, const BehaviorWord *p, int net)
{
    SetTick(self, kTickPerimeter);
    self->slotData[0].u = p[0].u;
    const uint8_t *t = g_PresetPerimeter_548520 + preset * 40;
    self->slotData[1].i = (int8_t)t[0];
    self->slotData[6].i = (int8_t)t[1];
    self->slotData[4].f = p[1].f * ModelScale(self);
    BehaviorWord *d = self->slotData;
    d[5].f = g_pHexDistanceGrid_5bc4f0[(self->gridX << 5) + self->gridZ] * p[2].f;
    d = self->slotData;
    if (!(d[5].f >= p[3].f))
        d[5].u = p[3].u;
    self->slotData[7].f = TableF(t, 0x14) * ModelScale(self);
    self->slotData[9].f = TableF(t, 0x08) * ModelScale(self);
    ClampToOne(self->slotData[9]);
    self->slotData[10].f = TableF(t, 0x0c) * ModelScale(self);
    ClampToOne(self->slotData[10]);
    self->slotData[11].f = TableF(t, 0x10) * ModelScale(self);
    ClampToOne(self->slotData[11]);
    self->slotData[12].i = (int8_t)t[0x1d];
    self->slotData[13].f = TableF(t, 0x20) * ModelScale(self);
    ClampToOne(self->slotData[13]);
    self->slotData[14].f = TableF(t, 0x24) * ModelScale(self);
    ClampToOne(self->slotData[14]);
    d = self->slotData;
    ChanSet(self, d[12].i, d[14].u);

    int32_t gz = self->gridZ;
    // 0x0044b78b..0x0044b7ea: FILD [ESI+0x5cc]/[ESI+0x5d0] ints, products and
    // differences stay 80-bit on the FPU stack (FADDP/FSUBP ST2,ST0); the only
    // 32-bit roundings of px/pz are the FCHS + FSTP dword [ESP] argument pushes
    // before CALL 0x004ad920 (FastMath_Atan2, y=-px at [ESP+4], x=-pz at [ESP+8]).
    long double px = ((long double)(gz & 1) * g_HexRowOffset + (long double)self->gridX * 0x1.4147aep+1f) - g_HexRowOffset * 32.0f;
    long double pz = (long double)g_HexOriginX * 32.0f - (long double)gz * g_HexRowPitch;
    // bearing rounds at 0x0044b822 (FSTP dword [ESP+0x10]) and window at
    // 0x0044b834 (FSTP dword [ESP+0xc], after the 80-bit sum at
    // 0x0044b7f8..0x0044b81a); both slots are READ BACK by the FADD/FSUB at
    // 0x0044b826/0x0044b838 (slot [2]) and 0x0044b8d1/0x0044b8db (slot [3]).
    volatile float bearing = FastMath_Atan2((float)-px, (float)-pz);
    volatile float window = (long double)TableF(t, 0x18) + self->placementAngle + self->def->angleOffset;
    self->slotData[2].f = ((long double)kPi * 0.5f + bearing - window) / ((long double)kPi + kPi);
    self->slotData[2].f = Comp_WrapUnit(self->slotData[2].f);
    self->slotData[3].f = (bearing - (long double)kPi * 0.5f - window) / ((long double)kPi + kPi);
    self->slotData[3].f = Comp_WrapUnit(self->slotData[3].f);
    if (t[0x1c] != 0) {
        self->slotData[2].f = 1.0f - self->slotData[2].f;
        self->slotData[3].f = 1.0f - self->slotData[3].f;
    }
    d = self->slotData;
    if (!(d[2].f >= d[3].f))
        d[3].f = d[3].f - 1.0f;
    d = self->slotData;
    ChanSet(self, d[6].i, d[11].u);
    ChanSet(self, self->slotData[1].i, 0);
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 6, 3);
    Net_SetParam(self, self->curSlot, 0, 0, 0);
}
RE_REPLACE_SIG(0x0044b5b0, Comp_InitBehavior_PerimeterSweep, "component", "568bf18b4c");

// 0x0044c4b0 (289 B): cyclic actuator, preset = 16-byte entry at 0x00548610. data: [0] p0,
// [1] channel, [2..4] preset floats*scale (clamped), [5] p1*scale.
void __thiscall Comp_InitBehavior_CyclicActuator(Comp *self, int preset, const BehaviorWord *p, int net)
{
    SetTick(self, kTickCyclic);
    self->slotData[0].u = p[0].u;
    const uint8_t *t = g_PresetCyclicAct_548610 + preset * 16;
    self->slotData[1].i = (int8_t)t[0];
    self->slotData[2].f = TableF(t, 0x04) * ModelScale(self);
    ClampToOne(self->slotData[2]);
    self->slotData[3].f = TableF(t, 0x08) * ModelScale(self);
    ClampToOne(self->slotData[3]);
    self->slotData[4].f = TableF(t, 0x0c) * ModelScale(self);
    ClampToOne(self->slotData[4]);
    self->slotData[5].f = p[1].f * ModelScale(self);
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 6, 2);
    Net_SetParam(self, self->curSlot, 0, 0);
}
RE_REPLACE_SIG(0x0044c4b0, Comp_InitBehavior_CyclicActuator, "component", "568bf1578b");

// 0x0044ca10 (118 B): periodic effect, only on the authority and when fortress flag
// 0x800000 is clear (no net calls). data: [0] sub, [1] p0, [2] p1, [3] (int)p2, [4] 0.
void __thiscall Comp_InitBehavior_PeriodicEffect(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)net;
    if ((self->fortress->flags & 0x800000u) != 0 || self->isAuthority == 0)
        return;
    SetTick(self, kTickPeriodic);
    self->slotData[0].i = sub;
    self->slotData[1].u = p[0].u;
    self->slotData[2].u = p[1].u;
    self->slotData[3].i = Comp_Ftol(p[2].f);
    self->slotData[4].i = 0;
}
RE_REPLACE_SIG(0x0044ca10, Comp_InitBehavior_PeriodicEffect, "component", "568bf18b86");

// 0x0044ce80 (500 B): dual-channel sequence, preset = 40-byte entry at 0x00548640.
// data: [0] p0, [1] channel, [2] p1*scale, [3..5]/[8..10] preset floats*scale (clamped),
// [6]/[7] channel bytes, [11] p2*scale, [12] 0.
void __thiscall Comp_InitBehavior_DualChannelSequence(Comp *self, int preset, const BehaviorWord *p, int net)
{
    SetTick(self, kTickDualSequence);
    self->slotData[0].u = p[0].u;
    const uint8_t *t = g_PresetDualSeq_548640 + preset * 40;
    self->slotData[1].i = (int8_t)t[0];
    self->slotData[2].f = p[1].f * ModelScale(self);
    self->slotData[3].f = TableF(t, 0x08) * ModelScale(self);
    ClampToOne(self->slotData[3]);
    self->slotData[4].f = TableF(t, 0x0c) * ModelScale(self);
    ClampToOne(self->slotData[4]);
    self->slotData[5].f = TableF(t, 0x10) * ModelScale(self);
    ClampToOne(self->slotData[5]);
    self->slotData[6].i = (int8_t)t[0x18];
    self->slotData[7].i = (int8_t)t[0x19];
    self->slotData[8].f = TableF(t, 0x1c) * ModelScale(self);
    ClampToOne(self->slotData[8]);
    self->slotData[9].f = TableF(t, 0x20) * ModelScale(self);
    ClampToOne(self->slotData[9]);
    self->slotData[10].f = TableF(t, 0x24) * ModelScale(self);
    ClampToOne(self->slotData[10]);
    self->slotData[11].f = p[2].f * ModelScale(self);
    self->slotData[12].i = 0;
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 6, 2);
    Net_SetParam(self, self->curSlot, 0, 0);
}
RE_REPLACE_SIG(0x0044ce80, Comp_InitBehavior_DualChannelSequence, "component", "53568bf157");

// 0x0044d2c0 (107 B): timed pulse (no net calls). data: [0] (int)p0, [1] p1,
// [2] (int)p2 or 30 when that is 0, [3] 0.
void __thiscall Comp_InitBehavior_TimedPulse(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    (void)net;
    SetTick(self, kTickTimedPulse);
    self->slotData[0].i = Comp_Ftol(p[0].f);
    self->slotData[1].u = p[1].u;
    self->slotData[2].i = Comp_Ftol(p[2].f);
    self->slotData[3].i = 0;
    BehaviorWord *d = self->slotData;
    if (d[2].i == 0)
        d[2].i = 30;
}
RE_REPLACE_SIG(0x0044d2c0, Comp_InitBehavior_TimedPulse, "component", "568bf1578b");

// 0x0044da50 (105 B): proximity detector (no net calls). stateFlags |= 1. data: [0] p0,
// [1] p1*p1 (squared radius), [2] (int)p2, [3] rand() & 31 (phase).
void __thiscall Comp_InitBehavior_ProximityDetector(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    (void)net;
    SetTick(self, kTickProximity);
    self->stateFlags |= 1u;
    self->slotData[0].u = p[0].u;
    float r = p[1].f;
    self->slotData[1].f = r * r;
    self->slotData[2].i = Comp_Ftol(p[2].f);
    int rnd = Crt_Rand();
    self->slotData[3].i = rnd & 0x1f;
}
RE_REPLACE_SIG(0x0044da50, Comp_InitBehavior_ProximityDetector, "component", "568bf18b86");

// 0x0044dc90 (115 B): linear channel ramp. data: [0] (int)p0 channel, [1..3] p1..p3*scale;
// runs the tick (0x44dd10, not rebuilt yet) once.
void __thiscall Comp_InitBehavior_LinearRamp(Comp *self, int sub, const BehaviorWord *p, int net)
{
    (void)sub;
    (void)net;
    SetTick(self, kTickLinearRamp);
    self->slotData[0].i = Comp_Ftol(p[0].f);
    self->slotData[1].f = p[1].f * ModelScale(self);
    self->slotData[2].f = p[2].f * ModelScale(self);
    self->slotData[3].f = p[3].f * ModelScale(self);
    Comp_TickLinearRamp(self);
}
RE_REPLACE_SIG(0x0044dc90, Comp_InitBehavior_LinearRamp, "component", "568bf1578b");

// ============================================================================
// Milestone I117: M103 Component Functions (6 fns: 0x0044dd10..0x0044ebb0)
// ============================================================================

// M143u (ledger F7) merged the old "FastMath_CosReg" (long double return) spelling of
// this call back into this single macro. Re-read the 0x004ada30 asm (Ghidra disassembly
// this session): every return path is FLD dword [table] (+ optional FCHS) then RET 0x4
// (004ada6b/83/96/aa7) - ST(0) ALWAYS holds an EXACT f32 table entry, so returning it as
// `float` and widening to a long double LOCAL is value-identical to the old long-double
// return. What MUST stay is the long double local: the 1998 StepSequence caller FMULs the
// callee register DIRECTLY (00448fc1 FMUL [ESI] after the cosH CALL at 00448fb6, 00449007
// FMUL [ESI+8] after 00449002) - no f32 store in between, unlike cosA/cosA2 which are
// FSTP'd to slot E-0x28 (00448fb1/0x00448ffd) and re-FLD'd. Rounding the cosH PRODUCT to
// float diverges on cancellation cases (diff_emulate 0x00448ef0: 1-LSB chainZ + the
// d[8]/anim rows; M142a K rule).
#define FastMath_Cos RE_FUNC(float(__stdcall *)(float), 0x004ada30)
#define FastMath_NormalizeAngleRadians RE_FUNC(void(__thiscall *)(float *), 0x004adac0)
#define CFortress_GetFloatstonePointValue RE_FUNC(float(__thiscall *)(CFortress *), 0x00435c90)
#define CFortress_ApplyImpactTiltImpulse RE_FUNC(void(__thiscall *)(CFortress *, const float *, float, int), 0x0049d980)
#define ApplyDirectDamageAtHex RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, float, void *), 0x0049ccb0)
#define FwdDamage RE_FUNC(void(__thiscall *)(void *, const float *, float), 0x00493250)

#define COMP_FLOAT(c, off) (*(float *)((uint8_t *)(c) + (off)))
#define DEF_FLOAT(d, off) (*(float *)((uint8_t *)(d) + (off)))
#define DEF_INT8(d, off) (*(int8_t *)((uint8_t *)(d) + (off)))

struct STornadoNode {
    STornadoNode *m_pNext;     // +0x000
    uint8_t       unk_004[0x168];
    float         m_fWorldX;   // +0x16c
    float         m_fWorldY;   // +0x170
    float         m_fWorldZ;   // +0x174
};

struct CCollisionObject_Comp {
    void **vtable;             // +0x00
    uint8_t pad_04[0x2c];
    CEditorPlacedObject *m_pEditorObj; // +0x30
};

typedef void (__attribute__((thiscall)) *WeaponFireHandlerFn)(
    CFortressComponent *this_ptr,
    int nSubType,
    const uint8_t *pWeaponParams,
    int nParam3
);

// 0x0044dd10: __thiscall(CFortressComponent *this_ptr), RET 0. Advances configured anim channel by step and resets to start on crossing limit.
void __attribute__((thiscall)) CFortressComponent_TickBehavior_LinearChannelRamp(CFortressComponent *this_ptr)
{
    BehaviorWord *pSlot = (BehaviorWord *)this_ptr->slotData;
    int32_t chIdx = pSlot[0].i;
    // 0044dd18-dd29: FLD [slotData+8] FIRST, then FADD dword [channel], FSTP.
    // Operand order is observable: FLD of an sNaN loads the payload one place
    // lower and re-encodes (FSTP rounds sticky), while an FADD memory operand
    // is quieted in place. The self-test caught a NaN payload bit on the
    // reversed order (case 240: mantissa bit 14 set, no payload shift).
    this_ptr->animChannel[chIdx] = pSlot[2].f + this_ptr->animChannel[chIdx];

    float step = pSlot[2].f;
    // 0044dd3f-41 re-FLDs the channel from memory (0044dd29 FSTP rounded it to
    // float); g++ would otherwise keep the extended sum in a register (double
    // rounding). volatile forces the reload.
    float val = *(const volatile float *)&this_ptr->animChannel[chIdx];
    float limit = pSlot[3].f;

    // T15 s152 asm re-read: the JNZ 0044dd54 still sees the EFLAGS of the STEP
    // comparison (FNSTSW 0044dd52 wrote AH, not EFLAGS); dd61 then tests
    // AH&0x01 = C0(val) = LT-or-NaN, and the step>0 path dd56-59 tests
    // AH&0x41|0x01 = C3|C0(val) = (<=0 or NaN). So an unordered step takes the
    // "<= 0" path and an unordered val RESETS on that path (plain C `<=`/`<`
    // would not). Constants read via Ghidra this session: [0x0053c000] = 0.0f.
    if (!(step > 0.0f)) {              // C3|C0(step): step <= 0 or NaN
        if (!(val >= limit)) {         // C0(val): val < limit or NaN
            *reinterpret_cast<uint32_t *>(&this_ptr->animChannel[chIdx]) =
                pSlot[1].u;   // 0044dd5b-5e / dd66-69: MOV pair = RAW dword copy
        }
    } else {                           // step > 0
        if (val > limit) {             // not C3 and not C0(val)
            *reinterpret_cast<uint32_t *>(&this_ptr->animChannel[chIdx]) =
                pSlot[1].u;   // 0044dd5b-5e / dd66-69: MOV pair = RAW dword copy
        }
    }
}
RE_REPLACE_SIG(0x0044dd10, CFortressComponent_TickBehavior_LinearChannelRamp, "src/game/component.cpp", "8b81d40100");

// 0x0044dd80: __thiscall(CFortressComponent *this_ptr, float *pChannelVal, int nChannelIdx, float fMin, float fMax, float *pVel, uint32_t nWrapMode), RET 0x18. Steps anim channel within [fMin, fMax] with boundary mode handling.
// noinline (M140u-1): GCC specialized/inlined the constant-arg call sites inside the
// standalone tick bodies (e.g. Compass 0x00446860), so diff_emulate recorded only the
// variable-arg call - the calls-list then diverged (orig 8 calls / new 6) although the
// memory effects were equal. Keeping every call real makes the lifted-pair tracking see it.
int __attribute__((thiscall)) __attribute__((noinline)) CFortressComponent_StepAnimChannel(
    CFortressComponent *this_ptr,
    float *pChannelVal,
    int nChannelIdx,
    float fMin,
    float fMax,
    float *pVel,
    uint32_t nWrapMode)
{
    // T15 s152 asm re-read: every branch here tests FPU flags through FNSTSW
    // AH + TEST AH,0x1/0x40, so an UNORDERED compare takes the "<0" side
    // (C0 = LT-or-NaN, C3 = EQ-or-NaN, per x87 FCOM rule). Plain C comparisons
    // put NaN on the other side; each test below is written to reproduce the
    // TEST bit exactly.
    // 142-fix-2 (lane case 367): 0044dd8a-8e is `FLD dword [vel]; FADD dword
    // [chan]; FST slot`: an sNaN reached as the FADD MEMORY operand signals and
    // is replaced by the DEFAULT NaN (payload discarded -> 0x7fc00000), while an
    // sNaN loaded through an FLD is quieted with its payload KEPT. Which operand
    // becomes the memory operand is pure register allocation: -O2 happened to
    // match, -ffloat-store swapped it and propagated the sNaN payload instead
    // (0x7fdf358a). Pin the three instructions so both builds agree with the asm.
    float fSumSlot;                                   // 0044dd8e FST [E+0x14]
    __asm__ volatile (
        "flds %1\n\t"      // FLD dword [vel]
        "fadds %2\n\t"     // FADD dword [chan]  (sNaN here -> default NaN)
        "fsts %0\n\t"      // FST  -> rounded f32 copy, register kept
        "fstp %%st(0)"
        : "=m"(fSumSlot)
        : "m"(*pVel), "m"(*pChannelVal)
        : "memory");
    *pChannelVal = fSumSlot;                         // 0044dd96/9a MOV of the slot bits
    // Every later use re-FLDs the slot (dd92 FCOMP, ddbb/de18/de72 FSUBR, dd96
    // MOV). volatile forces that round-trip; g++ would otherwise keep the
    // extended register.
    float fNewVal = *(const volatile float *)pChannelVal;
    // 0044dd92 FCOMP fMax; EDI=1 only when TEST AH,0x1 finds C0 clear (>= ordered).
    int bOutOfBounds = (fNewVal >= fMax) ? 1 : 0;

    // 0044ddae FCOMP 0.0f, JZ skips when C0 clear: vel < 0 OR NaN enters, and
    // 0044ddc5/dde5: TEST AH,0x1 / JZ clears EDI only when C0(newVal,fMin) is
    // clear - i.e. newVal >= fMin ORDERED, EQUAL included; NaN sets C0 and keeps
    // bOutOfBounds = 1 (M144-1 re-check: the mask at ddc5 is AH&0x1, not AH&0x41;
    // the equal case is in-bounds on BOTH engines).
    if (!(*pVel >= 0.0f)) {
        bOutOfBounds = (fNewVal >= fMin) ? 0 : 1;
        // 142-fix-2: the swap is NOT symmetric in NaN terms (0044ddd3 FLD dword
        // [fMin slot] - an FLD of an sNaN QUIETS it, payload kept - 0044dddb FSTP
        // writes that quieted copy into the fMax slot, while 0044dd7/d9f MOV
        // EAX,[fMax]; MOV [fMin],EAX is a RAW dword move). `float tmp` under
        // -ffloat-store stages through FP and quieted the wrong side (lane case
        // 341 +0xe0 = 8010e50e orig vs 0, case 367 +0x104 = 7fc00000 orig vs
        // 7fdf358a; also the -O0 lane case 367). Force the bit-level copy raw.
        float tmpMin = (float)(long double)fMin; // FLD = the 0044ddd3 quieting (payload kept)
        float rawMax;
        *reinterpret_cast<uint32_t *>(&rawMax) =
            *reinterpret_cast<const uint32_t *>(&fMax);   // 0044ddd7/d9f raw MOV pair
        fMax = tmpMin;                        // 0044dddb FSTP of the FLD-quieted fMin
        fMin = rawMax;                        // 0044dddf raw
    }

    if (bOutOfBounds && nWrapMode <= 4) {
        switch (nWrapMode) {
        case 0:
            // 0044ddff-e05: MOV EAX,[ESP+0x18]; MOV [ESI],EAX; MOV dword [EDX],0
            // = RAW dword copy of the (possibly FST-swapped) arg4 slot; a float
            // assignment would quiet/re-encode an sNaN.
            *reinterpret_cast<uint32_t *>(pChannelVal) =
                *reinterpret_cast<const uint32_t *>(&fMax);
            *pVel = 0.0f;
            break;
        case 1:
            // 142-fix-2: 0044de10-1c FLD; FSUB [fMin]; FSUBR [sum slot] all at
            // 80-bit, ONE rounding at the 0044de1c FSTP; fstore rounds the float
            // (fMax-fMin) first -> double rounding.
            *pChannelVal = (float)((long double)fNewVal
                                   - ((long double)fMax - fMin));
            break;
        case 2: {
            // 0044de22-2f: FCHS when C0(vel,0) -> vel < 0 OR NaN (NaN's sign
            // bit flips). 0044de33-3e: C3(==0 or NaN) -> signVel 0 and ST1
            // keeps the FCHS'd value; ordered non-zero: C0 -> -1.0f, else
            // FLD [0x0053bff8] = 1.0f (bytes read via Ghidra this session).
            // 142-fix-2: absVel (ST2), signVel (ST1) and animStep stay in the FPU
            // stack until FMUL ST1 (0044de70) - no dword slot between compute and
            // use -> long double locals; `float` staging rounds per operation in
            // the -ffloat-store lane.
            long double absVel = *pVel;              // 0044de20 FLD (sNaN -> QNaN, payload kept)
            if (!(absVel >= 0.0f)) {
                absVel = -absVel;                    // 0044de2f FCHS
            }
            long double signVel;
            if (*pVel > 0.0f) {
                signVel = 1.0f;                      // 0044de5f FLD [0x0053bff8]
            } else if (*pVel < 0.0f) {
                signVel = -1.0f;                     // 0044de57 FLD [0x0053c004]
            } else {
                signVel = 0.0f;                      // 0044de42 FLD [0x0053c000] == 0 OR unordered
            }
            long double animStep = ModelScale(this_ptr); // 0044de6b FLD [def+0xa]
            *pChannelVal = (float)(fNewVal
                                   - (animStep + absVel) * signVel); // FSUBR [sum slot] / FSTP 0044de72-76
            // 0044de7c-80 FLD [EDX]; FCHS; FSTP [EDX]: re-load (an sNaN vel is
            // QUIETED by the FLD, payload kept), flip the sign bit, store - no
            // arithmetic (0.0-x would change the NaN payload class); do the same
            // three steps: raw dword into a temp, FLD+FCHS via the LD negate,
            // raw store.
            float negVel;
            *reinterpret_cast<uint32_t *>(&negVel) =
                *reinterpret_cast<const uint32_t *>(pVel);
            negVel = (float)(-((long double)negVel));      // FLD (quiet) + FCHS
            *reinterpret_cast<uint32_t *>(pVel) =
                *reinterpret_cast<const uint32_t *>(&negVel);
            break;
        }
        case 3:
            // 0044de84-8c FLD; FADD ST0,ST0; FSUBR [sum slot]; FSTP: one rounding
            *pChannelVal = (float)(fNewVal
                                   - ((long double)*pVel + *pVel));
            {   // 0044de8e-92 FLD [EDX]; FCHS; FSTP [EDX] (same flip as case 2)
                float negVel;
                *reinterpret_cast<uint32_t *>(&negVel) =
                    *reinterpret_cast<const uint32_t *>(pVel);
                negVel = (float)(-((long double)negVel));
                *reinterpret_cast<uint32_t *>(pVel) =
                    *reinterpret_cast<const uint32_t *>(&negVel);
            }
            break;
        case 4:
            // 0044de96-9a: MOV pair = raw dword copy of the arg3 slot (see case 0).
            *reinterpret_cast<uint32_t *>(pChannelVal) =
                *reinterpret_cast<const uint32_t *>(&fMin);
            break;
        }
    }

    // 0044de9c-dea2: MOV EAX,[ESI]; MOV dword [ECX+idx*4+0xdc],EAX: the tail
    // copies the chan buffer's raw bits (g++ would re-FSTP an extended register
    // and double-round; caught by the self-test, case 76).
    *reinterpret_cast<uint32_t *>(this_ptr->animChannel + nChannelIdx) =
        *reinterpret_cast<const uint32_t *>(pChannelVal);
    // 0044deab-ddc6: FCOMP 0.0f then TEST AH,0x40 = C3: return 1 when
    // vel == 0 OR vel is unordered (NaN).
    float fEndVel = *pVel;
    if (fEndVel == 0.0f || fEndVel != fEndVel) {
        return 1;
    }
    return 0;
}
RE_REPLACE_SIG(0x0044dd80, CFortressComponent_StepAnimChannel, "src/game/component.cpp", "8b54241456");

// 0x0044dee0: __thiscall(CFortressComponent *this_ptr, uint32_t nSensorType), RET 0x4. Evaluates component sensor input (0..22); every RET
// leaves the value in ST(0), and the case-9 min arm returns its product UNROUNDED (0044e107 JNZ 0x0044e43e -> RET, no FSTP; M144-56).
// The rebuild therefore returns long double: the single raw consumer of the ST0 (0x0044ad97 in Comp_TickBehavior_TwoChannel, mode 20
// only) sees the same 80-bit value; the other 7 call sites FSTP dword right after the CALL and keep identical float bits (one rounding).
long double __attribute__((thiscall)) CFortressComponent_EvaluateSensorInput(CFortressComponent *this_ptr, uint32_t nSensorType)
{
    uint32_t mode = nSensorType;
    if (mode > 0x16) {
        return 0.0f;
    }

    for (;;) {
        switch (mode) {
        case 0:
            if (this_ptr->i150 == 0 && this_ptr->i43c == 0) {
                return COMP_FLOAT(this_ptr, 0x608) * COMP_FLOAT(this_ptr, 0x568);
            }
            return 0.0f;

        case 1:
            if (this_ptr->i150 == 0 && this_ptr->i43c == 0) {
                return COMP_FLOAT(this_ptr, 0x60c) * COMP_FLOAT(this_ptr, 0x560);
            }
            return 0.0f;

        case 2:
            if (this_ptr->i150 == 0 && this_ptr->i43c == 0) {
                return COMP_FLOAT(this_ptr, 0x5fc) * COMP_FLOAT(this_ptr, 0x570);
            }
            return 0.0f;

        case 3:
            if (this_ptr->i150 == 0 && this_ptr->i43c == 0) {
                return COMP_FLOAT(this_ptr, 0x600) * COMP_FLOAT(this_ptr, 0x56c);
            }
            return 0.0f;

        case 4:
            return COMP_FLOAT(this_ptr, 0x604) * this_ptr->energy;

        case 5:
            // 0044e002 FCOMP [ESI+0x554]; 0044e005 TEST AH,0x1; JNZ -> 0.0: branch on
            // C0 = BELOW-or-UNORDERED, so !(a >= b) models it (a NaN also returns 0).
            if (!(this_ptr->energy >= this_ptr->unk554)) {
                return 0.0f;
            }
            return 1.0f;

        case 6:
            // M143o (review 1126 CHECK row + the t1_s0266 blind row): 0044e022 FCOMP
            // [0x0053c000] of energy, 0044e02a TEST AH,0x40 = C3 (equal OR
            // UNORDERED), 0044e02d JZ 0x0044e438 -> the 0.0 tail only when C3 is
            // clear, so a NaN energy returns 1.0f. The ordered `==` returned 0.0.
            if (FpuEq(this_ptr->energy, 0.0f)) {              // 0044e01c..2d
                return 1.0f;
            }
            return 0.0f;

        case 7:
            return 1.0f;

        case 8:
            return 0.0f;

        case 9: {
            if (g_bMultiplayerMode_5b8868 == 0) {
                if (this_ptr->def->voiceCue48 == 0x2c) {
                    // M143o: 0044df03 FLD [fort+0x1d70], 0044df09 FCOMP [0x0053bff8]
                    // (1.0f), 0044df11 TEST AH,0x1 = C0 (BELOW-or-UNORDERED) + JNZ
                    // 0x0044e438 (the 0.0 tail) -> a NaN floatstone also returns 0.
                    if (x87_c0((long double)this_ptr->fortress->floatstone, 1.0L)) {
                        return 0.0f;
                    }
                }
            }
            // case 9 (0044e041..): gates branch on FCOMP flag bits (0044e080 FCOMP
            // 0.0f + TEST AH,0x41 + JNZ = "<=0 OR NaN" takes the reloadRatio = 1.0
            // path; 0044e0a1 FCOM double 1.0 (0x0053bff0) clamps reloadRatio when NOT
            // (below-or-equal-or-NaN); the energyRatio compare 0044e0cd/e0e5 FST
            // rounds the ratio to the arg1 slot, the clamp at 0044e0f6 writes 1.0f
            // into that slot, and 0044e0fe FCOM dword [slot] compares reload (80-bit
            // ST0) against the ROUNDED slot: JNZ (C0, below-or-NaN) returns reload
            // RAW via the shared RET at 0x0044e43e, otherwise the SLOT value is
            // returned (0044e10d FSTP + 0044e10f FLD). The float bits a FSTP-ing
            // caller stores are branch-identical (M143 reasoning kept), but the RAW
            // arm matters at the one raw consumer -> reloadRatio is long double
            // (M144-56). The final compare must enter on C0 (NaN too):
            // !(a >= b) keeps that.
            CComponentDef *pDesc = this_ptr->def;
            // M144-56: reloadRatio is the RAW 80-bit product. 0044e107 JNZ 0x0044e43e
            // returns through that tail's RET 0x4 with ST0 untouched (no FSTP), so 1998
            // hands the caller the unrounded product; only the other arm rounds (0044e10d
            // FSTP + 0044e10f FLD [slot]). Callers that FSTP the result to a dword see
            // the same float bits either way (one rounding), the seam matters only where
            // ST0 is consumed raw (0x0044ad97 in Comp_TickBehavior_TwoChannel).
            long double reloadRatio;
            if (!(DEF_FLOAT(pDesc, 0x1ac) > 0.0f)) {   // 0044e086 TEST AH,0x41: <=0 OR NaN
                reloadRatio = 1.0L;                    // 0044e0a8 FLD 1.0f
            } else {
                reloadRatio = (long double)COMP_FLOAT(this_ptr, 0x610)
                            * (long double)COMP_FLOAT(this_ptr, 0x590);
                if (reloadRatio >= 1.0L) {             // 0044e0a1 FCOM double 1.0, NOT C0
                    reloadRatio = 1.0L;                // 0044e0a6 FSTP ST0 + 0044e0a8 FLD 1.0f
                }
            }

            // M145-47 (st.ret_ld arm caught this): 1998 rounds the energy product with
            // FST dword [ESP+0x20] at 0044e0cd (arm A) / 0044e0e5 (arm B), runs the clamp
            // test 0044e0d1 FCOMP qword 1.0 / 0044e0e9 FCOMP dword 1.0 on the RAW ST0 and
            // on strict-above writes 1.0f into the SLOT (0044e0f6), then compares reload
            // against that ROUNDED slot (0044e0fe FCOM dword [ESP+0x20]). GCC keeps the
            // float local unrounded in ST0 (objdump THIS session of the M144-56 build:
            // flds 0x558/fmuls 0x614/fcomi/fcmovnb, NO float store), so an input where
            // the energy rounding crosses reload picks the other arm: selftest case 0
            // FAIL 2026-12-06 - original mantissa f5597b0000000000 (the rounded slot),
            // rebuilt f5597ab000000000 (raw product, unrounded). A volatile float slot
            // forces the FST/FLD round the 1998 code does (repo rule; memory note "GCC
            // x87 store-forward keeps the unrounded value").
            long double energyRaw;
            if (pDesc->energyGate1b4 > 0.0f) {   // 0044e0ae FLD [def+0x1b4], FCOMP 0.0,
                energyRaw = (long double)COMP_FLOAT(this_ptr, 0x614)
                          * (long double)this_ptr->energy;   // arm A 0044e0c1/e0c7
            } else {
                energyRaw = (long double)COMP_FLOAT(this_ptr, 0x604)
                          * (long double)this_ptr->energy;   // arm B 0044e0d9/e0df (NaN gate)
            }
            volatile float eSlot = (float)energyRaw;   // 0044e0cd/e0e5 FST dword [ESP+0x20]
            if (1.0L < energyRaw) {                    // raw ST0 vs 1.0; NaN/equal NO clamp
                eSlot = 1.0f;                          // (TEST AH,0x41; JNZ e0fe)
            }
            // 0044e0fe FCOM dword [slot] + TEST AH,0x1 + JNZ 0x0044e43e: return reloadRatio
            // RAW when C0 (below-or-NaN), else FLD [slot] (0044e10d FSTP ST0 discards
            // reload first). reload stays RAW (M144-56).
            return !(reloadRatio >= (long double)eSlot) ? reloadRatio : (long double)eSlot;
        }

        case 10:
            return ModelScale(this_ptr);

        case 11: {
            float *pSlot = (float *)this_ptr->slotData;
            int32_t res = 1;
            if (pSlot[0] > 0.0f) {
                res = 0;
            }
            return (float)res;
        }

        case 12: {
            float *pSlot = (float *)this_ptr->slotData;
            int32_t res = 1;
            // M143o: 0044e16b/6d FLD [slot+0]/FCOMP [slot+4], 0044e172 TEST AH,0x1 =
            // C0 (BELOW-or-UNORDERED), 0044e175 JZ skips the 0-store -> res = 0 when
            // unordered as well; the ordered `<` left res = 1 on NaN.
            if (x87_c0((long double)pSlot[0], (long double)pSlot[1])) {
                res = 0;
            }
            return (float)res;
        }

        case 13: {
            int32_t res = 1;
            // M143o: 0044e18b/91 FLD [ESI+0xe8]/FCOMP [0x0053c000], 0044e1a1 TEST
            // AH,0x40 = C3 (zero OR UNORDERED), 0044e1a4 JNZ keeps res = 1 -> a NaN
            // channel returns 1.0f; the ordered `!=` returned 0.
            if (!FpuEq(this_ptr->animChannel[3], 0.0f)) {
                res = 0;
            }
            return (float)res;
        }

        case 14:
            if (this_ptr->i150 == 0) {
                return 0.0f;
            }
            return 1.0f;

        case 15: {
            CComponentDef *pDesc = this_ptr->def;
            // M143o: 0044e1e2 FCOMP [def+0x1b4] of energy, 0044e1ea TEST AH,0x41 =
            // C0|C3 (BELOW-or-equal-or-UNORDERED), 0044e1ed JNZ 0x0044e1fd takes the
            // FDIV on that flag state -> a NaN gate value divides; the ordered `<=`
            // returned 1.0f instead.
            if (x87_c0c3((long double)this_ptr->energy, (long double)pDesc->energyGate1b4)) {
                return this_ptr->energy / pDesc->energyGate1b4;
            }
            return 1.0f;
        }

        case 16: {
            CComponentDef *pDesc = this_ptr->def;
            // M143o: 0044e21d FCOMP [def+0x1b4] (EDX = [ESI+0x54c] at 0044e211),
            // 0044e225 TEST AH,0x41 + 0044e228 JNZ 0x0044e3fb (the 0.0 tail) -> the
            // 0.0 answer also on UNORDERED; the ordered `<=` divided instead.
            if (x87_c0c3((long double)this_ptr->energy, (long double)pDesc->energyGate1b4)) {
                return 0.0f;
            }
            return this_ptr->energy / this_ptr->unk554;
        }

        case 17:
        case 18: {
            CFortress *pFort = this_ptr->fortress;
            STornadoNode *pCur = (STornadoNode *)g_pObjListB_5acc08;  // globals.h: CProjectileOrEffect * view
            // volatile: 0044e275 FSTP [ESP+0x14] / 0044e286 FSTP [ESP+0x18], re-read by
            // 0044e298 FSUB [ESP+0x14] / 0044e29e FSUB [ESP+0x18] inside the loop
            volatile float compX = pFort->posX + this_ptr->localPos.x;
            volatile float compZ = pFort->posZ + this_ptr->localPos.z;
            // 0044e265 MOV [ESP+0x8],0x4cbebc20 = 1e8f (m32 constant)
            float minDistSq = 100000000.0f;
            float bestDz = 0.0f;
            float bestDx = 0.0f;
            STornadoNode *pBest = NULL;

            while (pCur != NULL) {
                // 0044e298 FSUB compX-slot / 0044e29e FSUB compZ-slot: operands are the
                // rounded compX/compZ slots; the SUBTRACTED results stay 80-bit (dx is
                // never rounded before use, dz is rounded only by the FST below).
                long double dx = (long double)pCur->m_fWorldX - compX;
                long double dz = (long double)pCur->m_fWorldZ - compZ;
                // 0044e2a6 FST dword [ESP+0x20] = round(dz); 0044e2ac FMUL ST2 squares dx
                // from the 80-bit registers; 0044e2b0 FMUL dword [ESP+0x20] multiplies dz
                // by its OWN rounded copy; 0044e2b4 FADDP, 0044e2b6 FCOM dword [ESP+0x8]
                // compares the unrounded sum with the rounded min slot.
                float rdz = (float)dz;
                // 142-fix-2: 0044e2ac FMUL ST2 (dx80 x dx80, no rounding below 53
                // bit), 0044e2b0 FMUL dword [rdz slot], 0044e2b4 FADDP: the SUM is
                // rounded once (53-bit PC). `a + b` with float temps under
                // -ffloat-store rounds both squares to f32 first and moves the
                // walk's min slot enough to flip the next FCOM (lane case 89:
                // ret -511.0 vs -255.5 at mode 17, min 950303616 vs 1205775232).
                long double sumSq = dx * dx + dz * (long double)rdz;
                // M143o: 0044e2b6 FCOM dword [ESP+0x8] (the rounded min slot) of the
                // unrounded sum, 0044e2bc TEST AH,0x1 = C0 (BELOW-or-UNORDERED),
                // 0044e2bf JZ SKIPS the store -> an unordered sum becomes the new
                // best (FSTP rounds it into the slot); the ordered `<` kept the old.
                if (x87_c0(sumSq, (long double)minDistSq)) {
                    minDistSq = (float)sumSq;   // 0044e2c1 FSTP [ESP+0x8]
                    pBest = pCur;
                    bestDz = rdz;               // 0044e2c5/cf dword copy of the FST slot
                    bestDx = (float)dx;         // 0044e2cb FSTP [ESP+0x10]
                }
                pCur = pCur->m_pNext;
            }

            if (mode == 17) {
                // 0044e365 FLD [0x0053c020] = 1e8f; FSUB [min slot]; FMUL [0x0053c028]
                // = 1e-8f. (Old C used the literals 1000000.0f/0.000001f: both wrong
                // by 100x; fixed against the m32 constants read from 0x0053bfd8+ this
                // session.)
                // 142-fix-2 (lane case 89, 1 ulp: 0x3f7fffc3 vs 0x3f7fffc2):
                // 0044e365 FLD 1e8f, 0044e36b FSUB [min slot], 0044e36f FMUL
                // 1e-8f: the difference (99999635, needs 27 bits) is NOT
                // rounded to f32 between the ops; the float chain double-rounds.
                // M145-47: 1998 RETs that 80-bit product RAW (0044e36f FMUL is
                // followed by POP/POP/ADD/RET at 0044e375-37a, no FSTP): the old
                // trailing (float) cast rounded ST0 - invisible while the hook
                // returned float, visible to the new st.ret_ld arm (selftest
                // case 89 FAIL: orig 48-bit mantissa ffc2a944554000, rebuilt
                // 24-bit ffc30000000000). Return the long double directly.
                return ((long double)RE_GLOBAL(const float, 0x0053c020)
                        - (long double)minDistSq)
                       * (long double)RE_GLOBAL(const float, 0x0053c028);
            }
            if (mode == 18) {
                // 0044e2ed FLD [0x0053bfd8] (pi f), 0044e2f3 FMUL [0x0053c024] (7/18):
                // offset = pi*(7/18) = 1.2217305, rounded to the arg1 slot at 0044e2fb
                // FSTP [ESP+0x20] and re-added from there (0044e33c FADD dword slot).
                // (Old C used kPi*0.5f: wrong constant AND no round trip.)
                volatile float offsetR = (float)((long double)RE_GLOBAL(const float, 0x0053bfd8)
                                                 * (long double)RE_GLOBAL(const float, 0x0053c024));
                // 0044e301 FLD 0.0f or 0044e309-313: PUSH dz slot ([E-0x10], written by
                // 0044e2cf MOV from the FST dword copy) then PUSH dx slot ([E-0xc],
                // 0044e2cb FSTP) -> cdecl arg1 = dx, arg2 = dz (old C had them swapped).
                // The CALL result is NOT rounded: 0044e33a FSUBR ST0,ST1 uses ST0 raw.
                long double targetAngle;
                if (pBest == NULL) {
                    targetAngle = 0.0L;
                } else {
                    targetAngle = FastMath_Atan2(bestDx, bestDz);
                }
                long double facing = (long double)this_ptr->placementAngle      // 0044e324
                                   + (long double)this_ptr->def->angleOffset    // 0044e32a
                                   + (long double)this_ptr->fortress->heading;  // 0044e334
                // 0044e33a FSUBR (target - facing), 0044e33c FADD the ROUNDED offset
                // slot, 0044e340 FSTP [ESP+0x20] rounds relAngle into that slot;
                // 0044e330 LEA ECX,[ESP+0x20] + 0044e346 CALL 0x004adac0 normalize in
                // place; then 0044e34b FLD pi, 0044e351 FADD ST0,ST0 (twoPi80),
                // 0044e353 FDIVR dword [ESP+0x20], 0044e357 FSUB [0x0053bffc] whose
                // bytes are -0.5f -> subtracting it ADDS 0.5 (old C had "- 0.5L").
                // plain float: its address is passed to the normalize call, so g++
                // stores (FSTP = the 0044e340 rounding) and reloads after the call.
                float relAngle = (float)((targetAngle - facing) + (long double)offsetR);
                FastMath_NormalizeAngleRadians(&relAngle);
                long double twoPi = (long double)RE_GLOBAL(const float, 0x0053bfd8)
                                  + (long double)RE_GLOBAL(const float, 0x0053bfd8);
                // M145-47: raw return again - 0044e353 FDIVR dword slot +
                // 0044e357 FSUB dword then POP/RET: ST0 is the unrounded 80-bit
                // result (mode 18 is not armed in the selftest, same fix for
                // consistency of the ST0 seam).
                return (long double)relAngle / twoPi
                     - (long double)RE_GLOBAL(const float, 0x0053bffc);
            }
        }
        /* fallthrough */
        case 19: {
            CFortress *pFort = this_ptr->fortress;
            // 0044e383 FLD [ECX+0x1d68], FMUL [0x0053c02c] = -4.0f; 0044e38f FLD
            // [ECX+0x1d6c], FMUL [0x0053c030] = -9.0f; 0044e39d FSUBR dword [0x1d70]:
            // ST = floatstone - A; 0044e3a5 FSUBP: num = ((floatstone - A) - B) all
            // 80-bit (A = f1d68*(-4), B = f1d6c*(-9); old C used +4.0f/+9.0f: wrong
            // signs), rounded at 0044e3a7 FSTP [ESP+0x20].
            long double A = (long double)pFort->f1d68 * (long double)RE_GLOBAL(const float, 0x0053c02c);
            long double B = (long double)pFort->f1d6c * (long double)RE_GLOBAL(const float, 0x0053c030);
            volatile float num = (float)((long double)pFort->floatstone - A - B);
            // 0044e3b0 FLD [ESP+0x20] (numR reloaded); the CALL 0x00435c90 result is
            // FSTPed at 0044e3b6 to slot [E-0xc] and BOTH the 0044e3ba FCOMP gate and
            // the 0044e3d7 FDIV use that rounded copy; gate = FCOMP + TEST AH,0x1 +
            // JNZ(0x0044e3d3) -> take the division on C0 = below-or-NaN.
            volatile float denom = CFortress_GetFloatstonePointValue(pFort);
            if (!(num >= denom)) {
                return num / denom;   // 0044e3d3 FLD numR; 0044e3d7 FDIV denomR slot
            }
            return 1.0f;              // 0044e3c5 FLD [0x0053bff8]
        }

        case 20:
            // M143o: 0044e05d FLD [fort+0x1d70]/0044e063 FCOMP 1.0f, 0044e06b TEST
            // AH,0x1 (C0 = below-or-UNORDERED) + JNZ 0x0044e438 -> a NaN floatstone
            // returns 0.0f and never re-dispatches as mode 9.
            if (x87_c0((long double)this_ptr->fortress->floatstone, 1.0L)) {
                return 0.0f;
            }
            mode = 9;
            continue;

        case 21:
            if (*(const int32_t *)((const uint8_t *)this_ptr + 0x5dc) == 0) { // 0044e3e3 MOV EAX,[ESI+0x5dc]
                return 0.0f;
            }
            return 1.0f;

        case 22: {
            int32_t res = 1;
            // 0044e409 FLD dword [ESI+0xE0] (= animChannel[1], animChannel at 0xDC
            // per component.h:365); 0044e40f FCOMP dword [0x0053c034] = 0.98f (bytes
            // 48 e1 7a 3f, Ghidra read_memory session 516); 0044e41d FNSTSW AX,
            // 0044e41f TEST AH,0x1, 0044e422 JZ skips the 0-write: res = 0 iff
            // C0 = BELOW-or-UNORDERED, so a NaN channel also returns 0.0f -> model
            // with !(x >= k), same spelling as case 5 (component.cpp:1363).
            // M140t-1: the rebuild compared against 0.001f (diffemu repro 0044dee0).
            if (!(this_ptr->animChannel[1] >= RE_GLOBAL(const float, 0x0053c034))) {
                res = 0;
            }
            return (float)res;
        }
        }
    }
}
RE_REPLACE_SIG(0x0044dee0, CFortressComponent_EvaluateSensorInput, "src/game/component.cpp", "83ec145657");

// 0x0044e4b0: __thiscall(CFortressComponent *this_ptr, uint32_t nActionType), RET 0x4. Executes component trigger action (0..20).
void __attribute__((thiscall)) CFortressComponent_ExecuteTriggerAction(CFortressComponent *this_ptr, uint32_t nActionType)
{
    if (nActionType > 0x14) {
        return;
    }

    switch (nActionType) {
    case 0: {
        float *pSlot = (float *)this_ptr->slotData;
        this_ptr->fortress->attract += pSlot[0];
        return;
    }

    case 2:
    case 3:
        if (this_ptr->isAuthority != 0) {
            uint32_t *pSlot = (uint32_t *)this_ptr->slotData;
            this_ptr->unk3dc = 1;
            this_ptr->unk3e0 = 1;
            this_ptr->unk3ec = pSlot[1];
            this_ptr->unk3e4 = 0;
            this_ptr->flag3e8 = 0;
            this_ptr->unk444 = 1;
        }
        return;

    case 4:
        this_ptr->energy = this_ptr->unk554;
        this_ptr->behaviorTick[this_ptr->curSlot] = 0;
        return;

    case 5: {
        uint32_t flags = this_ptr->specialFlags;
        // M136t chunk 5 (session 534, found by the 0x0044e4b0 self-test, case 34 buffer
        // +0x1dc 1 ULP): the asm FSTP's the product to the dword at 0044e5a9 BEFORE the
        // branch, and the else arm reloads that ROUNDED dword (0044e5d4 FLD dword ptr
        // [ESI + 0x1dc]) to multiply by 0.1 and FSTP again (0044e5ee) - DOUBLE rounding.
        // With the plain COMP_FLOAT store GCC treats it as dead in the else path, keeps
        // the 80-bit product and rounds only once. A volatile float view forces both
        // roundings; the if arm never touches the slot again (FSTP once at 0044e5a9).
        volatile float *pScale1dc = (volatile float *)((uint8_t *)this_ptr + 0x1dc);
        *pScale1dc = ModelScale(this_ptr) * DEF_FLOAT(this_ptr->def, 0x14c);
        float *pSlot = (float *)this_ptr->slotData;
        // scales by 0.1/0.1/10.0 (constants .rdata 0x0053c038/3c/40, Ghidra read_memory
        // THIS session), NOT -1: the old -1.0f folded to FCHS and flipped signed zeros
        // (diff_emulate 0x80000000 vs 0 at [this+0x1dc], 127i-17 session 406).
        if ((flags & 1u) != 0) {                                   // 0044e5a7 TEST DL,AL / 0044e5af JZ
            this_ptr->specialFlags = flags & ~1u;                  // 0044e5b1 AND AL,0xFE / 0044e5b3 MOV [ESI+0x520],EAX
            pSlot[1] = pSlot[1] * k_f0p1_53c038;                   // 0044e5bf-c8 FLD/FMUL 0.1f/FSTP [ESI+0x1d4's +4]
        } else {
            this_ptr->specialFlags = flags | 1u;                   // 0044e5e6 OR EAX,EDX(1) / 0044e5e8 MOV [ESI+0x520],EAX
            *pScale1dc = *pScale1dc * k_f0p1_53c03c; // 0044e5d4-d9 FLD-reload ROUNDED dword + FMUL 0.1f, FSTP 0044e5ee
            pSlot[1] = pSlot[1] * k_f10_53c040;                    // 0044e5f4-5fd FLD/FMUL 10.0f/FSTP
        }
        return;
    }

    case 9: {
        if (this_ptr->isAuthority == 0) {
            return;
        }
        CFortress *pFort = this_ptr->fortress;
        float worldY = pFort->posY;
        float sinYaw = FastMath_Cos(pFort->heading - 3.14159274f * 0.5f);
        float cosYaw = FastMath_Cos(pFort->heading);
        float worldX = sinYaw * this_ptr->localPos.z + cosYaw * this_ptr->localPos.x + pFort->posX;

        float sinYaw2 = FastMath_Cos(pFort->heading - 3.14159274f * 0.5f);
        float cosYaw2 = FastMath_Cos(pFort->heading);
        float worldZ = (cosYaw2 * this_ptr->localPos.z + pFort->posZ) - sinYaw2 * this_ptr->localPos.x;

        SoundSetChannelPos(g_SoundMgr_5b78c8, 0x29, worldX, worldY, worldZ, 0);
        CFortress_ApplyImpactTiltImpulse(this_ptr->fortress, (const float *)&this_ptr->gridX, 10000.0f, 0);

        // 0044e702-13: FLD [ESI+0x558]; FCOMP [ESI+0x554]; TEST AH,0x40 (C3 only); JZ
        // skip -> the hex-damage loop runs when energy == unk554 OR either is NaN
        // (M144-48: was a plain C `==`, false on NaN).
        if (this_ptr->i150 == 0 && FpuEq(this_ptr->energy, this_ptr->unk554)) {
            int32_t hexCoord[2];
            for (hexCoord[1] = 0; hexCoord[1] < 32; ++hexCoord[1]) {
                for (hexCoord[0] = 0; hexCoord[0] < 32; ++hexCoord[0]) {
                    CFortress *pCurFort = this_ptr->fortress;
                    if ((pCurFort->hexFlags[hexCoord[0]][hexCoord[1]] & 0x10000u) != 0) {
                        CFortressComponent *pOther = (CFortressComponent *)(uintptr_t)pCurFort->hexGrid[hexCoord[0]][hexCoord[1]];
                        if (pOther != NULL && pOther->def->voiceCue48 == 0x6b) {
                            continue;
                        }
                        float dmg = *(float *)this_ptr->slotData;
                        ApplyDirectDamageAtHex(pCurFort, hexCoord, dmg, 0);
                    }
                }
            }
        }
        return;
    }

    case 11:
        if (this_ptr->isAuthority != 0) {
            this_ptr->fortress->field178[1] = 10;
        }
        return;

    case 12:
        if (this_ptr->isAuthority != 0) {
            this_ptr->fortress->field178[2] = 10;
        }
        return;

    case 13:
        if (this_ptr->isAuthority != 0) {
            this_ptr->fortress->field178[3] = 10;
        }
        return;

    case 14:
        if (this_ptr->isAuthority != 0) {
            this_ptr->fortress->field178[4] = 10;
        }
        return;

    case 15:
        if (this_ptr->isAuthority == 0) {
            return;
        }
        if ((this_ptr->fortress->scriptAccelCmd2b4 & 0x08) == 0) {
            return;
        }
        if (this_ptr->behaviorTick[7] != 0) {
            return;
        }
        this_ptr->curSlot = 7;
        this_ptr->slotData = (BehaviorWord *)this_ptr->slotBlock[7];
        goto fire_weapon;

    case 17:
        if (this_ptr->isAuthority != 0) {
            this_ptr->unk444 = 1;
        }
        return;

    case 18:
        if (this_ptr->isAuthority != 0) {
            *(uint8_t *)((uint8_t *)this_ptr->fortress + 0x498) += 1;
        }
        return;

    case 19:
        if (this_ptr->behaviorTick[7] != 0) {
            return;
        }
        this_ptr->curSlot = 7;
        this_ptr->slotData = (BehaviorWord *)this_ptr->slotBlock[7];
    fire_weapon: {
        CComponentDef *pDesc = this_ptr->def;
        int handlerIdx = (int)DEF_INT8(pDesc, 0x226);
        int subType = (int)DEF_INT8(pDesc, 0x227);
        WeaponFireHandlerFn pfnFire = (WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[handlerIdx];
        pfnFire(this_ptr, subType, (const uint8_t *)pDesc + 0x214, 0);
        return;
    }

    case 20: {
        if (this_ptr->isAuthority == 0) {
            return;
        }
        CFortress *pFort = this_ptr->fortress;
        float worldY = pFort->posY;
        float sinYaw = FastMath_Cos(pFort->heading - 3.14159274f * 0.5f);
        float cosYaw = FastMath_Cos(pFort->heading);
        float worldX = sinYaw * this_ptr->localPos.z + cosYaw * this_ptr->localPos.x + pFort->posX;

        float sinYaw2 = FastMath_Cos(pFort->heading - 3.14159274f * 0.5f);
        float cosYaw2 = FastMath_Cos(pFort->heading);
        float worldZ = (cosYaw2 * this_ptr->localPos.z + pFort->posZ) - sinYaw2 * this_ptr->localPos.x;

        SoundSetChannelPos(g_SoundMgr_5b78c8, 0x4f, worldX, worldY, worldZ, 0);
        return;
    }

    default:
        return;
    }
}
RE_REPLACE_SIG(0x0044e4b0, CFortressComponent_ExecuteTriggerAction, "src/game/component.cpp", "8b44240483");

// 0x0044ea40: __thiscall(CFortressComponent *this_ptr), RET 0. Returns 2D distance to nearest active terrain feature in g_pBuildingAndTurretObjects (0x005b74c8; name from src/data/globals.h:2842, read at 0044eae5).
// M142b: the original RETs with the FSQRT value still in ST0 (0044eb97: FSQRT result
// is CW-rounded, never a float round-trip; callers do their own FSTP). Declaring the
// return `float` rounded ST0 to 24-bit (fp:47 per 200 at 0x027f under --exact-fp), so
// the rebuild returns `ld` + the hardware fsqrt opcode (x87.h; see its "functions that
// return in ST0 return ld" rule).
ld __attribute__((thiscall)) CFortressComponent_GetDistanceToNearestTerrainFeature(CFortressComponent *this_ptr)
{
    float minDistSq = 1.0e12f;  // 0044ea53 MOV [ESP+0x8],0x5368d4a5 = 1e12f
    CFortress *pFort = this_ptr->fortress;

    // 0044ea43 FLD [0x0053bfd8] (pi f), FMUL [0x0053bfe4] (0.5f): the cos argument.
    // sinYaw1 = 1st CALL 0x004ada30 result: 0044ea7a FSTP [ESP+0xc] rounds it,
    // 0044ea84 FLD reads it back for the multiply -> volatile.
    // cosYaw1 = 2nd CALL result: 0044ea86 FXCH then 0044ea8a FMUL dword [EDI] uses the
    // 80-bit ST0 directly (no m32 trip) -> long double (multiplied by localPos.x).
    volatile float sinYaw1 = FastMath_Cos(pFort->heading - RE_GLOBAL(const float, 0x0053bfd8) * 0x1p-1f);
    long double cosYaw1 = FastMath_Cos(pFort->heading);
    // 0044eab6 FSTP rounds worldX into slot E-0xc; the loop reloads THAT slot at
    // 0044eb53 (FLD [ESP+0x10] = E-0xc) as the FSUB operand -> volatile. (The
    // 0044eb4f reload is worldZ's slot E-0x4, see 0044eaf1 below.)
    volatile float worldX = (float)(sinYaw1 * this_ptr->localPos.z + (long double)cosYaw1 * (long double)this_ptr->localPos.x + pFort->posX);

    // same split for the 3rd/4th CALL 0x004ada30 results: 0044eac8 FSTP + 0044ead5
    // FLD (volatile), and 0044ead2 FMUL from the register (long double).
    volatile float sinYaw2 = FastMath_Cos(pFort->heading - RE_GLOBAL(const float, 0x0053bfd8) * 0x1p-1f);
    long double cosYaw2 = FastMath_Cos(pFort->heading);
    // 0044eaf1 FSTP worldZ into slot E-0x4 / 0044eb4f FLD [ESP+0x18] = E-0x4 in the loop -> volatile.
    volatile float worldZ = (float)((long double)cosYaw2 * (long double)this_ptr->localPos.z + pFort->posZ - sinYaw2 * this_ptr->localPos.x);

    SDynArray *pArr = (SDynArray *)g_pBuildingAndTurretObjects;  // globals.h: CDynArray * view
    int32_t count = (pArr != NULL) ? pArr->nCount : 0;

    for (int32_t i = 0; i < count; ++i) {
        CCollisionObject_Comp **ppElem = NULL;
        if (pArr != NULL) {
            int32_t idx = i;
            if (i < 0) {
                idx = pArr->nCount - 1;
            } else if (i >= pArr->nCount) {
                ppElem = NULL;
                goto deref_elem;
            }
            ppElem = (CCollisionObject_Comp **)((uint8_t *)pArr->pData + idx * pArr->nElemSize);
        }
    deref_elem:
        CEditorPlacedObject *pObj = (*ppElem)->m_pEditorObj;
        // 0044eb29-4d: FCOMP 0.0f + TEST AH,0x40 = C3: skip when f16c or f170
        // is 0 OR unordered (NaN).
        if (pObj->f16c != 0.0f && pObj->f16c == pObj->f16c
            && pObj->f170 != 0.0f && pObj->f170 == pObj->f170) {
            // 0044eb4f-73: worldX - posWorldX14 stays in x87 80-bit (st0), is
            // FST-ROUNDED to a float slot at 0044eb61, then multiplied against
            // the UNROUNDED copy (FMUL [ESP+0xc], 0044eb69); worldZ - posWorldZ1c
            // stays extended and is squared with FMUL ST2 (0044eb6f). long double
            // mirrors that split (float dx*dx would round one step too early).
            long double dx = (long double)worldX - (long double)pObj->posWorldX14;
            long double dz = (long double)worldZ - (long double)pObj->posWorldZ1c;
            float dxRounded = (float)dx;                                   // 0044eb61 FST
            float distSq = (float)(dx * (long double)dxRounded + dz * dz); // eb65-eb73
            // 0044eb75-80: FCOM minDistSq + TEST AH,0x1: C0 = LT or UNORDERED ->
            // store (so a NaN distSq replaces min exactly once, then keeps
            // re-storing itself; FSTP rounds the sum to the float slot).
            if (!(distSq >= minDistSq)) {
                minDistSq = distSq;
            }
        }
    }

    return x87_fsqrt((ld)minDistSq);  // 0044eb97 FSQRT, RET with ST0 (CW-rounded, no float trip)
}
RE_REPLACE_SIG(0x0044ea40, CFortressComponent_GetDistanceToNearestTerrainFeature, "src/game/component.cpp", "83ec14d905");

// 0x0044ebb0: __thiscall(CFortressComponent *this_ptr, float fUnusedRadius, float fRadius, float fStrength), RET 0xc. Applies damage to terrain features in g_pBuildingAndTurretObjects (0x005b74c8; body 0x0044ebb0..0x0044eda0 per Ghidra, reads at 0044ec66/0044ed79) within fRadius.
void __attribute__((thiscall)) CFortressComponent_ApplyRadialTerrainEffect(
    CFortressComponent *this_ptr,
    float fUnusedRadius,
    float fRadius,
    float fStrength)
{
    (void)fUnusedRadius;
    // 0044ebb9/ebbd FLD+FMUL [ESP+0x20] (arg2 slot): r*r in 80-bit; the FSTP pair
    // 0044ebe3 [ESP+0x18] / 0044ebe9 [ESP+0x10] round it TWICE into the outer (E-0x10)
    // and inner (E-0x18) slots, so outer == inner bit-identical: the gate at 0044ed07
    // (FCOMP outer, enter on C0 = LT or NaN) and the 0044ed16 compare (JZ -> fallback
    // only when dist >= inner) always take the MOV-strength path 0044ed21 for passing
    // objects, and the FDIVP fallback (0044ed2b-43) never runs (outer-inner == 0).
    // A NaN distSq also enters both gates (C0) and takes the strength path.
    float outerRadiusSq = fRadius * fRadius;   // 0044ebe3 FSTP [ESP+0x18]
    float innerRadiusSq = outerRadiusSq;       // 0044ebe9 FSTP [ESP+0x10] (2nd rounding)
    CFortress *pFort = this_ptr->fortress;

    // 0044ebb3-ebed: pi f * 0.5f, h - pi h (80-bit, rounded through m32 as the
    // FastMath_Cos argument); the 1st/3rd CALL 0x004ada30 results round through the
    // arg2 slot before the multiply (0044ebfb FSTP [ESP+0x2c] / 0044ec05 FLD, and
    // 0044ec49 FSTP / 0044ec56 FLD), while the 2nd/4th results are multiplied straight
    // from ST0 (0044ec0b FMUL [EDI] x localPos.x, 0044ec53 FMUL [EDI+0x8] x z) -> long double.
    volatile float sinYaw1 = FastMath_Cos(pFort->heading - RE_GLOBAL(const float, 0x0053bfd8) * 0x1p-1f);
    long double cosYaw1 = FastMath_Cos(pFort->heading);
    // 0044ec37 FSTP -> slot E-0xc / loop 0044ecd8 FLD slot E-0xc -> rounded, re-read per object.
    volatile float worldX = (float)(sinYaw1 * this_ptr->localPos.z + (long double)cosYaw1 * (long double)this_ptr->localPos.x + pFort->posX);

    volatile float sinYaw2 = FastMath_Cos(pFort->heading - RE_GLOBAL(const float, 0x0053bfd8) * 0x1p-1f);
    long double cosYaw2 = FastMath_Cos(pFort->heading);
    // 0044ec72 FSTP [ESP+0x20] (slot E-0x4) / loop 0044ecdc FLD -> volatile.
    volatile float worldZ = (float)((long double)cosYaw2 * (long double)this_ptr->localPos.z + pFort->posZ - sinYaw2 * this_ptr->localPos.x);

    SDynArray *pArr = (SDynArray *)g_pBuildingAndTurretObjects;  // globals.h: CDynArray * view
    int32_t count = (pArr != NULL) ? pArr->nCount : 0;
    // The cur-strength slot (0044ed25 MOV [ESP+0x10],EAX) is written by a RAW dword
    // copy of arg3 in the reachable path (0044ed21), a float-store FSTP only in the
    // dead fallback (0044ed43); a local-to-local float copy models the MOV (no FPU
    // conversion). The original leaves the slot uninitialized until 0044ed21 runs;
    // every reachable read is preceded by that MOV (see the prologue gate note),
    // 0.0f is the fixed named value per project rule.
    float curStrength = 0.0f;

    for (int32_t i = 0; i < count; ++i) {
        CCollisionObject_Comp **ppElem = NULL;
        if (pArr != NULL) {
            int32_t idx = i;
            if (i < 0) {
                idx = pArr->nCount - 1;
            } else if (i >= pArr->nCount) {
                ppElem = NULL;
                goto deref_first;
            }
            ppElem = (CCollisionObject_Comp **)((uint8_t *)pArr->pData + idx * pArr->nElemSize);
        }
    deref_first:
        CEditorPlacedObject *pObj = (*ppElem)->m_pEditorObj;
        // 0044ecae-ecbb / 0044ecc1-eccd: FLD obj+0x16c/obj+0x170, FCOMP 0.0f,
        // TEST AH,0x40 (C3 = EQ or NaN) -> JNZ skip.
        if (pObj->f16c != 0.0f && pObj->f16c == pObj->f16c
            && pObj->f170 != 0.0f && pObj->f170 == pObj->f170) {
            // 0044ecd8-ece8: dx/dz subtract the ROUNDED worldX/worldZ slots
            // (0044ecd8 FLD [ESP+0x18], 0044ecdc FLD [ESP+0x20]); the differences stay
            // 80-bit. 0044eced FST [ESP+0x2c] rounds dz; 0044ecf3 FMUL ST2 squares dx
            // from the registers; 0044ecf7 FMUL dword [ESP+0x2c] multiplies dz by its
            // OWN rounded copy; 0044ecfb FADDP and 0044ecfd FSTP [ESP+0x2c] = round(dist)
            // is what both gate compares (0044ed07 FCOMP [E-0x10] outer / 0044ed16
            // FCOMP [E-0x18] inner) and the fallback see.
            long double dx = (long double)worldX - (long double)pObj->posWorldX14;
            long double dz = (long double)worldZ - (long double)pObj->posWorldZ1c;
            float rdz = (float)dz;                                // 0044eced FST
            float distSq = (float)(dx * dx + dz * (long double)rdz); // ecfd FSTP
            // 0044ed10 JZ skips only when C0 = 0, so a NaN distSq ENTERS (as does the
            // 0044ed1f inner compare): !(a >= b) models FCOMP + TEST AH,0x1 + JZ.
            if (!(distSq >= outerRadiusSq)) {
                if (!(distSq >= innerRadiusSq)) {
                    curStrength = fStrength;   // 0044ed21/ed25 raw dword MOV; a local-to-local float copy keeps the bits
                } else {
                    // Never taken in the original (inner == outer exactly); kept for
                    // the asm fallback 0044ed2b-43: (dist-inner)/(outer-inner) with the
                    // slot values, cur-slot read with FSUBR [E-0x14], result FSTP'd back.
                    curStrength = curStrength - (distSq - innerRadiusSq) / (outerRadiusSq - innerRadiusSq);
                }

                CCollisionObject_Comp **ppTarget = NULL;
                if (pArr != NULL) {
                    int32_t idx2 = i;
                    if (i < 0) {
                        idx2 = pArr->nCount - 1;
                    } else if (i >= pArr->nCount) {
                        ppTarget = NULL;
                        goto deref_second;
                    }
                    ppTarget = (CCollisionObject_Comp **)((uint8_t *)pArr->pData + idx2 * pArr->nElemSize);
                }
            deref_second:
                // 0044ed6c MOV ECX,[E-0x14]; 0044ed70 PUSH ECX (raw strength dword); CALL 0x00493250
                FwdDamage(*ppTarget, &pObj->posWorldX14, curStrength);
                pArr = (SDynArray *)g_pBuildingAndTurretObjects;
            }
        }
    }
}
RE_REPLACE_SIG(0x0044ebb0, CFortressComponent_ApplyRadialTerrainEffect, "src/game/component.cpp", "83ec18d905");

// ---------------------------------------------------------------------------
// I115 chunk 1 (M100a): CFortressComponent_Dtor 0x0043f730, __thiscall(ECX =
// component), RET 0 (SUB ESP,0x38 / PUSH EBX,EBP,ESI,EDI sig "83ec385355").
// Body read against decomp/strat_all.asm 0x0043f730..0x004403c9 THIS session.
// Destroys one fortress component: unlinks it from fortress+0x3d8c/0x3d90,
// notifies stats/net/script-VM/projectiles/all fortresses, records a repair-
// queue blueprint (fort+0x528/queue530 entry, 0x58 bytes), spawns floatstone
// debris + surface/particle effects, clears the occupied-hex cells, rebuilds
// the power grid, applies splash damage over the hex border, frees the tile
// lists / conduit set / buffers, runs the def destroy-callback, removes the
// net-id hash node, frees the net-param array and sub-object 0x120.
// NOT self-testable: vtable calls, CRT free chain, live globals (fortress.cpp:6849
// already flagged the 0x004352e0 caller "NOT TESTABLE").
// ---------------------------------------------------------------------------

// ---- external callees (all VAs seen in this function's asm THIS session) ----
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)  // // PUSH/CALL/ADD ESP,4 idiom throughout
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // PUSH 0x1c/0x100, ADD ESP,4
#define NullSub_DebugLogStub         RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200) // 0043f78a CALL, ADD ESP,0x18 (6 args)
#define CNetEntityProxy_SendSubObjectAction_22 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *pNetProxy, CFortressComponent *), 0x004027f0) // 0043f7a9 RET 4 (net_sync.cpp rebuilt body)
#define CFortress_RecalculateAggregateStats \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429680)               // 0043f7fc ECX=fort, RET 0
#define CFortress_OnExternalComponentDestroyed \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, CFortressComponent *), 0x00435ed0) // 0043f80e RET 4 (fortress.cpp:7174)
#define Proj_OnComponentDestroyed \
    RE_FUNC(void (__attribute__((thiscall)) *)(CProjectileOrEffect *, CFortressComponent *), 0x00466990) // 0043f835 RET 4 (projectile.cpp:175)
#define CScriptVM_ClearComponentReferences \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pVM, CFortressComponent *), 0x004bacf0) // 0043f847 ECX=[0x005bdeac], RET 4
#define CGameStatsScreen_GetActiveSlotOrDefault \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, uint32_t, uint8_t), 0x0051bc00) // 0043f890 RET 8
#define CGameStatsScreen_RecordFortValueDamage \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint8_t, uint8_t, int32_t), 0x0051b9f0) // 0043f8db RET 0xc (slot pushes keep stale high bytes; callee reads bytes - st_stats 0x0051b9f0 self-test)
#define CGameStatsScreen_RecordUnitDestruction \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint8_t, uint8_t, int32_t), 0x0051b850) // 0043f905 RET 0xc
#define CUiFortressNode_InsertRepairSlotNodeSorted \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *pUiNode, CFortress *, int32_t nBpIdx), 0x00483440) // 0043fa74 RET 8 (world.cpp:12140)
// (FastMath_Cos is already defined at line 1106 of this file: float stdcall, RET 4)
#define FloatstoneBurst \
    RE_FUNC(void (__attribute__((fastcall)) *)(uint32_t chunkECX, uint32_t varEDX,     \
             float x, float y, float z, float amount, uint32_t mat), 0x0046b120)      // 0043fb9e/0043fbd2/0043fc06; ECX 0x10000/0x20000/0x40000, EDX 0/1/2; RET 0x14
// Stack order per 0043fb83 MOV ECX,[ESP+0x1c] (slot E-0x2c)..9e: [ESP]=EBX=x ([ESP+0x30] FSTP 0043fb4a), [+4]=EDI=y ([+0x34]
// 0043fb74), [+8]=EBP=z ([+0x38] 0043fb68), PUSH ECX=amount, PUSH 0 = mat (NULL, first push).
#define SpawnHexSurfaceEffect \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int32_t nArchIdx, float x, float y, float z), 0x0046b6e0) // 0043fdab RET 0x10
#define ParticleSpawnBurst \
    RE_FUNC(void (__attribute__((fastcall)) *)(uint32_t groupECX, int32_t countEDX,    \
             float p1, uint32_t p2, float p3, int32_t idx, uint32_t mat), 0x0046ae40)  // 0043fdd4 ECX=0 EDX=8, RET 0x14 (projectile.cpp:2197 keeps p2 as raw float bits)
#define CFortress_SelectHighestPriorityRepairBlueprint \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429d20)               // 0043fcbd RET 0
#define CFortress_ValidateRepairBlueprints \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429bf0)               // 0043fcc2 RET 0 (d3dapp.cpp:14570)
#define CFortressComponent_RebuildAdjacentComponentSet \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x004403f0)      // 0043fdfd/0043ff52 ECX may be NULL
#define CFortress_DestroyHexAndCheckCalving \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, const int32_t *hexPair,    \
             int32_t a2, int32_t a3, int32_t a4, int32_t nDamageType, void *attacker,  \
             int32_t a8), 0x0042e340)                                                 // 0043fe87 RET 0x1c
#define CFortress_AddResources \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, float fOre, float fFloatstone, float fCrystal), 0x0043b430) // 0043feb6 RET 0xc (def cost dwords; fortress.cpp:10270)
#define CFortressInfluenceGrid_RemoveUnitInfluence \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pGrid, CFortressComponent *), 0x004352e0) // 0043ff73 ECX = fort+0x1d80, RET 4 (fortress.cpp:6989)
#define CFortress_UpdateMaxStructureHeight \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00435c00)               // 0043ffae RET 0 (fortress.cpp:6806)
#define CPowerGridManager_BuildConnectedGroups \
    RE_FUNC(void (__attribute__((thiscall)) *)(PowerGridManager *, void *pAllComponents), 0x004433c0) // 004400c8 RET 4
#define CFortress_ApplyDamageToHexRecursive \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *, int32_t hexX, int32_t hexY, \
             int32_t damage, int32_t nDamageType, uint32_t slotDword), 0x0049d3c0)      // 00440248 RET 0x14
#define CFortressComponent_FreeNetParamArray \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x004201f0)      // 00440385 RET 0 (d3dapp.cpp:7430)

// ---- globals not in globals.h (VAs from this function's asm) ----
typedef DWORD (__stdcall *TimeGetTimeFn_t)(void);
#define g_pfnTimeGetTime_6007b0        timeGetTime           // 0043f9ba CALL [0x006007b0]
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
typedef void (__attribute__((thiscall)) *ComponentDestroyCallbackFn)(CFortressComponent *);
// g_apComponentDestroyCallbacks_546738 moved to globals.h (D11; 004402e3 CALL [EDX*4+0x546738]).

// FCOMP 0.0 / TEST AH,0x40 / JNZ pattern: skip when equal OR unordered, i.e.
// continue only for an ORDERED non-zero value (NaN must skip, C != would not).
static inline bool fOrderedNonZero(float v) { return v != g_fZero_53beb4 && v == v; }

void __attribute__((thiscall)) CFortressComponent_Dtor(CFortressComponent *this_ptr)
{
    CComponentDef *def = this_ptr->def;

    // 0043f73f-4f: FLD [def+0xc]; FCOMP qword [0x0053bec0]; TEST AH,0x1 (C0 = less
    // or unordered) JNZ keep -> clear only when ordered AND >= 11.0 (NaN keeps).
    if ((double)def->fSize0c >= k_dCategoryMin11_53bec0)
        this_ptr->unk3e4 = 0;

    if ((g_bDebugLogFlags_574b4c & 1) != 0) {                     // 0043f759-8f
        NullSub_DebugLogStub(g_szDestroyUnitFmt, def->pszName0,  // [def+0] 0043f781
                             this_ptr->gridX, this_ptr->gridZ,   // +0x5cc/+0x5d0
                             this_ptr->fortress->name2ed,        // fort+0x2ed
                             this_ptr->fortress->fortIndex24);   // fort+0x24
    }

    if (this_ptr->isAuthority != 0 && g_NetSession_574644 != NULL) {   // 0043f792-af
        CNetEntityProxy_SendSubObjectAction_22(this_ptr->fortress->netProxy, this_ptr);
    }

    {   // unlink from fort->componentCount/component array (0043f7b4-0043f7f6);
        // shift loop re-reads the CURRENT count (MOV EDX,[ECX+4] 0043f7ec)
        int32_t nTotal = this_ptr->fortress->componentCount;
        if (nTotal > 0) {
            CFortressComponent **pp = this_ptr->fortress->components3d90;
            int32_t idx = 0;
            for (;;) {
                if (this_ptr == *pp) {
                    idx++;
                    if (idx < nTotal) {
                        do {
                            CFortressComponent *mv = this_ptr->fortress->components3d90[idx];
                            this_ptr->fortress->components3d90[idx - 1] = mv;
                            idx++;
                        } while (idx < this_ptr->fortress->componentCount);
                    }
                    this_ptr->fortress->componentCount--;
                    break;
                }
                idx++;
                pp++;
                if (idx >= nTotal)
                    break;
            }
        }
    }

    CFortress_RecalculateAggregateStats(this_ptr->fortress);      // 0043f7f6

    for (CFortress *fort = g_pEntityListHead_574c80; fort != NULL; fort = fort->next)
        CFortress_OnExternalComponentDestroyed(fort, this_ptr);   // 0043f80b

    if (this_ptr->obj_144 != NULL) {                              // 0043f819-25
        void **vtable = *(void ***)this_ptr->obj_144;
        ((void (__attribute__((thiscall)) *)(void *))vtable[0x54 / 4])(this_ptr->obj_144);
    }

    for (CProjectileOrEffect *proj = g_pObjListA_5acc40; proj != NULL; proj = proj->next)
        Proj_OnComponentDestroyed(proj, this_ptr);                // 0043f832

    CScriptVM_ClearComponentReferences(g_MissionScriptVM_5bdeac, this_ptr); // 0043f840

    // Occupied-tile count snapshot (0043f84c-59 -> frame [E0+0x10]): EVERY later
    // tile loop bound uses this value, never a re-read.
    const int32_t nOccupied = this_ptr->tiles53c->count;

    if (this_ptr == g_pHoveredComponent)                          // 0043f852-62
        g_pHoveredComponent = NULL;

    int32_t bAddedBlueprint = 0;                                  // frame [E0+0x14]

    if (this_ptr->unk3dc != 0) {                                  // 0043f868 JZ -> refund
        if (g_GameStats_5bc4a8 != NULL &&
            CGameStatsScreen_GetActiveSlotOrDefault(g_GameStats_5bc4a8,
                (uint32_t)this_ptr->isAuthority,                  // PUSH [ESI+0x624] 0043f888
                (uint8_t)this_ptr->ownerPlayer) != 0) {           // PUSH byte [ESI+0x3f9]
            this_ptr->fortress->b12c = (int8_t)this_ptr->pad_3f8; // 0043f89f-a5 byte copy
            if (this_ptr == this_ptr->fortress->coreComponent) {  // 0043f8b1 fort+0xbc
                // MOVSX word [def+0x48] (voiceCue48 slot) SUB 7 at 0043f8c5-8d
                CGameStatsScreen_RecordFortValueDamage(
                    g_GameStats_5bc4a8, (uint8_t)this_ptr->ownerPlayer,
                    (uint8_t)this_ptr->pad_3f8,
                    (int32_t)def->voiceCue48 - 7);
            } else {
                // 0043f8e8: FLD dword [def+0x28]; CALL __ftol 0x005283d0 (truncates)
                int32_t nVal = x87_ftol((long double)def->maxHealth28);
                CGameStatsScreen_RecordUnitDestruction(
                    g_GameStats_5bc4a8, (uint8_t)this_ptr->ownerPlayer,
                    (uint8_t)this_ptr->pad_3f8, nVal);
            }
        }

        if (this_ptr->unk3dc != 0) {                              // re-test 0043f90a
            CFortress *fort = this_ptr->fortress;
            if (fort == this_ptr->ownerFortress &&                // 0043f922 [ESI+0x3f4]
                this_ptr->unk3e4 != 0 &&                          // 0043f92a
                this_ptr != fort->coreComponent) {                // 0043f936
                // repair-queue blueprint entry (0043f942-0043fa9f):
                // EDI = idx; byte offset = idx*0x58 (LEA/LEA/SHL 0x0043f95a-60)
                int32_t nBpIdx = fort->queueCount528;
                bAddedBlueprint = 1;
                SRepairQueueItem *bp =
                    (SRepairQueueItem *)(fort->queue530 + (size_t)nBpIdx * 0x58);
                bp->compDef = def;                                // 0043f963
                bp->u04 = 0;                                      // 0043f970
                bp->u0c = (uint32_t)this_ptr->gridX;              // 0043f983 [ESI+0x5cc]
                bp->u10 = (uint32_t)this_ptr->gridZ;              // 0043f990 [ESI+0x5d0]
                // 0043f99d: DWORD copy [ESI+0x5c8] -> entry+0x08 (spans b08+pad):
                memcpy((char *)bp + 0x08, &this_ptr->placement5c8, 4);
                uint32_t dwStamp;                                 // 0043f9aa-c6
                if (g_ClockPauseCount_5bd960 != 0)
                    dwStamp = g_ClockPausedAt_5bd964;
                else
                    dwStamp = g_pfnTimeGetTime_6007b0() - g_ClockBaseTick_5bd968;
                bp->u14 = dwStamp;
                // entry+0x18/0x1c/0x20 = comp 0x180/0x15c/0x194 dwords (0043f9d3-05;
                // 0x18 spans b18+pad_19 so copy as one 12-byte block):
                {
                    uint32_t tail[3] = { (uint32_t)this_ptr->i180,
                                         this_ptr->selectionFlags,
                                         (uint32_t)this_ptr->i194 };
                    memcpy((char *)bp + 0x18, tail, sizeof tail);
                }
                memcpy(bp->apComps, this_ptr->targetQueue,        // 8 dwords 0043fa05-2f
                       sizeof this_ptr->targetQueue);
                memcpy(bp->au44, &this_ptr->f52c, sizeof bp->au44); // 4 dwords 0043fa31-54
                fort = this_ptr->fortress;
                // UI slot node: camera controller [0x005bde80]+0x04 == fortress, NO
                // null guard on the camera pointer (0043fa56-65); node = fort+0x18.
                if (*(CFortress **)((char *)g_pCameraController_5bde80 + 0x04) == fort &&
                    fort->hud18 != NULL)
                    bp->node54 = CUiFortressNode_InsertRepairSlotNodeSorted(
                        fort->hud18, fort, nBpIdx);
                else
                    bp->node54 = NULL;
                this_ptr->fortress->queueCount528++;              // 0043fa99
            } else {
                bAddedBlueprint = 0;
            }

            if (this_ptr->isAuthority != 0) {                     // 0043faa5 debris
                float fOre = def->fDebrisOre1c;                   // [def+0x1c]
                float fEnergy = def->fDebrisEnergy20;             // [def+0x20]
                float fCrystal = def->fDebrisCrystal24;           // [def+0x24]
                CFortress *fort2 = this_ptr->fortress;
                // M138k x87expr.py audit (session 541), was WRONG here before:
                // the CALL Cos(heading) at 0043fadb leaves ST0; 0043faf8 FSTP dword
                // puts that first cos in slot E-0x28, but 0043fb0f FST OVERWRITES the
                // slot with the rounded Cos(heading - pi/2) and the two register
                // copies of the first cos die at the FSTP ST0 pops. x87expr (K4):
                //   0043fb4a slot[E-0x18] = ((ret_0043fb00 * [ESI+0x8])
                //                           + (slot[E-0x28] * [ESI])) + [EDI+0x1fc]
                //   0043fb68 slot[E-0x10] = ((slot[E-0x28] * [ESI+0x8])
                //                           - (slot[E-0x28] * [ESI])) + [EDI+0x200]
                //   0043fb74 slot[E-0x14] = (([EDI+0x294] + [ESI+0x4]) - g_0053bec8)
                // The ROUND-TRIPPED cos(h-pi/2) multiplies localPos.x in fX and BOTH
                // components in fZ (the old C used cos(heading) there); only fX's
                // z-term uses the unrounded ST0. cos(heading) is dead code in 1998.
                // (M140h-2, THIS session: CORRECTED by runtime replay of the 1998
                // bytes themselves - watchpoint + argument probes on 0x0043f730 snaps
                // 2425/2491/2505, scratch/tmp.py. x87expr labels the fZ multipliers
                // "slot[E-0x28]" = the value AFTER the 0043fb0f FST overwrite, but
                // 0043fb05/fb09 FLD [E-0x28] push the cos(heading) copies BEFORE that
                // overwrite, and one of those pushed items reaches the fZ store, the
                // other fX's px term. Numbers (px=0,pz=4.347447,fortX=-603.323853,
                // fortZ=1020.281067, cos(heading)=0.9885497, cos(heading-pi/2)=
                // 0.1512810): fZ_orig = 1024.578735 = fortZ + 0.9885497*pz (NOT
                // + cos(h-pi/2)*pz = 1020.9388 as the old C made it, the -3.64 the
                // replay flagged); fX_orig at snap 2491 (px=2.51, pz=0,
                // cos(h)=0.9989829, cos(h-pi/2)=0.0456201) = -595.953857 = fortX +
                // 0.9989829*px (NOT + 0.0456201*px = -598.3468, the -2.39 flagged);
                // fZ_orig at 2491 keeps the ROUNDED cos(h-pi/2) for its px term
                // (= NEW's 1038.043823, rock cells equal there); snap 2505 fZ =
                // fortZ + 0.9989829*pz - 0.0456201*px = 1042.386844 (rock delta
                // 4.15 = exactly this difference). So cos(heading) is NOT dead:
                //   fX = cos2ext*pz + cos1r*px + [EDI+0x1fc]   (0043fb4a)
                //   fZ = cos1r*pz  - cos2r*px + [EDI+0x200]    (0043fb68)
                // cos1r = the FSTP'd rounded cos(heading) (slot E-0x28 at 0043faf8,
                // FLD'd at 0043fb05/09), cos2ext the unrounded second-Cos ST0, cos2r
                // its FST-rounded copy (0043fb0f).)
                long double dCos1 = (long double)FastMath_Cos(fort2->heading);   // 0043fadb
                float cos1r = (float)dCos1;            // slot E-0x28 via 0043faf8 FSTP
                long double dSin = (long double)FastMath_Cos(
                    (float)((long double)fort2->heading
                           - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
                volatile float fSinSlot = (float)dSin;            // slot E-0x28 at 0043fb0f
                float fX = (float)(dSin * (long double)this_ptr->localPos.z
                                   + (long double)cos1r * (long double)this_ptr->localPos.x
                                   + (long double)fort2->posX);
                float fY = (float)((long double)fort2->posY + (long double)this_ptr->localPos.y
                                   - (long double)k_fNegHalf_53bec8);
                float fZ = (float)((long double)cos1r * (long double)this_ptr->localPos.z
                                   - (long double)fSinSlot * (long double)this_ptr->localPos.x
                                   + (long double)fort2->posZ);
                if (fOrderedNonZero(fOre))
                    FloatstoneBurst(0x10000, 0, fX, fY, fZ, fOre, 0);
                if (fOrderedNonZero(fEnergy))
                    FloatstoneBurst(0x20000, 1, fX, fY, fZ, fEnergy, 0);
                if (fOrderedNonZero(fCrystal))
                    FloatstoneBurst(0x40000, 2, fX, fY, fZ, fCrystal, 0);
            }

            {   // clear occupied hexes, built path (0043fc0b-0043fcad)
                uint32_t *hexFlags = &this_ptr->fortress->hexFlags[0][0];
                for (int32_t i2 = 0; i2 < nOccupied; i2++) {
                    SComponentTileList *tl = this_ptr->tiles53c;  // re-read per iteration
                    uint32_t hx = tl->xFlags[i2] & 0x3fu;
                    int32_t hy = tl->yCoords[i2];
                    uint32_t cell = (hx << 5) + (uint32_t)hy;
                    if ((tl->xFlags[i2] & 0x40u) != 0) {          // terrain entry
                        hexFlags[cell] &= 0xff7fffffu;            // 0043fc58
                    } else {
                        ((int32_t *)this_ptr->fortress->hexGrid)[cell] = 0;      // 0043fc6d
                        ((float *)this_ptr->fortress->hexHeights6784)[cell] = 0.0f; // 0043fc7a
                        if (bAddedBlueprint != 0)
                            hexFlags[cell] |= 0x01000000u;        // 0043fc98
                    }
                }
            }

            if (bAddedBlueprint != 0)                             // 0043fcad
                CFortress_SelectHighestPriorityRepairBlueprint(this_ptr->fortress);
            else
                CFortress_ValidateRepairBlueprints(this_ptr->fortress);

            if (this_ptr->isAuthority != 0) {                     // 0043fcc7 surface effect
                CFortress *fort2 = this_ptr->fortress;
                // M138k x87expr.py audit, same slot-overwrite quirk as the debris
                // block above (0043fcf6 CALL leaves ST0; 0043fd13 FSTP stores it to
                // slot E-0x24; 0043fd2a FST overwrites that slot with the rounded
                // Cos(heading - pi/2); x87expr:
                //   0043fd84 slot[E-0x18] = ((ret_0043fd1b * slot[E-0x4])
                //                           + (slot[E-0x24] * slot[E-0xc])) + [EDI+0x1fc]
                //   0043fd95 slot[E-0x10] = ((slot[E-0x24] * slot[E-0x4])
                //                           - (slot[E-0x24] * slot[E-0xc])) + [EDI+0x200]
                //   0043fd9f slot[E-0x14] = (([EDI+0x294] + slot[E-0x8]) - g_0053bec8)
                // (M140h-2: corrected like the debris block - the pushed FLD copies
                // of the PRE-overwrite cos(heading) are the multiplier of localPos.x
                // in fX and of localPos.z in fZ; see the long comment there and
                // FABLE_QUEUE Q120. The particle chunk bases this session follow the
                // same fZ = cos1r*pz - cos2r*px + fort+0x200: at snap 2425 the
                // ParticleSpawnBurst base is fZ_true-2 = 1022.578735 on the 1998 side
                // (the old C made it 1018.938782).)
                long double dCos1 = (long double)FastMath_Cos(fort2->heading);   // 0043fcf6
                float cos1r = (float)dCos1;            // slot E-0x24 via 0043fd13 FSTP
                long double dSin = (long double)FastMath_Cos(
                    (float)((long double)fort2->heading
                           - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
                volatile float fSinSlot = (float)dSin;            // slot E-0x24 at 0043fd2a
                float fX = (float)(dSin * (long double)this_ptr->localPos.z
                                   + (long double)cos1r * (long double)this_ptr->localPos.x
                                   + (long double)fort2->posX);
                float fY = (float)((long double)fort2->posY + (long double)this_ptr->localPos.y
                                   - (long double)k_fNegHalf_53bec8);
                float fZ = (float)((long double)cos1r * (long double)this_ptr->localPos.z
                                   - (long double)fSinSlot * (long double)this_ptr->localPos.x
                                   + (long double)fort2->posZ);
                uint32_t uY;                                      // ParticleSpawnBurst p2
                memcpy(&uY, &fY, sizeof uY);                      // keeps raw float bits
                SpawnHexSurfaceEffect(this_ptr->fortress, 0x4f,
                                      this_ptr->localPos.x, this_ptr->localPos.y,
                                      this_ptr->localPos.z);      // 0043fda6 PUSH 0x4f
                ParticleSpawnBurst(0, 8, fX, uY, fZ, 0, 0);       // 0043fdd4
            }

            {   // notify adjacent components (0043fdd9-05; NO null guard on 0x544)
                CComponentConduits *adj = this_ptr->conduits544;
                int32_t nAdj = adj->count;
                for (int32_t i2 = 0; i2 < nAdj; i2++) {
                    CFortressComponent *nb =
                        (i2 < this_ptr->conduits544->count)     // re-read bound
                        ? this_ptr->conduits544->list[i2] : NULL;
                    CFortressComponent_RebuildAdjacentComponentSet(nb);
                }
            }

            if (this_ptr->unk3e0 != 0 &&                          // 0043fe07-3d
                this_ptr->isAuthority != 0 &&
                (this_ptr->fortress->flags & 0x100u) != 0 &&
                nOccupied > 0) {
                for (int32_t i2 = 0; i2 < nOccupied; i2++) {
                    SComponentTileList *tl = this_ptr->tiles53c;
                    int32_t hexPair[2];
                    hexPair[1] = tl->yCoords[i2];                // ECX 0043fe54
                    hexPair[0] = (int32_t)(tl->xFlags[i2] & 0x3fu);
                    if ((tl->xFlags[i2] & 0x40u) == 0) {         // 0043fe65 TEST/JNZ
                        // attacker dword keeps the stale high bytes of yCoords[i]
                        // (0043fe54 MOV ECX,[y] / 0043fe6b MOV CL,[ESI+0x3f8]):
                        uint32_t attacker =
                            ((uint32_t)hexPair[1] & 0xffffff00u) |
                            (uint32_t)(uint8_t)this_ptr->pad_3f8;
                        CFortress_DestroyHexAndCheckCalving(
                            this_ptr->fortress, hexPair, 1, 1, 1, 0,
                            (void *)(uintptr_t)attacker, 0);
                    }
                }
            }

            goto LABEL_TAIL_JOIN;                                 // 0043fe91
        }
    }

    {   // un-built path (0043fe96-0043ff5a)
        if (this_ptr->flag3e8 != 0) {                             // 0043fe96 refund
            CFortress_AddResources(this_ptr->fortress, def->cost10, def->cost14,
                                   def->cost18);
        }
        uint32_t *hexFlags = &this_ptr->fortress->hexFlags[0][0];
        for (int32_t i2 = 0; i2 < nOccupied; i2++) {              // 0043febb (EBX bound)
            SComponentTileList *tl = this_ptr->tiles53c;
            uint32_t hx = tl->xFlags[i2] & 0x3fu;
            int32_t hy = tl->yCoords[i2];
            uint32_t cell = (hx << 5) + (uint32_t)hy;
            if ((tl->xFlags[i2] & 0x40u) != 0)
                hexFlags[cell] &= 0xff7fffffu;                    // 0043ff00
            else {
                ((int32_t *)this_ptr->fortress->hexGrid)[cell] = 0;
                ((float *)this_ptr->fortress->hexHeights6784)[cell] = 0.0f;
            }
        }
        {   // adjacent notify again, fresh bound (0043ff2e-5a)
            CComponentConduits *adj = this_ptr->conduits544;
            int32_t nAdj = adj->count;
            for (int32_t i2 = 0; i2 < nAdj; i2++) {
                CFortressComponent *nb =
                    (i2 < this_ptr->conduits544->count)
                    ? this_ptr->conduits544->list[i2] : NULL;
                CFortressComponent_RebuildAdjacentComponentSet(nb);
            }
        }
    }

LABEL_TAIL_JOIN:                                                  // 0x0043ff5c
    if (this_ptr->tiles540 != NULL) {                             // 0043ff5c-73
        CFortressInfluenceGrid_RemoveUnitInfluence(
            (char *)this_ptr->fortress + 0x1d80, this_ptr);       // ADD ECX,0x1d80
        SComponentTileList *tl = this_ptr->tiles540;              // re-read 0043ff78
        if (tl != NULL) {
            if (tl->ownsArrays != 0) {                            // 0043ff82
                Mem_Free(tl->xFlags);
                Mem_Free(tl->yCoords);
            }
            Mem_Free(tl);
        }
    }

    CFortress_UpdateMaxStructureHeight(this_ptr->fortress);       // 0043ffa8

    {   // destroy the old power grid (0043ffb3-00440035): per group free items
        // then the group, then free +0x08/+0x0c/+0x10/+0x14/+0x18 and the object
        PowerGridManager *old = this_ptr->fortress->powerGridMgr3d94;
        if (old != NULL) {
            for (int32_t i2 = 0; i2 < old->groupCount04; i2++) {   // bound re-read per loop
                void *grp = old->groups08[i2];
                if (grp != NULL) {
                    Mem_Free(*(void **)((char *)grp + 0x08));
                    Mem_Free(grp);
                }
            }
            Mem_Free(old->groups08);
            Mem_Free(old->sumPowerGen0c);
            Mem_Free(old->sumMaxBattery10);
            Mem_Free(old->sumMaxPriDemand14);
            Mem_Free(old->sumMaxSecDemand18);
            Mem_Free(old);
        }
        PowerGridManager *mgr = (PowerGridManager *)Mem_Alloc(0x1c);   // 00440038
        if (mgr != NULL) {
            mgr->groupCount04 = 0;                                // 0044004d
            mgr->capacity00 = 0x40;                               // 00440054
            mgr->groups08 = (void **)Mem_Alloc(0x100);
            mgr->sumPowerGen0c = (float *)Mem_Alloc(0x100);
            mgr->sumMaxBattery10 = (float *)Mem_Alloc(0x100);
            mgr->sumMaxPriDemand14 = (float *)Mem_Alloc(0x100);
            mgr->sumMaxSecDemand18 = (float *)Mem_Alloc(0x100);
        } else {
            mgr = NULL;
        }
        this_ptr->fortress->powerGridMgr3d94 = mgr;               // 004400a9
        CPowerGridManager_BuildConnectedGroups(
            this_ptr->fortress->powerGridMgr3d94,                 // re-read 004400b5
            (void *)((char *)this_ptr->fortress + 0x3d88));       // LEA ECX,[EAX+0x3d88]
    }

    {   // free the conduit/adjacency set (004400cd-0e9)
        CComponentConduits *adj = this_ptr->conduits544;
        if (adj != NULL) {
            Mem_Free(adj->list);
            Mem_Free(adj);
        }
    }

    if (this_ptr->buf620 != NULL)                                 // 004400ec
        Mem_Free(this_ptr->buf620);

    {   // splash damage over the occupied-hex border (004400ff-00440298).
        // FLD dword [ESI+0x3ec]: the slot is an int32 in component.h; read bits.
        float fSplash;
        memcpy(&fSplash, &this_ptr->unk3ec, sizeof fSplash);
        if (fOrderedNonZero(fSplash) && this_ptr->unk3dc != 0 &&
            this_ptr->unk3e0 != 0 && this_ptr->isAuthority != 0) {
            // 00440144-5d: ftol(splash*[0x0053becc]) THEN signed IDIV by
            // nOccupied*6 - with nOccupied == 0 the ORIGINAL faults at IDIV
            // 0x0044015b; the C division traps the same way (runtime divisor).
            int32_t nTotal = x87_ftol((long double)fSplash *
                                      (long double)k_fSplashScale_53becc);
            int32_t nPerEdge = nTotal / (nOccupied * 6);
            int32_t nPool = 0;
            if ((this_ptr->fortress->flags & 0x100u) != 0 && nOccupied > 0) {
                uint32_t *hexFlags = &this_ptr->fortress->hexFlags[0][0];
                int32_t *hex4784 = &this_ptr->fortress->hexFlags4784[0][0];
                for (int32_t i2 = 0; i2 < nOccupied; i2++) {
                    SComponentTileList *tl = this_ptr->tiles53c;
                    uint32_t hx = tl->xFlags[i2] & 0x3fu;         // EBP (stale-high base)
                    int32_t hy = tl->yCoords[i2];                 // EBX
                    uint32_t cell = (hx << 5) + (uint32_t)hy;
                    if (hex4784[cell] != 0) {                     // 004401c3
                        for (int32_t dir = 0; dir < 6; dir++) {   // 004401d1 jump table
                            int32_t dX = 0, dY = 0;
                            switch (dir) {
                            case 0: dX = -1; break;
                            case 1: dY = -1; if (((uint32_t)hy & 1u) == 0) dX = -1; break;
                            case 2: dY = -1; if (((uint32_t)hy & 1u) != 0) dX = 1;  break;
                            case 3: dX = 1;  break;
                            case 4: dY = 1;  if (((uint32_t)hy & 1u) != 0) dX = 1;  break;
                            case 5: dY = 1;  if (((uint32_t)hy & 1u) == 0) dX = -1; break;
                            }
                            int32_t nX = (int32_t)hx + dX;
                            int32_t nY = hy + dY;
                            uint32_t nCell = ((uint32_t)nX << 5) + (uint32_t)nY;
                            if ((hexFlags[nCell] & 0x00010000u) != 0) {   // 00440228 bit16
                                // 00440232: MOV AL,[ESI+0x3f8] into the index dword
                                uint32_t slotDword =
                                    ((uint32_t)nCell & 0xffffff00u) |
                                    (uint32_t)(uint8_t)this_ptr->pad_3f8;
                                nPool = CFortress_ApplyDamageToHexRecursive(
                                    this_ptr->fortress, nX, nY, nPool + nPerEdge, 1,
                                    slotDword);
                            }
                            nPool += nPerEdge;                    // 00440255-64, always
                        }
                    } else {
                        nPool += nPerEdge * 6;                    // 00440277-85
                    }
                }
            }
            (void)nPool;                                          // result discarded (as original)
        }
    }

    {   // free the occupied tile list (0044029e-02cb)
        SComponentTileList *tl = this_ptr->tiles53c;
        if (tl != NULL) {
            if (tl->ownsArrays != 0) {
                Mem_Free(tl->xFlags);
                Mem_Free(tl->yCoords);
            }
            Mem_Free(tl);
        }
    }

    {   // def destroy callback (004402ce-e3): MOVSX byte [def+0x22e], CALL
        // [idx*4 + 0x00546738] thiscall ECX=comp (RET 0, no stack args)
        int32_t nCb = (int32_t)this_ptr->def->destroyCbIdx22e;
        if (nCb != 0)
            g_apComponentDestroyCallbacks_546738[nCb](this_ptr);
    }

    {   // remove the net-id hash node (004402ea-00440381); CNetWorldSyncManager
        // +0x38 idPool / +0x44 idHash (mpsetup.h), gate pSession != 0 at +0x00.
        CNetWorldSyncManager *mgr = (CNetWorldSyncManager *)g_NetSession_574644;
        if (mgr != NULL && mgr->pSession != NULL) {
            uint32_t nKey = this_ptr->netId628;                   // 00440304
            uint32_t nBucket =
                mgr->idHash.mask != 0
                ? nKey & mgr->idHash.mask                         // 00440313
                : nKey % mgr->idHash.count;                       // DIV 0044031b
            CNetIdHashNode *node = mgr->idHash.buckets[nBucket];  // 00440321
            if (node != NULL) {
                while (node->key != nKey) {                       // chain +0x08
                    node = node->chain;
                    if (node == NULL)
                        break;
                }
                if (node != NULL) {
                    uint32_t nKey2 = node->key;                   // 0044033a
                    uint32_t nBucket2 =
                        mgr->idHash.mask != 0
                        ? nKey2 & mgr->idHash.mask                // 00440342
                        : nKey2 % mgr->idHash.count;              // DIV 0044034a
                    CNetIdHashNode **slot = &mgr->idHash.buckets[nBucket2];
                    CNetIdHashNode *cur = *slot, *prev = NULL;    // 00440352-66
                    while (cur != NULL && cur->key != nKey2) {
                        prev = cur;
                        cur = cur->chain;
                    }
                    if (cur != NULL) {                            // 00440368-7b
                        if (prev != NULL)
                            prev->chain = cur->chain;
                        else
                            *slot = cur->chain;
                    }
                    node->freeNext = mgr->idPool.freeHead;        // node+00 = free-next
                    mgr->idPool.freeHead = node;                  // 0044037d-81
                }
            }
        }
    }

    CFortressComponent_FreeNetParamArray(this_ptr);               // 00440383 (d3dapp.cpp:7430)

    if (this_ptr->obj120 != NULL) {                               // 0044038a-98
        void **vtable = *(void ***)this_ptr->obj120;
        ((void (__attribute__((thiscall)) *)(void *, int32_t))vtable[0])(this_ptr->obj120, 1);
    }
    this_ptr->obj120 = NULL;                                      // 004403a0

    Mem_Free(this_ptr->buf134);                                   // 004403aa unconditional
    Mem_Free(this_ptr->buf13c);                                   // 004403b9 unconditional
}
RE_REPLACE_SIG(0x0043f730, CFortressComponent_Dtor, "component", "83ec385355");

// ===========================================================================
// I115 chunk 2 (M100b reply, prep P100b): the adjacency set at +0x544 and its
// rebuild. Asm read IN FULL THIS session: 0x004403f0 = decomp/strat_all.asm
// 84125..84382, 0x004406e0 = 84383..84400.
// The dtor 0x0043f730 (above) walks the same object as the adjacent-component set
// (component.h comment at conduits544); component.h calls the same 0x0c-byte header
// CComponentConduits (its pad_00 is the capacity below) - layout-compatible, do not
// merge them: this one needs the capacity field.
// NOT self-testable: both allocate/free through the CRT heap (Mem_Alloc/Mem_Free),
// which the self-test process does not initialise (st_fortress.cpp:46 same reason).
// ===========================================================================

// CPtrSet: ONE definition in src/game/shared_structs.h (H2, session 186).

// The two CPtrSet helpers are NOT rebuilt; their RET n comes from the call sites in
// 0x004403f0: no ADD ESP after either CALL, so both callees pop their one stack arg.
#define CPtrSet_CopyConstruct \
    RE_FUNC(CPtrSet *(__attribute__((thiscall)) *)(CPtrSet *, const CPtrSet *), 0x00443260) // 004406ae RET 4
#define CPtrSet_AddUnique \
    RE_FUNC(void (__attribute__((thiscall)) *)(CPtrSet *, void *), 0x004432c0)              // 00440491 RET 4
#define CPtrSet_ScalarDeletingDestructor_Orig \
    RE_FUNC(CPtrSet *(__attribute__((thiscall)) *)(CPtrSet *, uint32_t), 0x004406e0)        // 00440694 RET 4

// The macro at line 1785 (dtor section) calls 0x004403f0 THROUGH THE VA so a
// STRAT_RE_DISABLE of this hook falls back to the original code; hide it while the
// function itself is defined, then restore it for anything added below.
#undef CFortressComponent_RebuildAdjacentComponentSet

// 0x004403f0 (0x741 B, thiscall ECX=self, RET): rebuilds the +0x544 adjacency set.
// Temporary stack CPtrSet at the entry frame's +0x24 (the PUSH 0x190 at 004403f9 is
// still in flight over the two field stores: slots are S0+0x24 capacity, S0+0x28
// count, S0+0x2c items - recounted from entry THIS session, the printed [ESP+x]
// offsets differ by 4 until the ADD ESP,0x4 at 0044041d).
// For every occupied tile (+0x53c) without the bit-0x40 flag it offers the six hex
// neighbours (fort+0x2d88 grid, index (x << 5) + y) that are not `self` and not NULL
// to CPtrSet_AddUnique. The four orthogonal neighbours are checked first; the two
// diagonals depend on the parity of y (odd: x+1 with y-1 / y+1, even: x-1).
void __attribute__((thiscall)) CFortressComponent_RebuildAdjacentComponentSet(CFortressComponent *self)
{
    CPtrSet tempSet;                                              // 004403f9..00440413
    tempSet.count = 0;
    tempSet.capacity = 0x64;
    tempSet.items = (void **)Mem_Alloc(0x190);

    int32_t nTiles = self->tiles53c->count;                       // 00440417..00440427
    for (int32_t i = 0; i < nTiles; ++i) {                        // 00440673..82 loop tail
        // +0x53c is RE-READ every iteration (00440435), and the flag test looks only
        // at the low byte (TEST AL,0x40 00440448).
        uint32_t xFlags = self->tiles53c->xFlags[i];              // 00440442..45
        if ((xFlags & 0x40u) != 0)
            continue;                                             // 0044044a JNZ 00440673

        int32_t x = (int32_t)(xFlags & 0x3f);                     // 00440453 AND EAX,0x3f
        int32_t y = self->tiles53c->yCoords[i];                   // 00440458
        int32_t xm1 = x - 1;                                      // 0044045b LEA EBP
        int32_t xp1 = x + 1;                                      // 00440496 LEA EAX
        int32_t ym1 = y - 1;                                      // 004404d9 LEA ECX
        int32_t yp1 = y + 1;                                      // 00440526 LEA EDX

        // four orthogonal neighbours; the x/1st-index guard comes first in the asm
        // (0044045e-6e for xm1 ... but note the asm order: xm1, then xp1, then y-1/y+1)
        if (xm1 >= 0 && xm1 < 0x20 && y >= 0 && y < 0x20) {       // 0044045e..0044046e
            CFortressComponent *c =
                (CFortressComponent *)self->fortress->hexGrid[xm1][y];  // 0044047d
            if (c != self && c != NULL)                           // 00440484..0044048a
                CPtrSet_AddUnique(&tempSet, c);                // 0044048c..91
        }
        if (xp1 >= 0 && xp1 < 0x20 && y >= 0 && y < 0x20) {       // 00440499..004404ad
            CFortressComponent *c =
                (CFortressComponent *)self->fortress->hexGrid[xp1][y];  // 004404bc
            if (c != self && c != NULL)                           // 004404c3..004404c9
                CPtrSet_AddUnique(&tempSet, c);                // 004404cb..d0
        }
        if (x >= 0 && x < 0x20 && ym1 >= 0 && ym1 < 0x20) {       // 004404dc..004404f0
            CFortressComponent *c =
                (CFortressComponent *)self->fortress->hexGrid[x][ym1];  // 004404ff
            if (c != self && c != NULL)                           // 00440506..0044050c
                CPtrSet_AddUnique(&tempSet, c);                // 0044050e..13
        }
        if (x >= 0 && x < 0x20 && yp1 >= 0 && yp1 < 0x20) {       // 00440529..0044053d
            CFortressComponent *c =
                (CFortressComponent *)self->fortress->hexGrid[x][yp1];  // 0044054a
            if (c != self && c != NULL)                           // 00440551..00440557
                CPtrSet_AddUnique(&tempSet, c);                // 00440559..5e
        }

        if ((y & 1) != 0) {                                       // 00440575 TEST BL,0x1
            // odd y: BOTH diagonals are skipped when xp1 < 0 (00440580 JL 00440673),
            // and the second one re-tests xp1 (004405c4) - keep that nesting exactly.
            if (xp1 >= 0) {
                if (xp1 < 0x20 && ym1 >= 0 && ym1 < 0x20) {       // 00440586..00440592
                    CFortressComponent *c =
                        (CFortressComponent *)self->fortress->hexGrid[xp1][ym1]; // 004405a1
                    if (c != self && c != NULL)                   // 004405a8..004405ac
                        CPtrSet_AddUnique(&tempSet, c);        // 004405b0..b5
                }
                if (xp1 >= 0 && xp1 < 0x20 && yp1 >= 0 && yp1 < 0x20) {  // 004405c2..004405de
                    CFortressComponent *c =
                        (CFortressComponent *)self->fortress->hexGrid[xp1][yp1]; // 004405ef
                    if (c != self && c != NULL)                   // 004405f6..004405fc
                        CPtrSet_AddUnique(&tempSet, c);        // 004405fe -> 0044066a
                }
            }
        } else {
            // even y: same shape around xm1 (00440601..00440611 and 0044063d..0044064d)
            if (xm1 >= 0) {
                if (xm1 < 0x20 && ym1 >= 0 && ym1 < 0x20) {
                    CFortressComponent *c =
                        (CFortressComponent *)self->fortress->hexGrid[xm1][ym1]; // 00440620
                    if (c != self && c != NULL)                   // 00440627..0044062d
                        CPtrSet_AddUnique(&tempSet, c);        // 0044062f..34
                }
                if (xm1 >= 0 && xm1 < 0x20 && yp1 >= 0 && yp1 < 0x20) {
                    CFortressComponent *c =
                        (CFortressComponent *)self->fortress->hexGrid[xm1][yp1]; // 0044065a
                    if (c != self && c != NULL)                   // 00440661..00440667
                        CPtrSet_AddUnique(&tempSet, c);        // 00440669 -> 0044066a
                }
            }
        }
    }

    if (self->conduits544 != NULL)                                // 00440688..00440690
        CPtrSet_ScalarDeletingDestructor_Orig((CPtrSet *)self->conduits544, 1); // 00440692..94
    CPtrSet *pNew = (CPtrSet *)Mem_Alloc(0xc);                    // 00440699..004406a0
    if (pNew != NULL) {                                           // 004406a3 TEST EAX
        pNew = CPtrSet_CopyConstruct(pNew, &tempSet);             // 004406ab..ae
    } else {
        pNew = NULL;                                              // 004406b5 XOR EAX,EAX
    }
    self->conduits544 = (CComponentConduits *)pNew;               // 004406bb
    Mem_Free(tempSet.items);                                      // 004406b7 slot S0+0x2c
}
RE_REPLACE_SIG(0x004403f0, CFortressComponent_RebuildAdjacentComponentSet, "component", "83ec205355");

#define CFortressComponent_RebuildAdjacentComponentSet \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x004403f0)      // 0043fdfd/0043ff52 ECX may be NULL

// 0x004406e0 (0x51 B, thiscall ECX=self + uint32 flag on the stack, RET 0x4): the
// scalar deleting destructor of the 0x0c-byte CPtrSet: free(items) UNCONDITIONALLY
// (free accepts NULL), then free(self) when the LOW BYTE of the flag has bit 1
// (MOV AL,[ESP+0xc] / TEST AL,0x1 - only bit 0 of bit0..7 matters), and returns self
// unchanged (the flag never clears the delete, it only adds the object free).
CPtrSet *__attribute__((thiscall)) CPtrSet_ScalarDeletingDestructor(CPtrSet *self, uint32_t uFlags)
{
    Mem_Free(self->items);                                        // 004406e3..e7
    if (((uint8_t)uFlags & 1) != 0)                               // 004406ec..f5
        Mem_Free(self);                                           // 004406f7..f8
    return self;                                                  // 00440700 MOV EAX,ESI
}
RE_REPLACE_SIG(0x004406e0, CPtrSet_ScalarDeletingDestructor, "component", "568bf18b46");

// ---------------------------------------------------------------------------
// 0x00440710 (0x92 B) and 0x004407b0 (0x92 B): thiscall ECX=self + int32 bMaxRate on
// the stack, RET 0x4. The primary / secondary energy demand of this component for the
// tick. Asm read THIS session (decomp/strat_all.asm 84401..84448 / 84449..84490);
// SELF-TESTED in st_component.cpp. Both have the same shape:
//   bMaxRate != 0                              -> the configured rate (+0x55c / +0x564)
//   constructing (+0x150) or disableTimer (+0x43c) != 0 -> 0.0f
//   projected == or UNORDERED vs capacity (+0x554) -> 0.0f
//     (FCOMP of the UNROUNDED 80-bit sum against the dword; TEST AH,0x40 / JNZ is
//      "equal or unordered", so C keeps the sum in long double and uses x87_c3(sum,
//      cap) = !(sum < cap || sum > cap) - M143o; the older `!(sum != cap)` was the
//      ordered form and diverged on NaN.)
//   fortress cheat byte [fort+0x1d7c] bit 0x20 -> capacity - energy (80-bit FSUB of
//     the dword; the fortress pointer is loaded with NO NULL guard - 00440758 uses it
//     straight away, so a NULL fortress faults exactly as before)
//   otherwise the smaller of
//     capRemaining = capacity - projected32   (00440770 FSUB dword [ESP+0x4]: the FST
//       copy at 00440741 is used here, while the FCOMP above used the unrounded sum)
//     rateRemaining = rate - allocated, ROUNDED to 32-bit by the FSTP at 00440784
//   The compare at 00440788 is capRemaining (ST0, unrounded) against the ROUNDED
//   rateRemaining slot; TEST AH,0x41 / JNZ skips on equal, less OR unordered, so
//   rateRemaining is returned only on an ordered capRemaining > rateRemaining.
// Order of the sum differs between the two (primary: 0x558 + 0x560, secondary:
// 0x568 + 0x558) - kept as in the asm.
// ---------------------------------------------------------------------------

// noinline (I116 s148): callers in THIS file must see the return ROUNDED to 32
// bits, exactly as the original caller sees ST0 after CALL 0x00440710; an inlined
// call keeps C++ excess x87 precision, and the 0x00443610 differential test caught
// the 1-ULP difference that caused (case 65, component+0x560).
// Return type: the 00440788-91 fall-through hands back ST0 = capRemaining WITHOUT the
// dword rounding a `float` return would force (the original's ST0 simply survives the
// JNZ to RET). I116 s148: the 0x00443610 differential test proved the callers see that
// unrounded value - a float-returning getter is 1 ULP off in CPowerGridManager_
// DistributePowerAndEnergy case 65 (component+0x560), while the 0x00440710 test itself
// could not see it because its caller rounds the answer to a dword anyway.
long double __attribute__((thiscall)) __attribute__((noinline)) CFortressComponent_GetPrimaryEnergyDemand(CFortressComponent *self, int32_t bMaxRate)
{
    if (bMaxRate != 0)                                       // 00440710..16
        return self->primaryRate55c;                         // 00440718 FLD [ECX+0x55c]
    if (self->i150 != 0 || self->i43c != 0)                  // 00440721..33
        return g_fZero_53beb4;                          // 0044079c
    long double projected = (long double)self->energy +      // 00440735/3b FLD/FADD
                            (long double)self->primaryAlloc560;
    volatile float projected32 = (float)projected;           // 00440741 FST dword [ESP+4]
    // M143o (review 1126 CHECK row): 00440745 FCOMP [ECX+0x554] of the UNROUNDED sum,
    // 0044074d TEST AH,0x40 + 00440750 JNZ is C3 = equal OR unordered, so a NaN in
    // +0x558/+0x560/+0x554 returns 0.0f. The old `!(projected != cap)` was ordered
    // equality (false on NaN) and let the NaN fall through to the difference.
    if (x87_c3(projected, (long double)self->unk554))        // 00440745..50 (x87.h C3)
        return g_fZero_53beb4;
    if ((self->fortress->flags1d7c & 0x20u) != 0)            // 0044075e TEST byte,0x20
        return (long double)self->unk554 -                   // 00440758 FLD / 00440767
               (long double)self->energy;                    //      FSUB [ECX+0x558]
    long double capRemaining = (long double)self->unk554 -  // 00440770 FSUB [ESP+4]
                               (long double)projected32;
    volatile float rateRemaining =                         // 00440774/7a FLD/FSUB,
        (float)((long double)self->primaryRate55c -        // 00440784 FSTP dword
                (long double)self->primaryAlloc560);
    if (!(capRemaining > (long double)rateRemaining))      // 00440788..91
        return capRemaining;                               // ST0 survives the JNZ:
                                                           //  UNROUNDED 80-bit answer
    return rateRemaining;                                  // 00440795 FLD [ESP+4]
}
RE_REPLACE_SIG(0x00440710, CFortressComponent_GetPrimaryEnergyDemand, "component", "8b44240485");

// noinline: see CFortressComponent_GetPrimaryEnergyDemand above (same reason).
// long double return: see CFortressComponent_GetPrimaryEnergyDemand above (00440828-31
// hands back ST0 = capRemaining unrounded).
long double __attribute__((thiscall)) __attribute__((noinline)) CFortressComponent_GetSecondaryEnergyDemand(CFortressComponent *self, int32_t bMaxRate)
{
    if (bMaxRate != 0)                                       // 004407b0..b6
        return self->secondaryRate564;                       // 004407b8 FLD [ECX+0x564]
    if (self->i150 != 0 || self->i43c != 0)                  // 004407c1..d3
        return g_fZero_53beb4;                          // 0044083c
    long double projected = (long double)self->secondaryAlloc568 +  // 004407d5/7db FLD/FADD
                            (long double)self->energy;
    volatile float projected32 = (float)projected;           // 004407e1 FST dword [ESP+4]
    // M143o: 004407e5 FCOMP [ECX+0x554]; TEST AH,0x40 (004407ed) + JNZ 0x0044083c
    // (004407f0) = C3 equal OR unordered -> 0.0f also when NaN (was ordered !=, see
    // CFortressComponent_GetPrimaryEnergyDemand above).
    if (x87_c3(projected, (long double)self->unk554))        // 004407e5..f0 (x87.h C3)
        return g_fZero_53beb4;
    if ((self->fortress->flags1d7c & 0x20u) != 0)            // 004407fe TEST byte,0x20
        return (long double)self->unk554 -                   // 004407f8 FLD / 00440807
               (long double)self->energy;                    // FSUB [ECX+0x558]; RET hands
                                                            //  back ST0 UNROUNDED (s149)
    long double capRemaining = (long double)self->unk554 -  // 00440810 FSUB [ESP+4]
                               (long double)projected32;
    volatile float rateRemaining =                         // 00440814/1a FLD/FSUB,
        (float)((long double)self->secondaryRate564 -       // 00440824 FSTP dword
                (long double)self->secondaryAlloc568);
    if (!(capRemaining > (long double)rateRemaining))      // 00440828..31
        return capRemaining;                               // UNROUNDED 80-bit answer
    return rateRemaining;                                  // 00440835 FLD [ESP+4]
}
RE_REPLACE_SIG(0x004407b0, CFortressComponent_GetSecondaryEnergyDemand, "component", "8b44240485");

static_assert(offsetof(CFortressComponent, primaryRate55c) == 0x55c &&
              offsetof(CFortressComponent, primaryAlloc560) == 0x560 &&
              offsetof(CFortressComponent, secondaryRate564) == 0x564 &&
              offsetof(CFortressComponent, secondaryAlloc568) == 0x568,
              "energy demand quartet (component.h pad_55c split, s142)");
static_assert(offsetof(CFortress, hexGrid) == 0x2d88, "hexGrid base (0x004403f0 grid reads)");
static_assert(offsetof(CFortressComponent, behaviorTick[7]) == 0x1d0,
              "0x1d0 is behaviorTick[7] (0x1b4 + 7*4), the +0x1d0 test of 0x00440850");

// ---------------------------------------------------------------------------
// 0x00440850 (0x00440850..0x00440bf8, size 937; thiscall ECX=self, RET 0): the
// component's per-tick update - construction / deconstruction progress, disable
// timers, damage smoke, the weapon reload timer, the eight behaviour-slot ticks, the
// default animation channel and the network sync. Asm read IN FULL THIS session
// (decomp/strat_all.asm 84491..84761). NOT self-testable: it spawns a world-space
// projectile (0x0046b7c0 needs the g_EffectFree pool), walks the fortress UI
// hierarchy (0x00483170) and CALLs the behaviour tick VAs in behaviorTick[].
//
// Deviations from the P100c prep, each seen in the asm THIS session:
//  - the build gate is `FCOMP [def+0x44]; TEST AH,0x1 / JNZ 004408da`: C0 = "progress
//    < buildTime OR unordered", so the component is finished only on an ORDERED
//    progress >= buildTime (a NaN keeps building). The prep's `!(progress < ...)`
//    finishes on NaN.
//  - passive-drain guard `FLD [def+0x128]; FCOMP 0.0; TEST AH,0x40 / JNZ` skips on
//    equal OR unordered -> fOrderedNonZero(); the drain itself `FLD [0x558]; FCOMP
//    [0x578]; TEST AH,0x41 / JZ 00440bcf` subtracts only on an ORDERED
//    energy > drain and zeroes it for equal AND unordered (the prep's `<=` test
//    subtracts on NaN).
//  - the energy clamp compares the UNROUNDED 80-bit sum against +0x554 before the
//    FSTP rounds it (00440aec..0b17) -> long double sum, float store.
//  - the progress scale stays in x87 until the three dword stores (004408da..0900).
//  - the animation velocity argument is the RAW dword at model+0x0a copied to a stack
//    slot (00440b66/00440b6e); copied through memcpy so a signalling NaN is not
//    quieted by a C float assignment (memory note float-assignment-can-quiet-snan).
//  - the "activeOverride +0x1d0" the prep names is behaviorTick[7] (0x1b4 + 7*4).
// ---------------------------------------------------------------------------


#define Euler_PivotScaleYXZ \
    RE_FUNC(float *(__attribute__((fastcall)) *)(const float *pivot, const float *offset, \
              const float *ang, const float *scale, float *outMat), 0x004d36b0) // 004408a2/004408b8, RET 0xc; twin explore_render.cpp:1461
// 0x00444bf0 is REBUILT in this file (I116 s150) as CFortressComponent_
// GetMuzzleWorldPosition - ONE canonical name per VA, so the placeholder-name
// alias macro that call used to go through is replaced by this prototype and the
// two call sites (00440a09 socket 9; 0044448f in SpawnWeaponProjectile) call the
// rebuilt function directly. thiscall, RET 8 (socket/effect index, float out[3]).
void __attribute__((thiscall)) CFortressComponent_GetMuzzleWorldPosition(
    CFortressComponent *self, int32_t nSocket, float *pOutWorldPos);
#define CUiFortressNode_InsertComponentNodeSorted \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pUiFortressNode, CFortressComponent *), 0x00483170) // 00440a9f RET 4 (world.cpp:12010)
#define CFortressComponent_SendNetworkStateUpdate_Update \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x0041e410) // 00440bec RET 0 (d3dapp.cpp:5865)
#define SpawnWorldSpaceWithVel \
    RE_FUNC(void (__attribute__((fastcall)) *)(int32_t idx, uint32_t unusedEdx, \
              float x, float y, float z, float p4, float p5), 0x0046b7c0) // 00440a74 ECX=0x49, RET 0x14; twin projectile.cpp:2429 keeps p4/p5 as RAW bits (a float parameter pushes the float's own bits, as the original's FSTP did)

typedef void (__attribute__((thiscall)) *BehaviorTickFn_t)(CFortressComponent *);

void __attribute__((thiscall)) CFortressComponent_UpdateTick(CFortressComponent *self)
{
    float *pProgress = (float *)((uint8_t *)self + 0x158);   // the pad_158 float slot

    // ---- construction / deconstruction (0044085b..0x0044098b) ----
    if (self->i150 != 0) {                                   // 0044085b
        const uint8_t *def = (const uint8_t *)self->def;     // 00440867
        if (*pProgress >= *(const float *)(def + 0x44)) {    // 0044086d..7b (ordered only)
            self->i150 = 0;                                  // 0044087d
            float baseScale = *(const float *)(def + 0xe0);  // 00440886 FLD
            *(float *)((uint8_t *)self + 0x20) = baseScale;  // 00440890 FST
            *(float *)((uint8_t *)self + 0x1c) = baseScale;  // 00440893 FST
            *(float *)((uint8_t *)self + 0x18) = baseScale;  // 00440896 FSTP
            Euler_PivotScaleYXZ((const float *)((uint8_t *)self + 0x24), (const float *)self,
                                (const float *)((uint8_t *)self + 0x0c),
                                (const float *)((uint8_t *)self + 0x18),
                                (float *)((uint8_t *)self + 0x48));   // 004408a2
            Euler_PivotScaleYXZ((const float *)((uint8_t *)self + 0x3c), (const float *)self,
                                (const float *)((uint8_t *)self + 0x30),
                                (const float *)((uint8_t *)self + 0x18),
                                (float *)((uint8_t *)self + 0x450));  // 004408b8
            // 004408bd..cf: energy = def+0xf8 * def+0xf0 (one 80-bit product, one round)
            *(float *)((uint8_t *)self + 0x558) =
                (float)((long double)*(const float *)(def + 0xf8) *
                        (long double)*(const float *)(def + 0xf0));
        } else {
            // 004408da..0900: x87 keeps product and quotient until the three stores
            long double scaled = (long double)*(const float *)(def + 0xe0)
                               * (long double)*pProgress
                               / (long double)*(const float *)(def + 0x44);
            *(float *)((uint8_t *)self + 0x20) = (float)scaled;
            *(float *)((uint8_t *)self + 0x1c) = (float)scaled;
            *(float *)((uint8_t *)self + 0x18) = (float)scaled;
            Euler_PivotScaleYXZ((const float *)((uint8_t *)self + 0x24), (const float *)self,
                                (const float *)((uint8_t *)self + 0x0c),
                                (const float *)((uint8_t *)self + 0x18),
                                (float *)((uint8_t *)self + 0x48));   // 00440902
            Euler_PivotScaleYXZ((const float *)((uint8_t *)self + 0x3c), (const float *)self,
                                (const float *)((uint8_t *)self + 0x30),
                                (const float *)((uint8_t *)self + 0x18),
                                (float *)((uint8_t *)self + 0x450));  // 00440918
            if ((self->fortress->flags1d7c & 0x200u) != 0)           // 00440929 TEST AH,0x2
                *pProgress -= g_fNeg500_53bed8;                      // 00440967..73
            *pProgress -= g_fNeg1_53bedc;                            // 00440979..85
        }
    } else if (self->i154 != 0) {                            // 00440930
        const uint8_t *def = (const uint8_t *)self->def;     // 00440938
        if (*pProgress >= *(const float *)(def + 0x44)) {    // 0044093e..4c
            self->i154 = 0;                                  // 0044094e
        } else {
            if ((self->fortress->flags1d7c & 0x200u) != 0)   // 00440956..65
                *pProgress -= g_fNeg500_53bed8;              // 00440967..73
            *pProgress -= g_fNeg1_53bedc;                    // 00440979..85
        }
    }

    // ---- disable timers (+0x43c / +0x440), two dwords (0044098b..004409a3) ----
    int32_t *pTimer = (int32_t *)((uint8_t *)self + 0x43c);
    for (int n = 2; n != 0; --n, ++pTimer)
        if (*pTimer != 0)
            *pTimer = *pTimer - 1;

    // ---- damage-smoke level change (004409a5..0x004409ce) ----
    uint8_t smokeLevel = *(uint8_t *)((uint8_t *)self + 0xcc);
    if (*(uint8_t *)((uint8_t *)self + 0xcd) != smokeLevel) {
        if (smokeLevel == 3) {                               // 004409b5 CMP AL,0x3
            *(int32_t *)((uint8_t *)self + 0xd4) = 0;        // 004409bf reload the burst timer
            *(int32_t *)((uint8_t *)self + 0xd0) += 5;       // 004409c5/004409c8 five bursts
        }
        *(uint8_t *)((uint8_t *)self + 0xcd) = smokeLevel;   // 004409ce on any change
    }

    // ---- one smoke burst per cooldown expiry (004409d4..0x00440a79) ----
    if (*(int32_t *)((uint8_t *)self + 0xd0) > 0) {
        int32_t cooldown = *(int32_t *)((uint8_t *)self + 0xd4) - 1;
        *(int32_t *)((uint8_t *)self + 0xd4) = cooldown;     // 004409eb stored before the test
        if (cooldown <= 0) {                                 // 004409f3 JG skip
            *(int32_t *)((uint8_t *)self + 0xd0) -= 1;       // 004409fd/00440a03
            float socketPos[3];
            CFortressComponent_GetMuzzleWorldPosition(self, 9, socketPos);   // 00440a09
            float vX = 0.0f, vZ = 0.0f;
            if (self->fortress != NULL) {                    // 00440a14 CMP EAX,EBX / JZ
                vX = self->fortress->velX23c * g_fThreeQuarters_53bee0; // 00440a2c..42
                vZ = self->fortress->velZ240 * g_fThreeQuarters_53bee0; // 00440a18..29
            }
            // 00440a6f MOV ECX,0x49 = the smoke archetype; the last two arguments go to
            // the projectile's vel.x/vel.z as RAW bits (projectile.cpp:2463/2464), which a
            // float parameter already provides (the original FSTP'd them to the slots).
            SpawnWorldSpaceWithVel(0x49, 0, socketPos[0], socketPos[1], socketPos[2], vX, vZ);
            *(int32_t *)((uint8_t *)self + 0xd4) = 8;        // 00440a79
        }
    }

    // ---- unlinked component: hand it to the fortress UI tree (00440a83..0x00440a9f) ----
    if (self->obj_144 == NULL) {
        void *uiNode = *(void **)((uint8_t *)self->fortress + 0x18);   // 00440a91
        if (uiNode != NULL && ((*(uint8_t *)((uint8_t *)uiNode + 0x20) & 0x02) != 0))
            CUiFortressNode_InsertComponentNodeSorted(uiNode, self); // 00440a9f
    }

    // ---- weapon reload timer (+0x590; cheat bit 0x40 of fort+0x1d7c) ----
    if ((*(uint8_t *)((uint8_t *)self->fortress + 0x1d7c) & 0x40) != 0)   // 00440aaa
        *(float *)((uint8_t *)self + 0x590) -= g_fNeg500_53bed8;          // 00440ab3..bf
    *(float *)((uint8_t *)self + 0x590) -= g_fNeg1_53bedc;                // 00440ac5..d8

    // ---- behaviours: skipped when specialFlags bit 2 is set AND behaviorTick[7]
    // (+0x1d0) is 0 (00440ad1..0x00440ae6) ----
    if ((self->specialFlags & 0x04u) == 0 || self->behaviorTick[7] != 0) {
        // 00440aec..0b17: energy += primary + secondary; FCOM (+0x554) uses the
        // UNROUNDED sum, the FSTP rounds it; TEST AH,0x41 / JNZ skips the clamp unless
        // the sum is ORDERED-greater than the capacity.
        long double sum = (long double)self->primaryAlloc560
                        + (long double)self->secondaryAlloc568
                        + (long double)self->energy;
        self->energy = (float)sum;                       // 00440b04 FSTP [ESI+0x558]
        if (sum > (long double)self->unk554)             // 00440afe FCOM / 00440b0c
            memcpy(&self->energy, &self->unk554, 4);     // 00440b11/0b17 MOV pair - RAW dword
                                                         // (float assignment would quiet an sNaN,
                                                         // memory float-assignment-can-quiet-snan)

        // 00440b1d..0b4b: the eight behaviour slots. curSlot (+0x3d8) and slotData
        // (+0x1d4) are set even for an empty slot; the tick is thiscall ECX=self.
        for (int i = 0; i < 8; ++i) {
            self->curSlot = i;
            self->slotData = (BehaviorWord *)&self->slotBlock[i][0];
            BehaviorTickFn_t fn = (BehaviorTickFn_t)(uintptr_t)self->behaviorTick[i];
            if (fn != NULL)
                fn(self);                                // 00440b3d/0b3f CALL EAX
        }

        // 00440b4d..0b84: step the default animation channel of the model. def+0x48 is
        // an INT16 index into the default-channel table 0x00546768; the velocity is the
        // RAW dword at model+0x0a (00440b66 MOV EDX,[ECX+0xa]) copied to a stack slot.
        int16_t defCh = *(const int16_t *)((const uint8_t *)self->def + 0x48); // 00440b55
        int32_t chIdx = g_pDefaultAnimChannelTable_546768[defCh];              // 00440b5f
        uint32_t velBits;
        memcpy(&velBits, self->model + 0x0a, 4);                               // 00440b66
        float vel;
        memcpy(&vel, &velBits, 4);
        CFortressComponent_StepAnimChannel(self, &self->animChannel[chIdx], chIdx,
                                           0.0f, 1.0f, &vel, 1);               // 00440b84

        self->primaryAlloc560 = 0.0f;                    // 00440b89..0b91
        self->secondaryAlloc568 = 0.0f;

        // 00440b97..0be1: passive drain, only when def+0x128 is an ORDERED non-zero
        if (fOrderedNonZero(*(const float *)((const uint8_t *)self->def + 0x128))) {
            if (self->energy > self->energySum578)       // 00440bb0..0bc1 (ordered >)
                self->energy = self->energy - self->energySum578;  // 00440bcf..0bdb
            else
                self->energy = 0.0f;                     // 00440bc3 (equal OR NaN)
        }
    }

    if (g_NetSession_574644 != NULL)                     // 00440be1..0be8
        CFortressComponent_SendNetworkStateUpdate_Update(self);  // 00440bec
}
RE_REPLACE_SIG(0x00440850, CFortressComponent_UpdateTick, "component", "83ec105355");

// ===========================================================================
// I115 chunk 3 (session 143, reply M100c, preps P100d/P100e): the weapon target-point
// clamp ClampTargetPoint 0x00440c00 (864 B, 00440c00..00440f5d, RET 0xc) and the turret
// aim/slew Component_AimTurretAtTarget 0x00440f60 (00440f60..00441282, RET 0xc).
// Every branch condition below was read in decomp/strat_all.asm lines 84766..85250 in
// THIS session; the x87 idioms follow the file header note (C0 = "< or unordered",
// C3 = "== or unordered").
//
// .rdata constants; all values re-read in THIS session (Ghidra read_memory 0x0053bea0,
// 96 bytes): 1.0, 1.2, 3.14, -2.0, 4.0, 50.0, 100.0. Names already in this file are
// reused: g_fPi_53bea0, g_fHalf_53beac, g_fZero_53beb4,
// k_fNegHalf_53bec8, g_fNeg1_53bedc.

// FastMath_AngleDeltaRadians(a, b) at 0x004adb20: PUSH a; PUSH b; CALL with NO ADD ESP
// (RET 8), so __stdcall (00440e4b..55, 00440e7f..89, 00440ec4..c6, 00440ee6..e8).
// asm.py 0x004adb20 this session: FLD arg2; FSUB arg1; the wrap is computed and left in
// ST(0) with no store before RET 8 -> the caller sees the 80-bit value, so the return
// type is long double (ClampTargetPoint rounds only where the asm writes a slot).
#define FastMath_AngleDeltaRadians RE_FUNC(long double(__stdcall *)(float, float), 0x004adb20)

// "TEST AH,0x40": C3 = equal OR unordered. (The FpuEq at component.cpp:140 is inside the
// anonymous namespace opened at line 53, so it is not reachable from here.)
static inline bool fpuC3EqOrNaN(float a, float b) { return !(a > b || a < b); }

// 0x00440c00 __thiscall(CFortressComponent *self, float *targetPos, const float *originPos,
// float extraAngle), RET 0xc. Clamps targetPos (in place) to the component's horizontal
// range and firing arc; callers 0x0046a09c / 0x0046aa28 (the M068 FireComponentWeapon
// sites) pass comp->fortress->heading as extraAngle. src/game/projectile.h keeps its
// `ClampTargetPoint` RE_FUNC macro for them (this TU does not include that header).
void __attribute__((thiscall)) ClampTargetPoint(CFortressComponent *self, float *targetPos,
                                                const float *originPos, float extraAngle)
{
    CComponentDef *def = self->def;                              // 00440c08 MOV EAX,[EBX+0x54c]
    // 142-fix-2: the four adds run at 80-bit in ST0 (x87expr 00440c28
    // `slot[E-0x10] = (([5c4]+[1bc])+[dc])+arg3`), ONE rounding at the 00440c28
    // FSTP; per-operation float rounding (-ffloat-store) diverges -> long double.
    float baseAngle = (float)(((long double)self->placementAngle // 00440c12 FLD [EBX+0x5c4]
                               + def->aimParam1bc                // 00440c18 FADD [EAX+0x1bc]
                               + def->angleOffset                // 00440c1e FADD [EAX+0xdc]
                               + extraAngle));                   // 00440c24 FADD [ESP+0x28]
    FastMath_NormalizeAngleRadians(&baseAngle);                  // 00440c0e LEA ECX,[ESP+0xc]
                                                                 // 00440c2c CALL 0x004adac0
    CFortress *fort = self->fortress;                            // 00440c3f MOV ECX,[EBX+0x3f0]
    def = self->def;                                             // 00440c39 re-read
    // Every read and write of the target triple goes through the buffer as 32-bit floats
    // (00440c45/0x00440c49 FLD [ESI], 00440d08/0x00440d1c FSTP [ESI]/[ESI+8] and the
    // 00440d99 re-read). A plain float* would let GCC's default -fexcess-precision=fast
    // feed the 80-bit register value of the previous store to the next expression, which
    // changes the last bit; volatile float is the only view used below.
    volatile float *tp = targetPos;
    // M138k x87expr.py audit (session 541): dx/dz exist BOTH as unrounded 80-bit
    // registers and as rounded dword slots (00440c51 FST [ESP+0x24] = dx,
    // 00440c57 FST [ESP+0x28] = dz). The sqrt input is MIXED: dz80reg * dzSLOT
    // (00440c5b FLD ST1 + 00440c5f FMUL [ESP+0x28]) while dx*dx uses the unrounded
    // register twice (00440c65 FMUL ST2). The two z-branch stores (00440d0a and
    // 00440d82, FSUB [EDI+0x8]) re-subtract in 80-bit and multiply THAT, not the
    // slot; only the x-branch multiplies read the dx slot.
    long double dx80 = (long double)tp[0] - (long double)originPos[0];
    long double dz80 = (long double)tp[2] - (long double)originPos[2];
    volatile float dx = (float)dx80;   // 00440c51 FST, slot E+0x8
    volatile float dz = (float)dz80;   // 00440c57 FST, slot E+0xc (sqrt operand only)
    // 00440c5b..0c83: the FSQRT and the min product are rounded only where the asm
    // writes the slots (00440c85 FSTP [ESP+0x28] = dist, 00440c89 FSTP [ESP+0x20] =
    // minRange). maxRange is NEVER stored (the doubling block at 00440cbb..0cc7
    // reloads/stores minRange only) -> it stays 80-bit.
    volatile float minRange = (float)((long double)self->minRange5b4 * def->rangeScale_e0);
    volatile float dist = (float)x87_fsqrt(dz80 * (long double)dz + dx80 * dx80);
    long double maxRange = self->maxRange5b8;                    // 00440c8f FLD [EBX+0x5b8]
    if ((fort->flags2e0 & 0x100000u) != 0)                       // 00440c71 TEST [ECX+0x2e0],0x100000
        maxRange *= k_fRangeBoost_53bee4;                        // 00440c97 FMUL [0x0053bee4]
    maxRange = maxRange * def->maxRangeMul200 * def->rangeScale_e0; // 00440ca0..a6 FLD [EAX+0x200]
                                                                 // FMULP ST2 / 00440cae FMUL [EAX+0xe0]
    if (fpuC3EqOrNaN(tp[1], g_fZero_53beb4)) {              // 00440ca8 FCOMP 0 / 00440cb6
        minRange = minRange + minRange;                          //   TEST AH,0x40 -> == 0 OR NaN
        maxRange = maxRange + maxRange;                          // 00440cbf / 00440cc3 FADD ST0,ST0
    }

    volatile float clampedDist = dist;                           // the [ESP+0x28] slot
    if (!(dist > minRange)) {                                    // 00440ccb FLD [ESP+0x28] (E+0xc arg3), 00440ccf..0cd8 FCOMP [ESP+0x20] (E+0x4 arg1)
                                                                 // TEST AH,0x41 / JZ -> max check
        // M144-1 (AI Studio X87_COMPARE_NAN): the mask is TEST AH,0x40 (C3 =
        // equal OR unordered), so a NaN dist takes the baseAngle arm below
        // (00440d21), NOT the division - `dist != 0` would send NaN the wrong way.
        if (!fpuC3EqOrNaN(dist, g_fZero_53beb4)) {          // 00440ce0..0cef FCOMP 0 /
                                                                 // TEST AH,0x40 / JNZ -> degenerate
            // 142-fix-2: FMUL/FDIV/FADD run at 80-bit, one rounding at the 00440d08
            // FSTP (x87expr `slot[E+0x4]*slot[E+0x8])/slot[E+0xc] + [EDI]`): the
            // float chain would round per operation under -ffloat-store.
            tp[0] = (float)(((long double)minRange * dx) / dist + originPos[0]); // 00440cf1..0d08 (dx SLOT)
            tp[2] = (dz80 * minRange) / dist + originPos[2];     // 00440d0a..0d1c (80-bit re-diff)
            clampedDist = minRange;                              // 00440d02 / 00440d15
        } else {
            // 00440d21..00440d5b: dist == 0 (or NaN): place the point at minRange along
            // baseAngle. The repo's angle convention is x = cos(a - pi/2) = sin a,
            // z = cos a (same trick as 0x00440d2f in the hover ring and 1502 above).
            // 142-fix-2: FastMath_Cos returns an EXACT f32 table entry (component.cpp:1227);
            // the FMUL/FADD after it run at 80-bit with one rounding at the FSTP
            // (x87expr 00440d45/0d5b `ret * slot[E+0x4] + [EDI]`).
            tp[0] = (float)((long double)FastMath_Cos(baseAngle - g_fPi_53bea0 * g_fHalf_53beac)
                            * minRange + originPos[0]);          // 00440d35 / 00440d3a FMUL [ESP+0x20]
            tp[2] = (float)((long double)FastMath_Cos(baseAngle) * minRange + originPos[2]); // 00440d47 / 00440d4c
            clampedDist = minRange;                              // 00440d50 / 00440d54
        }
    } else if ((long double)dist >= maxRange) {                  // 00440d60..0d6b FLD the ROUNDED
                                                                 // dist, FCOMP the 80-bit max;
                                                                 // TEST AH,0x1 / JNZ skips the
                                                                 // clamp for dist < max OR NaN
        tp[0] = (maxRange * dx) / dist + originPos[0];           // 00440d6d..0d80 (max reg, dx SLOT)
        tp[2] = (dz80 * maxRange) / dist + originPos[2];         // 00440d82..0d94 (80-bit re-diff;
                                                                 // the [ESP+0x28] dist slot is
                                                                 // only overwritten at 00440d90,
                                                                 // AFTER both FDIVs)
        clampedDist = (float)maxRange;                           // 00440d90 FSTP [ESP+0x28]
    }

    // 00440d99..0dba: heading of the clamped point, normalized. Atan2 arg1 = [ESP+4] = the
    // last pushed value = dx, arg2 = dz (PUSH ECX; FSTP [ESP] stores dz first, then dx).
    // (not volatile: the &targetAngle below forces a real 32-bit float object, so the
    // Atan2 result is rounded there exactly as the 00440db2 FSTP [ESP+0x18] does)
    float targetAngle = FastMath_Atan2(tp[0] - originPos[0],
                                       tp[2] - originPos[2]);
    FastMath_NormalizeAngleRadians(&targetAngle);                // 00440db6 LEA ECX,[ESP+0x18]
    def = self->def;                                             // 00440dbf re-read
    if (!(def->arcRange1d8 >= k_fFullArc_53beec)) {              // 00440dc5..0dd6 FCOMP [0x0053beec]
                                                                 // TEST AH,0x1 / JZ: the arc test
                                                                 // also runs for an unordered value
        float arcMin, arcMax;
        // 142-fix-2: each slot holds ONE rounding of the full 80-bit chain
        // (x87expr 00440dff / 00440e25 / 00440e39); a float chain rounds per add
        // under -ffloat-store.
        if (def->arcMin1c8 > g_fZero_53beb4) {              // 00440ddc..0ded FCOMP 0 /
                                                                 // TEST AH,0x41 / JZ (<= 0 OR NaN)
            arcMin = (float)(((long double)def->arcMax1d0 + baseAngle) - def->arcRange1d8); // 00440e0f..0e25 -> [ESP+0x14]
            arcMax = (float)(((long double)baseAngle + def->arcMin1c8) + def->arcRange1d8); // 00440e29..0e39 -> [ESP+0x10]
        } else {
            arcMin = (float)(((long double)baseAngle + def->arcMin1c8) - def->arcRange1d8); // 00440def..0dff
            arcMax = (float)(((long double)def->arcMax1d0 + baseAngle) + def->arcRange1d8); // 00440e03..0e2f
        }
        FastMath_NormalizeAngleRadians(&arcMin);                 // 00440e35 CALL 0x004adac0
        FastMath_NormalizeAngleRadians(&arcMax);                 // 00440e46 CALL 0x004adac0

        // allowed span, rounded into the [ESP+0x20] slot exactly where the asm stores it
        // (00440e5a FST), while the target span is kept unrounded (00440e89 CALL, the
        // 00440e9b..a7 FSUBP fixup and the 00440ea9 FLD both stay in the FPU stack).
        // M138k x87expr: 00440e5a is FST (rounded COPY to the [ESP+0x20] slot) - the
        // 00440e5e sign test compares the UNROUNDED 80-bit register; only the
        // 00440e77 FSUBR fix-up re-reads the slot.
        long double allowedSpan80 = FastMath_AngleDeltaRadians(arcMin, arcMax);
        volatile float allowedSpan = (float)allowedSpan80;  // 00440e5a FST [ESP+0x20]
        long double targetSpan = FastMath_AngleDeltaRadians(targetAngle, arcMax);
        if (!(allowedSpan80 >= g_fZero_53beb4))             // 00440e5e..0e69 TEST AH,0x1 / JZ
            allowedSpan = (float)(allowedSpan -                   // 00440e6b..0e7b FLD pi; FMUL
                                  g_fPi_53bea0 *             //        [0x0053bef0]; FSUBR)
                                  k_fNegTwo_53bef0);
        if (!(targetSpan >= (long double)g_fZero_53beb4))   // 00440e8e..0e99 TEST AH,0x1 / JZ
            targetSpan = targetSpan -
                         (long double)g_fPi_53bea0 *
                         (long double)k_fNegTwo_53bef0;          // 00440e9b..0ea7 FSUBP
        if (!(((long double)allowedSpan) >= targetSpan)) {       // 00440ea9..0eb6 FCOMP /
                                                                 // TEST AH,0x1 / JZ skips only
                                                                 // when allowed >= target ordered
            // outside the arc: use the nearer edge; an exact tie takes arcMax (00440f16 JZ).
            long double dMin = FastMath_AngleDeltaRadians(arcMin, targetAngle); // 00440ec6
            if (!(dMin >= 0.0L)) dMin = -dMin;                   // 00440ecb..0ed8 FCHS on C0
            volatile float diffMin = (float)dMin;                // 00440ee2 FSTP [ESP+0x20]
            long double diffMax = FastMath_AngleDeltaRadians(arcMax, targetAngle); // 00440ee8
            if (!(diffMax >= 0.0L)) diffMax = -diffMax;          // 00440eed..0efa FCHS (no store:
                                                                 // stays 80-bit unrounded)
            float edge;
            if (!(((long double)diffMin) >= diffMax))            // 00440efc..0f16 FCOMP /
                edge = arcMin;                                   // TEST AH,0x1 / JZ -> arcMax
            else                                                 // 00440f18 (arcMin - pi/2)
                edge = arcMax;                                   // 00440f2f (arcMax - pi/2)
            // 142-fix-2 (cos FMUL/FADD chain, one rounding at 00440f46/f54 FSTP,
            // x87expr `ret_00440f36 * slot[E+0xc] + [EDI]`)
            tp[0] = (float)((long double)FastMath_Cos(edge - g_fPi_53bea0 * g_fHalf_53beac)
                            * clampedDist + originPos[0]);       // 00440f1f / 0f28 / 0f44 / 0f46
            tp[2] = (float)((long double)FastMath_Cos(edge) * clampedDist + originPos[2]); // 00440f48 / 0f4d / 0f51
        }
    }
}
RE_REPLACE_SIG(0x00440c00, ClampTargetPoint, "component", "83ec10538b");

// 0x00440f60 __thiscall(CFortressComponent *self, const float *targetPos,
// const float *originPos, float rangeScale), RET 0xc. Range gate + turret animation
// channel slew; returns the remaining aim error (channel units), or 100.0f when the
// target is out of range. All 6 callers sit inside CFortressComponent_UpdateWeaponTargetingAndFire (0x00441290, hooked at :3604; 0x00441464, 0x004415c9,
// 0x004419c8 and 3 more).
// Deviations from P100e (all seen in the asm this session):
//  - the arcLimit gate at 004410d1 is `TEST AH,0x40 / JNZ`: the fabs(relAngle) early
//    return runs for def->arcMin1c8 == 0.0f OR unordered (prep: `== 0.0f` only);
//  - the upper range gate 0044101f..2c is `TEST AH,0x1 / JZ`: out of range only when
//    dist >= max ORDERED (prep `!(dist < max)` also returns for a NaN max);
//  - relAngle's -2pi wrap (004410ac..0cf) and the [0,1] lower clamp of the desired
//    channel (0044118b..0x0044119a) run for UNORDERED values too;
//  - relAngle is measured against baseYaw = placementAngle + fortress->heading +
//    def->aimParam1bc + def->angleOffset reduced into [0,2pi) by a subtract loop.
// M143g (review 1126 #16, second site): the asm returns in ST0 and NEVER rounds the
// early-path value - 00441268 FCOM 0 / TEST AH,0x1 / JZ / 00441275 FCHS then
// 00441279 RET 0xc hands back the UNROUNDED 80-bit |relAngle| (the tail path returns
// the float slot via 0044125f FLD [ESP+0x14], which stays exactly representable in
// ST0). Declared `ld` per the x87.h ST0 convention; the float-typed 1998 callers and
// the float-typed RE_FUNC/Comp_AimTurret macro round it once with their FSTP dword,
// like the original did.
long double __attribute__((thiscall)) Component_AimTurretAtTarget(CFortressComponent *self,
                                                                  const float *targetPos,
                                                                  const float *originPos,
                                                                  float rangeScale)
{
    CComponentDef *def = self->def;                              // 00440f64 MOV EAX,[ESI+0x54c]
    CFortress *fort = self->fortress;                            // 00440f6a MOV ECX,[ESI+0x3f0]
    // Rounding points of the original (the frame slots are at [ESP+0xc] = targetAngle,
    // [ESP+0x10] = dz, [ESP+0x14] = twoPi then maxRange, [ESP+0x4] = dx): minRange is
    // NEVER stored (80-bit until the 00441010 FCOMP), maxRange is rounded by the 00440fc2
    // FSTP [ESP+0x14] and re-loaded from that slot for the doubling (00440fc8 FLD) and the
    // 00441023 FCOMP [ESP+0x14] (slot E+0xc, arg3), and dist is rounded once by 0044100a FST [ESP+0xc] - the min gate
    // uses the 80-bit pair, the max gate the rounded pair.
    long double minRange = (long double)self->minRange5b4 * def->rangeScale_e0 /
                           ((long double)rangeScale * k_fFour_53bef4);   // 00440f70..0f8c FDIVP
    long double maxRange = self->maxRange5b8;                    // 00440f94 FLD [ESI+0x5b8]
    if ((fort->flags2e0 & 0x100000u) != 0)                       // 00440f86/0f8e TEST,0x100000
        maxRange *= k_fRangeBoost_53bee4;                        // 00440f9c FMUL [0x0053bee4]
    maxRange = maxRange * rangeScale * def->rangeScale_e0;       // 00440fab / 00440fb7
    volatile float maxRangeF = (float)maxRange;                  // 00440fc2 FSTP [ESP+0x14]
    if (!(targetPos[1] > k_fGroundY_53bef8)) {                   // 00440fb1 FCOMP [0x0053bef8]
                                                                 // TEST AH,0x41 / JZ skips the
        minRange = minRange + minRange;                          //   doubling only when t1 > 50
        maxRangeF = maxRangeF + maxRangeF;                       // 00440fce / 00440fd2
    }
    // M143g (review 1126 #16, asm re-read 2026-11-28): the two differences run in
    // 80-bit (00440fd8..0fe6 FLD/FSUB pairs) and are FST to float slots at
    // 00440fea (dz -> [ESP+0x10]), 00440ff0 (dx -> [ESP+0x4]) and 00440ff6 (dz
    // again -> [ESP+0xc]). The squares are MIXED precisions - x87expr
    // 0x00440f60 --from 00440fd8 --to 0044102c:
    //   0044100a slot[E+0x4] = sqrt((([ECX+0x8]-[EAX+0x8]) * slot[E+0x4])
    //                              + (([ECX]-[EAX]) * ([ECX]-[EAX])))
    // i.e. dz80 * float(dz80) (00440ffe FMUL dword [ESP+0xc]) plus dx80 * dx80
    // (00441004 FMUL ST2), added dz-term-first (00441006 FADDP). The old code read
    // the volatile-float dx/dz for BOTH squares, float-rounding the operands and
    // shifting dist ~1 ULP when a difference is not exact in float (min gate
    // 00441010 / max gate 00441023 can flip).
    long double dx80 = (long double)targetPos[0] - (long double)originPos[0]; // 00440fd8/0fde/0fe6
    long double dz80 = (long double)targetPos[2] - (long double)originPos[2]; // 00440fde/0fe1
    volatile float dx = (float)dx80;                           // 00440ff0 FST [ESP+0x4]
    volatile float dz = (float)dz80;                           // 00440fea FST [ESP+0x10]
                                                                 // (slots feed the Atan2 call
                                                                 //  00441032..0f: MOVs [ESP+0x10]/[ESP+0x4])
    long double dist = x87_fsqrt(dz80 * (long double)dz + dx80 * dx80); // 00440ffa..1008
                                                                 // (dz*dzF first, FADDP)
    volatile float distF = (float)dist;                          // 0044100a FST [ESP+0xc]
    if (!(dist > minRange))                                      // 00441010..1019 FCOMP (80-bit
        return k_fOutOfRange_53befc;                             //   dist vs 80-bit min) /
                                                                 //   TEST AH,0x41 / JNZ
    if (distF >= maxRangeF)                                      // 0044101f..102c FLD the rounded
                                                                 // dist, FCOM the rounded max /
                                                                 //   TEST AH,0x1 / JZ (ordered)
        return k_fOutOfRange_53befc;
    volatile float targetAngle = FastMath_Atan2(dx, dz);         // 00441032..103c; the 0044106b
                                                                 // FSTP [ESP+0xc] rounds it and
                                                                 // 00441097 FSUBR re-loads the slot
    volatile float twoPi = g_fPi_53bea0 + g_fPi_53bea0;// 00441059..105f FADD ST0,ST0;
                                                                 // 00441079 FSTP [ESP+0x14]
    long double baseYaw = (long double)self->placementAngle + fort->heading +
                          def->aimParam1bc + def->angleOffset;   // 0044104d..1071, that order,
                                                                 // never stored
    // 0044107d..1095: TEST AH,0x1 exits the loop when C0 is set, i.e. for baseYaw < twoPi OR
    // unordered, so a NaN baseYaw leaves the loop instead of spinning.
    while (!(baseYaw < (long double)twoPi) && baseYaw == baseYaw)
        baseYaw -= twoPi;
    long double relAngle = (long double)targetAngle - baseYaw;   // 00441097 FSUBR [ESP+0xc]
    if (relAngle > (long double)g_fPi_53bea0)               // 0044109b..10a6 FCOM pi /
        relAngle -= twoPi;                                       //   TEST AH,0x41 / JNZ
    if (!(relAngle >= -(long double)g_fPi_53bea0))          // 004410ac..10be FCOMPP /
        relAngle -= (long double)g_fPi_53bea0 *             //   TEST AH,0x1 / JZ (also NaN)
                    k_fNegTwo_53bef0;
    float arcLimit = def->arcMin1c8;                             // 004410d1 FLD [ECX+0x1c8]
    if (fpuC3EqOrNaN(arcLimit, g_fZero_53beb4)) {           // 004410d7..10e2 FCOMP 0 /
                                                                 // TEST AH,0x40 / JNZ 0x00441268
        if (!(relAngle >= 0.0L))                                 // 00441268 FCOM 0 / TEST AH,0x1 /
            relAngle = -relAngle;                                //   FCHS; POP ESI/POP ECX/RET 0xc
        return relAngle;                                         // 00441279 RET: the UNROUNDED
                                                                 // 80-bit |relAngle| in ST0,
                                                                 // channels untouched (M143g #16:
                                                                 // the old (float) cast added a
                                                                 // rounding the asm does not do)
    }
    // desired channel: relAngle mapped onto [arcMin1c8, arcMax1d0] and halved. The pair of
    // flags tests at 004410e8..0f01 mixes the arcLimit-vs-0 and relAngle-vs-0 comparisons;
    // arcLimit is already known ordered and != 0 here, so the branches reduce to:
    //   arcLimit > 0 : relAngle < 0 (ordered)      -> relAngle*0.5 / arcMax1d0
    //                  otherwise                   -> relAngle*-0.5 / arcLimit
    //   arcLimit < 0 : relAngle >= 0 (ordered)     -> relAngle*0.5 / arcMax1d0
    //                  otherwise (< 0 or NaN)      -> relAngle*-0.5 / arcLimit
    // desiredChan stays 80-bit (FMUL/FDIV/FSUB with no store until the FSTP of the FLIP):
    // relAngle was already unrounded, so the mapping is not rounded to float here.
    long double desiredChan;
    if (arcLimit > g_fZero_53beb4) {
        if (relAngle < (long double)g_fZero_53beb4)
            desiredChan = (relAngle * g_fHalf_53beac) / def->arcMax1d0;   // 00441108..110e
        else
            desiredChan = (relAngle * k_fNegHalf_53bec8) / arcLimit;           // 00441129..112f
    } else {
        if (relAngle >= (long double)g_fZero_53beb4)
            desiredChan = (relAngle * g_fHalf_53beac) / def->arcMax1d0;   // 0044111b..1121
        else
            desiredChan = (relAngle * k_fNegHalf_53bec8) / arcLimit;           // 00441129..112f
    }
    desiredChan = desiredChan - k_fNegHalf_53bec8;               // 0044113e FSUB [0x0053bec8]
                                                                 //   (adds 0.5)
    // Turret channel binding: a BehaviorWord block behind component+0x1d4 - [0] = channel
    // index into animChannel[], [1] = invert flag (00441135 MOV EAX,[ESI+0x1d4];
    // 0044113b MOV ECX,[EAX+0x4]; 00441148 MOV EAX,[EAX]).
    BehaviorWord *binding = self->slotData;
    int32_t invertChannel = binding[1].i;
    // The channel lives in memory and the asm rounds there: 0044115e FSTP stores the
    // flipped value and 0044116a FSUB re-LOADS the rounded float. A plain float* would let
    // GCC (default -fexcess-precision=fast) keep the 80-bit value in a register instead,
    // which changes the last bit of the result -> volatile float view, one view only.
    volatile float *chan = (volatile float *)&self->animChannel[binding[0].i]; // [ESI+EAX*4+0xdc]
    if (invertChannel != 0)                                      // 00441144 TEST ECX,ECX / JZ
        *chan = g_fOne_53beb8 - *chan;                           // 0044114a..115e (flip before)
    long double aimErrRaw = desiredChan - (long double)*chan;    // 00441160..116a (re-read chan)
    if (!(aimErrRaw >= 0.0L))                                    // 00441178..1183 FCOM 0 /
        aimErrRaw = -aimErrRaw;                                  //   TEST AH,0x1 / FCHS
    volatile float aimError = (float)aimErrRaw;                  // 00441187 FSTP [ESP+0x14]
    if (!(desiredChan >= 0.0L))                                  // 0044118b..119a TEST AH,0x1 /
        desiredChan = 0.0L;                                      //   JZ: clamps for < 0 OR NaN
    if (desiredChan > (long double)g_fOne_53beb8)                // 004411a0..11ab FCOM 1.0 /
        desiredChan = 1.0L;                                      //   TEST AH,0x41 / JNZ
    long double delta = desiredChan - (long double)*chan;        // 004411b5 FSUB [ECX]
    long double absDelta = delta;
    if (!(delta >= 0.0L))                                        // 004411b7..11c6 FCHS on C0
        absDelta = -absDelta;
    const float slewRate = self->aimSlewRate59c;                 // 004411c8 FCOMP [ESI+0x59c]
    if (absDelta > (long double)slewRate) {                      //   TEST AH,0x41 / JNZ skips for
                                                                 //   absDelta <= rate OR NaN
        long double dir;
        if (!(delta > 0.0L || delta < 0.0L))                     // 004411d5..11e0 TEST AH,0x40 /
            dir = 0.0L;                                          //   JZ: == 0 OR NaN -> 0.0f
        else if (delta < 0.0L)                                   // 004411ec..11f7 FCOMP 0 /
            dir = (long double)g_fNeg1_53bedc;                   //   TEST AH,0x1 / JZ -> +1.0f
        else
            dir = 1.0L;
        delta = dir * slewRate;                                  // 00441207 FMUL [ESI+0x59c]
    }
    *chan = (float)((long double)*chan + delta);                 // 0044120d FADD [ECX]; 120f FSTP
    if (*chan >= g_fOne_53beb8)                                  // 00441211..1234: FCOMP 1.0 /
        *chan = g_fOne_53beb8;                                   //   TEST AH,0x1 / JNZ skips for
                                                                 //   chan < 1 OR unordered
    if (invertChannel != 0)                                      // 0044123a..125d
        *chan = g_fOne_53beb8 - *chan;                           //   flip after the slew
    return aimError;                                             // 0044125f FLD [ESP+0x14]
}
RE_REPLACE_SIG(0x00440f60, Component_AimTurretAtTarget, "component", "51568bf18b");



// ----------------------------------------------------------------------------
// I115 chunk 4 (session 145, M100d_reply): CFortressComponent_UpdateWeapon-
// TargetingAndFire 0x00441290 - __thiscall (ECX = component), RET 0, body
// 0x00441290..0x00442928 (5785 bytes, Ghidra THIS session). Per-tick weapon logic:
// energy gate (comp unk58c/unk590 * fortress scriptF1bb4 * 0.5|1.0 chosen by
// flags2e0 bit 0x80000), queued-target validity (targetQueue[0], mode not 8/9,
// decoy-proof visibility, CFortress_GetHorizontalDistanceSqTo 0x004af860 <
// 40000.0f), cursor-ray manual aiming against the ACTIVE CAMERA's target
// fortress (0x005bde80 holds the CCameraController pointer, its +0 dword the
// controlled fortress - 0x00441290 MOV EAX,[0x005bde80]; MOV EAX,[EAX] at
// 0x00441290/0x00441298, the pair component.h documents at 0x005bde7c/80; the
// M100d reply calls the same two loads g_ppLocalPlayerFortress), then per
// target kind: queued (3 lead-time iterations calling Fort_PredictMotion
// 0x00442930), floatstone deposit (mode 8), auto-target (the SAME lead math
// INLINED twice at 0x00441f1b..0x00442544 - checked against the Ghidra body of
// 0x00442930, CFortress_PredictFuturePositionAndHeading, THIS session), and the
// mode-9 area target (fortress scriptAiPoint1be8, 0x00442798 ADD EDX,0x1be8).
// All six arc gates compare the AimTurret return with component arcTolerance5a8
// as FCOM/FCOMP + TEST AH,0x41 -> x87_c0c3(err, tol): a NaN tolerance ENTERS the
// in-arc branch (the reply's plain `<=` differs for NaN; sites 0x00441469 /
// 0x004415d4 / 0x004419d3 / 0x00441bfe / 0x004425e8 / 0x004427b2). The
// rayGroundY != 0 manual branch gates on the AimTurret RETURN (0x004415d4
// FCOMP) but stores the immediate 0.0f to aimError5ac (0x004415da).
// In-arc targets pass Fortress_IsLineOfFireClearOfAllies 0x004325a0 (rebuilt,
// fortress.cpp:3757; nCheckMode = MOVSX byte def+0x224 = DEF_INT8(def,0x224),
// dist/angle factors = def+0x20c/0x210 per the push order at 0x004427d4..ee).
// Clear LOS + fortress flags bit 0x80000000 == 0 + def fireFnIndex != 0 +
// isAuthority(0x624) != 0 (0x00442844..6d) -> CFortress_RaiseAlertTimerByIndex
// (fort, 4) at 0x00442875 and the fire handler CALL [MOVSX(def+0x226)*4 +
// 0x00546a88](comp, MOVSX(def+0x227), def+0x214, 0) at 0x004428e2 - the same
// convention as the fire_weapon block of CFortressComponent_ExecuteTrigger-
// Action above. Slot 0x184 (component.h "gunnerSkill") gets the fire-result
// mode 0/1/2/3/4/5, 0x198/0x19c the manual aim flags, 0x1a0/0x1a4 the auto-aim
// flags (component.h fields autoAimClearLoS1a0/autoAimed1a4), and
// comp+0x410 CAttackTarget the fire target (type 1 comp / 2 fortress+localRay /
// 3 world pos). MODE-9 ORIGINAL BUG (0x004427ef..0x00442822): the LOS call
// reads BOTH 3-float groups from stack slots the function never wrote on this
// path (caller garbage - the computed muzzle origin at [ESP+0x48..0x50] is only
// the AimTurret origin argument); per the no-uninitialised rule fixed stand-ins
// are passed. Fire returns 1 (0x004428e9 MOV EAX,EDI with EDI=1); the no-fire
// tail is 0x004428f3: mode 9 -> clear autoTarget188; else no valid queued
// target -> CFortressComponent_AcquireAutoTarget 0x00442bf0 (NOT rebuilt here),
// else clear autoTarget188; all return 0.
// ----------------------------------------------------------------------------
#define Comp_AimTurret RE_FUNC(float(__attribute__((thiscall)) *)(CFortressComponent *, const float *, const float *, float), 0x00440f60) // RET 0xc, rebuilt above (goes through the hook)
#define Fort_PredictMotion RE_FUNC(float(__attribute__((thiscall)) *)(CFortress *, float *, float), 0x00442930) // RET 8, not rebuilt; projectile.h:237 has the same
#define Fort_IsLineOfFire RE_FUNC(int32_t(__attribute__((thiscall)) *)(CFortress *, float, float, float, float, float, float, int32_t, uint32_t, uint32_t), 0x004325a0) // RET 0x24, rebuilt (fortress.cpp)
#define CFortress_RaiseAlertTimerByIndex RE_FUNC(void(__attribute__((thiscall)) *)(CFortress *, int32_t), 0x0043cbb0) // RET 4, rebuilt (fortress.cpp) (H1: was Fort_RaiseAlertTimer)
#define Comp_HorizDistSq RE_FUNC(float(__attribute__((fastcall)) *)(CFortress *, CFortress *), 0x004af860) // 0x00441349 ECX = owner fort, EDX = target fort
#define Comp_AcquireAutoTarget RE_FUNC(void(__attribute__((thiscall)) *)(CFortressComponent *), 0x00442bf0) // RET 0, not rebuilt: random walk over the fortress target lists

// MODE-9 ORIGINAL BUG stand-ins (see block comment): the two LOS position groups
// come from stack slots never written on the mode-9 path.
static const float kMode9GarbageStartPos[3] = { 0.0f, 0.0f, 0.0f };
static const float kMode9GarbageEndPos[3]   = { 0.0f, 0.0f, 0.0f };

// 0x00441833..0x00441896 / 0x00441eb8..0x00441f1b: lead time over the XZ plane.
// The x87 sequence is NOT symmetric between the axes: 0x0044183b/441841 FSUB the
// dword slots in 80-bit registers, 0x0044184d FST [ESP+0x10] rounds the dX register
// into a dword slot, then 0x00441855 FMUL [ESP+0x10] squares dX as (dX80 * float
// dX80) while 0x0044185b FMUL ST2 squares dZ purely in 80-bit registers; FADDP,
// FSQRT, FDIV ProjArchetype.speed (+0x2c = 0x005acc9c), FST the dword lead, and
// FCOMP min-flight (+0x30 = 0x005acca0) with TEST AH,0x1 -> x87_c0 (lead < min OR
// NaN replaces, 0x0044188c stores the min dword over the FST result).
static float LeadTime2D(float tX, float oX, float tZ, float oZ, const uint8_t *pProjRec)
{
    long double dX = (long double)tX - (long double)oX;         // 80-bit FSUB result
    long double dZ = (long double)tZ - (long double)oZ;
    // M140i-1: 0044184d FST dword rounds dX, 00441855 FMUL dword [slot] reads the ROUNDED
    // value back. The old `(long double)(float)dX` cast is folded away by g++ under this
    // TU's default -fexcess-precision=fast (no re-round), so force the m32 round trip.
    volatile float dx32 = (float)dX;                            // FST [ESP+0x10] 0044184d
    long double dist = x87_fsqrt(dX * (long double)dx32 + dZ * dZ);
    long double lead = dist / (long double)*(const float *)(pProjRec + 0x2c);
    float leadTime = (float)lead;                       // 0x0044187b FST dword
    float minFlight = *(const float *)(pProjRec + 0x30);
    if (x87_c0(lead, (long double)minFlight))           // 0x0044187f FCOMP / TEST AH,0x1
        leadTime = minFlight;
    return leadTime;
}

// World position of component `c` on fortress `f` (muzzle/target placement: localPos
// rotated by the fortress heading, plus the fortress position). Written twice per
// use site in the original (two identical FastMath_Cos call pairs, e.g.
// 0x0044139f..0x004413d9) - mirrored here so no call can be CSE'd away.
static void CompWorldPos(CFortress *f, const CFortressComponent *c, float out[3])
{
    // All intermediates are long double (x87 80-bit) mirroring the FADD/FMUL register
    // chains; double would round differently when the localPos terms are huge and
    // cancel (self-test case 93 FAIL, +0x5ac, 2026-11-12).
    float fSin1 = FastMath_Cos((float)((long double)f->heading - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
    float fCos1 = FastMath_Cos(f->heading);
    out[1] = f->posY;
    out[0] = (float)((long double)fSin1 * (long double)c->localPos.z + (long double)fCos1 * (long double)c->localPos.x + (long double)f->posX);

    float fSin2 = FastMath_Cos((float)((long double)f->heading - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
    float fCos2 = FastMath_Cos(f->heading);
    out[2] = (float)(((long double)fCos2 * (long double)c->localPos.z + (long double)f->posZ) - (long double)fSin2 * (long double)c->localPos.x);
}

// 0x00441f1b..0x0044210e and 0x00442350..0x00442544: the motion extrapolation of
// Fort_PredictMotion (0x00442930) INLINED by the original, once for the auto
// target's fortress and once for the shooter's. Shape confirmed against Ghidra's
// 0x00442930 body (this session): the validity chain falls back to
// (angVel = 0, speed = f250) when any gate fails OR is NaN-unordered; then a
// constant-heading straight segment when |angVel| <= 0.001, else the circular
// chord (radius = (2*pi/|angVel|)*speed / 2*pi; chord = radius*sin(turn/2 ... )
// walked along velHeading - half the turn).
// IMPORTANT (this session): the FIRST hand transcription above failed the differential
// (case 61: aimError5ac off by ~0.04 rad) - the inlined copies use x87 register chains
// (fabs via FCOM/FCHS without store, FDIV ST0,ST2 ordering, NaN side of each TEST
// AH,0x41/0x01) that the reply's double-precision model does not reproduce. The inline
// blocks at 0x00441f1b and 0x00442350 are the 1998 compiler's copies of the standalone
// CFortress_PredictFuturePositionAndHeading 0x00442930 (same gate chain and constants:
// 0x00441f5b..0x0044204c == Ghidra's 0x004429a5..0x00442a4e, 0x00442095 FADD ST0,ST0 ==
// the fTwoPi doubling, etc.), so the exact mirror is to CALL that function: same machine
// code the original ran, no re-derivation.
static void PredictMotionInline(CFortress *f, float leadTime, float outPos[3], float *outYaw)
{
    *outYaw = Fort_PredictMotion(f, outPos, leadTime);
}

int __attribute__((thiscall)) CFortressComponent_UpdateWeaponTargetingAndFire(CFortressComponent *self)
{
    CFortress *playerFort = *((CFortress **)g_pCameraController_5bde80);  // 0x00441290/98 two loads
    int32_t bManualAimActive;
    if (playerFort != NULL) {
        bManualAimActive = playerFort->rayHitValid138;      // 0x004412a8 MOV ECX,[EBX+0x138]
    } else {
        bManualAimActive = 0;
    }

    CFortress *owner = self->fortress;                      // 0x004412ba
    int32_t bHasEnergy = 0;                                 // [ESP+0x24] (slot E-0x54)
    uint32_t uDecoyProof = owner->flags2e0 & 0x80000;       // 0x004412c4..ca
    float fCostFactor = (uDecoyProof != 0) ? g_fHalf_53beac : g_fOne_53beb8;
    long double fScaledCost = (long double)self->unk58c * (long double)owner->scriptF1bb4
                              * (long double)fCostFactor;   // FLD cost; FMUL [fort+0x1bb4]; FMUL ST2
    if ((long double)self->unk590 >= fScaledCost) {         // 0x004412f8 FCOMPP / TEST AH,0x1: e < cost|NaN skips
        bHasEnergy = 1;
    }

    CFortressComponent *pQueued = self->targetQueue[0];     // 0x0044130b
    int32_t bValidQueued = 0;                               // [ESP+0x40] (slot E-0x38)
    if (pQueued != NULL) {
        int32_t nMode = self->i180;
        if (nMode != 9 && nMode != 8) {
            int bVisOk = 1;
            if (uDecoyProof == 0) {
                uint32_t uTargetFlags = pQueued->fortress->flags2e0;
                if ((uTargetFlags & 1) != 0 && (uTargetFlags & 2) == 0)
                    bVisOk = 0;
            }
            if (bVisOk) {
                float distSq = Comp_HorizDistSq(owner, pQueued->fortress); // 0x00441349
                if (!(distSq >= k_fDistBound40000_53bf00)) // 0x0044134e FCOMP; TEST AH,1; JZ skip
                    bValidQueued = 1;
            }
        }
    }

    float vOriginPos[3], vTargetPos[3];

    if (bManualAimActive != 0 && (self->stateFlags & 0x08) != 0 &&
        self->fortress == playerFort && self->ownerFortress == playerFort)
    {
        // 0x00441397..a8: FCOMP 0.0 / TEST AH,0x40 (= C3: equal OR unordered) / JZ 0x441507:
        // the "store the AimTurret error" branch runs for rayGroundY == 0 OR NaN.
        if (fpuC3EqOrNaN(playerFort->rayGroundY, g_fZero_53beb4)) {
            CompWorldPos(playerFort, self, vOriginPos);
            float fErr = Comp_AimTurret(self, &playerFort->rayGroundX, vOriginPos, 1.0f);
            self->aimError5ac = fErr;                      // 0x0044146f FSTP [ESI+0x5ac]
            self->weapon19c = 1;                           // 0x0044147a (manual aimed)
            if (!x87_c0c3((long double)fErr, (long double)self->arcTolerance5a8))
                goto lab_4428f3;
            CFortress *fortNow = self->fortress;
            self->powered198 = 1;                          // manual aim inside the arc
            if ((fortNow->flags & 0x40000000u) == 0 || self->def->fireFnIndex == 0
                || self->isAuthority == 0)
                goto lab_4428f3;
            CFortress_RaiseAlertTimerByIndex(fortNow, 4);
            CFortress *fortAim = self->fortress;
            self->target.type = 3;                         // 0x004414d3
            self->target.pos.x = fortAim->rayGroundX;
            self->target.pos.y = fortAim->rayGroundY;
            self->target.pos.z = fortAim->rayGroundZ;
            self->gunnerSkill = 5;                         // fire-result mode 5
            goto lab_4428ac;
        } else {
            self->weapon19c = 1;
            CompWorldPos(playerFort, self, vOriginPos);
            Comp_AimTurret(self, &playerFort->rayGroundX, vOriginPos, 1.0f); // return DISCARDED:
            self->aimError5ac = 0.0f;                      // 0x004415da stores the immediate 0;
            if (!x87_c0c3(0.0L, (long double)self->arcTolerance5a8))
                goto lab_4428f3;                           // gate = FLD 0.0 (0x004415ce) FCOMP tol
                                                           //   (0x004415d4); the AimTurret ST0 is
                                                           //   popped by 0x004415e9 FSTP ST0
            CFortress *fortNow = self->fortress;
            self->powered198 = 1;
            if ((fortNow->flags & 0x40000000u) == 0 || self->def->fireFnIndex == 0
                || self->isAuthority == 0)
                goto lab_4428f3;
            CFortress_RaiseAlertTimerByIndex(fortNow, 4);
            CFortress *fortAim = self->fortress;
            self->target.type = 2;                         // 0x00441639: fortress + local pos
            self->target.obj = fortAim;
            self->target.pos.x = fortAim->localRayX;
            self->target.pos.y = fortAim->localRayY;
            self->target.pos.z = fortAim->localRayZ;
            self->gunnerSkill = 4;
            self->curSlot = 7;
            self->slotData = (BehaviorWord *)self->slotBlock[7];
            {
                CComponentDef *pDefFire = self->def;
                WeaponFireHandlerFn pfnFire =
                    (WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[(int)pDefFire->fireFnIndex];
                pfnFire(self, (int)pDefFire->fireFnArg, (const uint8_t *)pDefFire + 0x214, 0);
            }
            return 1;
        }
    }

    if (bHasEnergy == 0)
        return 0;

    if (bValidQueued != 0) {
        CompWorldPos(owner, self, vOriginPos);
        CompWorldPos(pQueued->fortress, pQueued, vTargetPos);
        self->autoAimed1a4 = 1;
        for (int i = 3; i != 0; --i) {
            const uint8_t *pProj = (const uint8_t *)PROJ_ARCHETYPES + (int)self->def->projType228 * 0x9c;
            float fLeadTime = LeadTime2D(vTargetPos[0], vOriginPos[0],
                                         vTargetPos[2], vOriginPos[2], pProj);

            float predPos[3];
            CFortress *pTargetFort = self->targetQueue[0]->fortress;
            float fPredYaw = Fort_PredictMotion(pTargetFort, predPos, fLeadTime);
            float fPTCos = FastMath_Cos(fPredYaw);
            float fPTSin = FastMath_Cos((float)((long double)fPredYaw - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
            CFortressComponent *pTComp = self->targetQueue[0];
            vTargetPos[1] = predPos[1];
            vTargetPos[0] = (float)((long double)pTComp->localPos.x * (long double)fPTCos + (long double)fPTSin * (long double)pTComp->localPos.z + (long double)predPos[0]);
            vTargetPos[2] = (float)(((long double)fPTCos * (long double)pTComp->localPos.z + (long double)predPos[2]) - (long double)pTComp->localPos.x * (long double)fPTSin);

            float ownerPredPos[3];
            float fPredOwnerYaw = Fort_PredictMotion(self->fortress, ownerPredPos, fLeadTime);
            float fPOCos = FastMath_Cos(fPredOwnerYaw);
            float fPOSin = FastMath_Cos((float)((long double)fPredOwnerYaw - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
            vOriginPos[0] = (float)((long double)fPOCos * (long double)self->localPos.x + (long double)fPOSin * (long double)self->localPos.z + (long double)ownerPredPos[0]);
            vOriginPos[2] = (float)(((long double)fPOCos * (long double)self->localPos.z + (long double)ownerPredPos[2]) - (long double)fPOSin * (long double)self->localPos.x);
            vOriginPos[1] = ownerPredPos[1];
        }

        float fErr = Comp_AimTurret(self, vTargetPos, vOriginPos, self->def->fStat1fc);
        self->aimError5ac = fErr;
        if (x87_c0c3((long double)fErr, (long double)self->arcTolerance5a8)) {
            CComponentDef *pDef = self->def;
            if (Fort_IsLineOfFire(self->fortress,
                                  vOriginPos[0], vOriginPos[1], vOriginPos[2],
                                  vTargetPos[0], vTargetPos[1], vTargetPos[2],
                                  (int)DEF_INT8(pDef, 0x224),
                                  pDef->losDistFactor20c, pDef->losAngleFactor210) != 0)
            {
                CFortress *fortNow = self->fortress;
                self->autoAimClearLoS1a0 = 1;
                if ((fortNow->flags & 0x80000000u) == 0 && self->def->fireFnIndex != 0
                    && self->isAuthority != 0)
                {
                    CFortress_RaiseAlertTimerByIndex(fortNow, 4);
                    self->target.type = 1;                 // component
                    self->target.obj = self->targetQueue[0];
                    self->curSlot = 7;
                    self->slotData = (BehaviorWord *)self->slotBlock[7];
                    self->gunnerSkill = 0;
                    {
                        CComponentDef *pDefFire = self->def;
                        WeaponFireHandlerFn pfnFire =
                            (WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[(int)pDefFire->fireFnIndex];
                        pfnFire(self, (int)pDefFire->fireFnArg, (const uint8_t *)pDefFire + 0x214, 0);
                    }
                    return 1;
                }
            }
        }
        goto lab_4428f3;
    }

    if (self->resourceTarget18c != NULL && self->i180 == 8 &&
        self->def->arcGroundFlag225 != 0)
    {
        CompWorldPos(owner, self, vOriginPos);
        vTargetPos[0] = self->resourceTarget18c->pos[0];
        vTargetPos[1] = self->resourceTarget18c->pos[1];
        vTargetPos[2] = self->resourceTarget18c->pos[2];
        float fErr = Comp_AimTurret(self, vTargetPos, vOriginPos, 1.0f);
        self->aimError5ac = fErr;
        self->autoAimed1a4 = 1;
        if (x87_c0c3((long double)fErr, (long double)self->arcTolerance5a8)) {
            CComponentDef *pDef = self->def;
            if (Fort_IsLineOfFire(self->fortress,
                                  vOriginPos[0], vOriginPos[1], vOriginPos[2],
                                  vTargetPos[0], vTargetPos[1], vTargetPos[2],
                                  (int)DEF_INT8(pDef, 0x224),
                                  pDef->losDistFactor20c, pDef->losAngleFactor210) != 0)
            {
                CFortress *fortNow = self->fortress;
                self->autoAimClearLoS1a0 = 1;
                if ((fortNow->flags & 0x80000000u) == 0 && self->def->fireFnIndex != 0
                    && self->isAuthority != 0)
                {
                    CFortress_RaiseAlertTimerByIndex(fortNow, 4);
                    self->target.type = 3;
                    self->target.pos.x = vTargetPos[0];
                    self->target.pos.y = vTargetPos[1];
                    self->target.pos.z = vTargetPos[2];
                    self->gunnerSkill = 2;
                    self->curSlot = 7;
                    self->slotData = (BehaviorWord *)self->slotBlock[7];
                    {
                        CComponentDef *pDefFire = self->def;
                        WeaponFireHandlerFn pfnFire =
                            (WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[(int)pDefFire->fireFnIndex];
                        pfnFire(self, (int)pDefFire->fireFnArg, (const uint8_t *)pDefFire + 0x214, 0);
                    }
                    return 1;
                }
            }
        }
        goto lab_4428f3;
    }

    if (self->autoTarget188 != NULL && self->i180 != 0) {
        CFortress *fort2 = self->fortress;
        int bVisOk = 1;
        if ((fort2->flags2e0 & 0x80000) == 0) {
            uint32_t uTargetFlags = self->autoTarget188->fortress->flags2e0;
            if ((uTargetFlags & 1) != 0 && (uTargetFlags & 2) == 0)
                bVisOk = 0;
        }
        if (bVisOk) {
            CompWorldPos(fort2, self, vOriginPos);
            CompWorldPos(self->autoTarget188->fortress, self->autoTarget188, vTargetPos);
            self->autoAimed1a4 = 1;
            int nIter = 3;
            do {
                const uint8_t *pProj = (const uint8_t *)PROJ_ARCHETYPES + (int)self->def->projType228 * 0x9c;
                float fLeadTime = LeadTime2D(vTargetPos[0], vOriginPos[0],
                                             vTargetPos[2], vOriginPos[2], pProj);

                CFortressComponent *pTComp = self->autoTarget188;
                float predPos[3], fPredYaw;
                PredictMotionInline(pTComp->fortress, fLeadTime, predPos, &fPredYaw);
                float fPTCos = FastMath_Cos(fPredYaw);
                float fPTSin = FastMath_Cos((float)((long double)fPredYaw - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
                vTargetPos[1] = predPos[1];
                vTargetPos[0] = (float)((long double)pTComp->localPos.x * (long double)fPTCos + (long double)fPTSin * (long double)pTComp->localPos.z + (long double)predPos[0]);
                vTargetPos[2] = (float)(((long double)fPTCos * (long double)pTComp->localPos.z + (long double)predPos[2]) - (long double)fPTSin * (long double)pTComp->localPos.x);

                float ownerPredPos[3], fPredOwnerYaw;
                PredictMotionInline(self->fortress, fLeadTime, ownerPredPos, &fPredOwnerYaw);
                float fPOCos = FastMath_Cos(fPredOwnerYaw);
                float fPOSin = FastMath_Cos((float)((long double)fPredOwnerYaw - (long double)g_fPi_53bea0 * (long double)g_fHalf_53beac));
                vOriginPos[0] = (float)((long double)fPOCos * (long double)self->localPos.x + (long double)fPOSin * (long double)self->localPos.z + (long double)ownerPredPos[0]);
                vOriginPos[2] = (float)(((long double)fPOCos * (long double)self->localPos.z + (long double)ownerPredPos[2]) - (long double)fPOSin * (long double)self->localPos.x);
                vOriginPos[1] = ownerPredPos[1];
            } while (--nIter != 0);

            float fErr = Comp_AimTurret(self, vTargetPos, vOriginPos, self->def->fStat1fc);
            self->aimError5ac = fErr;
            if (x87_c0c3((long double)fErr, (long double)self->arcTolerance5a8)) {
                CComponentDef *pDef = self->def;
                if (Fort_IsLineOfFire(self->fortress,
                                      vOriginPos[0], vOriginPos[1], vOriginPos[2],
                                      vTargetPos[0], vTargetPos[1], vTargetPos[2],
                                      (int)DEF_INT8(pDef, 0x224),
                                      pDef->losDistFactor20c, pDef->losAngleFactor210) != 0)
                {
                    CFortress *fortNow = self->fortress;
                    self->autoAimClearLoS1a0 = 1;
                    if ((fortNow->flags & 0x80000000u) == 0 && self->def->fireFnIndex != 0
                        && self->isAuthority != 0)
                    {
                        CFortress_RaiseAlertTimerByIndex(fortNow, 4);
                        self->target.obj = self->autoTarget188;
                        self->target.type = 1;
                        self->gunnerSkill = 1;
                        self->curSlot = 7;
                        self->slotData = (BehaviorWord *)self->slotBlock[7];
                        {
                            CComponentDef *pDefFire = self->def;
                            WeaponFireHandlerFn pfnFire =
                                (WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[(int)pDefFire->fireFnIndex];
                            pfnFire(self, (int)pDefFire->fireFnArg, (const uint8_t *)pDefFire + 0x214, 0);
                        }
                        return 1;
                    }
                }
            }
            goto lab_4428f3;
        }
    }

    if (self->i180 != 9)
        goto lab_4428fc;

    {
        CompWorldPos(owner, self, vOriginPos);
        float fErr = Comp_AimTurret(self, owner->scriptAiPoint1be8, vOriginPos, self->def->fStat1fc);
        self->aimError5ac = fErr;
        self->autoAimed1a4 = 1;
        if (x87_c0c3((long double)fErr, (long double)self->arcTolerance5a8)) {
            CComponentDef *pDef = self->def;
            // MODE-9 ORIGINAL BUG: target 3-float group [ESP+0x54..0x5c] is caller-garbage
            // in the original; start 3-float group is vOriginPos (00442811..00442822).
            if (Fort_IsLineOfFire(self->fortress,
                                  vOriginPos[0], vOriginPos[1], vOriginPos[2],
                                  kMode9GarbageEndPos[0], kMode9GarbageEndPos[1], kMode9GarbageEndPos[2],
                                  (int)DEF_INT8(pDef, 0x224),
                                  pDef->losDistFactor20c, pDef->losAngleFactor210) != 0)
            {
                CFortress *fortNow = self->fortress;
                self->autoAimClearLoS1a0 = 1;
                if ((fortNow->flags & 0x80000000u) == 0 && self->def->fireFnIndex != 0
                    && self->isAuthority != 0)
                {
                    CFortress_RaiseAlertTimerByIndex(fortNow, 4);
                    CFortress *fortArea = self->fortress;
                    self->target.type = 3;
                    self->target.pos.x = fortArea->scriptAiPoint1be8[0];
                    self->target.pos.y = fortArea->scriptAiPoint1be8[1];
                    self->target.pos.z = fortArea->scriptAiPoint1be8[2];
                    self->gunnerSkill = 3;
                    goto lab_4428ac;
                }
            }
        }
    }

lab_4428f3:
    if (self->i180 == 9)                                  // 0x004428f3
        goto lab_clear_auto;

lab_4428fc:
    if (bValidQueued == 0) {
        Comp_AcquireAutoTarget(self);                     // 0x00442906 (random target pick, not rebuilt)
        return 0;
    }

lab_clear_auto:
    self->autoTarget188 = NULL;                           // 0x00442915
    return 0;

lab_4428ac:
    self->curSlot = 7;                                    // 0x004428ac..bc
    self->slotData = (BehaviorWord *)self->slotBlock[7];

    // (LAB_004428c2 label removed 2026-11-19, M137a: nothing referred to it. The
    // original jumps to 0x004428c2 from 00441d0a and 004426d6 - both paths inline
    // this block above, each after its own curSlot=7 stores at 00441cfa/00441d04
    // and 004426c6/004426d0; the JMP 00441502->LAB_004428ac flows in via
    // lab_4428ac here, exactly as the asm falls 004428bc -> 004428c2.)
    {
        CComponentDef *pDefFire = self->def;              // 0x004428c2..e2
        WeaponFireHandlerFn pfnFire =
            (WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[(int)pDefFire->fireFnIndex];
        pfnFire(self, (int)pDefFire->fireFnArg, (const uint8_t *)pDefFire + 0x214, 0);
    }
    return 1;
}
RE_REPLACE_SIG(0x00441290, CFortressComponent_UpdateWeaponTargetingAndFire, "component", "a180de5b00");

// =====================================================================================
// I115 chunk 5 (session 146, M100e_reply; P100g/P100h prepared code, adjusted to this
// header's field names). Offsets/gates checked against Ghidra C (0x00442930, 0x00442bf0)
// and the full asm dump (0x00442e30) THIS session.
// =====================================================================================

// ---- callees / constants used below (VAs read from this session's asm/decomp) ----
#ifndef g_uAlertColorLo_576958
#endif
#ifndef g_uColor4_576959
#endif
#ifndef k_fDamageTake010_53bf10
#endif
#ifndef k_fBonusPower090_53bf14
#endif

// 0x0043ca70 DamageAttribution_UpdateLastAttacker, REBUILT in fortress.cpp
// (RE_REPLACE_SIG "538a5c2408"): fastcall CL=player byte, EDX=5-byte lastAttacker
// buffer, PUSH pTime then pAttacker; no ADD ESP at the callers 00442ea7/00442ec6 -> RET 8.
#ifndef DamageAttribution_UpdateLastAttacker
#define DamageAttribution_UpdateLastAttacker                                        \
    RE_FUNC(void (__attribute__((fastcall)) *)(uint8_t ownerPlayer,                 \
                                               uint8_t *pLastAttackerBuf5,          \
                                               void *pAttacker, int32_t *pTimeMs),  \
              0x0043ca70)
#endif
// 0x00482290 CUiTreeNode_TriggerAlertFlash, REBUILT in world.cpp (RE_REPLACE_SIG
// "8b54240453"); push order 00442e5d-63 = (2, 10, AL=[0x00576959], DL=[0x00576958],
// flag) with ECX = the node -> RET 0x14.
#ifndef CUiTreeNode_TriggerAlertFlash
#define CUiTreeNode_TriggerAlertFlash                                               \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pNode, int32_t nPriority,      \
                                               int32_t uTimer, uint32_t uColor1,    \
                                               uint32_t uColor2, int32_t bPropagate), \
              0x00482290)
#endif
// 0x00443170 CFortressComponent_UpdateDamageSmokeState: 00442f84 CALL with only ECX
// (no stack args, no ADD ESP) -> thiscall, RET 0. Not rebuilt elsewhere.
#ifndef Comp_UpdateDamageSmokeState
#define Comp_UpdateDamageSmokeState \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x00443170)
#endif
// 0x00443ce0 CDamageStatScaler_UpdateStatsForHealth: 00442f8f-96 PUSH raw bits of
// health, ECX = [ESI+0x620]; no ADD ESP -> thiscall, RET 4. Not rebuilt elsewhere.
#ifndef DamageStatScaler_UpdateForHealth
#define DamageStatScaler_UpdateForHealth \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pScaler, float health), 0x00443ce0)
#endif
// 0x004adab0 FastMath_RandomMod, REBUILT in explore.cpp (RE_REPLACE_SIG "568bf1e8e8",
// ECX arg, RET 0 - explore.cpp:3609).
#ifndef FastMath_RandomMod
#define FastMath_RandomMod \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(int32_t), 0x004adab0)
#endif
// 0x0043caf0 Player_ArePlayersEnemies, REBUILT in fortress.cpp (RE_REPLACE_SIG
// "568b35a8c4"); call form 00442de3-ish: MOV CL,[ESI+0x3f9]; MOV DL,[cand+0x3f9]; RET 0.
#ifndef Player_ArePlayersEnemies
#define Player_ArePlayersEnemies \
    RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t playerA, uint8_t playerB), 0x0043caf0)
#endif

// CFortress target-list-1 entry idx: the 8 dwords at +0x1c38..+0x1c57 (component.h
// names only entry 0, primaryFortress, entries 1..7 are pad_1c3c; the count that
// 0x00442bf0 bounds the walk by is targetFortCount1d38 at +0x1d38). The addressing
// [fortress + idx*4 + 0x1c38] is the original's (00442cc4/00442d65/00442d9a).
static CFortress *Fort_NthTargetFortress1(CFortress *fort, int32_t idx)
{
    return *(CFortress **)((uint8_t *)fort + 0x1c38 + (uint32_t)idx * 4);
}

// 0x00442930 CFortress_PredictFuturePositionAndHeading (also called Fort_PredictMotion
// through the RE_FUNC macro above; that macro now hits this body via the patched entry).
// __thiscall(CFortress *fort [ECX], float *pOutPos [E+0x4], float fLeadTime [E+0x8]),
// RET 8. flags bit 0x200 ("moving", component.h:582) clear = pass-through of posX/Y/Z
// and heading (0044293b-66). Else use the smoothed f42c/f430 ONLY when the gates at
// 0044299c-00442a1a all hold (|f42c-f250| <= |f250|*0.125, |f430| <= |f244|*4.0,
// lead*|f430|*0.5 <= 1.5); otherwise the raw |f250| with angVel 0 (00442a4a). Then
// |angVel| <= 0.001: straight-line (00442b7f); bigger: circular CHORD path (00442aa5)
// where the 2pi in radius = ((2pi/angVel)*speed)/2pi cancels and the half-angle cosine
// cos(angVel*lead*0.5) divides the chord. Heading is ALWAYS f244*lead + heading,
// normalised through FastMath_NormalizeAngleRadians 0x004adac0 (00442bbc..).
float __attribute__((thiscall)) CFortress_PredictFuturePositionAndHeading(
        CFortress *fort, float *pOutPos, float fLeadTime)
{
    pOutPos[1] = fort->posY;                                   // 0044293b FSTP [eax+4]
    if ((fort->flags & 0x200u) == 0) {                         // 00442947
        pOutPos[0] = fort->posX;
        pOutPos[2] = fort->posZ;
        return fort->heading;                                  // 00442966
    }

    float speed = fort->f42c;                                  // 0044296b (smoothed lin)
    float angVel = fort->f430;                                 // 00442971 (smoothed ang)
    bool bUseSmoothed = false;

    // M143o (review 1126 CHECK row): every compare in this chain is an x87 flag test,
    // not an IEEE one. 0044298b FCOMP 0.0 + 00442993 TEST AH,0x1 (C0 = "< OR
    // unordered") + JNZ 0x00442a4a, so the refinement runs only on an ORDERED
    // product >= 0; the fabs sites (004429b0/cb/ed/a02/a28/a68/a87, all TEST AH,0x1
    // + FCHS) NEGATE a NaN; and 004429d8/a15/a43/a9c (TEST AH,0x41 = "<= OR
    // unordered") take the smooth/straight arm on a NaN. All written as x87_c0 /
    // x87_c0c3 (src/game/x87.h); identical to the old C for finite operands.
    if (!x87_c0((long double)fort->f250 * (long double)fort->f42c, 0.0L)) {
        // 142-fix-2: |f42c-f250| and |f250|*0.125 stay in x87 registers the whole
        // gate (004429a2..004429d4: FSUB/FMUL, FCHS, FCOMP - no FST/FSTP), so the
        // <= test must see the UNROUNDED difference; a float staging rounds it
        // under -ffloat-store and can flip the gate on boundary values.
        long double fDiff = (long double)fort->f42c - fort->f250;
        if (x87_c0(fDiff, 0.0L))                                 // 004429a8..b5
            fDiff = -fDiff;                                      // 004429b5 FCHS
        long double fThresh = (long double)fort->f250 * k_fSpeedWin0125_53bf04;
        if (x87_c0(fThresh, 0.0L))                               // 004429c3..d0
            fThresh = -fThresh;
        if (x87_c0c3((long double)fDiff, (long double)fThresh)) {  // 004429d2..dd
            float fA430 = fort->f430;
            if (x87_c0((long double)fA430, 0.0L))               // 004429e5..f2
                fA430 = -fA430;
            float fA244 = fort->f244;
            if (x87_c0((long double)fA244, 0.0L))               // 004429fa..a07
                fA244 = -fA244;
            if (x87_c0c3((long double)fA430,
                         (long double)fA244 * (long double)k_fFour_53bef4)) {   // 00442a0f..18
                float fA430b = fort->f430;
                if (x87_c0((long double)fA430b, 0.0L))          // 00442a20..2d
                    fA430b = -fA430b;
                if (x87_c0c3((long double)fLeadTime * (long double)fA430b *
                             (long double)g_fHalf_53beac,
                             (long double)k_fTurnCap15_53bf08))   // 00442a3b..48
                    bUseSmoothed = true;                       // 00442a1a -> LAB_00442a5c
            }
        }
    }
    if (!bUseSmoothed) {                                       // 00442a4a fallback
        speed = fort->f250;
        angVel = 0.0f;
    }

    if (x87_c0((long double)speed, 0.0L))                       // 00442a60..73
        speed = -speed;                                        // 00442a5c FABS
    float fAbsAng = angVel;
    if (x87_c0((long double)angVel, 0.0L))                      // 00442a7b..8c
        fAbsAng = -angVel;

    // 142-fix-2: fDzTerm is NEVER spilled in 00442b7f../00442aa5..: the product
    // stays in ST0 through the 00442bbc FADD posZ and only the 00442bc6 FSTP
    // rounds (x87expr `slot = (ret * slot[E-0xc] ... ) + [ESI+0x200]`).
    long double fDzTerm;
    if (x87_c0c3((long double)fAbsAng, (long double)k_fEpsCirc001_53bf0c)) {   // 00442a8e..9f
        // 00442b7f straight-line: X = cos(velAngle - pi/2)*speed*lead + posX,
        // Z += cos(velAngle)*speed*lead. FMUL/FMUL/FADD at 80-bit, one rounding
        // at the 00442ba6 FSTP -> long double chain.
        float fCosX = FastMath_Cos(fort->f220 - g_fPi_53bea0 * g_fHalf_53beac);
        pOutPos[0] = (float)(((long double)fCosX * speed * fLeadTime) + fort->posX);
        float fCosZ = FastMath_Cos(fort->f220);
        fDzTerm = (long double)fCosZ * speed * fLeadTime;
    } else {
        // 00442aa5 circular motion: travel along the CHORD of the swept arc.
        float fTwoPi = g_fPi_53bea0 + g_fPi_53bea0;          // exact doubling
        float fTotalTurn = angVel * fLeadTime;               // 00442ac4 FSTP [E-0xc]
        // 00442ab9..adc: (2pi/angVel)*speed/2pi runs at 80-bit, ONE rounding at
        // the adc FSTP slot; fstore per-op float rounding diverges.
        float fRadius = (float)(((long double)fTwoPi / angVel * speed) / fTwoPi);
        float fSinTotal = FastMath_Cos(fTotalTurn - g_fPi_53bea0 * g_fHalf_53beac);
        // num is rounded to FLOAT by the FSTP [E-0x4] at 00442b02 BEFORE the
        // FDIVR 00442b0f - keeping the product in the 80-bit register costs 1 ulp
        // (differential case 52, session 146).
        float fNum = fSinTotal * fRadius;
        float fCosHalf = FastMath_Cos(fTotalTurn * g_fHalf_53beac);
        float fChord = fNum / fCosHalf;                     // one op, one FSTP 00442b32
        // direction rotated by (lead - 1.0) * angVel * (-0.5): the mid-arc heading
        // (00442b14..46: sub/mul/mul at 80-bit, one rounding at the b46 FSTP)
        float fTurnOff = (float)(((long double)fLeadTime - g_fNeg1_53bedc)
                                 * angVel * k_fNegHalf_53bec8);
        // (f220 - turnOffSlot) - (pi*0.5 reg): one rounding at the b52 FSTP arg slot
        float fCosX = FastMath_Cos((float)(((long double)fort->f220 - fTurnOff)
                                           - (long double)g_fPi_53bea0 * g_fHalf_53beac));
        pOutPos[0] = (float)((long double)fCosX * fChord + fort->posX);   // b5a..65, one FSTP
        float fCosZ = FastMath_Cos((float)((long double)fort->f220 - fTurnOff)); // b71 FSTP arg
        fDzTerm = (long double)fCosZ * fChord;
    }

    pOutPos[2] = (float)(fDzTerm + fort->posZ);              // 00442bbc/bc6, one FSTP
    // 00442bc9..bd9: FMUL/FADD at 80-bit, ONE rounding at the bd9 FSTP into the
    // normalize slot (x87expr `([244]*slot[E+0x8]) + [20c]`); the -ffloat-store
    // float chain double-rounds -> the ret of case 7/-O0 case 20 differed by 1 ulp.
    float fHeading = (float)((long double)fort->f244 * fLeadTime + fort->heading);
    FastMath_NormalizeAngleRadians(&fHeading);
    return fHeading;
}
RE_REPLACE_SIG(0x00442930, CFortress_PredictFuturePositionAndHeading, "component", "83ec0c568b");

// 0x00442bf0 CFortressComponent_AcquireAutoTarget - __thiscall(CFortressComponent *self
// [ECX]), RET 0, body 0x00442bf0..0x00442e2f. Per-tick retarget walk (component.h slots
// i180 mode / i190 timer / autoTarget188 / resourceTarget18c):
//  - i180 == 0: clear autoTarget188, i190 = 0x1e, return (00442bfa);
//  - i190 != 0: DEC i190, return (00442c09);
//  - i180 == 8 with fort->targetObjCount1d40 != 0 and def->arcGroundFlag225 != 0:
//    clear autoTarget188, i190 = 0x1e; keep an existing resourceTarget18c when
//    autoAimClearLoS1a0 != 0, else pick fort->apTargetObjList1_1cb8[RandomMod(count)]
//    (00442c22-00442c8f);
//  - else clear resourceTarget18c; an existing autoTarget188 is kept (timer reset only)
//    when autoAimClearLoS1a0 != 0 (00442c90); else scan the fortress target-list-1
//    (+0x1c38, bound targetFortCount1d38) from a random start; a fortress qualifies when
//    non-NULL and (own flags2e0 bit 0x80000 || enemy bit 1 clear || enemy bit 2 set);
//    the start fort also needs componentCount != 0, and then the component walk starts
//    at a random index, else at index 0 with count 0 (00442d06/00442d1d). Components
//    walk up; the FIRST one with Player_ArePlayersEnemies(self->ownerPlayer, cand+0x3f9)
//    becomes autoTarget188 (00442def). On component exhaustion the walk advances to the
//    NEXT qualifying fortress (wrap at the count, give up back at the start,
//    00442d35-00442e07). QUIRK kept from the original: 00442d96 re-reads the START
//    fortress slot every component iteration, so components are always taken from the
//    start fortress even after the fortress scan moved on (the P100g prep used the
//    current index here - corrected against the decompiler's iVar7).
void __attribute__((thiscall)) CFortressComponent_AcquireAutoTarget(CFortressComponent *self)
{
    int32_t nMode = self->i180;                                // 00442bfa
    if (nMode == 0) {
        self->autoTarget188 = NULL;
        self->i190 = 0x1e;                                     // 00442c04
        return;
    }

    int32_t nTimer = self->i190;                               // 00442c09
    if (nTimer != 0) {
        self->i190 = nTimer - 1;                               // 00442c12 DEC
        return;
    }

    CFortress *fort = self->fortress;
    if (nMode == 8                                             // 00442c22
        && fort->targetObjCount1d40 != 0
        && self->def->arcGroundFlag225 != 0) {
        self->autoTarget188 = NULL;                            // 00442c40
        self->i190 = 0x1e;                                     // 00442c47
        if (self->resourceTarget18c != NULL && self->autoAimClearLoS1a0 != 0)
            return;                                            // 00442c58/00442c60
        int32_t nIdx = FastMath_RandomMod(fort->targetObjCount1d40);
        self->resourceTarget18c =
            (CFloatstoneDeposit *)fort->apTargetObjList1_1cb8[nIdx];   // 00442c75 [fort+0x1cb8]
        return;
    }

    self->resourceTarget18c = NULL;                            // 00442c90
    if (self->autoTarget188 != NULL && self->autoAimClearLoS1a0 != 0) {
        self->i190 = 0x1e;                                     // goto LAB_00442e0f
        return;
    }

    int32_t nFort = fort->targetFortCount1d38;                 // 00442cac
    if (nFort == 0) {
        self->autoTarget188 = NULL;                            // LAB_00442e09
        self->i190 = 0x1e;
        return;
    }

    int32_t nStartFort = FastMath_RandomMod(nFort);            // 00442cc4 (iVar5)
    int32_t nCurFort = nStartFort;                             // iVar8
    CFortress *pStartFort = Fort_NthTargetFortress1(fort, nStartFort);
    int32_t nCompCount = 0, nStartComp = 0, nCompIdx = 0;      // local_10 / local_c / local_14
    if (pStartFort != NULL && pStartFort->componentCount != 0
        && ((fort->flags2e0 & 0x80000u) != 0
            || (pStartFort->flags2e0 & 1u) == 0
            || (pStartFort->flags2e0 & 2u) != 0)) {
        nCompCount = pStartFort->componentCount;
        nStartComp = nCompIdx = FastMath_RandomMod(nCompCount);         // 00442d06
    }                                                        // else 00442d1d: all stay 0

    do {
        if (nCompIdx < nCompCount) {
            // 00442d96: [fort + ESI + 0x3f0] where ESI = nCurFort*4 + 0x1c38 (00442d4e/2d80)
            CFortress *pScanFort = Fort_NthTargetFortress1(fort, nCurFort);
            CFortressComponent *pCand = NULL;
            if (nCompIdx < pScanFort->componentCount)
                pCand = pScanFort->components3d90[nCompIdx];
            if (Player_ArePlayersEnemies(self->ownerPlayer, pCand->ownerPlayer) != 0) {
                self->autoTarget188 = pCand;                   // 00442def
                self->i190 = 0x1e;
                return;
            }
            nCompIdx++;                                        // 00442df6
        } else {
            nCompIdx = 0;                                      // 00442d41
            while (true) {
                nCurFort++;
                if (nCurFort >= nFort)
                    nCurFort = 0;                              // 00442d50
                CFortress *pCandFort = Fort_NthTargetFortress1(fort, nCurFort);
                if (pCandFort != NULL
                    && ((fort->flags2e0 & 0x80000u) != 0
                        || (pCandFort->flags2e0 & 1u) == 0
                        || (pCandFort->flags2e0 & 2u) != 0)) {
                    nCompCount = pCandFort->componentCount;    // 00442d80
                    break;
                }
                if (nCurFort == nStartFort) {                  // 00442d8d full circle
                    self->autoTarget188 = NULL;
                    self->i190 = 0x1e;
                    return;
                }
            }
        }
        // 00442dda: stop when the walk came back to the start fort OR start component.
    } while (nCurFort != nStartFort && nCompIdx != nStartComp);

    self->autoTarget188 = NULL;                                // 00442e07
    self->i190 = 0x1e;
}
RE_REPLACE_SIG(0x00442bf0, CFortressComponent_AcquireAutoTarget, "component", "83ec1433d2");

// 0x00442e30 CFortressComponent_ApplyDamage - __thiscall(CFortressComponent *self [ECX],
// float fDamage [E+0x4], void *pAttacker [E+0x8]), RET 8, size 374
// (0x00442e30..0x00442fa3, READ IN FULL from decomp/strat_all.asm THIS session; NOT
// self-testable: live UI-tree/alert, attribution and smoke/stat-scaler callees, plus
// CALL [0x006007b0] timeGetTime).
// self->fortress == self->ownerFortress (00442e40): flash both alert nodes (comp->obj_144
// with bPropagate 1, fort->hud18 with 0 - colours from [0x00576959]/[0x00576958]);
// attribute to comp+0x3f8/&+0x3fc then fort+0x12c/&+0x130 (DamageAttribution fastcall
// CL=ownerPlayer, EDX=buf, PUSH pTime, PUSH pAttacker); CFortress_RaiseAlertTimerByIndex(fort, 0).
// First-damage stamp 00442ed8-00442efe (named firstDamagedMs448 in component.h).
// 00442f0a: def+0x48 WORD == 0x30 (power plant): bonusPower528 = dmg*0.9 and
// health -= dmg*0.1 (asm FSTP order: FSUBR health first, FSTP [0x528], FSTP [0x550] at
// 00442f4d - the two stores are independent so the C order of the two values is free);
// else health -= dmg (00442f17 FSUB [ESP+0xc]). Crt_Rand() when fort==ownerFortress and
// !(fort->flags10 & 0x800000) (00442f53-60, result discarded). Clamp 00442f65: FCOMP
// 0.0f; TEST AH,0x1; JZ skip - C0 is set for LESS **and unordered**, so NaN also clamps:
// keep `!(h >= 0)`, never a plain `h < 0`. Tail: UpdateDamageSmokeState, then
// UpdateStatsForHealth(buf620, health); returns [ESI+0x550] (00442f9b).
float __attribute__((thiscall)) CFortressComponent_ApplyDamage(
        CFortressComponent *self, float fDamage, void *pAttacker)
{
    CFortress *fort = self->fortress;                          // 00442e34
    CFortress *pOwnerFort = self->ownerFortress;               // 00442e3a
    if (fort == pOwnerFort) {
        if (self->obj_144 != NULL)                             // 00442e48
            CUiTreeNode_TriggerAlertFlash(self->obj_144, 2, 10,
                (uint32_t)g_uColor4_576959, (uint32_t)g_uAlertColorLo_576958, 1);
        if (fort->hud18 != NULL)                               // 00442e6a
            CUiTreeNode_TriggerAlertFlash(fort->hud18, 2, 10,
                (uint32_t)g_uColor4_576959, (uint32_t)g_uAlertColorLo_576958, 0);
        // 00442e8f: CL=[ESI+0x3f9], EDX=LEA [ESI+0x3f8], PUSH [ESI+0x3fc], PUSH EDI
        DamageAttribution_UpdateLastAttacker(self->ownerPlayer,
            (uint8_t *)self + 0x3f8, pAttacker, (int32_t *)&self->lastHitTime3fc);
        // 00442eac: EDX = LEA [EAX+0x12c] (b12c/pad_12e/field130 block), PUSH +0x130
        DamageAttribution_UpdateLastAttacker(self->ownerPlayer,
            (uint8_t *)fort + 0x12c, pAttacker, (int32_t *)&fort->field130);
        CFortress_RaiseAlertTimerByIndex(fort, 0);                         // 00442ed3 CALL 0x0043cbb0
    }

    if (self->firstDamagedMs448 == 0) {                        // 00442ed8
        uint32_t nStamp;
        if (g_ClockPauseCount_5bd960 != 0) {
            nStamp = g_ClockPausedAt_5bd964;                   // 00442eeb
        } else {
            nStamp = g_pfnTimeGetTime_6007b0() - g_ClockBaseTick_5bd968; // 00442ef2-00442ef8
        }
        self->firstDamagedMs448 = nStamp;                      // 00442efe
    }

    if (*(const uint16_t *)((const uint8_t *)self->def + 0x48) == 0x30) {  // 00442f0a
        // x87expr 00442f3b/00442f4d (run THIS session):
        //   [ESI+0x528] = (slot[E+0x4] * g_0053bf14)          - one FSTP
        //   [ESI+0x550] = ([ESI+0x550] - (slot[E+0x4] * g_0053bf10)) - FSUBR keeps the
        //                 80-bit product, only the FSTP at 00442f41 rounds
        // A plain C float chain rounds the product to float first; with a denormal
        // damage that flips the sign of the underflowed health (selftest 0x00442e30
        // case 39, session 532: health +0.0f, damage 0x00000001 -> original -0.0f
        // (0x80000000, the 80-bit -1.4e-46 underflows to -0), rebuild +0.0f). Mirror
        // the 80-bit intermediates with long double and round once per asm store.
        self->bonusPower528 = (float)((long double)fDamage
                                      * (long double)k_fBonusPower090_53bf14);
        self->curHealth550 = (float)((long double)self->curHealth550
                                     - (long double)fDamage
                                       * (long double)k_fDamageTake010_53bf10);
    } else {
        self->curHealth550 = self->curHealth550 - fDamage;                 // 00442f11/00442f17
    }

    if (fort == pOwnerFort                                     // 00442f41-4d
        && (fort->flags10 & 0x800000u) == 0)                   // 00442f57
        Crt_Rand();                                            // 00442f60 (result dropped)

    if (!(self->curHealth550 >= g_fZero_53beb4))          // 00442f65 FCOMP/AH&1
        self->curHealth550 = 0.0f;

    Comp_UpdateDamageSmokeState(self);                         // 00442f84
    DamageStatScaler_UpdateForHealth(self->buf620, self->curHealth550); // 00442f89-96
    return self->curHealth550;                                 // 00442f9b FLD [ESI+0x550]
}
RE_REPLACE_SIG(0x00442e30, CFortressComponent_ApplyDamage, "component", "568bf1578b");

// ===========================================================================
// I116 chunk 1 (session 147, P101a_prep): CFortressComponent_RepairHealth
// 0x00442fb0, CFortressComponent_UpdateDamageSmokeState 0x00443170 and the five
// CPtrSet members 0x00443230..0x0044332f. Bodies re-read from
// decomp/strat_all.asm THIS session (RepairHealth + UpdateDamageSmokeState +
// the whole CPtrSet block); the layout/quirk claims were first checked by
// V101 (RE_NOTES:23364-23447). The CPtrSet struct is the one defined at
// component.cpp:2296 (capacity/count/items).
// The call-site macros CPtrSet_CopyConstruct/CPtrSet_AddUnique (2308-2311)
// shadow the rebuilt names; every call site was used by 004403f0 only
// (region 2357-2418), so undef here after the last use. Calls from the Dtor
// code now land in these bodies through the patched original entries.
#undef CPtrSet_CopyConstruct
#undef CPtrSet_AddUnique

// V101 decoded the .rdata constants 17/17 exactly (RE_NOTES:23423):
// .25 @ 0x0053beb0, -.25 @ 0x0053bf18.
// CFortress_CanAffordResourceCost 0x0043aec0 / CFortress_DeductResourceCost
// 0x0043b010: REBUILT + self-tested in fortress.cpp (10034/9370 region); call
// through the original VA (file-header policy). arg pairing (ore, floatstone,
// crystal) <-> stocks +0x1d68/+0x1d70/+0x1d6c per the fortress.cpp:10034 asm
// notes (s115 correction: the "floatstone, ore" prep order is WRONG; the
// M101 prep's "energy" for +0x1d70 is the repo field `floatstone`).
#ifndef CFortress_CanAffordResourceCost
#define CFortress_CanAffordResourceCost                                            \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *fort, float fOreCost, \
              float fFloatstoneCost, float fCrystalCost), 0x0043aec0)              // RET 0xc
#endif
#ifndef CFortress_DeductResourceCost
#define CFortress_DeductResourceCost                                               \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *fort, float fOreCost,    \
              float fFloatstoneCost, float fCrystalCost), 0x0043b010)              // RET 0xc
#endif
// 0x004028f0 CNetEntityProxy_SendSubObjectState_23: REBUILT in net_sync.cpp
// (:1724, thiscall(this = net proxy, pComp), RET 4).
#ifndef CNetEntityProxy_SendSubObjectState_23
#define CNetEntityProxy_SendSubObjectState_23                                      \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pNetProxy,                    \
              CFortressComponent *pComp), 0x004028f0)
#endif

// 0x00442fb0: __thiscall(CFortressComponent *self [ECX], float fRepairAmount
// [E+0x4], int32_t bConsumeResources [E+0x8]), RET 8 (00443167 c20800; scriptvm.cpp
// and fortress.cpp extern macros used the same shape; result FLD [ESI+0x550] at
// 0044315a). amt *= def+0x2c first (FSTP back into the ARG slot at 00442fcc, so
// both branches use the scaled value). With bConsumeResources != 0 (TEST at
// 00442fb7, JZ 00443106): a crew-composition weight from the fortress fields
// +0x2d4/2d8/2dc (component.h stores them as uint32 field2d4/2d8/2dc; V101:
// "crew fractions"), then dScale = ((def+0x30 * amt) / def->maxHealth28) * w
// (FMULP ST3 00443036: divide BEFORE the weight multiply), the three costs
// cost14/cost10/cost18 * dScale compared against stocks 1d70/1d68/1d6c. All
// three stock compares are FCOMP + TEST AH,0x1 + JNZ: LESS **or unordered**
// diverts to CanAffordResourceCost; a 0 result jumps straight to the RET tail
// (0044309f-a1 JZ 0044315a) - NO deduct, NO smoke, NO scaler call. The clamp
// (both branches) fires only when newHP >= maxHealth28 ordered (TEST AH,1 JNZ
// skips NaN), unlike the prep's !(newHP < max) which clamps NaN. Tail order:
// UpdateDamageSmokeState, then UpdateStatsForHealth(buf620, [550]).
float __attribute__((thiscall)) CFortressComponent_RepairHealth(
        CFortressComponent *self, float fRepairAmount, int32_t bConsumeResources)
{
    CComponentDef *pDef = self->def;                            // 00442fbf
    // 00442fc5-cc: FLD [def+0x2c]; FMUL [E+0x4]; FSTP [E+0x4] - the scaled amount is
    // ROUNDED back into the argument slot and every later use re-reads that dword
    // (FMUL dword [ESP+0x1c] at 00443024, FLD [ESP+0x1c] at 004430b5/00443106). A plain
    // `*=` on a float parameter keeps the 80-bit product in a register, which changes
    // the three cost values (selftest 0x00442fb0 case 98, session 532: the two sides
    // then took different afford branches). Round once, explicitly, like the FSTP.
    // The (float) cast alone is NOT enough: GCC keeps the 80-bit product in a register
    // (the known excess-precision trap, docs/reviews memory note "a (float) round-trip
    // is folded by GCC"), so case 98 (selftest 0x00442fb0, session 532) still lost the
    // FSTP rounding: def+0x2c and the amount are both 1.4e-45 denormals, so the product
    // is 1.95e-90, which
    // is +0.0f after the slot store; kept extended it turns (def+0x30 = -inf) * amt /
    // maxHealth28 = 0 into -inf instead of NaN, and the stocks then went to +inf.
    // A volatile float slot forces the store exactly like [ESP+0x1c] in the asm.
    volatile float vScaledAmt =
        (float)((long double)*(const float *)((const uint8_t *)pDef + 0x2c)
                * (long double)fRepairAmount);
    fRepairAmount = vScaledAmt;

    if (bConsumeResources != 0) {
        CFortress *fort = self->fortress;                       // 00442fd6
        const float *pCrew = (const float *)((const uint8_t *)fort + 0x2d4);
        // x87expr 00443048/00443058/00443066 (run THIS session) gives the whole tree;
        // only the three cost stores round to float, everything on the FPU stack stays
        // 80-bit, so the mirror keeps long double until each (float) cast:
        //   weight = (([2d4] - ([2dc] * k_fNegQuarter)) - ([2d8] * k_fNegHalf))
        //            / (([2d4] + [2d8]) + [2dc])     (only when the SUM is ORDERED > 0;
        //             00442fee FCOM 0.0 / TEST AH,0x41 / JNZ: equal, below AND NaN keep
        //             the raw unrounded sum on the stack)
        //   cost   = defCost * (weight * ((def+0x30 * amt) / def->maxHealth28))
        // A plain C float chain rounds every step; the self-test caught it (0x00442fb0
        // case 98, session 532: the stock fields ended NaN on the 1998 side and finite
        // on the rebuilt one, so the two sides took different afford branches).
        const long double c0 = pCrew[0], c1 = pCrew[1], c2 = pCrew[2];
        const long double dSum = (c0 + c1) + c2;                // 00442fdc-ee FLD/FADD/FADD
        long double dWeight = dSum;
        if (dSum > 0.0L)
            dWeight = ((c0 - (c2 * (long double)k_fNegQuarter_53bf18))
                       - (c1 * (long double)k_fNegHalf_53bec8)) / dSum;  // 00442ffb-0044301f
        const long double dWs = (((long double)*(const float *)((const uint8_t *)pDef + 0x30)
                                  * (long double)fRepairAmount)
                                 / (long double)pDef->maxHealth28) * dWeight;  // 00443021-36
        // The asm FSTPs each cost into a stack slot before comparing and before pushing
        // it (00443048 -> [E+0x8], 00443058 -> [E-0x8], 00443066 -> [E-0x4]); the
        // volatile slots mirror that rounding point (same excess-precision trap as the
        // scaled amount above).
        volatile float fFloatstoneCost = (float)((long double)pDef->cost14 * dWs); // 00443028/54
        volatile float fOreCost        = (float)((long double)pDef->cost10 * dWs); // 0044303b/44
        volatile float fCrystalCost    = (float)((long double)pDef->cost18 * dWs); // 00443038/40

        if (!(fort->floatstone >= fFloatstoneCost)              // 0044302b/4e C0-or-NaN
            || !(fort->f1d68 >= fOreCost)                       // 00443075-84
            || !(fort->f1d6c >= fCrystalCost)) {                // 00443086-95
            // PUSH order 00443097-99: EBP=crystal, EDI=floatstone, EBX=ore
            // (last pushed = arg1) -> (fort, ore, floatstone, crystal), RET 0xc.
            if (!CFortress_CanAffordResourceCost(fort, fOreCost,
                                                 fFloatstoneCost, fCrystalCost))
                return self->curHealth550;                      // 004430a1 JZ 0044315a
        }
        CFortress_DeductResourceCost(fort, fOreCost, fFloatstoneCost,
                                     fCrystalCost);             // 004430ad-004430b0

        // x87expr 004430c5: [ESI+0x550] = (slot[E+0x4] + [ESI+0x550]) - the FST rounds
        // that sum to float, while 004430cb FCOMPs the UNROUNDED 80-bit sum against
        // maxHealth28. Keep both views: a rounded float compare could decide the clamp
        // differently at the maxHealth boundary.
        const long double newHP = (long double)fRepairAmount + (long double)self->curHealth550;
        self->curHealth550 = (float)newHP;                      // 004430c5 FST
        if (newHP >= (long double)self->def->maxHealth28) {      // 004430cb-004430d3
            memcpy(&self->curHealth550, &self->def->maxHealth28, 4);  // 004430e2 raw dword
            self->firstDamagedMs448 = 0;                        // 004430d8
            self->stateFlags &= ~0x4u;                          // 004430e8-0f0 AND AL,0xFB
        }
    } else {
        const long double newHP = (long double)fRepairAmount + (long double)self->curHealth550;
        self->curHealth550 = (float)newHP;                      // 00443110 FST
        if (newHP >= (long double)pDef->maxHealth28) {          // 00443116-1e
            memcpy(&self->curHealth550, &pDef->maxHealth28, 4); // 00443129-2b raw dword
            self->firstDamagedMs448 = 0;                        // 00443131
            self->stateFlags &= ~0x4u;                          // 00443120-3b
        }
    }

    Comp_UpdateDamageSmokeState(self);                          // 004430f6 / 00443143
    DamageStatScaler_UpdateForHealth(self->buf620, self->curHealth550); // 004430fd-00443155
    return self->curHealth550;                                  // 0044315a
}
RE_REPLACE_SIG(0x00442fb0, CFortressComponent_RepairHealth, "component", "83ec088b44");

// 0x00443170: __thiscall(CFortressComponent *self [ECX]), RET 0 (00443223 c3).
// Gate [self+0x624] == 0 -> return: component.h names that field `isAuthority`
// (:546, static_assert 2051; the prep's "bSmokeEnabled" must not be copied).
// cOld = int8 [self+0xcc] (MOVSX 0044318c), [0xcc] = 0, [0xcd] = cOld. If the
// dword [self+0x150] != 0 the threshold block is skipped entirely (0044319d
// JNZ - component.h has no name for +0x150 on CFortressComponent). The three
// threshold checks are FLD def->maxHealth28 * c; FCOMP [self+0x550]; TEST
// AH,0x1; JNZ skip: the level DROPS (0->1->2->3, deeper tests nested) only
// when product >= health ordered - NaN/unordered skips (the prep's
// !(product < health) would take NaN down; fixed to `>=` here). Then
// g_NetSession_574644 (globals.h; the slot the prep called g_bIsMultiplayer)
// != 0 and old != (int32_t)(int8)[self+0xcc] (MOVSX/CMP 00443205-0e) ->
// CALL 0x004028f0 with ECX = [[self+0x3f0]+0x4728] = fort->netProxy and the
// component pushed (PUSH ECX at 00443210 BEFORE ECX is reloaded).
void __attribute__((thiscall)) CFortressComponent_UpdateDamageSmokeState(CFortressComponent *self)
{
    if (self->isAuthority == 0)                                 // 00443170-79 JZ 00443222
        return;

    int8_t cOld = *(int8_t *)((uint8_t *)self + 0xcc);          // 0044317f
    *(uint8_t *)((uint8_t *)self + 0xcc) = 0;                   // 00443185
    int32_t nOld = cOld;                                        // 0044318c MOVSX
    *(int8_t *)((uint8_t *)self + 0xcd) = cOld;                 // 0044318f

    if (*(const int32_t *)((const uint8_t *)self + 0x150) == 0) {   // 00443195-9d
        // 142-fix-2: maxH and all three products live ONLY in ST0: 004431a5 FLD
        // [EDX+0x28], 004431a8 FMUL dword [0x0053beac], 004431ae FCOMP
        // [ECX+0x550] - no FST/FSTP anywhere, so the comparison sees the 80-bit
        // product (0.1f at 0x0053bf10 is inexact; a float staging rounds it and
        // flips `>=` - failed case 37 at +0xcc in the -ffloat-store lane).
        const long double maxH = self->def->maxHealth28;
        const float health = self->curHealth550;
        if (maxH * g_fHalf_53beac >= health) {             // 004431a5-004431b9
            *(uint8_t *)((uint8_t *)self + 0xcc) = 1;
            if (maxH * k_fFloatQuarter_53beb0 >= health) {      // 004431c2-004431d6
                *(uint8_t *)((uint8_t *)self + 0xcc) = 2;
                if (maxH * k_fDamageTake010_53bf10 >= health)   // 004431df-004431f3
                    *(uint8_t *)((uint8_t *)self + 0xcc) = 3;
            }
        }
    }

    if (g_NetSession_574644 != NULL                             // 004431fc-00443203 JZ
        && nOld != (int32_t)*(const int8_t *)((const uint8_t *)self + 0xcc)) {
        CNetEntityProxy_SendSubObjectState_23(self->fortress->netProxy, self); // 00443210-1d
    }
}
RE_REPLACE_SIG(0x00443170, CFortressComponent_UpdateDamageSmokeState, "component", "8b81240600");

// ---- CPtrSet members (struct at component.cpp:2296; 0x0c = {cap,count,items}) ----

// 0x00443230: __thiscall(CPtrSet *self [ECX], int32_t nCapacity [E+0x4]), RET 4.
// Stores capacity, zeroes count, allocates capacity<<2 bytes at 0x00523420,
// returns this (0044324f MOV EAX,ESI). No NULL guard on the allocation.
CPtrSet *__attribute__((thiscall)) CPtrSet_Init(CPtrSet *self, int32_t nCapacity)
{
    self->capacity = nCapacity;                                 // 00443237
    self->count = 0;                                            // 00443239
    self->items = (void **)Mem_Alloc((size_t)((uint32_t)nCapacity << 2)); // 00443240-4c
    return self;                                                // 0044324f
}
RE_REPLACE_SIG(0x00443230, CPtrSet_Init, "component", "8b44240456");

// 0x00443260: __thiscall(CPtrSet *self [ECX], const CPtrSet *pOther [E+0x4]),
// RET 4. QUIRK: capacity becomes the other's COUNT, not its capacity
// (0044326b/6e store the same value to +0x00 and +0x04). Copies count entries
// (loop skipped for count <= 0, 00443289 JLE), returns this (0044329f).
CPtrSet *__attribute__((thiscall)) CPtrSet_CopyConstruct(CPtrSet *self, const CPtrSet *pOther)
{
    int32_t n = pOther->count;                                  // 00443268
    self->count = n;                                            // 0044326b
    self->capacity = n;                                         // 0044326e
    self->items = (void **)Mem_Alloc((size_t)((uint32_t)n << 2)); // 00443270-7c
    for (int32_t i = 0; i < n; ++i)                             // 0044328b-9d
        self->items[i] = pOther->items[i];
    return self;                                                // 0044329f
}
RE_REPLACE_SIG(0x00443260, CPtrSet_CopyConstruct, "component", "568b742408");

// 0x004432b0: __thiscall(CPtrSet *self [ECX]), RET 0. Frees items
// UNCONDITIONALLY through 0x00523220 (004432b0-004432bc); leaves cap/count
// alone.
void __attribute__((thiscall)) CPtrSet_Destroy(CPtrSet *self)
{
    Mem_Free(self->items);                                      // 004432b3-004432b9
}
RE_REPLACE_SIG(0x004432b0, CPtrSet_Destroy, "component", "8b410850e8");

// 0x004432c0: __thiscall(CPtrSet *self [ECX], void *pItem [E+0x4]), RET 4.
// Duplicate scan over the original count only (004432cb JLE skips it for
// count <= 0); NOT found -> the QUIRK V101 called out: items[count] = item is
// written BEFORE the capacity check (004432e1 vs 004432e7-004432e9 JGE), so a
// set at capacity still writes one slot past the valid range and only then
// stops incrementing. A duplicate returns without any write.
void __attribute__((thiscall)) CPtrSet_AddUnique(CPtrSet *self, void *pItem)
{
    int32_t n = self->count;                                    // 004432c1
    for (int32_t i = 0; i < n; ++i)                             // 004432d2-004432dc
        if (self->items[i] == pItem)
            return;                                             // 004432d4 JZ 004432ef
    self->items[n] = pItem;                                     // 004432e1
    if (self->count < self->capacity) {                         // 004432e7-004432e9
        self->count = n + 1;                                    // 004432eb-ec
    }
}
RE_REPLACE_SIG(0x004432c0, CPtrSet_AddUnique, "component", "568b710433");

// 0x00443300: __thiscall(CPtrSet *self [ECX], void *pItem [E+0x4]), RET 4.
// Linear scan of the first count slots; EAX = 1 on match (00443323), 0 after
// the loop (0044331d XOR) or for count <= 0 (00443308 JLE).
int __attribute__((thiscall)) CPtrSet_Contains(CPtrSet *self, void *pItem)
{
    int32_t n = self->count;                                    // 00443300
    if (n <= 0)
        return 0;
    void **pp = self->items;                                    // 0044330a
    for (int32_t i = 0; i < n; ++i)                             // 00443311-0044331b
        if (*pp++ == pItem)
            return 1;
    return 0;
}
RE_REPLACE_SIG(0x00443300, CPtrSet_Contains, "component", "8b510433c0");

// ===========================================================================
// I116 chunk 2 (session 148): the power-grid manager (P101b/P101c) and the
// damage-stat scaler (P101d), prepared by AI Studio and landed with the names of
// component.h. The asm of 0x00443340, 0x004433c0 (both NOT self-testable: they
// run on the CRT heap) and 0x00443610 was read IN FULL from decomp/strat_all.asm
// this session; the four self-tested bodies (0x00443580, 0x00443610, 0x00443c30,
// 0x00443ce0) passed the differential test in st_component.cpp.
// Field/offset facts those reads gave (now written into component.h):
//   PowerGridManager +0x0C/0x10/0x14/0x18 = per-group sums of component
//     powerGen56c, maxBatteryDrain570, GetPrimaryEnergyDemand(comp,1) and
//     GetSecondaryEnergyDemand(comp,1) (00443773-004437d1);
//   CFortressComponent +0x548 = the CPtrSet power group (004434e0),
//   +0x56c/+0x570 = power generation / battery discharge cap,
//   +0x5c0 = power-allocation priority, compared against 10..0 (00443ae1).
// Float constants (address-only use; the values are the exe's):
// (session 148, from the image bytes at these VAs and the 0x00443ce0 asm: the
// P101d names "epsilon0001"/"InitMin500" were swapped - 0x0053bf1c = 500.0f is the
// loop THRESHOLD, 0x0053bf20 = -0.1f the min-search SEED):

// 0x00443340: __thiscall(void), RET 0 (PUSH EBX/EDI + PUSH ESI in the loop path,
// plain RET at 004433b4 - no stack args). Frees every group's item buffer and
// header, then the five manager arrays, in image order +0x08/0x0C/0x10/0x14/0x18
// (00443376-004433af). Does NOT free the manager itself: the caller does (the
// fortress.cpp:547 CPowerGridManager_Dtor chain and component.cpp:2112-2126 both
// free the object afterwards). Loop bound is re-read from +0x04 every iteration
// (0044336d). A NULL group entry is skipped (00443354 TEST ESI,ESI / JZ).
void __attribute__((thiscall)) CPowerGridManager_Destroy(PowerGridManager *self)
{
    for (int32_t i = 0; i < self->groupCount04; ++i)     // 00443346-4b / 0044336d-73
    {
        CPtrSet *grp = (CPtrSet *)self->groups08[i];     // 0044334e-51
        if (grp != NULL)
        {
            Mem_Free(grp->items);                        // 00443358-61 (PUSH/CALL/ADD ESP,4)
            Mem_Free(grp);                               // 00443364-6a
        }
    }
    Mem_Free(self->groups08);                            // 00443376-7f
    Mem_Free(self->sumPowerGen0c);                       // 0044337f-86
    Mem_Free(self->sumMaxBattery10);                     // 0044338b-92
    Mem_Free(self->sumMaxPriDemand14);                   // 00443397-9e
    Mem_Free(self->sumMaxSecDemand18);                   // 004433a3-aa
}
RE_REPLACE_SIG(0x00443340, CPowerGridManager_Destroy, "component", "538bd95733");

// 0x00443580: __thiscall(CPtrSet *pGroup, CFortressComponent *pComp), RET 8
// (call site 00443504-0f pushes both and does no ADD ESP). Adds pComp to the group
// unless it is already there, marks pComp->powerGroup548, then recurses over the
// component's conduit list (conduits544: count +0x04, list +0x08) - the adjacent-
// component set IS the CPtrSet-shaped CComponentConduits (component.cpp:2288 note).
// No visited bit: membership in the group is the visited marker, so the recursion
// terminates. NULL conduits544 faults (no guard, as the original).
void __attribute__((thiscall)) CPowerGridManager_FloodFillGroupDFS(PowerGridManager *self, CPtrSet *pGroup, CFortressComponent *pComp)
{
    int32_t n = pGroup->count;                           // 0044358e
    for (int32_t i = 0; i < n; ++i)                      // first scan 0044358e-004435a8
        if ((CFortressComponent *)pGroup->items[i] == pComp)
            return;
    for (int32_t i = 0; i < n; ++i)                      // second scan of the SAME test
        if ((CFortressComponent *)pGroup->items[i] == pComp)
            goto inGroup;                                // (cannot hit; the asm does it - 004435a9)
    pGroup->items[n] = pComp;                            // insert with the count cached at
    if (pGroup->count < pGroup->capacity)                // entry: 004435be-004435cf
        pGroup->count = pGroup->count + 1;
inGroup:
    CComponentConduits *adj = pComp->conduits544;        // 004435d0
    pComp->powerGroup548 = pGroup;
    int32_t nAdj = adj->count;                           // cached loop bound
    for (int32_t i = 0; i < nAdj; ++i)
    {
        CFortressComponent *pNb = (i < adj->count)       // fresh bound -> NULL past it
            ? (CFortressComponent *)adj->list[i] : NULL;
        CPowerGridManager_FloodFillGroupDFS(self, pGroup, pNb);   // self-recursion
    }
}
RE_REPLACE_SIG(0x00443580, CPowerGridManager_FloodFillGroupDFS, "component", "5153558b6c");

// 0x004433c0: __thiscall(CPtrSet *pAllComponents), RET 0x4 (call site 004400c8 has
// PUSH/CALL and no ADD ESP; RET 0x4 at 00443571). Splits the component set into the
// manager's CONNECTED groups: for every component not yet in a group, allocate a
// fresh CPtrSet (cap 0x40, items new(0x100) - 00443459-83), append it at
// groups08[groupCount04], insert the component, point its powerGroup548 at the group
// and FloodFillGroupDFS over its conduits (004434e0-512); then groupCount04++
// (INC [EBP+4] 00443518). A component already found in ANY existing group skips the
// whole block INCLUDING the groupCount++ (JNZ 0044351b at 0044344d-53). Finally every
// member of every group gets powerGridIdx1b0 = group index (00443530-68).
// ASM checked in full THIS session (NOT self-testable: CRT heap).
#undef CPowerGridManager_BuildConnectedGroups            // the 00440038/004400c8 caller
                                                         // above keeps calling the original
                                                         // VA, now patched
void __attribute__((thiscall)) CPowerGridManager_BuildConnectedGroups(PowerGridManager *self, CPtrSet *pAll)
{
    int32_t nTotal = pAll->count;                        // cached once at 004433d3-40
    for (int32_t i = 0; i < nTotal; ++i)                 // 0044351b-2a
    {
        CFortressComponent *pComp =                      // fresh bound (004433ec-00443405)
            (i < pAll->count) ? (CFortressComponent *)pAll->items[i] : NULL;

        int32_t bFound = 0;
        int32_t nGroups = self->groupCount04;            // MOV EBX,[EBP+4] 00443405
        for (int32_t g = 0; g < nGroups && !bFound; ++g)
        {
            CPtrSet *pOld = (CPtrSet *)self->groups08[g];   // no NULL guard: faults
            int32_t nOld = pOld->count;                     // cached 00443419
            void **ppOld = pOld->items;                     // 00443420
            for (int32_t k = 0; k < nOld; ++k)
                if (ppOld[k] == pComp) { bFound = 1; break; }   // JZ 00443441
        }
        if (bFound != 0)
            continue;                                    // 00443453 JNZ 0044351b

        CPtrSet *pNew = (CPtrSet *)Mem_Alloc(sizeof(CPtrSet));  // PUSH 0xc 00443459
        if (pNew != NULL)
        {
            pNew->count = 0;                             // 0044346e
            pNew->capacity = 0x40;                       // 00443475
            pNew->items = (void **)Mem_Alloc(0x100);     // 00443469-83
        }
        self->groups08[self->groupCount04] = pNew;       // 0044348a-90
        CPtrSet *pGroup = (CPtrSet *)self->groups08[self->groupCount04];   // re-read 00443493-99

        int32_t bInNew = 0;
        int32_t nGrp = pGroup->count;                    // 0044349e (0 for a fresh group)
        void **ppGrp = pGroup->items;                    // 004434a5
        for (int32_t k = 0; k < nGrp; ++k)
            if (ppGrp[k] == pComp) { bInNew = 1; break; }     // JZ 00443518
        if (!bInNew)
        {
            if (CPtrSet_Contains(pGroup, pComp) == 0)    // CALL 0x00443300 004434c0-ca
            {
                pGroup->items[pGroup->count] = pComp;    // 004434cc-d2
                if (pGroup->count < pGroup->capacity)    // 004434d5-d9
                    pGroup->count = pGroup->count + 1;   // 004434dc-dd
            }
            pComp->powerGroup548 = pGroup;               // 004434e0
            CComponentConduits *adj = pComp->conduits544;    // 004434e6, no NULL guard
            int32_t nAdj = adj->count;                   // cached 004434ee
            for (int32_t j = 0; j < nAdj; ++j)
            {
                CFortressComponent *pNb = (j < adj->count)
                    ? (CFortressComponent *)adj->list[j] : NULL;   // 004434f5-04
                CPowerGridManager_FloodFillGroupDFS(self, pGroup, pNb);   // 00443504-0f
            }
        }
        self->groupCount04 = self->groupCount04 + 1;     // INC [EBP+4] 00443518
    }

    for (int32_t g = 0; g < self->groupCount04; ++g)     // 00443530-68
    {
        CPtrSet *pGroup = (CPtrSet *)self->groups08[g];
        int32_t nGrp = pGroup->count;                    // cached 00443541
        for (int32_t k = 0; k < nGrp; ++k)               // fresh bound 00443548
        {
            CFortressComponent *pComp = (k < pGroup->count)
                ? (CFortressComponent *)pGroup->items[k] : NULL;
            pComp->powerGridIdx1b0 = g;                  // MOV [ECX+0x1b0],EDI 00443558
        }
    }
}
RE_REPLACE_SIG(0x004433c0, CPowerGridManager_BuildConnectedGroups, "component", "83ec145355");

// 0x00443610: __thiscall(void), RET 0 (no ADD ESP before RET 00443c20). Per group g
// (groupCount04 re-read at 00443c0a; the group pointer is taken WITHOUT a NULL guard):
//  * zero the four per-group sums, then per member accumulate powerGen56c ->
//    sumPowerGen0c[g], maxBatteryDrain570 -> sumMaxBattery10[g],
//    GetPrimaryEnergyDemand(comp,1) -> sumMaxPriDemand14[g] and
//    GetSecondaryEnergyDemand(comp,1) -> sumMaxSecDemand18[g] (00443773-004437d1);
//  * the local float slots E-0x1c/E-0x18/E-0x10/E-0x8 hold the running power
//    available, primary demand, battery available and secondary demand; each
//    accumulation is FADD-slot + FSTP-slot, i.e. rounds to 32 bits per step;
//  * power gen per component (0044369f-004436fe): i150 or i43c set -> 0; fortress
//    flags1d7c bit 0x20 (cheat) -> k_fGridCheatPower_53bed0; component+0x520 bit 1
//    -> powerGen56c * k_fFloatOneHundredth_53bed4; else powerGen56c + bonusPower528;
//    bonusPower528 is cleared in both non-cheat paths;
//  * battery available per component = maxBatteryDrain570 ONLY when energy is
//    ORDERED-greater than it, else energy (00443720-49 FCOMP/TEST AH,0x41);
//  * deficit gates use the x87 C0 flag (TEST AH,0x1), so UNORDERED counts as
//    "below": written here as `!(a >= b)` / plain `>=`;
//  * the "equal or unordered" skip at 00443b0c (TEST AH,0x40) is
//    `fPrioDemand < 0.0f || fPrioDemand > 0.0f` (ordered and != 0).
// SELF-TESTED 0x00443610 (200 cases, cw 027f and 007f).
void __attribute__((thiscall)) CPowerGridManager_DistributePowerAndEnergy(PowerGridManager *self)
{
    for (int32_t g = 0; g < self->groupCount04; ++g)
    {
        volatile float fPowerAvail = 0.0f;               // slot E-0x1c
        volatile float fPriTotal   = 0.0f;               // slot E-0x18
        volatile float fBatTotal   = 0.0f;               // slot E-0x10
        volatile float fSecTotal   = 0.0f;               // slot E-0x8
        self->sumMaxBattery10[g]   = 0.0f;               // 00443636/64b
        self->sumPowerGen0c[g]     = 0.0f;               // 00443652/665
        self->sumMaxSecDemand18[g] = 0.0f;               // 0044366c/66f
        self->sumMaxPriDemand14[g] = 0.0f;               // 00443676/679

        CPtrSet *pGroup = (CPtrSet *)self->groups08[g];  // 00443680-83, no NULL guard
        for (int32_t i = 0; i < pGroup->count; ++i)      // bound re-read 004437d3
        {
            CFortressComponent *pComp = (i < pGroup->count)
                ? (CFortressComponent *)pGroup->items[i] : NULL;   // 00443691-9d

            long double dGen;                            // 0044369f-00443710
            if (pComp->i150 == 0 && pComp->i43c == 0)
            {
                if ((pComp->fortress->flags1d7c & 0x20u) != 0)
                    dGen = (long double)k_fGridCheatPower_53bed0;
                else if ((pComp->specialFlags & 1u) != 0)          // MOV AL,[ESI+0x520]
                {
                    dGen = (long double)pComp->powerGen56c
                         * (long double)k_fFloatOneHundredth_53bed4;
                    pComp->bonusPower528 = 0.0f;                   // 004436e0
                }
                else
                {
                    dGen = (long double)pComp->powerGen56c
                         + (long double)pComp->bonusPower528;      // 004436ec
                    pComp->bonusPower528 = 0.0f;                   // 004436f2
                }
            }
            else
                dGen = (long double)g_fZero_53beb4;           // 004436fe
            fPowerAvail = (float)((long double)fPowerAvail + dGen);

            long double dBat;                            // 00443708-751
            if (pComp->i150 == 0 && pComp->i43c == 0)
                dBat = (pComp->energy > pComp->maxBatteryDrain570)
                     ? (long double)pComp->maxBatteryDrain570
                     : (long double)pComp->energy;
            else
                dBat = (long double)g_fZero_53beb4;
            fBatTotal = (float)((long double)fBatTotal + dBat);

            long double dSec =                           // 0044374d-766
                (long double)CFortressComponent_GetSecondaryEnergyDemand(pComp, 0);
            fPriTotal = (float)((long double)fPriTotal +  // 0044375a/762
                (long double)CFortressComponent_GetPrimaryEnergyDemand(pComp, 0));
            self->sumPowerGen0c[g] =                     // 00443773-8e
                (float)((long double)pComp->powerGen56c
                     + (long double)self->sumPowerGen0c[g]);
            self->sumMaxBattery10[g] =                   // 00443793-004437a4
                (float)((long double)pComp->maxBatteryDrain570
                     + (long double)self->sumMaxBattery10[g]);
            fSecTotal = (float)((long double)fSecTotal + dSec);   // 00443783/004437a0
            self->sumMaxPriDemand14[g] =                 // 00443790-004437bc
                (float)((long double)CFortressComponent_GetPrimaryEnergyDemand(pComp, 1)
                     + (long double)self->sumMaxPriDemand14[g]);
            self->sumMaxSecDemand18[g] =                 // 004437bf-004437d1
                (float)((long double)CFortressComponent_GetSecondaryEnergyDemand(pComp, 1)
                     + (long double)self->sumMaxSecDemand18[g]);
        }

        if (!(fPowerAvail >= fPriTotal)                  // 004437de-00443800 (C0 gates:
            && fBatTotal > g_fZero_53beb4)          //  unordered -> "below"/skip
        {
            if ((long double)fBatTotal + (long double)fPowerAvail
                >= (long double)fPriTotal)               // 00443806-17
            {
                volatile float fRatio = (float)          // 0044381d-30
                    (((long double)fPriTotal - (long double)fPowerAvail)
                     / (long double)fBatTotal);
                for (int32_t i = 0; i < pGroup->count; ++i)   // 00443825-34, re-read 004438a2
                {
                    CFortressComponent *pComp = (i < pGroup->count)
                        ? (CFortressComponent *)pGroup->items[i] : NULL;
                    long double dBat;                    // 00443844-881
                    if (pComp->i150 == 0 && pComp->i43c == 0)
                        dBat = (pComp->energy > pComp->maxBatteryDrain570)
                             ? (long double)pComp->maxBatteryDrain570
                             : (long double)pComp->energy;
                    else
                        dBat = (long double)g_fZero_53beb4;
                    if (dBat > (long double)g_fZero_53beb4)     // 00443881-8c
                        pComp->energy = (float)((long double)pComp->energy
                                              - dBat * (long double)fRatio);  // FSUBR 00443892
                }
                fPowerAvail = fPriTotal;                 // 004438aa-b2
            }
            else
            {
                for (int32_t i = 0; i < pGroup->count; ++i)   // 004438b7-be, re-read 00443934
                {
                    CFortressComponent *pComp = (i < pGroup->count)
                        ? (CFortressComponent *)pGroup->items[i] : NULL;
                    long double dBat;                    // 004438ce-0044390b
                    if (pComp->i150 == 0 && pComp->i43c == 0)
                        dBat = (pComp->energy > pComp->maxBatteryDrain570)
                             ? (long double)pComp->maxBatteryDrain570
                             : (long double)pComp->energy;
                    else
                        dBat = (long double)g_fZero_53beb4;
                    if (dBat > (long double)g_fZero_53beb4)     // 0044390b-16
                    {
                        long double dNewEnergy = (long double)pComp->energy - dBat;
                        long double dNewAvail  = dBat + (long double)fPowerAvail;
                        pComp->energy = (float)dNewEnergy;           // FSTP 0044392a
                        fPowerAvail   = (float)dNewAvail;            // FSTP 00443930
                    }
                }
            }
        }

        if (fPowerAvail >= fPriTotal)                    // 0044393e-4b: ordered >= only
        {
            for (int32_t i = 0; i < pGroup->count; ++i)  // 00443951-58, re-read 00443987
            {
                CFortressComponent *pComp = (i < pGroup->count)
                    ? (CFortressComponent *)pGroup->items[i] : NULL;
                long double dPri =                       // 0044396c
                    (long double)CFortressComponent_GetPrimaryEnergyDemand(pComp, 0);
                long double dNewAlloc = dPri + (long double)pComp->primaryAlloc560;
                long double dNewAvail = (long double)fPowerAvail - dPri;
                pComp->primaryAlloc560 = (float)dNewAlloc;           // FSTP 00443981
                fPowerAvail = (float)dNewAvail;                      // FSTP 0044398b
            }
            if (fPowerAvail > g_fZero_53beb4        // 00443995-9b9 (TEST AH,0x41:
                && fSecTotal > g_fZero_53beb4)      //  ordered > only)
            {
                volatile float fSecRatio = (float)       // 004439bf-c7 (FST to the slot)
                    ((long double)fPowerAvail / (long double)fSecTotal);
                if (fSecRatio >= g_fOne_53beb8)          // 004439cb-d8: clamp only when
                    fSecRatio = 1.0f;                    //   ordered >= 1 (NaN stays)
                for (int32_t i = 0; i < pGroup->count; ++i)   // 004439e0-2b
                {
                    CFortressComponent *pComp = (i < pGroup->count)
                        ? (CFortressComponent *)pGroup->items[i] : NULL;
                    long double dSec =                   // 004439ff
                        (long double)CFortressComponent_GetSecondaryEnergyDemand(pComp, 0);
                    if (dSec > (long double)g_fZero_53beb4)     // 00443a04-0f
                        pComp->secondaryAlloc568 =                   // 00443a11-1b
                            (float)(dSec * (long double)fSecRatio
                                  + (long double)pComp->secondaryAlloc568);
                }
            }
            continue;                                    // 00443a2d JMP 00443c01
        }

        // deficit path: a quarter of the (available/primary-demand) ratio per
        // component, then priority classes 10..0
        volatile float fShare = (float)                  // 00443a32-47
            (((long double)fPowerAvail / (long double)fPriTotal)
             * (long double)k_fFloatQuarter_53beb0);
        for (int32_t i = 0; i < pGroup->count; ++i)      // 00443a4b-aa8
        {
            if (fPowerAvail > g_fZero_53beb4)       // gate per iteration 00443a4d-5c
            {
                CFortressComponent *pComp = (i < pGroup->count)
                    ? (CFortressComponent *)pGroup->items[i] : NULL;
                long double dPri =                       // 00443a70
                    (long double)CFortressComponent_GetPrimaryEnergyDemand(pComp, 0);
                if (dPri > (long double)g_fZero_53beb4)         // 00443a75-7d
                {
                    long double dGrant = dPri * (long double)fShare; // FMUL 00443a82
                    long double dNewAlloc = dGrant + (long double)pComp->primaryAlloc560;
                    long double dNewAvail = (long double)fPowerAvail - dGrant;
                    pComp->primaryAlloc560 = (float)dNewAlloc;       // FSTP 00443a98
                    fPowerAvail = (float)dNewAvail;                  // FSTP 00443a9e
                }
            }
        }

        for (int32_t nPrio = 10; nPrio >= 0; --nPrio)    // MOV EBP,0xa / DEC/JNS 00443aac-fb
        {
            if (fPowerAvail > g_fZero_53beb4)       // 00443ab1-1c0
            {
                volatile float fPrioDemand = 0.0f;       // slot E-0x18 reused 00443acd
                for (int32_t i = 0; i < pGroup->count; ++i)   // 00443acb-3ac9, re-read 00443af8
                {
                    CFortressComponent *pComp = (i < pGroup->count)
                        ? (CFortressComponent *)pGroup->items[i] : NULL;
                    if (pComp->powerPriority5c0 == nPrio)         // 00443ae1
                        fPrioDemand = (float)((long double)fPrioDemand   // 00443af0-4
                            + (long double)CFortressComponent_GetPrimaryEnergyDemand(pComp, 0));
                }
                if (fPrioDemand < g_fZero_53beb4             // 00443b00-0f:
                    || fPrioDemand > g_fZero_53beb4)         //  ordered and != 0
                {
                    if (fPowerAvail >= fPrioDemand)      // 00443b15-22 (C0=0 -> full grant)
                    {
                        for (int32_t i = 0; i < pGroup->count; ++i)   // 00443b24-2b
                        {
                            CFortressComponent *pComp = (i < pGroup->count)
                                ? (CFortressComponent *)pGroup->items[i] : NULL;
                            if (pComp->powerPriority5c0 == nPrio)     // 00443b3f
                            {
                                // 00443b56 FST writes the grant as a 32-bit SLOT only for the
                                // avail FSUB (00443b5c); the alloc FADD (00443b62) still adds
                                // the UNROUNDED 80-bit ST0 grant (fixes the Q11 case-65
                                // comp+0x560 FAIL, session 149 - the 148 comment here was wrong).
                                long double dGrant = CFortressComponent_GetPrimaryEnergyDemand(pComp, 0);
                                volatile float fGrant32 = (float)dGrant;         // 00443b56 FST
                                long double dNewAvail  = (long double)fPowerAvail - (long double)fGrant32;
                                long double dNewAlloc  = dGrant
                                                       + (long double)pComp->primaryAlloc560;
                                fPowerAvail = (float)dNewAvail;       // FSTP 00443b6a
                                pComp->primaryAlloc560 = (float)dNewAlloc;  // 00443b6e
                            }
                        }
                    }
                    else
                    {
                        volatile float fPrioRatio = (float) // 00443b7e-8d
                            ((long double)fPowerAvail / (long double)fPrioDemand);
                        for (int32_t i = 0; i < pGroup->count; ++i)   // 00443b8b-91
                        {
                            CFortressComponent *pComp = (i < pGroup->count)
                                ? (CFortressComponent *)pGroup->items[i] : NULL;
                            if (fPowerAvail > g_fZero_53beb4     // gate 00443ba1-1b
                                && pComp->powerPriority5c0 == nPrio)  // 00443bb2
                            {
                                long double dPri =       // 00443bbe
                                    (long double)CFortressComponent_GetPrimaryEnergyDemand(pComp, 0);
                                if (dPri > (long double)g_fZero_53beb4)   // 00443bc3-1
                                {
                                    long double dGrant = dPri * (long double)fPrioRatio;
                                    long double dNewAlloc = dGrant
                                                          + (long double)pComp->primaryAlloc560;
                                    long double dNewAvail = (long double)fPowerAvail - dGrant;
                                    pComp->primaryAlloc560 = (float)dNewAlloc;  // 00443be6
                                    fPowerAvail = (float)dNewAvail;             // 00443bec
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
RE_REPLACE_SIG(0x00443610, CPowerGridManager_DistributePowerAndEnergy, "component", "83ec1c8b51");

// ---------------------------------------------------------------------------
// The damage-stat scaler of CFortressComponent+0x620 (struct in component.h).
// 0x00443c30: __thiscall(float fHealthyVal, float fDamagedVal, float *pStat,
// float *pInvStat), RET 0x10 (args at E+0x4/E+0x8/E+0xc/E+0x10 - the two floats
// are pushed as raw bits, pointers in the two slots; P101d). Initialises *pStat
// to the healthy value, *pInvStat to 1/healthy (0.0f when healthy == 0), and -
// when the two values DIFFER and count < 19 - registers the pair for scaling
// with invSpan = 1/|healthy - damaged|. SELF-TESTED (400 cases, 027f and 007f).
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CDamageStatScaler_RegisterScalableStat(
    CDamageStatScaler *self, float fHealthyVal, float fDamagedVal, float *pStat, float *pInvStat)
{
    *pStat = fHealthyVal;
    if (pInvStat != NULL)                                  // 00443c3e TEST EDX,EDX
    {
        // M144-1 (AI Studio row, asm THIS session): the guard is FCOMP 0 +
        // TEST AH,0x40 / JNZ (00443c48..53) - C3 = equal OR unordered - so a NaN
        // healthy value takes the *pInvStat = 0 arm, not 1/NaN (x87.h x87_c3).
        if (!x87_c3(fHealthyVal, g_fZero_53beb4))
            *pInvStat = (float)((long double)g_fOne_53beb8 / (long double)fHealthyVal);
        else
            *pInvStat = 0.0f;
    }

    // M144-1: 00443c6d..76 FCOMP arg2 + TEST AH,0x40 / JNZ 0x00443cd8 - registration
    // is skipped when the values are equal OR unordered (NaN on either side).
    // bHealthyGreater keeps plain `>`: the arm-select mask is TEST AH,0x41
    // (00443ca1..a4, C0|C3 = less-than OR unordered), so NaN takes the else arm -
    // exactly what `>` gives.
    if (!x87_c3(fHealthyVal, fDamagedVal) && self->m_nStatCount < 19)
    {
        bool bHealthyGreater = (fHealthyVal > fDamagedVal);
        self->m_afHealthyVals[self->m_nStatCount] = fHealthyVal;
        self->m_afDamagedVals[self->m_nStatCount] = fDamagedVal;
        long double dSpan = bHealthyGreater            // x87: 80-bit, not double
            ? ((long double)fHealthyVal - (long double)fDamagedVal)
            : ((long double)fDamagedVal - (long double)fHealthyVal);
        self->m_afInvSpanVals[self->m_nStatCount] =
            (float)((long double)g_fOne_53beb8 / dSpan);
        self->m_apTargetStatPtrs[self->m_nStatCount] = pStat;
        self->m_apTargetInvStatPtrs[self->m_nStatCount] = pInvStat;
        self->m_nStatCount = self->m_nStatCount + 1;
    }
}
RE_REPLACE_SIG(0x00443c30, CDamageStatScaler_RegisterScalableStat, "component", "d94424048b");

// 0x00443ce0: __thiscall(float fCurrentHealth), RET 0x4 (component.cpp:3560 macro
// documents the call form: PUSH raw health bits, ECX = [ESI+0x620]). Scales every
// registered stat between its damaged and healthy value by a per-stat ratio:
// healthRatio = clamp(m_fInvMaxHealth * health, .., 1.0f); each ratio is
// |cur - damaged| * invSpan; the total is driven towards nCount * healthRatio -
// DOWN by repeated random picks (half the time the smallest non-zero ratio, half
// the time a random index, skipping zero ratios; FastMath_RandomMod 0x004adab0),
// UP by always picking the smallest ratio until the remainder fits; then every
// target is written back as damaged + ratio*(healthy-damaged) (or the mirrored
// form when damaged > healthy) and its inverse partner re-derived when it exists
// and the value actually CHANGED. P101d text; SELF-TESTED (400 cases, 027f+007f).
void __attribute__((thiscall)) CDamageStatScaler_UpdateStatsForHealth(
    CDamageStatScaler *self, float fCurrentHealth)
{
    long double dHealthRatio = (long double)self->m_fInvMaxHealth * (long double)fCurrentHealth;
    volatile float fHealthRatio = (float)dHealthRatio; // 00443cf3 FST [ESP+0x68]
    if (dHealthRatio > (long double)g_fOne_53beb8)    // 00443cf7 FCOMP 80-bit before pop
        fHealthRatio = 1.0f;

    int32_t nCount = self->m_nStatCount;
    volatile float afStatRatios[20];                   // local_50 (the 0x50-byte slot)
    long double dCurrentTotal = (long double)g_fZero_53beb4;   // kept in ST0

    for (int32_t i = 0; i < nCount; ++i)               // 00443d29-00443d55
    {
        float fCurVal = *self->m_apTargetStatPtrs[i];
        long double dDiff;                             // 00443d29-43: FLD healthy, FCOMP
        if (self->m_afHealthyVals[i] > self->m_afDamagedVals[i])         // damaged,
            dDiff = (long double)fCurVal - (long double)self->m_afDamagedVals[i];   // TEST
        else                                                             // AH,0x41
            dDiff = (long double)self->m_afDamagedVals[i] - (long double)fCurVal;
        afStatRatios[i] = (float)(dDiff * (long double)self->m_afInvSpanVals[i]); // FMUL
        dCurrentTotal += (long double)afStatRatios[i];                 // FSTP + FADD slot
    }

    long double dTargetTotal = (long double)nCount * (long double)fHealthRatio;  // 00443d57
    if (dCurrentTotal > dTargetTotal)
    {
        long double dInitDelta = dCurrentTotal - dTargetTotal;
        volatile float fDelta = (float)dInitDelta;     // 00443d76 FST [ESP+0x68]
        if (dInitDelta > (long double)k_fScalerGateEps_53bf1c) // 00443d7e 80-bit compare
        {
            do {
                int32_t nChosenIdx = 0;
                if (FastMath_RandomMod(100) < 50)
                {
                    nCount = self->m_nStatCount;
                    long double dMinRatio = (long double)k_fScalerSeed500_53bf20; // 500.0f seed (0x0053bf20, read s149)
                    for (int32_t i = 0; i < nCount; ++i)                  // ratio beats it
                        if ((afStatRatios[i] < g_fZero_53beb4        // 00443dbf TEST
                            || afStatRatios[i] > g_fZero_53beb4)     // AH,0x40 = "equal
                            && (long double)afStatRatios[i] < dMinRatio)  //  or unordered"
                        {
                            dMinRatio = (long double)afStatRatios[i];
                            nChosenIdx = i;
                        }
                }
                else
                {
                    nChosenIdx = FastMath_RandomMod(self->m_nStatCount);   // 00443f42
                    // 00443f55 TEST AH,0x40 JZ: the scan starts on "equal OR unordered",
                    // and 00443f74 keeps advancing while a slot is equal-or-unordered vs 0
                    // (a NaN ratio therefore never ends the scan - as in the original).
                    float rPick = afStatRatios[nChosenIdx];
                    if (!(rPick < g_fZero_53beb4 || rPick > g_fZero_53beb4))
                    {
                        int32_t nTotalStats = self->m_nStatCount;
                        do {
                            ++nChosenIdx;
                            if (nChosenIdx == nTotalStats)
                                nChosenIdx = 0;
                            rPick = afStatRatios[nChosenIdx];
                        } while (!(rPick < g_fZero_53beb4 || rPick > g_fZero_53beb4));
                    }
                }

                if (afStatRatios[nChosenIdx] >= fDelta)      // 00443ded TEST AH,0x1 JNZ 443e04:
                {                                            // fallthrough when ordered >=
                    volatile float fNewRatio = (float)((long double)afStatRatios[nChosenIdx] - (long double)fDelta);
                    fDelta = 0.0f;
                    afStatRatios[nChosenIdx] = fNewRatio;
                }
                else
                {
                    volatile float fRemDelta = (float)((long double)fDelta - (long double)afStatRatios[nChosenIdx]);
                    afStatRatios[nChosenIdx] = 0.0f;
                    fDelta = fRemDelta;
                }
            } while (fDelta > k_fScalerGateEps_53bf1c);
        }
    }
    else if (dCurrentTotal < dTargetTotal)
    {
        long double dRemRestore = dTargetTotal - dCurrentTotal;   // FSUBRP 00443e3d: kept
        if (dRemRestore > (long double)k_fScalerGateEps_53bf1c)   // in ST0 (80-bit)
        {
            do {
                long double dMinRatio = (long double)k_fScalerSeed500_53bf20;
                int32_t nChosenIdx = 0;
                for (int32_t i = 0; i < nCount; ++i)              // 00443e5e-73: NO zero
                    if ((long double)afStatRatios[i] < dMinRatio) // test here (unlike 00443db7)
                    {
                        dMinRatio = (long double)afStatRatios[i];
                        nChosenIdx = i;
                    }

                long double dCombined = dRemRestore + (long double)afStatRatios[nChosenIdx];
                volatile float fCombined = (float)dCombined; // 00443e7f FST [ESP+0x68]
                if (!(dCombined > (long double)g_fOne_53beb8))   // 00443e8b TEST AH,0x41 JZ: saturate
                {                                   //  only on ORDERED greater
                    dRemRestore = (long double)g_fZero_53beb4;
                    afStatRatios[nChosenIdx] = fCombined;
                }
                else
                {
                    long double dUsed = (long double)g_fOne_53beb8
                                      - (long double)afStatRatios[nChosenIdx];  // FLD 1.0;
                    afStatRatios[nChosenIdx] = 1.0f;                            // FSUB [ECX]
                    dRemRestore -= dUsed;                                       // FSUBP
                }
            } while (dRemRestore > (long double)k_fScalerGateEps_53bf1c);
        }
    }

    for (int32_t i = 0; i < self->m_nStatCount; ++i)
    {
        float *pTargetStat = self->m_apTargetStatPtrs[i];
        float fOldStat = *pTargetStat;
        long double dNewStat;                          // 00443eea (h>d): (h-d)*ratio + d;
        if (self->m_afHealthyVals[i] > self->m_afDamagedVals[i])   // 00443ef5 else:
            dNewStat = ((long double)self->m_afHealthyVals[i] - (long double)self->m_afDamagedVals[i])
                     * (long double)afStatRatios[i] + (long double)self->m_afDamagedVals[i];
        else
            dNewStat = (long double)self->m_afDamagedVals[i]
                     - ((long double)self->m_afDamagedVals[i] - (long double)self->m_afHealthyVals[i])
                     * (long double)afStatRatios[i];
        *pTargetStat = (float)dNewStat;

        float *pTargetInv = self->m_apTargetInvStatPtrs[i];
        // 00443f14 TEST AH,0x40 JNZ: recompute only when the two values are
        // ORDERED and unequal (an unordered pair keeps the old inverse).
        if (pTargetInv != NULL
            && (fOldStat < *pTargetStat || fOldStat > *pTargetStat))
            *pTargetInv = (float)((long double)g_fOne_53beb8 / (long double)*pTargetStat);

    }
}
RE_REPLACE_SIG(0x00443ce0, CDamageStatScaler_UpdateStatsForHealth, "component", "83ec545355");

// ---------------------------------------------------------------------------
// I116 chunk 3 (P101e/P101f, landed session 149): core-destroyed notification,
// the three CAttackTarget downgrade handlers, weapon-shot energy/reload
// bookkeeping, GetEffectiveMaxRange and the muzzle projectile spawn.
// Preamble macros for callees/globals used only by this block:
#ifndef CFortress_StartDeathSequence
#define CFortress_StartDeathSequence \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int32_t), 0x0043be70)
#endif
// FastMath_Cos with a long double (raw x87 ST0) result: the callers at
// 0x00444230/0x00444460 multiply the UNROUNDED 80-bit return (FMUL ST1 /
// FastMath_Cos (0x004ada30) is already defined above at line 1107 as float(__stdcall *)(float).
// Its original body returns an exact 32-bit float from the quarter-wave table in ST(0).
#ifndef FireComponentWeapon
#define FireComponentWeapon                                                          \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pFreeHead, CFortressComponent *, \
              const Vec3f *pMuzzle, const Vec3f *pAim), 0x00469f80)  // RET 0xc; rebuilt projectile.cpp:1543
#endif
#ifndef Proj_FireComponentWeaponAtMovingHex
#define Proj_FireComponentWeaponAtMovingHex                                          \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pFreeHead, CFortressComponent *, \
              const Vec3f *pMuzzle, CFortress *pFort, const Vec3f *pAim,             \
              int32_t nBeamFlag), 0x0046a2f0)  // RET 0x14; rebuilt projectile.cpp:1653
#endif

// 0x00443f80: __thiscall(void), RET 0 (asm read IN FULL session 149). When the
// fortress is active ([fort+0x4700] != 0) and the component's cheat slot unk3dc
// is non-zero, start the fortress death sequence with the LAST ATTACKER byte
// ([comp+0x3f8]) - and, exactly as the original's MOV AL leaves EAX's upper
// three bytes from the [ESI+0x3dc] load, those upper bytes travel in the pushed
// dword (the callee only reads the low byte). Always clears fort->coreComponent.
// NOT self-testable (starts the real death sequence); checked against asm.
void __attribute__((thiscall)) CFortressComponent_OnCoreDestroyed(CFortressComponent *self)
{
    CFortress *pFort = self->fortress;                       // 00443f83
    if (pFort->isActive != 0 && self->unk3dc != 0)           // 00443f89-00443f9b
    {
        uint32_t uKillerArg = ((uint32_t)self->unk3dc & 0xffffff00u)
                            | (uint32_t)self->pad_3f8;       // 00443f9d MOV AL,[ESI+0x3f8]
        CFortress_StartDeathSequence(pFort, (int32_t)uKillerArg);  // 00443fa4, RET 4
    }
    self->fortress->coreComponent = NULL;                    // 00443fa9-c3 [ECX+0xbc]=0
}
RE_REPLACE_SIG(0x00443f80, CFortressComponent_OnCoreDestroyed, "component", "568bf18b8e");

// 0x00443fc0 (550 B, LAB_00443fc0..0x004441e5 RET, asm 88852-88995): component-destroy
// callback table 0x00546738 SLOT 2 (g_apComponentDestroyCallbacks_546738[2]; the dispatch
// is CALL [EDX*4+0x00546738] with EDX = MOVSX byte [def+0x22e] at 0x004402e3, inside the
// destroy notification). __thiscall(CFortressComponent *self), SUB ESP,0x2c + PUSH
// EBX/EDI/ESI/EBP, plain RET. When the cheat slot unk3dc (component.h:435) is non-zero:
// count the fortress's existing hexes, split fort->f1d68 (the Alt+8 "floatstone" pool)
// equally over them, zero the pool, and for every existing hex spawn one FloatstoneBurst
// (ECX 0x10000 chunk type, EDX 0 - the same ECX values as the 0x0043fb9e/0x0043fbd2
// calls that use the FloatstoneBurst macro above) at that hex's world position, 0.1 above
// fort->posY, amount = the per-hex share. Gated on this machine being the authority
// (self->isAuthority +0x624) and on the share being neither 0.0 nor NaN (Inf passes).
// The hex grid: the asm's LEA [EDX*0x4 + 0x5784] + ADD 0x80 walk is CFortress::hexFlags
// (component.h:1382, static_assert +0x5784) - first C index = stride 0x80 (the asm's
// inner loop), second = stride 4 (the outer); bit 0x10000 = "hex exists" (0x00443ff5
// TEST byte [cell+2],1 and 0x00444079 TEST dword [cell],0x10000 are the same bit). The
// two local-offset chains are the same x87 pairs as fortress.cpp:13252-13258 (the
// CFortressComponent ctor placement transform 0x0043e911-e95b). NOT self-testable: it
// walks a real 8 KB CFortress hex grid through a live pointer and calls the net/sound
// FloatstoneBurst; the label is asm-read.
void __attribute__((thiscall)) CFortressComponent_OnDestroyed_ScatterFloatstones(
    CFortressComponent *self)
{
    if (self->unk3dc == 0) return;                        // 0x00443fcd-313 JZ 0x004441e0
    CFortress *pFort = self->fortress;                    // 0x00443ffe / 0x00444073 reload
    uint32_t nHex = 0;                                    // ESI
    for (uint32_t a = 0; a < 32; ++a) {                   // EDX, stride 4  = 2nd C index
        for (uint32_t b = 0; b < 32; ++b) {               // EAX, stride 0x80 = 1st index
            // 0x00443fec-044400b: the signed bound tests run against EBX (= 0 here) and
            // 0x20, so they never fire; the test itself is byte [cell+2] bit 0.
            if (pFort->hexFlags[b][a] & 0x00010000u) ++nHex;
        }
    }
    // x87expr 0044403c slot[E-0x24] = ([EAX + 0x1d68]:float / int(slot[E-0x2c]));
    // FILD of the count first, FDIVR reads f1d68, THEN 0x00444036 zeroes it with MOV EBX.
    // nHex == 0 gives the x87 divide-by-zero Inf/NaN silently, as the original does.
    const float fShare = (float)((long double)pFort->f1d68 / (long double)nHex);
    pFort->f1d68 = 0.0f;                                  // 0x00444036 MOV [EAX+0x1d68],EBX

    for (uint32_t hy = 0; hy < 32; ++hy) {                // EBX, stride 4  (hexCoord[1])
        for (uint32_t hx = 0; hx < 32; ++hx) {            // EDI, stride 0x80 (hexCoord[0])
            if ((pFort->hexFlags[hx][hy] & 0x00010000u) == 0) continue;  // 0x00444079-81
            // x87expr 004440e1 slot[E-0x18] = (((int(slot[E-0x20]) * g_0053bea8:float)
            //                + (int(slot[E-0x2c]) * g_00576898:float))
            //                - (g_00576898:float * g_0053bebc:float));
            // (slot[E-0x20] = EDI = hx, slot[E-0x2c] = EBX&1 = parity, both FILD)
            const float localX = (float)(
                ((long double)hx * g_fHexStepX_53bea8
                 + (long double)(hy & 1u) * g_fCompHexHalfStepX_576898)
                - (long double)g_fCompHexHalfStepX_576898 * g_fGrid32_53bebc);
            // x87expr 004440e5 slot[E-0x10] = ((g_00576888:float * g_0053bebc:float)
            //                - (int(slot[E-0x1c]) * g_005768b4:float));  (E-0x1c = hy)
            const float localZ = (float)((long double)g_fCompHexHalfStepZ_576888
                                         * g_fGrid32_53bebc
                                         - (long double)hy * g_fCompHexStepZ_5768b4);
            // arg of the first FastMath_Cos is the dword PUSH EDX at 0x00444092 (= the raw
            // float [ESI+0x20c]), issued long before the CALL at 0x004440e9.
            const float fHeading = pFort->heading;        // 0x00444089 / 0x004440fa
            const float c1 = FastMath_Cos(fHeading);      // 0x004440e9
            // x87expr 0044410b slot[E-0x40] = ([ESI + 0x20c]:float
            //                - (g_0053bea0:float * g_0053beac:float));  -> 2nd cos
            const float c2 = FastMath_Cos(
                (float)((long double)fHeading
                        - (long double)g_fPi_53bea0 * g_fHalf_53beac));  // 0x0044410e
            // FastMath_Cos returns a TABLE entry (camera.cpp:1262: FLD [tbl], maybe FCHS),
            // so its 80-bit register copy equals the FST'd float: the register/slot
            // distinction in the x87expr lines below cannot change a bit.
            // x87expr 0044416f slot[E-0xc] = (((ret_0044410e * slot[E-0x10])
            //                + (slot[E-0x2c] * slot[E-0x18])) + [ESI + 0x1fc]:float);
            // x87expr 00444175 slot[E-0x4] = (((slot[E-0x2c] * slot[E-0x10])
            //                - (slot[E-0x2c] * slot[E-0x18])) + [ESI + 0x200]:float);
            // The three slot[E-0x2c] loads split around the FST at 0x0044411d: the FLDs at
            // 0x00444113/117 read cos1, the FLD at 0x00444121 reads cos2, so the products
            // are cos2*localZ + cos1*localX and cos1*localZ - cos2*localX.
            const float worldX = (float)((long double)c2 * localZ
                                         + (long double)c1 * localX
                                         + (long double)pFort->posX);
            const float worldZ = (float)((long double)c1 * localZ
                                         - (long double)c2 * localX
                                         + (long double)pFort->posZ);
            // x87expr 00444179 slot[E-0x8] = ([ESI + 0x294]:float - g_0053bf24:float);
            const float worldY = (float)((long double)pFort->posY
                                         - RE_GLOBAL(const float, 0x0053bf24));
            if (self->isAuthority == 0) continue;         // 0x00444169/173 TEST + 17d JZ
            // 0x0044417f-8e FLD fShare; FCOMP g_fZero_53beb4; TEST AH,0x40 -> C3 set means
            // EQUAL to 0.0 OR UNORDERED (Q102: skip on EQ/NaN; +-Inf compares GT/LT).
            if (!(fShare != 0.0f && fShare == fShare)) continue;
            // 0x00444194-1b7: PUSH 0, PUSH fShare, SUB ESP,0xc + the three dword copies
            // (x,y,z low->high), MOV ECX,0x10000, CALL 0x0046b120 (RET 0x14).
            FloatstoneBurst(0x10000u, 0u, worldX, worldY, worldZ, fShare, 0u);
        }
    }
}
RE_REPLACE_SIG(0x00443fc0, CFortressComponent_OnDestroyed_ScatterFloatstones,
               "component", "83ec2c5357");

// 0x004441f0: __thiscall(CFortressComponent *pComp), RET 4. A type-1 component
// target matching pComp downgrades to a type-2 fortress-local target: copy the
// component's local position (3 dwords from [pComp+0]) and repoint obj at the
// owning fortress (0044421d MOV EAX,[EAX+0x3f0]). SELF-TESTED (300 cases).
void __attribute__((thiscall)) CAttackTarget_OnComponentDestroyed(
    CAttackTarget *self, CFortressComponent *pComp)
{
    if (self->type == 1 && (CFortressComponent *)self->obj == pComp)   // 004441f0-f5
    {
        self->type = 2;                                                // 00444204
        self->pos = pComp->localPos;                                   // 0044420a-1b 3 dwords
        self->obj = pComp->fortress;                                   // 0044421d-26
    }
}
RE_REPLACE_SIG(0x004441f0, CAttackTarget_OnComponentDestroyed, "component", "8339017533");

// 0x00444230: __thiscall(CFortress *pFort), RET 4. A type-2 fortress-local
// target matching pFort downgrades to a type-3 world target: rotate the local
// pos by the fortress heading into world space. The original keeps the FIRST
// cos result at 80-bit for the sin-argument computation but FSTPs it to a
// dword (0044427c) before use in the x term; the SECOND cos (sin arg, FSTP'd
// float at 00444281) stays unrounded in the z*sin term (00444299) but its
// dword copy (FST 0044428d) multiplies the x*sin term (004442a7); y is simply
// fort->posY (0x294) + local y. Body re-derived from the asm THIS session
// (the P101e text mixed the two cos chains). SELF-TESTED (300 cases).
void __attribute__((thiscall)) CAttackTarget_OnFortressDestroyed(
    CAttackTarget *self, CFortress *pFort)
{
    if (self->type == 2 && (CFortress *)self->obj == pFort)   // 00444230-48
    {
        self->type = 3;                                       // 0044424e
        float fHeading = pFort->heading;                      // 00444254 FLD / 0044425b PUSH (raw dword)
        long double dCosH = (long double)FastMath_Cos(fHeading);        // 0044425c CALL 0x004ada30
        float fCos32 = (float)dCosH;                          // 0044427c FSTP dword slot
        volatile float fSinArg = fHeading
                               - (float)((long double)g_fPi_53bea0
                                       * (long double)g_fHalf_53beac); // 00444264-00444281 FSTP float
        long double dSinH = (long double)FastMath_Cos(fSinArg);         // 00444284 CALL (ST0 unrounded)
        float fSin32 = (float)dSinH;                          // 0044428d FST dword slot
        float fX = self->pos.x, fY = self->pos.y, fZ = self->pos.z;
        self->pos.x = (float)((long double)fZ * dSinH
                            + (long double)fX * (long double)fCos32
                            + (long double)pFort->posX);      // 00444293-004442e2 (z*sin UNROUNDED cos-chain)
        self->pos.y = (float)((long double)pFort->posY + (long double)fY);  // 004442af FLD [EDI+0x294]
        self->pos.z = (float)((long double)fZ * (long double)fCos32
                            - (long double)fX * (long double)fSin32
                            + (long double)pFort->posZ);      // 0044429c-004442ef (both 32-bit copies here)
    }
}
RE_REPLACE_SIG(0x00444230, CAttackTarget_OnFortressDestroyed, "component", "8b0183ec10");

// 0x00444300: __thiscall(CProjectileOrEffect *pEnt), RET 4. A type-4 entity
// target matching pEnt downgrades to a type-3 world target: copy the entity's
// world position, 3 dwords from [pEnt+0x16c] (00444310 ADD EAX,0x16c). The
// "entity" is the projectile/effect object (component.h CProjectileOrEffect,
// pos 0x16c asserted at component.h "proj 6"). SELF-TESTED (300 cases).
void __attribute__((thiscall)) CAttackTarget_OnEntityDestroyed(
    CAttackTarget *self, CProjectileOrEffect *pEnt)
{
    if (self->type == 4 && (CProjectileOrEffect *)self->obj == pEnt)  // 00444300-0c
    {
        self->type = 3;                                                // 00444315
        self->pos = pEnt->pos;                                         // 0044431e.. 3 dwords
    }
}
RE_REPLACE_SIG(0x00444300, CAttackTarget_OnEntityDestroyed, "component", "8339047529");

// 0x00444340: __thiscall(void), RET 0 (asm read IN FULL session 149). Weapon
// fire bookkeeping: subtract the whole-shot part from the reload remainder
// (00444344-00444367: FLD 590; FSUB 58c -> the remainder stays EXTENDED through
// __ftol/FILD/FSUBR - the P101e float-variable version rounded it once too
// early); then if def->energyGate1b4 > 0 subtract shotEnergy from energy,
// else zero the energy; finally flash the component's UI node (obj_144,
// CUiTreeNode_TriggerAlertFlash rebuilt in world.cpp, RET 0x14) and set its
// byte +0x1c. NOT self-testable (UI tree node subsystem); checked against asm.
void __attribute__((thiscall)) CFortressComponent_ConsumeWeaponShotEnergyAndReload(
    CFortressComponent *self)
{
    long double dRem = (long double)self->unk590 - (long double)self->unk58c;  // 00444344/4a
    // CALL 0x005283d0 __ftol (asm read THIS session, decomp line 384364):
    // FSTCW, OR AH,0x0c (RC = truncate), FLDCW, FISTP QWORD, restore CW,
    // return the LOW 32 bits of the int64. Mirrored by x87_ftol (x87.h,
    // corrected this session).
    int32_t nWholeShots = x87_ftol(dRem);                    // 00444352 CALL 0x005283d0
    self->unk590 = (float)(dRem - (long double)nWholeShots);  // 00444361-67 FILD/FSUBR/FSTP
    CComponentDef *pDef = self->def;                           // 0044435b
    if (pDef->energyGate1b4 > g_fZero_53beb4)             // 0044436f-80 (ordered > only)
        self->energy = (float)((long double)self->energy
                             - (long double)self->shotEnergy); // 00444382-8e
    else
        self->energy = 0.0f;                                   // 00444396 MOV [ESI+0x558],0
    if (self->obj_144 != NULL)                                 // 004443a0-a8
    {
        CUiTreeNode_TriggerAlertFlash(self->obj_144, 1, 1,
            (uint32_t)g_uColor6_57695d, (uint32_t)g_uColor4_576959, 1); // 004443aa-bd
        *(uint8_t *)((uint8_t *)self->obj_144 + 0x1c) = 1;     // 004443c8
    }
}
RE_REPLACE_SIG(0x00444340, CFortressComponent_ConsumeWeaponShotEnergyAndReload, "component", "51568bf1d9");

// 0x004443d0: __thiscall(void), RET 0. Effective weapon range: maxRange5b8
// times the 1.2f perk constant when the owning fortress has flags2e0 bit
// 0x100000 (long-range ammo, component.h:942). FMUL keeps x87 80-bit; the RET
// hands back ST0 as long double without rounding to float.
// SELF-TESTED (300 cases, st ret_ld).
long double __attribute__((thiscall)) CFortressComponent_GetEffectiveMaxRange(CFortressComponent *self)
{
    if ((self->fortress->flags2e0 & 0x100000u) != 0)           // 004443d0-df
        return (long double)self->maxRange5b8
             * (long double)k_fRangeBoost_53bee4;              // 004443e2-43 FMUL [0x0053bee4]=1.2f
    return (long double)self->maxRange5b8;                     // 004443ef FLD [ECX+0x5b8]
}
RE_REPLACE_SIG(0x004443d0, CFortressComponent_GetEffectiveMaxRange, "component", "8b81f00300");

// 0x00444460: __thiscall(int32 nSocket, float fLateral, int32 nSpreadSlot),
// RET 0xc (asm read IN FULL session 149; P101f body adapted). Fire a weapon
// projectile: bail when the projectile pool head [0x005acc50] is NULL; poke
// the alert timer (0x0043cbb0, 4); get the muzzle world position (0x00444bf0
// into stack slots E-0xc/E-0x8/E-0x4); for def voiceCue48 == 0x23 (CMP WORD,
// 0044449a) compute a lead point from the spread-angle table 0x005768c0 +
// placementAngle + fortress heading + def aimParam1bc + angleOffset, normalise
// and store target.type=3 / gunnerSkill=4 with pos = muzzle + range1e8 * (cos,
// sin) - both cos chains consumed at 80-bit (FMUL ST1 / FMUL dword straight
// after the CALL, no FST in between). Then branch on target.type (0x00444550:
// 3 -> lateral+accuracy path at 0044456b, 2 -> identical copy 004446e3,
// 1 -> copy target component's localPos into target.pos first, 00444864-89;
// anything else returns). The lateral block (the three copies are identical;
// the 00444640..45 text is the documented disassembler desync, docs/
// rebuild_replies_digest.md:1404, the bytes are FSUBR [ESP+0x2c] + FXCH):
// atan2(aimX-muzzleX, aimZ-muzzleZ) with BOTH differences FSTP'd to dwords
// first; scaled lateral |fLateral*2.51f| as float; perp angle via
// -((pi*0.5)*sign + atan32 - pi*0.5) with pi*0.5 kept at 80-bit; then
//   aim.x += float(cos(perp) * latAbs32)   (cos UNROUNDED, 0044493b), and
//   aim.z += float(latAbs32 * float(cos(perp-pi*0.5f)))  (cos ROUND-TRIPPED
//          through two dwords, 00444968/0044496c - note the x/z asymmetry).
// Accuracy: acc5bc * 0.01f clamped UP to 1.0f (or 0.2f with fortress
// flags2e0 bit 0x80000 = decoy-proof; unordered keeps the ratio) and
// g_fWeaponInaccuracy_5acc00 = float(1.0f - ratio) (FSTP BEFORE the CALL's
// pushes are evaluated order-wise, and the ratio dword is then popped).
// Fire: type 3 -> FireComponentWeapon (RET 0xc, flag-less); type 2 ->
// Proj_FireComponentWeaponAtMovingHex(..., obj, aim, 1); type 1 -> same with
// obj->fortress ([obj+0x3f0]) and flag 0 (004449d3-004449f3). NOT
// self-testable (live projectile pool + muzzle 0x00444bf0); checked against
// asm.
void __attribute__((thiscall)) CFortressComponent_SpawnWeaponProjectile(
    CFortressComponent *self, int32_t nSocket, float fLateral, int32_t nSpreadSlot)
{
    CProjectileOrEffect *pPool = g_ProjFree;       // 00444466/70
    if (pPool == NULL)
        return;                                                // 00444470 JZ 0x004449f8
    CFortress *pFort = self->fortress;                         // 00444476
    CFortress_RaiseAlertTimerByIndex(pFort, 4);                            // 0044447c-7e (RET 4)
    Vec3f vMuzzle;                                             // slots E-0xc/E-0x8/E-0x4
    CFortressComponent_GetMuzzleWorldPosition(self, nSocket, &vMuzzle.x);    // 0044448f RET 8
    CComponentDef *pDef = self->def;                           // 00444494
    if (pDef->voiceCue48 == 0x23)                              // 0044449a CMP word ptr [EAX+0x48]
    {
        float fAngle = (float)(
            (long double)g_afSpreadAngleOffsets_5768c0[nSpreadSlot]
          + (long double)self->placementAngle
          + (long double)pFort->heading
          + (long double)pDef->aimParam1bc
          + (long double)pDef->angleOffset);                   // 004444ad-004444d2 (one rounding, FSTP to the slot)
        FastMath_NormalizeAngleRadians(&fAngle);               // 004444d6 in-place on the slot
        volatile float fLeadSinArg = fAngle
            - (float)((long double)g_fPi_53bea0 * (long double)g_fHalf_53beac); // 004444db-004444ec
        long double dLeadSin = (long double)FastMath_Cos(fLeadSinArg);   // 004444ef (ST0 stays 80-bit)
        float fRange = *(const float *)((const uint8_t *)pDef + 0x1e8); // 004444ff (slot not named in component.h)
        self->target.pos.y = vMuzzle.y;                        // 00444513 FSTP [ESI+0x41c]
        self->target.pos.x = (float)((long double)fRange * dLeadSin
                                   + (long double)vMuzzle.x);  // 004444ff-00444519
        long double dLeadCos = (long double)FastMath_Cos(fAngle);        // 00444521 (ST0 stays 80-bit)
        self->target.type = 3;                                 // 00444532
        self->gunnerSkill = 4;                                 // 0044453c [ESI+0x184]
        self->target.pos.z = (float)(dLeadCos * (long double)fRange
                                   + (long double)vMuzzle.z);  // 0044452c-0044454a
    }
    int32_t nType = self->target.type;                         // 00444550
    if (nType == 1)
    {
        CFortressComponent *pTgt = (CFortressComponent *)self->target.obj; // 00444864
        self->target.pos = pTgt->localPos;                     // 00444872-00444889 (+0/4/8)
    }
    else if (nType != 2 && nType != 3)
        return;                                                // 00444557/55e/565 JNZ 0x004449f8
    Vec3f vAim = self->target.pos;                             // 0044457f-0044458d dword copy
    if (fLateral < 0.0f || fLateral > 0.0f)                    // 00444575-00444596: TEST AH,0x40 skips on EQUAL or UNORDERED
    {
        volatile float fDx = (float)((long double)vAim.x - (long double)vMuzzle.x); // FSTP 004445b0
        volatile float fDz = (float)((long double)vAim.z - (long double)vMuzzle.z); // FSTP 004445ac
        long double dYaw = FastMath_Atan2(fDx, fDz);           // 004445b3
        long double dLatAbs = (long double)fLateral * (long double)g_fHexStepX_53bea8;
        if (dLatAbs < 0.0L)
            dLatAbs = -dLatAbs;                                // 004448d7-004448e4 FCHS on LT/unordered
        volatile float fLatAbs32 = (float)dLatAbs;             // FSTP [E+0x4]
        volatile float fYaw32 = (float)dYaw;                   // FSTP [E+0xc] (feeds the ±pi/2 FADD only)
        volatile float fPerp = -(float)(((long double)g_fPi_53bea0
                                         * (long double)g_fHalf_53beac
                                         * (fLateral < 0.0L ? -1.0L : 1.0L)
                                         + (long double)fYaw32)
                                        - (long double)g_fPi_53bea0
                                        * (long double)g_fHalf_53beac); // 00444909-00444921
        vAim.x = (float)((long double)FastMath_Cos(fPerp) * (long double)fLatAbs32
                       + (long double)vAim.x);                 // 0044492e-00444955 (x: cos UNROUNDED)
        volatile float fPerpShift = fPerp
            - (float)((long double)g_fPi_53bea0 * (long double)g_fHalf_53beac); // FSTP 0044495a
        volatile float fCosZ = (float)FastMath_Cos(fPerpShift); // FSTP 00444968 (z: cos ROUND-TRIP);
                                                       // volatile so the 0044496c FMUL [ESP+0x2c]
                                                       // reload cannot be folded (M140i-1)
        vAim.z = (float)((long double)fLatAbs32 * (long double)fCosZ
                       + (long double)vAim.z);                 // 0044496c-00444974
    }
    long double dAccRatio = (long double)self->accuracy5bc * (long double)k_fFloatOneHundredth_53bed4; // 0044466f-7b
    if ((pFort->flags2e0 & 0x80000u) != 0)                     // 00444681 TEST 0x80000
    {
        if (dAccRatio < (long double)k_fPerkMinDisp_53bf28)    // 0044468e-95 (unordered keeps ratio)
            dAccRatio = (long double)k_fPerkMinDisp_53bf28;
    }
    else
    {
        if (dAccRatio < (long double)g_fOne_53beb8)            // 004446a7-ae
            dAccRatio = (long double)g_fOne_53beb8;
    }
    g_fWeaponInaccuracy_5acc00 = (float)(1.0L - dAccRatio);    // 004446b8-be + FSTP [0x005acc00]
    if (nType == 3)
        FireComponentWeapon(pPool, self, &vMuzzle, &vAim);     // 004446c0-004446d5 RET 0xc
    else if (nType == 2)
        Proj_FireComponentWeaponAtMovingHex(pPool, self, &vMuzzle,
            (CFortress *)self->target.obj, &vAim, 1);          // 00444838-56 RET 0x14
    else
        Proj_FireComponentWeaponAtMovingHex(pPool, self, &vMuzzle,
            ((CFortressComponent *)self->target.obj)->fortress, &vAim, 0); // 004449cf-004449f3
}
RE_REPLACE_SIG(0x00444460, CFortressComponent_SpawnWeaponProjectile, "component", "83ec185356");

// ---------------------------------------------------------------------------
// I116 chunk 4/last (P101g/P101h, landed session 150): the ballistic artillery
// spawn, the muzzle/effect-socket world position (0x00444bf0, rebuilt here - see
// the prototype where the placeholder alias used to be), and the three component
// target notify handlers. Preamble macros for globals used only by this block:
// model-hierarchy callees of the muzzle position (00444da8-00444db7), under the
// canonical names their hooks carry (fortress.cpp:3546, renderqueue.cpp:2737):
#ifndef CFortress_BuildRotationScaleMatrix
#define CFortress_BuildRotationScaleMatrix \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x004315c0) // RET per asm s150
#endif
#ifndef CModelInstance_GetSubNodeWorldPositionById
#define CModelInstance_GetSubNodeWorldPositionById \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *pModelInstance, int32_t nSub, \
              float *pInOutPos), 0x004d1740) // 00444db4-7: ECX=comp+0x48, EDX=nSocket, 1 stack arg -> RET 4 (ABI checker, s150)
#endif

// 0x00444a10: __thiscall(int32 nSocket, float fMinRange, float fMaxRange,
// float fMinAngleOffset, float fMaxAngleOffset), RET 0x14 (asm CHECKED session
// 150 - P101g body verified/corrected against decomp/strat_all.asm).
// Artillery/ballistic weapon fire: bail when the projectile pool head
// [0x005acc50] is NULL; get the muzzle world position (0x00444bf0); pick a range
// in [min,max] and an aim angle around baseHeading = placementAngle + fort
// heading + def aimParam1bc + def angleOffset via FastMath_RandomMod on a
// -1000-scaled step count; rotate the component LOCAL position by the fortress
// heading into a ground-level landing point at (aim + range*(cos,sin), ground
// Y); then FireComponentWeapon. NOT self-testable (live pool + RandomMod);
// checked against asm.
void __attribute__((thiscall)) CFortressComponent_SpawnBallisticArtilleryProjectile(
    CFortressComponent *self, int32_t nSocket, float fMinRange, float fMaxRange,
    float fMinAngleOffset, float fMaxAngleOffset)
{
    CProjectileOrEffect *pPool = g_ProjFree;       // 00444a14 MOV EBX,[0x5acc50]
    if (pPool == NULL)
        return;                                                // 00444a1f JZ 0x00444be2
    Vec3f vMuzzle;                                             // E-0xc/E-0x8/E-0x4
    CFortressComponent_GetMuzzleWorldPosition(self, nSocket, &vMuzzle.x); // 00444a30 RET 8
    CFortress *pFort = self->fortress;                         // 00444a3b
    CComponentDef *pDef = self->def;                           // 00444a41
    long double dPiHalf = (long double)g_fPi_53bea0
                        * (long double)g_fHalf_53beac;    // pi*0.5 kept at 80-bit (00444ad3 etc.)
    float fBaseHeading = (float)(
        (long double)self->placementAngle                      // 00444a35 FLD [ESI+0x5c4]
      + (long double)pFort->heading                            // 00444a4d FADD [EAX+0x20c]
      + (long double)pDef->angleOffset                         // 00444a5b FADD [EAX+0xdc]
      + (long double)pDef->aimParam1bc);                       // 00444a6b FADD [EAX+0x1bc]; FSTP E-0x1c
    // (max-min)*-1000.0f stays 80-bit into __ftol (0x005283d0) - no dword round (00444a63/75).
    // x87_ftol (x87.h, self-tested twin of 0x005283d0: trunc CW + FISTP qword, low dword) -
    // the bare (int32_t) cast rounds nearest-even and diverges on OOR/NaN values
    // (diff_emulate 0x80000000 vs 0 for 1-nAngleSteps, 127i-17 session 406).
    int32_t nRangeSteps = x87_ftol(((long double)fMaxRange - (long double)fMinRange)
                                  * (long double)k_fNeg1000_53bf3c);  // CALL 0x005283d0 @ 00444a75
    int32_t nRandRange = FastMath_RandomMod(1 - nRangeSteps);  // 00444a7a-81 (ECX = 1-steps)
    float fChosenRange = (float)((long double)fMinRange        // 00444a8a-9e FILD/FMUL/FSUBR,
        - (long double)nRandRange * (long double)k_fNeg0001_53bf40); // single FSTP to the arg3 slot
    int32_t nAngleSteps = x87_ftol(((long double)fMaxAngleOffset - (long double)fMinAngleOffset)
                                  * (long double)k_fNeg1000_53bf3c); // FMUL 00444aa4, CALL ftol 00444ab0
    int32_t nRandAngle = FastMath_RandomMod(1 - nAngleSteps);  // 00444ab5-bc
    float fAngle = (float)(-(((long double)fBaseHeading
        - (long double)nRandAngle * (long double)k_fNeg0001_53bf40
        + (long double)fMinAngleOffset)
        - dPiHalf));                                           // 00444adb-00444aef FCHS/FSTP E+0x4
    FastMath_NormalizeAngleRadians(&fAngle);                   // 00444af3 LEA ECX,[E+0x4]
    // ONE fort cos pair (asm replay s150): cos(heading) FSTP'd to a dword feeds BOTH
    // localX products; cos(h - pi*0.5f) stays 80-bit for the x-term z product (00444b3f)
    // and is only FST-copied to a dword (00444b35) for the z-term x product.
    float fCosH = FastMath_Cos(pFort->heading);                // 00444b05 CALL -> FSTP dword
    float fSinHArg = (float)((long double)pFort->heading - dPiHalf); // 00444b16-27 FSTP arg slot
    long double dSinH = (long double)FastMath_Cos(fSinHArg);             // 00444b2a raw ST0
    float fSinH32 = (float)dSinH;                              // 00444b35 FST dword copy
    float fCompX = (float)((long double)fCosH * self->localPos.x
                         + dSinH * (long double)self->localPos.z
                         + (long double)pFort->posX);          // 00444b63 FSTP E-0x18 (aim.x)
    float fCompZ = (float)((long double)fCosH * self->localPos.z
                         - (long double)fSinH32 * self->localPos.x
                         + (long double)pFort->posZ);          // 00444b72 FSTP E-0x10 (aim.z)
    // aim.y = fort posY + localPos.y is computed at 00444b76-7f but DEAD: overwritten
    // by the ground-level store below before the point is ever used (slot E-0x14).
    long double dCosA = (long double)FastMath_Cos(fAngle);               // 00444b83 CALL#3, raw ST0
    float fAimX = (float)(dCosA * (long double)fChosenRange
                        + (long double)fCompX);                // 00444b90/00444bb0 FSTP E-0x18
    float fAimY = g_GroundY;                                   // 00444b94 FLD [0x00589a90] -> E-0x14
    float fAimSinArg = (float)((long double)fAngle - dPiHalf); // 00444baa-00444bbb FSTP arg slot
    long double dSinA = (long double)FastMath_Cos(fAimSinArg);           // 00444bbe CALL#4, raw ST0
    float fAimZ = (float)(dSinA * (long double)fChosenRange
                        + (long double)fCompZ);                // 00444bc3-00444bd8 FSTP E-0x10
    Vec3f vTarget = { fAimX, fAimY, fAimZ };
    FireComponentWeapon(pPool, self, &vMuzzle, &vTarget);      // 00444bdc RET 0xc
}
RE_REPLACE_SIG(0x00444a10, CFortressComponent_SpawnBallisticArtilleryProjectile, "component", "83ec1c538b");

// 0x00444bf0: __thiscall(int32 nSocket/effect-sub index, float *pOutWorldPos),
// RET 8 (asm replayed symbolically THIS session with scratch/tmp.py; the P101g
// text got the pairing right but rounded several x87 results the original keeps
// at 80-bit). World position of a weapon muzzle/effect socket: two cos call
// pairs for the fortress rotation - in each pair cos(heading) is used RAW
// (FMUL straight after the CALL) for one term and the sin-argument cos is
// FSTP'd to a dword for the other; the archetype entry [0x005acc70 +
// projType228*0x9c] at +0x64/+0x68/+0x6c is rotated by the turret base angle
// -(placementAngle + fort heading + def angleOffset): sin(arg-pi/2) dworded,
// cos(arg) raw. Then the model-instance block at comp+0x48 refines the point
// (CFortress_BuildRotationScaleMatrix 0x004315c0 on the fortress, hooked in
// src/game/fortress.cpp:3546, then the CModelInstance_GetSubNodeWorldPositionById
// 0x004d1740 fastcall, hooked in src/game/renderqueue.cpp:2737; the two RE_FUNC
// alias macros above this comment carry those two canonical names).
// NOT self-testable (model
// hierarchy); checked against asm.
void __attribute__((thiscall)) CFortressComponent_GetMuzzleWorldPosition(
    CFortressComponent *self, int32_t nSocket, float *pOutWorldPos)
{
    CFortress *pFort = self->fortress;                         // 00444c05
    CComponentDef *pDef = self->def;                           // 00444ca2
    long double dPiHalf = (long double)g_fPi_53bea0
                        * (long double)g_fHalf_53beac;    // 00444bf3-bf9 (80-bit pi*0.5)
    // fortress rotation pair 1 -> component X: cos(heading) RAW * localPos.x,
    // cos(h - pi/2) FSTP'd dword (00444c30) * localPos.z, + posX; one FSTP (E-0xc).
    float fSinArg = (float)((long double)pFort->heading - dPiHalf); // 00444c16 FSTP [E-0x20]
    float fSin1 = FastMath_Cos(fSinArg);                       // CALL 00444c25, dword
    long double dCos1 = (long double)FastMath_Cos(pFort->heading);       // CALL 00444c35, raw ST0
    float fCompX = (float)(dCos1 * self->localPos.x
                         + (long double)fSin1 * self->localPos.z
                         + (long double)pFort->posX);
    // pair 2 -> component Z: cos(heading) RAW * localPos.z, + posZ,
    // - cos(h - pi/2) dword (00444c7e) * localPos.x; one FSTP (E-0x4).
    float fSin2 = FastMath_Cos(fSinArg);                       // CALL 00444c73, dword
    long double dCos2 = (long double)FastMath_Cos(pFort->heading);       // CALL 00444c83, raw ST0
    float fCompZ = (float)(dCos2 * self->localPos.z
                         + (long double)pFort->posZ
                         - (long double)fSin2 * self->localPos.x);
    // turret base angle T = -(placementAngle) - heading - def angleOffset at
    // 80-bit (00444c99 FCHS, 00444ca8/00444cba FSUB); sinT = cos(T - pi/2)
    // FSTP'd to a dword (00444d01), cosT = cos(T) stays RAW (00444d0e).
    long double dTurn = -(long double)self->placementAngle
                      - (long double)pFort->heading            // 00444c88 FLD, FCHS, FSUB
                      - (long double)pDef->angleOffset;        // 00444cba FSUB [ECX+0xdc]
    float fSinT = FastMath_Cos((float)(dTurn - dPiHalf));      // CALL 00444cdf, dword copy
    long double dCosT = (long double)FastMath_Cos((float)dTurn);         // CALL 00444d0e, raw ST0
    const uint8_t *pArch = (const uint8_t *)PROJ_ARCHETYPES   // globals.h: ProjArchetype * view
                         + (int32_t)pDef->projType228 * 0x9c;  // 00444d1d MOVSX + LEA/SHL *0x9c
    pOutWorldPos[0] = (float)(*(const float *)(pArch + 0x64) * dCosT
                            + (long double)*(const float *)(pArch + 0x6c) * (long double)fSinT
                            + (long double)fCompX);            // 00444d2f-00444d47
    pOutWorldPos[1] = (float)((long double)*(const float *)(pArch + 0x68)
                            + (long double)pFort->posY);       // 00444d5e-00444d69
    pOutWorldPos[2] = (float)((long double)*(const float *)(pArch + 0x64) * (long double)fSinT
                            + (long double)fCompZ
                            - *(const float *)(pArch + 0x6c) * dCosT); // 00444d86-00444d9e
    // 00444d84 TEST EBX,EBX tests the LEA address comp+0x48 itself (EBX =
    // LEA [ESI+0x48] at 00444c0b), never a field: it is zero only for
    // this == 0xffffffb8, so the branch runs for any real component (mirror the
    // test, do NOT dereference +0x48 here).
    uint8_t *pNode = (uint8_t *)self + 0x48;              // 00444c0b LEA EBX,[ESI + 0x48]
    if ((uintptr_t)pNode != 0)          // 00444d84 TEST EBX,EBX (integer compare: same
                                        // machine test, keeps -Waddress off)
    {
        CFortress_BuildRotationScaleMatrix(pFort);              // 00444dab ECX=fort, no stack args
        CModelInstance_GetSubNodeWorldPositionById(pNode, nSocket, pOutWorldPos); // 00444db7 MOV ECX,EBX
    }
}
RE_REPLACE_SIG(0x00444bf0, CFortressComponent_GetMuzzleWorldPosition, "component", "83ec10d905");

// 0x00444dd0: __thiscall(CFortressComponent *pComp), RET 4 (SELF-TESTED 400
// cases, s150). A destroyed component: remove EVERY matching entry from
// targetQueue[8] (+0x160) by shifting the higher entries down and clearing slot 7
// (the original re-tests the same index after a removal - 00444de6 JMP back),
// downgrade target(+0x410)/altTarget424(+0x424) type 1 -> 2 copying pComp
// localPos and repointing obj at pComp->fortress (+0x3f0), and clear
// autoTarget188 (+0x188) + i190 (+0x190) when they name pComp.
void __attribute__((thiscall)) CFortressComponent_NotifyComponentDestroyed(
    CFortressComponent *self, CFortressComponent *pComp)
{
    for (int32_t i = 0; i < 8; )                               // 00444dd8 loop head
    {
        if (self->targetQueue[i] == pComp)                     // 00444dde CMP
        {
            for (int32_t j = i; j < 7; ++j)                    // 00444df0-00444e04 shift-down
                self->targetQueue[j] = self->targetQueue[j + 1];
            self->targetQueue[7] = NULL;                       // 00444e06 MOV [EDI+0x17c],0
        }
        else
            ++i;                                               // 00444e0c INC (only on no-match)
    }
    if (self->target.type == 1 && (CFortressComponent *)self->target.obj == pComp)   // 00444e12-1d
    {
        self->target.type = 2;                                 // 00444e22
        self->target.pos = pComp->localPos;                    // 00444e28-39 3 dwords
        self->target.obj = pComp->fortress;                    // 00444e45 MOV EAX,[EAX+0x3f0]
    }
    if (self->altTarget424.type == 1 && (CFortressComponent *)self->altTarget424.obj == pComp) // 00444e58-63
    {
        self->altTarget424.type = 2;                           // 00444e68
        self->altTarget424.pos = pComp->localPos;              // 00444e6e-7f
        self->altTarget424.obj = pComp->fortress;              // 00444e85
    }
    if (self->autoTarget188 == pComp)                          // 00444e92-9a
    {
        self->autoTarget188 = NULL;                            // 00444e9c
        self->i190 = 0;                                        // 00444ea2 MOV [ESI+0x190],0
    }
}
RE_REPLACE_SIG(0x00444dd0, CFortressComponent_NotifyComponentDestroyed, "component", "538b5c2408");

// 0x00444eb0: __thiscall(CFortress *pFort), RET 4 (SELF-TESTED 400 cases, s150).
// A destroyed fortress: target(+0x410)/altTarget424(+0x424) type 2 (fortress-
// LOCAL pos) -> type 3 (world): rotate the local pos by the fortress heading
// into world space. Each branch reproduces the 00444230 x87 chain verified
// s149 (same compiled rotation): FIRST cos FSTP'd to a dword feeds the dword
// terms, the SECOND cos stays 80-bit for the z*sin term with a dword copy for
// the x*sin term; y = fort posY + local y. Then clear ownerFortress (+0x3f4)
// and the four fortress-attacker pointers at +0x400..+0x40c that name pFort.
void __attribute__((thiscall)) CFortressComponent_NotifyFortressDestroyed(
    CFortressComponent *self, CFortress *pFort)
{
    if (self->target.type == 2 && (CFortress *)self->target.obj == pFort)   // 00444eb8-cc
    {
        self->target.type = 3;                                  // 00444ed7
        float fHeading = pFort->heading;                        // 00444edd
        long double dCosH = (long double)FastMath_Cos(fHeading);          // 00444ee4 CALL 0x004ada30
        float fCos32 = (float)dCosH;                            // 00444eeb FSTP dword
        volatile float fSinArg = fHeading
            - (float)((long double)g_fPi_53bea0
                    * (long double)g_fHalf_53beac);        // 00444ef3-00444f07 FSTP float
        long double dSinH = (long double)FastMath_Cos(fSinArg);           // 00444f0e (ST0 unrounded)
        float fSin32 = (float)dSinH;                            // 00444f17 FST dword copy
        Vec3f p = self->target.pos;                             // reads precede the writes
        self->target.pos.x = (float)((long double)p.z * dSinH
                                   + (long double)p.x * (long double)fCos32
                                   + (long double)pFort->posX); // 00444f24-00444f49
        self->target.pos.y = (float)((long double)pFort->posY
                                   + (long double)p.y);         // 00444f3e-44
        self->target.pos.z = (float)((long double)p.z * (long double)fCos32
                                   - (long double)p.x * (long double)fSin32
                                   + (long double)pFort->posZ); // 00444f33-00444f61
    }
    if (self->altTarget424.type == 2 && (CFortress *)self->altTarget424.obj == pFort) // 00444f85-99
    {
        self->altTarget424.type = 3;                            // 00444fa0
        float fHeading = pFort->heading;                        // 00444fa6
        long double dCosH = (long double)FastMath_Cos(fHeading);          // 00444fad
        float fCos32 = (float)dCosH;                            // 00444fb4 FSTP dword
        volatile float fSinArg = fHeading
            - (float)((long double)g_fPi_53bea0
                    * (long double)g_fHalf_53beac);        // 00444fbc-00444fd0
        long double dSinH = (long double)FastMath_Cos(fSinArg);           // 00444fd7
        float fSin32 = (float)dSinH;                            // 00444fe0 FST dword copy
        Vec3f p = self->altTarget424.pos;
        self->altTarget424.pos.x = (float)((long double)p.z * dSinH
                                         + (long double)p.x * (long double)fCos32
                                         + (long double)pFort->posX); // 00444fed-00445012
        self->altTarget424.pos.y = (float)((long double)pFort->posY
                                         + (long double)p.y);   // 00445007-0d
        self->altTarget424.pos.z = (float)((long double)p.z * (long double)fCos32
                                         - (long double)p.x * (long double)fSin32
                                         + (long double)pFort->posZ); // 00444ffc-0044502a
    }
    if (self->ownerFortress == pFort)                           // 0044504e-56
        self->ownerFortress = NULL;                             // 00445056 MOV [ESI+0x3f4],0
    // 00445060-75: the four "attacker fortress" pointers at +0x400..+0x40c
    // (not named in component.h: pad_400 covers the range) clear on a match.
    CFortress **ppAttackers = (CFortress **)((uint8_t *)self + 0x400);
    for (int32_t i = 0; i < 4; ++i)
        if (ppAttackers[i] == pFort)
            ppAttackers[i] = NULL;                              // 0044506f MOV [EBP],0
}
RE_REPLACE_SIG(0x00444eb0, CFortressComponent_NotifyFortressDestroyed, "component", "83ec145356");

// 0x00445090: __thiscall(CProjectileOrEffect *pEnt), RET 4 (SELF-TESTED 300
// cases, s150). A destroyed entity (the repo "entity" == the projectile/effect
// object, cf. 0x00444300): target(+0x410)/altTarget424(+0x424) type 4 -> 3
// copying pEnt->pos (3 dwords at +0x16c, same source as CAttackTarget_
// OnEntityDestroyed 00444300 s149).
void __attribute__((thiscall)) CFortressComponent_NotifyEntityDestroyed(
    CFortressComponent *self, CProjectileOrEffect *pEnt)
{
    if (self->target.type == 4 && (CProjectileOrEffect *)self->target.obj == pEnt) // 0044509b-a6
    {
        self->target.type = 3;                                  // 004450b0
        self->target.pos = pEnt->pos;                           // 004450c0-cd 3 dwords
    }
    if (self->altTarget424.type == 4 && (CProjectileOrEffect *)self->altTarget424.obj == pEnt) // 004450d0-db
    {
        self->altTarget424.type = 3;                            // 004450e8
        self->altTarget424.pos = pEnt->pos;                     // 004450f8-00445105
    }
}
RE_REPLACE_SIG(0x00445090, CFortressComponent_NotifyEntityDestroyed, "component", "8b81100400");

// ============================================================================
// Milestone 128-fix-10 (2026-11-16): standalone rebuilds of the 14 unhooked
// behaviour tick handlers (LAB_ blocks inside the original M102 range; the VAs
// have no entry in functions.tsv, so check_hooks rule (a) forbids RE_REPLACE).
// The proxy build does not compile this block (the original code keeps running
// and the #else kTick enum still holds the VAs); in the standalone exe the
// kTick* macros above wire these bodies into the +0x1b4 table. Every body was
// read from a full asm.py dump this session (asm-read); float ops mirror the
// x87 chains (80-bit intermediates via long double, one FSTP dword rounding)
// and stack-slot re-reads / discarded call results are kept where the asm has
// them. Constants (Ghidra read_memory 0x0053bf40..0x0053bf9c, session 322 - the
// earlier 0.55/5.0 addresses were FOUR BYTES WRONG; the bytes at 0x0053bf74 are
// 0x00000000 = 0.0f and 0x0053bf78 = 0.55f, 0x0053bf88 = -2.0f and 0x0053bf8c = 5.0f):
//   0x0053bf50 = pi (0x40490fdb), 0x0053bf58 = 2.51f (bytes d7 a3 20 40 = 0x4020a3d7 =
//   0x1.4147aep+1, read again THIS session; the old note "0x1.20a3d7p+1" = 2.255f was the
//   raw 23-bit mantissa field pasted as a hex fraction - a one-nibble shift mistake),
//   0x0053bf5c = 0.5, 0x0053bf74 = 0.0, 0x0053bf78 = 0.55, 0x0053bf90 = 5.5,
//   0x0053bf88 = -2.0f, 0x0053bf8c = 5.0f, 0x0053bf94 = -1.0f (bytes 00 00 80 bf; read
//   again 2026-11-25: -8.0f = 00 00 00 c1 sits 12 bytes LATER at 0x0053bfa0, and
//   0x0053bfb0/0x0053bfb4 are 0.1f/0.2f - session 542's "-8.0f at 0x0053bf94" note was
//   itself 12 bytes the other way; it broke 0x00446c10's tail, reverted there).
//   0x0053bfbc = -4.0f (the 1/3.0f, 0x3eaaaaab, sits at 0x0053bfc8 - session 542 read
//   this line 12 bytes late, caught by the M142a diff_emulate sweep at 0x00448ef0).
// ============================================================================
// M142l-2 chunk 1: this block is NO LONGER #ifdef STRAT_STANDALONE - the 14 tick
// bodies below (written for M127/142a, swept by the M142a diff_emulate runs) are
// now RE_REPLACE_SIG-hooked (see the hook block after them), so the proxy build
// patches them over the 1998 LABs and lift_asm.py drops those blocks from the
// standalone exe (docs/lifted_code_audit.md section 5, "component.cpp" rows).
namespace {

// (M143u merge:) 0x0041fff0 Net_GetParam is called with THREE pushed args at several
// tick sites (ADD ESP,0xc); arg4 (float* for two-float kinds) stays a stale caller slot
// there - the original reads ITS frame slot, no invented local on our side. FIVE pushed
// args at the Perimeter tick (0x0044ba6c, ADD ESP,0x14). Both through the variadic
// Net_GetParam macro at the file top.

// 0x00446860 (616 B, __thiscall(Comp *self), plain RET): compass tick (the
// compass init stores kTickCompass; see Comp_InitBehavior_Compass's net setup).
// Gate: authority -> energy(0x558) -= d[6].f, go = (energy >= 0.0f) (FCOM
// 0x0053bf74 + TEST AH,1: < or unordered -> 0); non-authority -> Net_GetParam
// writes the net float into the scratch local. go == 0 (0x00446a91):
// authority zeroes energy, animChannel[d[7].i] = 1.0f, animChannel[3]/[4] = 0,
// behaviorTick[curSlot] = 0 (slot stops ticking). go != 0: two StepAnimChannel
// calls, then (authority only, 0x00446917) the atan2/cos block and a third
// StepAnimChannel. Both paths end at 0x00446acc with Net_SetParam(self,
// curSlot, go-dword raw 0/1).
// The atan2/cos block keeps the original's quirks: FastMath_Atan2(pf-posZ/posX
// diffs) is computed and DISCARDED (0x00446951 FSTP ST0); cos args are the
// constants 0.0f and -pi/2 (0x00446950 PUSH EBX; 0x0044696b FCHS), so local2
// and cos2 are tick-invariant. What the two kPi normalisation branches act on
// is the 80-bit heading ANGLE, not a cos result: the FXCH at 0044698c + FSTP
// at 0044698e store the second FastMath_Cos return into slot E-0x4 (x87expr
// THIS session: "0044698e slot[E-0x4] = ret_00446970") while the 80-bit angle
// d[1].f + heading stays in ST0 through 0x00446992 (TEST AH,0x41 = strictly
// >) and 0x004469b7 FCOMPP + 0x004469bb TEST AH,1 (< or NaN), where the
// subtracted term is pi * [0x0053bf88] and the bytes at 0x0053bf88 are
// 00 00 00 c0 = -2.0f THIS session (5.0f is at 0x0053bf8c): the second branch
// adds 2pi. Only fort->f244 uses ECX = fort (0x004469d5); the +0x23c/+0x240
// velocity updates go through EDI = pf (0x004469f2/0x00446a0f, x87expr
// "[EDI + 0x23c]:float = (((([EAX + 0xc] * slot[E-0x8]) * ang) * [EAX]) +
// [EDI + 0x23c])" and the 0x240 twin). CFortress_GetHorizontalDistanceTo
// (fort, pf) is called with its result discarded (0x00446a2f FSTP ST0). The
// self-copy dword writes 0x00446a31..0x00446a61 are no-ops (forced reloads)
// and not rebuilt.
void __thiscall Comp_TickBehavior_Compass(Comp *self)
{
    volatile uint32_t flag;   // scratch dword local: slot E-0x10, raw 0/1 bit
                              // pattern or the net float (004468b9 CMP, 00446acc
                              // MOV EAX before Net_SetParam; never a float operand)
    if (self->isAuthority != 0) {
        self->energy -= self->slotData[6].f;      // 0x00446878 FLD; FSUB d[6]; FSTP energy
        flag = (self->energy >= 0.0f) ? 1u : 0u;   // 0x00446881 FCOM 0x0053bf74 (= 0.0f,
                                                  // bytes read again THIS session)
    } else {
        Net_GetParam(self, self->curSlot, (float *)&flag);  // 0x004468b1, 3 pushes
    }
    if (flag == 0) {
        if (self->isAuthority != 0)
            self->energy = 0.0f;                          // 0x00446a99 MOV [ESI+0x558],EBX
        self->animChannel[self->slotData[7].i] = 1.0f;    // 0x00446ab3 store 0x3f800000
        self->animChannel[3] = 0.0f;                      // +0xe8 = 0
        self->animChannel[4] = 0.0f;                      // +0xec = 0
        self->behaviorTick[self->curSlot] = 0;            // 0x00446ac5
    } else {
        float scale = ModelScale(self);   // 0x004468cb/d4: the PUSH 0x1 at 004468c9 shifts
                                          // ESP by 4, so MOV [ESP+0x14] writes slot E-0xc;
                                          // 004468f4 LEA EDX,[ESP+0x10] (same slot E-0xc)
                                          // passes &scale, NOT (float *)&flag, as pVel
        BehaviorWord *d = self->slotData;
        int ch = d[7].i;                                  // 0x004468d8 [dword d+0x1c]
        Comp_StepAnimChannel(self, &self->animChannel[ch], ch, 0.0f, d[9].f,
                             (float *)&d[8], 1u);   // pVel = slotData + 0x20
        d = self->slotData;                               // 0x004468ce reload
        Comp_StepAnimChannel(self, &self->animChannel[3], 3, 0.0f, 1.0f,
                             &scale, 1u);                 // 0x004468f4/090c pVel = slot E-0xc
        if (self->isAuthority != 0) {
            CFortress *fort = self->fortress;             // 0x0044691d
            CFortress *pf = fort->primaryFortress;        // 0x00446924 EDI
            (void)FastMath_Atan2(pf->posX - fort->posX,
                                 pf->posZ - fort->posZ);  // 0x0044694b; result discarded.
                              // Push order (00446944 stores the posZ DIFF first = rightmost
                              // cdecl arg, 00446948 the posX diff second): Atan2(x, z) -
                              // my earlier (z, x) was swapped (diff_emulate run 85/106/...
                              // recorded the two sides' arg pairs reversed)
            float local2 = FastMath_Cos(0.0f);            // 0x00446966 FSTP slot E-0x8
            float cos2 = FastMath_Cos(-(float)(kPi * 0.5f)); // 0x00446970; FSTP slot E-0x4
            d = self->slotData;                           // 0x0044697b
            // ang80: 00446981 FLD [ECX+0x20c]; FCHS; FSUBR [EDX+0x4] -> d[1].f + heading,
            // kept 80-bit in ST0 (the cos2 FSTP above popped the other stack level).
            long double ang80 = (long double)d[1].f - -(long double)fort->heading;
            if (ang80 > (long double)kPi)                 // 0x0044699b TEST AH,0x41: >
                ang80 -= (long double)kPi + (long double)kPi;   // 004469a5 FADD ST0,ST0; FSUBP
            if (!(ang80 >= -(long double)kPi))            // 0x004469be TEST AH,1 after FCOMPP
                ang80 -= (long double)kPi * -2.0L;        // 004469c6 FMUL [0x0053bf88] = -2.0f
            fort->f244 = (float)((long double)fort->f244 -
                                 (long double)d[2].f * ang80);  // 0x004469d5 [ECX+0x244]
            d = self->slotData;                           // 0x004469e1
            pf->velX23c = (float)((long double)pf->velX23c +
                                  (((long double)d[3].f * (long double)local2 *
                                    ang80) * (long double)d[0].f)); // 0x004469f2 [EDI+0x23c]
            d = self->slotData;                           // 0x004469fe
            pf->velZ240 = (float)((long double)pf->velZ240 -
                                  (((long double)d[3].f * (long double)cos2 *
                                    ang80) * (long double)d[0].f)); // 0x00446a0f [EDI+0x240]
            (void)CFortress_GetHorizontalDistanceTo(fort, pf); // 0x00446a23, discarded
            scale = ModelScale(self);                     // 0x00446a71/86 reload slot E-0xc
            Comp_StepAnimChannel(self, &self->animChannel[4], 4, 0.0f, 1.0f, &scale, 0u);
        }
    }
    Net_SetParam(self, self->curSlot, (int)flag);       // 0x00446ad9 pushes the raw dword
}

// FLD x; FADD [slot]; FSTP [slot] on a uint32_t-typed struct slot (field2d4..):
// memcpy in/out, one float rounding of the 80-bit sum.
void FAddToU32(uint32_t *slot, float add)
{
    float cur;
    memcpy(&cur, slot, 4);
    cur = (float)((long double)cur + (long double)add);
    memcpy(slot, &cur, 4);
}

// 0x0044c5e0 (332 B, 0x0044c5e0..0x0044c72b RET, __thiscall(Comp *self)): the
// cyclic behaviour tick. Gate: authority -> go = (energy(0x558) >= d[0].f)
// (0x0044c5fc FCOMP + TEST AH,1: < or NaN -> 0), gate = the dword at
// [fortress+0x2cc] (byte2cc+pad, 0x0044c61b); non-authority -> Net_GetParam
// with FOUR pushes (0x0044c639, &go then &gate). go==0 or gate==0:
// animChannel[d[1].i] = raw dword d[4].u (0x0044c706 MOV dword - not a float
// conversion). Else: the authority first runs energy -= d[0].f and the switch at
// 0x0044c677 (d[6].i: 0 -> field2dc, 1 -> field2d4, 2 -> field2d8 all get
// += abilityDrain 0x57c; other -> nothing); the non-authority JZs at 0044c661
// straight onto the same label, so EITHER way the gate/go block then calls
// StepAnimChannel(self, &animChannel[d[1].i], d[1].i, d[2].f, d[3].f, &d[5], 1)
// (0x0044c6f3). (A991o: the src used to step only when isAuthority != 0.)
// Both paths end at 0x0044c70d: Net_SetParam(self, curSlot, go, gate) as raw
// dwords.
void __thiscall Comp_TickBehavior_Cyclic(Comp *self)
{
    uint32_t go, gate;
    if (self->isAuthority != 0) {
        go = (self->energy >= self->slotData[0].f) ? 1u : 0u;   // 0x0044c5fc
        memcpy(&gate, (const uint8_t *)&self->fortress->byte2cc, 4);
    } else {
        Net_GetParam(self, self->curSlot, (float *)&go, (float *)&gate); // 0x0044c639
    }
    if (gate != 0 && go != 0) {
        // A991o (verified this session, sed 98557-98660 decomp/strat_all.asm):
        // 0044c659 MOV EAX,[ESI+0x624]; TEST; 0044c661 JZ 0x0044c6d1 - the NON-
        // authority path skips ONLY the energy/switch block (0044c663-0044c6cb)
        // and lands on the same StepAnimChannel at 0044c6d1/0044c6f3. The old
        // src stepped the channel only when isAuthority != 0.
        if (self->isAuthority != 0) {
            BehaviorWord *d = self->slotData;
            self->energy -= d[0].f;                             // 0x0044c669 FSTP [ESI+0x558]
            CFortress *fort = self->fortress;
            switch (d[6].i) {                                   // 0x0044c677 SUB/DEC/DEC
                case 0: FAddToU32(&fort->field2dc, self->abilityDrain); break; // 0x0044c6c5
                case 1: FAddToU32(&fort->field2d4, self->abilityDrain); break; // 0x0044c6ab
                case 2: FAddToU32(&fort->field2d8, self->abilityDrain); break; // 0x0044c691
                default: break;
            }
        }
        BehaviorWord *d = self->slotData;                       // 0x0044c6d1
        int idx = d[1].i;                                       // 0x0044c6d9 [EAX+0x4]
        Comp_StepAnimChannel(self, &self->animChannel[idx], idx,
                             d[2].f, d[3].f, (float *)&d[5], 1u); // 0x0044c6f3 CALL 0x0044dd80
    } else {
        BehaviorWord *d = self->slotData;
        memcpy(&self->animChannel[d[1].i], &d[4].u, 4);          // 0x0044c706 raw copy
    }
    Net_SetParam(self, self->curSlot, (int)go, (int)gate);       // 0x0044c71f
}

// 0x0044aaf0 (288 B, 0x0044aaf0..0x0044abb0 RET, __thiscall(Comp *self)): the
// three-axis animation tick (init 0x0044aa40: d[0..3]=params, d[4..6]=channel
// bytes from 0x00548388). Scratch float v = sensor value (authority,
// EvaluateSensor(self, d[4].i), 0x0044ab0a) or the net float (Net_GetParam
// with THREE pushes, 0x0044ab33). Non-authority only: d[6].i < 0 jumps
// straight to RET (0x0044ab20 JL), skipping everything. If FpuEq(v, 1.0f) - EQUAL or
// NaN (0x0053bff8 = 0x3f800000 per Ghidra byte read session 322 and re-read
// 2026-11-23; 0x0044ab47 TEST AH,0x40 = C3, 0x0044ab4a JZ 0x0044ab6f skips the trigger
// block when C3 CLEAR, so the block runs only on equal-or-unordered - F9d/A991l
// finding, session 542) - call
// CFortressComponent_ExecuteTriggerAction(self, d[5].i) (0x0044ab58, RET 4)
// and clear d[0].u when d[4].i == 12 (0x0044ab63). Then d[4].i == 11:
// d[0].f -= 1.0f (0x0044ab8c FSUB [0x0053bff8] = 1.0f); d[4].i == 12:
// d[0].f -= -1.0f (0x0053c004,
// 0x0044ab82; Ghidra read_memory 0x0053c000 this session: 0053c000 = 0.0f,
// 0053c004 = -1.0f). Always (unless the early RET): Net_SetParam(self,
// curSlot, (double)v) - FSTP qword at 0x0044aba1 pushes the 8-byte double.
void __thiscall Comp_TickBehavior_ThreeAxis(Comp *self)
{
    float v;
    BehaviorWord *d = self->slotData;
    if (self->isAuthority != 0) {
        v = Comp_EvaluateSensor(self, d[4].i);   // 0x0044ab0a; FSTP dword rounds
    } else {
        if (d[6].i < 0)                          // 0x0044ab1e TEST / 0x0044ab20 JL
            return;
        Net_GetParam(self, self->curSlot, &v);  // 0x0044ab33 (3 pushes, ADD 0xc)
    }
    if (FpuEq(v, 1.0f)) {                        // 0x0044ab3f FCOMP [0x0053bff8] = 1.0f;
                                                 // 0044ab47 TEST AH,0x40 (C3) + JZ skip:
                                                 // trigger runs on equal-OR-NaN (A991l)
        d = self->slotData;
        CFortressComponent_ExecuteTriggerAction(self, d[5].i);  // 0x0044ab58
        d = self->slotData;                      // 0x0044ab5d
        if (d[4].i == 12)
            d[0].u = 0;                          // 0x0044ab69
    }
    d = self->slotData;                          // 0x0044ab6f
    if (d[4].i == 11)
        d[0].f = d[0].f - 1.0f;                  // 0x0044ab8c FSUB [0x0053bff8] = 1.0f
    else if (d[4].i == 12)
        d[0].f = d[0].f - (-1.0f);               // 0x0044ab82 FSUB [0x0053c004] = -1.0f
    Net_SetParam(self, self->curSlot, (double)v); // 0x0044ab94-0x0044abab
}

// 0x0044a540 (300 B, 0x0044a540..0x0044a669 RET, __thiscall(Comp *self)): the
// dual-sensor animation tick (init 0x0044a670: d[0] channel, d[1] scale,
// d[2]/d[3] lo/hi, d[4] wrap, d[5]/d[6] sensor ids, d[7]/d[8] preset values,
// d[9] mode). v,w = (authority: EvaluateSensor(d[5].i) and 0.0f; else
// Net_GetParam 4 pushes). t = raw copy of v (0x0044a593-97), then t = prod.
// v > 0.0f (FCOMP 0x0053c000, TEST AH,0x41: only ordered-greater falls
// through): prod = d[1].f * v rounded to a dword once; t = same dword
// (0x0044a5af/0x0044a5b3 FST+FSTP of one ST0); StepAnimChannel(self,
// &anim[d[0].i], d[0].i, d[2].f, d[3].f, &t, d[4].i); then compare t with prod
// (the callee may negate t) and if !FpuEq(t, prod) negate d[1].f (0x0044a5e9-0x0044a5f4).
// else d[9].i != 0: nothing (0x0044a5fe JNZ); else (authority:
// w = EvaluateSensor(d[6].i)) and animChannel[d[0].i] = raw dword d[8].u when
// FpuEq(w, 1.0f) ([0x0053bff8] = 1.0f, equal-or-NaN, 0x0044a61d-0x0044a637) else d[7].u. Both
// paths: Net_SetParam(self, curSlot, (double)v, (double)w) (0x0044a64b/0x0044a655
// FSTP qword x2).
void __thiscall Comp_TickBehavior_DualSensor(Comp *self)
{
    float v, w;
    if (self->isAuthority != 0) {
        v = Comp_EvaluateSensor(self, self->slotData[5].i);  // 0x0044a55c FSTP dword
        w = 0.0f;                                            // 0x0044a565 raw 0
    } else {
        Net_GetParam(self, self->curSlot, &v, &w);           // 0x0044a581, 4 pushes
    }
    float t = v;                                   // 0x0044a593-97 MOV dword copy
    BehaviorWord *d = self->slotData;              // 0x0044a5a0
    if (v > 0.0f) {                                // 0x0044a58d FCOMP 0x0053c000
        // 140k-fix-2 (asm re-read 2026-11-21; slots measured M137c): 0x0044a5af FST and
        // 0x0044a5b3 FSTP store the SAME product, into slots E-0x4 (prod) and E-0x8 (t);
        // the velocity pointer is LEA [ESP+0x10] AFTER one PUSH (0x0044a5bd, slot E-0x8)
        // = &t, not &prod; after the call 0044a5da FLD slot E-0x8 (t, as the callee left
        // it) and 0044a5de FCOMP slot E-0x4 (prod).
        // So d[1] flips only when StepAnimChannel changed the velocity (wrap mode
        // 2). The old body passed &prod and compared the sensor value v, so d[1]
        // flipped almost every tick and the channel ran back and forth
        // (single:6:0 standalone A/V divergence, unit models 3a/3ii).
        float prod = (float)((long double)d[1].f * (long double)v); // FST/FSTP same ST0
        t = prod;                                  // 0x0044a5b3 FSTP [ESP+0xc]
        int c = d[0].i;
        Comp_StepAnimChannel(self, &self->animChannel[c], c, d[2].f, d[3].f,
                             &t, (uint32_t)d[4].i);
        d = self->slotData;                        // 0x0044a5e9
        if (!FpuEq(t, prod))                       // 0x0044a5da FLD t, FCOMP prod, AH,0x40
            d[1].f = -d[1].f;                      // 0x0044a5ef-0x0044a5f4 FCHS/FSTP
    } else if (d[9].i == 0) {                      // 0x0044a5f9-0x0044a5fe
        if (self->isAuthority != 0)
            w = Comp_EvaluateSensor(self, d[6].i); // 0x0044a610
        d = self->slotData;                        // 0x0044a628
        // 140k-fix-2: TEST AH,0x40 / JZ 0x0044a637 jumps to MOV EDX,[EAX+0x1c] (d[7])
        // when C3 is CLEAR = not equal; equal-or-NaN falls through to [EAX+0x20] (d[8]).
        // The old body had the two swapped (1.0 instead of 0 in model channel 2 of the
        // 3ii unit in single:6:0, hiding a mesh group in strat_re.exe only).
        uint32_t val = FpuEq(w, 1.0f) ? d[8].u : d[7].u;  // 0x0044a61d [0x0053bff8] = 1.0f
        memcpy(&self->animChannel[d[0].i], &val, 4); // 0x0044a63a raw MOV dword
    }
    Net_SetParam(self, self->curSlot, (double)v, (double)w); // 0x0044a641-0x0044a65d
}

// 0x00449900 (472 B, 0x00449900..0x00449ad7 RET, __thiscall(Comp *self)): the
// actuator behaviour tick. flag = (energy >= d[0].f) on authority (0x0044991b
// FCOMP + TEST AH,1) else Net_GetParam (0x00449941, 3 pushes). Switch on
// d[3].i (0x00449952 SUB/DEC): 0 and 1 handled, default jumps to the net
// store. d[3]==0: fort->flags2e0 |= 0x10 (0x00449a3a); flag==0 -> animChannel
// [d[1].i]=0, energy=0, behaviorTick[curSlot]=0 and stateFlags |= 1 (0x00449ab1);
// flag!=0 -> authority: energy -= d[0].f, then StepAnimChannel(self,
// &anim[d[1].i], d[1].i, 0.0f, 1.0f, (float*)&d[2], 1). d[3]==1: fort->flags2e0
// |= 4; flag!=0 -> authority energy -= d[0].f then animChannel[d[1].i],
// animChannel[1] (+0xe0) and d[5] all = 1.0f raw (0x004499a0-0x004499bb);
// flag==0 -> when !FpuEq(d[5].f, 0.0f) (0x004499cc FCOMP 0x0053bf74 = 0.0f - bytes
// 00 00 00 00 read AGAIN THIS session, the 0.55f is at 0x0053bf78; TEST AH,0x40 = C3)
// StepAnimChannel(self, &d[5].f, 1, 0.0f, 1.0f, (float*)&d[4], 0) then
// energy=0 and anim[d[1].i]=0 (no stateFlags set, 0x00449a07 JNE-jumps it);
// else anim[d[1].i]=0, energy=0, behaviorTick=0, stateFlags |= 1. Always
// (all paths): Net_SetParam(self, curSlot, flag raw dword) at 0x00449abf.
void __thiscall Comp_TickBehavior_Actuator(Comp *self)
{
    uint32_t flag;
    if (self->isAuthority != 0)
        flag = (self->energy >= self->slotData[0].f) ? 1u : 0u; // 0x0044991b
    else
        Net_GetParam(self, self->curSlot, (float *)&flag);     // 0x00449941
    BehaviorWord *d = self->slotData;                           // 0x00449949
    if (d[3].i == 0) {
        self->fortress->flags2e0 |= 0x10u;                      // 0x00449a34-0x00449a3d
        if (flag == 0) {
            d = self->slotData;                                 // 0x00449a8e
            self->animChannel[d[1].i] = 0.0f;
            self->energy = 0.0f;
            self->behaviorTick[self->curSlot] = 0;
            self->stateFlags |= 1u;                             // 0x00449ab1
        } else {
            if (self->isAuthority != 0)
                self->energy -= self->slotData[0].f;            // 0x00449a59-0x00449a61
            d = self->slotData;                                 // 0x00449a67
            int c = d[1].i;
            Comp_StepAnimChannel(self, &self->animChannel[c], c, 0.0f, 1.0f,
                                 (float *)&d[2], 1u);
        }
    } else if (d[3].i == 1) {
        self->fortress->flags2e0 |= 4u;                         // 0x00449967-0x00449970
        if (flag == 0) {
            d = self->slotData;                                 // 0x004499c3
            if (!FpuEq(d[5].f, 0.0f)) {                         // 0x004499c9 FLD d[5].f;
                                                                  // 0x004499cc FCOMP [0x0053bf74]
                Comp_StepAnimChannel(self, &d[5].f, 1, 0.0f, 1.0f,
                                     (float *)&d[4], 0u);       // 0x004499ec
                d = self->slotData;                             // 0x004499f1
                self->energy = 0.0f;                            // 0x004499f7
                self->animChannel[d[1].i] = 0.0f;               // 0x00449a00
            } else {
                self->animChannel[d[1].i] = 0.0f;               // 0x00449a0f
                self->energy = 0.0f;                            // 0x00449a1c
                self->behaviorTick[self->curSlot] = 0;          // 0x00449a22
                self->stateFlags |= 1u;
            }
        } else {
            if (self->isAuthority != 0)
                self->energy -= self->slotData[0].f;            // 0x0044998c-0x00449994
            d = self->slotData;                                 // 0x0044999a
            self->animChannel[d[1].i] = 1.0f;                   // raw 0x3f800000 stores
            self->animChannel[1] = 1.0f;                        // +0xe0
            d[5].u = 0x3f800000u;                               // 0x004499bb
        }
    }
    Net_SetParam(self, self->curSlot, (int)flag);               // 0x00449abf-0x00449ad1
}

// 0x0044d080 (568 B, 0x0044d080..0x0044d2b9 RET, __thiscall(Comp *self)): the
// dual-sequence behaviour tick (init 0x0044d2c0). Authority:
// go = (energy >= d[0].f) (0x0044d0a0); u (0x0044d0b6): !FpuEq(d[12].f, 0.0f)
// (0044d0c4 JZ stores 1 when C3 CLEAR, A991q) -> 1; else scriptAccelCmd2b4 bit
// 4 clear -> 0 (0x0044d0cc); else u = (energy >= unk554) ORDERED ? 1 : 0
// (FCOMP 0x554 + TEST AH,1, JZ 0x0044d0e6 stores 1, 0x0044d0db).
// go -> FAddToU32(fort brakeThrustBits2c0, abilityDrain) (0x0044d104).
// Non-authority: Net_GetParam 4 pushes (&go 3rd, &u 4th - 0044d11e/122 load
// the u cell [ESP+0x4] and go cell [ESP+0x8], the u cell is pushed first,
// A991q). If the dword at
// comp+0x440 (pad_440) is nonzero everything between is skipped (0x0044d132-3a).
// u&&go authority extra: when g_TickInFrame == 0 a cue 0x6a at the fortress
// x/z with y = g_DefaultWeatherCamY_589a84 (0x0044d162-0x0044d190); d[12] =
// 1.0f; fort->field178[5] = 10 (0x0044d1a8, +0x18c); energy -= d[0].f with FST
// then energy = 0 iff !(energy >= 0.0f) (0x0044d1c0-0x0044d1d3). Both sides
// then (0x0044d1dd): StepAnimChannel(self, &anim[d[1].i], d[1].i, d[3].f,
// d[4].f, (float*)&d[2], 1); if d[6].i != -1: float compare d[8] vs d[9]
// (0044d228 FCOMP, TEST AH,0x40, A991q): EQUAL-or-NaN (C3 set) ->
// anim[d[6].i] = raw d[8] (0x0044d233-36); unequal ordered (C3 clear, JZ
// 0x0044d23f) ->
// StepAnimChannel(self, &anim[d[6].i], d[6].i, d[8], d[9], (float*)&d[11],
// d[7].u) (0x0044d25c). u&&go false: d[12].u = 0; anim[d[1].i] = raw d[5];
// d[6].i != -1 -> anim[d[6].i] = raw d[10] (0x0044d263-0x0044d294). Always:
// Net_SetParam(self, curSlot, go, u) raw dwords (0x0044d2a9-ab, A991q).
void __thiscall Comp_TickBehavior_DualSequence(Comp *self)
{
    uint32_t u, go;
    if (self->isAuthority != 0) {
        BehaviorWord *d = self->slotData;                        // 0x0044d094
        go = (self->energy >= d[0].f) ? 1u : 0u;                 // 0x0044d0a0
        // A991q (verified this session, sed 99355-99521 decomp/strat_all.asm):
        // 0044d0b9 FCOMP dword [0x0053c000]; 0044d0c1 TEST AH,0x40 (C3 =
        // equal-or-NaN); 0044d0c4 JZ 0x0044d0f2 stores u=1 when C3 is CLEAR ->
        // u = 1 when d[12].f != 0.0f ORDERED; only equal-or-NaN falls to the
        // scriptAccelCmd gate. 0044d0db FCOMP [ESI+0x554]; TEST AH,0x1;
        // 0044d0e6 JZ 0x0044d0f2 stores 1 when C0 is CLEAR (energy >= unk554
        // ordered); energy < unk554 or NaN falls to 0044d0e8 storing 0.
        if (!FpuEq(d[12].f, 0.0f))                               // 0x0044d0b9 + JZ 0x0044d0c4
            u = 1u;
        else if ((self->fortress->scriptAccelCmd2b4 & 4) == 0)   // 0x0044d0cc JZ -> u=0
            u = 0u;
        else
            u = (self->energy >= self->unk554) ? 1u : 0u;        // 0x0044d0db + JZ 0x0044d0e6
        if (go != 0)
            FAddToU32(&self->fortress->brakeThrustBits2c0, self->abilityDrain); // 0x0044d104
    } else {
        // A991q (slots measured M137c): 0044d11e LEA ECX = slot E-0x10 (the u cell;
        // the authority path stores u there at 0044d0e8/0044d0f2) and 0044d122 LEA EDX
        // = slot E-0xc (the go cell; stored at 0044d0b2), then 0044d126/27 PUSH ECX FIRST
        // -> Net_GetParam(self, curSlot, &go, &u). The old src had (&u, &go).
        Net_GetParam(self, self->curSlot, (float *)&go, (float *)&u); // 0x0044d126-0x0044d12a
    }
    uint32_t f440;
    memcpy(&f440, self->pad_440, 4);                             // 0x0044d132
    if (f440 == 0) {
        if (u != 0 && go != 0) {
            if (self->isAuthority != 0) {
                if (g_TickInFrame == 0) {                        // 0x0044d162
                    CFortress *fort = self->fortress;
                    SoundSetChannelPos(g_SoundMgr_5b78c8, 0x6a, fort->posX,
                                       g_DefaultWeatherCamY_589a84, fort->posZ, 0);
                }
                BehaviorWord *d = self->slotData;                // 0x0044d195
                d[12].u = 0x3f800000u;                           // 1.0f raw
                self->fortress->field178[5] = 10u;               // 0x0044d1a8 (+0x18c)
                self->energy -= self->slotData[0].f;             // 0x0044d1be FST
                if (!(self->energy >= 0.0f))                     // 0x0044d1c6 FCOMP 0.0
                    self->energy = 0.0f;                         // 0x0044d1d3
            }
            BehaviorWord *d = self->slotData;                    // 0x0044d1dd
            int c = d[1].i;
            Comp_StepAnimChannel(self, &self->animChannel[c], c,
                                 d[3].f, d[4].f, (float *)&d[2], 1u);
            d = self->slotData;                                  // 0x0044d204
            int s6 = d[6].i;
            if (s6 != -1) {
                uint32_t r8 = d[8].u, r9 = d[9].u;               // 0x0044d219/0x0044d21d
                float f8, f9;
                memcpy(&f8, &r8, 4);
                memcpy(&f9, &r9, 4);
                // A991q (measured M137c): 0044d220 FLD slot E-0x4 (d[8]), 0044d228
                // FCOMP slot E-0x8 (d[9]); 0044d22e TEST AH,0x40 (C3 = equal-or-NaN);
                // 0044d231 JZ 0x0044d23f takes the StepAnimChannel path when C3
                // is CLEAR, so the raw dword copy at 0044d233-36 runs on
                // EQUAL-or-NaN. The old src had the tests reversed.
                if (FpuEq(f8, f9))                               // 0x0044d22e TEST AH,0x40
                    memcpy(&self->animChannel[s6], &r8, 4);      // 0x0044d236 raw
                else
                    Comp_StepAnimChannel(self, &self->animChannel[s6], s6,
                                         f8, f9, (float *)&d[11], d[7].u);
            }
        } else {
            BehaviorWord *d = self->slotData;                    // 0x0044d263
            d[12].u = 0;                                         // 0x0044d269
            memcpy(&self->animChannel[d[1].i], &d[5].u, 4);      // 0x0044d27c raw
            if (d[6].i != -1)
                memcpy(&self->animChannel[d[6].i], &d[10].u, 4); // 0x0044d291-0x0044d294 raw
        }
    }
    // A991q: 0044d29b MOV ECX,[ESP+0x4] (u cell), PUSH ECX FIRST at 0044d2a9
    // (rightmost), then EDX = [ESP+0x8] (go cell) -> Net_SetParam(self,
    // curSlot, go, u). The old src sent (u, go).
    Net_SetParam(self, self->curSlot, (int)go, (int)u);          // 0x0044d29b-0x0044d2b2
}

// 0x0043cbb0 CFortress_RaiseAlertTimerByIndex (rebuilt in fortress.cpp, thiscall,
// RET 0x4; st_fortress.cpp:2295).
#define Fort_RaiseAlertTimerByIndex \
    RE_FUNC(void(__thiscall *)(CFortress *, int32_t), 0x0043cbb0)

// 0x0044dac0 (486 B, 0x0044dac0..0x0044dc86 RET, __thiscall(Comp *self)): the
// proximity-trigger behaviour tick. Early exits: g_pGameModeState_5b78d0 set
// with byte +0x16 == 0 (0x0044dad6-0x0044dadd), g_bSkipTerrainRender_5b7888
// != 0 (0x0044dae3), or the countdown: d[3].i > 0 -> --d[3] and RET (0x0044daf9);
// else d[3].i = d[2].i raw dword (0x0044db0c), and stop unless
// (energy >= unk554) ordered (0x0044db0f FCOMP + TEST AH,1 JNZ) and
// stateFlags bit 1 (0x0044db26).
// Scan A (0x0044db3f): when NOT (fort field1d4c raw float bits > d[0].f)
// ORDERED (<= or NaN; 0044db4a TEST AH,0x41 + JZ, A991s), walk the
// fortress target list i < targetFortCount1d38: pointer array at +0x1c38,
// distance floats parallel at +0x1c58 (0x0044db59 LEA 0x1c58, [ECX-0x20]);
// skip NULL entries and entries whose flags2e0 has bit1 set and bit2 clear
// unless the owner fort flags2e0 bit 0x80000 is set (byte +0x2e2 test
// 0x0044db66); trig when dists[i] <= d[0].f OR unordered (0044db84 TEST
// AH,0x41 + 0044db87 JNZ, A991s - the old "dists[i] > d[0].f" was inverse).
// Scan B (only when no trig, 0x0044dba7): walk the active projectile list
// g_pObjListA_5acc40 (next at +0x0); entries whose def (+0x144) byte +0x2 is
// 5 or 0xc; Player_ArePlayersEnemies(ent byte +0x10c, comp byte +0x3f9); then
// distSq = dx*dxf + dz*dz (x87expr THIS session: "slot[E-0x4] = ([ESI+0x16c] -
// [EAX+0x1fc])" then compare "((dx-expr * slot[E-0x4]) + (dz-expr * dz-expr))"):
// dx = ent+0x16c - fort posX enters as raw 80-bit times its FST-rounded dword
// copy dxf (0x0044dbff FST [ESP+0x14] stores the dword but keeps ST0; the
// milestone line's "dzf"/"[ESP+0x18]" naming was a slip - the bytes d9542414
// store DX's copy), while BOTH dz factors stay unrounded 80-bit (0x0044dc0d
// FMUL ST2); trig when
// !(distSq >= d[1].f)
// (0x0044dc11 FCOMP + TEST AH,1 JNZ - unordered triggers too).
// On trig (0x0044dc35): RaiseAlertTimerByIndex(fort, 4), then re-arm slot 7:
// curSlot = 7, slotData = self + 0x398 (0x0044dc48-0x0044dc58) and call the
// fire-handler table 0x00546a88[def->fireFnIndex](self, def->fireFnArg,
// def->fireData214, 0) (0x0044dc5e-0x0044dc78).
void __thiscall Comp_TickBehavior_Proximity(Comp *self)
{
    uint32_t trig = 0;                                       // 0x0044dad2 [ESP+0x10]
    if (g_pGameModeState_5b78d0 != NULL && g_pGameModeState_5b78d0[0x16] == 0)
        return;
    if (g_bSkipTerrainRender_5b7888 != 0)
        return;
    BehaviorWord *d = self->slotData;                        // 0x0044daf0
    if (d[3].i > 0) {
        d[3].i = d[3].i - 1;                                 // 0x0044dafd-0x0044dafe
        return;                                              // 0x0044db01-0x0044db08
    }
    d[3].i = d[2].i;                                         // 0x0044db09-0c dword copy
    if (!(self->energy >= self->unk554))                     // 0x0044db0f-0x0044db20
        return;
    if ((self->stateFlags & 1u) == 0)                        // 0x0044db26
        return;
    CFortress *fort = self->fortress;                        // 0x0044db33
    float lim0;
    memcpy(&lim0, &d[0].u, 4);
    float acc;
    memcpy(&acc, &fort->field1d4c, 4);
    // A991s (verified this session, sed 100118-100172 decomp/strat_all.asm):
    // 0044db45 FCOMP dword [EBP] (lim0 = d[0].f), 0044db4a TEST AH,0x41,
    // 0044db4d JZ 0x0044db9b: an ORDERED acc > lim0 SKIPS the walk entirely;
    // the walk runs when acc <= lim0 OR unordered.
    if (!(acc > lim0)) {                                     // 0x0044db45-0x0044db4d
        int n = fort->targetFortCount1d38;                   // 0x0044db4f
        if (n > 0) {
            const CFortress *const *tgts = &fort->primaryFortress;   // 0x0044db59 LEA 0x1c58 - 0x20
            const float *dists = (const float *)((const uint8_t *)fort + 0x1c58);
            for (int i = 0; i < n; ++i) {                    // 0x0044db5f loop
                const CFortress *t = tgts[i];
                bool scan = false;
                if (t != NULL) {
                    if ((fort->flags2e0 & 0x80000u) != 0)
                        scan = true;                         // 0x0044db66 JNZ -> check
                    else {
                        uint32_t tf = t->flags2e0;
                        scan = (tf & 1u) == 0 || (tf & 2u) != 0; // 0x0044db75/0x0044db79
                    }
                }
                // A991s: 0044db7d FLD [ECX] (dists[i]), 0044db7f FCOMP [EBP],
                // 0x0044db84 TEST AH,0x41 + 0x0044db87 JNZ 0x0044db93: trig is
                // set when C3 OR C0 is set, i.e. dists[i] <= lim0 OR unordered;
                // an ORDERED dists[i] > lim0 only advances the loop.
                if (scan && !(dists[i] > lim0)) { trig = 1u; break; }  // 0x0044db7d-0x0044db93
            }
        }
    }
    if (trig == 0) {                                         // 0x0044dba1 JNZ -> fire
        CProjectileOrEffect *ent = g_pObjListA_5acc40;       // 0x0044dba7
        while (ent != NULL) {
            uint8_t *eb = (uint8_t *)ent;
            void *ed = *(void **)(eb + 0x144);               // def ptr (st_fortress 2113)
            uint8_t dt = *(uint8_t *)((uint8_t *)ed + 0x2);
            if (dt == 5 || dt == 0xc) {
                if (Player_ArePlayersEnemies(eb[0x10c],
                                             ((const uint8_t *)self)[0x3f9]) != 0) {
                    long double dx = (long double)*(const float *)(eb + 0x16c)
                                   - (long double)fort->posX;
                    long double dz = (long double)*(const float *)(eb + 0x174)
                                   - (long double)fort->posZ;
                    volatile float dxf = (float)dx;          // 0x0044dbff FST [ESP+0x14]
                                   // (slot E-0x4): the f32 copy of DX (volatile:
                                   // a (float) round-trip gets folded by GCC)
                    long double sum = dx * (long double)dxf  // 0x0044dc07 FMUL [E-0x4]:
                                  + dz * dz;                 // one rounded dx factor;
                                   // 0x0044dc0d FMUL ST2 keeps both dz factors raw
                    float lim1;
                    memcpy(&lim1, &self->slotData[1].u, 4);  // 0x0044dbe3 reload, [ECX+0x4]
                    if (!(sum >= (long double)lim1)) { trig = 1u; break; } // 0x0044dc11 AH,1
                }
            }
            ent = *(CProjectileOrEffect **)ent;              // 0x0044dc1d next +0x0
        }
    }
    if (trig != 0) {                                         // 0x0044dc2d-0x0044dc35
        Fort_RaiseAlertTimerByIndex(fort, 4);
        CComponentDef *def = self->def;                      // 0x0044dc42
        self->curSlot = 7;                                   // 0x0044dc4e
        self->slotData = (BehaviorWord *)((uint8_t *)self + 0x398); // 0x0044dc58
        BehaviorInitFn *const fireTbl = (BehaviorInitFn *)(uintptr_t)0x00546a88;
        fireTbl[def->fireFnIndex](self, def->fireFnArg,
                                  (const float *)def->fireData214, 0);
    }
}

// bytes at Ghidra data 0x0053bf58: d7 a3 20 40 = 0x4020a3d7 = 0x1.4147aep+1 = 2.51f
// (read_memory AGAIN THIS session; identical bytes to world.cpp's k_f_53cec4 = 2.51f).
// The old constant 0x1.20a3d7p+1f = 2.255f was the raw 23-bit mantissa-field digits
// pasted as a hex fraction (one nibble too low). 0x0053bf90 = 5.5f, 0x0053bf94 = -1.0f
// (bytes 00 00 80 bf). Session 542's "0x0053bf94 = -8.0f" was itself 12 bytes the WRONG
// way: 0x0053bf88..0x0053bfb7 read again 2026-11-25 - bf88=-2.0, bf8c=5.0, bf90=5.5,
// bf94=-1.0, bf98=20.0, bf9c=-10.0, bfa0=-8.0 (00 00 00 c1), bfa4=1.5, bfa8=-16.0.
static const float k_f251_53bf58 = 0x1.4147aep+1f;   // 0x0053bf58

// 0x00446c10 (912 B, 0x00446c10..0x00446f1a RET, __thiscall(Comp *self)): the
// oscillating-turret behaviour tick. All float slots below are entry-relative
// (E = ESP at entry; SUB 0x40 + 4 pushes -> locals E-0x40..E-0x10):
// authority first calls CFortressComponent_ConsumeWeaponShotEnergyAndReload
// (0x00446c23, RET 0); then, ALWAYS, if (energy < 0.0f or NaN) energy = 0
// (0x00446c28 FCOMP 0x0053bf74 = 0.0f + TEST AH,1). Two StepAnimChannel calls
// (0x0044dd80, RET 0x18): (self,&anim[3],3,0.0f,d[4].f,&d[5],1) at 0x00446c62
// and (self,&anim[4],4,0.0f,d[6].f,&d[7],1) at 0x00446c84; then
// animChannel[2] = d[2].f * d[0].f (0x00446c9d FSTP [+0xe4]).
// A (slot E-0x38) = (float)(0x0053bf58 * 5.5f); anim[4] = 1.0f raw (0x00446caf).
// GetMuzzleWorldPosition(self,1,&m1.x) at 0x00446cb9 and (self,2,&m2.x) at
// 0x00446cc7 write THREE floats each (m1: E-0x24/-0x20/-0x1c, m2: E-0x18/-0x14/
// -0x10); 0x00446cf0 then OVERWRITES m2.y (E-0x14) with g_DefaultWeatherCamY_589a84.
// S2 (slot E-0x3c, f32 round-trip: FSTP 00446cf8, re-read by FCOM 00446d11,
// FDIV 00446d1c and FDIV 00446e64) = (float)(sqrtl((m1x-m2x)^2+(m1z-m2z)^2 in
// 80-bit) + (float)A [FADD 00446cf4 reads the rounded slot]); val =
// GetEffectiveMaxRange()*def->rangeScale_e0; the JZ at 00446d1a fires when
// C0==0 (val >= S2 ordered) onto the DISCARD at 0x00446d24, so the divide
// (0x00446d1c FDIV [E-0x3c]; 0x00446d20 FSTP [EDI]) runs when val < S2 OR
// unordered; else the 1.0f stays.
// Authority block (0x00446d2e JZ -> net): cos chain slots (verified with a full
// x87 register-file replay, scratch/tmp.py session 322):
//   argA = (float)(fort->heading - (pi * 0.5f 80-bit));  cos1 = FastMath_Cos(argA)
//   (0x00446d5e); cosH = FastMath_Cos(fort->heading raw) (0x00446d6e); the slot
//   E-0x34 holds cos1, overwritten later by cos(arg2), arg2 == argA (same 80-bit
//   product 0x0053bf50*0.0053bf5c -> cos(arg2) is the same call on the same bits);
//   chainX (slot E-0x30, 0x00446da5) = float((cosH*localPos.x + cos1*localPos.z)80
//   + fort->posX(0x1fc));  chainZ (slot E-0x28, 0x00446ddd) = float((cosH2*
//   localPos.z + fort->posZ(0x200)) - cos(argA)*localPos.x);  [ESI-0x2c] raw =
//   fort->posY (0x294, 0x00446d57). When g_TickInFrame == 0 (0x00446dd4) call
//   SoundSetChannelPos(mgr, 0x66, chainX, fort->posY, chainZ, 0) (0x00446dfc).
// Then (0x00446e01) v = raw anim[4]; Comp_SpawnAttachedEffect (0x00449be0, RET
// 0x14, 5 args) is pushed (self, (int)&m1.x, &m2.x as pos, 0x005b0b34, d[9].u,
// &out E-0xc) - the original passes the muzzle-1 POINTER in the 'type' slot and
// muzzle-2 as the spawn position; mirrored verbatim. On a non-zero return
// (0x00446e2c) the post-spawn block (x87expr THIS session):
//   ex80 = out.x - m1.x, ez80 = out.z - m1.z (both stay 80-bit); 00446e48 FST
//   stores the f32 copy of ex80 into slot E-0x38 = A's slot (NOT m2.x), and
//   00446e50 FMUL [E-0x38] multiplies the 80-bit ex80 by that rounded copy;
//   both ez factors are unrounded (FLD ST1 / FMUL ST2); the FADDP ST2 at
//   00446e5e adds the A register copy (FLD [E-0x38] at 00446e42 predates the
//   FST overwrite), 00446e64 FDIV [E-0x3c] divides by the S2 slot and
//   00446e68 FSTP stores into slot E-0x40 = v - LIVE: the tail 0x00446e88
//   re-loads v twice and writes animChannel[5]/[4] from it.
// Common tail (0x00446e88, both paths; non-authority got v and the scratch
// float E-0x34 from Net_GetParam(self, curSlot, &v, &c34) at 0x00446e80):
// animChannel[5] (+0xf0) = v; animChannel[4] = v; d[0].f -= -1.0f
// (0x0053bf94, 0x00446ea0; -8.0f is at 0x0053bfa0); then CLEAR (0x00446ecd) when d[0].f >= d[1].f
// ordered (JZ taken at 0x00446eb8) OR FpuEq(energy, 0.0f) (C3 equal-or-NaN,
// 0x00446ec8): anim[4] = anim[3] = +0xf0 = 0, behaviorTick[curSlot] = 0,
// stateFlags |= 1. Always: Net_SetParam(self, curSlot, (double)v) (FSTP qword).
void __thiscall Comp_TickBehavior_Oscillate(Comp *self)
{
    float m1[3], m2[3], outPos[3];
    volatile float A = (float)((long double)k_f251_53bf58
                               * (long double)5.5f);  // 0x00446ca3 FLD [0x0053bf58];
                              // FMUL [0x0053bf90] (5.5f); 0x00446cb5 FSTP slot E-0x38:
                              // an f32 slot re-read as m32 (00446cf4, 00446e42), not a
                              // register value -> volatile (memory: float-cast round-trips
                              // get folded by GCC)
    float v, scratch34;

    if (self->isAuthority != 0)
        CFortressComponent_ConsumeWeaponShotEnergyAndReload(self); // 0x00446c23
    if (!(self->energy >= 0.0f))                            // 0x00446c28-0x00446c3b
        self->energy = 0.0f;
    BehaviorWord *d = self->slotData;                       // 0x00446c45
    Comp_StepAnimChannel(self, &self->animChannel[3], 3, 0.0f, d[4].f,
                         (float *)&d[5], 1u);               // 0x00446c62
    d = self->slotData;                                     // 0x00446c67
    Comp_StepAnimChannel(self, &self->animChannel[4], 4, 0.0f, d[6].f,
                         (float *)&d[7], 1u);               // 0x00446c84
    d = self->slotData;                                     // 0x00446c89
    self->animChannel[2] = (float)((long double)d[2].f * (long double)d[0].f); // 0x00446c9d
    self->animChannel[4] = 1.0f;                            // 0x00446caf MOV 0x3f800000
    CFortressComponent_GetMuzzleWorldPosition(self, 1, &m1[0]); // 0x00446cb9 RET 8
    CFortressComponent_GetMuzzleWorldPosition(self, 2, &m2[0]); // 0x00446cc7
    m2[1] = g_DefaultWeatherCamY_589a84;                    // 0x00446cf0 MOV [ESP+0x3c]
    long double dx = (long double)m1[0] - (long double)m2[0];
    long double dz = (long double)m1[2] - (long double)m2[2];
    volatile float S2 = (float)(x87_fsqrt(dx * dx + dz * dz)
                                + (long double)A);    // 0x00446cf4 FADD [E-0x38] (the
                              // rounded A slot); 0x00446cf8 FSTP slot E-0x3c, re-read
                              // as m32 by FCOM 00446d11 / FDIV 00446d1c / FDIV 00446e64
    long double val = (long double)CFortressComponent_GetEffectiveMaxRange(self)
                    * (long double)self->def->rangeScale_e0;         // 0x00446d0b FMUL m32
    if (!(val >= (long double)S2))                        // 0x00446d11 FCOM [E-0x3c];
                              // 00446d1a JZ on C0==0 (val >= S2 ordered) goes to the
                              // FSTP ST0 DISCARD at 0x00446d24: the divide arm runs for
                              // val < S2 or NaN (TEST AH,1 -> C0)
        self->animChannel[4] = (float)(val / (long double)S2); // 0x00446d1c-0x00446d20

    if (self->isAuthority != 0) {
        CFortress *fort = self->fortress;                   // 0x00446d3a
        long double halfPi80 = (long double)kPi * (long double)0.5f; // FLD pi; FMUL 0.5
        float argA = (float)((long double)fort->heading - halfPi80); // 0x00446d5b FSTP arg
        float cos1 = FastMath_Cos(argA);                    // 0x00446d5e -> slot E-0x34
        float cosH = FastMath_Cos(fort->heading);           // 0x00446d6e
        float lx = self->localPos.x, lz = self->localPos.z; // FMUL [ESI]/[ESI+0x8]
        float chainX = (float)(((long double)cosH * (long double)lx
                              + (long double)cos1 * (long double)lz)
                              + (long double)fort->posX);   // 0x00446d96-0x00446da5
        float cos2 = FastMath_Cos(argA);                    // 0x00446dac (arg2 == argA)
        float cosH2 = FastMath_Cos(fort->heading);          // 0x00446dbc
        float chainZ = (float)(((long double)cosH2 * (long double)lz
                              + (long double)fort->posZ)
                              - (long double)cos2 * (long double)lx); // 0x00446dd9-0x00446ddd
        if (g_TickInFrame == 0)                             // 0x00446dd4-0x00446ddf
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x66, chainX, fort->posY, chainZ, 0);
        memcpy(&v, &self->animChannel[4], 4);               // 0x00446e01/0x00446e09 slot E-0x40
        int spawned = Comp_SpawnAttachedEffect(             // 0x00446e27, RET 0x14
            self, (int)(uintptr_t)&m1[0], (const float *)&m2[0],
            0x005b0b34, (int)d[9].u, outPos);
        if (spawned != 0) {                                 // 0x00446e2c-0x00446e68
            long double ex80 = (long double)outPos[0] - (long double)m1[0]; // 00446e30-38
            long double ez80 = (long double)outPos[2] - (long double)m1[2]; // 00446e3c-3e
            volatile float exSlot = (float)ex80;            // 00446e42 FLD [E-0x38] (A);
                              // 00446e46 FXCH ST2; 00446e48 FST [E-0x38] puts the f32
                              // copy of ex80 over A's slot (A itself survives in the
                              // FPU stack until the FADDP below)
            long double r = x87_fsqrt(ex80 * (long double)exSlot
                                  + ez80 * ez80);           // 00446e50 FMUL [E-0x38]:
                              // one rounded factor; 00446e4c FLD ST1 / 00446e56 FMUL
                              // ST2 keep BOTH ez factors unrounded
            v = (float)((r + (long double)A) / (long double)S2); // 00446e5e FADDP ST2,ST0
                              // adds the A register copy; 00446e64 FDIV [E-0x3c] (S2
                              // slot); 00446e68 FSTP [E-0x40] = v, NOT m2[2]
        }
    } else {
        Net_GetParam(self, self->curSlot, &v, &scratch34);  // 0x00446e80 (4 pushes)
    }

    self->animChannel[5] = v;                               // 0x00446e96 FSTP [+0xf0]
    self->animChannel[4] = v;                               // 0x00446e9c FSTP [EDI]
    d = self->slotData;                                     // 0x00446e90
    volatile float d0Slot = (float)((long double)d[0].f - (long double)(-1.0f)); // 00446ea0 FSUB dword
                              // [0x0053bf94]. Bytes read THIS session (Ghidra 2026-11-25,
                              // 0x0053bf88..0x0053bfb7 dump): 0x0053bf94 = 00 00 80 bf =
                              // **-1.0f**; the -8.0f (00 00 00 c1) sits at 0x0053bfa0. The
                              // F9e note's "0x0053bf94 = -8.0f" sat 12 bytes the OTHER way.
                              // Proven behaviourally: the original side maps d[0].f=0.0 ->
                              // 1.0f (diff_emulate 00446c10 repro, 7/200 mem rows).
    d[0].f = d0Slot;                                  // 0x00446ea6 FSTP [EAX] itself
    if (d0Slot >= self->slotData[1].f || FpuEq(self->energy, 0.0f)) { // 0x00446eae-0x00446ecb:
                              // FLD [EAX] at 00446eae RE-READS the dword the FSTP at 00446ea6
                              // just wrote, and FCOMP [EAX+0x4] + TEST AH,1 (C0 = LESS-or-NaN)
                              // + JZ 00446ecd clears only when d[0] >= d[1] ORDERED. The
                              // volatile slot is what forces that f32 round trip: with the
                              // plain `d[0].f` read GCC keeps the unrounded 80-bit value in the
                              // register and the ordered-equal edge misses the CLEAR arm
                              // (memory: gcc-x87-store-forward-keeps-unrounded). Found by the
                              // 0x00446c10 self-test (session 541, case 65: the original zeroed
                              // anim[3]/[4]/[5] + behaviorTick and set stateFlags|1, the rebuild
                              // did not).
        self->animChannel[4] = 0.0f;                        // 0x00446ed5 [EDI]
        self->animChannel[3] = 0.0f;                        // 0x00446ed7 [EBP]=+0xe8
        self->animChannel[5] = 0.0f;                        // 0x00446eda [+0xf0]
        self->behaviorTick[self->curSlot] = 0;              // 0x00446ee0
        self->stateFlags |= 1u;                             // 0x00446eed OR AL,1
    }
    Net_SetParam(self, self->curSlot, (double)v);           // 0x00446f0b FSTP qword
}

// 0x0044ca90 (992 B, 0x0044ca90..0x0044ce70, all paths ending at the POP/RET at
// 0x0044cc19-0x0044cc20 or the early RET at 0x0044cabb; __thiscall(Comp *self)):
// the periodic behaviour tick. Frame: SUB 0xc + 4 pushes -> ESP = E-0x1c; the
// fire byte [ESP+0x12] = E-0x0a, saved-slotData [ESP+0x18] = E-0x04, base-angle
// slot [ESP+0x14] = E-0x08, sweep-hit byte [ESP+0x13] = E-0x09.
// 0x0044caa9: countdown d[4].i - if non-zero, --d[4].i and RET.
// 0x0044cabc: (stateFlags & 1) == 0 -> RET. Energy gate (register replay via
// scratch/tmp.py this session): def->energyGate1b4 > 0.0f ordered picks
// (energy >= shotEnergy), else (incl. == 0 and NaN) picks (energy >= unk554);
// BOTH then need (unk590 >= unk58c) ordered; any failure -> RET (0x0044cb2c).
// switch d[0].i (0x0044cb30):
//  case 2 (0x0044cb46): walk array-1 (t arg = pointer). First INCLUDED target
//    (t != NULL; include if fort->flags2e0 & 0x200000 or t->flags2e0 bit1 clear
//    or bit2 set - 0x0044cb64-cb79) decides: dists[+0x1c58+i*4] >= d[1].f
//    ordered -> RET path (0x0044cb91 JZ); else fire byte E-0x0a = 1
//    (0x0044cb96) -> fire block. Loop end without any included target -> RET.
//  case 1 (0x0044cc21): sum over the fortress components (count
//    componentCount, array components3d90) of comp->curHealth550 (acc A, FADDP
//    ST2) and of comp->def->maxHealth28 (acc B, FADD); FCOMPP compares
//    A vs d[1].f * B (FMUL ST1 multiplies the maxHealth28 accumulator, verified
//    by replay): JZ (A > B*d1 ordered) -> RET; else (<= or unordered, incl. the
//    empty-list equal case) -> fire block.
//  case 0 (0x0044cc89): base angle = float(placementAngle(0x5c4) +
//    fort->heading + def->aimParam1bc + def->angleOffset), normalised IN PLACE
//    (FastMath_NormalizeAngleRadians 0x004adac0, ECX=float*). Sweep over
//    array-2 (pointers apTargetFortList2_1c78, floats auTargetFortData2_1c98,
//    count targetFortCount1d3c; include rule with the SAME 0x200000 owner bit
//    at 0x0044ccf0): a target with dist < 2*d[1].f (0x0044cd18 FCOMPP + TEST
//    AH,1/JZ) AND |AngleDelta(ang, base)| < 2*d[1].f (0x0044cd80 JNZ) sets the
//    sweep byte -> then straight to RET (byte E-0x0a still 0; the 0x0044cd9e
//    JNZ cb9b). With NO sweep hit a second walk over array-1
//    (count targetFortCount1d38, include rule 0x0044cdd1, dist < d[1].f at
//    0x0044cdfc) fires on the first target whose |AngleDelta| < d[1].f
//    (0x0044ce5e JNZ -> 0x0044cb96).
//    Per-target angle: FastMath_Atan2(y = t->posZ - fort->posZ,
//    x = t->posX - fort->posX) - both diffs FSTP-rounded to float args in that
//    push order (replay confirmed first FSTP = dz = [ESP+4] = y); the result is
//    normalised in place, then FastMath_AngleDeltaRadians(ang, base)
//    (0x004adb20 stdcall, PUSH base then ang; "FLD arg2; FSUB arg1"),
//    and negated when < 0 OR NaN (0x0044cd60 FCOM 0.0 + FCHS).
// Fire block (0x0044cba3, entered only with byte E-0x0a == 1): if
// def->fireFnIndex != 0 and behaviorTick[7] (the 0x1d0 dword) == 0, re-arm
// slot 7 exactly like Proximity: curSlot = 7, slotData = self + 0x398,
// fireTbl[fireFnIndex](self, fireFnArg sign-extended, &fireData214, 0).
// ALWAYS on this path (0x0044cbf4): rem = unk590 - unk58c (80-bit), then
// unk590 = float(rem - (long double)x87_ftol(rem)) (0x005283d0 __ftol, the
// truncated whole subtracted back; the [ESP+0x18] int scratch cell becomes a
// local here - the original keeps the value in its own frame, E-0x04).
void __thiscall Comp_TickBehavior_Periodic(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x0044ca9b
    if (d[4].i != 0) {                                       // 0x0044caa9-0x0044cabb
        d[4].i = d[4].i - 1;
        return;
    }
    if ((self->stateFlags & 1u) == 0)                        // 0x0044cabc
        return;
    int fire = 0;
    CComponentDef *def = self->def;                          // 0x0044cac9
    if (def->energyGate1b4 > 0.0f) {                         // 0x0044cad5-0x0044cae6
        if (!(self->energy >= self->shotEnergy))             // 0x0044cae8-0x0044caf3
            return;
    } else {
        if (!(self->energy >= self->unk554))                 // 0x0044cb0a-0x0044cb15
            return;
    }
    if (!(self->unk590 >= self->unk58c))                     // 0x0044caf5/0x0044cb17
        return;

    CFortress *fort = self->fortress;
    int kind = d[0].i;                                       // 0x0044cb30
    if (kind == 2) {
        int n = fort->targetFortCount1d38;                   // 0x0044cb4e
        const CFortress *const *tgts = &fort->primaryFortress; // +0x1c38 array
        const float *dists = (const float *)((const uint8_t *)fort + 0x1c58);
        for (int i = 0; i < n; ++i) {                        // 0x0044cb5e loop
            const CFortress *t = tgts[i];
            bool incl;
            if (t == NULL) incl = false;
            else if ((fort->flags2e0 & 0x200000u) != 0) incl = true;   // 0x0044cb64
            else { uint32_t tf = t->flags2e0;
                   incl = (tf & 1u) == 0 || (tf & 2u) != 0; }          // 0x0044cb73/77
            if (!incl) continue;
            if (dists[i] >= d[1].f)                          // 0x0044cb85-0x0044cb94
                return;                                      // JZ -> RET path
            fire = 1;                                        // 0x0044cb96
            break;
        }
    } else if (kind == 1) {
        long double sumHp = 0.0L, sumMax = 0.0L;             // two FLD 0.0 (0x0044cc29/35)
        int n = fort->componentCount;                        // 0x0044cc2f
        for (int i = 0; i < n; ++i) {                        // 0x0044cc41 loop
            CFortressComponent *c = fort->components3d90[i];
            sumHp = sumHp + (long double)c->curHealth550;    // FADDP ST2 (0x0044cc5f)
            sumMax = sumMax + (long double)c->def->maxHealth28; // FADD [def+0x28]
        }
        long double prod = (long double)d[1].f * sumMax;     // 0x0044cc6c-0x0044cc6f
        if (!(sumHp > prod))                                 // 0x0044cc75 FCOMPP; JZ only
            fire = 1;                                        // when A > B strictly
    } else if (kind == 0) {
        float baseAng = (float)(((long double)self->placementAngle
                                + (long double)fort->heading
                                + (long double)def->aimParam1bc)
                                + (long double)def->angleOffset);   // 0x0044cc8f-0x0044ccab
        FastMath_NormalizeAngleRadians(&baseAng);            // 0x0044ccaf
        bool sweepHit = false;
        int n = fort->targetFortCount1d3c;                   // 0x0044ccc1
        for (int i = 0; i < n; ++i) {                        // 0x0044ccd4 loop
            const CFortress *t = (const CFortress *)fort->apTargetFortList2_1c78[i];
            bool incl;
            if (t == NULL) incl = false;
            else if ((fort->flags2e0 & 0x200000u) != 0) incl = true;   // 0x0044ccf0
            else { uint32_t tf = t->flags2e0;
                   incl = (tf & 1u) == 0 || (tf & 2u) != 0; }          // 0x0044ccf8/cffc
            if (!incl) continue;
            float dist;
            memcpy(&dist, &fort->auTargetFortData2_1c98[i], 4);        // 0x0044cd0a
            float twoLim = (float)((long double)d[1].f + (long double)d[1].f); // FADD ST0,ST0
            if (dist >= twoLim) continue;                    // 0x0044cd18 JZ -> next
            float dz = (float)((long double)t->posZ - (long double)fort->posZ);
            float dx = (float)((long double)t->posX - (long double)fort->posX);
            float ang = FastMath_Atan2(dz, dx);              // 0x0044cd3f
            FastMath_NormalizeAngleRadians(&ang);            // 0x0044cd4c
            long double delta = FastMath_AngleDeltaRadians(ang, baseAng); // 0x0044cd5b
            if (!(delta >= 0.0L)) delta = -delta;            // 0x0044cd60-0x0044cd6d
            if (!(delta >= (long double)twoLim)) { sweepHit = true; break; } // 0x0044cd75-83
        }
        if (sweepHit)                                        // 0x0044cd98-0x0044cda2
            return;                                          // byte E-0x0a still 0 -> RET
        n = fort->targetFortCount1d38;                       // 0x0044cdb2
        const CFortress *const *tgts = &fort->primaryFortress;
        const float *dists = (const float *)((const uint8_t *)fort + 0x1c58);
        for (int i = 0; i < n; ++i) {                        // 0x0044cdbf loop
            const CFortress *t = tgts[i];
            bool incl;
            if (t == NULL) incl = false;
            else if ((fort->flags2e0 & 0x200000u) != 0) incl = true;   // 0x0044cddb
            else { uint32_t tf = t->flags2e0;
                   incl = (tf & 1u) == 0 || (tf & 2u) != 0; }          // 0x0044cde3/de7
            if (!incl) continue;
            if (dists[i] >= d[1].f) continue;                // 0x0044cdf9 JZ -> next
            float dz = (float)((long double)t->posZ - (long double)fort->posZ);
            float dx = (float)((long double)t->posX - (long double)fort->posX);
            float ang = FastMath_Atan2(dz, dx);              // 0x0044ce20
            FastMath_NormalizeAngleRadians(&ang);            // 0x0044ce2d
            long double delta = FastMath_AngleDeltaRadians(ang, baseAng); // 0x0044ce3c
            if (!(delta >= 0.0L)) delta = -delta;            // 0x0044ce41-0x0044ce4e
            if (!(delta >= (long double)d[1].f)) { fire = 1; break; }  // 0x0044ce5e -> cb96
        }
    }
    if (fire == 0)
        return;                                              // 0x0044cb9b JZ -> RET

    if (def->fireFnIndex != 0                                // 0x0044cba9
        && self->behaviorTick[7] == 0) {                     // 0x0044cbb3 [ESI+0x1d0]
        self->curSlot = 7;                                   // 0x0044cbc7
        self->slotData = (BehaviorWord *)((uint8_t *)self + 0x398); // 0x0044cbcd
        BehaviorInitFn *const fireTbl = (BehaviorInitFn *)(uintptr_t)0x00546a88;
        fireTbl[def->fireFnIndex](self, def->fireFnArg,
                                  (const float *)def->fireData214, 0); // 0x0044cbed
    }
    long double rem = (long double)self->unk590 - (long double)self->unk58c; // 0x0044cbf4
    self->unk590 = (float)(rem - (long double)x87_ftol(rem));               // 0x0044cc11
}

// 0x0044d330 (56 B, 0x0044d330..0x0044d368 RET, __thiscall(Comp *self)): the
// timed-pulse behaviour tick - ONLY 56 bytes; the following LABs 0x0044d370
// (an init storing tick VA 0x0044d410) and 0x0044d410 itself are a different
// behaviour, not in the 14 handler VAs of this milestone (earlier "~1.9 K"
// notes assumed the block ran to 0x0044dac0; the asm shows this LAB's RET at
// 0x0044d368). Counter d[3].i++ (0x0044d337-3b); while (int)d[3] < (int)d[2]
// (0x0044d34a CMP/JL) nothing else; else animChannel[d[0].i] = raw dword
// d[1].u (0x0044d353 MOV, not a float convert) and d[3].u = 0 (0x0044d360).
void __thiscall Comp_TickBehavior_TimedPulse(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x0044d330
    d[3].u = d[3].u + 1u;                                    // 0x0044d33a
    d = self->slotData;                                      // 0x0044d33e re-load
    if ((int32_t)d[3].u < (int32_t)d[2].u)                   // 0x0044d34a-0x0044d34c
        return;
    memcpy(&self->animChannel[d[0].i], &d[1].u, 4);          // 0x0044d353 raw dword
    d = self->slotData;                                      // 0x0044d35a
    d[3].u = 0u;                                             // 0x0044d360
}

// 0x0053c008 (Ghidra read_memory 0x0053bff8 session 322) = 0x42a0a3d7.
static const float k_f8032_53c008 = 0x1.4147aep+6f;

// 0x0044ad10 (3072 B, 0x0044ad10..0x0044b0f0 RET / 0x0044b155 and 0x0044b18c
// RETs on the non-authority path, __thiscall(Comp *self)): the two-channel
// turret-tracking behaviour tick. Frame: SUB 0x18 + 4 pushes -> ESP = E-0x28;
// slots: lim/maxR [E-0x10], fire-flag/pVel [E-0x14], scratch float [E-0x18],
// chainX [E-0x0c], chainZ [E-0x04].
// AUTHORITY (0x0044ad1b JZ -> 0x0044b0f1):
//  lim = (def->energyGate1b4 > 0.0f ordered) ? shotEnergy : unk554 (0x0044ad2d,
//    TEST AH,0x41 - the == 0 case takes unk554).
//  step word +0x524: AX = 1 if +0x524 != 0; else AX = (energy >= abilityDrain
//    ordered); +0x524 = AX (0x0044ad56-0x0044ad81). If d[2].i == 20 and AX != 0:
//    CFortressComponent_EvaluateSensorInput(self, 20) == 0.0f-or-NaN (TEST
//    AH,0x40, 0x0044ada4) zeroes +0x524.
//  Gates (all -> net tail): (energy >= lim) ordered; (unk590 >= unk58c)
//    ordered; stateFlags & 1; +0x524 != 0.
//  Camera (0x0044adf8): camFort = *(CFortress**)g_pCameraController_5bde80 (the
//    two-load pair component.cpp:3254 documents); ECX = camFort ?
//    camFort->rayHitValid138 (CFortress+0x138) : 0. def byte +0x228 != 0 ->
//    CFortressComponent_UpdateWeaponTargetingAndFire(self) (0x00441290, hooked)
//    -> net tail; else rayHitValid138 != 0 && (stateFlags & 8) && fortress ==
//    camFort && ownerFortress == camFort -> same weapon call -> net tail.
//  fort->flags (CFortress+0x14) bit 0x800000 -> net tail (0x0044ae45).
//  maxR = float(GetEffectiveMaxRange() * def->rangeScale_e0) (0x0044ae58-6f).
//  When (raw float bits of fort->field1d4c, memcpy) - [0x0053c008] as an
//  80-bit difference (NOT rounded to float) > maxR ordered (0x0044ae73-88,
//  TEST AH,0x41/JZ) the whole scan is skipped (fire flag still 0).
//  cos chain identical in shape to Oscillate's (register replay scratch/tmp.py
//  session 322): chainX = float(cosH*lx + cosA*lz + fort->posX), chainZ =
//  float(cosH*lz + fort->posZ - cosA*lx), cosH = FastMath_Cos(fort->heading),
//  cosA = FastMath_Cos(float(fort->heading - pi*0.5f 80-bit product)).
//  Walk A over target array-1 (count targetFortCount1d38, pointer array
//  +0x1c38, include: t != NULL && (fort->flags2e0 & 0x80000 || (t->flags2e0 &
//  1) == 0 || (t->flags2e0 & 2) != 0), 0x0044af42-79): u = chainX - t->posX,
//  v = chainZ - t->posZ; the u factor pair is (80-bit u) * (FST-rounded float
//  u) while v is squared unrounded (0x0044af76 FST then 0x0044af7e FMUL mem -
//  Proximity's dx pattern); hit when (sqrtl(u*uf + v*v) - t->radius) <= maxR
//  unordered-equal (0x0044af8c-9b) -> fire flag = 1, walk ENDS (0x0044afa7);
//  no hit -> net tail.
//  Walk B only when flag != 0 and def byte +0x224 != 0 (0x0044afbb-7c):
//  target array-2 (count targetFortCount1d3c, pointers +0x1c78 - positions
//  read from the target itself), same include rule; per included target the
//  same hyp KEPT 80-bit (the 0x0044b047 FST only fills the scratch slot E-0x18)
//  vs (raw float bits of def->losDistFactor20c, memcpy) * maxR: when
//  d20c*maxR >= (hyp - t->radius) ORDERED
//  the fire flag is CLEARED (0x0044b055 FCOMPP, TEST AH,1, JZ -> flag=0) and
//  the walk ends; when < or NaN the flag stays 1 and the walk continues.
//  Fire (flag != 0, 0x0044b076): Fort_RaiseAlertTimerByIndex(fort, 4); save
//  curSlot; re-arm slot 7 like Proximity but RESTORE curSlot afterwards
//  (0x0044b0ca). Always ends at the net tail: Net_SetParam(self, curSlot) with
//  NO value args (two pushes, ADD ESP,8 at 0x0041f710).
// NON-AUTHORITY (0x0044b0f1): lim from Net_GetParam(self, curSlot, &lim);
// pVel cell [E-0x14] = raw float aimSlewRate59c (0x0044b103); channel chan =
//  animChannel[d[0].i]. When (chan >= lim) ordered (0x0044b12a FCOMP/JZ):
//  rate = -aimSlewRate59c and StepAnimChannel(self, &chan, d[0].i, lim, chan,
//  &rateNeg, 0) (lo/hi = lim, chan); else StepAnimChannel(self, &chan, d[0].i,
//  chan, lim, &rate, 0) (lo/hi swapped, pVel un-negated). RET either way.
void __thiscall Comp_TickBehavior_TwoChannel(Comp *self)
{
    BehaviorWord *d = self->slotData;
    if (self->isAuthority == 0) {                            // 0x0044b0f1
        float lim;
        Net_GetParam(self, self->curSlot, &lim);            // 0x0044b0fe (3 pushes)
        d = self->slotData;                                  // 0x0044b110
        int ch = d[0].i;
        float *chan = &self->animChannel[ch];
        float rate = self->aimSlewRate59c;
        if (*chan >= lim) {                                  // 0x0044b12a-0x0044b133
            rate = -rate;                                    // 0x0044b156-0x0044b15c
            Comp_StepAnimChannel(self, chan, d[0].i, lim, *chan, &rate, 0u);
        } else {
            Comp_StepAnimChannel(self, chan, d[0].i, *chan, lim, &rate, 0u);
        }
        return;                                              // 0x0044b14e-0x0044b155
    }

    // do/while instead of the original's many JMPs to the shared tails; every
    // "goto netset" below is a jump to 0x0044b0d9 and the firecheck tail was
    // only reachable with the fire flag already 0 (0x0044ae88), so break ==
    // identical control flow.
    do {
    CComponentDef *def = self->def;                          // 0x0044ad27
    float lim = (def->energyGate1b4 > 0.0f) ? self->shotEnergy : self->unk554;
    uint16_t ax;                                             // 0x0044ad56-0x0044ad7b
    if (self->stepCounter != 0) ax = 1u;
    else ax = (self->energy >= self->abilityDrain) ? 1u : 0u;
    self->stepCounter = ax;
    d = self->slotData;                                      // 0x0044ad7b
    if (d[2].i == 20 && ax != 0) {                           // 0x0044ad88-0x0044ad91
        // 0044ad97 CALL, then 0044ad9c FCOMP dword [0x0053c000] (0.0f) + FNSTSW +
        // TEST AH,0x40 (C3) + JZ: the ST0 is consumed RAW, no FSTP (M144-56). A
        // case-9 subnormal product underflows to +0.0f but stays non-zero 80-bit,
        // so sv is long double and the equality test is done in 80-bit: a float
        // temp would round first and flip C3. !(a<b) && !(a>b) = C3 (or NaN).
        long double sv = CFortressComponent_EvaluateSensorInput(self, 20); // 0x0044ad97
        if (!(sv < 0.0f) && !(sv > 0.0f))                    // C3 equal-or-NaN
            self->stepCounter = 0;
    }
    if (!(self->energy >= lim))                              // 0x0044adb0-0x0044adbf
        break;
    if (!(self->unk590 >= self->unk58c))                     // 0x0044adc5-0x0044add6
        break;
    if ((self->stateFlags & 1u) == 0)                        // 0x0044addc
        break;
    if (self->stepCounter == 0)                              // 0x0044adeb
        break;

    CFortress *camFort = *(CFortress *const *)g_pCameraController_5bde80; // 0x0044adf8
    int32_t rayHit = (camFort != NULL) ? camFort->rayHitValid138 : 0;     // 0x0044ae03
    CFortress *fort = self->fortress;                        // 0x0044ae3f
    if (*(const uint8_t *)((const uint8_t *)def + 0x228) != 0) { // 0x0044ae15
        CFortressComponent_UpdateWeaponTargetingAndFire(self);     // 0x0044b0d4
        break;
    }
    if (rayHit != 0 && (self->stateFlags & 8u) != 0          // 0x0044ae22-0x0044ae29
        && self->fortress == camFort && self->ownerFortress == camFort) { // 0x0044ae2b/33
        CFortressComponent_UpdateWeaponTargetingAndFire(self);     // 0x0044b0d4
        break;
    }
    if ((fort->flags & 0x800000u) != 0)                      // 0x0044ae45
        break;

    int fire = 0;                                            // [E-0x14] = 0 at 0x0044ae54
    long double rangeLD = CFortressComponent_GetEffectiveMaxRange(self); // 0x0044ae58
    float maxR = (float)(rangeLD * (long double)def->rangeScale_e0);     // 0x0044ae69-6f
    // A991m (verified this session, sed 96820-96845 decomp/strat_all.asm):
    // 0044ae73 FLD dword [EDI+0x1d4c] loads fort->field1d4c as RAW float bits
    // (uint32_t in component.h:1201 -> memcpy, NOT an integer conversion);
    // 0044ae79 FSUB dword [0x0053c008] keeps the 80-bit difference and
    // 0044ae7f FCOMP dword [ESP+0x18] compares THAT (unrounded) to maxR -
    // x87expr 0044ae7f: "compare ([EDI + 0x1d4c]:float - g_0053c008:float) with
    // slot[E-0x10]". 0044ae85 TEST AH,0x41 + 0044ae88 JZ take the skip only when
    // C3 and C0 are both CLEAR -> ordered (diff > maxR); NaN falls through.
    float acc1d4c;
    memcpy(&acc1d4c, &fort->field1d4c, 4);                   // 0x0044ae73 FLD
    if ((long double)acc1d4c - (long double)k_f8032_53c008
        > (long double)maxR)                                 // 0x0044ae73-0x0044ae88
        break;                                               // fire flag still 0

    long double halfPi80 = (long double)kPi * (long double)0.5f;         // FLD pi FMUL 0.5
    float argA = (float)((long double)fort->heading - halfPi80);         // 0x0044ae9a-0x0044aea5
    float cosA = FastMath_Cos(argA);                         // 0x0044aea8
    float cosH = FastMath_Cos(fort->heading);                // 0x0044aeb8
    float lx = self->localPos.x, lz = self->localPos.z;
    float chainX = (float)(((long double)cosH * (long double)lx
                          + (long double)cosA * (long double)lz)
                          + (long double)fort->posX);        // 0x0044aee0-0x0044aeeb
    float cosA2 = FastMath_Cos(argA);                        // 0x0044aef6
    float cosH2 = FastMath_Cos(fort->heading);               // 0x0044af06
    float chainZ = (float)(((long double)cosH2 * (long double)lz
                          + (long double)fort->posZ)
                          - (long double)cosA2 * (long double)lx); // 0x0044af1e-0x0044af30

    int n = fort->targetFortCount1d38;                       // 0x0044af28
    const CFortress *const *tgts = &fort->primaryFortress;   // +0x1c38
    for (int i = 0; i < n; ++i) {                            // 0x0044af3c loop
        const CFortress *t = tgts[i];
        bool incl;
        if (t == NULL) incl = false;
        else if ((fort->flags2e0 & 0x80000u) != 0) incl = true;          // 0x0044af42
        else { uint32_t tf = t->flags2e0;
               incl = (tf & 1u) == 0 || (tf & 2u) != 0; }                // 0x0044af54/59
        if (!incl) continue;
        long double u = (long double)chainX - (long double)t->posX;
        float u_f = (float)u;                                // 0x0044af76 FST rounds
        long double v = (long double)chainZ - (long double)t->posZ;
        long double hyp = x87_fsqrt(u * (long double)u_f + v * v);           // 0x0044af86-88
        if (!(hyp - (long double)t->radius > (long double)maxR)) {       // 0x0044af8c-9b
            fire = 1;
            break;
        }
    }
    if (fire == 0)
        break;                                         // 0x0044afaf-0x0044afb5

    if (*(const uint8_t *)((const uint8_t *)def + 0x224) != 0) { // 0x0044afbb-0x0044afc9
        n = fort->targetFortCount1d3c;                       // 0x0044afcf
        const void *const *tg2 = fort->apTargetFortList2_1c78;
        for (int i = 0; i < n; ++i) {                        // 0x0044afe5 loop
            const CFortress *t = (const CFortress *)tg2[i];
            bool incl;
            if (t == NULL) incl = false;
            else if ((fort->flags2e0 & 0x80000u) != 0) incl = true;      // 0x0044af42-equiv
            else { uint32_t tf = t->flags2e0;
                   incl = (tf & 1u) == 0 || (tf & 2u) != 0; }            // 0x0044affd/b002
            if (!incl) continue;
            long double u = (long double)chainX - (long double)t->posX;
            float u_f = (float)u;                            // 0x0044b02b FST rounds
            long double v = (long double)chainZ - (long double)t->posZ;
            long double hyp = x87_fsqrt(u * (long double)u_f + v * v);       // 0x0044b043-45
            // A991m (verified this session, sed 96950-96990 decomp/strat_all.asm):
            // 0044b023 FLD dword [ECX+0x20c] loads def->losDistFactor20c as RAW
            // float bits (uint32_t in component.h:1713 -> memcpy, NOT an integer
            // conversion); 0044b047 FST dword fills only the scratch slot E-0x18
            // and leaves the 80-bit FSQRT value in ST(0) for the FSUB at
            // 0044b04b - x87expr 0044b055: "compare ([ECX + 0x20c]:float *
            // slot[E-0x10]) with (sqrt(((in1 * slot[E-0x18]) + (in0 * in0))) -
            // [EAX + 0x1c18]:float)". 0044b059 TEST AH,0x1 + 0044b05e JZ clear
            // the flag only when C0 is CLEAR, i.e. side >= hyp-radius ORDERED;
            // for NaN C0 = 1, the flag stays 1 and the walk continues -> use
            // `>=`, not `!(<)`.
            float f20c;
            memcpy(&f20c, &def->losDistFactor20c, 4);         // 0x0044b023 FLD
            long double side = (long double)f20c * (long double)maxR;  // 0x0044b03d FMUL
            if (side >= hyp - (long double)t->radius)         // 0x0044b04b-0x0044b05e
                { fire = 0; break; }                          // ordered >= clears flag
        }
    }
    if (fire == 0)
        break;                                         // 0x0044b076-0x0044b07c
    Fort_RaiseAlertTimerByIndex(fort, 4);                    // 0x0044b082
    int32_t savedSlot = self->curSlot;                       // 0x0044b08d
    self->curSlot = 7;                                       // 0x0044b099
    self->slotData = (BehaviorWord *)((uint8_t *)self + 0x398); // 0x0044b0a3
    BehaviorInitFn *const fireTbl = (BehaviorInitFn *)(uintptr_t)0x00546a88;
    fireTbl[def->fireFnIndex](self, def->fireFnArg,
                              (const float *)def->fireData214, 0); // 0x0044b0c3
    self->curSlot = savedSlot;                               // 0x0044b0ca
    } while (0);
    Net_SetParam(self, self->curSlot);                       // 0x0044b0e1 (2 args)
}

// One scan of Comp_TickBehavior_Perimeter (0x0044ba10): the bit0 block
// (0x0044bb3b first clamp / 0x0044bb85 delta-abs / 0x0044bcda third clamp), the bit1
// block (0x0044bc1d / 0x0044bc67 / 0x0044bcda) and the else block (0x0044bd51 /
// 0x0044bd86 / 0x0044bde1) all have this shape; only the operands and `sgnAdj` differ.
// The x87 stack order is FLD base; FSUB ch; FCOM [0x0053c000]; FLD ST0; [FCHS];
// (bit1: FXCH; FSUB [0x0053bff8]; FXCH); FCOMP [d[4]] - so 0x0044bcbf/0x0044bdc6 test
// the FLD-ST0 copy (the sign selector) against 0, never ad, and the bit1 FXCH block
// adjusts ONLY that copy. `base` = d[2].f / d[3].f / the mid slot, `raw` = &d[2].u /
// &d[3].u / &mid ([E-0x08] dword, 0x0044bbbe/0x0044bcb6/0x0044bdbc).
static void Perim_Scan(Comp *self, long double base, const void *raw, int sgnAdj)
{
    BehaviorWord *d = self->slotData;                        // 0x0044bb3b / 0x0044bc1d / 0x0044bd51
    if (!(d[3].f >= 0.0f)) {                                 // C0 = < 0 OR NaN
        float *ch = &self->animChannel[d[1].i];
        // (M140h-2, replay 0x004d0350 snap 2146) the OLD guard `!(*ch > d[2]) &&
        // !(ch >= 0)` was wrong: the asm TEST AH,0x41 + JZ at 0x0044bb67/6a (bit0),
        // 0x0044bc49/4c (bit1), 0x0044bd68/6b (else) jumps STRAIGHT TO THE STORE when
        // ch > d[2] ordered (GT -> AH&0x41 == 0); the ch-vs-0 test (FCOMP [0x0053c000],
        // C0 = < 0 OR NaN) only decides the ch <= d[2]/unordered cases. So the clamp
        // fires on ch > d[2] OR ch < 0/NaN - a channel above d[2] is wound DOWN to the
        // d[3] +/- d[4] window, which is how 1998 converges the perimeter channel to
        // 0.75 = 1 + d[3](-0.25).
        if (*ch > d[2].f || !(*ch >= 0.0f))                  // 0x0044bb5b-6a / bc3d-4c / bd63-6b
            *ch = (float)((long double)*ch - (long double)1.0f);   // FSUB [0x0053bff8] = 1.0
    }
    d = self->slotData;                                      // 0x0044bb85 / 0x0044bc67 / 0x0044bd86
    float *ch = &self->animChannel[d[1].i];
    long double delta = base - (long double)*ch;
    long double ad = delta;
    if (!(delta >= 0.0L)) ad = -delta;                       // FCHS 0x0044bbae / 0x0044bc90 / 0x0044bdb0
    long double sgn = delta;
    if (sgnAdj && !(d[3].f >= 0.0f))                         // 0x0044bc92-aa, bit1 scan only
        sgn = delta - (long double)1.0f;                     // FSUB [0x0053bff8] on the ST0 copy
    if (!(ad > (long double)d[4].f))                         // FCOMP [ECX+0x10]; TEST AH,0x41
        memcpy(ch, raw, 4);                                  // <= d[4] OR NaN: raw dword store
    else if (!(sgn >= 0.0L))                                 // 0x0044bcbf FCOMP 0: C0
        *ch = (float)((long double)*ch - (long double)d[4].f);   // 0x0044bccc-ce FSUB [ECX+0x10]
    else
        *ch = (float)((long double)d[4].f + (long double)*ch);   // 0x0044bcd3-d6 FLD/FADD [EDX]
    d = self->slotData;                                      // 0x0044bcda / 0x0044bde1
    if (!(d[3].f >= 0.0f)) {
        ch = &self->animChannel[d[1].i];
        if (*ch > d[2].f || !(*ch >= 0.0f))
            *ch = (float)((long double)*ch - (long double)(-1.0f)); // FSUB [0x0053c004] = -1.0
    }
}

// 0x0044ba10 (1360 B, 0x0044ba10..0x0044bf62 RET, __thiscall(Comp *self)): the
// perimeter-sweep behaviour tick. Frame SUB 0xc + 3 pushes (EBX ESI EDI) ->
// ESP = E-0x18; slots: go [E-0x0c], mid [E-0x08] (net out2 too), out3 [E-0x04].
// Authority: go = (energy >= d[0].f) ordered (0x0044ba28-0x0044ba3f), BL =
// dword scriptVelCmd2a8 (0x0044ba4d). Non-authority: Net_GetParam with FIVE
// pushes (self, curSlot, &go, &o2 -> [E-0x04], &o3 -> the [E-0x08] slot,
// 0x0044ba6c; o3's slot is the one reused as mid), BL = (o3 != 0 ? 2 : 0) |
// (o2 != 0 ? 1 : 0) (NEG/SBB/AND/SETNZ idiom 0x0044ba7c-0x0044ba8a: EBX = the
// [E-0x08] value -> AND 0x2, EDX = the [E-0x04] value -> SETNZ -> bit 0).
// mid = float((d[2].f + d[3].f)80 * 0.5f) (0x0044ba9d-ab) FSTP into the [E-0x08]
// slot, re-read as float32 at 0x0044bd3b (compare), 0x0044bd8c (FLD) and
// 0x0044bdbc (raw dword store) -> a volatile float slot (HANDOFF K4). go == 0 skips
// straight to the store tail (0x0044becf with the ran flag EDI = 0).
// When go != 0: authority && dword pad_440 == 0 -> fort->turnThrustBits2ac =
// float(d[5].f * abilityDrain + old) (0x0044bab3-0x0044badc). Then ONE of
//   pad_440 != 0 or BL bit unset -> the "else" scan (0x0044bd2b),
//   BL & 1 -> scan with sound cue 0x4b (0x0044baf9), ran = 1,
//   BL & 2 -> sound + scan variant (0x0044bbca), ran = 1.
// All three scans share the SAME first clamp (0x0044bb3b/bc1d/bd51):
//   if (!(d[3].f >= 0) - < 0 OR NaN, TEST AH,0x1 = C0): ch = anim[d[1].i];
//   if (ch > d[2].f ordered (TEST AH,0x41 JZ -> store at bb7b/bc5d/bd7c)
//       OR !(ch >= 0, C0 = < 0 OR NaN)) ch = float(ch - 1.0f) (1.0 = [0x0053bff8]).
// then a delta-abs block (x87 stack: FSUB, FCOM 0, FLD ST0, [FCHS], FCOMP d[4],
// so 0x0044bcbf/0x0044bdc6 compare the FLD-ST0 copy against 0, NOT ad):
//   bit0  (0x0044bb85): delta = d[2].f - ch; ad = delta (negated iff delta <
//     0 or NaN, FCHS at 0x0044bbae); ad > d[4].f ordered -> ch = ch - d[4] if
//     delta < 0/NaN else ch = d[4] + ch; else ch = raw dword d[2].u (0x0044bbc3).
//   bit1  (0x0044bc67): delta = d[3].f - ch, same FCHS. Extra step the other two
//     do NOT have (0x0044bc92-aa: FLD d[3]; FCOMP 0; FXCH; FSUB [0x0053bff8];
//     FXCH) when !(d[3].f >= 0): it subtracts 1.0 from the FLD-ST0 copy, i.e.
//     from the value the SIGN test at 0x0044bcbf reads; ad itself reaches
//     0x0044bcac FCOMP [ECX+0x10] UNADJUSTED (asm-recheck session 504 - the old
//     C adjusted ad, which flips the raw-store branch; that was the recorded
//     animChannel[1] 0x3f777777 vs 0x3f400000 difference). Raw store = d[3].u.
//   else  (0x0044bd86): delta = mid - ch; store raw mid (slot [E-0x08]).
//     Pre-test of this scan only (0x0044bd3b-4b: FCOMP [ESP+0x10], TEST AH,0x40
//     = C3 = equal OR unordered, JNZ): when ch == mid or unordered the whole
//     first clamp + delta block + third clamp is SKIPPED (JMP to 0x0044be2b).
// then the SAME third clamp (0x0044bcda and 0x0044bde1 are the same shape):
//   unless !(d[3].f >= 0) nothing; else when ch > d[2].f ordered OR
//   ch < 0/NaN: ch = float(ch - (-1.0f)) i.e. += 1 (0x0053c004 = -1.0).
// Then the two spin loops (0x0044be2b, skipped only when go == 0):
//   while (!(anim[d1i] > 1.0f ordered)) ch -= 1.0f   (0x0044be4f loop - the
//     original SPINS FOREVER on a NaN channel; mirrored, do not "fix")
//   when (ch >= 0 ordered): while (ch < 0 or NaN) ch -= -1.0f (0x0044bea1).
// Store tail (0x0044becf): ran -> energy = float(energy - d[0].f) (0x0044bed9)
// and StepAnimChannel(self, &anim[d[6].i], d[6].i, d[9].f, raw d[10].u as
// float, (float*)&d[4], 1) (0x0044bf03); anim[d[12].i] = raw d[13].u
// (0x0044bf14). not ran -> anim[d[6].i] = raw d[11].u (0x0044bf23) and
// anim[d[12].i] = raw d[14].u (0x0044bf36). Always: Net_SetParam(self,
// curSlot, go, BL & 1, BL & 2) raw dwords (0x0044bf54, 5 pushes).
void __thiscall Comp_TickBehavior_Perimeter(Comp *self)
{
    uint32_t go = 0u, o2 = 0u, o3 = 0u, BL;
    BehaviorWord *d = self->slotData;
    if (self->isAuthority != 0) {                            // 0x0044ba18-0x0044ba4d
        go = (self->energy >= d[0].f) ? 1u : 0u;
        memcpy(&BL, &self->fortress->scriptVelCmd2a8, 4);
    } else {
        Net_GetParam(self, self->curSlot, (float *)&go,    // 0x0044ba6c, 5 args
                      (float *)&o2, (float *)&o3);
        BL = (o3 != 0u ? 2u : 0u) | (o2 != 0u ? 1u : 0u);   // 0x0044ba71-0x0044ba8a:
        // EBX = [ESP+0x24] = the [E-0x08] slot (= o3, arg5) -> NEG/SBB/AND 0x2,
        // EDX = [ESP+0x28] = the [E-0x04] slot (= o2, arg4) -> SETNZ -> bit 0.
    }
    volatile float midSlot = (float)(((long double)d[2].f + (long double)d[3].f)
                                     * (long double)0.5f);  // FSTP [ESP+0x10] 0x0044baa9
    const float mid = midSlot;                             // re-read as float32 (K4)
    uint32_t f440;
    memcpy(&f440, self->pad_440, 4);
    int ran = 0;
    if (go != 0u) {                                          // 0x0044baad JZ -> tail
        if (self->isAuthority != 0 && f440 == 0u) {          // 0x0044bab3-0x0044badc
            float old;
            memcpy(&old, &self->fortress->turnThrustBits2ac, 4);
            float nv = (float)((long double)d[5].f * (long double)self->abilityDrain
                               + (long double)old);
            memcpy(&self->fortress->turnThrustBits2ac, &nv, 4);
        }
        if (f440 == 0u && (BL & 1u) != 0u) {                 // 0x0044baf9
            ran = 1;
            if (self->isAuthority != 0 && g_TickInFrame == 0) {   // 0x0044bb08-0x0044bb0f
                CFortress *fort = self->fortress;
                SoundSetChannelPos(g_SoundMgr_5b78c8, 0x4b, fort->posX,
                                   g_DefaultWeatherCamY_589a84, fort->posZ, 0);
            }
        } else if (f440 == 0u && (BL & 2u) != 0u) {          // 0x0044bbca
            ran = 1;
            if (self->isAuthority != 0 && g_TickInFrame == 0) {   // 0x0044bbea-0x0044bbf1
                CFortress *fort = self->fortress;
                SoundSetChannelPos(g_SoundMgr_5b78c8, 0x4b, fort->posX,
                                   g_DefaultWeatherCamY_589a84, fort->posZ, 0);
            }
        }
        // The three scans: bit0 (0x0044bb3b clamp, 0x0044bb85 delta, 0x0044bcda),
        // bit1 (0x0044bc1d, 0x0044bc67, 0x0044bcda) and else (0x0044bd2b pre-test,
        // 0x0044bd51, 0x0044bd86, 0x0044bde1).
        if (f440 == 0u && (BL & 1u) != 0u) {                 // bit0
            d = self->slotData;
            Perim_Scan(self, (long double)d[2].f, &d[2].u, 0);
        } else if (f440 == 0u && (BL & 2u) != 0u) {          // bit1
            d = self->slotData;
            Perim_Scan(self, (long double)d[3].f, &d[3].u, 1);
        } else {                                             // 0x0044bd2b-4b
            d = self->slotData;
            float chv = self->animChannel[d[1].i];
            if (chv < mid || chv > mid)                      // FCOMP mid, TEST AH,0x40 (C3 =
                Perim_Scan(self, (long double)mid,           // equal OR unordered) -> JNZ skips
                    (const void *)&mid, 0);                  // the whole scan
        }
        // spin loops (0x0044be2b); NaN exits the >1 loop (TEST AH,0x41 JNZ) and spins the >=0 loop
        for (;;) {
            d = self->slotData;                              // 0x0044be6f re-load
            float *ch = &self->animChannel[d[1].i];
            if (!(*ch > 1.0f)) break;                        // 0044be4a/78: TEST AH,0x41; JNZ break (<=1.0f or NaN)
            *ch = (float)((long double)*ch - (long double)1.0f);
        }
        for (;;) {
            d = self->slotData;                              // 0x0044beb1 re-load
            float *ch = &self->animChannel[d[1].i];
            if (*ch >= 0.0f) break;                          // C0=0 (>= 0 ordered)
            *ch = (float)((long double)*ch - (long double)(-1.0f));
        }
    }
    d = self->slotData;                                      // 0x0044becf
    if (ran != 0) {
        self->energy = (float)((long double)self->energy - (long double)d[0].f); // 0x0044bed9
        float hi;
        memcpy(&hi, &d[10].u, 4);
        Comp_StepAnimChannel(self, &self->animChannel[d[6].i], d[6].i,
                             d[9].f, hi, (float *)&d[4].u, 1u); // 0x0044bf03
        memcpy(&self->animChannel[d[12].i], &d[13].u, 4);    // 0x0044bf14
    } else {
        memcpy(&self->animChannel[d[6].i], &d[11].u, 4);     // 0x0044bf23
        memcpy(&self->animChannel[d[12].i], &d[14].u, 4);    // 0x0044bf36
    }
    Net_SetParam(self, self->curSlot, (int)go,
                 (int)(BL & 1u), (int)(BL & 2u));            // 0x0044bf54, raw dwords
}

// 0x005221c0 voice-channel queue (msound.cpp:2609 canonical; the macro is not
// visible here). Used at 0x0044925a: thiscall(g_SoundMgr_5b78c8, 0xd0) RET 4.
#define SoundAccumChannelStepSeq \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0)

// Constants M142a re-read 2026-11-25 (Ghidra read_memory 0x0053bf88..0x0053bfd0):
// bf88=-2.0, bf8c=5.0, bf90=5.5, bf94=-1.0, bf98=20.0, bf9c=-10.0, bfa0=-8.0,
// bfa4=1.5, bfa8=-16.0, bfac=0x3c888889, bfb0=0.1, bfb4=0.2, bfb8=-0.2,
// bfbc=-4.0, bfc0=0x3c5a740e, bfc4=3.0, bfc8=1/3.0, bfcc=-10.0. Session 542's
// "1/3.0f at 0x0053bfbc / -10.0f at 0x0053bfc0" (and its -8.0f line, reverted at
// 0x00446c10) read the line 12 bytes LATE; diff_emulate caught both as real
// mismatches on 0x00448ef0 (calls+mem rows, O arg3 = 4.0f from posY(0.0) - (-4.0f)).
static const float k_fMinus4_53bfbc = -4.0f;          // 0x0053bfbc bytes 00 00 80 c0
// M142a (session 536): the hex-float literal must carry 2x the f32 mantissa FIELD
// (the implicit leading 1): field 0x5A740E -> pattern 0xB4E81C. The previous
// "0x1.5A740Ep-7f" transcribed the field digits directly and compiled to f32
// 0x3c2d3a07 = 0.010572 (0.793x of the original) - same trap as k_f251 (see the
// 0x1.20a3d7 note at 0x0044ba10 above). Bytes re-read from the original image via
// Ghidra read_memory 0x0053bf88.. this session: bfbc = 00 00 80 c0 (-4.0),
// bfc0 = 0e 74 5a 3c (0x3c5a740e = 0.0133190f), bfc4 = 00 00 40 40 (3.0).
static const float k_f0p0133_53bfc0 = 0x1.B4E81Cp-7f; // 0x0053bfc0 bytes 0e 74 5a 3c
                                                      // (= 0x3c5a740e, ~1/75)

// 0x00448ef0 (0x00448ef0..0x0044940b RET, __thiscall(Comp *self), plain RET): the
// step-sequence effect tick. Frame SUB 0x28 + PUSH EBX/EBP/ESI/EDI: body ESP = E-0x38;
// the spawn 'm1' POINTER is &E-0x24 (0x00449271 LEA EDX,[ESP+0x18] with the 0x00449269
// PUSH ECX in flight = slot E-0x24, measured by asm.py in session 556; the text here used
// to say &E-0x28), so the triple is {E-0x24 = chainX, E-0x20 = chainY, E-0x1c = chainZ}.
// The FastMath_Cos results are FSTP'd to E-0x28, the dword just BELOW the triple start
// (0x00448ffd cosA2; types 1/2 overwrite it at 0x004490f4/0x0044919a); nothing reads it.
// SoundSetChannelPos (0x004491d9-1f1) passes
// E-0x24, E-0x20, E-0x1c by value and the fail path reads them (chainY = fort->posY -
// (-4.0f): the E-0x20 slot holds fort->posY raw from 0x00448f95 first, FSTP of chainY
// at 0x00449034 overwrites it). Target triple E-0x18/E-0x14/E-0x10, spawn output
// E-0x0C/E-0x08/E-0x04 (all slot names re-confirmed with x87expr.py on the whole
// function, 2026-11-23 session 542).
// NON-AUTHORITY ([ESI+0x624] == 0, 0x004493db): Net_GetParam(self, curSlot, &v);
// animChannel[d[4].i] = v (FSTP, 0x004493fe); RET.
// AUTHORITY: stepCounter (WORD 0x524) != 0 -> AX = 1, else AX = (energy >= abilityDrain
// [0x57c]) ordered (0x00448f10-21: FCOMP + TEST AH,1, C0/NaN -> 0). AX stored to
// stepCounter; AX == 0 -> stop (anim[d4] = 0, stateFlags |= 1, behaviorTick[curSlot]
// = 0, Net_SetParam(self, curSlot), RET 0x00448f38-7b).
// Chain (0x00448f7c, same shape as Oscillate): argA = float(h - (long double)pi * 0.5f)
// FSTP-rounded; cosA = cos(argA) (FSTP E-0x28 = cosA_r); cosH = cos(h);
// chainX = cosH*lx + cosA_r*lz + fort->posX; cosA2 = cos(argA) again (0x00448fef,
// E-0x28 again), cosH2 = cos(h); chainZ = cosH2*lz + fort->posZ - cosA2_r*lx;
// chainY = float(posY + 4.0f) (0x0044901e FSUB [0x0053bfbc], bytes 00 00 80 c0 = -4.0f;
// line re-read 2026-11-25 - session 542's "1/3.0f at bfbc" cited 0x0053bfc8, 12 late).
// Target switch [ESI+0x410] (0x00449038-43 DEC chain; CAttackTarget self->target):
//  1 (0x00449113): obj = target COMPONENT; fort = obj->fortress ([EBX+0x3f0]); the same
//    cos chain with the TARGET fort's heading/posX/posZ and the target comp's localPos
//    [EBX]/[EBX+8]; tgt[0] (0x0044917e FSTP E-0x18, with the 0x00449177 PUSH ECX arg
//    slot in flight: [ESP+0x24] = E-0x18), tgt[1] = the RAW dword tf->posY MOV
//    (0x00449119 PUSH ECX, 0x0044912c MOV ECX,[EDI+0x294], 0x00449132 MOV [ESP+0x28]
//    at ESP=E-0x3c -> E-0x14), tgt[2] (0x004491b9 FSTP E-0x10 after FastMath_Cos popped
//    its arg, shared tail at 0x004491ad; x87expr names 0x004491b9 slot[E-0x10]) - the
//    A991k claim, session 542, verified (the old text put the Z chain in tgt[1]).
//  2 (0x0044906c): obj = the FORTRESS itself (reads +0x20c/+0x1fc/+0x200 off it); chain
//    uses target.pos.x/pos.z (FMUL [ESI+0x418]/[0x420]) instead of localPos; same three
//    stores: posY raw MOV at 0x00449072/79/85 (E-0x14 = tgt[1]), tgt[0] X chain at
//    0x004490d8, Z chain joins the shared tail and lands E-0x10 = tgt[2].
//  3 (0x00449049): raw dword copies: tgt[0] = target.pos.x bits, tgt[1] =
//    g_DefaultWeatherCamY_589a84 ([0x00589a84]), tgt[2] = target.pos.z bits.
//  0 / >= 4 (0x00449043 JNZ 0x004491bd): NOTHING written to E-0x18/E-0x14/E-0x10 - the
//    spawn pointer arg at 0x0044927b and the fail chain at 0x004492f2/0x004492f8 then
//    read unwritten frame slots. Project rule: no unwritten locals - the triple starts
//    at fixed named kStepTargetSlot (0.0f), commented. (Types 1/2 write ALL THREE: the
//    old "tgt[2] never written by types 1/2" was the slot misread A991k corrected.)
// d[6].i-- at 0x004491c3; still > 0 -> straight to the tail (JG 0x0044934e). Else:
// SoundSetChannelPos(g_SoundMgr, 0x60, chainX, chainY, chainZ, 0) (0x004491d9-1f1);
// d[6].i = d[5].i (0x004491f6-1ff); ConsumeWeaponShotEnergyAndReload (0x00449204);
// stepCounter = 0 when the OLD stepCounter was 0 or shotEnergy*0.5f > energy
// ordered, else 1 (0x00449209 CMP word [524],BP; 00449210 JZ -> 00449232 XOR;
// 00449226 TEST AH,0x41 + 00449229 JZ -> strictly-greater also lands on XOR;
// the flag is INVERTED vs the naive reading - caught by diff_emulate runs 189/191);
// when that is 0 and self->fortress == *(CFortress**)g_pCameraController_5bde80 the
// voice cue 0xd0 fires (0x00449240-5a); then
// Comp_SpawnAttachedEffect(self, &{cosResidue, chainX, chainY}, &tgt, 0x005b0edc,
// d[3].i, outPos) (0x0044927f, RET 0x14; the m1 arg = LEA EDX,[ESP+0x18] at 0x00449271
// = &E-0x28 - modelled as selfSlots[4]). Success (0x00449288): p = outPos[0] - chainX,
// FST copy p_r (0x004492a5 FST [E-0x28]), q = outPos[2] - chainZ, d[8].f =
// float(sqrtl(p*p_r + q*q) * (d[1].f * [0x0053bfc0] = 0x3c5a740e = ~0.01333f)) (x87expr
// 2026-11-23 expression; constant bytes re-read 2026-11-25, -10.0f is at 0x0053bfcc).
// Fail (0x004492ea, raw bytes + x87expr re-read): a = chainX - tgt[0], FST a_r
// (E-0x28, one rounded factor), c = chainZ - tgt[2] (both factors unrounded),
// ratio = d[1].f / d[2].f (FDIV in 80-bit), d[8].f = float(sqrtl(a*a_r + c*c) * ratio)
// - the sqrt is over the SUM
// (the old "b = tgt[1]-tgt[2], * sqrtl(d1/d2)" was wrong; diff_emulate run 191
// showed the 1-ULP d[8] copy). Both: when d[8].f > 1.0f
// ordered (FCOMP [0x0053bf70]=1.0f, TEST AH,0x41 JNZ skip - NaN keeps its value)
// force 1.0f (0x00449347). Tail 0x0044934e: animChannel[d[4].i] = RAW d[8] dword
// (0x00449357 MOV EDX,[EAX+0x20]); Net_SetParam(self, curSlot); if d[7].u != 0 it is
// zeroed (0x004493d0) and RET; else anim[d4] = 0, d[8] = 0, stateFlags |= 1, d[6].i =
// 1, behaviorTick[curSlot] = 0, Net_SetParam(self, curSlot) (0x0044937c-cf).
void __thiscall Comp_TickBehavior_StepSequence(Comp *self)
{
    // Target slots unwritten by the original ONLY for type 0/>=4 (all three of
    // E-0x18/E-0x14/E-0x10) - fixed named value instead of unwritten frame memory
    // (0x00449271 reads (const float *)&E-0x18 as the spawn position; the fail
    // chain reads E-0x18/E-0x10 at 0x004492f2/0x004492f8). Types 1/2 write all
    // three (A991k, session 542).
    static const float kStepTargetSlot = 0.0f;
    float tgt[3] = { kStepTargetSlot, kStepTargetSlot, kStepTargetSlot };
    // M142a (session 536): E-0x24/E-0x20/E-0x1c (the chain triple) are ONE addressable
    // frame triple in the original: 0x0044926a/0x00449271 LEA pass &E-0x24 and &E-0x18 as
    // call arguments, and 0x00449290/0x00449296 read [E-0x24]/[E-0x1c] AFTER the spawn
    // CALL. A separate copy of the values breaks that identity: the diff_emulate stub's
    // out-param dword clobbers the original's chainX slot but not the C's chainX
    // (repro 00448ef0 seed 4242: chainX slot 0xc5ce7a1d -> 0x76 on the 1998 side only,
    // instrumented probe this session). The triple IS the spawn m1 argument in C;
    // chainX/Y/Z stay as reference aliases of it.
    float chainSlots[3];
    float &chainX = chainSlots[0], &chainY = chainSlots[1], &chainZ = chainSlots[2];
    float cosResidue;      // the dword at slot E-0x28 (just below the spawn m1 triple
                           // start &E-0x24): FastMath_Cos results are stored there
                           // (0x00448ffd cosA2, types 1/2 overwrite at 0x004490f4/919a)
    BehaviorWord *d = self->slotData;                     // 0x00448f38 (reloaded at each site)

    if (self->isAuthority == 0) {                         // 0x00448efb JZ 0x004493db
        float netVal;
        Net_GetParam(self, self->curSlot, &netVal);      // 0x004493e8 (3 pushes, ADD 0xc)
        memcpy(&self->animChannel[d[4].i], &netVal, 4);   // 0x004493f6-93fe FLD/FSTP, bit copy
        return;
    }

    uint16_t ax = 1;                                      // 0x00448f07 JNZ -> 0x00448f27
    if (self->stepCounter == 0)
        ax = (self->energy >= self->abilityDrain) ? 1 : 0; // 0x00448f10-21 (FCOMP 0x57c;
                                                           // TEST AH,1: < or NaN -> 0)
    self->stepCounter = ax;                               // 0x00448f2f MOV word [524],AX
    if (ax == 0) {                                        // stop, 0x00448f38-7b
        self->animChannel[d[4].i] = 0.0f;                 // 0x00448f41
        self->stateFlags |= 1u;                           // 0x00448f54
        self->behaviorTick[self->curSlot] = 0;            // 0x00448f5d
        Net_SetParam(self, self->curSlot);                // 0x00448f6c
        return;
    }

    CFortress *fort = self->fortress;                     // 0x00448f7c
    long double halfPi = (long double)kPi * (long double)0.5f; // FLD [0x0053bf50] FMUL [0x0053bf5c]
    float argA = (float)((long double)fort->heading - halfPi); // 0x00448f9f-8fa3 FSTP arg
    float cosA = FastMath_Cos(argA);                      // 0x00448fa6 (FSTP E-0x28 = cosA_r)
    long double cosH = FastMath_Cos(fort->heading);      // 0x00448fb6 (long double LOCAL keeps
                                                         // the 80-bit product; note at 1214)
    float lx = self->localPos.x, lz = self->localPos.z;   // FMUL [ESI]/[ESI+8] 0x00448fc1/fcb
    chainX = (float)((long double)cosH * (long double)lx
                     + (long double)cosA * (long double)lz
                     + (long double)fort->posX);          // 0x00448fbb-8fe1 (FSTP E-0x24)
    float cosA2 = FastMath_Cos(argA);                     // 0x00448fef-8ff2 (same arg)
    cosResidue = cosA2;                                   // 0x00448ffd FSTP E-0x28
    long double cosH2 = FastMath_Cos(fort->heading);     // 0x00449002 (long double local kept)
    chainY = (float)((long double)fort->posY
                     - (long double)k_fMinus4_53bfbc);    // 0x00449010 FLD [E-0x20] posY,
                                                          // 0x0044901e FSUB [0x0053bfbc]
                                                          // (= -4.0f -> chainY = posY+4.0)
    chainZ = (float)((long double)cosH2 * (long double)lz
                     + (long double)fort->posZ
                     - (long double)cosA2 * (long double)lx); // 0x00449007-902a
                                                          // (FSTP E-0x1c = the THIRD
                                                          // element of the spawn m1
                                                          // triple, see 0x00449271)
                                                          // 0x00449034 re-FSTPs the
                                                          // posY+4.0 value into E-0x20

    switch (self->target.type) {                          // 0x00449038-43
    case 1: {                                             // 0x00449113: target component
        CFortressComponent *tc = (CFortressComponent *)self->target.obj; // [ESI+0x414]
        CFortress *tf = tc->fortress;                     // 0x00449120 [EBX+0x3f0]
        memcpy(&tgt[1], &tf->posY, 4);                    // 0x00449119 PUSH ECX then
                                                          // 0x0044912c/32: MOV [ESP+0x28]
                                                          // with ESP=E-0x3c -> E-0x14
        float argT = (float)((long double)tf->heading - halfPi); // 0x00449136-140
        float cosT = FastMath_Cos(argT);                  // 0x00449143 (FSTP E-0x28)
        float cosHT = FastMath_Cos(tf->heading);          // 0x00449153
        float lxT = tc->localPos.x, lzT = tc->localPos.z; // FMUL [EBX]/[EBX+8] 0x0044915e/168
        tgt[0] = (float)((long double)cosHT * (long double)lxT
                        + (long double)cosT * (long double)lzT
                        + (long double)tf->posX);         // 0x00449158-17e (FSTP E-0x18)
        float cosT2 = FastMath_Cos(argT);                 // 0x0044918c-18f (E-0x28 again)
        cosResidue = cosT2;                               // 0x0044919a FSTP E-0x28
        float cosH2T = FastMath_Cos(tf->heading);         // 0x0044919f
        tgt[2] = (float)((long double)cosH2T * (long double)lzT
                        + (long double)tf->posZ
                        - (long double)cosT2 * (long double)lxT); // 0x004491a4-1b9
                                                          // (FSTP E-0x10, x87expr)
        break;                                            // tgt[0/1/2] all written
    }
    case 2: {                                             // 0x0044906c: target fortress
        CFortress *tf = (CFortress *)self->target.obj;
        memcpy(&tgt[1], &tf->posY, 4);                    // 0x00449072 PUSH ECX then
                                                          // 0x00449079/85: MOV [ESP+0x28]
                                                          // with ESP=E-0x3c -> E-0x14
        float argT = (float)((long double)tf->heading - halfPi); // 0x00449089-093
        float cosT = FastMath_Cos(argT);                  // 0x00449096 (FSTP E-0x28)
        float cosHT = FastMath_Cos(tf->heading);          // 0x004490a6
        tgt[0] = (float)((long double)cosHT * (long double)self->target.pos.x
                        + (long double)cosT * (long double)self->target.pos.z
                        + (long double)tf->posX);         // FMUL [ESI+0x418]/[0x420] 90b1/0bf,
                                                          // FSTP E-0x18 at 0x004490d8
        float cosT2 = FastMath_Cos(argT);                 // 0x004490e9 (E-0x28 again)
        cosResidue = cosT2;                               // 0x004490f4 FSTP E-0x28
        float cosH2T = FastMath_Cos(tf->heading);         // 0x004490f9
        tgt[2] = (float)((long double)cosH2T * (long double)self->target.pos.z
                        + (long double)tf->posZ
                        - (long double)cosT2 * (long double)self->target.pos.x); // 90fe-1b9
                                                          // (FSTP E-0x10 at 0x004491b9)
        break;
    }
    case 3:                                               // 0x00449049: raw dword copies
        memcpy(&tgt[0], &self->target.pos.x, 4);          // MOV [ESP+0x20],[ESI+0x418]
        tgt[1] = g_DefaultWeatherCamY_589a84;             // MOV [ESP+0x24],[0x00589a84]
        memcpy(&tgt[2], &self->target.pos.z, 4);          // MOV [ESP+0x28],[ESI+0x420]
        break;
    default:                                              // 0x00449043 JNZ: keep fixed slots
        break;
    }

    d = self->slotData;                                   // 0x004491bd
    d[6].i = d[6].i - 1;                                  // 0x004491c3-1c7
    if (d[6].i <= 0) {                                    // 0x004491d0 JG -> tail 0x0044934e
        SoundSetChannelPos(g_SoundMgr_5b78c8, 0x60, chainX, chainY,
                           chainZ, 0);                    // 0x004491d9-1f1 passes the
                                                          // E-0x24/E-0x20/E-0x1c slots
                                                          // BY VALUE (dword MOV+PUSH)
        d = self->slotData;                               // 0x004491f6
        d[6].i = d[5].i;                                  // 0x004491fc-1ff
        CFortressComponent_ConsumeWeaponShotEnergyAndReload(self); // 0x00449204
        uint16_t ax2 = 1;                                 // 0x0044922b MOV EAX,1 arm:
        if (self->stepCounter == 0 ||                     // 0x00449209 CMP word [524],BP;
            self->shotEnergy * 0.5f > self->energy)       // 0x00449210 JZ -> 00449232 XOR;
            ax2 = 0;                                      // 0x00449229 JZ when STRICTLY
                                                          // GREATER (TEST AH,0x41 = C3|C0
                                                          // == 0) - the flag is INVERTED
                                                          // vs intuition: stepCounter = 0
                                                          // means "range exceeded"; NaN
                                                          // keeps ax2 = 1 (C0=1 arm 0044922b)
        self->stepCounter = ax2;                          // 0x00449237
        if (ax2 == 0 &&                                   // 0x0044923e JNZ 0x0044925f
            self->fortress == *(CFortress *const *)g_pCameraController_5bde80)
            SoundAccumChannelStepSeq(g_SoundMgr_5b78c8, 0xd0); // 0x00449240-5a
        // M142a (session 536): the 1998 body never writes E-0xc..E-0x4 before the CALL -
        // the callee fills all three (that is what success means). The harness's spawn
        // stub only writes ONE dword per stack-pointer argument, so an uninitialized
        // C[1]/C[2] would feed frame residue of each compiler into the sqrt (the real
        // exe's callee overwrites all three: no in-game behaviour change).
        float outPos[3] = { kStepTargetSlot, kStepTargetSlot, kStepTargetSlot };
        // m1 POINTER = &E-0x24: the LEA at 0x00449271 is `LEA EDX,[ESP+0x18]` (slot
        // E-0x24 entry-based, one PUSH in flight: outPos at 0x00449269) and EDX is the
        // last PUSH before CALL 0x00449be0 = arg1; `LEA ECX,[ESP+0x24]` at 0x0044926a is
        // slot E-0x18 entry-based = the tgt triple, pushed at 0x0044927b (arg2). The
        // callee's pos triple IS the chainSlots array (M142a-536 alias above; M137c
        // session 556 first moved it off the selfSlots[4] copy). cosResidue keeps the
        // E-0x28 stores as documentation only.
        (void)cosResidue;
        int spawned = Comp_SpawnAttachedEffect(           // 0x0044927f, RET 0x14
            self, (int)(uintptr_t)&chainSlots[0], (const float *)&tgt[0],
            0x005b0edc, (int)d[3].u, outPos);
        if (spawned != 0) {                               // 0x00449286 JZ -> fail
            // M142a (session 536) PAIRING FIX - the session-535 note had the two outPos
            // elements SWAPPED. x87expr 0x00449288-0x004492cd this session:
            //   004492a5 slot[E-0x28] = (slot[E-0xc] - slot[E-0x24]);
            //   004492c3 slot[E-0x28] = sqrt((((slot[E-0xc] - slot[E-0x24]) * slot[E-0x28])
            //            + ((slot[E-0x4] - slot[E-0x1c]) * (slot[E-0x4] - slot[E-0x1c]))));
            // outPos = E-0xc..E-0x4 (arg5 pushed at 0x20017ff0 = E-0xc), chain triple =
            // E-0x24..E-0x1c, so u = outPos[0] - chainX (the rounded-multiply term: 928c
            // FLD [E-0xc], 9290 FSUB [E-0x24], 92a5 FST, 92ad FMUL [E-0x28]) and v =
            // outPos[2] - chainZ (squared PURE: 9288 FLD [E-0x4], 9294 FXCH, 9296 FSUB
            // [E-0x1c], 92b3 FMUL ST2); FADDP 92bf, FSQRT 92c1 in f80, d[1].f*[0053bfc0]
            // at 92a0+92b7, FMULP the UNROUNDED sqrt at 92c9, FSTP [EAX+0x20] at 92cd.
            // Instrumented seed-4242 replay (scratch/tmp.py, this session): 1998 u =
            // [E-0xc](0x76 stub dword) - [E-0x24](0x76 stub-clobbered chainX) = 0 exactly,
            // s = chainZ^2, d8 = 0x265; the swapped C pairing gave u = 0 - (-6607.30) and
            // s = chainX^2 + chainZ^2, d8 = 0x3c9. Both engines' traces agree with the
            // expression above.
            long double u = (long double)outPos[0] - (long double)chainX; // 928c + 9290
            volatile float ur = (float)u;                 // 92a5 FST (E-0x28)
            long double v = (long double)outPos[2] - (long double)chainZ; // 9288 + 9296
            d = self->slotData;                           // 0x0044929a
            d[8].f = (float)(x87_fsqrt(u * (long double)ur + v * v)     // 0x004492a0-2c1
                           * ((long double)d[1].f * (long double)k_f0p0133_53bfc0)); // 92b7/c9
        } else {
            long double a = (long double)chainX - (long double)tgt[0]; // 0x004492ee FLD
                              // chainX, 0x004492f2 FSUB -> chainX - tgt[0]
            long double c = (long double)chainZ - (long double)tgt[2]; // 0x004492ea FLD
                              // chainZ, 0x004492f8 FSUB [E-0x10] -> chainZ - tgt[2]
                              // (NOT tgt[1]-tgt[2]; x87expr: (slot[E-0x1c] - slot[E-0x10]))
            volatile float ar = (float)a;                 // 0x00449307 FST (E-0x28)
            d = self->slotData;                           // 0x004492fc
            long double ratio = (long double)d[1].f
                              / (long double)d[2].f;      // 0x00449302 FLD d[1].f,
                              // 0x00449315 FDIV [EAX+8] in 80-bit (NOT sqrtl of the ratio)
            d[8].f = (float)(x87_fsqrt(a * (long double)ar + c * c) * ratio);
                              // 0x0044930f FMUL [E-0x28]: a has one rounded factor;
                              // 0x0044931a FMUL ST2: both c factors unrounded;
                              // 0x00449320 FSQRT over the SUM; 0x00449328 FMULP
                              // ratio*sqrt; 0x0044932c FSTP f32 (one rounding)
        }
        if (d[8].f > 1.0f)                                // 0x004492d8-2e8 / 0x00449337-345
            d[8].f = 1.0f;                                // 0x00449347 (NaN keeps value)
    }

    d = self->slotData;                                   // 0x0044934e
    memcpy(&self->animChannel[d[4].i], &d[8].u, 4);       // 0x00449354-5a RAW dword store
    Net_SetParam(self, self->curSlot);                    // 0x00449369
    d = self->slotData;                                   // 0x0044936e
    if (d[7].u != 0) {                                    // 0x00449377 JNZ 0x004493d0
        d[7].u = 0;                                       // 0x004493d0
        return;
    }
    self->animChannel[d[4].i] = 0.0f;                     // 0x00449384
    d[8].u = 0;                                           // 0x00449391
    self->stateFlags |= 1u;                               // 0x004493a0
    d[6].i = 1;                                           // 0x004493a8
    self->behaviorTick[self->curSlot] = 0;                // 0x004493b1
    Net_SetParam(self, self->curSlot);                    // 0x004493c0
}

// 0x00446fa0 (524 B, 0x00446fa0..0x004471ab RET, __thiscall(Comp *self), plain
// RET - NOT the ~0x12c0 B the pack estimated: the code from LAB_004471b0 on is
// a different function): the two-param animation tick. Frame SUB 0x18 + PUSH
// EBX/ESI/EDI: body ESP = E-0x24; flag int E-0x18 ([ESP+0xc]); vel float
// E-0x14; cos scratch E-0x10; chainX E-0x0C; chainZ E-0x04.
// flag: authority ([ESI+0x624] != 0): (energy >= d[0].f) ordered else 0
// (0x00446fbd-6fd2: FCOMP + TEST AH,1 - < or NaN -> 0); non-authority:
// Net_GetParam(self, curSlot, &flag) (0x00446fe5, 3 pushes, ADD 0xc).
// flag != 0 (0x00446ff7): Comp_StepAnimChannel(self, &animChannel[3], 3, 0.0f,
// 1.0f, &vel, 1u) with vel = FLOAT at model+0x0a (0x00447003 MOV EDX,[EAX+0xa];
// component.h:0x0d8 "model hierarchy; float scale at +0x0a (unaligned)"); then
// (self, &animChannel[5], 5, <current animChannel[5] as lo>, 1.0f, &vel, 0u)
// (0x00447020-3d - E-0x14 keeps the same bits, the callee may write through the
// pointer, mirrored by reusing one variable). Then energy -= d[0].f
// (0x0044704e-57). Chain (same shape as Oscillate; scratch/tmp.py replay of
// 0x0044705d-70f6 THIS session): argA = float(h - (long double)pi*0.5f); cosA =
// cos(argA) (FSTP E-0x10); cosH = cos(h); chainX = cosH*lx + cosA_r*lz +
// fort->posX (FSTP E-0x0C at 0x004470bd); the unrounded 80-bit (h - pi/2) is
// kept on the stack and FSTP'd at 0x004470c1 -> cosA2 = cos(argA) again; cosH2
// = cos(h); chainZ = cosH2*lz + fort->posZ - cosA2_r*lx (FSTP E-0x04 at
// 0x004470f6). Fortress-list walk (head g_pEntityListHead_574c80, +0 next;
// skipped when 0, 0x004470ec-70fa): per node dx = chainX - node->posX,
// dz = chainZ - node->posZ, FST copy dx_r (0x0044711d E-0x10),
// hyp = sqrtl(dx*dx_r + dz*dz) (dx term u*FST(u), dz term pure; checked with
// tools/scripts/x87expr.py 0x00447105, same shape as the Proximity twins
// 0x0044af60/0x0044b020), and when NOT (hyp - node->radius > d[1].f) ordered (0x00447139-47
// FCOMP + TEST AH,0x41, JZ skip - NaN takes the store branch):
// node->controlsLocked1c34 = 8 (0x00447149; EDX is fixed 0x8 at 0x00447100 and
// NEVER increments - mirrored), node->f244/velX23c/velZ240 = 0
// (0x0044714f-5b). flag == 0 (0x00447169): stateFlags |= 1, animChannel[3] =
// animChannel[5] = 0, behaviorTick[curSlot] = 0, falls through. Common tail:
// Net_SetParam(self, curSlot, flag-int) (0x0044719d); POP/RET.
void __thiscall Comp_TickBehavior_TwoParam(Comp *self)
{
    BehaviorWord *d = self->slotData;                     // 0x00446fb7
    int flag;
    if (self->isAuthority != 0)
        flag = (self->energy >= d[0].f) ? 1 : 0;          // 0x00446fc7 (TEST AH,1: < / NaN -> 0)
    else
        Net_GetParam(self, self->curSlot, (float *)&flag); // 0x00446fe5

    if (flag != 0) {                                      // 0x00446ff1 JZ -> 0x00447169
        float velSlot;
        memcpy(&velSlot, self->model + 0x0a, 4);          // 0x00447003 MOV EDX,[EAX+0xa] (float)
        Comp_StepAnimChannel(self, &self->animChannel[3], 3, 0.0f, 1.0f,
                             &velSlot, 1u);               // 0x0044701b
        Comp_StepAnimChannel(self, &self->animChannel[5], 5, self->animChannel[5],
                             1.0f, &velSlot, 0u);         // 0x0044703d (lo = chan's current value)
        d = self->slotData;                               // 0x00447042
        CFortress *fort = self->fortress;                 // 0x00447048
        self->energy = (float)((long double)self->energy
                               - (long double)d[0].f);    // 0x0044704e-57 FSTP [ESI+0x558]
        long double halfPi = (long double)kPi * (long double)0.5f; // FLD [0x0053bf50] FMUL [0x0053bf5c]
        float argA = (float)((long double)fort->heading - halfPi); // 0x00447069-7073 FSTP arg
        float cosA = FastMath_Cos(argA);                  // 0x00447076 (FSTP E-0x10 at 7081)
        float cosH = FastMath_Cos(fort->heading);         // 0x00447086
        float lx = self->localPos.x, lz = self->localPos.z; // FMUL [ESI]/[ESI+8] 0x00447091/09b
        float chainX = (float)((long double)cosH * (long double)lx
                             + (long double)cosA * (long double)lz
                             + (long double)fort->posX);  // 0x0044708b-70bd (FADDP ST2/FADD posX)
        float cosA2 = FastMath_Cos(argA);                 // 0x004470c1-0c4 (2nd FSTP of the same
                                                          // 80-bit h - pi/2 -> identical arg float)
        float cosH2 = FastMath_Cos(fort->heading);        // 0x004470d4
        float chainZ = (float)((long double)cosH2 * (long double)lz
                              + (long double)fort->posZ
                              - (long double)cosA2 * (long double)lx); // 0x004470d9-70f6
        for (CFortress *node = g_pEntityListHead_574c80; node != NULL;
             node = node->next) {                         // 0x004470ec-7165
            long double dx = (long double)chainX - (long double)node->posX;  // 0x00447109-710d
            long double dz = (long double)chainZ - (long double)node->posZ;  // 0x00447113-7115
            float dx_r = (float)dx;                       // 0x0044711d FST (E-0x10): ST0 is dx
                                                          // after the FXCH at 0x0044711b
            long double hyp = x87_fsqrt(dx * (long double)dx_r
                                    + dz * dz);           // 0x00447127-7135 (x87expr.py 0x00447105)
            if (!((hyp - (long double)node->radius) > (long double)d[1].f)) {
                                                        // 0x00447137-7147 (NaN -> store branch)
                node->controlsLocked1c34 = 8;             // 0x00447149 (EDX fixed 0x8, no INC)
                node->f244 = 0;                           // 0x0044714f
                node->velX23c = 0;                        // 0x00447155
                node->velZ240 = 0;                        // 0x0044715b
            }
        }
    } else {
        self->stateFlags |= 1u;                           // 0x00447175
        self->animChannel[3] = 0.0f;                      // 0x00447177
        self->animChannel[5] = 0.0f;                      // 0x0044717d
        self->behaviorTick[self->curSlot] = 0;            // 0x00447189
    }
    Net_SetParam(self, self->curSlot, flag);              // 0x0044719d (3 pushes, ADD 0xc)
}

} // namespace

// M142l-2 chunk 1: the 14 tick LABs above are the "component.cpp" rows of
// docs/lifted_code_audit.md section 5 that already had rebuilt bodies (written
// for the standalone exe in M127d/M142, diff_emulate-swept in M142a - 0x00446c10
// and 0x00448ef0 got their src fixes there). Hooking them here makes the proxy
// DLL patch the 1998 LABs too, and lift_asm.py no longer lifts those roots.
// Sig bytes read from original/strat.exe this session (scratch/check.py).
RE_REPLACE_SIG(0x00446860, Comp_TickBehavior_Compass, "component", "83ec105356");
RE_REPLACE_SIG(0x00446c10, Comp_TickBehavior_Oscillate, "component", "83ec405355");
RE_REPLACE_SIG(0x00446fa0, Comp_TickBehavior_TwoParam, "component", "83ec185356");
RE_REPLACE_SIG(0x00448ef0, Comp_TickBehavior_StepSequence, "component", "83ec285355");
RE_REPLACE_SIG(0x00449900, Comp_TickBehavior_Actuator, "component", "51568bf157");
RE_REPLACE_SIG(0x0044a540, Comp_TickBehavior_DualSensor, "component", "83ec10568b");
RE_REPLACE_SIG(0x0044aaf0, Comp_TickBehavior_ThreeAxis, "component", "51568bf18b");
RE_REPLACE_SIG(0x0044ad10, Comp_TickBehavior_TwoChannel, "component", "83ec185355");
RE_REPLACE_SIG(0x0044ba10, Comp_TickBehavior_Perimeter, "component", "83ec0c5356");
RE_REPLACE_SIG(0x0044c5e0, Comp_TickBehavior_Cyclic, "component", "83ec08568b");
RE_REPLACE_SIG(0x0044ca90, Comp_TickBehavior_Periodic, "component", "83ec0c5355");
RE_REPLACE_SIG(0x0044d080, Comp_TickBehavior_DualSequence, "component", "83ec10568b");
RE_REPLACE_SIG(0x0044d330, Comp_TickBehavior_TimedPulse, "component", "8b81d40100");
RE_REPLACE_SIG(0x0044dac0, Comp_TickBehavior_Proximity, "component", "83ec08a1d0");

// ============================================================================
// M142l-2 Batch B: component-region section-5 LABs that had no rebuild yet.
// Each body written from decomp/strat_all.asm read THIS session (line ranges in
// the comments). The behaviour types in the kBehaviorInit table (0x005477e8..)
// that earlier milestones never catalogued get neutral Comp_*_Type<slot> names
// unless the body makes the role obvious (recorded in RE_NOTES as canonical).
// ============================================================================
namespace {

// 0x0044abc0 (76 B, LAB_0044abc0..0x0044ac0c RET 0xc; asm 96646-96663), table slot
// 0x005477f8 (kBehaviorInit + 4 = behaviour type 4). Named ChannelRelay: its tick
// relays/copies anim channels. thiscall ECX=self + 3 stack dwords, RET 0xc; only
// stack arg 0 ([ESP+0x4]) is used, as the preset index.
void __thiscall Comp_InitBehavior_ChannelRelay(Comp *self, int32_t preset, uint32_t, uint32_t)
{
    self->behaviorTick[self->curSlot] = kTickChannelRelay;   // 0x0044abc0-c6
    BehaviorWord *d = self->slotData;                        // 0x0044abd1
    d[0].i = preset;                                         // 0x0044abd7-db MOV EAX,[ESP+0x4]
    // preset table 0x005483d0, 10-byte entries, bytes as int8 (0x005483d0 has no
    // globals.h name (gen_data does not know it), so the raw VA is loaded here).
    const int8_t *t = (const int8_t *)(uintptr_t)0x005483d0;
    d[1].i = (int32_t)(int8_t)t[10 * d[0].i + 1];            // 0x0044abdd-eb LEA 5n; MOVSX [10n+0x5483d1]
    d[2].i = (int32_t)(int8_t)t[10 * d[0].i + 0];            // 0x0044abf3-ff MOVSX [10n+0x5483d0]
}
RE_REPLACE_SIG(0x0044abc0, Comp_InitBehavior_ChannelRelay, "component", "8b81d80300");

// 0x0044ac10 (102 B, LAB_0044ac10..0x0044ac75 plain RET; asm 96664-96699), the
// ChannelRelay tick: d[0]=preset index, d[1]=entry count (TEST/JLE -> skip when <=0),
// d[2]=source channel. Entry i (i in [0,count)): target channel = int8 byte 2 of the
// 10-byte preset entry, mode = int8 byte 6. mode 0 -> raw dword copy 0x0044ac5f-66;
// mode 1 -> invert (0x0044ac49-56, x87expr.py 0x0044ac10:
//   "0044ac56 [ECX + EDX*0x4 + 0xdc]:float = (g_0053bff8:float - [ECX + EDI*0x4 + 0xdc]:float)",
//   0x0053bff8 = 1.0f); any other mode -> no-op (SUB 0 / JZ, DEC / JNZ at 0x0044ac41-47).
void __thiscall Comp_TickBehavior_ChannelRelay(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x0044ac10
    const int8_t *t = (const int8_t *)(uintptr_t)0x005483d0;
    int32_t count = d[1].i, src = d[2].i;                    // 0x0044ac1a / 0x0044ac1e
    for (int32_t i = 0; i < count; ++i) {                    // 0x0044ac21-23, 0x0044ac6e-70
        int32_t n = 10 * d[0].i + i;                         // 0x0044ac2b-30 LEA EDX=5n; LEA EAX=ESI+EDX*2
        int32_t dst = (int32_t)(int8_t)t[n + 2];             // 0x0044ac33 MOVSX EDX,[0x5483d2+n]
        int32_t mode = (int32_t)(int8_t)t[n + 6];            // 0x0044ac3a MOVSX EAX,[0x5483d6+n]
        if (mode == 0)
            self->animChannel[dst] = self->animChannel[src]; // 0x0044ac5f-66 dword copy (raw, K4)
        else if (mode == 1)
            self->animChannel[dst] = 1.0f - self->animChannel[src]; // 0x0044ac49-56 (0x0053bff8)
    }
}
RE_REPLACE_SIG(0x0044ac10, Comp_TickBehavior_ChannelRelay, "component", "8b81d40100");

// 0x0044dd70 (3 B code + 0x90 pad to 0x0044dd80, bytes c2 0c 00 90; asm 100299-300):
// the do-nothing table handler - RET 0xc only. kBehaviorInit slots 17..50/52..63 and
// fire-handler table 0x00546a88 slots 20..54 all point here (RE_NOTES M136t chunks
// 3/5). The original does not touch EAX; an empty 3-arg thiscall body compiles to
// "ret 0xc" with no register writes (objdump of the built object checked). W7 rule
// (b) exception applies: fn_size 3, patched bytes dd73-74 are 0x90 pad, and
// strat_all.asm has no code reference into 0x0044dd71..75 (grep this session: only
// the LAB line itself).
static void __attribute__((thiscall)) Comp_DefaultTableHandler(Comp *self, uint32_t, uint32_t,
                                                               uint32_t) { (void)self; }
RE_REPLACE_SIG(0x0044dd70, Comp_DefaultTableHandler, "component", "c20c009090");

// 0x00449760 (28 B, LAB_00449760..0x0044977c, thiscall + 3 stack dwords RET 0xc;
// asm 95276-95282): fire-handler table 0x00546a88 slot 17. When its third stack
// arg is 0 it arms the one-shot muzzle-flash tick; anything else returns untouched.
void __thiscall Comp_FireHandler_17(Comp *self, uint32_t, uint32_t, uint32_t arg3)
{
    if (arg3 == 0)
        self->behaviorTick[self->curSlot] = kTickMuzzleFlash; // 0x00449768-76
}
RE_REPLACE_SIG(0x00449760, Comp_FireHandler_17, "component", "8b44240c85");

// 0x00449780 (86 B, LAB_00449780..0x004497d5 RET, thiscall ECX only; asm 95283-95306):
// one-shot effect tick armed by fire handler 17 (muzzle flash): ask for muzzle
// sockets 1 and 2, run the attached-effect spawner from muzzle 1 (the original
// passes the ADDRESS of the second muzzle triple in the int 'type' slot - the same
// class of oddity as Comp_TickBehavior_OscillateSpawn at 0x00448720; A924u audit fix:
// it is m2, not m1+2. Frame: SUB ESP,0x24 + PUSH ESI -> ESP = E-0x28, so 0x00449792
// `LEA ECX,[ESP+0x10]` and 0x004497b3 `LEA ECX,[ESP+0x1c]` (after the three pushes at
// 0x004497a8-ae, ESP = E-0x34) both name the SAME cell E-0x18 = m2, while m1+2 would
// be E-0x1c), arg3 = the 0x005b0edc def constant, arg4 = 0x47c35000 (float 100000.0f),
// and clear behaviorTick[curSlot] so the slot stops ticking. outPos (stack E-0xc) is
// written by the spawner.
void __thiscall Comp_TickBehavior_MuzzleFlash(Comp *self)
{
    float m1[3], m2[3], outPos[3];                          // 0x00449780 locals E-0x24/0x18/0xc
    CFortressComponent_GetMuzzleWorldPosition(self, 1, m1); // 0x00449783-8d (RET 8)
    CFortressComponent_GetMuzzleWorldPosition(self, 2, m2); // 0x00449792-9b (result unused)
    Comp_SpawnAttachedEffect(self, (int)(uintptr_t)m2, m1,
                             0x005b0edc, 0x47c35000, outPos);// 0x004497a0-bb (RET 0x14)
    self->behaviorTick[self->curSlot] = 0;                  // 0x004497c0-c6
}
RE_REPLACE_SIG(0x00449780, Comp_TickBehavior_MuzzleFlash, "component", "83ec248d44");

// 0x0044da10 (20 B, LAB_0044da10..0x0044da24, thiscall + 3 stack dwords RET 0xc;
// asm 100045-100049): kBehaviorInit slot 15 init (behaviour never catalogued; named
// by table slot). Arms its tick and nothing else; all three stack args unused.
void __thiscall Comp_InitBehavior_Type15(Comp *self, uint32_t, uint32_t, uint32_t)
{
    self->behaviorTick[self->curSlot] = kTickType15;        // 0x0044da10-21
}
RE_REPLACE_SIG(0x0044da10, Comp_InitBehavior_Type15, "component", "8b81d80300");

// 0x0044da30 (16 B + 0x90 pad, LAB_0044da30..0x0044da43 RET, thiscall ECX only;
// asm 100050-100055): the Type15 tick (also referenced by the 0x00566480 net-state
// handler table): on this machine (isAuthority +0x624 != 0) set stepCounter (+0x524
// WORD) to 1. Non-authority: nothing.
void __thiscall Comp_TickBehavior_Type15(Comp *self)
{
    if (self->isAuthority != 0)                             // 0x0044da30-38
        self->stepCounter = 1;                              // 0x0044da3a MOV word [ECX+0x524],1
}
RE_REPLACE_SIG(0x0044da30, Comp_TickBehavior_Type15, "component", "8b81240600");

// 0x00449410 (153 B, LAB_00449410..0x004494a6 RET 0xc; asm 95055-95085): fire-handler
// table 0x00546a88 slot 16. Non-zero third stack arg -> return unchanged. Otherwise
// arms tick Comp_TickBehavior_RotaryGun (0x004494b0, rebuilt below in this chunk),
// clears stateFlags bit 0
// (AND AL,0xfe) and fills slotData: [0]=0, [1].f = modelScale * 3.0f (0x0053bfc4 =
// 40 40 00 00, Ghidra read_memory THIS session), [2].f = modelScale * p[0].f,
// [5].i = ftol(p[1].f) (CALL 0x005283d0), [3]=[4]=0. x87expr.py 0x00449410:
//   0044945f [EAX + 0x4]:float = ([EDX + 0xa]:float * g_0053bfc4:float)
//   00449477 [EDX + 0x8]:float = ([ECX + 0xa]:float * [EAX]:float)
void __thiscall Comp_FireHandler_16(Comp *self, uint32_t, const float *p, uint32_t arg3)
{
    if (arg3 != 0)
        return;                                             // 0x00449414-19
    self->behaviorTick[self->curSlot] = kTickRotaryGun;     // 0x0044941f-2f
    self->stateFlags &= ~1u;                                // 0x00449430-3e AND AL,0xfe
    BehaviorWord *d = self->slotData;
    d[0].i = 0;                                             // 0x00449444
    d[1].f = ModelScale(self) * 3.0f;                       // 0x0044944a-5f (0x0053bfc4)
    d[2].f = ModelScale(self) * p[0];                       // 0x00449462-77
    d[5].i = Comp_Ftol(p[1]);                               // 0x0044947a-88 CALL 0x005283d0 __ftol
    d[3].i = 0;                                             // 0x00449491
    d[4].i = 0;                                             // 0x0044949e
}
RE_REPLACE_SIG(0x00449410, Comp_FireHandler_16, "component", "8b44240c56");

// 0x004494b0 (680 B, LAB_004494b0..0x00449757, SUB ESP,0x34 + 2 pushes, plain RET): the
// tick Comp_FireHandler_16 arms - a 6-turret rotary gun. The 1998 prologue fills twelve
// stack ints, i.e. two 6-entry tables indexed by d[4] (the turret):
//   turretChannel[6] = {2,3,4,5,7,6} (0x004494c0-0x00449500) and
//   turretSocket[6]  = {2,7,6,5,4,3} (0x004494db-0x00449510).
// d = slotData (handler 16 wrote {0, ms*3.0f, ms*p0, 0, 0, ftol(p1)}):
//   d[0] = channel reset value (float, 0.0f), d[1] = charge target (ms*3.0f),
//   d[2] = charge step (ms*p0), d[3] = phase (0 fire, 1 charge, 2 cooldown),
//   d[4] = turret index, d[5] = cooldown start, d[6] = live cooldown counter.
// Phase switch on d[3] (0x004494e3-0x00449522):
//   2 (0x00449528): d[6]--; while d[6] != 0 RET. At 0: d[4] = (d[4]+1) mod 6, d[3] = 0,
//     RET.
//   other-than-0/1/2 (0x00449522 JNZ): RET.
//   0 (0x00449562): authority runs the aim block (below) and calls
//     CFortressComponent_SpawnWeaponProjectile(self, turretSocket[d[4]], 0.0f, 0)
//     (0x004496cb-d0); then d[3]++ on BOTH paths (0x004496d5) and falls into the tail.
//   1 (0x0044951b JZ): straight to the tail.
// Tail (0x004496de): compare animChannel[turretChannel[d[4]]] with d[1].f (004496f2
// FCOMP + TEST AH,1 + JZ): if the channel is NOT below d[1] (ordered >=) ->
// animChannel[turretChannel[d[4]]] = d[0] raw dword, d[3]++, d[6] = d[5], RET.
// Otherwise StepAnimChannel(channel, turretChannel[d[4]], fMin = d[0].f, fMax = d[1].f,
// pVel = &local copy of d[2], wrap 0) at 0x00449703-2a, RET.
void __thiscall Comp_TickBehavior_RotaryGun(Comp *self)
{
    static const int32_t turretChannel[6] = {2, 3, 4, 5, 7, 6}; // 0x004494c0-0x00449500
    static const int32_t turretSocket[6]  = {2, 7, 6, 5, 4, 3}; // 0x004494db-0x00449510
    BehaviorWord *d = self->slotData;                           // 0x004494c8
    switch (d[3].i) {                                           // 0x004494e3 [EAX+0xc]
    case 2:                                                     // cooldown 0x00449528
        d[6].i = d[6].i - 1;                                    // 0x0044952b
        d = self->slotData;                                     // 0x0044952f
        if (d[6].i != 0) return;                                // 0x00449538 JNZ
        d[4].i++;                                               // 0x00449541 INC
        d = self->slotData;                                     // 0x00449545
        if (d[4].i == 6) d[4].i = 0;                            // 0x0044954b-50 CMP 6
        self->slotData[3].i = 0;                                // 0x00449559
        return;
    case 0:                                                     // fire 0x00449562
        if (self->isAuthority != 0) {
            CFortress *fort = self->fortress;                   // 0x0044956e
            self->target.pos.y = fort->posY;                    // 0x00449574-7a [41c] = 0x294
            // cos1 = FastMath_Cos(heading - pi/2), arg rounded by the FSTP at 00449597:
            float cos1 = FastMath_Cos((float)((long double)fort->heading
                                              - (long double)kPi * 0.5L));
            float cos2 = FastMath_Cos(fort->heading);           // 0x004495aa
            // 004495c5 x87expr: [ESI + 0x418] = ((cos2 * [ESI]) + (cos1 * [ESI + 0x8]))
            //                             + [EDI + 0x1fc]
            self->target.pos.x = (float)((long double)cos2 * (long double)self->localPos.x
                                         + (long double)cos1 * (long double)self->localPos.z
                                         + (long double)fort->posX);
            float cos3 = FastMath_Cos((float)((long double)fort->heading
                                              - (long double)kPi * 0.5L)); // 0x004495e4
            float cos4 = FastMath_Cos(fort->heading);           // 0x004495f4
            // 0044960e x87expr: [ESI + 0x420] = ((cos4 * [ESI + 0x8]) + [EDI + 0x200])
            //                             - (cos3 * [ESI])
            self->target.pos.z = (float)((long double)cos4 * (long double)self->localPos.z
                                         + (long double)fort->posZ
                                         - (long double)cos3 * (long double)self->localPos.x);
            // 00449637 x87expr: slot[E-0x34] = ((pi * g_0053bfc8) * int([ECX + 0x10]))
            //                             + [EDX + 0x20c];  g_0053bfc8 = 0.33333334f
            long double aim = (long double)kPi * (long double)0.33333334f;
            aim = aim * (long double)self->slotData[4].i;
            aim = aim + (long double)fort->heading;
            float aimf = (float)aim;                            // FSTP before the cos call
            float cos5 = FastMath_Cos(aimf);                    // 0x00449640
            // 0044966b x87expr: [ESI + 0x41c] = ([ESI + 0x41c] - g_0053bfd0);
            // g_0053bfd0 = -0.5f -> posY ring offset + 0.5
            self->target.pos.y = (float)((long double)self->target.pos.y - (long double)-0.5f);
            // 00449672 x87expr: [ESI + 0x420] = ([ESI + 0x420]
            //                    - ((cos5 * g_0053bf58) * g_0053bfcc));
            // g_0053bf58 = 2.51f, g_0053bfcc = -10.0f (ring radius 25.1, +z)
            self->target.pos.z = (float)((long double)self->target.pos.z
                                         - ((long double)cos5 * (long double)2.51f)
                                         * (long double)-10.0f);
            // A924t block read (this session): the minuend is the FSTP'd FLOAT at
            // [ESP+0x8] (0x00449684 `d86c240c FSUBR dword ptr [ESP + 0xc]`, the same cell
            // the 0x00449637 FSTP wrote and the 0x0044963b MOV/PUSH pair fed to cos5), not
            // the 80-bit `aim`.
            float cos6 = FastMath_Cos((float)((long double)aimf - (long double)kPi * 0.5L)); // 0x0044968b
            // 004496c0 x87expr: [ESI + 0x418] = ([ESI + 0x418]
            //                    - ((cos6 * g_0053bf58) * g_0053bfcc))
            self->target.pos.x = (float)((long double)self->target.pos.x
                                         - ((long double)cos6 * (long double)2.51f)
                                         * (long double)-10.0f);
            self->target.type = 3;                              // 0x0044969c [ESI+0x410]
            self->gunnerSkill = 4;                              // 0x004496a6 [ESI+0x184]
            CFortressComponent_SpawnWeaponProjectile(           // 0x004496cb-d0 RET 0xc
                self, turretSocket[self->slotData[4].i], 0.0f, 0);
        }
        self->slotData[3].i++;                                  // 0x004496db INC (both paths)
        break;
    case 1: break;                                              // charge: straight to tail
    default: return;                                            // 0x00449522 JNZ
    }
    // tail 0x004496de:
    BehaviorWord *dt = self->slotData;
    int32_t ch = turretChannel[dt[4].i];
    // 004496f2 compare animChannel[ch] with d[1].f; TEST AH,1; JZ 0x00449735 when the
    // channel is NOT below d[1] (ordered >=).
    if (self->animChannel[ch] >= dt[1].f) {                     // finish iff C0 = (LT-or-NaN) == 0
        *(uint32_t *)(void *)&self->animChannel[turretChannel[dt[4].i]] = dt[0].u; // 449737
        dt[3].i++;                                              // 0x0044973f-43
        BehaviorWord *dz = self->slotData;                      // 0x00449746
        dz[6].u = dz[5].u;                                      // 0x0044974f raw dword
        return;
    }
    // 0x00449703 `MOV EDX,[ECX+0x8]` + 0x00449708 `MOV [ESP+0xc],EDX`: a RAW dword copy of
    // d[2] into the frame slot the call gets the velocity pointer of (0x0044970f
    // `LEA EDX,[ESP+0xc]`), not a float assignment - the sNaN rule, as in WeaponShot's
    // 0x00449bcf/0x00449bd5 copy. Nothing reads the slot back (the epilogue follows the
    // CALL at 0x0044972a).
    uint32_t velBits = dt[2].u;
    Comp_StepAnimChannel(self, &self->animChannel[turretChannel[dt[4].i]],
                         turretChannel[dt[4].i], dt[0].f, dt[1].f,
                         (float *)&velBits, 0u);                  // 0x0044972a
}
RE_REPLACE_SIG(0x004494b0, Comp_TickBehavior_RotaryGun, "component", "83ec34568b");

// 0x00449ae0 (78 B, LAB_0x00449ae0..0x00449b2e RET 0xc; asm 95537-95555): fire-handler
// slot 19 (weapon shot armer). Non-zero third arg -> return; else tick =
// Comp_TickBehavior_WeaponShot (0x00449b30), stateFlags bit 0 cleared, d[0] = 0,
// d[1].f = modelScale * p[0].f. x87expr.py 0x00449ae0:
//   00449b28 [EAX + 0x4]:float = ([EAX + 0xa]:float * [EDX]:float)
void __thiscall Comp_FireHandler_19(Comp *self, uint32_t, const float *p, uint32_t arg3)
{
    if (arg3 != 0)
        return;                                             // 0x00449ae0-e6
    self->behaviorTick[self->curSlot] = kTickWeaponShot;    // 0x00449ae8-f9
    self->stateFlags &= ~1u;                                // 0x00449af9-07 AND AL,0xfe
    BehaviorWord *d = self->slotData;
    d[0].i = 0;                                             // 0x00449b0d
    d[1].f = ModelScale(self) * p[0];                       // 0x00449b13-28
}
RE_REPLACE_SIG(0x00449ae0, Comp_FireHandler_19, "component", "8b44240c85");

// 0x00449b30 (176 B, LAB_00449b30..0x00449bb5 / 0x00449bdf plain RET, thiscall ECX
// only; asm 95556-95603): the WeaponShot tick (also 0x005665c8 net-table handler).
// d[0] = shot index: for index 0..4 it maps shot -> anim channel d[0]+4 and muzzle
// socket d[0]+1; when the channel reads EXACTLY 1.0f (CMP dword 0x3f800000 at
// 0x00449b8f) it spawns the projectile (SpawnWeaponProjectile(self, socket, 0, 0),
// 0x00449b96-9d), zeroes the channel and advances d[0] (INC [slotData] 0x00449bae).
// Otherwise it steps the channel with CFortressComponent_StepAnimChannel (limits
// 0.0f..1.0f, wrap mode 0, velocity in/out = raw dword copy of d[1].f at 0x00449bcf/
// 0x00449bd5 - bits, not a float assignment, per the sNaN rule). An out-of-range
// d[0] instead runs ConsumeWeaponShotEnergyAndReload (0x00449b58), clears the tick
// and sets stateFlags bit 0 (0x00449b6e-76), then skips the channel work.
void __thiscall Comp_TickBehavior_WeaponShot(Comp *self)
{
    BehaviorWord *d = self->slotData;                       // 0x00449b3a-43
    int32_t chan = -1, socket = -1;                         // EDI, EBP init at 0x00449b37/40
    int32_t v = d[0].i;
    if (v >= 0 && v <= 4) {                                 // 0x00449b45-4c TEST/JL, CMP 4/JG
        chan = v + 4;                                       // 0x00449b4e
        socket = v + 1;                                     // 0x00449b51
    } else {
        CFortressComponent_ConsumeWeaponShotEnergyAndReload(self); // 0x00449b58
        self->behaviorTick[self->curSlot] = 0;              // 0x00449b5d-69
        self->stateFlags |= 1u;                             // 0x00449b6e-76 OR AL,1
    }
    if (chan != -1) {                                       // 0x00449b7c-7f
        if (self->animChannel[chan] == 1.0f) {              // 0x00449b81-94 CMP bits 0x3f800000
            CFortressComponent_SpawnWeaponProjectile(self, socket, 0.0f, 0); // 0x00449b96-9d
            self->animChannel[chan] = 0.0f;                 // 0x00449ba2 MOV [EBX],0
            d[0].i++;                                       // 0x00449bae INC dword [slotData]
        } else {
            uint32_t velBits = d[1].u;                      // 0x00449bc3/0x00449bd5 raw dword
            CFortressComponent_StepAnimChannel(self, &self->animChannel[chan], chan,
                                               0.0f, 1.0f, (float *)&velBits, 0); // 0x00449bb6-d5
        }
    }
}
RE_REPLACE_SIG(0x00449b30, Comp_TickBehavior_WeaponShot, "component", "515355568b");

// 0x00448830 (103 B, LAB_00448830..0x00448897 RET 0xc; asm 94168-94190): fire-handler
// slot 14. Zero third arg arms the rebuilt tick Comp_TickBehavior_MuzzleLead (0x004488a0,
// the 1,317 B routine below, via kTickMuzzleLead) and
// clears stateFlags bit 0. ALWAYS: d[0]=0, d[1].f = 0.5f / p[0].f, d[2].f = 0.5f /
// p[1].f (0x0053bf5c = 0.5f, RE_NOTES M128-fix-10 constant table), and dword +0x400
// (inside pad_400, no known use) is zeroed. x87expr.py 0x00448830:
//   00448875 [EDX + 0x4]:float = (g_0053bf5c:float / [EAX]:float)
//   00448887 [EAX + 0x8]:float = (g_0053bf5c:float / [EAX + 0x4]:float)
void __thiscall Comp_FireHandler_14(Comp *self, uint32_t, const float *p, uint32_t arg3)
{
    if (arg3 == 0) {                                        // 0x00448830-36
        SetTick(self, kTickMuzzleLead);                     // 0x00448838-46 (rebuilt 0x004488a0)
        self->stateFlags &= ~1u;                            // 0x00448849-51 AND AL,0xfe
    }
    BehaviorWord *d = self->slotData;
    d[0].i = 0;                                             // 0x00448867
    d[1].f = 0.5f / p[0];                                   // 0x00448861-75
    d[2].f = 0.5f / p[1];                                   // 0x00448878-87
    *(uint32_t *)(void *)self->pad_400 = 0;                 // 0x0044888a dword at +0x400
}
RE_REPLACE_SIG(0x00448830, Comp_FireHandler_14, "component", "8b44240c85");

// 0x00447c60 (116 B, LAB_00447c60..0x00447cd4 RET 0xc; asm 93324-93347): fire-handler
// table slot 9. Zero third arg -> arm tick Comp_TickBehavior_VelocityDamp (0x00447ce0,
// rebuilt below in this 142l-2 chunk) and clear stateFlags bit 0. ALWAYS (EAX is XORed to 0
// BEFORE the branch, so it is 0 on both paths): d[0]=d[1]=0, fortress f244 = 0,
// d[3] = fortress velX23c, d[4] = fortress velZ240 (raw dwords). No FPU ops.
void __thiscall Comp_FireHandler_09(Comp *self, uint32_t, uint32_t, uint32_t arg3)
{
    if (arg3 == 0) {                                        // 0x00447c64-68 CMP EDX,EAX(0)
        self->behaviorTick[self->curSlot] = kTickVelocityDamp; // 0x00447c6a-76
        self->stateFlags &= ~1u;                            // 0x00447c7b-84
    }
    BehaviorWord *d = self->slotData;
    d[0].i = 0;                                             // 0x00447c90
    d[1].i = 0;                                             // 0x00447c98
    self->fortress->f244 = 0.0f;                            // 0x00447ca1
    d[3].u = *(const uint32_t *)(const void *)&self->fortress->velX23c; // 0x00447cb3-c9
    d[4].u = *(const uint32_t *)(const void *)&self->fortress->velZ240; // 0x00447cc8-ce
}
RE_REPLACE_SIG(0x00447c60, Comp_FireHandler_09, "component", "8b54240c33");

// 0x00447ce0 (350 B, LAB_00447ce0..0x00447dfd, plain RET; the 00447dfe-00447e3c block
// 0x00447ce0 extends INTO is 0x00447e2a..0x00447e3f, then Comp_FireHandler_10 follows):
// the tick Comp_FireHandler_09 arms (it wrote d[0]=d[1]=0, d[3]/d[4] = fortress
// velX23c/velZ240 raw). Three modes in d[0]:
//   0 (0x00447d4f): ease-in ramp of animChannel[0] 0 -> 1 in 30 ticks: the tick counter
//     d[1] picks the step 2^(e-30), e = d[1] ? d[1] : 1, as 1.0f / (float)(1 << (30-e))
//     (0x0053bf70 = 1.0f); the sum over d[1] = 0..29 is exactly 1.0. On authority the
//     same step * d[3]/d[4] is SUBtracted from fortress velX23c/velZ240 (f244 zeroed
//     first), i.e. the fortress' drift velocity is damped away over the same 30 ticks.
//     When d[1] reaches 30 (0x00447dfe): authority -> velX23c/velZ240/f244 = 0, then
//     animChannel[0] = 1.0f and d[0] -> 1.
//   1 (0x00447d1c): animChannel[0] -= 1/60 (0x0053bfac = 0x3c888889); if the FCOM result
//     is not strictly > 0.0f (0x0053bf74 = 0.0f; TEST AH,0x41, JZ on GT) store 0.0f and
//     d[0] -> 2.
//   2 (0x00447cfc): kill own behaviourTick[curSlot], set stateFlags bit 0.
// Other d[0] values jump straight to the common tail (0x00447cf6 JNZ).
// Tail (0x00447de2): d[1].i++ and a raw dword copy animChannel[0] -> animChannel[3]
// (00447df0-96 MOV ECX/MOV - keep the bits, do not assign as float: an sNaN would be
// quieted; the field copy is dword, like the original).
void __thiscall Comp_TickBehavior_VelocityDamp(Comp *self)
{
    BehaviorWord *d = self->slotData;                       // 0x00447ce6 [EDX+0x1d4]
    CFortress *fort = self->fortress;
    switch (d[0].i) {                                       // 0x00447cec MOV EAX,[ECX]
    case 2:                                                 // 0x00447cfc-00447d17
        self->behaviorTick[self->curSlot] = 0;              // 0x00447d02
        self->stateFlags |= 1u;                             // 0x00447d0f OR AL,1
        break;
    case 1: {                                              // 0x00447d1c-00447d4a
        // F10 (A924m): the exe dword is 0x3c888889 (Ghidra read_memory 0x0053bfac =
        // 89 88 88 3c = 1.0f/60.0f = 0.0166666675f). The previous 0.0166015625f is
        // 0x3c880000 (17/1024): the damp ran ~0.4% slow and needed 31 ticks from 0.5f
        // where the original needs 30. Kept as a hex float so the bits are visible.
        float v = self->animChannel[0] - 0x1.111112p-6f;    // 0x0053bfac = 0x3c888889 = 1/60f
        self->animChannel[0] = v;   // 00447d2e x87expr: [EDX + 0xdc] = ([EDX + 0xdc] - g_0053bfac)
        // 00447d28 compare ([EDX+0xdc] - g_0053bfac) with g_0053bf74 (= 0.0f), 00447d34-39
        // FNSTSW + TEST AH,0x41 + JZ: JZ taken on strictly-greater only (C0/C3 = LT/EQ-or-NaN).
        if (!(v > 0.0f)) {                                  // 0x00447d39 JZ 0x00447de2 skips
            self->animChannel[0] = 0.0f;                    // 0x00447d3f
            d[0].i++;                                       // 0x00447d45-48 [ECX]++
        }
        break;
    }
    case 0: {                                              // 0x00447d4f-00447e3c
        int cnt = d[1].i;                                   // 0x00447d4f MOV ECX,[ECX+4]
        if (cnt < 30) {                                     // 0x00447d52 CMP 0x1e, JGE
            int e = (cnt != 0) ? cnt : 1;                   // 0x00447d5b-61
            // 0x00447d66-74: 1 << (30-e) with x86 CL&31 shift; int32 view for FILD (bit 31
            // -> negative), so a garbage cnt still reproduces the SHL.
            uint32_t step = 1u << ((uint32_t)(30 - e) & 31u);
            float t = 1.0f / (float)(int32_t)step;          // 00447d84 FDIVR g_0053bf70
            self->animChannel[0] = t + self->animChannel[0];
            // 00447d92 x87expr: [EDX + 0xdc] = ((g_0053bf70 / int(slot[E-0x4])) + [EDX + 0xdc])
            if (self->isAuthority != 0) {                   // 00447d78/82 CMP; JZ 00447de0
                fort->f244 = 0.0f;                          // 0x00447da0
                fort->velX23c = fort->velX23c - d[3].f * t; // 00447dbd x87expr below
                fort->velZ240 = fort->velZ240 - d[4].f * t; // 00447dda
                // 00447dbd [EAX + 0x23c] = ([EAX + 0x23c] - ([ECX + 0xc] * (g_0053bf70 / int(...))))
                // 00447dda [EAX + 0x240] = ([EAX + 0x240] - ([ECX + 0x10] * (g_0053bf70 / int(...))))
            }
        } else {                                            // 0x00447dfe-00447e3c
            if (self->isAuthority != 0) {                   // 0x00447dfe CMP [EDX+0x624]
                fort->f244 = 0.0f;                          // 0x00447e0c
                fort->velX23c = 0.0f;                       // 0x00447e18
                fort->velZ240 = 0.0f;                       // 0x00447e24
            }
            self->animChannel[0] = 1.0f;                    // 0x00447e30 MOV 0x3f800000
            d[0].i++;                                       // 0x00447e3a INC [EAX]
        }
        break;
    }
    default:                                                // 0x00447cf6 JNZ -> tail
        break;
    }
    self->slotData[1].i++;                                  // 0x00447de2-ef reload + INC [EAX+4]
    uint32_t ac0 = *(const uint32_t *)(const void *)&self->animChannel[0];
    *(uint32_t *)(void *)&self->animChannel[3] = ac0;       // 0x00447df0-96 raw dword copy
}
RE_REPLACE_SIG(0x00447ce0, Comp_TickBehavior_VelocityDamp, "component", "518bd15633");

// 0x004480f0 (166 B, LAB_004480f0..0x00448196 RET 0xc; asm 93644-93676): fire-handler
// slot 11, the artillery-burst loader. Zero third arg -> arm tick
// Comp_TickBehavior_ArtilleryBurst (0x004481a0, rebuilt below) and clear stateFlags
// bit 0. ALWAYS: d[0] = shotEnergy (raw dword), d[1] = ftol(p[1].f), d[2] = 1,
// d[3]/d[4] = p[2]/p[3] raw, d[5]/d[6] = pad_5a0[0]/[1] raw, d[7] = ftol(p[0].f).
// x87expr.py 0x004480f0: two CALL 0x005283d0 (__ftol) at 00448130/00448183 with the
// two FST-less values left on the FPU stack (depth 2 at RET) - the Comp_Ftol mirror,
// same as Comp_InitBehavior_TimedPulse.
void __thiscall Comp_FireHandler_11(Comp *self, uint32_t, const float *p, uint32_t arg3)
{
    if (arg3 == 0) {                                        // 0x004480f0-fa
        self->behaviorTick[self->curSlot] = kTickArtilleryBurst; // 0x004480fc-8109
        self->stateFlags &= ~1u;                            // 0x0044810d-15 AND AL,0xfe
    }
    BehaviorWord *d = self->slotData;
    d[0].u = *(const uint32_t *)(const void *)&self->shotEnergy; // 0x00448121-2b
    d[1].i = Comp_Ftol(p[1]);                               // 0x0044812d-3b
    d[2].i = 1;                                             // 0x00448144
    d[3].u = *(const uint32_t *)(const void *)&p[2];        // 0x00448151-54
    d[4].u = *(const uint32_t *)(const void *)&p[3];        // 0x0044815d-60
    d[5].u = *(const uint32_t *)(const void *)&self->pad_5a0[0]; // 0x00448169-6f
    d[6].u = *(const uint32_t *)(const void *)&self->pad_5a0[1]; // 0x00448178-7e
    d[7].i = Comp_Ftol(p[0]);                               // 0x00448181-90
}
RE_REPLACE_SIG(0x004480f0, Comp_FireHandler_11, "component", "8b44240c56");

// 0x004481a0 (181 B, LAB_004481a0..0x0044822c / 0x00448234 / 0x00448254 plain RET;
// asm 93677-93730; also the 0x005665a8 net-table handler): the ArtilleryBurst tick.
// Non-authority, energy(0x558) < d[0].f OR unordered (x87expr: "compare [ECX +
// 0x558]:float with [EDX]:float", TEST AH,0x1 = C0 = LT-or-NaN -> stop), or d[7]==0
// -> clear behaviorTick[curSlot], stateFlags |= 1, RET. Else d[2]--; when d[2] is
// still != 0 RET (one shot per tick); when it hits 0: d[7]--, energy = energy -
// d[0].f (x87expr 004481f3 "[ECX + 0x558]:float = ([ECX + 0x558]:float -
// [EAX]:float)"), d[2] = d[1], gunnerSkill(0x184) = 3, and spawn the ballistic
// artillery with socket = (d[7] bit0 ? 2 : 3) and the four floats d[3..6]
// (TEST byte [d+0x1c],1; JZ -> 3 else 2).
void __thiscall Comp_TickBehavior_ArtilleryBurst(Comp *self)
{
    BehaviorWord *d = self->slotData;                       // 0x004481ae (function-scope:
                                                            // the stop label below reads it)
    if (self->isAuthority == 0)                             // 0x004481a0-a8
        goto stop;
    // FCOM order: energy compared WITH d[0] (FLD energy first); C0 (AH bit 0) set =
    // energy < d[0] OR unordered -> stop (x87 FCOM flag rule).
    if (!(self->energy >= d[0].f))                          // ordered && >= required
        goto stop;                                          // 0x004481ba-c1
    if (d[7].i == 0)                                        // 0x004481c3-c8
        goto stop;
    d[2].i--;                                               // 0x004481ca-ce
    if (d[2].i != 0)                                        // 0x004481d1-dc
        return;
    d[7].i--;                                               // 0x004481de-e2
    self->energy = self->energy - d[0].f;                   // 0x004481eb-f3 (one FSTP round)
    d[2].i = d[1].i;                                        // 0x004481f9-fc
    self->gunnerSkill = 3;                                  // 0x00448205
    CFortressComponent_SpawnBallisticArtilleryProjectile(self,
        (d[7].u & 1u) ? 2 : 3, d[3].f, d[4].f, d[5].f, d[6].f); // 0x0044820f-2f
    return;
stop:
    self->behaviorTick[self->curSlot] = 0;                  // 0x00448235-46
    self->stateFlags |= 1u;                                 // 0x00448246-4e OR AL,1
}
RE_REPLACE_SIG(0x004481a0, Comp_TickBehavior_ArtilleryBurst, "component", "8b81240600");

// 0x0044a150 (51 B, LAB_0044a150..0x0044a183 RET 4; asm 95901-95913) and
// 0x0044a110 (61 B, ..0x0044a14d RET 4; asm 95886-95900): table at 0x005477b0/
// 0x005477d0 (per-component-class handlers). This component BECOMES THE FORTRESS
// CORE: fortress+0xc4 (boundaryRadius_c4, "the setter is not seen yet, I82 s407" -
// this is it) = &self->abilityDrain, fortress+0xcc (pFieldCc) = &self->pad_580[4]
// (+0x584, no known use), fortress+0xbc coreComponent = self; a110 additionally
// forwards its one stack arg to Comp_InitAllBehaviorSlots (0x00449f50). thiscall +
// RET 4.
void __thiscall Comp_BindCoreComponent(Comp *self, uint32_t)
{
    CFortress *fort = self->fortress;                       // 0x0044a150
    fort->boundaryRadius_c4 = &self->abilityDrain;          // 0x0044a156-5c
    fort->pFieldCc = (uint32_t *)(void *)&self->pad_580[0x584 - 0x580]; // 0x0044a168-6e
    fort->coreComponent = self;                             // 0x0044a17a
}
RE_REPLACE_SIG(0x0044a150, Comp_BindCoreComponent, "component", "8b91f00300");

void __thiscall Comp_BindCoreComponentAndInitSlots(Comp *self, int net)
{
    CFortress *fort = self->fortress;                       // 0x0044a110
    fort->boundaryRadius_c4 = &self->abilityDrain;          // 0x0044a116-1c
    fort->pFieldCc = (uint32_t *)(void *)&self->pad_580[0x584 - 0x580]; // 0x0044a128-2e
    fort->coreComponent = self;                             // 0x0044a13f (stored BEFORE
                                                            // the call, asm order)
    Comp_InitAllBehaviorSlots(self, net);                   // 0x0044a13a PUSH [ESP+4]; CALL
                                                            // 0x00449f50 (ECX = self)
}
RE_REPLACE_SIG(0x0044a110, Comp_BindCoreComponentAndInitSlots, "component", "8b91f00300");

// 0x0044c730 (62 B, LAB_0044c730..0x0044c76e RET 0xc; asm 98658-98676): kBehaviorInit
// slot 10 init (never catalogued; named by table slot). Arms kTickType10
// (0x0044c770, rebuilt below), sets stateFlags bit 0 (OR AL,1), and copies the two
// dwords of stack arg 2 into d[0]/d[1] - the two scan limits the tick uses.
void __thiscall Comp_InitBehavior_Type10(Comp *self, uint32_t, const uint32_t *p, uint32_t)
{
    self->behaviorTick[self->curSlot] = kTickType10;        // 0x0044c737-42
    self->stateFlags |= 1u;                                 // 0x0044c742-50 OR AL,1
    self->slotData[0].u = p[0];                             // 0x0044c756-5c ([ESP+0xc] = arg2)
    self->slotData[1].u = p[1];                             // 0x0044c764-68
}
RE_REPLACE_SIG(0x0044c730, Comp_InitBehavior_Type10, "component", "8b81d80300");

// 0x0044c770 (663 B, LAB_0044c770..0x0044ca06 RET (plain), __thiscall(Comp *self)):
// the tick Comp_InitBehavior_Type10 arms. Same family as Comp_TickBehavior_Proximity
// (0x0044dac0): identical early exits - g_pGameModeState_5b78d0 non-NULL with byte
// +0x16 == 0 (0x0044c782-0x0044c787 JZ 0x44c9ff), g_bSkipTerrainRender_5b7888 != 0
// (0x0044c78d-94), (energy < unk554 or NaN) (0x0044c79a FLD 0x558, 0x0044c7a0 FCOMP
// 0x554, TEST AH,1 + JNZ), stateFlags bit 0 clear (0x0044c7b1) - and the same fire
// epilogue (RaiseAlertTimerByIndex(fort,4), curSlot=7, slotData=self+0x398, fire-table
// call). It differs in the trigger test: an aim point in FRONT of the fortress
// (heading - pi, four FastMath_Cos calls) and straight-line distance minus the
// target's radius, measured against d[1].f over the fortress target lists; a second
// pass can cancel the trigger using def->losDistFactor20c.
void __thiscall Comp_TickBehavior_Type10(Comp *self)
{
    if (g_pGameModeState_5b78d0 != NULL && g_pGameModeState_5b78d0[0x16] == 0)
        return;                                              // 0x0044c782-87
    if (g_bSkipTerrainRender_5b7888 != 0)
        return;                                              // 0x0044c78d-94
    if (!(self->energy >= self->unk554))                     // 0x0044c79a-0x0044c7ab
        return;
    if ((self->stateFlags & 1u) == 0)                        // 0x0044c7b1-0x0044c7b8
        return;
    CFortress *fort = self->fortress;                        // 0x0044c7be
    BehaviorWord *d = self->slotData;                        // 0x0044c7c4
    uint32_t trig = 0;                                       // slot E-0x10 (0x0044c7ca)
    // The aim-point slots E-0xc / E-0x4 are frame locals the original writes only on the
    // scan path (0x0044c846 / 0x0044c887), and the second pass reads them. No path can
    // reach that pass without the scan having run: 0x0044c7df JZ 0x44c9b1 arrives with
    // trig == 0 and returns at 0x0044c9b7. Declared at function scope (both loops need
    // them) and pinned to 0.0f - never observed as that value, see the rule on locals.
    volatile float aimX = 0.0f;
    volatile float aimZ = 0.0f;
    float lim0;
    memcpy(&lim0, &d[0].u, 4);                               // 0x0044c7d8 FCOMP [EAX]
    float acc;
    memcpy(&acc, &fort->field1d4c, 4);                       // 0x0044c7d2 FLD [EDI+0x1d4c]
    // 0x0044c7dc TEST AH,0x41 + 0x0044c7df JZ 0x44c9b1: an ORDERED acc > lim0 goes to
    // the trig==0 tail (return); the scan runs only when acc <= lim0 OR unordered.
    if (!(acc > lim0)) {
        // Aim point, x87expr THIS session (python tools/scripts/x87expr.py 0x0044c770):
        //   0044c7fc slot[E-0x28] = ([EDI+0x20c] - (g_0053bfd8 * g_0053bfe4));
        //   0044c846 slot[E-0xc]  = (((ret_0044c80f * [ESI]) + (slot[E-0x14] * [ESI+0x8]))
        //                             + [EDI+0x1fc]);
        //   0044c84a slot[E-0x28] = (same expression, stored again for the 3rd call);
        //   0044c887 slot[E-0x4]  = (((ret_0044c85d * [ESI+0x8]) + [EDI+0x200])
        //                             - (slot[E-0x14] * [ESI]))
        // read_memory 0x0053bfd4 THIS session: 0x0053bfd8 = pi (db 0f 49 40) and
        // 0x0053bfe4 = 1.0f (00 00 00 3f), so the argument is heading - pi; the FMUL
        // only lifts pi into the 80-bit register. This body MULTIPLIES BY THE LIVE DWORD
        // (RE_GLOBAL), so it stays faithful whatever that slot holds: the mirror at
        // component.cpp:1866 (0x0044ea49, the same FMUL [0x0053bfe4]) assumes 0.5f, and
        // its RE_SELFTEST cannot discriminate (an empty terrain list leaves the value
        // unused) - filed as a Q row, not resolved here. Neighbours in the same dump:
        // 0x0053bfdc = 1.7320508f (sqrt 3), 0x0053bfe0 = 2.5132741f (0.8*pi),
        // 0x0053bfe8 = 0.25f. Each argument rounds at its FSTP (volatile float).
        volatile float argCos1 =
            (float)((long double)fort->heading
                    - (long double)RE_GLOBAL(const float, 0x0053bfd8)
                    * (long double)RE_GLOBAL(const float, 0x0053bfe4)); // 0x0044c7e5-0x0044c7fc
        float cosA = FastMath_Cos(argCos1);                  // 0x0044c7ff (arg = PUSH ECX
            // at 0x0044c7fb, filled by the FSTP [ESP] - the PUSH/FSTP pair MSVC uses
            // to reserve the argument slot)
        float cosB = FastMath_Cos(fort->heading);            // 0x0044c804-0x0044c80f
        aimX =                                               // slot E-0xc, FSTP 0x0044c846
            (float)(((long double)cosB * (long double)self->localPos.x
                     + (long double)cosA * (long double)self->localPos.z)
                    + (long double)fort->posX);
        volatile float argCos2 =
            (float)((long double)fort->heading
                    - (long double)RE_GLOBAL(const float, 0x0053bfd8)
                    * (long double)RE_GLOBAL(const float, 0x0053bfe4)); // 0x0044c81c-0x0044c84a
        float cosC = FastMath_Cos(argCos2);                  // 0x0044c84d
        float cosD = FastMath_Cos(fort->heading);            // 0x0044c852-0x0044c85d
        aimZ =                                               // slot E-0x4, FSTP 0x0044c887
            (float)(((long double)cosD * (long double)self->localPos.z
                     + (long double)fort->posZ)
                    - (long double)cosC * (long double)self->localPos.x);
        int n = fort->targetFortCount1d38;                   // 0x0044c87f (read once)
        if (n > 0) {                                         // 0x0044c885-8b JLE
            const CFortress *const *tgts = &fort->primaryFortress; // 0x0044c88d LEA +0x1c38
            for (int i = 0; i < n; ++i) {                    // 0x0044c8f9-0x0044c8ff
                const CFortress *t = tgts[i];
                if (t == NULL) continue;                     // 0x0044c897
                if ((fort->flags2e0 & 0x80000u) == 0) {      // 0x0044c899 JNZ -> measure
                    uint32_t tf = t->flags2e0;               // 0x0044c8a5 (the asm tests
                        // CL = the LOW BYTE of the dword: bits 0 and 2)
                    if ((tf & 1u) != 0 && (tf & 2u) == 0) continue; // 0x0044c8ab/0x0044c8b3
                }
                long double dx = (long double)aimX - (long double)t->posX; // 0x0044c8bd
                long double dz = (long double)aimZ - (long double)t->posZ; // 0x0044c8c5
                volatile float dxf = (float)dx;              // 0x0044c8cd FST [ESP+0x10]:
                    // stores the f32 copy but KEEPS the 80-bit register (FST, not FSTP),
                    // so the first product is unrounded x rounded (volatile: GCC folds a
                    // (float) round-trip)
                long double dist = sqrtl(dx * (long double)dxf + dz * dz); // 0x0044c8e5 FSQRT
                long double diff = dist - (long double)t->radius; // 0x0044c8e9 FSUB +0x1c18
                float lim1;
                memcpy(&lim1, &self->slotData[1].u, 4);      // 0x0044c8d1 reload + [ECX+0x4]
                // 0x0044c8ef FCOMP [ECX+0x4] + TEST AH,0x41 + 0x0044c8f7 JNZ 0x44c903:
                // trig when C3 OR C0 is set, i.e. diff <= lim1 OR unordered; only an
                // ORDERED diff > lim1 advances the loop.
                if (!(diff > (long double)lim1)) {
                    trig = 1;                                // 0x0044c903
                    break;                                   // the JNZ left the loop
                }
            }
        }
    }
    if (trig == 0) return;                                   // 0x0044c90b-0x0044c911
    CComponentDef *def = self->def;                          // 0x0044c917
    if (def->fireData214[0x10] != 0) {                       // 0x0044c91d byte [def+0x224]
        // the last byte of the def's 0x214..0x224 fire-data block acts as a flag:
        // when 0 the tick fires immediately, when non-0 the second pass runs first.
        for (int i = 0; i < fort->targetFortCount1d3c; ++i) { // 0x0044c92b; the bound is
            // RE-READ from [EDI+0x1d3c] at 0x0044c999 on every iteration
            const CFortress *t =
                (const CFortress *)fort->apTargetFortList2_1c78[i]; // 0x0044c937 LEA +0x1c78
            if (t == NULL) continue;                         // 0x0044c941
            long double dx = (long double)aimX - (long double)t->posX; // 0x0044c94b
            long double dz = (long double)aimZ - (long double)t->posZ; // 0x0044c953
            volatile float dxf = (float)dx;                  // 0x0044c95b FST [ESP+0x10]
            long double dist = sqrtl(dx * (long double)dxf + dz * dz); // 0x0044c980 FSQRT
            // 0x0044c982 FST [ESP+0x10] overwrites that temp slot with the sqrt's f32
            // copy, but 0x0044c986 subtracts through the register, and nothing reads the
            // slot back (E-0x14 is dead here) - so no mirror store is needed.
            long double diff = dist - (long double)t->radius; // 0x0044c986
            float losFactor;
            memcpy(&losFactor, &def->losDistFactor20c, 4);   // 0x0044c96d FLD [EBX+0x20c]
            float lim1;
            memcpy(&lim1, &self->slotData[1].u, 4);          // 0x0044c95f reload + [EBP+0x4]
            long double losT = (long double)losFactor * (long double)lim1; // 0x0044c979 FMUL
            // x87expr 0044c98e: "compare ([EBX+0x20c]:float * [EBP+0x4]:float) with
            // (sqrt(...) - [EAX+0x1c18]:float)" - FCOMPP (0x0044c98e) + TEST AH,0x1
            // (0x0044c992) + JZ 0x44c9a9: trig is CLEARED when C0 == 0, i.e. when
            // losT >= diff ORDERED; unordered (C0 set) keeps the trigger. 0x0044c995
            // FSTP ST0 pops the x87 stack a third time (an underflow artifact of the
            // compiler, value discarded). 0x0044c9a9 is NOT the loop-increment block:
            // the continue target is LAB_0044c999 (reached by 0x0044c941 JZ for a NULL
            // entry, and falling through from the measure path), while 0x0044c9a9
            // stores 0 and falls straight through to the after-loop test at
            // 0x0044c9b1 - so the clear BREAKS the scan (audit A924z27, applied). The
            // final value of trig is the same either way (this pass can only clear it);
            // what changes is which later entries are never measured - fault timing and
            // the re-read of [EDI+0x1d3c] at 0x0044c999.
            if (!(losT < diff) && losT == losT && diff == diff) {
                trig = 0;                                    // 0x0044c9a9
                break;                                       // -> 0x0044c9b1
            }
        }
    }
    if (trig == 0) return;                                   // 0x0044c9b1-0x0044c9b7
    CFortress_RaiseAlertTimerByIndex(fort, 4);               // 0x0044c9b9-0x0044c9bd
    CComponentDef *defFire = self->def;                      // 0x0044c9c2 (re-read)
    self->curSlot = 7;                                       // 0x0044c9ce
    self->slotData = (BehaviorWord *)((uint8_t *)self + 0x398); // 0x0044c9d8
    // 0x0044c9de-0x0044c9f8: MOVSX byte [def+0x226] (fireFnIndex) indexes the fire-
    // handler table 0x00546a88; pushes 0, LEA ECX,[def+0x214], MOVSX byte [def+0x227],
    // ECX = self. Slot 2 of that table is Comp_FireHandler_02 (0x00445ce0).
    ((WeaponFireHandlerFn)g_ComponentFireFnTable_546a88[(int)defFire->fireFnIndex])(
        self, (int)defFire->fireFnArg, defFire->fireData214, 0);
}
RE_REPLACE_SIG(0x0044c770, Comp_TickBehavior_Type10, "component", "a1d0785b00");

// (M143u merge:) 0x0041fff0 Net_GetParam called with FOUR pushed args at the shield tick
// (0x0044b30d, ADD ESP,0x10); the third arg is written through (energy) - variadic
// Net_GetParam macro at the file top.

// kBehaviorInit slot 6 preset table 0x005484d0, 16-byte entries indexed by arg1 (the
// def's preset index): byte +0 (MOVSX -> anim channel), float +4/+8 (x model scale,
// clamped from above at double 1.0), dword +0xc (channel-close countdown).
struct CShieldPreset6 {
    int8_t    channel;                 // +0x00 (MOVSX byte: 0044b1f4 `0fbe91d0845400`)
    uint8_t   pad01[3];
    float     onScale;                 // +0x04
    float     offScale;                // +0x08
    uint32_t  closeTicks;              // +0x0c
};
#define kShieldPreset6Table ((const CShieldPreset6 *)(uintptr_t)0x005484d0)

// 0x0044b190 (kBehaviorInit slot 6, 336 B, LAB_0044b190..0x0044b2dd RET 0xc): init of
// the LOCALIZED-SHIELD behaviour - it writes the component's shield fields (active5dc,
// absorbing5e0, shieldCapMult5e8, minH5ec, maxH5f0; the CShieldComponent view of the
// +0x5dc window) and arms tick 0x0044b2e0 on behaviourTick[curSlot].
// d = slotData: d[0] energy gate (preset p[0] raw), d[1] anim channel (preset-table byte),
// d[2]/d[3] on/off channel values (table floats x ModelScale, clamp >1.0 -> 1.0f),
// d[4] shield-on latch, d[5] "energy still above d0*0.01" flag, d[6] close countdown
// start (table dword), d[7] live countdown, d[8] net-synced state int, d[9] preset index.
void __thiscall Comp_InitBehavior_Shield(Comp *self, int presetIdx, const uint32_t *preset, int net)
{
    BehaviorWord *d = self->slotData;                        // 0x0044b198
    d[9].i = presetIdx;                                      // 0x0044b19e [ECX+0x24]
    self->behaviorTick[self->curSlot] = kTickShield;         // 0x0044b1ab
    d[0].u = preset[0];                                      // 0x0044b1bc-be
    self->shieldCapMult5e8 = *(const float *)&preset[1];     // 0x0044b1c0-c3 raw dword
    CShieldComponent *sh = (CShieldComponent *)(void *)self; // alias view of +0x5dc window
    sh->minH5ec = *(const float *)&preset[2];                // 0x0044b1c9-cc (Comp+0x5ec)
    sh->maxH5f0 = *(const float *)&preset[3];                // 0x0044b1d2-d8 (Comp+0x5f0)
    sh->active5dc = 0;                                       // 0x0044b1e8
    self->absorbing5e0 = 0;                                  // 0x0044b1ee
    const CShieldPreset6 *t = &kShieldPreset6Table[presetIdx]; // 0x0044b1d5 SHL EAX,0x4
    d[1].i = (int32_t)t->channel;                            // 0x0044b1f4-21 MOVSX
    // 0044b204-13 [EAX + 0x8] = ([ECX + 0x5484d4] * [EDX + 0xa]) then FSTP; 0044b21f:
    // compare the STORED float with g_0053bff0 = DOUBLE 1.0, TEST AH,0x41, JNZ skip:
    // clamp-to-1.0f only when strictly above 1.0 (NaN keeps its value).
    float v = (float)((long double)t->onScale * (long double)ModelScale(self));
    d[2].f = v;
    if (v > 1.0f) d[2].f = 1.0f;                             // 0x0044b22c
    v = (float)((long double)t->offScale * (long double)ModelScale(self)); // 0044b23f-48
    d[3].f = v;
    if (v > 1.0f) d[3].f = 1.0f;                             // 0x0044b261
    d[4].u = 0;                                              // 0x0044b26e
    d[7].u = 0;                                              // 0x0044b277
    d[6].u = t->closeTicks;                                  // 0x0044b280-86
    d[8].u = 0;                                              // 0x0044b28f
    *(uint32_t *)(void *)&self->animChannel[d[1].i] = d[3].u; // 0x0044b292-9e raw dword
    d[5].u = 0;                                              // 0x0044b2af (store before JZ)
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 7, 0x10);       // 0x0044b2b6-c3 (thiscall RET 0xc)
    Net_SetParam(self, self->curSlot, 0, 0, 0);              // 0x0044b2ce-d3 (3 value dwords)
}
RE_REPLACE_SIG(0x0044b190, Comp_InitBehavior_Shield, "component", "8b44240456");

// kBehaviorInit slot 8 preset table 0x00548598, 40-byte entries indexed by arg1:
// byte +0x00 (MOVSX), floats +0x08/+0x0c/+0x10 (x ModelScale, clamp >1 -> 1.0),
// bytes +0x18/+0x19 (MOVSX), floats +0x1c/+0x20/+0x24 (same clamp).
// M140h-1 (2026-11-30): the struct as first written put b18/b19 at C offsets
// +0x14/+0x15 and f1c/f20/f24 at +0x18/+0x1c/+0x20 (sizeof 36) while the 1998 asm
// indexes the table *40 and reads the bytes at +0x18/+0x19 and the floats at
// +0x1c/+0x20/+0x24 (asm read THIS session: 0044bfac `8d0c80 LEA ECX,[EAX+EAX*4]`,
// 0044bfaf `c1e103 SHL ECX,3`, 0044bfb2 MOVSX [ECX+0x548598], 0044bfdd/0044c00e/
// 0044c03f FLD [ECX+0x5485a0/a4/a8], 0044c064/0044c07a MOVSX [ECX+0x5485b0/b1],
// 0044c08a/0044c0c1/0044c0ec FLD [ECX+0x5485b4/b8/bc]). pad14 moves the last five
// fields to the asm offsets. The other preset struct here, CShieldPreset6, was
// checked the same way THIS session (0044b1d5 `c1e004 SHL EAX,0x4` = stride 16;
// 0044b1f4 MOVSX [ECX+0x5484d0], 0044b204/0044b23f FLD +0x5484d4/d8, 0044b280 MOV
// [ECX+0x5484dc]) and is correct; the raw-byte preset tables in this file multiply
// their stride explicitly (28/12/3/2/40/16/40), so they carry no struct-layout risk.
// The three byte fields are int8_t, not uint8_t: 0044bfb2/0044c064/0044c07a use
// MOVSX (sign-extend) - the differential test RE_SELFTEST(0x0044bf70) caught the
// zero-extension the uint8_t fields caused on preset bytes >= 0x80.
struct CBehavior8Preset {
    int8_t    b00;                     // +0x00 (MOVSX -> d[1])
    uint8_t   pad01[7];
    float     f08, f0c, f10;           // +0x08 / +0x0c / +0x10
    uint8_t   pad14[4];                // +0x14: no asm field (entry 0 holds 2.0f)
    int8_t    b18, b19;                // +0x18 / +0x19 (MOVSX -> d[6] / d[7])
    uint8_t   pad1a[2];
    float     f1c, f20, f24;           // +0x1c / +0x20 / +0x24
};
static_assert(offsetof(CBehavior8Preset, b00) == 0x00, "b00 at +0x00");
static_assert(offsetof(CBehavior8Preset, f08) == 0x08, "f08 at +0x08");
static_assert(offsetof(CBehavior8Preset, f10) == 0x10, "f10 at +0x10");
static_assert(offsetof(CBehavior8Preset, b18) == 0x18, "b18 at +0x18");
static_assert(offsetof(CBehavior8Preset, b19) == 0x19, "b19 at +0x19");
static_assert(offsetof(CBehavior8Preset, f1c) == 0x1c, "f1c at +0x1c");
static_assert(offsetof(CBehavior8Preset, f20) == 0x20, "f20 at +0x20");
static_assert(offsetof(CBehavior8Preset, f24) == 0x24, "f24 at +0x24");
static_assert(sizeof(CBehavior8Preset) == 40, "1998 table stride is 40 (0044bfac-af)");
#define kBehavior8PresetTable ((const CBehavior8Preset *)(uintptr_t)0x00548598)

// 0x0044bf70 (513 B, LAB_0044bf70..0x0044c170 RET 0xc; kBehaviorInit table slot 8):
// init of the behaviour whose tick is 0x0044c180 (name TBD when it lands). Same preset
// pattern as the slot-6 shield init: d[13] (+0x34) = arg1 preset index, d[0] = arg2[0]
// raw, d[1] = table byte MOVSX, d[2] = arg2[1] * ModelScale (NO clamp), the six table
// floats x ModelScale each clamped from above at DOUBLE 1.0 (0044bff2 etc.: FSTP the
// product, reload, FCOMP qword g_0053bff0, TEST AH,0x41, JNZ skip -> 1.0f only when
// strictly above), d[6]/d[7] = table bytes +0x18/+0x19 MOVSX, d[11] (+0x2c) = arg2[2]
// * ModelScale (no clamp), d[12] (+0x30) = 0 (store before the JZ), tick 0x0044c180
// stored RAW into behaviorTick[curSlot] (that 802 B body lands later in this chunk;
// switch to kTick when it does), arg3 != 0 -> Net_ConfigParam(self, curSlot, 6, 4),
// always Net_SetParam(self, curSlot, 0, 0, 0, 0) (4 value dwords).
void __thiscall Comp_InitBehavior_Type8(Comp *self, int presetIdx, const uint32_t *preset, int net)
{
    BehaviorWord *d = self->slotData;                        // 0x0044bf7d
    d[13].i = presetIdx;                                     // 0x0044bf88 [ECX+0x34]
    // 0x0044bf91: arms the behaviour tick, rebuilt this session as
    // Comp_TickBehavior_Type8 (0x0044c180) below -> store the kTick macro, not the raw VA
    // (the standalone exe has no 1998 bytes at that address).
    SetTick(self, kTickType8);
    d[0].u = preset[0];                                      // 0x0044bfa2-a4
    const CBehavior8Preset *t = &kBehavior8PresetTable[presetIdx]; // 0x0044bfac-af *40
    d[1].i = (int32_t)t->b00;                                // 0x0044bfb2-b9 MOVSX
    // Clamp helper: x87 stores the ext product (24x24 exact), then compares the STORED
    // float against double 1.0; 1.0f goes in only when strictly greater (NaN keeps).
    float v;
    v = (float)((long double)*(const float *)&preset[1]
                * (long double)ModelScale(self));            // 0044bfc2-ce (arg2[1])
    d[2].f = v;
    v = (float)((long double)t->f08 * (long double)ModelScale(self)); // 0044bfe3-e6
    d[3].f = v; if (v > 1.0f) d[3].f = 1.0f;                 // 0x0044bff2-ff
    v = (float)((long double)t->f0c * (long double)ModelScale(self)); // 0044c014-17
    d[4].f = v; if (v > 1.0f) d[4].f = 1.0f;                 // 0x0044c023-30
    v = (float)((long double)t->f10 * (long double)ModelScale(self)); // 0044c045-48
    d[5].f = v; if (v > 1.0f) d[5].f = 1.0f;                 // 0x0044c054-61
    d[6].i = (int32_t)t->b18;                                // 0x0044c064-71 MOVSX
    d[7].i = (int32_t)t->b19;                                // 0x0044c07a-81 MOVSX
    v = (float)((long double)t->f1c * (long double)ModelScale(self)); // 0044c090-99
    d[8].f = v; if (v > 1.0f) d[8].f = 1.0f;                 // 0x0044c0a5-b2
    v = (float)((long double)t->f20 * (long double)ModelScale(self)); // 0044c0c7-ca
    d[9].f = v; if (v > 1.0f) d[9].f = 1.0f;                 // 0x0044c0d6-e3
    v = (float)((long double)t->f24 * (long double)ModelScale(self)); // 0044c0f2-fb
    d[10].f = v; if (v > 1.0f) d[10].f = 1.0f;               // 0x0044c107-14
    v = (float)((long double)*(const float *)&preset[2]
               * (long double)ModelScale(self));             // 0044c126-29 (arg2[2])
    d[11].f = v;
    d[12].i = 0;                                             // 0x0044c138 (store before JZ)
    if (net != 0)
        Net_ConfigParam(self, self->curSlot, 6, 4);          // 0x0044c141-4e
    Net_SetParam(self, self->curSlot, 0, 0, 0, 0);           // 0x0044c153-63 (4 dwords)
}
RE_REPLACE_SIG(0x0044bf70, Comp_InitBehavior_Type8, "component", "8b44240453");

// (M143u merge:) Net_GetParamValue 0x0041fff0 with SIX arguments: 0x0044c1ff pushes four
// out-pointers (ADD ESP,0x10; callee RET 0) - variadic Net_GetParam macro at the file top.
// SoundAccumChannel 0x005221c0: thiscall(g_SoundMgr_5b78c8, cue) RET 4 (camera.cpp:416).
#define SoundAccumChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0)

// 0x0044c180 (802 B, LAB_0044c180..0x0044c4a1 RET, asm 98276-98472): the Type-8 behaviour
// tick that Comp_InitBehavior_Type8 (0x0044bf70, kBehaviorInit slot 8) arms. __thiscall
// (Comp *self), SUB ESP,0x14 + PUSH EBX/ESI/EDI, plain RET. Two gate words live in frame
// slots and are shared with the net-parameter record (CFortressComponent_GetNetParamValue
// 0x0041fff0 / SetNetParamValue 0x0041f710, both cdecl 6-arg with a caller ADD ESP,0x18):
//   flagA (slot E-0x10) "energy reached d[0]" for the authority, else net value 1;
//   flagB (slot E-0x14) "not spent yet": d[12] == 0 AND energy >= unk554*[0x0053bfe4],
//                       else net value 4;
//   EBX   two channel bits - the authority takes CFortress::scriptAccelCmd2b4 (+0x2b4),
//         the non-authority builds bit1 = (o1 != 0), bit0 = (o2 != 0) with the
//         NEG/SBB/AND 2 and SETNZ/OR idiom at 0x0044c22b-0x0044c239.
// While authority AND both flags hold, abilityDrain (+0x57c) is added to the fortress
// dword +0x2bc read as m32fp (CFortress::fwdThrustBits2bc - that slot carries both float
// and bit-field uses), x87expr 0044c261. Still only on the authority: when
// g_TickInFrame (0x00574cd0) is 0, cue 0x3c (0x5f when d[13] == 0) plays at the fortress
// through SoundSetChannelPos, then energy is decremented by d[0] and stored (0x0044c2ec)
// with the RESET gated on the UNROUNDED 80-bit difference being LESS than 0 or UNORDERED
// (TEST AH,0x1 = C0), which also clears d[12] and flagB.
// Channel work when gate-true: bits&1 selects CFortressComponent_StepAnimChannel
// (0x0044dd80, RET 0x18) on animChannel[d[1]] with lo = d[3].f, hi = d[4].f, vel = &d[2].f,
// mode 1, then compares d[8].f with the raw dword of d[9] (FCOMP + TEST AH,0x40 = C3 =
// equal OR UNORDERED): equal/NaN copies the raw d[8] dword into animChannel[d[6]],
// otherwise a second stepper runs on animChannel[d[6]] with lo = d[9], hi = the FST'd d[8]
// copy, vel = &d[11], mode = d[7]. With bits&1 clear - and on the gate-false path
// (0x0044c3af) - animChannel[d[1]] and animChannel[d[6]] are instead written straight from
// d[5] and d[10]. d[13] == 1 adds a third stepper on animChannel[6] (= self+0xf4, the
// float array at component.h:365) with lo 0.0, hi 1.0, vel = the frame float (0.05f,
// negated through [0x0053c004] = -1.0 only on the gate-false path) and mode 0. Finally the
// four values go back through Net_SetParamValue, d[12] is re-stamped with
// (flagB && energy > d[0]*[0x0053bfe4]) on EVERY path (the flagB == 0 branch only skips
// the compare and falls into the same store), and cue 0xd2 plays through
// SoundAccumChannel when flagB was set, d[12] ended 0 and self->fortress is the viewed
// fortress. NOT armable for RE_SELFTEST: every path needs a live net-parameter record on
// the net singleton plus the sound manager, and the channel work runs the rebuilt
// StepAnimChannel over the component's own arrays - label asm-read.
void __thiscall Comp_TickBehavior_Type8(Comp *self)
{
    uint32_t flagA = 0;                                      // frame slot E-0x10
    uint32_t flagB = 0;                                      // frame slot E-0x14
    uint32_t bits = 0;                                       // EBX
    float fVel = 0x1.99999a0000000p-5f;                      // 0x0044c26b imm 0x3d4ccccd
    BehaviorWord *d;
    CFortress *fort;

    if (self->isAuthority != 0) {                            // 0x0044c18a-90
        uint32_t u440;
        memcpy(&u440, self->pad_440, 4);                     // 0x0044c192 CMP [ESI+0x440]
        if (u440 == 0) {
            d = self->slotData;                              // 0x0044c19a
            // x87expr 0044c1a6: compare [ESI + 0x558]:float with [EAX]:float. The MOV of 1
            // sits between FCOMP and FNSTSW; MOV cannot disturb the FPU flags, and
            // TEST AH,0x1 = C0 (LESS or UNORDERED) is the case that clears the flag.
            flagA = (self->energy >= d[0].f) ? 1u : 0u;      // 0x0044c1a8-b5, 0x0044c1b7
        }
        d = self->slotData;                                  // 0x0044c1bb
        fort = self->fortress;                               // 0x0044c1c1
        bits = fort->scriptAccelCmd2b4;                      // 0x0044c1ca [ECX+0x2b4]
        if (d[12].i == 0) {                                  // 0x0044c1d0 JNZ 0x0044c1f5
            // x87expr 0044c1e6: compare [ESI + 0x558]:float with
            //   ([ESI + 0x554]:float * g_0053bfe4:float)   (FMUL, FLD, FCOMPP)
            const long double lim
                = (long double)self->unk554
                  * (long double)RE_GLOBAL(const float, 0x0053bfe4);
            flagB = ((long double)self->energy >= lim) ? 1u : 0u;   // 0x0044c1ea-0x0044c1ef
        } else {
            flagB = 1u;                                      // 0x0044c1f5
        }
    } else {
        // 0x0044c1ff-0x0044c22b: the four out-pointers are the frame slots, pushed in the
        // order (flagA, slot E-0x4, slot E-0x8, flagB); slot E-0x8 feeds bit 1, E-0x4 bit 0.
        uint32_t oBit1 = 0, oBit0 = 0;
        Net_GetParam(self, self->curSlot, &flagA, &oBit0, &oBit1, &flagB);
        bits = (oBit1 != 0 ? 2u : 0u) | (oBit0 != 0 ? 1u : 0u);   // 0x0044c22b-39
    }

    // 0x0044c23b-61: the drain needs authority AND both flags.
    if (self->isAuthority != 0 && flagA != 0 && flagB != 0) {
        fort = self->fortress;                               // 0x0044c24f
        float fOld;
        memcpy(&fOld, &fort->fwdThrustBits2bc, 4);           // FADD takes it as m32fp
        const float fNew = (float)((long double)self->abilityDrain + (long double)fOld);
        memcpy(&fort->fwdThrustBits2bc, &fNew, 4);           // x87expr 0044c261
    }

    if (flagA != 0 && (bits & 3u) != 0 && flagB != 0) {      // 0x0044c273-8d
        if (self->isAuthority != 0) {
            fort = self->fortress;
            if (g_TickInFrame == 0) {                        // 0x0044c296 [0x00574cd0]
                d = self->slotData;                          // 0x0044c29e
                SoundSetChannelPos(g_SoundMgr_5b78c8,
                                   d[13].i == 0 ? 0x5f : 0x3c,   // 0x0044c2ab, 0x0044c2c5-cb
                                   fort->posX, g_DefaultWeatherCamY_589a84, fort->posZ, 0);
            }
            d = self->slotData;                              // 0x0044c2d8
            // x87expr 0044c2ec: [ESI + 0x558]:float = ([ESI + 0x558]:float - [ECX]:float);
            // x87expr 0044c2e6: compare THAT 80-bit difference with g_0053c000 = 0.0
            // (FCOM before the FSTP, so the test sees the unrounded value).
            const long double diff = (long double)self->energy - (long double)d[0].f;
            self->energy = (float)diff;
            if (!(diff >= 0.0L)) {                           // C0 = LESS or UNORDERED
                self->energy = 0.0f;                         // 0x0044c2f9
                d[12].i = 0;                                 // 0x0044c2ff
                flagB = 0u;                                  // 0x0044c302
            }
        }
        d = self->slotData;                                  // 0x0044c306
        if ((bits & 1u) != 0) {
            // 0x0044c314-2d: (val, ch, lo, hi, vel, mode) = (&animChannel[d[1]], d[1],
            // d[3], d[4], &d[2], 1)
            Comp_StepAnimChannel(self, &self->animChannel[d[1].i], d[1].i,
                                 d[3].f, d[4].f, &d[2].f, 1);
            d = self->slotData;                              // 0x0044c332
            const float v8 = d[8].f;                         // FLD + FST slot E-0x4
            const uint32_t raw9 = d[9].u;                    // MOV slot E-0x8 (one .u view)
            float v9;
            memcpy(&v9, &raw9, 4);                           // FCOMP reads it as m32fp
            const int32_t ch6 = d[6].i;                      // 0x0044c34f [ECX+0x18]
            if (!FpuEq(v8, v9)) {       // C3 clear (not equal, ordered) -> the stepper runs
                // 0x0044c360-7d: (&animChannel[d[6]], d[6], d[8], d[9], &d[11], d[7]).
                // A924y audit fix: the two loads below the pushes name the SLOT the FST at
                // 0x0044c33e (v8 = d[8].f, [ESP0+0x1c]) and the MOV at 0x0044c342
                // (v9 = d[9], [ESP0+0x18]) - 0x0044c367 `MOV EDX,[ESP+0x20]` runs after
                // `PUSH EDX` (ESP = ESP0-4 -> ESP0+0x1c = v8) and 0x0044c36c
                // `MOV ECX,[ESP+0x20]` after the second push (ESP = ESP0-8 -> ESP0+0x18 =
                // v9), and 0x0044c370 PUSH ECX (v9) precedes 0x0044c371 PUSH EDX (v8), so
                // v9 is fMax and v8 is fMin. src had them swapped.
                Comp_StepAnimChannel(self, &self->animChannel[ch6], ch6,
                                     v8, v9, &d[11].f, d[7].i);
            } else {                                         // equal OR NaN: raw copy
                self->animChannel[ch6] = d[8].f;             // 0x0044c354-57
            }
        } else {
            self->animChannel[d[1].i] = d[5].f;              // 0x0044c384-8a
            d = self->slotData;                              // 0x0044c38e
            self->animChannel[d[6].i] = d[10].f;             // 0x0044c394-9a
        }
        d = self->slotData;                                  // 0x0044c3a1
    } else {
        d = self->slotData;                                  // 0x0044c3af
        self->animChannel[d[1].i] = d[5].f;                  // 0x0044c3b5-3bb
        d = self->slotData;                                  // 0x0044c3c2
        self->animChannel[d[6].i] = d[10].f;                 // 0x0044c3c8-3ce
        // x87expr 0044c3e5: slot[E-0xc] = (slot[E-0xc] * g_0053c004:float) (0x0053c004
        // reads -1.0f; the live dword, like the rest of this body).
        fVel = (float)((long double)fVel * RE_GLOBAL(const float, 0x0053c004));
        d = self->slotData;                                  // 0x0044c3d5
    }
    if (d[13].i == 1) {                                      // 0x0044c3ab / 0x0044c3e9
        Comp_StepAnimChannel(self, &self->animChannel[6], 6, 0.0f, 1.0f, &fVel, 0);
    }

    // 0x0044c40b-30: (self, curSlot, flagA, bits&1, bits&2, flagB)
    Net_SetParam(self, self->curSlot, (int32_t)flagA, (int32_t)(bits & 1u),
                 (int32_t)(bits & 2u), (int32_t)flagB);
    if (flagB != 0) {                                        // 0x0044c42c-35 local slot
        d = self->slotData;                                  // 0x0044c437
        // x87expr 0044c44d: compare [ESI + 0x558]:float with
        //   ([ECX]:float * g_0053bfe4:float)  (FLD energy, FLD d[0], FMUL, FXCH, FCOMPP)
        // TEST AH,0x41 -> C3 (EQ/NaN) or C0 (LT/NaN) clears the result: only STRICTLY
        // GREATER and ordered gives 1.
        const long double prod = (long double)d[0].f
                                 * (long double)RE_GLOBAL(const float, 0x0053bfe4);
        d = self->slotData;                                  // 0x0044c45f
        d[12].i = ((long double)self->energy > prod) ? 1 : 0;
    } else {
        d = self->slotData;                                  // 0x0044c45f
        d[12].i = 0;                                         // 0x0044c45d XOR, 0x0044c465
    }
    if (flagB != 0                                           // 0x0044c468-6e
        && self->slotData[12].i == 0                         // 0x0044c470-79
        && self->fortress
           == ((CCameraController *)g_pCameraController_5bde80)->targetFortress) {
        SoundAccumChannel(g_SoundMgr_5b78c8, 0xd2);          // 0x0044c48b-96 (cue 210)
    }
}
RE_REPLACE_SIG(0x0044c180, Comp_TickBehavior_Type8, "component", "83ec145356");

// (M143u merge:) Net_GetParamValue 0x0041fff0 with THREE arguments (0x00447317 and
// 0x00447833 push one out-pointer only; caller ADD ESP,0xc, RET 0) and Net_SetParamValue
// 0x0041f710 with THREE arguments (0x00447694-0x004476a6, RET 0) - both through the
// variadic Net_GetParam / Net_SetParam macros at the file top (identical dword pushes).

// 0x004472d0 (991 B, LAB_004472d0..0x004476ae RET; the switch table sits INSIDE the block
// at 0x004476b0..0x004476bf - read_memory THIS session gives 0x00447338, 0x0044733f,
// 0x004473c3, 0x0044764f, so d[8] = 0..3 and JA 0x00447694 takes the default for any other
// value, including a negative one). The tick Comp_FireHandler_06 (0x004471b0) arms; the
// name RingSpawn is ours (the four-phase machine below). __thiscall(Comp *self), SUB
// ESP,0x48 + PUSH ESI/EDI, plain RET.
// Frame slot E-0x48 ("ready") is the ONE value shared with the net-parameter record: the
// authority computes it as (energy >= shotEnergy) (FLD shotEnergy, FLD energy, FCOMPP,
// TEST AH,0x1 = C0 LESS-or-NaN), a non-authority reads it from CFortressComponent
// _GetNetParamValue 0x0041fff0 with three arguments, and every path ends by writing it
// back through Net_SetParamValue 0x0041f710 (three arguments, 0x00447694-0x004476a6).
// d[8] is the phase:
//   0: d[8] = 1, then falls into 1 (the case table entry is the store itself);
//   1: cue 0x49 at the fortress when the authority and g_TickInFrame == 0, then
//      StepAnimChannel(animChannel[1], ch 1, lo 0.0, hi d[1], vel &d[3], mode 0); when it
//      returns non-zero: d[8]++ and animChannel[1] = the raw dword of d[1] (0x004473bc);
//   2: ready == 0 -> d[8] = 3 (0x00447646). Otherwise the same cue, then
//      StepAnimChannel(animChannel[1], ch 1, lo d[1], hi d[2], vel &d[5], mode 1), and for
//      the authority a step counter: d[10]++ and, only when the OLD d[10] equalled d[9],
//      the 0x00447458 ring block below, after which d[10] = 0. Then (all paths) when
//      fort->field1d4c is STRICTLY greater than d[7].f and ordered (FCOMP + TEST AH,0x41 =
//      skip on C3-equal/NaN or C0-less/NaN) d[8]++; field1d4c is a uint32 dword, FLD as float.
//   3: StepAnimChannel(animChannel[1], ch 1, lo 0, hi d[2], vel &d[4], mode 0); on a zero
//      return nothing more, else animChannel[1] = 0, behaviorTick[curSlot] = 0 (the tick
//      disarms itself) and stateFlags (+0x438) gets bit 0 through the original's OR AL,1
//      (OR AL,0x1 at 0044768c: the load and store are full dwords, ALL 32 bits stay).
// The ring block (case 2, one cycle per d[9] steps): energy -= shotEnergy (x87expr
// 00447478), then eight FastMath_Cos 0x004ada30 calls build four points around the
// fortress from its local placement (localPos.x/+0x00 and localPos.z/+0x08 of the ctor
// transform 0x0043e911-95), the fortress heading h and the angle sum
// S = placementAngle(0x5c4) + h + def[0x1bc] + def->angleOffset(0xdc) (x87expr 004474b4:
// the second FLD of the heading at 0x00447499 is FXCH'd past and only feeds the FSUBP).
// The frame run E-0x24..E-0x0c is the argument vector of
// Comp_SpawnAttachedEffect(self, &type2, pos3, 0x005b0bd0, d[6], outPos) (0x004475f5-0x00447613,
// RET 0x14, the same shape as the 0x00446e27 call at component.cpp:6483):
//   E-0x24 = wx - cos5*K(bfa0), E-0x20 = posY - K(bf9c), E-0x1c = wz - cos6*K(bfa0),
//   E-0x18 = wx - cos7*K(bfa8), E-0x14 = posY - K(bfa4), E-0x10 = wz - cos8*K(bfa8),
//   E-0x0c = the outPos the spawner writes.
// with wx = cos2*localPos.x + cos1*localPos.z + fort->posX (x87expr 00447519) and
//      wz = cos4*localPos.z + fort->posZ - cos3*localPos.x (x87expr 00447574),
//   cos1 = cos3 = cos(h - pi*[0x0053bf5c]), cos2 = cos4 = cos(h), cos5 = cos7 =
//   cos(S - pi*[0x0053bf5c]), cos6 = cos8 = cos(S) - the arguments of cos1/cos3 and of
//   cos6/cos8 are re-computed by the asm on every call, and the cos6/cos8 arguments are
//   the PUSHed dword of the S slot (0x00447586/0x0044758a and 0x004475d7), i.e. S itself.
// Every store keeps the x87 one-round-to-float semantics (long double chain, one cast);
// the constants are read as live dwords (0x0053bf50 pi, 0x0053bf5c 0.5, 0x0053bf9c -10.0,
// 0x0053bfa0 -2.0, 0x0053bfa4 1.5, 0x0053bfa8 -15.0 in the Ghidra image, per the Q104
// rule). Armable at RE_SELFTEST(0x004472d0) (140l-7a) EXCEPT the ring block: it spawns
// through the projectile engine 0x00449be0 (live arrays, free chain); see that test.
void __thiscall Comp_TickBehavior_RingSpawn(Comp *self)
{
    uint32_t ready;                                        // frame slot E-0x48
    if (self->isAuthority != 0) {
        // FLD [ESI+0x598]; FLD [ESI+0x558]; FCOMPP -> compare energy with shotEnergy;
        // TEST AH,0x1 (C0 = LESS or UNORDERED) -> 0, else 1.
        ready = (self->energy >= self->shotEnergy) ? 1u : 0u;   // 0x004472e1-0x00447300
    } else {
        Net_GetParam(self, self->curSlot, &ready);        // 0x0044730a-0x0044731c
    }

    BehaviorWord *d = self->slotData;                      // 0x0044731f
    switch (d[8].i) {                                      // 0x00447325-31 (JA = default)
    case 0:
        d[8].i = 1;                                        // 0x00447338 (table entry 0)
        [[fallthrough]];
    case 1: {
        if (self->isAuthority != 0 && g_TickInFrame == 0) {     // 0x0044733f-0x00447350
            CFortress *f = self->fortress;                     // 0x00447352
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x49,
                               f->posX, g_DefaultWeatherCamY_589a84, f->posZ, 0);
        }
        d = self->slotData;                                  // 0x0044737c
        if (Comp_StepAnimChannel(self, &self->animChannel[1], 1, 0.0f, d[1].f,
                                 &d[3].f, 0) != 0) {          // 0x00447382-99
            d = self->slotData;                              // 0x004473a6
            d[8].i++;                                        // 0x004473af-0x004473b0
            d = self->slotData;                              // 0x004473b3
            self->animChannel[1] = d[1].f;                   // 0x004473bc raw dword copy
        }
        break;
    }
    case 2: {
        if (ready == 0) {
            d[8].i = 3;                                      // 0x00447646
            break;
        }
        if (self->isAuthority != 0 && g_TickInFrame == 0) {     // 0x004473cf-0x004473e0
            CFortress *f = self->fortress;                     // 0x004473e2
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x49,
                               f->posX, g_DefaultWeatherCamY_589a84, f->posZ, 0);
        }
        d = self->slotData;                                  // 0x0044740c
        Comp_StepAnimChannel(self, &self->animChannel[1], 1,
                             d[1].f, d[2].f, &d[5].f, 1);     // 0x00447412-2b
        if (self->isAuthority != 0) {                        // 0x00447430-38
            d = self->slotData;                              // 0x0044743e
            const int32_t nOld = d[10].i;                    // ECX (integer views only)
            d[10].i = nOld + 1;                              // 0x0044744c-4f
            if (nOld == d[9].i) {                            // 0x0044744a JNZ 0x00447625
                CFortress *fort = self->fortress;            // 0x0044745e
                const uint8_t *pDef = (const uint8_t *)self->def;  // 0x00447464 (+0x54c)
                // x87expr 00447478: [ESI + 0x558]:float
                //                = ([ESI + 0x558]:float - [ESI + 0x598]:float);
                self->energy = (float)((long double)self->energy
                                       - (long double)self->shotEnergy);
                // x87expr 004474b4 slot E-0x44 = ((([ESI + 0x5c4] + [EDI + 0x20c])
                //                + [EAX + 0x1bc]) + [EAX + 0xdc]);  (def +0xdc =
                // angleOffset, +0x1bc has no named field -> raw read, as in
                // fortress.cpp's CComponentDef stat pairs)
                const float h = fort->heading;               // 0x00447489 / 0x00447499
                const float f1bc = *(const float *)(pDef + 0x1bc);
                // The heading enters ONCE: the FLD [EDI+0x20c] at 0x00447499 is FXCH'd
                // past at 0x0044749f and never added here (it is the left operand of the
                // FSUBP at 0x004474ba that builds the cos1 argument) - x87expr 004474b4
                // confirms: (([ESI+0x5c4] + [EDI+0x20c]) + [EAX+0x1bc]) + [EAX+0xdc].
                const float fAngS = (float)((long double)self->placementAngle
                                            + (long double)h
                                            + (long double)f1bc
                                            + (long double)self->def->angleOffset);
                // x87expr 004474bc / 004474c8: the two local placement floats and the
                // fortress Y stay in frame slots E-0x30 / E-0x28 / E-0x38.
                const float locX = self->localPos.x;         // [ESI + 0x00]
                const float locZ = self->localPos.z;         // [ESI + 0x08]
                // pi * [0x0053bf5c] stays an 80-bit product: the asm FMULs (0x00447485-8b,
                // 0x00447502, 0x004475ad) and the FSTP of the SUBTRACTED value is the only
                // rounding step, so pre-rounding this product would change the argument.
                const long double fPiHalf
                    = (long double)RE_GLOBAL(const float, 0x0053bf50)
                      * (long double)RE_GLOBAL(const float, 0x0053bf5c);
                const float cos1 = FastMath_Cos((float)((long double)h - fPiHalf)); // 004474cf
                const float cos2 = FastMath_Cos(h);                                 // 004474df
                // x87expr 00447519 slot E-0x3c = (((ret_004474df * slot[E-0x30])
                //                + (slot[E-0x40] * slot[E-0x28])) + [EDI + 0x1fc]);
                const float wx = (float)((long double)cos2 * (long double)locX
                                         + (long double)cos1 * (long double)locZ
                                         + (long double)fort->posX);
                const float cos3 = FastMath_Cos((float)((long double)h
                                                        - (long double)fPiHalf));  // 00447520
                const float cos4 = FastMath_Cos(h);                               // 00447530
                // x87expr 00447574 slot E-0x34 = (((ret_00447530 * slot[E-0x28])
                //                + [EDI + 0x200]) - (slot[E-0x40] * slot[E-0x30]));
                const float wz = (float)((long double)cos4 * (long double)locZ
                                         + (long double)fort->posZ
                                         - (long double)cos3 * (long double)locX);
                const float cos5 = FastMath_Cos((float)((long double)fAngS
                                                        - (long double)fPiHalf));  // 0044757b
                const float cos6 = FastMath_Cos(fAngS);                            // 00447593
                const float cos7 = FastMath_Cos((float)((long double)fAngS
                                                        - (long double)fPiHalf));  // 004475cc
                const float cos8 = FastMath_Cos(fAngS);                            // 004475e0
                float vec[9] = {};                           // frame run E-0x24 .. E-0x04 (outPos is 3 floats at E-0x0c..E-0x04)
                // x87expr 0044758f / 004475a3 / 004475dc / 00447604
                vec[0] = (float)((long double)wx
                                 - (long double)cos5 * RE_GLOBAL(const float, 0x0053bfa0));
                // x87expr 0044756f slot E-0x20 = ([EDI + 0x294] - g_0053bf9c)
                vec[1] = (float)((long double)fort->posY
                                 - RE_GLOBAL(const float, 0x0053bf9c));
                vec[2] = (float)((long double)wz
                                 - (long double)cos6 * RE_GLOBAL(const float, 0x0053bfa0));
                vec[3] = (float)((long double)wx
                                 - (long double)cos7 * RE_GLOBAL(const float, 0x0053bfa8));
                // x87expr 004475c5 slot E-0x14 = ([EDI + 0x294] - g_0053bfa4)
                vec[4] = (float)((long double)fort->posY
                                 - RE_GLOBAL(const float, 0x0053bfa4));
                vec[5] = (float)((long double)wz
                                 - (long double)cos8 * RE_GLOBAL(const float, 0x0053bfa8));
                vec[6] = 0.0f;                               // E-0x0c: outPos (written)
                Comp_SpawnAttachedEffect(self, (int32_t)(uintptr_t)&vec[0], &vec[3],
                                         0x005b0bd0, (int32_t)d[6].u, &vec[6]);
                d = self->slotData;                          // 0x00447618
                d[10].i = 0;                                 // 0x0044761e
            }
        }
        // 0x00447625: reached by non-authority, by unequal counters and by the ring path.
        {
            CFortress *fort = self->fortress;                // 0x00447625
            d = self->slotData;                              // 0x0044762b
            // FLD [EDX+0x1d4c]; FCOMP [ECX+0x1c]; TEST AH,0x41 -> skip unless STRICTLY
            // greater AND ordered.
            float thr1d4c; memcpy(&thr1d4c, &fort->field1d4c, 4);   // 00447631 FLD dword
            // (field1d4c is a uint32_t, component.h:1201: RAW FLOAT BITS, not the integer
            // conversion `(long double)fort->field1d4c` - same rule as component.cpp:7081).
            if ((long double)thr1d4c > (long double)d[7].f)
                d[8].i++;                                    // 0x00447641
        }
        break;
    }
    case 3: {
        d = self->slotData;                                  // EAX from 0x00447646 path
        if (Comp_StepAnimChannel(self, &self->animChannel[1], 1, 0.0f, d[2].f,
                                 &d[4].f, 0) != 0) {         // 0x0044764f-66
            self->animChannel[1] = 0.0f;                     // 0x00447675
            self->behaviorTick[self->curSlot] = 0;           // 0x0044767b (+0x1b4)
            // 00447686 MOV EAX,[ESI+0x438]; 0044768c OR AL,0x1; 0044768e MOV [ESI+0x438],EAX.
            // 140l-7a: bit 0 is set and every other bit is KEPT (the old 0xffffff00 mask
            // cleared bits 1-7, which the self-test draws at st.ret byte 8):
            self->stateFlags |= 1u;
        }
        break;
    }
    default:
        break;
    }

    Net_SetParam(self, self->curSlot, ready);              // 0x00447694-0x004476a6
}
RE_REPLACE_SIG(0x004472d0, Comp_TickBehavior_RingSpawn, "component", "83ec48568b");

// 0x004488a0 (1,317 B, sig 83ec345356; LAB_004488a0..0x00448dc4): the tick
// Comp_FireHandler_14 (0x00448830) arms. __thiscall(self), SUB ESP,0x34 + PUSH EBX/ESI/EDI,
// plain RET - EVERY case has its own epilogue (0x00448a91-97, 0x00448be7-f3, 0x00448cfd,
// 0x00448d0a, 0x00448d89, 0x00448dc4), so each C case returns.
// Switch on slotData d[0] (0x004488ae-b3: MOV EAX,[ESI+0x1d4]; MOV ECX,[EAX]; CMP ECX,6;
// JA 0x00448dbe). The jump table is the data right after the last case, 0x00448dc8
// (Ghidra read_memory this session: 0x004488c0, 0x004488f1, 0x0044891b, 0x00448a98,
// 0x00448bee, 0x00448d0b, 0x00448d8a = cases 0..6), so lift_asm carries it as data; JA is
// unsigned, so any other d[0] (negative included) takes 0x00448dbe = plain return.
// Frame slots: asm.py and x87expr.py print slot[?] across the whole body (the depth tracker
// cannot cross `JMP dword ptr [ECX*0x4 + 0x448dc8]`), so the map below was resolved from the
// frame base - SUB ESP,0x34 gives 13 dwords E-0x34..E-0x04, i.e. [ESP+0xc]..[ESP+0x3c] while
// no argument is in flight - plus the pushes counted at each site. Each store line names the
// slot it writes and was matched against the operand in the disassembly:
//   E-0x34 (L0)      the StepAnimChannel velocity slot (its vel* argument, and the value the
//                    shared tail LAB_00448cda compares against [0x0053bf74] = 0.0f)
//   E-0x30, E-0x2c,
//   E-0x28 (L1-L3)   the three FST'd differences the lead squares multiply by
//   E-0x24..E-0x1c   (L4-L6) the first GetMuzzleWorldPosition triple
//   E-0x18..E-0x10   (L7-L9) the second GetMuzzleWorldPosition triple
//   E-0x0c..E-0x04   (L10-L12) the Comp_SpawnAttachedEffect outPos triple
// In cases 2 and 3 the +1 dword of BOTH triples is overwritten with fortress posY: FLD
// [fort+0x294] (0x004489a4 / 0x00448af4), FST [E-0x14] then FSTP [E-0x20] (0x004489b3/9b7 /
// 0x00448b03/07, three pushes in flight). That +1 overwrite reaches only the
// Comp_SpawnAttachedEffect `pos` argument (the socket-1 triple): the lead helper below
// reads x and z of BOTH triples (E-0x18/E-0x10 and E-0x24/E-0x1c) and never E-0x14/E-0x20,
// and outPos[1] (E-0x08) is written but never read.
// M140l-6a (2026-12-06): the five phase-advance tests were INVERTED in the shipped body. The
// asm tail LAB_00448cda (0x00448cda-f5, sed 94523-94535) runs `INC [EAX]` (d[0]++) only when
// TEST AH,0x40 finds C3 SET after `FCOMP [0x0053bf74]` = 0.0f - EQUAL or NaN, exactly FpuEq -
// and JZ 0x00448dbe skips the increment when C3 is CLEAR; case 5's twin at 0x00448d5a-81 skips
// BOTH the SoundAccumChannel(0xb6) call and the INC the same way. C at 9111/9119/9140/9209 had
// `if (!FpuEq) d[0]++` and case 5 `if (FpuEq) return;` - all five now match the flags.
// Armable subset NOW has a RE_SELFTEST (st_component.cpp): cases 0/1 (StepAnimChannel mode 0
// stores vel = 0.0f on the 0044de05 clamp), case 4 with (self+0x400) == 0 (LAB_00448cfe sets
// d[0] = 1), case 6 and the JA default. Cases 2/3 and case 4 with a live target still run
// GetMuzzleWorldPosition/Comp_SpawnAttachedEffect (projectile engine), and case 5 needs a
// sound-manager buffer for 0x005221c0 this test does not set up.
static void Comp_LeadOntoAnimChannel2(Comp *self, const float *mz1, const float *mz2,
                                      const float *out)
{
    // The identical blocks of case 2 (0x00448a04-0x00448a86) and case 3
    // (0x00448b54-0x00448bda): byte-identical except FLD/FSTP [EBX] (EBX = &self + 0xe4
    // from 0x00448963) versus FLD/FSTP [ESI + 0xe4]. tools/scripts/x87expr.py 0x004488a0:
    //   00448a2e / 00448b7e  slot = (slot - slot)   FST [E-0x30]  -> f1 = out[0] - mz2[0]
    //   00448a34 / 00448b84  slot = (slot - slot)   FST [E-0x2c]  -> f2 = out[2] - mz2[2]
    //   00448a3a / 00448b8a  slot = (slot - slot)   FST [E-0x28]  -> f3 = mz1[0] - mz2[0]
    //   00448a6e / 00448bc2  slot = sqrt((((s-s)*s) + ((s-s)*s)))      FST [E-0x28], unread
    //   00448a76 / 00448bca  slot = sqrt((((s-s)*s) + ((s-s)*(s-s))))  FST [E-0x28], unread
    //   00448a86  [EBX]:float = (((sqrt(A)/sqrt(B)) * ([EBX]:float - g_0053bfb4:float))
    //                            - g_0053bfb8:float)     (same shape at 00448bda, [ESI+0xe4])
    const long double d1 = (long double)out[0] - (long double)mz2[0];  // 0x00448a04 FLD [E-0x0c], 00448a16 FSUB [E-0x24]
    const long double d2 = (long double)out[2] - (long double)mz2[2];  // 0x00448a08 FLD [E-0x04], 00448a1c FSUB [E-0x1c]
    const long double d3 = (long double)mz1[0] - (long double)mz2[0];  // 0x00448a0c FLD [E-0x18], 00448a22 FSUB [E-0x24]
    // F10 chunk 2 (A924r, 2nd check A724r UNSURE): the fourth FLD is [ESP + 0x30] = E-0x10,
    // NOT [E-0x14]. At 0x00448a10 no push is in flight (SUB ESP,0x34 + PUSH EBX/ESI/EDI,
    // the 5 SpawnAttachedEffect pushes popped by its RET 0x14), so [ESP+0x30] = E-0x10 =
    // mz1[2]; mz1[1] (E-0x14) is the slot the fortress posY FST at 0x004489b3 overwrote.
    // x87expr.py 0x004488a0 --from 0x00448a04 --to 0x00448a8d prints it:
    //   00448a76 slot[E-0x28] = sqrt((((slot[E-0x18] - slot[E-0x24]) * slot[E-0x28])
    //                                 + ((slot[E-0x10] - slot[E-0x1c]) * (slot[E-0x10] - slot[E-0x1c]))));
    const long double d4 = (long double)mz1[2] - (long double)mz2[2];  // 0x00448a10 FLD [E-0x10], 00448a28 FSUB [E-0x1c]
    volatile float f1 = (float)d1;        // 0x00448a2e FST [E-0x30]: the dword is stored and
    volatile float f2 = (float)d2;        // 0x00448a34 FST [E-0x2c]:  re-read by the FMUL
    volatile float f3 = (float)d3;        // 0x00448a3a FST [E-0x28]:  below, so the rounding
                                          // is observable (store-forwarding would skip it).
    // FMUL [E-0x30] 0x00448a42, FMUL [E-0x2c] 0x00448a4a, FADDP 0x00448a5e, FSQRT 0x00448a66
    const long double s1 = x87_fsqrt(d1 * (long double)f1 + d2 * (long double)f2);
    // FMUL [E-0x28] 0x00448a58, FMUL ST3 (raw register, NOT a stored slot) 0x00448a62,
    // FADDP ST4,ST0 0x00448a6a, FSQRT 0x00448a74
    const long double s2 = x87_fsqrt(d3 * (long double)f3 + d4 * d4);
    const long double chan = (long double)self->animChannel[2];  // 0x00448a46 FLD [EBX] / 0x00448b96 FLD [ESI+0xe4]
    // FDIVP ST3,ST0 = s1/s2 (0x00448a7a), FMULP ST2 with (chan - [0x0053bfb4]) (0x00448a7c,
    // FSUB 0x00448a50), FSUB [0x0053bfb8] (0x00448a80), FSTP (0x00448a86) - ONE rounding at
    // the end. Ghidra read_memory 0x0053bfa8 this session: [0x0053bfb4] = 3e4ccccd = 0.2f and
    // [0x0053bfb8] = be4ccccd = -0.2f, i.e. the lead is ratio*(chan-0.2f)+0.2f; read as live
    // dwords (the Q104 rule). The d4 register left on the stack is dropped by FSTP ST0 at
    // 0x00448a8d / 0x00448be3.
    self->animChannel[2] = (float)((s1 / s2) * (chan - RE_GLOBAL(const float, 0x0053bfb4))
                                   - RE_GLOBAL(const float, 0x0053bfb8));
}

void __thiscall Comp_TickBehavior_MuzzleLead(Comp *self)
{
    BehaviorWord *d = self->slotData;                      // 0x004488a8 (EAX also serves all cases)
    switch (d[0].i) {                                      // 0x004488ae-b3
    case 0: {
        float vel = 0.1f;                                  // L0: 0x004488df MOV [ESP+0x24],0x3dcccccd
        self->energy = 0.0f;                               // 0x004488d9 MOV [ESI+0x558],EDI (raw 0 dword)
        Comp_StepAnimChannel(self, &self->animChannel[1], 1, 0.0f, 1.0f, &vel, 0);  // 0x004488e7
        if (FpuEq(vel, RE_GLOBAL(const float, 0x0053bf74)))
            d[0].i++;                                      // LAB_00448cda-f5: FCOMP + TEST AH,0x40
        return;                                            // JZ 0x00448dbe when C3 CLEAR (!FpuEq)
    }
    case 1: {
        float vel;
        memcpy(&vel, &d[1].u, 4);                           // L0: 0x0044890d MOV [ESP+0x24],EDX (raw dword)
        Comp_StepAnimChannel(self, &self->animChannel[2], 2, 0.0f, 0.2f, &vel, 0);  // 0x00448911
        if (FpuEq(vel, RE_GLOBAL(const float, 0x0053bf74)))
            self->slotData[0].i++;                          // LAB_00448cda
        return;
    }
    case 2: {
        if (g_TickInFrame == 0) {                           // 0x0044891b-24
            CFortress *f = self->fortress;                  // 0x00448926
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x3d, f->posX,
                               g_DefaultWeatherCamY_589a84, f->posZ, 0);   // 0x0044894a
        }
        d = self->slotData;                                 // 0x0044894f
        float vel;
        memcpy(&vel, &d[2].u, 4);                           // L0: 0x0044896e MOV [ESP+0x1c],ECX (4 pushes)
        Comp_StepAnimChannel(self, &self->animChannel[2], 2, 0.2f, 1.0f, &vel, 0);  // 0x00448977
        float mz2[3], mz1[3], out[3];                       // L4-L6, L7-L9, L10-L12
        CFortressComponent_GetMuzzleWorldPosition(self, 2, mz2);   // 0x00448985 (LEA [ESP+0x1c], PUSH 2)
        CFortressComponent_GetMuzzleWorldPosition(self, 1, mz1);   // 0x00448993 (LEA [ESP+0x28], PUSH 1)
        mz1[1] = self->fortress->posY;                      // 0x004489b3 FST [E-0x14] (3 pushes in flight)
        mz2[1] = mz1[1];                                    // 0x004489b7 FSTP [E-0x20]
        if (Comp_SpawnAttachedEffect(self, (int32_t)(uintptr_t)&mz2[0], mz1,
                                     0x005b0e40, 0, out) == 0) {   // 0x004489c3 (RET 0x14, 5 pushes)
            if (FpuEq(vel, RE_GLOBAL(const float, 0x0053bf74)))    // 0x004489ca JZ LAB_00448cda
                self->slotData[0].i++;
            return;
        }
        d = self->slotData;                                 // 0x004489d0 / 0x004489f1
        *(CFortress **)((uint8_t *)self + 0x400) = g_TargetFortress_574ca8;  // 0x004489e8 [ESI+0x400]
        memcpy(&d[3].u, &out[0], 4);                        // 0x004489ee MOV [EAX+0xc],EDX
        memcpy(&d[4].u, &out[2], 4);                        // 0x004489fb MOV [EAX+0x10],ECX
        // 0x004489e0 also zeroes the L0 velocity slot; nothing reads it on this path.
        Comp_LeadOntoAnimChannel2(self, mz1, mz2, out);
        self->slotData[0].i += 2;                           // 0x00448a88-8f (ESI = slotData since 004489fe)
        return;                                             // 0x00448a91-97
    }
    case 3: {
        if (g_TickInFrame == 0) {                           // 0x00448a98-a1
            CFortress *f = self->fortress;                  // 0x00448aa3
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x3d, f->posX,
                               g_DefaultWeatherCamY_589a84, f->posZ, 0);   // 0x00448ac7
        }
        float mz2[3], mz1[3], out[3];                       // L4-L6, L7-L9, L10-L12
        CFortressComponent_GetMuzzleWorldPosition(self, 2, mz2);   // 0x00448ad5 (LEA [ESP+0x1c], PUSH 2)
        CFortressComponent_GetMuzzleWorldPosition(self, 1, mz1);   // 0x00448ae3 (LEA [ESP+0x28], PUSH 1)
        mz1[1] = self->fortress->posY;                      // 0x00448b03 FST [E-0x14]
        mz2[1] = mz1[1];                                    // 0x00448b07 FSTP [E-0x20]
        if (Comp_SpawnAttachedEffect(self, (int32_t)(uintptr_t)&mz2[0], mz1,
                                     0x005b0e40, 0, out) == 0)
            return;                                         // 0x00448b1a JZ 0x00448dbe (no tail test)
        d = self->slotData;                                 // 0x00448b20 / 0x00448b41
        *(CFortress **)((uint8_t *)self + 0x400) = g_TargetFortress_574ca8;  // 0x00448b38
        memcpy(&d[3].u, &out[0], 4);                        // 0x00448b3e MOV [EAX+0xc],EDX
        memcpy(&d[4].u, &out[2], 4);                        // 0x00448b4b MOV [EAX+0x10],ECX
        // 0x00448b30 MOV [ESP+0xc],0 zeroes the L0 slot: this case runs no StepAnimChannel
        // and reads the slot nowhere, so the store has no observable effect.
        Comp_LeadOntoAnimChannel2(self, mz1, mz2, out);
        self->slotData[0].i++;                              // 0x00448be0-e5 (EAX = slotData from 00448b4e)
        return;                                             // 0x00448be7-f3
    }
    case 4: {
        CFortress *tgt = *(CFortress **)((uint8_t *)self + 0x400);  // 0x00448bee
        if (tgt == 0) {
            self->slotData[0].i = 1;                        // LAB_00448cfe: MOV [EAX],1 (EAX from 004488a8)
            return;
        }
        if (g_TickInFrame == 0) {                           // 0x00448bfe-00448c04
            CFortress *f = self->fortress;                  // 0x00448c06
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x3d, f->posX,
                               g_DefaultWeatherCamY_589a84, f->posZ, 0);   // 0x00448c2a
        }
        float mzA[3], mzB[3];                               // L7-L9 (first call), L4-L6 (second)
        CFortressComponent_GetMuzzleWorldPosition(self, 1, mzA);   // 0x00448c38 (LEA [ESP+0x28], PUSH 1)
        float vel = -self->slotData[2].f;                   // L0: 0x00448c49 FLD [ECX+0x8], FCHS,
                                                            //      0x00448c60 FSTP [E-0x34] (exact sign flip)
        Comp_StepAnimChannel(self, &self->animChannel[2], 2, 0.2f, 1.0f, &vel, 0);  // 0x00448c67
        CFortressComponent_GetMuzzleWorldPosition(self, 1, mzB);   // 0x00448c75 (LEA [ESP+0x1c], PUSH 1)
        // x87expr.py 0x004488a0 --from 0x00448c49 --to 0x00448d18:
        //   00448ca8 slot = (slot - slot)                 FSTP [E-0x28] (L3)
        //   00448cbe [EAX + 0x1fc]:float = ((slot - slot) + [EAX + 0x1fc]:float)  (raw dz... see below)
        //   00448cd4 [EAX + 0x200]:float = (slot + [EAX + 0x200]:float)
        const long double mdx = (long double)mzB[0] - (long double)mzA[0];  // 0x00448c7a FLD [E-0x24], 00448c7e FSUB [E-0x18]
        const long double mdz = (long double)mzB[2] - (long double)mzA[2];  // 0x00448c82 FLD [E-0x1c], 00448c8c FSUB [E-0x10]
        tgt->velZ240 = 0.0f;                                // 0x00448c90 MOV [EDX+0x240],EDI
        tgt->velX23c = 0.0f;                                // 0x00448c9c MOV [EAX+0x23c],EDI
        volatile float mzSlot = (float)mdz;                 // 0x00448ca8 FSTP [E-0x28]
        tgt->f244 = 0.0f;                                   // 0x00448cac MOV [ECX+0x244],EDI
        // mdz is FSTP'd (rounded once) and only mdx stays in the register: the posX add uses
        // the RAW difference, the posZ add re-loads the stored dword (x87expr 00448cbe vs
        // 00448cd4 print exactly that difference).
        tgt->posX = (float)(mdx + (long double)tgt->posX);  // 0x00448cb8 FADD [EAX+0x1fc], FSTP
        tgt->posZ = (float)((long double)mzSlot + (long double)tgt->posZ);  // 0x00448cca FLD [E-0x28], FADD, FSTP
        if (FpuEq(vel, RE_GLOBAL(const float, 0x0053bf74)))
            self->slotData[0].i++;                          // falls into LAB_00448cda
        return;
    }
    case 5: {
        float vel = -self->slotData[1].f;                   // L0: 0x00448d0b FLD [EAX+0x4], FCHS, 00448d18 FSTP
                                                            // x87expr 00448d18 slot = -([EAX + 0x4]:float)
        CFortress *tgt = *(CFortress **)((uint8_t *)self + 0x400);  // 0x00448d0e
        if (tgt != 0) {
            tgt->velZ240 = 0.0f;                            // 0x00448d20
            tgt->velX23c = 0.0f;                            // 0x00448d2c
            tgt->f244 = 0.0f;                               // 0x00448d38
        }
        Comp_StepAnimChannel(self, &self->animChannel[2], 2, 0.0f, 0.2f, &vel, 0);  // 0x00448d55
        if (!FpuEq(vel, RE_GLOBAL(const float, 0x0053bf74)))
            return;                                         // 0x00448d69 JZ 0x00448dbe (C3 CLEAR)
        SoundAccumChannel(g_SoundMgr_5b78c8, 0xb6);         // 0x00448d6b-76
        self->slotData[0].i++;                              // 0x00448d7b-81
        return;
    }
    case 6: {
        CFortress *tgt = *(CFortress **)((uint8_t *)self + 0x400);  // 0x00448d8a
        if (tgt != 0) {
            tgt->velZ240 = 0.0f;                            // 0x00448d96
            tgt->velX23c = 0.0f;                            // 0x00448da2
            tgt->f244 = 0.0f;                               // 0x00448dae
        }
        self->f52c = 1.0f;                                  // 0x00448db4 MOV [ESI+0x52c],0x3f800000
        return;                                             // falls into 0x00448dbe
    }
    default:
        return;                                             // 0x00448dbe (JA at 0x004488b3)
    }
}
RE_REPLACE_SIG(0x004488a0, Comp_TickBehavior_MuzzleLead, "component", "83ec345356");

// 0x0044d410 (1,477 B, sig 83ec145356; LAB_0044d410..0x0044d9d4): the tick
// Comp_InitBehavior_Type14 (0x0044d370, kBehaviorInit table 0x005477e8 slot 14) arms.
// __thiscall(self), SUB ESP,0x14 + PUSH EBX/ESI/EDI, plain RET (every stage-2 case ends in
// its own POP/ADD ESP,0x14/RET epilogue). The listing labels both blocks switchD/caseD_*:
//   stage 1 at 0x0044d430 switches on slotData d[2] (CMP EAX,5 + JA 0x0044d63e at
//     0x0044d428-2a; table 0x0044d9d8, six entries 0x0044d437/64/99/b0, 0x0044d502,
//     0x0044d521); its cases run by FALL-THROUGH - each gate that fails jumps to the
//     stage-2 entry at 0x0044d63e, each gate that passes stores the next d[2] and drops into
//     the next case. LAB_0044d628 (the reset: d[2] = 0, d[3] = 1) also falls into stage 2.
//   stage 2 at 0x0044d650 switches on slotData d[3] (CMP EAX,6 + JA 0x0044d9ce; table
//     0x0044d9f0, seven entries 0x0044d657, 676, 78d, 7e2, 805, 8b6, 92f).
// Both tables are the data immediately after the block (Ghidra read_memory 0x0044d9d0 and
// 0x0044d9e8 this session), so lift_asm carries them.
// Frame slots: asm.py/x87expr.py print slot[?] through most of this function (the
// tracker cannot cross the two JMP tables), so the map was resolved from the frame base
// and recounted for every store/load site (F10-14, audit A924z29): SUB ESP,0x14
// (0x0044d410) plus PUSH EBX/ESI/EDI (0x0044d413/14/17) leave ESP at E-0x20 in the body,
// and the FastMath_Cos arguments are popped by its RET 4 (0x004ada6b), as
// ApplyRadialTerrainEffect pops its three arguments - so ESP is E-0x20 again between the
// blocks. With that, [ESP+0xc] = E-0x14, [ESP+0x10] = E-0x10 and [ESP+0x1c] = E-0x08:
//   E-0x14  the StepAnimChannel velocity slot (LEA [ESP+0xc] at 0x0044d6be/0044d7a1/...
//   E-0x10  stage-1 case 3's FST of the terrain distance (0x0044d4c7, re-loaded by its
//           own FCOMP at 0x0044d4e0) AND case 5's two saved FastMath_Cos results: both
//           0x0044d556 and 0x0044d5a4 are FSTP [ESP+0x10] with ESP = E-0x20, re-loaded
//           at 0x0044d560/0x0044d5c9 (x87expr: "0044d5a4 slot[E-0x10]")
//   E-0x0c  case 5's world-X sum: 0x0044d591 PUSH ECX (ESP = E-0x24), 0x0044d592 FSTP
//           [ESP+0x18] (x87expr: "0044d592 slot[E-0xc]")
//   E-0x08  case 5's fortress posY: 0x0044d52d PUSH ECX, 0x0044d53e MOV EAX,[EBX+0x294]
//           (posY, component.h:912), 0x0044d544 MOV [ESP+0x1c]
//   E-0x04  case 5's world-Z value: 0x0044d608 PUSH ECX (ESP = E-0x2c, three radial
//           arguments in flight), 0x0044d609 FSTP [ESP+0x28] (x87expr: "slot[E-0x4]")
// Every stage-2 cue-0x6d call reads all three of E-0x0c/E-0x08/E-0x04 (0x0044d69b/69f/
// 6ab, the same pattern at 0x0044d80d/811/81d, 0x0044d8be/c2/ce and 0x0044d937/93b/947):
// the first two with ESP = E-0x20 give E-0x04/E-0x08, and the third runs after two
// PUSHes so its [ESP+0x1c] is E-0x0c. Stage-1 case 5 is the only writer, so the three
// slots are uninitialised in the original on every stage-2 path that did not reach it
// (e.g. stage-1 case 3 falling into case 4, which jumps straight to stage 2). A local
// may not be left uninitialised here, so each starts as kFrameSlotNeverWritten; see
// FABLE_QUEUE Q105 for why the 1998 value cannot be recovered in this lane.
// SELF-TESTED (140z-V5b session 542, st_component.cpp): the three cue slots are only
// residue when the call did NOT run stage-1 case 5, and stage 1 switches on a PERSISTED
// slotData dword ([+0x10], 0044d425), so pinning it to 5 enters caseD_5 (0044d521) at once
// and every stage-2 cue then reads values the function wrote. The other stage-1 states are
// armed with g_TickInFrame != 0, which keeps the cue-0x6d calls off (0044d693/805/8b6/92f),
// so no unwritten slot enters the comparison. The 0x0044ea40 / 0x0044ebb0 walks run with
// their feature-list global pinned 0 (each has its own test); see the test's header.
//
// kFrameSlotNeverWritten - see the E-0x0c/E-0x08/E-0x04 note above: the original's cue-0x6d
// position comes from stack the function never wrote (frame residue of its caller, the
// behaviour-tick dispatcher). Fixed so the build stays warning-clean and the mirror has a
// defined value; NOT a claim about what the 1998 build played.
static const float kFrameSlotNeverWritten = 0.0f;

void __thiscall Comp_TickBehavior_Type14(Comp *self)
{
    BehaviorWord *d = self->slotData;                       // 0x0044d41f (MOV ECX,[ESI+0x1d4])
    // The three frame slots the stage-2 cue-0x6d position is read from (E-0x0c/E-0x08/
    // E-0x04, see the frame map above). Stage-1 case 5 is their only writer, so every
    // other stage-2 path reads stack residue in the original.
    volatile float frameE0C = kFrameSlotNeverWritten;    // E-0x0c: world X
    float frameE08 = kFrameSlotNeverWritten;             // E-0x08: fortress posY
    volatile float frameE04 = kFrameSlotNeverWritten;    // E-0x04: world Z

    switch (d[4].i) {                                       // 0x0044d425-30
    case 0:
        self->animChannel[3] = 0.0f;                        // 0x0044d443 MOV [ESI+0xe8],EDI (raw 0)
        // FLD energy(0x558); FCOMP unk554(0x554); TEST AH,0x1 = C0 (LESS-or-NaN) -> JNZ
        // stage 2, so the chain continues only when energy >= unk554 AND ordered.
        if (!(self->energy >= self->unk554))                // 0x0044d437-4e
            goto stage2;
        if (d[5].i != 0)                                    // 0x0044d454-57
            goto stage2;
        d[4].i = 1;                                         // 0x0044d45d
        [[fallthrough]];

    case 1: {
        const ld dist = CFortressComponent_GetDistanceToNearestTerrainFeature(self);  // 0x0044d466
        // FCOMP [def+0x130]; TEST AH,0x1; JZ stage 2 -> continue when the distance is LESS
        // than def->[0x130] or unordered (NaN reaches the fall-through, like C <).
        if ((long double)dist >= (long double)*(const float *)((const uint8_t *)self->def + 0x130))
            goto stage2;                                    // 0x0044d471-7c
        d[4].i = 2;                                         // 0x0044d48d (ECX from 0x0044d482)
        self->slotData[5].i = 2;                            // 0x0044d496 (EDX from 0x0044d490)
        [[fallthrough]];
    }

    case 2:
        d = self->slotData;                                 // 0x0044d499
        if (d[5].i != 3)                                    // 0x0044d4a4-a7
            goto stage2;
        d[4].i = 3;                                         // 0x0044d4ad
        [[fallthrough]];

    case 3: {
        const ld dist = CFortressComponent_GetDistanceToNearestTerrainFeature(self);  // 0x0044d4b2
        const uint8_t *pDef = (const uint8_t *)self->def;   // 0x0044d4b7
        const long double v130 = (long double)*(const float *)(pDef + 0x130);
        // x87expr 0044d4c7 FST [E-0x10]: the dword is re-read by the FCOMP at 0x0044d4e0, so
        // the round-to-float of the FSQRT result is observable -> volatile.
        volatile float distSlot = (float)dist;
        if ((long double)dist >= v130 + v130)               // 0x0044d4cb-0044d4d2: FCOMPP of
            goto reset;                                     //   dist and FADD ST0,ST0, C0 test
        const long double v134 = (long double)*(const float *)(pDef + 0x134);
        // FCOMP [E-0x10] (the rounded distance); TEST AH,0x41 (C3 = EQ-or-NaN, C0 =
        // LT-or-NaN); JNZ 0x0044d502 -> the two stores run only when 2*[def+0x134] is
        // STRICTLY greater than that dword and ordered.
        if (v134 + v134 > (long double)distSlot) {
            self->slotData[4].i = 4;                        // 0x0044d4f6 (ECX from 0x0044d4eb)
            self->slotData[5].i = 4;                        // 0x0044d4ff (EDX from 0x0044d4f9)
        }
        [[fallthrough]];
    }

    case 4:
        d = self->slotData;                                 // 0x0044d502
        if (d[5].i != 5)                                    // 0x0044d508-0b (EBX = 5 from 0x0044d418)
            goto stage2;
        d[4].i = 5;                                         // 0x0044d511
        self->slotData[5].i = 6;                            // 0x0044d51a (EDX from 0x0044d514)
        [[fallthrough]];

    case 5: {
        CFortress *fort = self->fortress;                   // 0x0044d527 (EBX = [ESI+0x3f0])
        // FLD [0x0053bfd8] (pi), FMUL [0x0053bfe4]: the product stays 80-bit until the
        // FSTP of the SUBTRACTED argument, and [0x0053bfe4] is read as a live dword (Q104).
        const long double piTimesK
            = (long double)RE_GLOBAL(const float, 0x0053bfd8)
            * (long double)RE_GLOBAL(const float, 0x0053bfe4);
        const uint8_t *pDef = (const uint8_t *)self->def;   // 0x0044d5bb
        // x87expr.py 0x0044d410 (re-run THIS session over 0x0044d583..0x0044d610; it
        // prints the store slots directly):
        //   0044d548 slot[E-0x24] = ([EBX + 0x20c]:float - (g_0053bfd8 * g_0053bfe4))
        //   0044d556 slot[E-0x10] = ret_0044d54b          cos1, re-loaded at 0044d560
        //   0044d592 slot[E-0x0c] = ((in2 + in0) + [EBX + 0x1fc]:float)
        //   0044d596 slot[E-0x24] = (in3 - in1)           the 3rd cos argument
        //   0044d5a4 slot[E-0x10] = ret_0044d599          cos3, re-loaded at 0044d5c9
        //   0044d5db [ESI + 0x558]:float = ([ESI + 0x558] - [EAX + 0x138])
        //   0044d5ff slot[E-0x28] = ([EAX + 0x134] + [EAX + 0x134])   2nd radial arg
        //   0044d609 slot[E-0x04] = (((ret_0044d5a9 * [ESI + 0x8]:float) + [EBX + 0x200]:float)
        //                             - (slot[E-0x10] * [ESI]:float))
        //   0044d60d slot[E-0x2c] = ([EAX + 0x134] * g_0053bfe4)      1st radial arg
        // E-0x0c and E-0x04 are NOT dead: the stage-2 cue-0x6d calls read them as x and
        // z (audit A924z29 findings 2/3, applied - the old note put the cos saves at
        // E-0x14, the sum at E-0x10 and posY/the z-value both at E-0x08, which came from
        // forgetting that RET 4 pops the PUSHed argument, so ESP is back at E-0x20).
        // The saved cos values round at their FSTP; the two unsaved ones cannot differ:
        // every return path of 0x004ada30 is FLD dword ptr [table] (004ada64, 004ada7f,
        // 004ada8d, 004adaa0, plus FCHS), so ST0 already holds an exact float32.
        frameE08 = fort->posY;                          // 0x0044d53e-44 MOV [ESP+0x1c],EAX
        const float heading = fort->heading;            // [EBX + 0x20c]
        volatile float cos1 = FastMath_Cos((float)((long double)heading - piTimesK));  // 0x0044d54b
        const long double cos2 = FastMath_Cos(heading);  // 0x0044d55b, register value
        volatile float cos3 = FastMath_Cos((float)((long double)heading - piTimesK));  // 0x0044d599
        const long double cos4 = FastMath_Cos(heading);  // 0x0044d5a9, register value
        const float v134 = *(const float *)(pDef + 0x134);
        const float radArg1 = (float)((long double)v134
                                      * (long double)RE_GLOBAL(const float, 0x0053bfe4)); // 0x0044d60d
        const float radArg2 = (float)((long double)v134 + (long double)v134);            // 0x0044d5ff
        const float radArg3 = *(const float *)(pDef + 0x13c);  // 0x0044d5fd PUSH EDX: the raw
                                                               // dword of def+0x13c as float
        self->energy = (float)((long double)self->energy
                               - (long double)*(const float *)(pDef + 0x138));  // 0x0044d5db
        // 0x0044d591 PUSH ECX (scratch slot) + 0x0044d592 FSTP [ESP+0x18]: ESP = E-0x24,
        // so the world-X sum is stored (rounded to float32) in E-0x0c.
        frameE0C = (float)((long double)cos2 * (long double)self->localPos.x
                           + (long double)cos1 * (long double)self->localPos.z
                           + (long double)fort->posX);
        // 0x0044d608 PUSH ECX + 0x0044d609 FSTP [ESP+0x28]: ESP = E-0x2c with the two
        // radial arguments at 0x0044d5fd/fe in flight, so the world-Z value is E-0x04.
        frameE04 = (float)((long double)cos4 * (long double)self->localPos.z
                           + (long double)fort->posZ
                           - (long double)cos3 * (long double)self->localPos.x);
        CFortressComponent_ApplyRadialTerrainEffect(self, radArg1, radArg2, radArg3);  // 0x0044d610
        // TEST AH,0x41 + JZ 0x0044d63e: the jump happens when the flags are BOTH clear, i.e.
        // strictly greater and ordered; EQ, LESS and NaN all fall into the reset block.
        if (self->energy > RE_GLOBAL(const float, 0x0053c000))
            goto stage2;                                    // 0x0044d61b-26
        goto reset;
    }

    default:
        goto stage2;                                        // 0x0044d42a JA 0x0044d63e
    }

reset:                                                      // LAB_0044d628
    d = self->slotData;                                     // 0x0044d628
    d[4].i = 0;                                             // 0x0044d62e
    self->slotData[5].i = 1;                                // 0x0044d637 (ECX from 0x0044d631)
    // falls into 0x0044d63e
stage2:
    d = self->slotData;                                     // 0x0044d63e
    switch (d[5].i) {                                       // 0x0044d644-50
    case 0:
        self->animChannel[2] = 0.0f;                        // 0x0044d657
        self->animChannel[1] = 0.0f;                        // 0x0044d65d
        self->animChannel[3] = 0.0f;                        // 0x0044d663
        self->animChannel[4] = 0.0f;                        // 0x0044d669
        return;                                             // 0x0044d66f-75

    case 1: {
        const float zero = RE_GLOBAL(const float, 0x0053c000);
        // FLD animChannel[2](0xe4); FCOMP [0x0053c000]; TEST AH,0x40 (C3 = EQ-or-NaN);
        // JNZ LAB_0044d727. FpuEq is true for unordered, as C3 is.
        if (!FpuEq(self->animChannel[2], zero)) {
            if (g_TickInFrame == 0) {                       // 0x0044d693-99
                SoundSetChannelPos(g_SoundMgr_5b78c8, 0x6d, frameE0C, frameE08, frameE04, 0);
                // 0x0044d6b3: E-0x0c (x), E-0x08 (y = posY), E-0x04 (z). The pair
                // 0x0044d69b/69f reads [ESP+0x1c]/[ESP+0x18] with ESP = E-0x20, and the
                // third read 0x0044d6ab [ESP+0x1c] runs after the PUSH EDI/PUSH EDX at
                // 0x0044d6a9/aa, so ESP = E-0x28 and the slot is E-0x0c (not E-0x04).
            }
            d = self->slotData;                             // 0x0044d6b8
            float vel = -d[1].f;                            // E-0x14: 0x0044d6c4 FLD [EAX+0x4],
                                                            //   FCHS, 0x0044d6cf FSTP (exact)
            Comp_StepAnimChannel(self, &self->animChannel[2], 2, 0.0f, 1.0f, &vel, 0);  // 0x0044d6d8
            self->animChannel[1] = 1.0f;                    // 0x0044d6e3 raw 0x3f800000
            self->animChannel[3] = 0.0f;                    // 0x0044d6ed
            d = self->slotData;                             // 0x0044d6dd (EDX)
            float vel2;
            memcpy(&vel2, &d[3].u, 4);                      // E-0x14: 0x0044d6f7/d700 raw dword
            Comp_StepAnimChannel(self, &self->animChannel[4], 4, ModelScale(self), 1.0f,
                                 &vel2, 1);                 // 0x0044d71b
            return;                                         // 0x0044d720-26
        }
        // LAB_0044d727: FLD animChannel[1](0xe0); FCOMP [0x0053c000]; TEST AH,0x40;
        // JNZ LAB_0044d773.
        if (FpuEq(self->animChannel[1], zero)) {
            self->animChannel[2] = 0.0f;                    // 0x0044d773 MOV [EBX],EDI
            self->animChannel[1] = 0.0f;                    // 0x0044d775 MOV [EDX],EDI
            self->animChannel[3] = 0.0f;                    // 0x0044d777
            self->animChannel[4] = 0.0f;                    // 0x0044d77d
            self->slotData[5].i = 0;                        // 0x0044d783 MOV [ECX+0x14],EDI
                                                            //   (ECX = slotData since 0x0044d63e)
            return;                                         // 0x0044d786-8c
        }
        float vel = -self->slotData[0].f;                   // E-0x14: 0x0044d740 FLD [ECX]
                                                            //   (d[0]), FCHS, 0x0044d752 FSTP
        Comp_StepAnimChannel(self, &self->animChannel[1], 2, 0.0f, 1.0f, &vel, 0);  // 0x0044d759
                                                            // (chan = 0xe0 but ch = 2, as pushed)
        self->animChannel[2] = 0.0f;                        // 0x0044d75e MOV [EBX],EDI
        self->animChannel[3] = 0.0f;                        // 0x0044d760
        self->animChannel[4] = 0.0f;                        // 0x0044d766
        return;                                             // 0x0044d76c-72
    }

    case 2: {
        float vel;
        memcpy(&vel, &self->slotData[0].u, 4);              // E-0x14: 0x0044d78d MOV ECX,[ECX],
                                                            //   0x0044d7a1 MOV [ESP+0x1c],ECX
        Comp_StepAnimChannel(self, &self->animChannel[1], 2, 0.0f, 1.0f, &vel, 0);  // 0x0044d7aa
        uint32_t chanBits;
        memcpy(&chanBits, &self->animChannel[1], 4);        // 0x0044d7af MOV EAX,[EBX] (0xe0)
        self->animChannel[2] = 0.0f;                        // 0x0044d7b1
        self->animChannel[3] = 0.0f;                        // 0x0044d7bc
        self->animChannel[4] = 0.0f;                        // 0x0044d7c2
        // 0x0044d7b7 CMP EAX,0x3f800000 is an INTEGER compare of the raw channel dword: the
        // channel reaches exactly +1.0f, not just numerically 1.0.
        if (chanBits != 0x3f800000u)                        // 0x0044d7c8 JNZ 0x0044d9ce
            return;
        self->slotData[5].i = 3;                            // 0x0044d7d4 (EAX from 0x0044d7ce)
        return;                                             // 0x0044d7db-e1
    }

    case 3:
        self->animChannel[1] = 1.0f;                        // 0x0044d7e2 raw 0x3f800000
        self->animChannel[2] = 0.0f;                        // 0x0044d7ec
        self->animChannel[3] = 0.0f;                        // 0x0044d7f2
        self->animChannel[4] = 0.0f;                        // 0x0044d7f8
        return;                                             // 0x0044d7fe-804

    case 4: {
        if (g_TickInFrame == 0) {                           // 0x0044d805-0b
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x6d, frameE0C, frameE08, frameE04, 0);
                               // 0x0044d825
        }
        d = self->slotData;                                 // 0x0044d82a
        self->animChannel[1] = 1.0f;                        // 0x0044d835 raw 0x3f800000
        float vel;
        memcpy(&vel, &d[1].u, 4);                           // E-0x14: 0x0044d83f/d84f raw dword
        Comp_StepAnimChannel(self, &self->animChannel[2], 2, 0.0f, 1.0f, &vel, 0);  // 0x0044d858
        self->animChannel[3] = 0.0f;                        // 0x0044d863
        d = self->slotData;                                 // 0x0044d85d (EAX)
        float vel2;
        memcpy(&vel2, &d[3].u, 4);                          // E-0x14: 0x0044d86f/d878 raw dword
        Comp_StepAnimChannel(self, &self->animChannel[4], 4, ModelScale(self), 1.0f,
                             &vel2, 1);                     // 0x0044d891
        uint32_t chanBits;
        memcpy(&chanBits, &self->animChannel[2], 4);        // 0x0044d896 CMP dword [EBX](0xe4)
        if (chanBits != 0x3f800000u)                        // 0x0044d89c JNZ 0x0044d9ce
            return;
        self->slotData[5].i = 5;                            // 0x0044d8a8 (EAX from 0x0044d8a2)
        return;                                             // 0x0044d8af-b5
    }

    case 5: {
        if (g_TickInFrame == 0) {                           // 0x0044d8b6-bc
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x6d, frameE0C, frameE08, frameE04, 0);
                               // 0x0044d8d6: [ESP+0x1c]/[ESP+0x18] then [ESP+0x1c] after
                               //   two PUSHes = E-0x04/E-0x08/E-0x0c -> z/y/x
        }
        d = self->slotData;                                 // 0x0044d8db
        self->animChannel[1] = 1.0f;                        // 0x0044d8e1
        self->animChannel[2] = 1.0f;                        // 0x0044d8eb
        self->animChannel[3] = 0.0f;                        // 0x0044d8f5
        float vel;
        memcpy(&vel, &d[3].u, 4);                           // E-0x14: 0x0044d8fb/d908 raw dword
        Comp_StepAnimChannel(self, &self->animChannel[4], 4, ModelScale(self), 1.0f,
                             &vel, 1);                      // 0x0044d923
        return;                                             // 0x0044d928-2e
    }

    case 6: {
        if (g_TickInFrame == 0) {                           // 0x0044d92f-35
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x6d, frameE0C, frameE08, frameE04, 0);
                                                            // 0x0044d94f (the registers
                                                            //   swap; the slots do not)
        }
        d = self->slotData;                                 // 0x0044d954
        self->animChannel[1] = 1.0f;                        // 0x0044d95a
        self->animChannel[2] = 1.0f;                        // 0x0044d964
        float vel;
        memcpy(&vel, &d[2].u, 4);                           // E-0x14: 0x0044d972/d97b raw dword
        Comp_StepAnimChannel(self, &self->animChannel[3], 3, ModelScale(self), 1.0f,
                             &vel, 1);                      // 0x0044d996
        float vel2;
        memcpy(&vel2, &self->slotData[3].u, 4);             // E-0x14: 0x0044d9a8/d9b1 raw dword
        Comp_StepAnimChannel(self, &self->animChannel[4], 4, ModelScale(self), 1.0f,
                             &vel2, 1);                     // 0x0044d9c9
        return;                                             // falls into 0x0044d9ce
    }

    default:
        return;                                             // 0x0044d64a JA 0x0044d9ce
    }
}
RE_REPLACE_SIG(0x0044d410, Comp_TickBehavior_Type14, "component", "83ec145356");

// 0x00445f90 (1,869 B, sig 83ec0c5355; LAB_00445f90..0x004466dd): the tick
// Comp_FireHandler_02 (0x00445ce0) arms - the name Comp_TickBehavior_PulseChannel is the
// extra_entries.tsv row 162 entry this row was queued under. __thiscall(self), SUB ESP,0xc
// + PUSH EBX/EBP/ESI/EDI, plain RET; the only branch structure is an if/else-if chain on
// slotData d[0] (SUB ECX,0 / DEC / DEC at 0x00446007-14: 0, 1, 2, anything else returns),
// and phases 0 and 1 fall THROUGH into the next one after `INC dword [EAX]`
// (0x00446140-42 and 0x004464dd-e3). EBX = -1 all over the function: the "no channel"
// sentinel of preset-row socket bytes.
// Frame cells (asm.py's slot comments are right in this body - no jump table, so the depth
// tracker never goes "partial"): SUB ESP,0xc + 4 pushes -> ESP = E-0x1c in the body, so
// [ESP+0x10] = E-0xc, [ESP+0x14] = E-0x8 and [ESP+0x18] = E-0x4:
//   E-0xc  shotsFired, an INTEGER count (FILD'd into the floatstone subtraction at
//          0x00446254) - 0, 1 (single shot) or 5 (the five-spread loop)
//   E-0x8  the lateral of the first barrel, 0.0f or +0.55f (0x3f0ccccd) when d[1] == 0x12
//   E-0x4  the lateral of the second barrel, 0.0f or -0.55f (0xbf0ccccd)
// Preset rows: the table at 0x00546b60 with 92-byte rows indexed by d[1] (the LEA/SHL/SUB
// chains are *23 dwords); byte fields +4..+9 are socket ids (0xff = "none") and float
// fields +0x20..+0x58 the channel parameters. Every float comes through
// Comp_PresetClamp below.
// x87expr.py cannot walk this body: it prints the first block and then stops at the first
// RET ("note RET (not followed)"), so every FPU site below is quoted from the disassembly
// with its operand order instead. Ghidra read_memory 0x0053bf60 and 0x0053bf78 this
// session: [0x0053bf68] = 3ff00000'00000000 (double 1.0, the FCOM qword operand),
// [0x0053bf70] = 1.0f, [0x0053bf7c] = 0.55f, [0x0053bf80] = -0.55f, [0x0053bf5c] = 0.5f,
// and all of them are read as live dwords (Q104 rule).
// NOT armable for RE_SELFTEST: it spawns projectiles through
// CFortressComponent_SpawnWeaponProjectile (0x00444460), drains energy through
// CFortressComponent_ConsumeWeaponShotEnergyAndReload (0x00444340), reads the model
// hierarchy scale and the camera controller, and writes four .data script-state bytes.
static float Comp_PresetClamp(Comp *self, const uint8_t *pRow, int offRow, int cmpKind)
{
    // FLD [row+off]; FMUL [model+0xa]; FCOM (cmpKind 1: dword [0x0053bf70] = 1.0f, else
    // qword [0x0053bf68] = double 1.0); TEST AH,0x41 + JNZ jumps STRAIGHT to the FSTP
    // (0x00446075 -> 0x0044607f, 0x004462a6 -> 0x004462b3, 0x0044635a -> 0x00446364,
    // 0x00446393 -> 0x0044639d, ...), so the product is kept when it is EQUAL, LESS or
    // UNORDERED against 1.0, and ONLY a product STRICTLY greater than 1.0 falls through to
    // `FSTP ST0` + `FLD dword [0x0053bf70]`: an UPPER clamp at 1.0, not a lower one.
    // F10 gate fix (session 532): the branch was inverted here (max(prod,1.0)), which made
    // RE_SELFTEST 0x00445f90 case 2 fail (d[3]/d[4] written at 0x00446364/0x0044639d, and
    // the stepCounter at 0x00446643 because the divergent d[3..7] params change what
    // Comp_StepAnimChannel returns, so one side took the 0x004465f3 early return).
    const long double prod = (long double)*(const float *)(pRow + offRow)
                           * (long double)ModelScale(self);        // 0x00446067 etc.
    const bool greater = (cmpKind == 1)
        ? prod > (long double)RE_GLOBAL(const float, 0x0053bf70)   // FCOM dword
        : prod > RE_GLOBAL(const double, 0x0053bf68);              // FCOM qword
    return greater ? (float)RE_GLOBAL(const float, 0x0053bf70) : (float)prod;
}

void __thiscall Comp_TickBehavior_PulseChannel(Comp *self)
{
    int32_t shotsFired = 0;                    // E-0xc
    float lateralA = 0.0f;                     // E-0x8
    float lateralB = 0.0f;                     // E-0x4

    // stepCounter gate (0x00445fa1-00445fd1): FLD energy(0x558); FCOMP dword abilityDrain
    // (0x57c); TEST AH,0x1 + `7404 JZ 0x00445fc2` jumps when AH&0x1 IS ZERO, i.e. C0 clear
    // (energy >= abilityDrain, ordered) -> MOV EAX,0x1. So the tick runs when the
    // stepCounter is already set OR energy >= abilityDrain AND ordered (unchanged; my first
    // reading of this JZ was wrong, the F10-3 session note records it here so nobody
    // re-inverts it: the C0-set case is the `33c0 XOR EAX,EAX` fall-through).
    int32_t gate;
    if (self->stepCounter != 0)
        gate = 1;
    else
        gate = (self->energy >= self->abilityDrain) ? 1 : 0;
    self->stepCounter = (uint16_t)gate;                            // 0x00445fca MOV word,AX
    if (gate == 0) {
        uint32_t f = self->stateFlags;                             // 0x00445fd3-00445fdb
        self->stateFlags = f | 1u;                                 //   MOV EAX / OR AL,1
        self->behaviorTick[self->curSlot] = 0;                     // 0x00445fe1-ef self-disarm
        return;                                                    // 0x00445ff2-f9
    }

    BehaviorWord *d = self->slotData;                              // 0x00445ffa
    const int32_t phase = d[0].i;                                  // 0x00446005
    if (phase < 0 || phase > 2) return;                            // 0x0044601a (epilogue)

    if (phase == 0) {
        const uint8_t *pRow = (const uint8_t *)(uintptr_t)0x00546b60
                            + 92u * (uint32_t)d[1].i;              // 0x0044604f-58
        int32_t chanAok, chanBok;
        if (d[2].i == -1) {                                        // 0x00446022-27
            chanAok = 1;                                           // 0x0044609e
        } else {
            chanAok = Comp_StepAnimChannel(self, &d[12].f, d[2].i, d[3].f, d[4].f,
                                           &d[8].f, 0);            // 0x0044603e
            if (chanAok != 0) {                                    // 0x00446047
                const float v = Comp_PresetClamp(self, pRow, 0x20, 0);   // [0x546b80]
                self->animChannel[d[2].i] = v;                     // 0x00446082 FSTP
                d = self->slotData;                                // 0x00446089
                float ch; memcpy(&ch, &self->animChannel[d[2].i], 4);   // 0x00446092
                memcpy(&d[12].u, &ch, 4);                          // 0x00446099 raw dword
            }
        }
        if (d[5].i == -1) {                                        // 0x004460a9-ae
            chanBok = 1;                                           // 0x00446125
        } else {
            chanBok = Comp_StepAnimChannel(self, &d[13].f, d[5].i, d[6].f, d[7].f,
                                           &d[9].f, 0);            // 0x004460c5
            if (chanBok != 0) {                                    // 0x004460ce
                const float v = Comp_PresetClamp(self, pRow, 0x30, 0);   // [0x546b90]
                self->animChannel[d[5].i] = v;                     // 0x00446109 FSTP
                d = self->slotData;                                // 0x00446110
                float ch; memcpy(&ch, &self->animChannel[d[5].i], 4);    // 0x00446119
                memcpy(&d[13].u, &ch, 4);                          // 0x00446120 raw dword
            }
        }
        if (chanAok == 0 || chanBok == 0) return;                  // 0x0044612a-34
        self->slotData[0].i = 1;                                   // 0x0044613a-40
    }

    // phase 1 (0x00446142): the authority fires, then BOTH machines run the preset channel
    // block at 0x00446271, then phase 1 becomes 2 and falls through. Phase 2 enters BELOW
    // this block (0x00446014 JZ 0x004464e5), so only phases 0 and 1 run it (M140l-4: the
    // block used to run on every phase-2 tick too, firing and draining floatstone again).
    if (phase <= 1) {
    d = self->slotData;
    if (self->isAuthority != 0) {                                  // 0x00446142-4a
        d = self->slotData;                                        // 0x00446150
        lateralA = 0.0f; lateralB = 0.0f; shotsFired = 0;          // 0x00446156-64
        if (d[1].i == 0x12) {                                      // 0x00446166
            lateralA = 0.55f;                                      // 0x0044616c 0x3f0ccccd
            lateralB = -0.55f;                                     // 0x00446174 0xbf0ccccd
        }
        uint32_t f = self->stateFlags;                             // 0x0044617c-89 OR EDX,1
        self->stateFlags = f | 1u;
        const uint8_t *pRow = (const uint8_t *)(uintptr_t)0x00546b60
                            + 92u * (uint32_t)d[1].i;              // 0x0044618f-98
        if (pRow[4] != 0xff) {                                     // 0x0044619a-a3 CMP AL,BL
            if (*(const uint16_t *)((const uint8_t *)self->def + 0x48) == 0x23) {  // 0x004461ab-b0
                for (int32_t i = 0; i < 5; ++i)                    // LAB_004461c0-004461e7
                    CFortressComponent_SpawnWeaponProjectile(self, (int32_t)(int8_t)pRow[4],
                                                             lateralA, i);
                shotsFired = 5;                                    // 0x004461b8
            } else {
                shotsFired = 1;                                    // 0x004461eb (ECX = 1)
                CFortressComponent_SpawnWeaponProjectile(self, (int32_t)(int8_t)pRow[4],
                                                         lateralA, 0);  // 0x004461fc
            }
        }
        if (pRow[5] != 0xff) {                                     // 0x00446212-1b
            shotsFired++;                                          // 0x00446228/2b
            CFortressComponent_SpawnWeaponProjectile(self, (int32_t)(int8_t)pRow[5],
                                                     lateralB, 0); // 0x00446233
        }
        // 0x0044623e-52: only for preset row 0x11, and only when the game-mode state is
        // absent or its byte +0x16 is 0.
        if (d[1].i == 0x11
            && (g_pGameModeState_5b78d0 == NULL || g_pGameModeState_5b78d0[0x16] == 0)) {
            // FILD [E-0xc]; FSUBR dword [fort+0x1d70]; FSTP [fort+0x1d70] (0x00446254-64):
            // fortress.floatstone = float(floatstone - shotsFired), one rounding.
            CFortress *fort = self->fortress;                      // 0x00446258
            fort->floatstone = (float)((long double)fort->floatstone
                                       - (long double)shotsFired);
        }
        CFortressComponent_ConsumeWeaponShotEnergyAndReload(self);  // 0x0044626c
    }

    // 0x00446271: both machines. Preset-row bytes +6/+7 drive two channel writes with the
    // double-1.0 clamp, and bytes +8/+9 set the d[2]/d[5] channel indices (with their
    // d[3]/d[4] and d[6]/d[7] parameters through the float-1.0 clamp).
    d = self->slotData;                                            // 0x00446271
    {
        const uint8_t *pRow = (const uint8_t *)(uintptr_t)0x00546b60
                            + 92u * (uint32_t)d[1].i;              // 0x00446277-85
        if (pRow[6] != 0xff) {                                     // 0x00446285-8d
            const int32_t idx = (int32_t)(int8_t)pRow[6];          // 0x004462b3 MOVSX
            self->animChannel[idx] = Comp_PresetClamp(self, pRow, 0x34, 0);  // [0x546b94]
        }
        if (pRow[7] != 0xff) {                                     // 0x004462d1-d9
            const int32_t idx = (int32_t)(int8_t)pRow[7];          // 0x004462ff MOVSX
            self->animChannel[idx] = Comp_PresetClamp(self, pRow, 0x38, 0);  // [0x546b98]
        }
        d[2].i = (int32_t)(int8_t)pRow[8];                         // 0x0044631a-22 MOVSX store
        if (d[2].i != -1) {                                        // 0x00446325-2e
            d[3].f = Comp_PresetClamp(self, pRow, 0x40, 1);        // [0x546ba0], FCOM dword
            d[4].f = Comp_PresetClamp(self, pRow, 0x44, 1);        // [0x546ba4]
            self->animChannel[d[2].i] = Comp_PresetClamp(self, pRow, 0x3c, 0);  // [0x546b9c]
            d = self->slotData;                                    // 0x004463e0
            float ch; memcpy(&ch, &self->animChannel[d[2].i], 4);  // 0x004463e9
            memcpy(&d[12].u, &ch, 4);                              // 0x004463f0 raw dword
        }
        d = self->slotData;                                        // 0x004463f3
        d[5].i = (int32_t)(int8_t)pRow[9];                         // 0x00446404-0c
        if (d[5].i != -1) {                                        // 0x0044640f-18
            d[6].f = Comp_PresetClamp(self, pRow, 0x50, 1);        // [0x546bb0]
            d[7].f = Comp_PresetClamp(self, pRow, 0x54, 1);        // [0x546bb4]
            self->animChannel[d[5].i] = Comp_PresetClamp(self, pRow, 0x4c, 0);  // [0x546bac]
            d = self->slotData;                                    // 0x004464ca
            float ch; memcpy(&ch, &self->animChannel[d[5].i], 4);  // 0x004464d3
            memcpy(&d[13].u, &ch, 4);                              // 0x004464da raw dword
        }
    }
    self->slotData[0].i = 2;                                       // 0x004464dd
    }                                                              // phase <= 1

    // phase 2 (0x004464e5): the two channels ramp again (same StepAnimChannel shape, the
    // velocity slots are d[10] for the first channel - 0x004464f2 `LEA EDX,[EAX + 0x28]` -
    // and d[11] for the second - 0x00446579 `LEA EDX,[EAX + 0x2c]`, F10 gate fix: the C had
    // d[14] there, which made RE_SELFTEST 0x00445f90 case 5 differ at d[13], the channel
    // pointer that ramp writes), then the sequence ends.
    d = self->slotData;
    {
        const uint8_t *pRow = (const uint8_t *)(uintptr_t)0x00546b60
                            + 92u * (uint32_t)d[1].i;              // 0x00446512-21
        int32_t chanAok, chanBok;
        if (d[2].i == -1) {                                        // 0x004464eb-f0
            chanAok = 1;                                           // 0x00446567
        } else {
            chanAok = Comp_StepAnimChannel(self, &d[12].f, d[2].i, d[3].f, d[4].f,
                                           &d[10].f, 0);           // 0x00446507
            if (chanAok != 0) {                                    // 0x00446510
                const float v = Comp_PresetClamp(self, pRow, 0x48, 0);   // [0x546ba8]
                self->animChannel[d[2].i] = v;                     // 0x0044654b FSTP
                d = self->slotData;                                // 0x00446552
                float ch; memcpy(&ch, &self->animChannel[d[2].i], 4);   // 0x0044655b
                memcpy(&d[12].u, &ch, 4);                          // 0x00446562 raw dword
            }
        }
        if (d[5].i == -1) {                                        // 0x0044656c-77
            chanBok = 1;                                           // 0x004465ee
        } else {
            chanBok = Comp_StepAnimChannel(self, &d[13].f, d[5].i, d[6].f, d[7].f,
                                           &d[11].f, 0);           // 0x0044658e; vel = [EAX+0x2c]
            if (chanBok != 0) {                                    // 0x00446597
                const float v = Comp_PresetClamp(self, pRow, 0x58, 0);   // [0x546bb8]
                self->animChannel[d[5].i] = v;                     // 0x004465d2 FSTP
                d = self->slotData;                                // 0x004465d9
                float ch; memcpy(&ch, &self->animChannel[d[5].i], 4);    // 0x004465e2
                memcpy(&d[13].u, &ch, 4);                          // 0x004465e9 raw dword
            }
        }
        if (chanAok == 0 || chanBok == 0) return;                   // 0x004465f3-fd
    }

    // 0x00446603-09: the behaviour is finished - disarm this slot.
    self->behaviorTick[self->curSlot] = 0;
    // 0x00446614-43: CMP word [ESI+0x524] / JZ 0x0044663e, then FLD shotEnergy(0x598);
    // FMUL [0x0053bf5c] (0.5f); FCOMP energy(0x558); TEST AH,0x41; `7407 JZ 0x0044663e`
    // jumps when AH&0x41 IS ZERO, i.e. C3 = 0 and C0 = 0 = product STRICTLY greater than
    // energy and ordered, and that JZ target is `33c0 XOR EAX,EAX`. So again = 1 for
    // "equal, less or unordered" and 0 only for the strictly-greater case (F10 gate fix:
    // the C had this inverted, which made RE_SELFTEST 0x00445f90 case 2 fail on
    // stepCounter, byte 8 of the st.ret buffer).
    int32_t again;
    if (self->stepCounter != 0)
        again = ((long double)self->shotEnergy * (long double)RE_GLOBAL(const float, 0x0053bf5c)
                 > (long double)self->energy) ? 0 : 1;
    else
        again = 0;
    self->stepCounter = (uint16_t)again;                            // 0x00446643 MOV word
    if (again == 0) {
        // 0x0044664c-63: FLD shotEnergy; FMUL [0x0053bf80] (-0.55f); FCOMP unk554(0x554);
        // TEST AH,0x41; `7520 JNZ 0x00446685` skips when C3 or C0 is set (equal, less or
        // unordered), so the cue plays only when that product is STRICTLY greater AND
        // ordered, and the camera controller (0x005bde80, dereferenced unguarded as in the
        // original) views this component's fortress. (Same inverted-Jcc class as `again`;
        // not reachable in the self-test, whose cam[0] never equals self->fortress.)
        if ((long double)self->shotEnergy * (long double)RE_GLOBAL(const float, 0x0053bf80)
            > (long double)self->unk554) {
            const CFortress *viewed = *(const CFortress *const *)
                (const uint8_t *const)(uintptr_t)g_pCameraController_5bde80;   // 0x00446665-6b
            if (viewed == self->fortress)
                SoundAccumChannel(g_SoundMgr_5b78c8, 0xd0);         // 0x00446675-80
        }
    }
    d = self->slotData;                                             // 0x00446685
    if (d[1].i != 0xf) return;                                      // 0x0044668b-8f
    // The script-state bytes of 0x005470c6..0x005470cd (unnamed in .data; the original
    // writes 2/3/4/5 into them for preset row 0xf).
    if (RE_GLOBAL(uint8_t, 0x005470c6) == 2) {
        RE_GLOBAL(uint8_t, 0x005470cd) = 5;                         // 0x0044669f
        RE_GLOBAL(uint8_t, 0x005470cc) = 4;                         // 0x004466a6
        RE_GLOBAL(uint8_t, 0x005470c6) = 4;                         // 0x004466ab
        RE_GLOBAL(uint8_t, 0x005470c7) = 5;                         // 0x004466b0
        return;                                                     // 0x004466b7-be
    }
    RE_GLOBAL(uint8_t, 0x005470cc) = 2;                             // 0x004466bf
    RE_GLOBAL(uint8_t, 0x005470c6) = 2;                             // 0x004466c4
    RE_GLOBAL(uint8_t, 0x005470cd) = 3;                             // 0x004466cb
    RE_GLOBAL(uint8_t, 0x005470c7) = 3;                             // 0x004466d0
    return;                                                         // LAB_004466d5 epilogue
}
RE_REPLACE_SIG(0x00445f90, Comp_TickBehavior_PulseChannel, "component", "83ec0c5355");

// 0x0044d370 (150 B, LAB_0044d370..0x0044d403 RET 0xc; kBehaviorInit table 0x005477e8
// slot 14; the LAB sits INSIDE the old lifted block that started at the TimedPulse tick
// 0x0044d330 - an inner root, see component.cpp:6586): init of the behaviour whose tick
// is Comp_TickBehavior_Type14 (0x0044d410, 1,477 B, rebuilt in this chunk). d[0..3] = arg2[0..3] *
// ModelScale (x87expr: [EDX]:float = ([EDX + 0xa] * [EAX]:float) etc., one FSTP each),
// d[4] = d[5] = 0, and animChannel[1..4] (Comp +0xe0..+0xec, raw dword stores of 0) are
// cleared with the ECX = self residue before ECX is reloaded from [ECX+0x1d4].
void __thiscall Comp_InitBehavior_Type14(Comp *self, int, const float *p, int)
{
    // 0x0044d376-0044d381: arms the rebuilt tick Comp_TickBehavior_Type14 (0x0044d410)
    // through kTickType14; the RE_REPLACE_SIG below patches the 1998 LAB.
    SetTick(self, kTickType14);
    BehaviorWord *d = self->slotData;                              // 0x0044d390
    d[0].f = ModelScale(self) * p[0];                              // 0x0044d38b-96
    d[1].f = p[1] * ModelScale(self);                              // 0x0044d39e-aa
    d[2].f = p[2] * ModelScale(self);                              // 0x0044d3b3-bf
    d[3].f = p[3] * ModelScale(self);                              // 0x0044d3c8-d4
    self->animChannel[1] = 0.0f;                                   // 0x0044d3df [self+0xe0]
    self->animChannel[2] = 0.0f;                                   // 0x0044d3e5 [self+0xe4]
    self->animChannel[3] = 0.0f;                                   // 0x0044d3eb [self+0xe8]
    self->animChannel[4] = 0.0f;                                   // 0x0044d3f1 [self+0xec]
    self->slotData[5].i = 0;                                       // 0x0044d3f7 [EDX+0x14]
    self->slotData[4].i = 0;                                       // 0x0044d3fa-0044d400
}
RE_REPLACE_SIG(0x0044d370, Comp_InitBehavior_Type14, "component", "8b81d80300");

// 0x0044b2e0 (454 B, LAB_0044b2e0..0x0044b4a5, PUSH ECX scratch, plain RET): the shield
// behaviour tick. Authority: "changed" = absorbing5e0 (set when a hit was absorbed).
// Non-authority: Net_GetParam(self, curSlot, &self->energy, &local) writes the energy
// straight through, then d[8] := local and energy = unk554 * energy (0044b334 x87expr:
// [EDI] = ([ESI + 0x554] * [EDI])), changed = (local != old d[8]).
// "active" decision EDI: d[5] != 0 -> 1; else 1 iff energy >= d[0].f (FCOMPP C0 gate,
// NaN -> off). active5dc (Comp+0x5dc) is zeroed first, then:
//   EDI == 0: d[4] = 0, animChannel[d[1]] = d[3] (raw dword: shield-OFF channel value).
//   EDI != 0, changed: (auth: d[8]++), d[4] = 1, animChannel[d[1]] = d[2] (ON value),
//     d[7] = d[6], active5dc = 1.
//   EDI != 0, unchanged: if d[4]: d[7]--; when d[7] hits 0: d[4] = 0 and
//     animChannel[d[1]] = d[3]; active5dc = 1 either way.
// Common tail: absorbing5e0 = 0; Net_SetParam(self, curSlot, (double)(energy / unk554),
// d[8]) (0044b42f x87expr slot[E-0x20]:double); d[5] = EDI ? (energy > d[0].f * 0.01f
// (0x0053c00c = 0x3c23d70a)) : 0; and when EDI != 0, d[5] == 0 and self->fortress is the
// camera's viewed fortress ([0x005bde80]->+0): voice queue 0xd1 (shield-down sound).
void __thiscall Comp_TickBehavior_Shield(Comp *self)
{
    CShieldComponent *sh = (CShieldComponent *)(void *)self;
    uint32_t changed;
    uint32_t local;
    if (self->isAuthority != 0) {                            // 0x0044b2e9
        changed = (uint32_t)self->absorbing5e0;              // 0x0044b2f1
    } else {
        Net_GetParam(self, self->curSlot, &self->energy, (float *)&local); // 0x0044b30d CALL 0x0041fff0
        BehaviorWord *dn = self->slotData;                   // 0x0044b312
        uint32_t oldD8 = dn[8].u;                            // 0x0044b321 EBX
        dn[8].u = local;                                     // 0x0044b324
        self->energy = (float)((long double)self->unk554 * (long double)self->energy);
        changed = (local != oldD8) ? 1u : 0u;                // 0x0044b32f-34 CMP/SETNZ
    }
    BehaviorWord *d = self->slotData;                        // 0x0044b336
    int eOk = (self->energy >= d[0].f) ? 1 : 0;              // 0044b342 compare, C0 -> 0
    int edi = (d[5].i != 0 || eOk != 0) ? 1 : 0;             // 0x0044b354-61
    sh->active5dc = 0;                                       // 0x0044b368
    if (edi == 0) {                                          // 0x0044b36e JZ 0x0044b3f4
        d[4].i = 0;                                          // 0x0044b3f4
        d = self->slotData;                                  // 0x0044b3f7
        *(uint32_t *)(void *)&self->animChannel[d[1].i] = d[3].u; // 0x0044b3fd-403
    } else if (changed != 0) {                               // 0x0044b374
        if (self->isAuthority != 0)
            d[8].i++;                                        // 0x0044b380 INC [ECX+0x20]
        d[4].i = 1;                                          // 0x0044b383-89
        d = self->slotData;                                  // 0x0044b390
        *(uint32_t *)(void *)&self->animChannel[d[1].i] = d[2].u; // 0x0044b396-9c ON value
        d[7].u = d[6].u;                                     // 0x0044b3a3-ac raw dword
        sh->active5dc = 1;                                   // 0x0044b3af
    } else {
        if (d[4].i != 0) {                                   // 0x0044b3bb
            d[7].i--;                                        // 0x0044b3c0-24
            if (d[7].i == 0) {                               // 0x0044b3cd JNZ skip
                d[4].i = 0;                                  // 0x0044b3d2
                d = self->slotData;                          // 0x0044b3d5
                *(uint32_t *)(void *)&self->animChannel[d[1].i] = d[3].u; // 0x0044b3db-e1
            }
        }
        sh->active5dc = 1;                                   // 0x0044b3e8
    }
    long double ratio = (long double)self->energy / (long double)self->unk554;
    self->absorbing5e0 = 0;                                  // 0x0044b422
    Net_SetParam(self, self->curSlot, (double)ratio, self->slotData[8].i); // 0x0044b428-39
    int eax5 = 0;                                            // 0x0044b466 XOR (EDI==0 path)
    if (edi != 0)                                            // 0x0044b43c JZ
        // 0044b446-56: FLD energy; FLD [d0] (reload at 0044b440); FMUL g_0053c00c (0.01f,
        // 0x3c23d70a); FCOMPP. The 24x24-bit product is exact in the x87 register, so do
        // it in long double too; JNZ (C3|C0) skips -> 1 only when strictly greater, NaN -> 0.
        eax5 = ((long double)self->energy >
                (long double)self->slotData[0].f * (long double)0.01f) ? 1 : 0;
    d = self->slotData;                                      // 0x0044b468
    d[5].i = eax5;                                           // 0x0044b470
    if (edi != 0 && d[5].i == 0 &&                             // 0x0044b473/7e JZ/JNZ
        self->fortress == g_pCameraController_5bde80->targetFortress) // 0x0044b480-8e
        SoundAccumChannelStepSeq(g_SoundMgr_5b78c8, 0xd1);   // 0x0044b496-9b RET 4
}
RE_REPLACE_SIG(0x0044b2e0, Comp_TickBehavior_Shield, "component", "515355568b");

// ---------------------------------------------------------------------------
// Fire-handler table (0x00546a88) handlers, family "arm a behaviour tick and
// fill slotData from the def+0x214 float params". Call convention (see the
// WeaponFireHandlerFn typedef above and the call sites at 0x0044e8d6 /
// 0x00442891): thiscall(self), stack args (nSubType, pWeaponParams, nParam3);
// nParam3 == 0 means LOCAL (arm the tick), != 0 means NET (call
// ConfigureNetParam instead - the JZ before each CALL 0x0041f580 rests on the
// TEST EDX,EDX that precedes the slotData stores; no integer-flag setter sits
// between them, verified against the listing THIS session). Each always ends
// with SetNetParamValue(self, curSlot, 1) (3 pushes + ADD ESP,0xc).
// ---------------------------------------------------------------------------

// 0x00445a20 (183 B, LAB_00445a20..0x00445ad4 RET 0xc; asm 90812-90848): fire
// handler table slot 1. Arms Comp_TickBehavior_RepairBeam (0x00445ae0, 503 B, rebuilt
// below in this chunk). slotData: [0]=1, [1]=p0, [2]=p1,
// [3] = modelScale * 30.0f (0x0053bf64 read from the image THIS session),
// [4] = (d[2] / componentCount) * p2 - one FSTP (x87expr.py 0x00445a20:
//   00445a7e [ECX + 0x10]:float = (([ECX + 0x8]:float / int([EDI + 0x3d8c]:float)) * [EAX + 0x8]:float)
//   00445a96 [ECX + 0xc]:float = ([EAX + 0xa]:float * g_0053bf64:float)
// then animChannel[d[0]] = 0.
void __thiscall Comp_FireHandler_01(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    (void)nSubType;
    if (nParam3 == 0)
        self->behaviorTick[self->curSlot] = kTickRepairBeam; // 0x00445a2c-38
    const float *p = (const float *)pBytes;
    BehaviorWord *d = self->slotData;
    d[0].i = 1;                                             // 0x00445a49
    d[1].u = *(const uint32_t *)&p[0];                      // 0x00445a55-57
    d[2].u = *(const uint32_t *)&p[1];                      // 0x00445a60-63
    d[4].f = (float)(((long double)d[2].f
                      / (long double)self->fortress->componentCount)
                     * (long double)p[2]);                  // 0x00445a66-7e (one round at FSTP)
    d[3].f = ModelScale(self) * 30.0f;                      // 0x00445a81-96 (0x0053bf64)
    self->animChannel[d[0].i] = 0.0f;                       // 0x00445a99-a1 (d[0] == 1)
    if (nParam3 != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);         // 0x00445aae-bb
    Net_SetParam(self, self->curSlot, 1);                   // 0x00445ac0-ca
}
RE_REPLACE_SIG(0x00445a20, Comp_FireHandler_01, "component", "8b54240c56");

// 0x00445ae0 (503 B, LAB_00445ae0..0x00445cd6, SUB ESP,0x14 + 3 pushes, plain RET): the
// tick Comp_FireHandler_01 arms. d = slotData: d[0] anim channel (handler writes 1 and
// zeros animChannel[1]), d[1] channel step velocity (p0 raw), d[2] energy cost/gate
// (p1), d[3] channel maximum (ms*30.0f), d[4] per-component repair amount
// ((p1/componentCount)*p2 raw).
// Authority gate: 1 iff energy >= d[2].f (00445afe compare, TEST AH,1/C0 -> 0);
// non-authority Net_GetParam. local==0 -> animChannel[d0]=0 (dword), kill tick.
// Else StepAnimChannel(channel d0, idx d0, 0, d3, &d1, wrap 1); non-authority jumps to
// the tail. Authority: world position of this component (rotate localPos by the
// fortress heading via four FastMath_Cos table calls), and when the global
// g_TickInFrame ([0x00574cd0]) is 0, voice cue 0x52 (SoundSetChannelPos) at that
// position; then repair every fortress component: RepairHealth(components3d90[i],
// d[4]-as-float, 0) (NULL component -> called with ECX=0, faithful); finally
// energy -= d[2].f (00445c8f x87expr). Tail: Net_SetParam(self, curSlot, local).
void __thiscall Comp_TickBehavior_RepairBeam(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x00445af2
    uint32_t local;                                          // scratch slot E-0x14(+0xc)
    if (self->isAuthority != 0) {                            // 0x00445ae8-ee
        // 00445afe FCOMP [EAX + 0x8] = d[2].f; TEST AH,1 (C0 = LT-or-NaN) -> 0 else 1.
        local = (self->energy >= d[2].f) ? 1u : 0u;
    } else {
        Net_GetParam(self, self->curSlot, (float *)&local); // 0x00445b29 CALL 0x0041fff0
    }
    if (local == 0) {                                        // 0x00445b37 JZ 0x00445c97
        BehaviorWord *dz = self->slotData;
        self->animChannel[dz[0].i] = 0.0f;                   // 0x00445c9f (dword 0)
        self->behaviorTick[self->curSlot] = 0;               // 0x00445cb0
    } else {
        int idx = d[0].i;
        Comp_StepAnimChannel(self, &self->animChannel[idx], idx,
                             0.0f, d[3].f, &d[1].f, 1u);     // 0x00445b43-5c CALL 0x0044dd80
        if (self->isAuthority != 0) {                        // 0x00445b61-69
            CFortress *fort = self->fortress;                // 0x00445b75
            // 00445b6f-b96: arg = (float)(heading - pi/2) into the call slot (the PUSH
            // ECX at 00445b7b/df is just slot reservation; FSTP overwrites it).
            float ang = (float)((long double)fort->heading - (long double)kPi * 0.5L);
            float c1 = FastMath_Cos(ang);                    // 0x00445b99 -> slot E-0x10
            float c2 = FastMath_Cos(fort->heading);          // 0x00445ba9
            // x = posX + c2*localPos.x + c1*localPos.z (00445be0 x87expr, slot E-0xc)
            float x = (float)((long double)c2 * (long double)self->localPos.x
                              + (long double)c1 * (long double)self->localPos.z
                              + (long double)fort->posX);
            float ang2 = (float)((long double)fort->heading - (long double)kPi * 0.5L);
            float c3 = FastMath_Cos(ang2);                   // 0x00445be7 -> slot E-0x10
            float c4 = FastMath_Cos(fort->heading);          // 0x00445bf7
            // z = posZ + c4*localPos.z - c3*localPos.x (00445c18 x87expr, slot E-0x4)
            float z = (float)((long double)c4 * (long double)self->localPos.z
                              + (long double)fort->posZ
                              - (long double)c3 * (long double)self->localPos.x);
            if (g_TickInFrame == 0)                          // 0x00445c0f-1c
                SoundSetChannelPos(g_SoundMgr_5b78c8, 0x52, x, fort->posY, z, 0); // 0x00445c37
            int32_t n = self->fortress->componentCount;      // 0x00445c44 [EAX+0x3d8c]
            for (int32_t i = 0; i < n; i++) {                // 0x00445c4a/7c-7e
                CFortress *f2 = self->fortress;              // 0x00445c4e
                Comp *c = (i < f2->componentCount) ? f2->components3d90[i] : NULL; // 0x00445c59-66
                // 0x00445c68-73: d re-read EVERY iteration; PUSH 0 = bConsume, raw dword
                // of d[4] = the float repair amount.
                CFortressComponent_RepairHealth(c, self->slotData[4].f, 0); // 0x00445c74 RET 8
            }
            d = self->slotData;                              // 0x00445c80
            self->energy = (float)((long double)self->energy - (long double)d[2].f);
        }
    }
    Net_SetParam(self, self->curSlot, local);                // 0x00445cbb-c8 CALL 0x0041f710
}
RE_REPLACE_SIG(0x00445ae0, Comp_TickBehavior_RepairBeam, "component", "83ec145356");

// 0x00445ce0 (681 B, LAB_0x00445ce0..0x00445f88 RET 0xc; asm 90862+): fire-handler table
// 0x00546a88 slot 2. Zero third arg -> arm tick 0x00445f90 (1869 B routine rebuilt below)
// + stateFlags &= ~1; non-zero -> stepCounter (+0x524, WORD) = 0. ALWAYS: the per-subType
// preset row = 0x00546b60 + 92 * arg1 (rows read by byte/float offsets; the original
// computes EDX = ((arg1*3)<<3 - arg1)<<2 = 92*arg1), then:
//   d[1] = arg1; d[2] = MOVSX row+0x02; d[5] = MOVSX row+0x03;
//   d[3] = row+0x18 * ModelScale, and if that STORED float is strictly above 1.0
//     (FCOMP qword g_0053bf68 - Ghidra read_memory 2026-12-02: 00 00 00 00 00 00 f0 3f
//     = the DOUBLE 1.0, NOT 0.0; TEST AH,0x41, JNZ skip) replace with 1.0f - same for
//     d[4] (row+0x1c), d[6] (row+0x28), d[7] (row+0x2c). All four are clamped FROM
//     ABOVE at 1.0, like the channel stores below.
//   d[8..11] = ModelScale * p[0..3] (arg2 floats);
//   four animChannel stores, each value = row_float * ModelScale CLAMPED FROM ABOVE at
//   float 1.0 (00445e87 etc.: FCOM g_0053bf70 = 1.0f; keep the 80-bit value when
//   C3|C0, replace it with 1.0 only when strictly greater - NaN keeps its value):
//     row+0x00 byte (skip -1) -> channel, value row+0x0c;
//     row+0x01 byte (skip -1) -> channel, value row+0x10;
//     d[2] channel (skip -1)  -> value row+0x14, then d[12] = that channel's raw dword;
//     d[5] channel (skip -1)  -> value row+0x24, then d[13] = that channel's raw dword;
//   d[0] = 0.
void __thiscall Comp_FireHandler_02(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    if (nParam3 == 0) {                                        // 0x00445ce7-09
        SetTick(self, kTickPulseChannel);                     // 0x00445cf1-00445cf9: arm the
                                                              //  rebuilt 1,869 B tick 0x00445f90
        self->stateFlags &= ~1u;                               // 0x00445cfc-04
    } else {
        self->stepCounter = 0;                                 // 0x00445d0c WORD store
    }
    BehaviorWord *d = self->slotData;                          // 0x00445d15
    d[1].i = nSubType;                                         // 0x00445d1b-24
    const uint8_t *row = (const uint8_t *)(uintptr_t)0x00546b60 + 92u * (uint32_t)nSubType;
    d[2].i = (int32_t)*(const int8_t *)(row + 0x02);           // 0x00445d38-3f MOVSX
    const float ms = ModelScale(self);
    // M140l-1 (2026-12-02) THE FOUR d[] CLAMPS COMPARE AGAINST 1.0, NOT 0.0.
    // x87expr 0x00445ce0: "00445d57 [EAX + 0xc]:float = ([EDX + 0x546b78]:float *
    // [EAX + 0xa]:float)" then "00445d63 compare [ESI + 0xc]:float with
    // g_0053bf68:double" - the FSTP'd slot is re-FLD'd (so the compare sees the
    // float32-rounded product) against the qword at 0x0053bf68, which Ghidra
    // read_memory shows as 00 00 00 00 00 00 f0 3f = the DOUBLE 1.0 (0x0053bf60/64
    // are the floats 0.0625 and 30.0; the old note read "0.0" from the leading
    // zero pair). TEST AH,0x41 / JNZ skips, so the 1.0f store happens ONLY on an
    // ordered strict > 1.0: equal, below, +-0.0, +-Inf-below and NaN keep the
    // stored value. With the old `v > 0.0f` every positive preset became 1.0f -
    // found by RE_SELFTEST 0x00445ce0 case 89 (row+0x18 = 0x0044dd70,
    // scale 0x3ec10625 -> the original keeps the FSTP product 0x0019f64c, the old
    // C stored 3f800000).
    float v = (float)((long double)*(const float *)(row + 0x18) * (long double)ms);
    if (v > 1.0) v = 1.0f;                                     // 0x00445d63-70
    d[3].f = v;
    v = (float)((long double)*(const float *)(row + 0x1c) * (long double)ms);
    if (v > 1.0) v = 1.0f;                                     // 0x00445d94-a1
    d[4].f = v;
    d[5].i = (int32_t)*(const int8_t *)(row + 0x03);           // 0x00445da4-b1 MOVSX
    v = (float)((long double)*(const float *)(row + 0x28) * (long double)ms);
    if (v > 1.0) v = 1.0f;                                     // 0x00445dd5-e2
    d[6].f = v;
    v = (float)((long double)*(const float *)(row + 0x2c) * (long double)ms);
    if (v > 1.0) v = 1.0f;                                     // 0x00445e06-13
    d[7].f = v;
    const float *p = (const float *)pBytes;                    // 0x00445e25
    d[8].f = ms * p[0];                                        // 0x00445e22-2b
    d[9].f = p[1] * ModelScale(self);                          // 0x00445e3a-40
    d[10].f = p[2] * ModelScale(self);                         // 0x00445e4f-55
    d[11].f = p[3] * ModelScale(self);                         // 0x00445e64-6a
    int8_t chIdx = *(const int8_t *)(row + 0x00);              // 0x00445e6d
    if (chIdx != (int8_t)0xff) {                               // 0x00445e73-76
        long double w = (long double)*(const float *)(row + 0x0c) * (long double)ModelScale(self);
        self->animChannel[(int32_t)chIdx] = (w > 1.0L) ? 1.0f : (float)w; // 0x00445e9c-9f
    }
    chIdx = *(const int8_t *)(row + 0x01);                     // 0x00445ea6
    if (chIdx != (int8_t)0xff) {                               // 0x00445eac-af
        long double w = (long double)*(const float *)(row + 0x10) * (long double)ModelScale(self);
        self->animChannel[(int32_t)chIdx] = (w > 1.0L) ? 1.0f : (float)w; // 0x00445ed5-d8
    }
    d = self->slotData;                                        // 0x00445edf
    int32_t ci = d[2].i;                                       // 0x00445ee5
    if (ci != -1) {                                            // 0x00445ee8
        long double w = (long double)*(const float *)(row + 0x14)
                        * (long double)ModelScale(self);
        self->animChannel[ci] = (w > 1.0L) ? 1.0f : (float)w;  // 0x00445f11
        d = self->slotData;                                    // 0x00445f18
        d[12].u = *(const uint32_t *)(const void *)&self->animChannel[d[2].i]; // 0x00445f21-28
    }
    d = self->slotData;                                        // 0x00445f2b
    ci = d[5].i;                                               // 0x00445f31
    if (ci != -1) {                                            // 0x00445f34
        long double w = (long double)*(const float *)(row + 0x24)
                        * (long double)ModelScale(self);
        self->animChannel[ci] = (w > 1.0L) ? 1.0f : (float)w;  // 0x00445f5d
        d = self->slotData;                                    // 0x00445f64
        d[13].u = *(const uint32_t *)(const void *)&self->animChannel[d[5].i]; // 0x00445f6d-74
    }
    self->slotData[0].i = 0;                                   // 0x00445f80
}
RE_REPLACE_SIG(0x00445ce0, Comp_FireHandler_02, "component", "8b44240c53");

// 0x004476c0 (284 B, LAB_004476c0..0x004477d9 RET 0xc; asm 92932-92996): fire
// handler slot 7. Arms tick 0x004477e0 by RAW VA (later chunk). slotData:
// [7]=p0, [3]=p1 then [4] = 1.0f - [3] (0x0053bf70 = 1.0f, image dump THIS
// session), [5]=p2, [6] = 1.0f - [5], then [3..6] each *= p3; [8] = 0x10,
// [9] = modelScale (raw dword MOV, not ftol), [10] = modelScale * 4.0f
// (0x0053bf80). x87expr.py 0x004476c0:
//   00447709 [ECX + 0x10]:float = (g_0053bf70:float - [ECX + 0xc]:float)
//   00447727 [ECX + 0x18]:float = (g_0053bf70:float - [ECX + 0x14]:float)
//   00447736/45/54/63 [ECX + 0xc/0x10/0x14/0x18] *= [EAX + 0xc]:float
//   0044779a [ECX + 0x28]:float = ([EAX + 0xa]:float * g_0053bf80:float)
// FINALLY the 1998 code stores 1.0f at animChannel[d[8]] with d[8] = 0x10 -
// one dword PAST animChannel[0x10], i.e. at +0x11c (pad_11c). Kept verbatim
// (faithful oddity) via a byte-offset store.
void __thiscall Comp_FireHandler_07(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    (void)nSubType;
    if (nParam3 == 0)
        self->behaviorTick[self->curSlot] = kTickChannelTorque; // 0x004476cc-d8
    const float *p = (const float *)pBytes;
    BehaviorWord *d = self->slotData;
    d[7].u = *(const uint32_t *)&p[0];                      // 0x004476ed-ef
    d[3].u = *(const uint32_t *)&p[1];                      // 0x004476f8-fb
    // 140z-V5b (session 533): the FSUB result is FSTP'd at 00447709 and FLD'd back
    // from memory at 0044773f before the FMUL (asm.py THIS session) - 1.0f - float32
    // needs 26 significant bits, so the intermediate f32 rounding is OBSERVABLE in
    // the 00447745 product (the old form let GCC store-forward the unrounded 80-bit
    // value: 1 ULP off, found by the new 0x004476c0 selftest). volatile slot mirrors
    // the round trip (GCC x87 store-forward trap, memory note).
    volatile float t4 = 1.0f - d[3].f;                      // 0x004476e7/7706-09
    d[4].f = t4;                                            // FSTP 00447709
    d[5].u = *(const uint32_t *)&p[2];                      // 0x00447712-1b
    volatile float t6 = 1.0f - d[5].f;                      // 0x00447715/7724-27
    d[6].f = t6;                                            // FSTP 00447727
    d[3].f = d[3].f * p[3];                                 // 0x00447730-36
    d[4].f = t4 * p[3];                                     // 0x0044773f-45 (rounded t4)
    d[5].f = d[5].f * p[3];                                 // 0x0044774e-54
    d[6].f = t6 * p[3];                                     // 0x0044775d-63 (rounded t6)
    d[8].i = 0x10;                                          // 0x0044776c
    d[9].f = ModelScale(self);                              // 0x00447773-82 (raw dword MOV)
    d[10].f = ModelScale(self) * 4.0f;                      // 0x00447785-9a (0x0053bf80)
    *(float *)(void *)((char *)self + 0xdc + (unsigned)d[8].i * 4u) = 1.0f;
                                                            // 0x0044779d-a6: channel index 0x10
                                                            // = +0x11c (pad_11c) - faithful OOB store
    if (nParam3 != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);         // 0x004477b3-c0
    Net_SetParam(self, self->curSlot, 1);                   // 0x004477c5-cf
}
RE_REPLACE_SIG(0x004476c0, Comp_FireHandler_07, "component", "8b54240c56");

// 0x004477e0 (419 B, LAB_004477e0..0x00447982, SUB ESP,8 + PUSH ESI, plain RET): the tick
// Comp_FireHandler_07 arms. d = slotData: d[1] reference angle, d[3] torque scale,
// d[7] energy cost per tick, d[8] anim channel index (handler 07 stores 0x10 there, so
// channel 16 = self+0x11c: the faithful 1998 out-of-range slot, see the handler comment),
// d[9] step velocity (float, modelScale raw), d[10] channel maximum.
// Authority gate: energy -= d[7]; the (unrounded) result >= 0 decides; non-authority asks
// Net_GetParam. local==0 -> channel[d8]=1.0f, kill own tick, (auth: energy=0); else
// StepAnimChannel and, on authority, a fortress turn-rate (f244) impulse from the
// heading-based angle normalised into (-pi, pi].
void __thiscall Comp_TickBehavior_ChannelTorque(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x004477f0
    uint32_t local;                                          // scratch slot [ESP+4]
    if (self->isAuthority != 0) {                            // 0x004477e6-ec
        float e = self->energy - d[7].f;
        self->energy = e;                                    // 00447805 FSTP before FNSTSW
        // 004477ff compare (energy - d[7]) with g_0053bf74 (= 0.0f); 0044780d TEST AH,1
        // (C0 = LT-or-NaN) JNZ -> 0. Sign of the unrounded and rounded difference agree
        // for game-scale floats; the only divergence would be an underflow to -0.0.
        local = (e >= 0.0f) ? 1u : 0u;
    } else {
        Net_GetParam(self, self->curSlot, (float *)&local); // 0x00447826-38 CALL 0x0041fff0
    }
    if (local == 0) {                                        // 0x0044783f-41 JZ 0x00447930
        if (self->isAuthority != 0)
            self->energy = 0.0f;                             // 0x0044793a (dword MOV 0)
        self->animChannel[d[8].i] = 1.0f;                    // 0x0044794d 0x3f800000
        self->behaviorTick[self->curSlot] = 0;               // 0x0044795e
    } else {
        int idx = d[8].i;
        Comp_StepAnimChannel(self, &self->animChannel[idx], idx,
                             0.0f, d[10].f, &d[9].f, 1u);    // 0x00447847-67 CALL 0x0044dd80
        if (self->isAuthority != 0) {                        // 0x0044786c-74
            // 0x0044787a-99: two FastMath_Cos (0x004ada30) calls whose results the 1998
            // code stores to scratch stack cells that are overwritten and never read
            // (cos(0.0) FSTP [ESP+8] at 0044788f, the same cell re-written by the angle
            // FSTP at 004478b7), so both results are dead - the calls are kept real for
            // the lifted-pair diff_emulate sweeps.
            // F10 (A924i, second check A724i): the PUSH ECX at 00447893 only RESERVES the
            // second call's argument cell; FCHS + FSTP dword ptr [ESP] at 00447894-96
            // overwrite it with -([0x0053bf50] * [0x0053bf5c]) = -(pi * 0.5f)
            // = 0xBF490FDB before CALL 00447899. The bytes in .rdata (read_memory
            // 0x0053bf50): db 0f 49 40 = pi, 00 00 00 3f = 0.5f at 0x0053bf5c.
            FastMath_Cos(0.0f);                              // 0x0044787c (PUSH 0x0)
            FastMath_Cos(-(kPi * 0.5f));                     // 0x00447899 (arg FSTP'd 00447896)
            CFortress *fort = self->fortress;                // 0x0044789e
            d = self->slotData;                              // 0x004478a4
            // 004478aa-b7 FLD heading/FCHS/FSUBR: angle = d[1] - (-heading), kept in the
            // 80-bit x87 register through the normalisation (GCC long double on i686
            // matches; FCHS also flips a -0.0 sign, like the C negation).
            long double angle = (long double)d[1].f - (-(long double)fort->heading);
            // 004478bb-c6 FCOM g_0053bf50 (pi), TEST AH,0x41, JNZ skip: subtract 2pi only
            // when strictly > pi (004478c8-8d0 = FLD pi; FADD ST0,ST0; FSUBP).
            if (angle > (long double)kPi) angle -= 2.0L * (long double)kPi;
            // 004478d2-e7: FCOMPP against -pi; TEST AH,1; JZ skip: add 2pi when < -pi or
            // NaN (C0) (004478e9-f5 = FLD pi; FMUL g_0053bf88 = -2.0f; FSUBP).
            if (!(angle >= -(long double)kPi)) angle += 2.0L * (long double)kPi;
            // 004478f7-02: [ECX + 0x244] = ([ECX + 0x244] - ([EDX + 0xc]:float * angleExpr))
            fort->f244 = (float)((long double)fort->f244 - (long double)d[3].f * angle);
            // 0044790e-28: FSTP ST0 plus MOV read/write-back pairs on velX23c/velZ240 -
            // no observable effect; not mirrored.
        }
    }
    Net_SetParam(self, self->curSlot, local);                // 0x00447969-76 CALL 0x0041f710
}
RE_REPLACE_SIG(0x004477e0, Comp_TickBehavior_ChannelTorque, "component", "83ec08568b");

// 0x00447990 (284 B, LAB_00447990..0x00447aa9 RET 0xc; asm 93128-93192): fire
// handler slot 8 - the twin of 0x004476c0: arms tick 0x00447ab0 (RAW VA), same
// slotData fills with [8] = 2 (in-bounds channel store this time) and
// [10] = modelScale * 5.0f (0x0053bf8c). x87expr.py 0x00447990 gives the same
// expressions at 004479d9/79f7/7a06/7a15/7a24/7a33/7a6a.
void __thiscall Comp_FireHandler_08(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    (void)nSubType;
    if (nParam3 == 0)
        self->behaviorTick[self->curSlot] = kTickChannelTorque2; // 0x0044799c-a8
    const float *p = (const float *)pBytes;
    BehaviorWord *d = self->slotData;
    d[7].u = *(const uint32_t *)&p[0];                      // 0x004479bd-cf... exact stores below
    d[3].u = *(const uint32_t *)&p[1];
    // 140z-V5b (session 533): same FSTP/FLD-back rounding as the 0x004476c0 twin
    // above (004479d9 FSTP, FMUL reads the dword back at 00447a15) - volatile slot,
    // the new 0x00447990 selftest exposed the 1 ULP store-forward divergence.
    volatile float t4 = 1.0f - d[3].f;                      // 0x004479d9 (0x0053bf70 = 1.0f)
    d[4].f = t4;
    d[5].u = *(const uint32_t *)&p[2];
    volatile float t6 = 1.0f - d[5].f;                      // 0x004479f7
    d[6].f = t6;
    d[3].f = d[3].f * p[3];                                 // 0x00447a06
    d[4].f = t4 * p[3];                                     // 0x00447a15 (rounded t4)
    d[5].f = d[5].f * p[3];                                 // 0x00447a24
    d[6].f = t6 * p[3];                                     // 0x00447a33 (rounded t6)
    d[8].i = 2;                                             // 0x00447a3c
    d[9].f = ModelScale(self);                              // 0x00447a43-52
    d[10].f = ModelScale(self) * 5.0f;                      // 0x00447a55-6a (0x0053bf8c)
    self->animChannel[d[8].i] = 1.0f;                       // 0x00447a6d-76 (index 2)
    if (nParam3 != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);         // 0x00447a83-90
    Net_SetParam(self, self->curSlot, 1);                   // 0x00447a95-9f
}
RE_REPLACE_SIG(0x00447990, Comp_FireHandler_08, "component", "8b54240c56");

// 0x00447ab0 (419 B, LAB_00447ab0..0x00447c52): the tick Comp_FireHandler_08 arms; its
// instruction stream is IDENTICAL to Comp_TickBehavior_ChannelTorque above (0x004477e0,
// +0x2d0) - compared opcode by opcode in the asm dump this session. Only the slot data
// written by the handler differs (d[8]=2 in-bounds channel, d[10]=ms*5.0f). Kept as a
// second full body because the two 1998 copies were separate compilation units of code:
// a shared helper would add a CALL the original does not have.
void __thiscall Comp_TickBehavior_ChannelTorque2(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x00447ac0
    uint32_t local;                                          // scratch slot [ESP+4]
    if (self->isAuthority != 0) {                            // 0x00447ab6-bc
        float e = self->energy - d[7].f;
        self->energy = e;                                    // 00447ad5 FSTP before FNSTSW
        // 00447acf compare (energy - d[7]) with g_0053bf74 (= 0.0f); TEST AH,1, JNZ -> 0.
        local = (e >= 0.0f) ? 1u : 0u;
    } else {
        Net_GetParam(self, self->curSlot, (float *)&local); // 0x00447af6-08 CALL 0x0041fff0
    }
    if (local == 0) {                                        // 0x00447b0f-11 JZ 0x00447c00
        if (self->isAuthority != 0)
            self->energy = 0.0f;                             // 0x00447c0a (dword MOV 0)
        self->animChannel[d[8].i] = 1.0f;                    // 0x00447c1d 0x3f800000
        self->behaviorTick[self->curSlot] = 0;               // 0x00447c2e
    } else {
        int idx = d[8].i;
        Comp_StepAnimChannel(self, &self->animChannel[idx], idx,
                             0.0f, d[10].f, &d[9].f, 1u);    // 0x00447b17-37 CALL 0x0044dd80
        if (self->isAuthority != 0) {                        // 0x00447b3c-44
            // dead-result FastMath_Cos pair, see the 0x004477e0 twin above: same
            // structure at 0x00447b4a-69 (results stored to overwritten scratch, kept as
            // real calls). F10 (A924k, second check A724k): 00447b63 PUSH ECX only
            // reserves the argument cell, 00447b64-66 FCHS + FSTP dword ptr [ESP] write
            // -([0x0053bf50] * [0x0053bf5c]) = -(pi * 0.5f) = 0xBF490FDB into it before
            // CALL 00447b69.
            FastMath_Cos(0.0f);                              // 0x00447b4c (PUSH 0x0)
            FastMath_Cos(-(kPi * 0.5f));                     // 0x00447b69 (arg FSTP'd 00447b66)
            CFortress *fort = self->fortress;                // 0x00447b6e
            d = self->slotData;                              // 0x00447b74
            long double angle = (long double)d[1].f - (-(long double)fort->heading);
            // 00447b8b-c6 FCOM pi, TEST AH,0x41, JNZ skip -> subtract 2pi iff > pi
            if (angle > (long double)kPi) angle -= 2.0L * (long double)kPi;
            // 00447bb0-b7 FCOMPP vs -pi, TEST AH,1, JZ skip -> add 2pi iff < -pi or NaN
            if (!(angle >= -(long double)kPi)) angle += 2.0L * (long double)kPi;
            // 00447bc7-d2: [ECX + 0x244] = ([ECX + 0x244] - ([EDX + 0xc]:float * angleExpr))
            fort->f244 = (float)((long double)fort->f244 - (long double)d[3].f * angle);
            // 00447bde-f8: FSTP ST0 + velX23c/velZ240 MOV round-trips - no effect.
        }
    }
    Net_SetParam(self, self->curSlot, local);                // 0x00447c39-46 CALL 0x0041f710
}
RE_REPLACE_SIG(0x00447ab0, Comp_TickBehavior_ChannelTorque2, "component", "83ec08568b");

// 0x004471b0 (279 B, LAB_0x004471b0..0x004472c4 RET 0xc; asm 92574-92624): fire-handler
// slot 6. flag==0 -> arm tick 0x004472d0 (RAW VA) + stateFlags &= ~1. Then:
// d[6]=p0 raw; d[7] = 2.51f * p1 (0x0053bf58=d7a32040=2.51f, RE_NOTES M128-fix-10);
// d[3] = p2 * modelScale; d[4] = -(d[3] read back ROUNDED, FLD/FCHS/FSTP at
// 0x00447217-1f); d[5] = p3 * modelScale; d[0]=0; d[1] = modelScale * 20.0f
// (0x0053bf98); d[2]=1.0f; d[8]=0; animChannel[1] (self+0xe0) = 0; d[10]=0;
// d[9] = ftol(p1). x87expr.py 0x004471b0:
//   004471f9 [ECX + 0x1c]:float = (g_0053bf58:float * [EAX + 0x4]:float)
//   0044720e [ECX + 0xc]:float = ([EAX + 0x8]:float * [EDX + 0xa]:float)
//   0044721c [ECX + 0x10]:float = -([ECX + 0xc]:float)
//   00447231 [ECX + 0x14]:float = ([EAX + 0xc]:float * [EDX + 0xa]:float)
//   00447255 [EDX + 0x4]:float = ([ECX + 0xa]:float * g_0053bf98:float)
void __thiscall Comp_FireHandler_06(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    (void)nSubType;
    if (nParam3 == 0) {                                     // 0x004471b8-ba
        // 0x004471bc-c8: the rebuilt tick (Comp_TickBehavior_RingSpawn, this session) ->
        // store the kTick macro, not the raw VA.
        SetTick(self, kTickRingSpawn);
        self->stateFlags &= ~1u;                            // 0x004471cd-d5 AND AL,0xfe
    }
    const float *p = (const float *)pBytes;                 // 0x004471db
    BehaviorWord *d = self->slotData;
    d[6].u = *(const uint32_t *)&p[0];                      // 0x004471e5-e7
    d[7].f = 2.51f * p[1];                                  // 0x004471f0-f9
    d[3].f = p[2] * ModelScale(self);                       // 0x00447208-0e
    d[4].f = -d[3].f;                                       // 0x00447217-1c (d[3] re-read)
    d[5].f = p[3] * ModelScale(self);                       // 0x0044722b-31
    d[0].i = 0;                                             // 0x0044723a
    d[1].f = ModelScale(self) * 20.0f;                      // 0x0044724c-55 (0x0053bf98)
    d[2].u = 0x3f800000;                                    // 0x0044725e (1.0f)
    d[8].i = 0;                                             // 0x0044726b
    self->animChannel[1] = 0.0f;                            // 0x00447278 (self+0xe0)
    d[10].i = 0;                                            // 0x00447282
    d[9].i = Comp_Ftol(p[1]);                               // 0x00447289-99 (CALL 0x005283d0)
    if (nParam3 != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);         // 0x0044729c-ab
    Net_SetParam(self, self->curSlot, 1);                   // 0x004472b0-ba
}
RE_REPLACE_SIG(0x004471b0, Comp_FireHandler_06, "component", "56578b7c24");

// 0x00447e40 (291 B, LAB_0x00447e40..0x00447f60 RET 0xc; asm 93444-93496): fire-handler
// slot 10 (a TOGGLE on the current slot). EBP = the net flag. If the slot already has a
// tick (behaviorTick[curSlot] != 0 at 0x00447e5f): clear the tick, zero animChannel[d[1]]
// and animChannel[d[2]], skip the arm. Else (tick==0): if flag!=0 just set d[4]=0; if
// flag==0 arm the next tick Comp_TickBehavior_SlotToggle (0x00447f70, rebuilt below) and, on the
// authority, play cue 0x48 via SoundSetChannelPos at the fortress (+0x1fc/+0x200). Then in
// every path: d[0]=p0 raw, d[1]=ftol(p1), d[2]=ftol(p2), d[5]=p3 raw, d[3]=subType,
// stateFlags |= 1, (flag!=0 -> ConfigureNetParam(6,1)) and always SetNetParamValue(1).
void __thiscall Comp_FireHandler_10(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    uint32_t *tickSlot = &self->behaviorTick[self->curSlot]; // 0x00447e49-56
    if (*tickSlot != 0) {                                    // 0x00447e5d-5f
        *tickSlot = 0;                                       // 0x00447eaf
        BehaviorWord *dc = self->slotData;
        self->animChannel[dc[1].i] = 0.0f;                   // 0x00447ebb-be
        self->animChannel[dc[2].i] = 0.0f;                   // 0x00447ecf-d2
    } else if (nParam3 != 0) {                               // 0x00447e61-63
        self->slotData[4].i = 0;                             // 0x00447ea6
    } else {
        *tickSlot = kTickSlotToggle;                         // 0x00447e65
        if (self->isAuthority != 0) {                        // 0x00447e6b-73
            CFortress *f = self->fortress;                   // 0x00447e75
            SoundSetChannelPos(g_SoundMgr_5b78c8, 0x48, f->posX,       // posX +0x1fc,
                               g_DefaultWeatherCamY_589a84, f->posZ, 0); // posZ +0x200; 0x00447e99
        }
    }
    const float *p = (const float *)pBytes;                  // 0x00447edd
    BehaviorWord *d = self->slotData;
    d[0].u = *(const uint32_t *)&p[0];                       // 0x00447ee7-e9
    d[1].i = Comp_Ftol(p[1]);                                // 0x00447eeb-f9
    d[2].i = Comp_Ftol(p[2]);                                // 0x00447eff-7f0a
    d[5].u = *(const uint32_t *)&p[3];                       // 0x00447f13-16
    d[3].i = nSubType;                                       // 0x00447f1f-23 ([ESP+0x10]=subType)
    self->stateFlags |= 1u;                                  // 0x00447f26-31 OR ECX,1
    if (nParam3 != 0)
        Net_ConfigParam(self, self->curSlot, 6, 1);          // 0x00447f37-46
    Net_SetParam(self, self->curSlot, 1);                    // 0x00447f4b-55
}
RE_REPLACE_SIG(0x00447e40, Comp_FireHandler_10, "component", "55568bf18b");

// 0x00447f70 (370 B, LAB_00447f70..0x004480e1, plain RET): the tick Comp_FireHandler_10
// arms ("slot toggle"). d = slotData: d[0] energy cost per tick (raw float, handler p[0]),
// d[1] anim channel stepped, d[2] channel mirrored from d[1], d[3] handler subType,
// d[4] active flag, d[5] energy gate threshold (raw float, p[3]).
void __thiscall Comp_TickBehavior_SlotToggle(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x00447f77
    int ok;
    if (d[4].i == 0)                                         // 0x00447f7d CMP [ECX+0x10]
        // 0x00447f82-96 FCOMP d[5].f + FNSTSW/TEST AH,1 (C0 = LT-or-NaN): 1 iff energy >= d[5].f
        ok = (self->energy >= d[5].f) ? 1 : 0;
    else
        ok = 1;                                              // 0x00447f96
    d[4].i = ok;                                             // 0x00447f9b
    if (d[4].i == 0) {                                       // 0x00447fa4 (gate failed on entry)
        self->stateFlags |= 1u;                              // 0x00447fa9-b1
        self->behaviorTick[self->curSlot] = 0;               // 0x00447fbd
        return;                                              // 0x00447fc4-c7
    }
    uint32_t local;                                          // scratch slot [ESP+8]
    if (self->isAuthority != 0) {                            // 0x00447fc8
        // 0x00447fd0-e9 FCOMP [EAX] = d[0].f, TEST AH,1 JNZ->0: 1 iff energy >= d[0].f
        local = (self->energy >= self->slotData[0].f) ? 1u : 0u;
    } else {
        Net_GetParam(self, self->curSlot, (float *)&local); // 0x00447ffc CALL 0x0041fff0
    }
    if (local != 0) {                                        // 0x00448004
        int idx = self->slotData[1].i;                       // 0x0044800a-1b
        Comp_StepAnimChannel(self, &self->animChannel[idx], idx,
                             0.0f, 1.0f, (float *)(self->model + 0xa), 1u); // 0x00448019-30
        int sub = self->slotData[3].i;                       // 0x0044803b-43 SUB/DEC/JNZ
        if (sub == 0) self->fortress->flags2e0 |= 0x100u;    // 0x00448056-65 OR CH,1 -> bit 8
        else if (sub == 1) self->fortress->flags2e0 |= 1u;   // 0x00448045-54 OR ECX,1
        if (self->isAuthority != 0)                          // 0x0044806b
            self->energy = self->energy - d[0].f;            // 0x00448079-81 FLD/FSUB/FSTP
    } else {
        BehaviorWord *dz = self->slotData;                   // 0x00448089
        self->animChannel[dz[1].i] = 0.0f;                   // 0x00448092 store EDI (0.0f)
        self->behaviorTick[self->curSlot] = 0;               // 0x0044809f
        dz[4].i = 0;                                         // 0x004480ac
    }
    d = self->slotData;                                      // 0x004480af reload
    uint32_t v = *(const uint32_t *)(const void *)&self->animChannel[d[1].i];
    *(uint32_t *)(void *)&self->animChannel[d[2].i] = v;     // 0x004480bb-c2 raw dword copy
    Net_SetParam(self, self->curSlot, local);                // 0x004480c9-d6 raw bits of local
}
RE_REPLACE_SIG(0x00447f70, Comp_TickBehavior_SlotToggle, "component", "51568bf157");

// 0x00448640 (222 B, LAB_0x00448640..0x0044871e RET 0xc; asm 94021-94063): fire-handler
// slot 13. flag==0 -> arm tick Comp_TickBehavior_OscillateSpawn (0x00448720, rebuilt
// below) + stateFlags &= ~1 +
// play cue 0x47 via SoundSetChannelPos at the fortress (NO isAuthority gate here, unlike
// FireHandler_10). Then always (both paths): param=arg1, d[0]=modelScale*p0 clamped to
// 1.0f from ABOVE only (if d[0] > 1.0f -> 1.0f; equal/NaN/less kept - the FLD/FCOMP
// 0x0053bf70=1.0f + TEST AH,0x41 (C0|C3) JNZ skips the store; C float "> 1.0f" is false
// for NaN/equal, matching); d[1]=modelScale*p1 clamped the SAME way; d[2]=modelScale*p2
// is NOT clamped; d[3]=p3 raw.
// x87expr.py 0x00448640:
//   004486aa [EAX]:float = ([ECX + 0xa]:float * [EDX]:float)
//   004486d9 [EAX + 0x4]:float = ([EDX + 0x4]:float * [ECX + 0xa]:float)
//   0044870b [EAX + 0x8]:float = ([EDX + 0x8]:float * [ECX + 0xa]:float)
void __thiscall Comp_FireHandler_13(Comp *self, int nSubType, const uint8_t *pBytes, int nParam3)
{
    (void)nSubType;
    if (nParam3 == 0) {                                     // 0x00448645-49
        self->behaviorTick[self->curSlot] = kTickOscillateSpawn; // 0x0044864b-53
        self->stateFlags &= ~1u;                            // 0x0044865e-6d AND EDX,0xfffffffe
        CFortress *f = self->fortress;                      // 0x00448664
        SoundSetChannelPos(g_SoundMgr_5b78c8, 0x47, f->posX, g_DefaultWeatherCamY_589a84, f->posZ, 0); // 0x00448690
    }
    const float *p = (const float *)pBytes;                 // 0x0044869b
    BehaviorWord *d = self->slotData;
    d[0].f = ModelScale(self) * p[0];                       // 0x004486a5-aa
    if (d[0].f > 1.0f) d[0].u = 0x3f800000;                 // 0x004486b2-c1 (clamp to 1.0f above)
    d[1].f = ModelScale(self) * p[1];                       // 0x004486d3-d9
    if (d[1].f > 1.0f) d[1].u = 0x3f800000;                 // 0x004486e2-f2
    d[2].f = ModelScale(self) * p[2];                       // 0x00448705-0b (NOT clamped)
    d[3].u = *(const uint32_t *)&p[3];                      // 0x00448714-18
}
RE_REPLACE_SIG(0x00448640, Comp_FireHandler_13, "component", "8b44240c56");

// 0x00448720 (265 B, LAB_00448720..0x00448828, SUB ESP,0x2c + 2 pushes, plain RET): the
// tick Comp_FireHandler_13 arms. d = slotData {d0 = lower clamp (ms*p0), d1 = upper clamp
// (ms*p1), d2 = bounce velocity (ms*p2), d3 = p3 raw}. Each tick: step animChannel[4]
// inside [d0,d1] with the velocity COPY d2 (0x00448731-4d, Comp_StepAnimChannel, wrap 0);
// the velocity copy is re-tested (00448752-61: FLD vel; FCOMP [0x0053bf74] = 0.0f
// (bytes 00 00 00 00, read this session); FNSTSW; TEST AH,0x40 = C3 (EQ-or-NaN);
// JZ 0x00448823 = the plain epilogue -> RETURN while vel is ordered and non-zero, i.e.
// the tick only continues when StepAnimChannel zeroed vel at a clamp), then d[2]
// itself: > 0 -> spawn path, == 0 -> end tick silently, < 0 or NaN -> stop path.
// Spawn path: GetMuzzleWorldPosition(self,3,&m3) then (self,2,&m2) (0x00448786/94), then
// Comp_SpawnAttachedEffect(self, type = the m3 POINTER as int - another instance of the
// 1998 "muzzle-pointer in the type slot" oddity, see MuzzleFlash 0x00449780 -, pos = m2,
// 0x005b0edc, authority ? d[3].i : 0, &unused outPos) at 0x004487d5, and finally
// d[2] = -d[2] (004487e5 x87expr: [ESI + 0x8] = -([ESI + 0x8])) - the ping-pong bounce.
// Stop path (0x004487ee): animChannel[4] = 0.0f (EDI still points at it), kill own tick,
// stateFlags |= 1.
void __thiscall Comp_TickBehavior_OscillateSpawn(Comp *self)
{
    BehaviorWord *d = self->slotData;                        // 0x0044872b
    float vel = d[2].f;                                      // 0x0044873d raw dword copy
    Comp_StepAnimChannel(self, &self->animChannel[4], 4,
                         d[0].f, d[1].f, &vel, 0u);          // 0x00448731-4d CALL 0x0044dd80
    // 00448756 compare slot[E-0x2c] (vel) with g_0053bf74 (= 0.0f, bytes 00 00 00 00),
    // 0044875e TEST AH,0x40 (C3 = EQ-or-NaN), 00448761 JZ 0x00448823 (POP EDI epilogue):
    // the 1998 code RETURNS while vel is ordered and != 0 and falls through only when the
    // clamp zeroed it (or it is NaN). F10 chunk 2 (A924q): src had this test inverted.
    if (vel > 0.0f || vel < 0.0f) return;                    // 0x00448752-61
    // 00448770 compare d[2].f with 0.0f; TEST AH,0x41; JNZ -> stop/exit re-test: path A
    // only when d[2] ordered > 0.
    if (!(d[2].f >= 0.0f)) {                                 // NaN or < 0 -> 0x004487ee
        self->animChannel[4] = 0.0f;                         // 0x00448804 MOV [EDI],0
        self->behaviorTick[self->curSlot] = 0;               // 0x0044880a
        self->stateFlags |= 1u;                              // 0x00448815-1d
        return;
    }
    if (d[2].f == 0.0f) return;                              // 0x004487f1-fc JZ -> exit
    float m3[3], m2[3], outPos[3];                           // scratch slots S+0x1c / S+0x10 / S+0x28
    CFortressComponent_GetMuzzleWorldPosition(self, 3, m3);  // 0x0044877d-86
    CFortressComponent_GetMuzzleWorldPosition(self, 2, m2);  // 0x0044878b-94
    int arg4 = (self->isAuthority != 0) ? self->slotData[3].i : 0; // 0x00448799-ba
    // 004487d1 PUSH EAX = &[E-0x24] = the muzzle-2 result -> pos; 004487d2 PUSH ECX =
    // &[E-0x18] = the muzzle-3 result -> the int `type` slot (F10 chunk 2, A924q: these
    // two were swapped in src).
    Comp_SpawnAttachedEffect(self, (int)(uintptr_t)m3, m2,   // 0x004487ba-d5 (type = m3 pointer)
                             0x005b0edc, arg4, outPos);
    d = self->slotData;                                      // 0x004487da
    d[2].f = -d[2].f;                                        // 004487e0-e5 FLD/FCHS/FSTP
}
RE_REPLACE_SIG(0x00448720, Comp_TickBehavior_OscillateSpawn, "component", "83ec2c568b");

} // namespace
