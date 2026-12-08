// Differential self-tests for the component code (src/game/component.cpp). See src/core/selftest.h.
// T7 chunk 1 (session 217): target queue, screen position, consumer + linear-ramp behaviours.
#include "../core/selftest.h"
#include "../game/component.h"
#include "../game/shared_structs.h" // H2 (session 186): CPtrSet - one definition there
#include "../game/projectile.h"     // M136t chunk 2: the weapon-spawn tests fire through
                                     // FireComponentWeapon 0x00469f80 (CProjectile /
                                     // ProjArchetype / ProjModelData / PROJ_MODEL_DESCS)
#include "../data/globals.h"
#include <string.h>   // M143o: NaN-bit injection (memcpy) in the energy-demand tests

typedef void(__attribute__((thiscall)) *QueueRemove_t)(CFortressComponent *, CFortressComponent *);
// 0x00445110 RET 4: scan targetQueue[8] (+0x160) for `target`; on a match shift the entries
// above it down one and clear slot 7, then re-test the SAME index (a queue full of `target`
// collapses to all-zero). Only pointer compares, no dereference of the queue entries.
RE_SELFTEST(0x00445110, "Comp_RemoveFromTargetQueue", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortressComponent *target = (CFortressComponent *)st.buf(1, 8);
    for (int i = 0; i < 8; i++)
        self->targetQueue[i] = (st.range(0, 3) == 0)
            ? target
            : (st.range(0, 1) ? (CFortressComponent *)(uintptr_t)st.rand() : 0);
    st.call<QueueRemove_t>(self, target);
}

typedef void(__attribute__((thiscall)) *QueuePushFront_t)(CFortressComponent *, CFortressComponent *);
// 0x00445160 RET 4: move slot k-1 to slot k for k = 7..1 (drops the old slot 7), store
// `target` at slot 0. No dereference of queue entries.
RE_SELFTEST(0x00445160, "Comp_PushTargetQueueFront", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortressComponent *target = (CFortressComponent *)st.buf(1, 8);
    st.call<QueuePushFront_t>(self, target);
}

typedef void(__attribute__((thiscall)) *UpdateScreenPos_t)(CFortressComponent *);
// 0x00445190 RET: skip when screenPosValid(+0x51c)!=0; when aimMatrixValid(+0x44c)==0 run
// matWorld = matLocal(+0x450) * parentMatrix(+0x088, POINTER), matScreen(+0x4d0) = matWorld *
// view-projection (global 0x005b7598, startup .data contents, identical on both sides);
// project def(+0x54c)->centre(+0x74) through matScreen with viewport 0x005b71a8 into
// screenPos(+0x510, 3 dwords), set aimMatrixValid/screenPosValid = 1.
RE_SELFTEST(0x00445190, "Comp_UpdateScreenPos", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    float *pm = (float *)st.buf(2, 16 * 4);
    st.fill(pm, 16 * 4);
    self->def = def;            // +0x54c, dereferenced for centre (0x00445190 does not guard)
    self->parentMatrix = pm;    // +0x088
    // Q18 (work log 11.67): with both flags random the test returned at 0x0044519e in
    // almost every case (2 of 5 blocks). Clear screenPosValid in 7 of 8 cases and draw
    // aimMatrixValid as 0 or 1, so both the matrix path and the projection run.
    if ((st.rand() & 7) != 0)
        self->screenPosValid = 0;
    self->aimMatrixValid = (int32_t)(st.rand() & 1);
    st.call<UpdateScreenPos_t>(self);
}

typedef void(__attribute__((thiscall)) *ToggleConsumer_t)(
        CFortressComponent *, int, const BehaviorWord *, int);
// 0x00448260 RET 0x10: stop path (behaviorTick[curSlot] != 0): clear the tick, arm from
// slotData[5] (0: clear specialFlags bit 2 if isAuthority, ChanSet(ftol(d[0]), d[1]);
// 1: two ChanSets d[0]/d[4]; else nothing) and return. Start path: unless net, store the
// tick VA; d[0..3] = p[0..3], d[4] = 0, d[5] = sub; stateFlags |= 1; arms 0/1 re-store
// d[0..3] = 1.0, 0, 1000.0, 1.0 (d[4] = 3.0 for sub 1) and scale d[1..3] by the model
// scale (+0x0a of the model block), clamped to 1.0 with an FCOMP against the qword 1.0.
RE_SELFTEST(0x00448260, "Comp_ToggleBehavior_Consumer", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;  // ModelScale: 0..4
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;                       // indexes behaviorTick[8] (0x1b4)
    self->model = model;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    // the stop path ftol()s d[0]/d[4] into animChannel[] (0x0dc, 16 slots) with no range
    // check (like the original) - keep the channel indices inside the struct
    self->slotData[0].f = (float)st.range(0, 15);
    self->slotData[4].f = (float)st.range(0, 15);
    self->slotData[5].i = (int32_t)st.range(0, 2);   // stop-path arm 0 / 1 / other
    if (st.range(0, 2) == 0)
        self->behaviorTick[slot] = 0;                // 1/3 of cases take the start path
    int sub = (int)st.range(0, 2);
    int net = (int)st.range(0, 1);
    st.call<ToggleConsumer_t>(self, sub, p, net);
}

typedef void(__attribute__((thiscall)) *InitLinearRamp_t)(
        CFortressComponent *, int, const BehaviorWord *, int);

typedef void(__attribute__((thiscall)) *TickConsumer_t)(CFortressComponent *);
// 0x00448500 RET: d[5] switch. sub 1 (0x0044851e..0x004485ad): StepAnimChannel original
// 0x0044dd80 on channel ftol(d[0]) with lo/hi d[1]/d[2] and vel d[3]; ChanSet(ftol(d[4]),
// ChanGet(ftol(d[0]))); then 0x00448568 FLD energy(+0x558), FSUB abilityDrain(+0x57c),
// 74 FST energy (rounded store) but 7a FCOMP 0.0f + TEST AH,0x41 + JZ compares the
// UNROUNDED 80-bit difference (RET only when strictly > 0; <= or NaN falls through to
// energy = 0 and CALL 0x00448260 stop-toggle, already self-tested above). sub 0
// (0x004485ae..): isAuthority(+0x624): d[4] -= 1.0f (store+reload), if !(d[4] > 0.0) then
// [0x005b78d0]==0 (startup .data on both sides) -> fortress(+0x3f0)->floatstone(+0x1d70)
// -= 1.0f and d[4] = 50.0f; then the same channel step. Every read/write is inside self
// or the fake fortress buffer; the two callees are the SAME code on both sides.
RE_SELFTEST(0x00448500, "Comp_TickBehavior_Consumer", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;   // ModelScale 0..4
    uint8_t *fort = (uint8_t *)st.buf(2, 0x1d74);
    st.fill(fort, 0x1d74);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->fortress = (CFortress *)fort;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    // ftol()s index animChannel[0x0dc, 16] with no range check (like the original)
    self->slotData[0].f = (float)st.range(0, 15);
    self->slotData[4].f = (float)st.range(0, 15);
    self->slotData[1].f = (float)((int32_t)st.range(0, 800) - 400) / 100.0f;
    self->slotData[2].f = (float)((int32_t)st.range(0, 800) - 400) / 100.0f;
    self->slotData[3].f = (float)st.range(0, 400) / 100.0f;
    self->slotData[5].i = (int32_t)st.range(0, 1);                 // sub 0 / sub 1
    self->isAuthority = (int32_t)st.range(0, 1);
    uint32_t eb = (uint32_t)st.rand(), db = (uint32_t)st.rand();
    memcpy(&self->energy, &eb, 4);         // may be NaN/Inf/subnormal: both sides alike
    memcpy(&self->abilityDrain, &db, 4);
    if (st.range(0, 3) == 0) {             // near-cancelling pair: FST 0x00448574 vs 0
        self->energy = (float)((int32_t)st.range(0, 8000) - 4000) / 16.0f;
        self->abilityDrain = self->energy - (float)st.range(0, 1);
    }
    st.call<TickConsumer_t>(self);
}

// 0x0044dc90 RET 0x10: SetTick(kTickLinearRamp 0x0044dd10) into behaviorTick[curSlot] (unless
// net - not rebuilt that way? kept per merged body: tick always set), d[0] = ftol(p[0]),
// d[1..3] = p[1..3] * ModelScale, then CALL the original tick 0x0044dd10:
// animChannel[d[0]] += d[2]; if (d[2] <= 0.0 ([0x0053c000] = float 0.0) ? anim < d[3] : anim > d[3])
// animChannel[d[0]] = d[1]. All reads stay inside self.
RE_SELFTEST(0x0044dc90, "Comp_InitBehavior_LinearRamp", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);
    p[0].f = (float)st.range(0, 15);            // ftol -> channel index inside animChannel[16]
    for (int i = 1; i < 4; i++)
        p[i].f = (float)st.range(0, 800) / 100.0f - 4.0f;   // -4 .. 4
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<InitLinearRamp_t>(self, (int)st.range(0, 2), p, (int)st.range(0, 1));
}

// M145-43 (review 1126 row 0x00440710 "ST0_80BIT_TRUNCATED_IN_TEST"): the rebuild returns
// long double (component.cpp:2954) and the 1998 body hands back UNROUNDED ST0 at 00440767
// (cheat-flag FSUB, asm.py THIS session) and at the 00440791 JNZ fall-through
// (capRemaining); the old float typedef + st.ret rounded both sides at capture and masked
// exactly that branch. The typedef and st.ret_ld now capture the full 80-bit value
// (same arm as the M143q 0x0044ea40 test).
typedef long double(__attribute__((thiscall)) *GetEnergyDemand_t)(CFortressComponent *, int32_t);
// 0x00440710 CFortressComponent_GetPrimaryEnergyDemand (I115 s142, RET 4): bMaxRate ->
// +0x55c; constructing (+0x150) / disableTimer (+0x43c) -> 0.0f; projected (0x558+0x560)
// equal or unordered vs capacity (+0x554) -> 0.0f; cheat byte [fort+0x1d7c] bit 0x20 ->
// capacity - energy; else min(capacity - projected32, rate - alloc rounded to float),
// taking the rate only on an ORDERED capRemaining > rateRemaining.
// fort (+0x3f0) must be a live 0x1d80-byte buffer: the original has no NULL guard.
RE_SELFTEST(0x00440710, "CFortressComponent_GetPrimaryEnergyDemand", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x1d80);
    st.fill((uint8_t *)fort, 0x1d80);

    self->fortress = fort;
    self->i150 = (st.range(0, 7) == 0) ? (int32_t)st.rand() : 0;
    self->i43c = (st.range(0, 7) == 0) ? (int32_t)st.rand() : 0;

    float cur = (float)((int32_t)st.range(0, 2000) - 200) * 0.25f;
    float alloc = (float)((int32_t)st.range(0, 1000) - 100) * 0.25f;
    float cap = (st.range(0, 5) == 0) ? (cur + alloc)          // hit the == branch
                                      : (float)((int32_t)st.range(0, 3000)) * 0.25f;
    float rate = (float)((int32_t)st.range(0, 1500)) * 0.25f;

    // M143o (review 1126 CHECK row): NaN (0x7fc00000) in one of the three gate
    // operands - the x87 C3 at 0044074d/004407ed is set on UNORDERED too, so 1998
    // returns 0.0f; the ordered C `!=` fell through and returned the NaN difference.
    switch (st.range(0, 6)) {
    case 1: { uint32_t b = 0x7fc00000u; float n; memcpy(&n, &b, 4); cap = n; } break;
    case 2: { uint32_t b = 0x7fc00000u; float n; memcpy(&n, &b, 4); cur = n; } break;
    case 3: { uint32_t b = 0x7fc00000u; float n; memcpy(&n, &b, 4); alloc = n; } break;
    default: break;
    }

    self->unk554 = cap;
    self->energy = cur;
    self->primaryRate55c = rate;
    self->primaryAlloc560 = alloc;

    int32_t bMaxRate = (st.range(0, 4) == 0) ? (int32_t)st.range(1, 10) : 0;
    st.ret_ld(st.call<GetEnergyDemand_t>(self, bMaxRate));
}

// 0x004407b0 CFortressComponent_GetSecondaryEnergyDemand (I115 s142, RET 4): the same
// shape on the secondary pair (+0x564 rate / +0x568 allocated); the projected sum adds
// 0x568 first.
RE_SELFTEST(0x004407b0, "CFortressComponent_GetSecondaryEnergyDemand", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x1d80);
    st.fill((uint8_t *)fort, 0x1d80);

    self->fortress = fort;
    self->i150 = (st.range(0, 7) == 0) ? (int32_t)st.rand() : 0;
    self->i43c = (st.range(0, 7) == 0) ? (int32_t)st.rand() : 0;

    float cur = (float)((int32_t)st.range(0, 2000) - 200) * 0.25f;
    float alloc = (float)((int32_t)st.range(0, 1000) - 100) * 0.25f;
    float cap = (st.range(0, 5) == 0) ? (alloc + cur)
                                      : (float)((int32_t)st.range(0, 3000)) * 0.25f;
    float rate = (float)((int32_t)st.range(0, 1500)) * 0.25f;

    // M143o: NaN in secondaryAlloc568 / energy / capacity -> C3 unordered at
    // 004407ed -> 0.0f (see the 0x00440710 test above; same gate shape).
    switch (st.range(0, 6)) {
    case 1: { uint32_t b = 0x7fc00000u; float n; memcpy(&n, &b, 4); cap = n; } break;
    case 2: { uint32_t b = 0x7fc00000u; float n; memcpy(&n, &b, 4); cur = n; } break;
    case 3: { uint32_t b = 0x7fc00000u; float n; memcpy(&n, &b, 4); alloc = n; } break;
    default: break;
    }

    self->unk554 = cap;
    self->energy = cur;
    self->secondaryRate564 = rate;
    self->secondaryAlloc568 = alloc;

    int32_t bMaxRate = (st.range(0, 4) == 0) ? (int32_t)st.range(1, 10) : 0;
    st.ret_ld(st.call<GetEnergyDemand_t>(self, bMaxRate));
}

// ---- I115 chunk 3 (session 143, reply M100c / preps P100d, P100e) --------------------
#include <math.h>
#include <string.h>

typedef void(__attribute__((thiscall)) *ClampTargetPointFn)(CFortressComponent *, float *,
                                                            const float *, float);
// 0x00440c00 ClampTargetPoint (RET 0xc): clamps the XZ distance of targetPos from
// originPos into [minRange5b4*rangeScale_e0, maxRange5b8*maxRangeMul200*rangeScale_e0]
// (x1.2 when fortress flags2e0 bit 0x100000 is set, both DOUBLED when targetPos[1] is
// 0.0f or NaN; dist <= min or NaN scales the point to minRange, dist == 0/NaN places it
// at minRange along placementAngle+aimParam1bc+angleOffset+extraAngle, dist >= max only
// when ordered), then constrains the heading into the arc built from arcMin1c8 /
// arcMax1d0 / arcRange1d8 when arcRange1d8 < 3.14f (also when it is NaN). No return
// value: the harness compares the targetPos buffer.
RE_SELFTEST(0x00440c00, "ClampTargetPoint", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill((uint8_t *)fort, sizeof(CFortress));
    float *targetPos = (float *)st.buf(3, 3 * sizeof(float));
    st.fill(targetPos, 3 * sizeof(float));
    float *originPos = (float *)st.buf(4, 3 * sizeof(float));
    st.fill(originPos, 3 * sizeof(float));

    // Session 144: this body must also link the fortress (00440c3f MOV ECX,[EBX+0x3f0] and
    // 00440c71 TEST [ECX+0x2e0],0x100000 read it; a random pointer faults the case instead
    // of running it) and it captures the inputs for the FAIL dump (see the end of the body).
    self->def = def;
    self->fortress = fort;
    fort->flags2e0 = (st.range(0, 1) == 0) ? 0x00100000u : 0x00000000u;
    def->angleOffset = (float)st.range(0, 628) / 100.0f;
    def->aimParam1bc = (float)st.range(0, 628) / 100.0f;
    def->arcMin1c8 = (float)st.range(0, 628) / 100.0f - 3.14f;
    def->arcMax1d0 = (float)st.range(0, 314) / 100.0f;
    def->arcRange1d8 = (float)st.range(0, 400) / 100.0f;   // 0..4.0: both arc-on and arc-off
    def->maxRangeMul200 = (float)st.range(80, 150) / 100.0f;
    def->rangeScale_e0 = (float)st.range(50, 150) / 100.0f;
    self->minRange5b4 = (float)st.range(5, 50);
    self->maxRange5b8 = self->minRange5b4 + (float)st.range(20, 200);
    self->placementAngle = (float)st.range(0, 628) / 100.0f;

    // No NaN/inf in the def range/arc scalars here: a wild min/max makes the projection
    // write a wild targetPos, whose heading then reaches FastMath_NormalizeAngleRadians
    // (0x004adac0), and that loop does not terminate on a non-finite angle - the original
    // faults by time-out and the harness reports NONDET (seen 2026-11-12, session 143).
    // The unordered targetPos[1] gate (00440cb6 TEST AH,0x40) IS covered below.

    originPos[0] = (float)st.range(0, 1000) - 500.0f;
    originPos[1] = (float)st.range(0, 1000) - 500.0f;
    originPos[2] = (float)st.range(0, 1000) - 500.0f;
    switch (st.range(0, 4)) {
        case 0:                                       // dist == 0 (degenerate placement)
            targetPos[0] = originPos[0];
            targetPos[2] = originPos[2];
            break;
        case 4:                                       // M144-1 NaN dist: the
            // 00440ce4 FCOMP 0 / TEST AH,0x40 / JNZ 00440d21 mask (C3 = equal OR
            // unordered) puts NaN in the baseAngle arm, never the division.
            {
                uint32_t b = 0x7fc00000u;
                float n;
                memcpy(&n, &b, 4);
                targetPos[0] = n;
            }
            break;
        case 1:                                       // below minRange
            targetPos[0] = originPos[0] + self->minRange5b4 * 0.4f;
            targetPos[2] = originPos[2] + self->minRange5b4 * 0.4f;
            break;
        case 2:                                       // above maxRange
            targetPos[0] = originPos[0] + self->maxRange5b8 + 20.0f;
            targetPos[2] = originPos[2] + self->maxRange5b8 + 20.0f;
            break;
        default:                                      // inside the range
            targetPos[0] = originPos[0] + (self->minRange5b4 + self->maxRange5b8) * 0.5f;
            targetPos[2] = originPos[2] + (self->minRange5b4 + self->maxRange5b8) * 0.5f;
            break;
    }
    targetPos[1] = (st.range(0, 2) == 0) ? 0.0f : (float)st.range(1, 200);  // covers the 00440cb6 gate
    float extraAngle = (float)st.range(0, 628) / 100.0f - 3.14f;

    st.call<ClampTargetPointFn>(self, targetPos, originPos, extraAngle);
}

// M145-43 (review 1126 row 0x00440f60 "ST0_80BIT_TRUNCATED_IN_TEST"): the rebuild returns
// long double (component.cpp:3437, M143g) because 00441268-79 hands back the UNROUNDED
// 80-bit |relAngle| on the arcMin1c8==0/unordered path; the old float typedef + st.ret
// rounded both sides at capture and masked that. long double + st.ret_ld capture ST0.
typedef long double(__attribute__((thiscall)) *AimTurretFn)(CFortressComponent *, const float *,
                                                            const float *, float);
// 0x00440f60 Component_AimTurretAtTarget (RET 0xc): min = minRange5b4*rangeScale_e0 /
// (arg*4), max = maxRange5b8*(1.2 if flags2e0 bit 0x100000)*arg*rangeScale_e0, both
// doubled when targetPos[1] <= 50.0f or NaN; out of range returns 100.0f (dist <= min
// or NaN, dist >= max ordered only). Maps the heading difference onto [arcMin1c8,
// arcMax1d0], slews animChannel[binding[0]] toward it by at most aimSlewRate59c, flips
// the channel around 0.5 when binding[1] != 0, and returns the aim error measured
// BEFORE the [0,1] clamps (00441187 FSTP [ESP+0x14]).
RE_SELFTEST(0x00440f60, "Component_AimTurretAtTarget", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill((uint8_t *)fort, sizeof(CFortress));
    float *targetPos = (float *)st.buf(3, 3 * sizeof(float));
    float *originPos = (float *)st.buf(4, 3 * sizeof(float));
    BehaviorWord *binding = (BehaviorWord *)st.buf(5, 6 * sizeof(BehaviorWord));
    st.fill(binding, 6 * sizeof(BehaviorWord));

    self->def = def;
    self->fortress = fort;
    self->slotData = binding;
    int32_t chanIdx = (int32_t)st.range(0, 15);
    binding[0].i = chanIdx;                        // 00441148 MOV EAX,[EAX]
    binding[1].i = (int32_t)st.range(0, 1);        // 0044113b MOV ECX,[EAX+0x4]
    self->animChannel[chanIdx] = (float)st.range(0, 100) / 100.0f;

    self->minRange5b4 = (float)st.range(5, 20);
    self->maxRange5b8 = (float)st.range(60, 200);
    self->aimSlewRate59c = (float)st.range(1, 15) / 100.0f;
    self->placementAngle = (float)st.range(0, 628) / 100.0f;
    def->rangeScale_e0 = (float)st.range(80, 120) / 100.0f;
    def->angleOffset = (float)st.range(0, 628) / 100.0f;
    def->aimParam1bc = (float)st.range(0, 628) / 100.0f;
    if (st.range(0, 3) == 0)
        def->arcMin1c8 = 0.0f;                     // 004410d7 C3 gate -> fabs(relAngle)
    else if (st.range(0, 1) != 0)
        def->arcMin1c8 = -(float)st.range(50, 314) / 100.0f;
    else
        def->arcMin1c8 = (float)st.range(50, 314) / 100.0f;
    def->arcMax1d0 = (float)st.range(50, 314) / 100.0f;
    // 1 in 8: a NaN arcMin1c8 must take the early return (TEST AH,0x40 = equal OR
    // unordered) and a NaN maxRange5b8 must NOT read as out-of-range (the 0044101f
    // `TEST AH,0x1 / JZ` gate is ordered-only).
    if (st.range(0, 7) == 0) {
        uint32_t bits = 0x7fc00000u + st.range(0, 0x3f);
        float nanf;
        memcpy(&nanf, &bits, sizeof nanf);
        if (st.range(0, 1) != 0) def->arcMin1c8 = nanf;
        else self->maxRange5b8 = nanf;
    }
    fort->heading = (float)st.range(0, 628) / 100.0f;
    fort->flags2e0 = (st.range(0, 1) != 0) ? 0x100000u : 0u;

    originPos[0] = (float)st.range(0, 100);
    originPos[1] = 0.0f;
    originPos[2] = (float)st.range(0, 100);
    float ang = (float)st.range(0, 628) / 100.0f;
    float dist = (float)st.range(2, 250);          // below min, inside, above max
    targetPos[0] = originPos[0] + dist * cosf(ang);
    targetPos[1] = (float)st.range(0, 100);        // straddles the 50.0f doubling gate
    targetPos[2] = originPos[2] + dist * sinf(ang);
    float rangeScale = (float)st.range(50, 150) / 100.0f;

    st.ret_ld(st.call<AimTurretFn>(self, targetPos, originPos, rangeScale));
}

typedef int(__attribute__((thiscall)) *WeaponTargetingFn)(CFortressComponent *);
// 0x00441290 CFortressComponent_UpdateWeaponTargetingAndFire (thiscall, RET 0,
// I115 s145). The setup keeps every callee deterministic on buffers:
//  - def->fireFnIndex = 0  -> the 0x00546a88 fire handler and CFortress_RaiseAlert
//    TimerByIndex 0x0043cbb0 (behind that same gate, fortress.cpp rebuilt) never run;
//  - comp->i190 = 3        -> the tail CFortressComponent_AcquireAutoTarget 0x00442bf0
//    (NOT rebuilt, uses FastMath_RandomMod) takes its "i190 != 0 -> DEC, return"
//    early path, or returns at once when mode == 0;
//  - fortress->targetFortCount1d3c = 0 -> Fortress_IsLineOfFireClearOfAllies 0x004325a0
//    (rebuilt) returns 1 before touching the ally list;
//  - the projectile record for def->projType228 gets speed 10.0f / min-flight 0.5f
//    at 0x005acc70 + idx*0x9C (+0x2c/+0x30, the 0x005acc9c/0x005acca0 reads) so the
//    lead-time math stays finite;
//  - comp->slotData -> a 6-dword binding so Component_AimTurretAtTarget (rebuilt,
//    hooked: both sides run OUR build) writes animChannel[chanIdx], not a wild slot.
// Cases: 0 mode 0 all-targets-NULL; 1/2 queued target (valid / visibility-blocked);
// 3/4 mode 8 resource deposit (with / without arcGroundFlag225+dep); 5 auto-target
// with the INLINED ballistic (tfort flags bit 0x200 random: circular vs straight);
// 6 mode 9 area target; 7 manual cursor-ray (owner fortress == the camera target,
// rayGroundY zero/non-zero each half). arcTolerance5a8 is NaN 1 in 8 (the gates use
// TEST AH,0x41 = x87_c0c3, so NaN ENTERS the in-arc branch - the M100d reply's
// plain <= was wrong). The 0x005bde80 camera slot points at a buffer whose first
// dword is the player fortress (or NULL).
RE_SELFTEST(0x00441290, "CFortressComponent_UpdateWeaponTargetingAndFire", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    CFortress *owner0 = (CFortress *)st.buf(2, sizeof(CFortress));
    CFortressComponent *tgt = (CFortressComponent *)st.buf(3, sizeof(CFortressComponent));
    CFortress *tfort = (CFortress *)st.buf(4, sizeof(CFortress));
    CFortress *pfort = (CFortress *)st.buf(5, sizeof(CFortress));
    uint8_t *camSlot = (uint8_t *)st.buf(6, 8);
    uint8_t *dep = (uint8_t *)st.buf(7, 0x100);   // deposit record at +0x00, turret-channel
    BehaviorWord *binding = (BehaviorWord *)(dep + 0x40); // binding block at +0x40 (8 slots max)
    st.fill(self, sizeof(CFortressComponent));
    st.fill(def, sizeof(CComponentDef));
    st.fill((uint8_t *)owner0, sizeof(CFortress));
    st.fill((uint8_t *)tgt, sizeof(CFortressComponent));
    st.fill((uint8_t *)tfort, sizeof(CFortress));
    st.fill((uint8_t *)pfort, sizeof(CFortress));
    st.fill(dep, 0x100);

    int nCase = (int)st.range(0, 7);
    int bManual = (nCase == 7);

    def->fireFnIndex = 0;                    // no handler / no RaiseAlert
    self->i190 = 3;                          // AcquireAutoTarget early DEC path
    owner0->targetFortCount1d3c = 0;         // LOS returns 1 at once
    pfort->targetFortCount1d3c = 0;

    self->def = def;
    self->fortress = bManual ? pfort : owner0;
    self->ownerFortress = bManual ? pfort : owner0;
    CFortress *owner = bManual ? pfort : owner0;

    int nMode;
    if (nCase == 0) nMode = 0;
    else if (nCase <= 2) nMode = 5;
    else if (nCase <= 4) nMode = 8;
    else if (nCase == 5) nMode = 3;
    else if (nCase == 6) nMode = 9;
    else nMode = (int)st.range(0, 5);
    self->i180 = nMode;
    self->targetQueue[0] = (nCase == 1 || nCase == 2) ? tgt : NULL;
    self->autoTarget188 = (nCase == 5) ? tgt : NULL;
    self->resourceTarget18c = (nCase == 3) ? (CFloatstoneDeposit *)dep : NULL;
    def->arcGroundFlag225 = (nCase == 3) ? (int8_t)st.range(0, 1) : (int8_t)((int)st.range(0, 2) - 1);
    self->stateFlags = (uint32_t)(st.range(0, 1) ? 0x08u : 0u);

    self->localPos.x = (float)((int)st.range(0, 40) - 20);
    self->localPos.y = (float)((int)st.range(0, 40) - 20);
    self->localPos.z = (float)((int)st.range(0, 40) - 20);
    tgt->localPos.x = (float)((int)st.range(0, 40) - 20);
    tgt->localPos.y = (float)((int)st.range(0, 40) - 20);
    tgt->localPos.z = (float)((int)st.range(0, 40) - 20);
    tgt->fortress = tfort;
    tgt->ownerFortress = tfort;

    owner->posX = 0.0f;
    owner->posZ = 0.0f;
    owner->posY = (float)((int)st.range(0, 10) - 5);
    owner->heading = (float)((int)st.range(0, 628) - 314) / 100.0f;
    owner->f220 = (float)((int)st.range(0, 628) - 314) / 100.0f;
    owner->f244 = (float)((int)st.range(0, 400) - 200) / 100.0f;
    owner->f250 = (float)st.range(0, 300) / 100.0f;
    owner->f42c = (float)st.range(0, 300) / 100.0f;
    owner->f430 = (float)((int)st.range(0, 400) - 200) / 100.0f;
    owner->scriptF1bb4 = (float)st.range(0, 20) / 10.0f;
    owner->flags = (uint32_t)(st.range(0, 1) ? 0x200u : 0u);
    owner->flags2e0 = (uint32_t)(st.range(0, 1) ? 0x80000u : 0u);
    owner->scriptAiPoint1be8[0] = (float)((int)st.range(0, 200) - 100);
    owner->scriptAiPoint1be8[1] = (float)((int)st.range(0, 200) - 100);
    owner->scriptAiPoint1be8[2] = (float)((int)st.range(0, 200) - 100);

    tfort->posX = (float)st.range(30, 80);
    tfort->posZ = (float)st.range(0, 20);
    tfort->posY = (float)((int)st.range(0, 10) - 5);
    tfort->heading = (float)((int)st.range(0, 628) - 314) / 100.0f;
    tfort->f220 = (float)((int)st.range(0, 628) - 314) / 100.0f;
    tfort->f244 = (float)((int)st.range(0, 400) - 200) / 100.0f;
    tfort->f250 = (float)st.range(0, 300) / 100.0f;
    tfort->f42c = (float)st.range(0, 300) / 100.0f;
    tfort->f430 = (float)((int)st.range(0, 400) - 200) / 100.0f;
    tfort->scriptF1bb4 = (float)st.range(0, 20) / 10.0f;
    tfort->flags = (uint32_t)(st.range(0, 1) ? 0x200u : 0u);
    tfort->flags2e0 = (uint32_t)st.range(0, 3);

    pfort->rayHitValid138 = (int32_t)st.range(0, 2);
    pfort->rayGroundX = (float)st.range(0, 100);
    if (st.range(0, 3) == 0) {          // NaN rayGroundY 1 in 4: x87 C3 sends it to sub-1
        uint32_t nbits = 0x7fc00000u + st.range(0, 0x3f);
        float nfv;
        memcpy(&nfv, &nbits, sizeof nfv);
        pfort->rayGroundY = nfv;
    } else if (st.range(0, 1) != 0) {
        pfort->rayGroundY = 0.0f;
    } else {
        pfort->rayGroundY = (float)st.range(1, 50);
    }
    pfort->rayGroundZ = (float)st.range(0, 100);
    pfort->localRayX = (float)((int)st.range(0, 100) - 50);
    pfort->localRayY = (float)((int)st.range(0, 100) - 50);
    pfort->localRayZ = (float)((int)st.range(0, 100) - 50);
    pfort->flags = (uint32_t)(st.range(0, 1) ? 0x200u : 0u);

    *(uintptr_t *)camSlot = bManual ? (uintptr_t)pfort
                                    : (st.range(0, 1) ? (uintptr_t)pfort : (uintptr_t)0);
    g_pCameraController_5bde80 = (CCameraController *)camSlot;

    self->unk58c = (float)st.range(1, 5);
    self->unk590 = (float)st.range(0, 10);
    self->minRange5b4 = (float)st.range(2, 10);
    self->maxRange5b8 = (float)st.range(60, 200);
    self->aimSlewRate59c = (float)st.range(1, 15) / 100.0f;
    self->placementAngle = (float)st.range(0, 628) / 100.0f;
    if (st.range(0, 7) == 0) {
        uint32_t bits = 0x7fc00000u + st.range(0, 0x3f);
        float nanf;
        memcpy(&nanf, &bits, sizeof nanf);
        self->arcTolerance5a8 = nanf;
    } else {
        self->arcTolerance5a8 = (float)st.range(0, 30) / 100.0f;
    }
    self->slotData = binding;
    int32_t chanIdx = (int32_t)st.range(0, 15);
    binding[0].i = chanIdx;
    binding[1].i = (int32_t)st.range(0, 1);
    self->animChannel[chanIdx] = (float)st.range(0, 100) / 100.0f;

    def->rangeScale_e0 = 1.0f;
    def->fStat1fc = (float)st.range(50, 150) / 100.0f;
    def->angleOffset = (float)st.range(0, 628) / 100.0f;
    def->aimParam1bc = (float)st.range(0, 628) / 100.0f;
    def->arcMin1c8 = 0.0f;
    def->arcMax1d0 = (float)st.range(50, 314) / 100.0f;
    def->losDistFactor20c = (uint32_t)st.range(0, 0x41f00000); // bits of 15.0f-ish float
    def->losAngleFactor210 = (uint32_t)st.range(0, 0x41f00000);
    def->projType228 = (int8_t)st.range(0, 0x71);
    uint8_t *pProjRec = (uint8_t *)PROJ_ARCHETYPES + (int)def->projType228 * 0x9c;
    *(float *)(pProjRec + 0x2c) = 10.0f;   // 0x005acc9c speed
    *(float *)(pProjRec + 0x30) = 0.5f;    // 0x005acca0 min flight time

    ((CFloatstoneDeposit *)dep)->pos[0] = (float)st.range(0, 100);
    ((CFloatstoneDeposit *)dep)->pos[1] = (float)st.range(0, 100);
    ((CFloatstoneDeposit *)dep)->pos[2] = (float)st.range(0, 100);

    st.ret(st.call<WeaponTargetingFn>(self));
}

typedef float(__attribute__((thiscall)) *PredictFuturePosFn)(CFortress *, float *, float);
// 0x00442930 CFortress_PredictFuturePositionAndHeading (thiscall, RET 8, I115 s146
// P100g). flags bit 0x200 set half the cases (pass-through vs motion prediction); the
// f42c/f250, f430/f244 and lead*|f430| gates get near-equal operands so the SMOOTHED
// pick runs about as often as the fallback, and f244/f430 magnitudes straddle the
// 0.001 rad/s straight-vs-circular split. outPos[0..2] and the returned heading are
// both compared (harness diffs every st.buf after the call).
RE_SELFTEST(0x00442930, "CFortress_PredictFuturePositionAndHeading", 300)
{
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));

    if (st.range(0, 1) == 0)
        fort->flags = (uint32_t)((int32_t)fort->flags & ~0x200);
    else
        fort->flags = (uint32_t)((int32_t)fort->flags | 0x200);

    fort->posX = (float)((int)st.range(0, 10000) - 5000);
    fort->posY = (float)st.range(0, 5000);
    fort->posZ = (float)((int)st.range(0, 10000) - 5000);
    fort->heading = (float)st.range(0, 628) / 100.0f;
    fort->f220 = (float)st.range(0, 628) / 100.0f;
    fort->f244 = (float)((int)st.range(0, 200) - 100) / 100.0f;
    fort->f250 = (float)st.range(0, 400) - 100.0f;
    fort->f42c = fort->f250 + (float)st.range(0, 20) - 10.0f;
    fort->f430 = fort->f244 + (float)((int)st.range(0, 20) - 10) / 100.0f;

    // M143o (review 1126 CHECK row): a quiet NaN in one gate operand. The asm masks
    // are TEST AH,0x1 (00442993/9b0/9cb/9ed/a02/a28/a68/a87) and TEST AH,0x41
    // (004429d8/a15/a43/a9c) - both also TRUE when unordered, so the branch the old
    // ordered C took must flip. The row's repro names f244 = NaN; that arm cannot be
    // armed: the tail always normalises heading = f244*lead + heading through
    // FastMath_NormalizeAngleRadians 0x004adac0, whose 0x0052840a fmod loop does NOT
    // terminate on a non-finite angle (same hazard noted at st_component.cpp:294), so
    // BOTH sides would spin. The same compares go unordered via f430 instead.
    switch (st.range(0, 7)) {
    case 1: { uint32_t nb = 0x7fc00000u; float n; memcpy(&n, &nb, 4); fort->f250 = n; } break;
    case 2: { uint32_t nb = 0x7fc00000u; float n; memcpy(&n, &nb, 4); fort->f42c = n; } break;
    case 3: { uint32_t nb = 0x7fc00000u; float n; memcpy(&n, &nb, 4); fort->f430 = n; } break;
    default: break;
    }

    float *outPos = (float *)st.buf(1, 4 * sizeof(float));
    st.fill(outPos, 4 * sizeof(float));
    float leadTime = (float)st.range(0, 50) / 10.0f;

    st.ret(st.call<PredictFuturePosFn>(fort, outPos, leadTime));
}

typedef void(__attribute__((thiscall)) *AcquireAutoTargetFn)(CFortressComponent *);
// 0x00442bf0 CFortressComponent_AcquireAutoTarget (thiscall, RET 0, I115 s146 P100g).
// BRANCHES REACHED: i180==0 clear; i190 DEC; the mode-8 block up to its keep-current
// return; the fall-through clear of resourceTarget18c; the keep-current return; and
// the targetFortCount1d38==0 clear. NOT reachable in the harness: the deposit pick
// and the whole fortress/component scan, because every entry into them goes through
// FastMath_RandomMod 0x004adab0, and the ORIGINAL 0x004adab0 (no hooks in this
// harness) hangs it via the MSVC per-thread-data locator (st_fastmath.cpp:70,
// st_projectile.cpp:335) - case 1 of the first version died exactly that way.
// targetFortCount1d38 is pinned 0 for that reason; the scan code was checked against
// the Ghidra C of 0x00442bf0 THIS session instead. i180 covers 0 / 8 / 1..7, i190 the
// DEC path and 0, autoAimClearLoS1a0 (keep-current +0x1a0) both values; when the
// mode-8 block is entered with a non-zero deposit count AND arcGroundFlag225, the
// resourceTarget18c/keep pair is forced to take its keep-return before RandomMod.
RE_SELFTEST(0x00442bf0, "CFortressComponent_AcquireAutoTarget", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    CFortress *enemyFort = (CFortress *)st.buf(2, sizeof(CFortress));
    CFortressComponent *enemyComp = (CFortressComponent *)st.buf(3, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(4, sizeof(CComponentDef));
    CFortressComponent **compPtrs =
        (CFortressComponent **)st.buf(5, 8 * sizeof(CFortressComponent *));
    st.fill(self, sizeof(CFortressComponent));
    st.fill(fort, sizeof(CFortress));
    st.fill(enemyFort, sizeof(CFortress));
    st.fill(enemyComp, sizeof(CFortressComponent));
    st.fill(def, sizeof(CComponentDef));

    // Q51/M135c: CRT MT/PTD startup + per-side PTD reset in selftest.cpp makes
    // FastMath_RandomMod (0x004adab0 -> Crt_Rand 0x005283a0 -> _getptd 0x0052bdf0)
    // live and 100% deterministic across sides, so both the mode-8 resource pick
    // (00442c70) and the enemy fortress/component walk (00442cc4..00442df5) are armed.
    for (int i = 0; i < 8; i++)
        compPtrs[i] = (i < 4) ? enemyComp : NULL;
    for (int i = 0; i < 8; i++)
        fort->apTargetObjList1_1cb8[i] = (i < 4) ? (void *)(uintptr_t)(0x1111 + i) : NULL;

    self->fortress = fort;
    self->def = def;

    int nModeChoice = (int)st.range(0, 3);
    self->i180 = (nModeChoice == 0) ? 0
             : (nModeChoice == 1) ? 8
             : (int32_t)st.range(1, 7);
    self->i190 = (st.range(0, 5) == 0) ? (int32_t)st.range(1, 10) : 0;   // DEC block
    self->autoAimClearLoS1a0 = (int32_t)st.range(0, 1);
    self->resourceTarget18c = (st.range(0, 1) == 0)
        ? (CFloatstoneDeposit *)fort->apTargetObjList1_1cb8[st.range(0, 3)] : NULL;
    self->autoTarget188 = (st.range(0, 1) == 0) ? enemyComp : NULL;
    self->ownerPlayer = (uint8_t)(0x10u + st.range(0, 3)); // bit 0x10 -> direct team ID in 0x0043caf0 (no global table)

    def->arcGroundFlag225 = (int8_t)st.range(0, 1);
    fort->targetObjCount1d40 = (int32_t)st.range(0, 4);

    // Arm target-list-1 (fort+0x1c38, bound fort+0x1d38) with enemyFort and occasional NULLs
    // so both the initial check (00442ce7), fortress-advance loop (00442d43..00442d94),
    // visibility filter (00442cef/00442d5c), and component loop (00442d96..00442df5) execute.
    for (int i = 0; i < 8; i++)
        *(CFortress **)((uint8_t *)fort + 0x1c38 + i * 4) =
            (i > 0 && st.range(0, 3) == 0) ? NULL : enemyFort;
    fort->targetFortCount1d38 = (int32_t)st.range(0, 4);
    fort->flags2e0 = (uint32_t)(st.range(0, 1) ? 0x80000u : 0u);   // 00442cef / 00442d5c

    enemyFort->componentCount = (int32_t)st.range(0, 4);
    enemyFort->components3d90 = compPtrs;
    enemyFort->flags2e0 = (uint32_t)st.range(0, 3);                // bits 1/2 visibility

    enemyComp->ownerPlayer = (uint8_t)(0x10u + st.range(0, 3));

    st.call<AcquireAutoTargetFn>(self);
}

// ================= I116 chunk 1 (session 147, P101a) =================
// CPtrSet (component.cpp:2296 struct; five members 0x00443230..0x0044332f,
// asm re-read this session, layout V101-confirmed): mirror the 0x0c layout -
// the struct is private to component.cpp, not in component.h/containers.h.
// CPtrSet: ONE definition in ../game/shared_structs.h (H2, session 186).


typedef void(__attribute__((thiscall)) *UpdateDamageSmokeState_t)(CFortressComponent *);
// 0x00443170 RET 0: isAuthority(+0x624) gate; smoke bytes +0xcc/+0xcd; the
// dword +0x150 gate skips the def->maxHealth28 * {0.5,0.25,0.1} threshold
// chain (nested drops to level 1..3); net send needs the global 0x00574644,
// pinned to 0 below so neither side calls 0x004028f0 with the random
// fortress/netProxy (equal faults would make the case vacuous).
RE_SELFTEST(0x00443170, "CFortressComponent_UpdateDamageSmokeState", 300)
{
    g_NetSession_574644 = 0;                 // offline path (004431fc JZ)
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));

    self->def = def;                            // +0x54c (0044319f)
    def->maxHealth28 = (float)st.range(100, 1000);
    self->isAuthority = (int32_t)st.range(0, 1);            // +0x624
    *(int32_t *)((uint8_t *)self + 0x150) = (st.range(0, 3) == 0) ? 1 : 0;

    float frac = (float)st.range(0, 120) / 100.0f;
    self->curHealth550 = def->maxHealth28 * frac;           // +0x550
    *(int8_t *)((uint8_t *)self + 0xcc) = (int8_t)st.range(0, 3);  // smoke level
    *(int8_t *)((uint8_t *)self + 0xcd) = (int8_t)st.range(0, 3);  // previous level

    st.call<UpdateDamageSmokeState_t>(self);
}

typedef void(__attribute__((thiscall)) *PtrSet_AddUnique_t)(CPtrSet *, void *);
// 0x004432c0 RET 4: scan + append; count may exceed capacity (the original
// writes items[count] regardless, V101 QUIRK) - the items buffer is sized for
// the worst case so neither side faults.
RE_SELFTEST(0x004432c0, "CPtrSet_AddUnique", 300)
{
    CPtrSet *self = (CPtrSet *)st.buf(0, sizeof(CPtrSet));
    st.fill(self, sizeof(CPtrSet));
    void **items = (void **)st.buf(1, 32 * sizeof(void *));
    st.fill(items, 32 * sizeof(void *));

    int cap = (int)st.range(4, 20);
    int count = (int)st.range(0, cap + 2);
    self->capacity = cap;
    self->count = count;
    self->items = items;

    void *item = (st.range(0, 1) && count > 0)
        ? items[st.range(0, count - 1)]
        : (void *)(uintptr_t)st.rand();

    st.call<PtrSet_AddUnique_t>(self, item);
}

typedef int(__attribute__((thiscall)) *PtrSet_Contains_t)(CPtrSet *, void *);
// 0x00443300 RET 4, result 0/1 in EAX.
RE_SELFTEST(0x00443300, "CPtrSet_Contains", 300)
{
    CPtrSet *self = (CPtrSet *)st.buf(0, sizeof(CPtrSet));
    st.fill(self, sizeof(CPtrSet));
    void **items = (void **)st.buf(1, 32 * sizeof(void *));
    st.fill(items, 32 * sizeof(void *));

    int count = (int)st.range(0, 20);
    self->capacity = 20;
    self->count = count;
    self->items = items;

    void *item = (st.range(0, 1) && count > 0)
        ? items[st.range(0, count - 1)]
        : (void *)(uintptr_t)st.rand();

    st.ret(st.call<PtrSet_Contains_t>(self, item));
}

// ================= I116 chunk 2 (session 148, P101b/P101c/P101d) ============
// 0x00443340 CPowerGridManager_Destroy and 0x004433c0_BuildConnectedGroups are
// NOT self-testable: they allocate/free through the CRT heap (Mem_Alloc/Mem_
// Free 0x00523420/0x00523220), which the self-test process does not initialise
// (same reason as the CPtrSet heap members above). Their asm was read IN FULL.

typedef void(__attribute__((thiscall)) *GridFloodFill_t)(PowerGridManager *, CPtrSet *, CFortressComponent *);
// 0x00443580 RET 8 (P101b): add pComp to the group unless already present
// (group membership IS the visited marker), store comp->powerGroup548 (+0x548),
// then recurse over conduits544 (+0x544: count +0x04 / list +0x08). Capacity is
// kept above every possible insert so neither side runs off the items buffer.
RE_SELFTEST(0x00443580, "CPowerGridManager_FloodFillGroupDFS", 300)
{
    PowerGridManager *mgr = (PowerGridManager *)st.buf(0, sizeof(PowerGridManager));
    st.fill(mgr, sizeof(PowerGridManager));

    const int NUM_COMPS = 4;
    CFortressComponent *comps = (CFortressComponent *)st.buf(1, NUM_COMPS * sizeof(CFortressComponent));
    st.fill(comps, NUM_COMPS * sizeof(CFortressComponent));

    CComponentConduits *adjSets = (CComponentConduits *)st.buf(2, NUM_COMPS * sizeof(CComponentConduits));
    st.fill(adjSets, NUM_COMPS * sizeof(CComponentConduits));

    CFortressComponent **adjItems = (CFortressComponent **)st.buf(3, NUM_COMPS * 4 * sizeof(void *));
    st.fill(adjItems, NUM_COMPS * 4 * sizeof(void *));

    CPtrSet *pGroup = (CPtrSet *)st.buf(4, sizeof(CPtrSet));
    st.fill(pGroup, sizeof(CPtrSet));
    const int MAX_GROUP_ITEMS = 32;                   // 4 initial + at most 4 inserts
    void **groupItems = (void **)st.buf(5, MAX_GROUP_ITEMS * sizeof(void *));
    st.fill(groupItems, MAX_GROUP_ITEMS * sizeof(void *));
    pGroup->capacity = MAX_GROUP_ITEMS;
    pGroup->items = groupItems;
    pGroup->count = (int32_t)st.range(0, 4);
    for (int i = 0; i < pGroup->count; ++i)
        groupItems[i] = &comps[st.range(0, NUM_COMPS - 1)];

    for (int i = 0; i < NUM_COMPS; ++i) {
        comps[i].powerGroup548 = NULL;
        comps[i].conduits544 = &adjSets[i];
        adjSets[i].list = &adjItems[i * 4];
        int nAdj = (int)st.range(0, 4);
        adjSets[i].count = nAdj;
        for (int j = 0; j < nAdj; ++j)
            adjItems[i * 4 + j] = &comps[st.range(0, NUM_COMPS - 1)];
    }

    CFortressComponent *pComp = &comps[st.range(0, NUM_COMPS - 1)];
    st.call<GridFloodFill_t>(mgr, pGroup, pComp);
}

typedef void(__attribute__((thiscall)) *DistributePower_t)(PowerGridManager *);
// 0x00443610 RET 0 (P101c, asm read IN FULL this session): per group, accumulate
// the four per-group sums, top up from the batteries on a deficit, then allocate
// primary/secondary energy - straight through when power >= primary demand, else
// a quarter share plus priority classes 10..0. i150/i43c and fortress flags1d7c
// bit 0x20 pick the generation path; powerPriority5c0 (0..10) picks the class.
RE_SELFTEST(0x00443610, "CPowerGridManager_DistributePowerAndEnergy", 200)
{
    PowerGridManager *mgr = (PowerGridManager *)st.buf(0, sizeof(PowerGridManager));
    st.fill(mgr, sizeof(PowerGridManager));

    int nGroups = (int)st.range(1, 2);
    mgr->groupCount04 = nGroups;

    float *groupFloats = (float *)st.buf(1, nGroups * 4 * sizeof(float));
    st.fill(groupFloats, nGroups * 4 * sizeof(float));
    mgr->sumPowerGen0c     = groupFloats;
    mgr->sumMaxBattery10   = groupFloats + nGroups;
    mgr->sumMaxPriDemand14 = groupFloats + nGroups * 2;
    mgr->sumMaxSecDemand18 = groupFloats + nGroups * 3;

    CPtrSet **groupPtrs = (CPtrSet **)st.buf(2, nGroups * sizeof(CPtrSet *));
    mgr->groups08 = (void **)groupPtrs;

    CPtrSet *groups = (CPtrSet *)st.buf(3, nGroups * sizeof(CPtrSet));
    st.fill(groups, nGroups * sizeof(CPtrSet));

    int maxComps = nGroups * 2;
    CFortressComponent **compPtrs = (CFortressComponent **)st.buf(4, maxComps * sizeof(CFortressComponent *));
    CFortressComponent *comps = (CFortressComponent *)st.buf(5, maxComps * sizeof(CFortressComponent));
    st.fill(comps, maxComps * sizeof(CFortressComponent));

    uint8_t *fortressBuf = (uint8_t *)st.buf(6, 0x1e00);     // flags1d7c at +0x1d7c
    st.fill(fortressBuf, 0x1e00);

    int compIdx = 0;
    for (int g = 0; g < nGroups; ++g) {
        groupPtrs[g] = &groups[g];
        int count = (int)st.range(0, 2);
        groups[g].count = count;
        groups[g].items = (void **)&compPtrs[compIdx];

        for (int c = 0; c < count; ++c) {
            CFortressComponent *comp = &comps[compIdx];
            compPtrs[compIdx] = comp;

            comp->fortress = (CFortress *)fortressBuf;
            comp->conduits544 = NULL;
            comp->powerGroup548 = NULL;

            comp->i150 = (int32_t)st.range(0, 1);
            comp->i43c = (int32_t)st.range(0, 1);
            comp->powerPriority5c0 = (int32_t)st.range(0, 10);

            comp->powerGen56c = (float)st.range(0, 100);
            comp->bonusPower528 = (float)st.range(0, 50);
            comp->energy = (float)st.range(0, 100);
            comp->maxBatteryDrain570 = (float)st.range(0, 100);
            comp->primaryAlloc560 = (float)st.range(0, 50);
            comp->secondaryAlloc568 = (float)st.range(0, 50);
            comp->primaryRate55c = (float)st.range(0, 100);
            comp->secondaryRate564 = (float)st.range(0, 100);

            ++compIdx;
        }
    }

    st.call<DistributePower_t>(mgr);
}

typedef void(__attribute__((thiscall)) *RegisterScalableStat_t)(
    CDamageStatScaler *, float, float, float *, float *);
// 0x00443c30 RET 0x10 (P101d): *pStat = healthy; *pInvStat = 1/healthy (0 when
// healthy == 0); when healthy != damaged and count < 19 register the pair with
// invSpan = 1/|healthy - damaged|.
RE_SELFTEST(0x00443c30, "CDamageStatScaler_RegisterScalableStat", 400)
{
    CDamageStatScaler *self = (CDamageStatScaler *)st.buf(0, sizeof(CDamageStatScaler));
    st.fill(self, sizeof(CDamageStatScaler));
    self->m_nStatCount = (int32_t)st.range(0, 20);

    float *pStat = (float *)st.buf(1, sizeof(float));
    st.fill(pStat, sizeof(float));

    float *pInvStat = (st.range(0, 3) == 0) ? NULL : (float *)st.buf(2, sizeof(float));
    if (pInvStat)
        st.fill(pInvStat, sizeof(float));

    float fHealthyVal = (float)st.range(0, 50);
    if (st.range(0, 3) == 0)
        fHealthyVal = 0.0f;
    // M144-1 (AI Studio x87_compare_nan_polarity): NaN arms for the two
    // TEST AH,0x40 masks (00443c48..53 and 00443c6d..76) - C3 covers unordered,
    // so NaN must take the *pInvStat=0 arm and skip registration.
    if (st.range(0, 5) == 0)
    {
        uint32_t b = 0x7fc00000u;
        float n;
        memcpy(&n, &b, 4);
        fHealthyVal = n;
    }
    float fDamagedVal = (float)st.range(0, 50);
    if (st.range(0, 3) == 0)
        fDamagedVal = fHealthyVal;
    if (st.range(0, 5) == 1)
    {
        uint32_t b = 0x7fc00000u;
        float n;
        memcpy(&n, &b, 4);
        fDamagedVal = n;
    }

    st.call<RegisterScalableStat_t>(self, fHealthyVal, fDamagedVal, pStat, pInvStat);
}

typedef void(__attribute__((thiscall)) *UpdateStatsForHealth_t)(CDamageStatScaler *, float);
// 0x00443ce0 RET 4 (asm checked; volatile float stores match x87 32-bit FST/FSTP
// boundaries): drive the sum of the per-stat ratios towards
// nStatCount * (m_fInvMaxHealth * health), then rewrite every target stat and
// (only when it ORDERED-changed) its 1/value partner.
// NOTE: 0x0053bf1c = 1e-4f (delta tolerance) and 0x0053bf20 = 500.0f (min-search
// init). Whenever dCurrentTotal > dTargetTotal + 1e-4f, 0x00443d8f enters the
// reduction branch and calls FastMath_RandomMod(100) (0x004adab0 -> Crt_Rand
// 0x005283a0 -> CRT _getptd 0x0052bdf0, which hangs the selftest harness).
// This test pins dCurrentTotal - dTargetTotal <= 1e-4f (covering count==0, the
// sub-1e-4 tolerance exit at 0x00443d7e, the deterministic healing loop at
// 0x00443e2e..0x00443ebb including 1.0f clamping and multi-pass iteration,
// and target/reciprocal writeback); the reduction branch 0x00443d8f..0x00443e2d
// is verified against asm (including the >= fDelta branch at 0x00443df0).
RE_SELFTEST(0x00443ce0, "CDamageStatScaler_UpdateStatsForHealth", 400)
{
    CDamageStatScaler *self = (CDamageStatScaler *)st.buf(0, sizeof(CDamageStatScaler));
    st.fill(self, sizeof(CDamageStatScaler));

    float *targetStats = (float *)st.buf(1, 20 * sizeof(float));
    float *targetInvStats = (float *)st.buf(2, 20 * sizeof(float));
    st.fill(targetStats, 20 * sizeof(float));
    st.fill(targetInvStats, 20 * sizeof(float));

    // 0: count==0, 1..2: heal, 3: sub-1e-4 excess,
    // 4 (M135l, session 513): the DOWN path (dCurrentTotal > dTargetTotal):
    //   ratios ~0.80..1.00 (and zero/low ratios half the time), health low, so
    //   delta = curTotal - count*healthRatio is usually > eps. Constants read
    //   this session (Ghidra read_memory 0x0053bf1c, 8 bytes): 0x0053bf1c =
    //   0x38d1b717 (~1e-4 gate), 0x0053bf20 = 0x43fa0000 (500.0f min seed).
    //   The loop's FastMath_RandomMod (asm 00443d94/00443f42 CALL 0x004adab0 ->
    //   Ghidra: CALL 0x005283a0 Crt_Rand, IDIV) is deterministic per side since
    //   f44a2659 restored the CRT PTD before every side, so both sides see the
    //   same pick sequence (the old "hangs the selftest child" cap of
    //   RE_NOTES:8541 is outdated).
    int32_t mode = (int32_t)st.range(0, 4);
    int32_t count = (mode == 0) ? 0
                  : (mode == 3 ? 1 : (mode == 4 ? (int32_t)st.range(2, 6)
                                                : (int32_t)st.range(1, 6)));
    self->m_nStatCount = count;
    self->m_fInvMaxHealth = 1.0f / 100.0f;

    float curTotal = 0.0f;
    for (int32_t i = 0; i < count; ++i) {
        float h = (float)st.range(50, 100);
        float d = (float)st.range(5, 45);
        float damaged;
        if (st.range(0, 1)) {
            self->m_afHealthyVals[i] = h;
            self->m_afDamagedVals[i] = damaged = d;
        } else {
            self->m_afHealthyVals[i] = d;
            self->m_afDamagedVals[i] = damaged = h;
        }
        float invSpan = 1.0f / (h - d);
        self->m_afInvSpanVals[i] = invSpan;
        if (mode == 3) {
            targetStats[i] = 0.5f * (h + d);
        } else if (mode == 4) {
            // half zero ratios (exact 0.0 -> the 00443dc4 min-scan skip and the
            // 00443f55 pick wrap-scan entry), half 0.70..1.00 for the DOWN gate
            float frac = (st.range(0, 2) == 0) ? 0.0f
                                               : (float)st.range(70, 100) * 0.01f;
            float sign = (self->m_afHealthyVals[i] >= damaged) ? 1.0f : -1.0f;
            targetStats[i] = damaged + sign * frac * (h - d);
        } else {
            float frac = (float)st.range(0, 90) * 0.01f;
            float sign = (self->m_afHealthyVals[i] >= damaged) ? 1.0f : -1.0f;
            targetStats[i] = damaged + sign * frac * (h - d);
        }
        curTotal += fabsf(targetStats[i] - damaged) * invSpan;
        self->m_apTargetStatPtrs[i] = &targetStats[i];
        if (st.range(0, 3) == 0) {
            self->m_apTargetInvStatPtrs[i] = NULL;
        } else {
            self->m_apTargetInvStatPtrs[i] = &targetInvStats[i];
            targetInvStats[i] = (targetStats[i] != 0.0f) ? (1.0f / targetStats[i]) : 0.0f;
        }
    }

    float fCurrentHealth;
    if (mode == 0) {
        fCurrentHealth = (float)st.range(0, 150);
    } else if (mode == 3) {
        fCurrentHealth = 49.995f;  // ratio = 0.5 vs target 0.49995 -> delta 5e-5 < 1e-4
    } else if (mode == 4) {
        fCurrentHealth = (float)st.range(0, 30);  // rH <= 0.30 < sum ratio / n -> DOWN
    } else {
        // Ensure targetRatio >= avg(curRatio) so dTargetTotal >= dCurrentTotal (no FastMath_RandomMod)
        float avgRatio = curTotal / (float)count;
        float healFloor = avgRatio * 100.0f + (float)st.range(0, 15);
        fCurrentHealth = (healFloor < 100.0f) ? healFloor + 1.0f : (float)st.range(100, 130);
    }
    st.call<UpdateStatsForHealth_t>(self, fCurrentHealth);
}

typedef void(__attribute__((thiscall)) *OnCompDestroyed_t)(CAttackTarget *, CFortressComponent *);
// 0x004441f0 RET 4 (I116 s149): a type-1 target whose obj == pComp downgrades to
// type 2, pos = pComp->localPos (dword copy) and obj = pComp->fortress.
RE_SELFTEST(0x004441f0, "CAttackTarget_OnComponentDestroyed", 300)
{
    CAttackTarget *self = (CAttackTarget *)st.buf(0, sizeof(CAttackTarget));
    st.fill(self, sizeof(CAttackTarget));
    CFortressComponent *comp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));

    if (st.range(0, 1)) {
        self->type = 1;
        self->obj = comp;
    }
    st.call<OnCompDestroyed_t>(self, comp);
}

typedef void(__attribute__((thiscall)) *OnFortDestroyed_t)(CAttackTarget *, CFortress *);
// 0x00444230 RET 4 (body re-derived from asm s149): a type-2 target whose
// obj == pFort downgrades to type 3 and rotates its fortress-local pos by
// pFort->heading into world space (x = z*cos + x*sin + posX with the SECOND
// cos unrounded for the z term, y = posY + local y, z = z*cos - x*sin + posZ
// with both 32-bit copies).
RE_SELFTEST(0x00444230, "CAttackTarget_OnFortressDestroyed", 300)
{
    CAttackTarget *self = (CAttackTarget *)st.buf(0, sizeof(CAttackTarget));
    st.fill(self, sizeof(CAttackTarget));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));

    if (st.range(0, 1)) {
        self->type = 2;
        self->obj = fort;
    }
    st.call<OnFortDestroyed_t>(self, fort);
}

typedef void(__attribute__((thiscall)) *OnEntDestroyed_t)(CAttackTarget *, CProjectileOrEffect *);
// 0x00444300 RET 4 (I116 s149): a type-4 target whose obj == pEnt downgrades to
// type 3 and copies pEnt->pos (3 dwords at +0x16c).
RE_SELFTEST(0x00444300, "CAttackTarget_OnEntityDestroyed", 300)
{
    CAttackTarget *self = (CAttackTarget *)st.buf(0, sizeof(CAttackTarget));
    st.fill(self, sizeof(CAttackTarget));
    CProjectileOrEffect *ent = (CProjectileOrEffect *)st.buf(1, sizeof(CProjectileOrEffect));
    st.fill(ent, sizeof(CProjectileOrEffect));

    if (st.range(0, 1)) {
        self->type = 4;
        self->obj = ent;
    }
    st.call<OnEntDestroyed_t>(self, ent);
}

typedef long double(__attribute__((thiscall)) *GetEffMaxRange_t)(CFortressComponent *);
// 0x004443d0 RET 0 (I116 s149): maxRange5b8 * 1.2f when fortress flags2e0 bit
// 0x100000 is set, else maxRange5b8 (x87 80-bit ST0).
RE_SELFTEST(0x004443d0, "CFortressComponent_GetEffectiveMaxRange", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));

    self->fortress = fort;
    st.ret_ld(st.call<GetEffMaxRange_t>(self));
}

typedef void(__attribute__((thiscall)) *NotifyCompDestroyed_t)(CFortressComponent *, CFortressComponent *);
// 0x00444dd0 RET 4 (I116 s150): remove every pComp entry from targetQueue[8]
// (+0x160, shift-down + clear slot 7, RE-TEST the same index after a removal);
// downgrade target(+0x410)/altTarget424(+0x424) type 1 -> 2 with pComp localPos
// and obj = pComp->fortress; clear autoTarget188(+0x188)+i190(+0x190) on match.
RE_SELFTEST(0x00444dd0, "CFortressComponent_NotifyComponentDestroyed", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortressComponent *pComp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    st.fill(pComp, sizeof(CFortressComponent));

    // queue: ~1/3 slots are pComp (duplicate matches test the re-test loop)
    for (int i = 0; i < 8; i++) {
        self->targetQueue[i] = (st.range(0, 2) == 0)
            ? pComp
            : (st.range(0, 1) ? (CFortressComponent *)(uintptr_t)st.rand() : NULL);
    }
    // fire/secondary targets: 50% force a type-1 match on pComp
    if (st.range(0, 1)) { self->target.type = 1; self->target.obj = pComp; }
    if (st.range(0, 1)) { self->altTarget424.type = 1; self->altTarget424.obj = pComp; }
    // auto-acquired target: 50% force a match (+0x190 random alongside)
    if (st.range(0, 1)) self->autoTarget188 = pComp;

    st.call<NotifyCompDestroyed_t>(self, pComp);
}

typedef void(__attribute__((thiscall)) *NotifyFortDestroyed_t)(CFortressComponent *, CFortress *);
// 0x00444eb0 RET 4 (I116 s150): type-2 targets naming pFort downgrade to type 3,
// local pos rotated by fort heading (00444230-style x87 chain, verified s149);
// ownerFortress(+0x3f4) and the four attacker pointers at +0x400 clear on match.
RE_SELFTEST(0x00444eb0, "CFortressComponent_NotifyFortressDestroyed", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *pFort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(pFort, sizeof(CFortress));

    // heading in a sane radians range so FastMath_Cos sees the same range both sides
    pFort->heading = ((float)st.range(0, 628) - 314.0f) / 100.0f;

    if (st.range(0, 1)) { self->target.type = 2; self->target.obj = pFort; }
    if (st.range(0, 1)) { self->altTarget424.type = 2; self->altTarget424.obj = pFort; }
    if (st.range(0, 1)) self->ownerFortress = pFort;
    // attacker pointers +0x400..+0x40c (unnamed in component.h): 1/3 match
    CFortress **ppAttackers = (CFortress **)((uint8_t *)self + 0x400);
    for (int i = 0; i < 4; i++)
        if (st.range(0, 2) == 0) ppAttackers[i] = pFort;

    st.call<NotifyFortDestroyed_t>(self, pFort);
}

typedef void(__attribute__((thiscall)) *NotifyEntDestroyed_t)(CFortressComponent *, CProjectileOrEffect *);
// 0x00445090 RET 4 (I116 s150): type-4 targets naming pEnt downgrade to type 3,
// copying pEnt->pos (+0x16c, the CProjectileOrEffect world position).
RE_SELFTEST(0x00445090, "CFortressComponent_NotifyEntityDestroyed", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CProjectileOrEffect *pEnt = (CProjectileOrEffect *)st.buf(1, sizeof(CProjectileOrEffect));
    st.fill(pEnt, sizeof(CProjectileOrEffect));

    if (st.range(0, 1)) { self->target.type = 4; self->target.obj = pEnt; }
    if (st.range(0, 1)) { self->altTarget424.type = 4; self->altTarget424.obj = pEnt; }

    st.call<NotifyEntDestroyed_t>(self, pEnt);
}

// ---------------------------------------------------------------------------
// T15 chunk 1 (session 152): weapon shot/reload + behaviour channels.
// ---------------------------------------------------------------------------

typedef void(__attribute__((thiscall)) *ConsumeShot_t)(CFortressComponent *);
// 0x00444340 RET 0 (asm THIS session 152): FLD unk590; FSUB unk58c; __ftol +
// FILD/FSUBR keep the remainder extended (00444344-00444367) -> unk590 = frac.
// def(+0x54c)->energyGate1b4(+0x1b4) FCOMP [0x0053beb4]=0.0f (read GHIDRA this
// session): TEST AH,0x41 JNZ -> <=0 or unordered stores 0 at energy(+0x558),
// else energy -= shotEnergy(+0x598) extended. obj_144(+0x144) != 0: CALL
// 0x00482290 (CUiTreeNode_TriggerAlertFlash, walks the node chain via +0x10,
// Ghidra decompile this session) then byte[node+0x1c] = 1. The walk is stopped
// at the first node (+0x10 = 0); 60% of cases keep obj_144 = 0 (no UI branch).
RE_SELFTEST(0x00444340, "CFortressComponent_ConsumeWeaponShotEnergyAndReload", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    self->def = def;                                  // deref'd at 0044435b/0044436f
    if (st.range(0, 4)) {                             // 80%: flash the UI node
        uint8_t *node = (uint8_t *)st.buf(2, 0x20);
        st.fill(node, 0x20);
        *(uint32_t *)(node + 0x10) = 0;               // end the 00482290 walk
        self->obj_144 = node;
    } else {
        self->obj_144 = 0;
    }
    st.call<ConsumeShot_t>(self);
}

typedef void(__attribute__((thiscall)) *TickRamp_t)(CFortressComponent *);
// 0x0044dd10 RET 0 (asm THIS session 152): slotData(+0x1d4, deref without a guard)
// [0].i = channel index into animChannel[0x10] at +0xdc (0044dd1b FADD), += [2].f;
// 0044dd34 FCOMP [0x0053c000]=0.0f and 0044dd48 FCOMP [slot+0xc]: JNZ 0044dd54
// branches on C3|C0(step) although FNSTSW 0044dd52 re-wrote AH with the val flags;
// dd61 tests AH&1 (C0(val): LT or unordered), dd56-59 (step>0) test AH&0x41.
// Rebuilt NaN handling fixed in this session to match that split.
RE_SELFTEST(0x0044dd10, "CFortressComponent_TickBehavior_LinearChannelRamp", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    BehaviorWord *slot = (BehaviorWord *)st.buf(1, 4 * sizeof(BehaviorWord));
    st.fill(slot, 4 * sizeof(BehaviorWord));
    slot[0].i = (int32_t)st.range(0, 15);   // keep the stride inside animChannel[0x10]
    self->slotData = slot;
    st.call<TickRamp_t>(self);
}

typedef int(__attribute__((thiscall)) *StepAnim_t)(
        CFortressComponent *, float *, int, float, float, float *, uint32_t);
// 0x0044dd80 RET 0x18 (asm THIS session 152): *chan += *vel (0044dd8a-9a; the
// new value also lands in the arg5 stack slot, EDX keeps the vel pointer).
// Boundary flag EDI from FPU TEST AH bits (rebuild corrected for unordered
// this session); vel < 0 OR NaN (0044ddb6) SWAPS the fMin/fMax stack slots
// (0044ddd3-ddf) and re-arms EDI against fMin. arg6 table 0x0044decc (bytes
// read this session ddff/de10/de20/de84/de96): 0 chan=arg4-slot, vel=0;
// 1 chan = new-(arg4-arg3); 2 chan = new - (K + s)*sign with K = [[self+0xd8]
// +0xa] (deref NO guard), s = FCHS-ed vel, sign from C3/C0 vs 0.0, then
// vel = -vel; 3 chan = new - 2*vel, vel = -vel; 4 chan = arg3-slot; mode > 4
// nothing. Tail: store chan dword to animChannel[arg2], RET 1 when
// TEST AH,0x40 = C3(vel vs 0.0) i.e. vel == 0 or NaN.
RE_SELFTEST(0x0044dd80, "CFortressComponent_StepAnimChannel", 500)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    float *chan = (float *)st.buf(1, 4);
    float *vel = (float *)st.buf(2, 4);
    uint8_t *model = (uint8_t *)st.buf(3, 0x10);   // scale float read at +0x0a (0044de6b)
    st.fill(chan, 4);
    st.fill(vel, 4);
    st.fill(model, 0x10);
    self->model = model;                          // 0044de65 MOV EAX,[ECX+0xd8]
    BehaviorWord mn, mx;
    mn.u = st.rand();
    mx.u = st.rand();
    uint32_t mode = (st.range(0, 5) == 5) ? st.rand() : st.rand() & 3;
    int idx = (int)st.range(0, 15);               // animChannel[0x10] store at tail
    int arm = (int)st.range(0, 5);
    // M144-1: inputs land in buffer 4 so a FAIL dump prints them (as the
    // ClampTargetPoint body above does).
    uint32_t *logb = (uint32_t *)st.buf(4, 48);
    // M144-1 (AI Studio selftest-gap row + the fix at 0044ddc5): explicit arms for
    // mode 4 (0044de96), *vel == 0.0f exactly (the C3 masks at 0044de33/0044deab),
    // the exact-equal swap gate (newVal == fMin: TEST AH,0x41 JZ clears EDI only for
    // a STRICTLY greater) and a NaN *vel (swap gate C0 at 0044ddb6 + EDI at ddc5).
    logb[0] = (uint32_t)arm;
    switch (arm) {
    case 0: break;                               // keep the random inputs
    case 1: {                                    // M145-6: make caseD_4 (0044de96) RUN.
        // Gate 1 (0044dd92 FCOMP the arg4-slot) sets EDI=1 only when new >= fMax and the
        // compare is ordered; the vel<0/NaN gate (0044ddb6) re-arms EDI against the
        // arg3-slot (0044ddbf) and swaps the arg3/arg4 slots (0044ddd3-ddf) before the
        // switch (0044dde5/0044ddf2 skip it when EDI=0 or mode > 4). The old arm only
        // pinned mode = 4, so caseD_4 ran in a luck-dependent part of the random floats.
        mn.f = 1.0f; mx.f = 2.0f; mode = 4;
        if (st.range(0, 1)) { vel[0] = 5.0f;  chan[0] = 0.0f;  } // new=5>=fMax: no swap
        else                { vel[0] = -5.0f; chan[0] = 10.0f; } // new=5>=fMin: swap path
        break;
    }
    case 2:                                      // return-1 path with vel exactly 0
        vel[0] = 0.0f;                           // 0044deab FCOMP 0.0 -> C3=1 -> RET 1
        mode = st.rand() & 3;
        break;
    case 3:                                      // newVal == fMin exactly, vel < 0
        mn.f = 2.0f; mx.f = 8.0f;
        vel[0] = -1.0f;
        chan[0] = mn.f - vel[0];                 // new = 2.0 == fMin (exact)
        mode = st.rand() & 3;
        break;
    case 4: {                                    // NaN *vel through swap + handler
        uint32_t b = 0x7fc00000u;
        memcpy(vel, &b, 4);
        mn.f = (float)((int32_t)st.range(0, 55) - 5);   // M145-6: Q10 signed-safe form
        mx.f = mn.f + (float)st.range(1, 50);
        mode = st.rand() & 3;
        break;
    }
    case 5: {                                    // M145-6: caseD_2 (0044de20) with vel 0:
        // 0044de22 FCOM 0.0 -> C0=0 so the FCHS at 0044de2f is skipped, and 0044de33
        // FCOM 0.0 -> C3=1 takes the JZ-not-taken leg 0044de40 (FSTP + FLD 0.0 sign).
        mn.f = 1.0f; mx.f = 2.0f; vel[0] = 0.0f;
        chan[0] = 5.0f;                          // new=5 >= fMax -> switch entered
        mode = 2;
        break;                                   // vel = -0.0 at 0044de80 -> tail RET 1 too
    }
    }
    logb[1] = mn.u;
    logb[2] = mx.u;
    logb[3] = *reinterpret_cast<const uint32_t *>(vel);
    logb[4] = mode;
    logb[5] = *reinterpret_cast<const uint32_t *>(chan);
    logb[6] = (uint32_t)idx;
    st.ret(st.call<StepAnim_t>(self, chan, idx, mn.f, mx.f, vel, mode));
}

// M143q-3 (review 1126 blind row): the RET value is the 80-bit FSQRT in ST0
// (the rebuild returns long double, M142b); the old typedef returned float, so
// st.ret rounded the result to 24 bits and a store-then-reload (float) vs
// keep-in-ST0 (long double) regression was invisible. As st_camera.cpp:32 /
// st_explore_render.cpp:169: long double + st.ret_ld compares the raw ST0.
typedef long double(__attribute__((thiscall)) *NearTerrain_t)(CFortressComponent *);
// 0x0044ea40 RET (float in ST0, asm THIS session 152): worldX/worldZ from
// FastMath_Cos(0x004ada30, rebuilt+self-tested in explore.cpp) of
// fortress(+0x3f0)->heading(+0x20c) +/- 0.5pi constants, localPos floats at
// self +0x00/+0x08, pos at fortress +0x1fc/+0x200; result stored to float
// slots (E-0xc worldX, E-0x4 worldZ). Terrain list = global 0x005b74c8
// (SDynArray: +0 data, +4 count, +8 elemsize; count 0 when NULL, 0044eae5-f5).
// Loop: entry = *(uint32*)(data + i*size); rec = *entry; obj = [rec+0x30];
// skip when [obj+0x16c] or [obj+0x170] is 0 OR NaN (C3 tests); distSq keeps
// the worldX-obj+0x14 diff EXTENDED times its FST-rounded copy (0044eb61) plus
// the extended square of worldZ-obj+0x1c; C0 test replaces the min (NaN too).
// Min starts at dword 0x5368d4a5 = float(1.0e12) (0044ea53); FSQRT at RET.
// Rebuild corrected this session for those three FPU-flag/rounding points.
RE_SELFTEST(0x0044ea40, "CFortressComponent_GetDistanceToNearestTerrainFeature", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    self->fortress = fort;                          // 0044ea5c derefs +0x20c/+0x1fc/+0x200

    uint32_t *arr = (uint32_t *)st.buf(2, 12);      // SDynArray view of 0x005b74c8
    uint32_t *entries = (uint32_t *)st.buf(3, 4 * 4);
    uint32_t *recs = (uint32_t *)st.buf(4, 4 * 0x34);
    uint32_t *objs = (uint32_t *)st.buf(5, 4 * 0x174);
    arr[0] = (uint32_t)(uintptr_t)entries;
    arr[1] = st.range(0, 4);                        // count 0..4 (loop walks entries[0..n))
    arr[2] = 4;                                     // element stride (dword pointers)
    for (uint32_t i = 0; i < 4; i++) {
        st.fill(recs + i * 0x34 / 4, 0x34);
        st.fill(objs + i * 0x174 / 4, 0x174);
        entries[i] = (uint32_t)(uintptr_t)(recs + i * 0x34 / 4);
        recs[i * 0x34 / 4 + 0x30 / 4] = (uint32_t)(uintptr_t)(objs + i * 0x174 / 4);
    }
    // global list pointer (a null global takes the 0044eafc EDI=0 path)
    *(uint32_t *)0x005b74c8u = (st.range(0, 3) == 0) ? 0u : (uint32_t)(uintptr_t)arr;
    st.ret_ld(st.call<NearTerrain_t>(self));
}

// M145-47 (row r2_x0415a: "st.ret(float) truncates the 80-bit ST0 return"): TRUE of the
// old comparison - armed by comparing the RAW ST0. The hook returns long double since
// M144-56 (component.cpp:36/1474), st.ret_ld is the harness's 80-bit compare (used by
// the 0x004b7920 getter test at st_scriptvm.cpp:1051). The raw 80-bit product arm is the
// case-9 path returning via the shared RET 0x0044e443 (0044e107 JNZ returns ST0 without
// FSTP; fixlog 790 / asm.py grep M144-56) - modes 9 and 20 reach it.
typedef long double(__attribute__((thiscall)) *EvalSensor_t)(CFortressComponent *, uint32_t);
// 0x0044dee0 CFortressComponent_EvaluateSensorInput, RET 0x4 (asm THIS session,
// M140t-1). Head/guard: 0044dee0 SUB ESP,0x14; PUSH ESI/EDI; 0044dee5 MOV EDI,
// [ESP+0x20] (mode); 0044deeb CMP EDI,0x16; 0044def0 JA 0x0044e438 (0044e438 FLD
// dword [0x0053c000] = 0.0f -> RET 4); 0044def6 JMP [EAX*4+0x0044e448]. Jump table
// read via Ghidra read_memory THIS session: 23 entries, case 0x16 (22) -> 0x0044e409:
//   0044e409 FLD dword [ESI+0xE0]   (= animChannel[1]; animChannel at 0xDC per
//        component.h:365 + static_assert 2097; Q0139's "[ESI+0x168]" is wrong)
//   0044e40f FCOMP dword [0x0053c034]  (bytes 48 e1 7a 3f = 0.98f, read_memory)
//   0044e415 MOV dword [ESP+0x20],1; 0044e41d FNSTSW AX; 0044e41f TEST AH,0x1;
//   0044e422 JZ skips the 0-write: res = 0 iff C0 = BELOW-or-UNORDERED (a NaN
//        input also gives 0.0f); tail 0044e42c FILD dword [ESP+0x20]; RET 4.
// The rebuild compared against 0.001f instead (diffemu repro 0044dee0.json:
// animChannel[1] = 0x3f000000 = 0.5f at heap +0xE0, orig ST0 0.0 / new 1.0).
// Modes are pinned to arms that deref no pointer (22, 21 = 0044e3e3 reads
// [ESI+0x5dc] only, 0..8 field reads, >0x16 guard) so both sides stay fault-free.
RE_SELFTEST(0x0044dee0, "CFortressComponent_EvaluateSensorInput", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    static const uint32_t kChan1[] = {  // animChannel[1] bit patterns
        0x00000000u,   // 0.0f: below both constants (same both eras)
        0x3A83126Fu,   // 0.001f: !< 0.001f -> old 1.0, asm 0.0
        0x3F000000u,   // 0.5f: the diffemu repro value
        0x3F7AE147u,   // 1 ulp below 0.98f: asm 0.0
        0x3F7AE148u,   // 0.98f: equal -> C3, C0 clear -> 1.0
        0x3F7AE149u,   // 1 ulp above 0.98f -> 1.0
        0xBF000000u,   // -0.5f -> 0.0
        0x7FC00000u,   // NaN: unordered -> C0=1 -> 0.0 (also fails a plain "< 0.98f")
    };
    union { uint32_t u; float f; } c1;
    c1.u = kChan1[st.range(0, 7)];
    self->animChannel[1] = c1.f;
    uint32_t mode;
    switch (st.range(0, 9)) {  // TMP-BISECT2
        case 9:   mode = 22; break;                       // the fixed case
        case 8:   mode = 21; break;                       // 0044e3e3: [ESI+0x5dc] == 0
        case 7:   mode = (uint32_t)st.range(0, 8); break;
        case 6:   mode = 0x17u + (st.rand() & 7u); break;  // guard -> 0.0f
        case 5:   mode = (uint32_t)st.range(9, 16); break; // M143o gate cases
        case 4:   mode = 17; break;                       // M143o tornado scan gate
        case 3:   mode = 20; break;                       // M143o floatstone < 1.0
        case 2:   mode = (uint32_t)st.range(11, 13); break;
        case 1:   mode = (uint32_t)st.range(5, 6); break;
        default:  mode = (uint32_t)st.range(0, 4); break;
    }

    // M143o (review 1126 CHECK row, "fixtures covering modes 9..20 and NaN float
    // inputs"): the wider modes DEREF def (+0x54c), fortress (+0x3f0) and slotData
    // (+0x1d4) and walk the tornado list 0x005acc08, so those pointers are pinned to
    // real buffers first (the old arm avoided modes 9..20 exactly because of them).
    // Modes 18/19 stay unarmed: 18 ends in FastMath_Atan2 0x004ad920 and
    // FastMath_NormalizeAngleRadians 0x004adac0, whose subtract-until-in-range loop
    // needs a bounded angle (a NaN or a 1e38 st.fill value spins - see the same note
    // at st_component.cpp:294); 19 calls CFortress_GetFloatstonePointValue 0x00435c90
    // (live floatstone table). Their gate at 0044e2bc is armed through mode 17.
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));
    float *slots = (float *)st.buf(3, 4 * sizeof(float));
    uint8_t *nodes = (uint8_t *)st.buf(4, 2 * 0x178);      // STornadoNode x2 (component.cpp:1232)
    st.fill((uint8_t *)def, sizeof(CComponentDef));
    st.fill((uint8_t *)fort, sizeof(CFortress));
    st.fill((uint8_t *)slots, 4 * sizeof(float));
    for (int i = 0; i < 2; i++) {
        *(uint32_t *)(nodes + i * 0x178) = (i == 0) ? (uint32_t)(uintptr_t)(nodes + 0x178) : 0u;
        *(float *)(nodes + i * 0x178 + 0x16c) = (float)st.range(0, 60) + 1.0f;  // m_fWorldX
        *(float *)(nodes + i * 0x178 + 0x174) = (float)st.range(0, 60) + 1.0f;  // m_fWorldZ
    }
    uint8_t *modelBuf = (uint8_t *)st.buf(5, 0x14);        // ModelScale (case 10, 0044e121 FLD [model+0xa])
    st.fill(modelBuf, 0x14);
    self->model = modelBuf;
    self->def = def;
    self->fortress = fort;
    self->slotData = (BehaviorWord *)slots;
    *(uint32_t *)0x005acc08u = (uint32_t)(uintptr_t)nodes;   // g_pObjListB_5acc08
    *(uint8_t *)0x005b8868u = (uint8_t)st.range(0, 1);       // g_bMultiplayerMode_5b8868
    def->voiceCue48 = (uint16_t)((st.range(0, 1) == 0) ? 0x2c : 0);   // 0044df2b/df5b gate
    fort->posX = (float)st.range(0, 100);                   // +0x1fc
    fort->posZ = (float)st.range(0, 100);                   // +0x200
    fort->heading = (float)st.range(0, 628) * 0.01f;
    self->placementAngle = (float)st.range(0, 628) * 0.01f;
    self->energy = (float)((int32_t)st.range(0, 400) - 100) * 0.1f;   // +0x558
    self->unk554 = (float)st.range(0, 300);                            // +0x554
    *(float *)((uint8_t *)def + 0x1b4) =                    // energyGate1b4 (named above)
        (float)((int32_t)st.range(0, 400) - 100) * 0.1f;
    *(float *)((uint8_t *)def + 0x1ac) = (float)st.range(0, 300) * 0.02f;
    fort->floatstone = (float)st.range(0, 300) * 0.02f;     // +0x1d70
    self->animChannel[3] = (float)st.range(0, 200) * 0.01f; // +0xe8
    slots[0] = (float)((int32_t)st.range(0, 200) - 100) * 0.1f;
    slots[1] = (float)((int32_t)st.range(0, 200) - 100) * 0.1f;

    // NaN (0x7fc00000) in one gate operand: the asm masks TEST AH,0x01 (C0: below OR
    // unordered - cases 9/20 floatstone vs 1.0 at 0044df11/0044e06b, case 12 at
    // 0044e172, case 17/18 scan at 0044e2bc) and TEST AH,0x40 (C3: equal OR
    // unordered - case 6 at 0044e02a, case 13 at 0044e1a1) and TEST AH,0x41
    // (cases 15/16 at 0044e1ea/0044e225) all take the OTHER arm than the old
    // ordered C. Never NaN into the fields that feed 0x004adac0 (heading,
    // placementAngle, the node coordinates when mode == 18).
    if (st.range(0, 3) == 1) {
        uint32_t nb = 0x7fc00000u;
        float nf;
        memcpy(&nf, &nb, 4);
        switch (st.range(0, 6)) {
        case 0: self->energy = nf; break;                       // cases 4,5,6,9,15,16
        case 1: *(float *)((uint8_t *)def + 0x1b4) = nf; break;  // cases 9,15,16
        case 2: *(float *)((uint8_t *)def + 0x1ac) = nf; break;  // case 9
        case 3: fort->floatstone = nf; break;                    // cases 9,20
        case 4: slots[0] = nf; break;                            // cases 11,12
        case 5: self->animChannel[3] = nf; break;                // case 13
        default:                                                // case 17 scan gate only
            if (mode == 17) {
                *(float *)(nodes + 0x16c) = nf;
                *(float *)(nodes + 1 * 0x178 + 0x174) = nf;
            }
            break;
        }
    }
    st.ret_ld(st.call<EvalSensor_t>(self, mode));  // M145-47: raw 80-bit ST0 (see :1363)
}

// ================= M136t chunk 1 (session 532): the CPtrSet helpers =================
// Heap fixture recipe from st_vfs.cpp:1189-1238 (chunk 2): blocks come from the 1998
// crt_malloc thunk, Mem_Free of an st.buf address would fault the harness pool, every
// heap address that lands in a compared buffer is st.ret'ed (non-NULL arm) and then
// zeroed in the buffer, and st.ignore covers the CRT heap bookkeeping in .data.
#define ST_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk (st_vfs.cpp:393)

typedef CPtrSet *(__attribute__((thiscall)) *PtrSet_Init_t)(CPtrSet *, int32_t);
// 0x00443230 RET 4 (asm pack, read THIS session): MOV [ESI],arg1 (capacity) / MOV
// [ESI+4],0 (count) / SHL EAX,2 / CALL 0x00523420 (Mem_Alloc) / MOV [ESI+8],EAX /
// MOV EAX,ESI. NO guard on the allocation result (component.cpp:4252-4260 matches).
// Negative capacity -> SHL gives a huge size -> the 1998 malloc fails -> items NULL,
// both sides alike; 0x40000000 -> SHL wraps to 0 -> alloc(0).
RE_SELFTEST(0x00443230, "CPtrSet_Init", 96)
{
    st.ignore(0x0056f920, 0x400);   // CRT heap bookkeeping (every heap body)
    CPtrSet *self = (CPtrSet *)st.buf(0, sizeof(CPtrSet));
    st.fill(self, sizeof(CPtrSet));
    int32_t cap;
    switch (st.range(0, 3)) {
        case 0:  cap = 0; break;                        // alloc(0)
        case 1:  cap = (int32_t)st.range(1, 8); break;   // normal
        case 2:  cap = -(int32_t)st.range(1, 4); break;  // SHL -> huge -> alloc fails
        default: cap = 0x40000000; break;               // SHL wraps to 0
    }
    CPtrSet *r = st.call<PtrSet_Init_t>(self, cap);
    st.ret(r == self);                                  // MOV EAX,ESI 0044324f
    st.ret(self->capacity == cap);                      // 00443237
    st.ret(self->count == 0);                           // 00443239
    st.ret(self->items != 0);                           // alloc result (NULL on the fail arm)
    self->items = 0;                                    // sanitize the fresh heap address
}

typedef CPtrSet *(__attribute__((thiscall)) *PtrSet_Copy_t)(CPtrSet *, const CPtrSet *);
// 0x00443260 RET 4 (asm pack): ESI = stack arg1 (the OTHER set, 00443261), ECX = self.
// MOV [EDI+4],EAX and MOV [EDI],EAX with EAX = other->count -> capacity := count (the
// copy's capacity is the source COUNT, not its capacity); alloc(count<<2) at
// 00443277; loop 0044328b copies exactly `count` dwords and re-reads other->count every
// iteration (JLE guard 00443289 skips the whole loop for count <= 0); MOV EAX,EDI.
// other->items is an st.buf (same address on both sides) so the copied words compare.
RE_SELFTEST(0x00443260, "CPtrSet_CopyConstruct", 96)
{
    st.ignore(0x0056f920, 0x400);
    CPtrSet *self = (CPtrSet *)st.buf(0, sizeof(CPtrSet));
    st.fill(self, sizeof(CPtrSet));
    CPtrSet *other = (CPtrSet *)st.buf(1, sizeof(CPtrSet));
    st.fill(other, sizeof(CPtrSet));
    void **src = (void **)st.buf(2, 16 * sizeof(void *));
    st.fill(src, 16 * sizeof(void *));          // opaque words, never dereferenced

    int32_t n;
    switch (st.range(0, 3)) {
        case 0:  n = 0; break;                          // loop skipped, alloc(0)
        case 1:  n = (int32_t)st.range(1, 8); break;     // normal copy
        case 2:  n = -(int32_t)st.range(1, 4); break;    // alloc fails, loop skipped
        default: n = (int32_t)st.range(9, 16); break;    // full source buffer
    }
    other->count = n;
    other->capacity = (int32_t)st.range(0, 32);   // NOT copied (0044326e uses count)
    other->items = src;

    CPtrSet *r = st.call<PtrSet_Copy_t>(self, other);
    st.ret(r == self);                                  // 0044329f
    st.ret(self->count == n && self->capacity == n);
    st.ret(self->items != 0);
    if (self->items != 0) {
        int32_t m = n > 0 ? n : 0;
        for (int32_t i = 0; i < m; ++i)
            st.ret(self->items[i] == src[i]);
    }
    self->items = 0;                                    // sanitize the fresh heap address
}

typedef CPtrSet *(__attribute__((thiscall)) *PtrSet_ScalarDtor_t)(CPtrSet *, uint32_t);
// 0x004406e0 RET 4 (asm pack): PUSH ESI/MOV ESI,ECX; PUSH [ESI+8]; CALL 0x00523220 (free,
// ALWAYS); MOV AL,[ESP+0xc] = arg1 (RET 4 -> the stack slot after the pushed arg is
// E+0x4); TEST AL,0x1 (only bit 0 of the low byte, 004406f3); bit set -> PUSH ESI, free
// self too; MOV EAX,ESI; RET 4. So the flag never suppresses the items free, it only adds
// the object free (component.cpp:2645-2653 matches). self/items must be heap whenever the
// free touches them (harness-pool rule): self from st.buf only with bit0 clear, items
// always a heap block or NULL.
RE_SELFTEST(0x004406e0, "CPtrSet_ScalarDeletingDestructor", 32)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 1) == 0);
    CPtrSet *self;
    if (heapSelf) {
        self = (CPtrSet *)ST_MALLOC(0xc);
        st.ret(self != 0);
    } else {
        self = (CPtrSet *)st.buf(0, sizeof(CPtrSet));
        st.fill(self, sizeof(CPtrSet));
    }
    void **items = (st.range(0, 2) == 0) ? (void **)0 : (void **)ST_MALLOC(0x10); // freed 004406e7
    st.ret(items != 0);
    if (heapSelf) {
        self->capacity = (int32_t)st.range(0, 40);
        self->count = (int32_t)st.range(0, 40);
    }
    self->items = items;
    uint32_t flags = heapSelf ? (uint32_t)st.range(0, 3)          // bit0 arms the self free
                              : (2u * st.range(0, 1));            // bit0 kept clear
    CPtrSet *r = st.call<PtrSet_ScalarDtor_t>(self, flags);
    if (!heapSelf)
        self->items = 0;           // sanitize the freed heap address (buffer compare)
    st.ret(r == self);
}

// ================= M136t chunk 1: the health/damage helpers =================
// Float arms shared by the health helpers: +0, -0, -1, +1, 100, quiet NaN, the smallest
// denormal and -inf (the FCOMP/AH&1 "below OR unordered" gates need the NaN arm).
static float health_variant(re_st_ctx &st)
{
    static const uint32_t kBits[] = {
        0x00000000u, 0x80000000u, 0xBF800000u, 0x3F800000u,
        0x42C80000u, 0x7FC00000u, 0x00000001u, 0xFF800000u,
    };
    union { uint32_t u; float f; } v;
    v.u = kBits[st.range(0, 7)];
    return v.f;
}

typedef float(__attribute__((thiscall)) *ApplyDamage_t)(CFortressComponent *, float, void *);
// 0x00442e30 RET 8 (asm pack + x87expr THIS session; the tail of the C mirror in
// component.cpp:4037-4086 agrees):
//   * fort(+0x3f0) == ownerFortress(+0x3f4) gates the whole alert/attribution block.
//   * 0x00482290 (CUiTreeNode_TriggerAlertFlash) is called with PUSH EAX/PUSH EDX where
//     only the LOW bytes were loaded (MOV AL/ DL of the two colour bytes 0x00576959 /
//     0x00576958): EAX's upper 3 bytes are the fortress pointer and EDX's are whatever
//     the caller left in EDX (00442e52-60). The rebuild passes clean zero-extended
//     bytes, so that arm can only be armed if the callee ignores the upper bytes; the
//     body keeps obj_144(+0x144) and fort->hud18(+0x18) NULL and does NOT arm it.
//   * 0x0043ca70 DamageAttribution uses only CL (+0x3f9) and EDX (+0x3f8 / fort+0x12c)
//     plus the clock wrapper 0x005bd960/0x005bd964 - pinned below, so the writes into
//     self/fort are compared byte for byte. 0x0043cbb0 RaiseAlertTimerByIndex(fort, 0)
//     is a pure max with table 0x005464a0 (asm read THIS session, no clock).
//   * x87expr: 00442f3b [ESI+0x528] = dmg * g_0053bf14; 00442f4d
//     [ESI+0x550] = health - (dmg * g_0053bf10) for def word +0x48 == 0x30, else
//     health - dmg; 00442f6b FCOMP g_fZero_53beb4 with AH&1 -> clamp to 0 when
//     BELOW **or UNORDERED** (NaN -> 0); 0x005283a0 Crt_Rand result dropped (both
//     sides advance the same PTD seed, Q51/M135c).
// buf620(+0x620) is a CDamageStatScaler with m_nStatCount 0 so the tail call 0x00443ce0
// writes nothing; 0x00443170 (smoke level) runs with g_NetSession_574644 = 0.
// THIS TEST FOUND A REAL BUG (case 39 first failed): health +0.0f with damage 1.4e-45
// (0x00000001). x87 keeps dmg * 0.1f in 80-bit (1.4e-46, non-zero), so 0.0 - 1.4e-46
// underflows the FSTP to -0.0f; the C float chain rounded the product to +0.0f first
// and returned +0.0f. component.cpp:4068-4082 now mirrors the 80-bit intermediates.
RE_SELFTEST(0x00442e30, "CFortressComponent_ApplyDamage", 200)
{
    g_NetSession_574644 = 0;                  // 004431fc JZ in the smoke helper
    g_ClockPauseCount_5bd960 = 1;             // clock wrapper takes the paused-at slot
    g_ClockPausedAt_5bd964 = 0x00ABCD34;      // fixed stamp: no timeGetTime IAT call

    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    CDamageStatScaler *scaler = (CDamageStatScaler *)st.buf(3, sizeof(CDamageStatScaler));
    st.fill(scaler, sizeof(CDamageStatScaler));
    CFortress *other = (CFortress *)st.buf(4, sizeof(CFortress));
    st.fill(other, sizeof(CFortress));

    scaler->m_nStatCount = 0;                 // 00443ce0 walks nothing
    self->def = def;
    self->fortress = fort;
    self->buf620 = scaler;
    self->obj_144 = NULL;                     // 00442e50 JZ (see the colour-byte note)
    fort->hud18 = NULL;                       // 00442e75 JZ
    self->ownerFortress = (st.range(0, 1) == 0) ? fort : other;
    *(uint16_t *)((uint8_t *)def + 0x48) =
        (st.range(0, 1) ? 0x30u : (uint16_t)st.range(0, 0x2fu));   // the 00442f0a gate
    def->maxHealth28 = (st.range(0, 3) == 0) ? 0.0f : (float)st.range(100, 1000);
    self->curHealth550 = health_variant(st);   // +0x550, incl. NaN / negative arms
    float dmg = health_variant(st);
    self->firstDamagedMs448 = (st.range(0, 1)) ? (int32_t)st.rand() : 0;   // +0x448
    self->isAuthority = (int32_t)st.range(0, 1);
    *(int8_t *)((uint8_t *)self + 0xcc) = (int8_t)st.range(0, 3);   // smoke level
    *(int8_t *)((uint8_t *)self + 0xcd) = (int8_t)st.range(0, 3);   // previous level
    fort->flags10 = (st.range(0, 1)) ? 0x00800000u : (uint32_t)st.rand();  // 00442f57

    st.ret(st.call<ApplyDamage_t>(self, dmg, (void *)(uintptr_t)st.rand()));
}

typedef float(__attribute__((thiscall)) *RepairHealth_t)(CFortressComponent *, float, int32_t);
// 0x00442fb0 RET 8, float return (asm pack + x87expr THIS session; component.cpp:4144-4202
// agrees): repair = def[0x2c] * arg1 written BACK into the arg slot (00442fcc), the JZ at
// 00442fd0 still tests the arg2 flags from 00442fb7 (x87 stores do not touch EFLAGS).
// Crew block at fort+0x2d4/0x2d8/0x2dc; x87expr 00443048 gives the scale factor as
//   ([0x2d4] - ([0x2dc] * k_fNegQuarter_53bf18)) - ([0x2d8] * k_fNegHalf_53bec8)
//     divided by   (([0x2d4] + [0x2d8]) + [0x2dc])
// and that whole weight expression REPLACES the plain crew sum in the three cost
// products - it only runs when the sum is ORDERED-greater than 0 (00442fee FCOM
// g_fZero_53beb4 / TEST AH,0x41 / JNZ skip: equal, below and NaN keep the raw sum).
// Affordability: 0044304e/7b/8c FCOMP the three fort floats (1d70 floatstone, 1d68, 1d6c)
// against the stored cost dwords, AH&1 (BELOW-or-UNORDERED) sends it to
// 0x0043aec0 CanAfford - whose gate global 0x005b78d0 is 0 in the static image
// (read_memory THIS session) so it takes its early return at 0x0043aecb -> the
// 0x0043b010 deduct call and the health clamp `newHP >= def->maxHealth28`
// (004430cb AH&1: only BELOW-or-NaN skips it), then stateFlags(+0x438) AND 0xfb and
// firstDamagedMs448(+0x448) = 0. Tail: 0x00443170 then 0x00443ce0 (scaler pinned
// m_nStatCount 0). No clock use anywhere in this function.
RE_SELFTEST(0x00442fb0, "CFortressComponent_RepairHealth", 240)
{
    g_NetSession_574644 = 0;                 // 0x00443170 net-send gate

    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    CDamageStatScaler *scaler = (CDamageStatScaler *)st.buf(3, sizeof(CDamageStatScaler));
    st.fill(scaler, sizeof(CDamageStatScaler));

    scaler->m_nStatCount = 0;
    self->def = def;
    self->fortress = fort;
    self->ownerFortress = fort;
    self->buf620 = scaler;
    self->isAuthority = (int32_t)st.range(0, 1);
    *(int8_t *)((uint8_t *)self + 0xcc) = (int8_t)st.range(0, 3);
    *(int8_t *)((uint8_t *)self + 0xcd) = (int8_t)st.range(0, 3);
    self->curHealth550 = health_variant(st);
    self->firstDamagedMs448 = (int32_t)st.rand();

    def->maxHealth28 = (st.range(0, 3) == 0) ? 0.0f : (float)st.range(50, 900);
    *(float *)((uint8_t *)def + 0x2c) = health_variant(st);   // repair factor
    *(float *)((uint8_t *)def + 0x30) = health_variant(st);   // scale numerator
    def->cost10 = (float)st.range(0, 50);                     // ore
    def->cost14 = (float)st.range(0, 50);                     // floatstone
    def->cost18 = (float)st.range(0, 50);                     // crystal
    *(float *)((uint8_t *)fort + 0x2d4) = health_variant(st); // crew c0
    *(float *)((uint8_t *)fort + 0x2d8) = health_variant(st); // crew c1
    *(float *)((uint8_t *)fort + 0x2dc) = health_variant(st); // crew c2
    // Resources: half the cases generous (all three compares pass -> straight to the
    // deduct call), half small/NaN so the CanAfford gate is taken.
    fort->f1d68 = (st.range(0, 1)) ? (float)st.range(200, 900) : health_variant(st);
    fort->f1d6c = (st.range(0, 1)) ? (float)st.range(200, 900) : health_variant(st);
    fort->floatstone = (st.range(0, 1)) ? (float)st.range(200, 900) : health_variant(st);

    float amount = health_variant(st);
    int32_t consume = (st.range(0, 2) == 0) ? 0 : (int32_t)st.range(1, 3);
    // 0x0043aec0 CFortress_CanAffordResourceCost is only reached when a stock compare
    // says "not enough" (NaN costs half the cases). Its gate global 0x005b78d0 is 0 in
    // the static image (read_memory THIS session) -> 0x0043af93, which tests
    // [fort+0x2e0] bit 0x20000: CLEAR -> 0x0043b002 XOR EAX,EAX / RET 0xc, i.e. a plain
    // "cannot afford" -> the RepairHealth early return (0044309f-a1 JZ 0044315a). Keep
    // that bit clear so both sides take the same decision: with the bit SET the 1998
    // economy block (0x0043af9f-0x0043b001) decides the result, and the fortress-lane
    // rebuild of it disagrees with 1998 for NaN costs - in -Together mode case 12 then
    // showed the rebuilt side returning early (stocks untouched, health -0.0f) where the
    // original deducted NaN into every stock and computed health +0.0f. Recorded as
    // FABLE_QUEUE Q78; the economy arm stays out of this test.
    fort->flags2e0 = 0;                     // bit 0x20000 kept clear (see above)

    st.ret(st.call<RepairHealth_t>(self, amount, consume));
}

// ================= M136t chunk 1: 0x00440850 CFortressComponent_UpdateTick ==========
typedef void(__attribute__((thiscall)) *UpdateTick_t)(CFortressComponent *);
// 0x00440850 RET 0 (asm pack, read THIS session; component.cpp:2802-2957 agrees):
//  build/deconstruct progress (+0x150 / +0x154 / float +0x158 vs def+0x44; the
//   finished arm copies def+0xe0 into +0x18/1c/20 and sets +0x558 = def+0xf8 *
//   def+0xf0, the running arm stores def+0xe0 * progress / def+0x44 and adds
//   -g_fNeg500 (fort+0x1d7c bit 0x200) then -g_fNeg1), two self-decrementing
//   timers (+0x43c/+0x440), the smoke level copy (+0xcc -> +0xcd, level 3 reloads
//   +0xd4 = 0 and +0xd0 += 5), the burst countdown (+0xd0/+0xd4), the UI hand-off
//   (+0x144 == 0 && fort+0x18 != 0 && bit 2 of [fort+0x18+0x20]), the weapon
//   reload timer (+0x590, same two cheat bits), the behaviour gate (specialFlags
//   +0x520 bit 2 AND behaviorTick[7] == 0 skips the block), energy
//   (+0x558 += +0x560 + +0x568, clamped to +0x554 only when the UNROUNDED sum is
//   ORDERED-greater: 00440afe FCOM / TEST AH,0x41 / JNZ skip), the eight
//   behaviour slots (+0x3d8 = i, +0x1d4 = self+0x1d8+0x40*i, CALL [self+0x1b4+4i]),
//   the default animation channel (def+0x48 -> table 0x00546768; entry 0 = 8,
//   read_memory THIS session, so channel 8 = self+0xfc; velocity = RAW dword
//   [model+0x0a]), then +0x560/+0x568 = 0 and the passive drain gated on
//   def+0x128 ORDERED non-zero.
//  PINNED so both sides stay clock-free and comparable: g_NetSession_574644 = 0
//   (00440be1 JZ skips 0x0041e410; M145-5 re-check: that callee opens with a
//   DIRECT CALL [0x006007b0] timeGetTime at 0041e420 (asm read THIS session),
//   not the pausable wrapper, so every arm of it is NONDET by the wall clock;
//   it also walks the self+0x68c ring and DIVs by [EBX+8]. Pinned off, a
//   headless cap), +0xd0 <= 0 (the smoke-burst block would call
//   0x00444bf0 GetMuzzleWorldPosition and spawn 0x0046b7c0 into the global
//   projectile list - heap pointers in globals), fort+0x18 = 0 (0x00483170
//   inserts a heap UI node), def+0x48 in 0..7
//   (the table entry stays a small channel index; out of range it is a pointer
//   and self+chan*4 walks off the buffer). The geometry block +0x00..+0x47 and
//   parentMatrix(+0x088) are pinned because the matrix chain behind
//   Euler_PivotScaleYXZ 0x004d36b0 derefs them. OPEN COVERAGE NOTE: about 68 of
//   the 300 cases still AV inside that matrix chain (last fault PC 004d09c7,
//   Mat4_* over a component pointer this fixture does not supply) - paired and
//   state-identical on both sides, so the case compares up to the fault only;
//   those arms cover the build-progress branches but not the tail of the tick.
// M145-5 ARMED (was blind): the behaviour-slot CALL leg. 00440b37-3f (asm read
// THIS session): EAX = [self+0x1b4+i*4], TEST/JZ skip, MOV ECX,ESI, CALL EAX -
// a bare thiscall(self) with ZERO stack args and a naked RET. One random slot
// gets the DLL-resident stub below; both sides call the SAME stub at the SAME
// address (the fixture pointer lives in the shared compare buffers, and the
// selftest process loads one copy of the DLL - no hooks, but no second copy
// either), and its only effect is a constant store into the compared fort
// buffer at +0x30, a dword UpdateTick never touches itself. The block gate
// (specialFlags +0x520 bit 2 AND [self+0x1d0]==0 skips, 00440adf-ish/00440b39)
// opens when bit 2 is clear or when the armed slot is 7.
static CFortress *s_stBehavFort = NULL;
static void __attribute__((thiscall)) StUpd_BehaviorStub(void)
{
    if (s_stBehavFort)
        *(uint32_t *)((uint8_t *)s_stBehavFort + 0x30) = 0x5A5A0030u;
}
RE_SELFTEST(0x00440850, "CFortressComponent_UpdateTick", 300)
{
    g_NetSession_574644 = 0;                        // 00440be1 JZ -> no net send

    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    uint8_t *model = (uint8_t *)st.buf(3, 0x40);
    st.fill(model, 0x40);

    self->def = def;
    self->fortress = fort;
    self->model = model;                            // +0xd8 uint8_t*, deref at +0x0a
    // Euler_PivotScaleYXZ 0x004d36b0 (both calls, 004408a2/004408b8) consumes the
    // component geometry +0x00..+0x47; the angle triples +0x0c and +0x30 drive a trig
    // index, and the random bit patterns of st.fill faulted inside the callee
    // (004d2e24, 58 of the first 300 cases). Keep that block small; +0x18 (the scale
    // triple) is rewritten by the function itself.
    for (int off = 0; off < 0x48; off += 4)
        *(float *)((uint8_t *)self + off) = (float)(((int32_t)st.range(0, 400) - 200)) / 100.0f;
    *(float *)((uint8_t *)def + 0xe0) = (float)st.range(0, 400) / 100.0f;   // rangeScale_e0
    self->parentMatrix = self->localMatrix;   // +0x088 float*: a random one made
                                              // Mat4_MulAffine 0x004d2e24 read [EDX+0x10]
                                              // off the end of a block (56/300 paired AVs)
    self->obj_144 = NULL;
    fort->hud18 = NULL;
    // fort+0x1d7c cheat dword: bit 0x200 gates the +500 progress bump (00440929
    // TEST AH,0x2 -> dword bit 9) and bit 0x40 the +500 reload bump (00440aaa
    // TEST byte [1d7c],0x40).
    *(uint32_t *)((uint8_t *)fort + 0x1d7c) =
        (uint32_t)((st.range(0, 1) ? 0x200u : 0u) | (st.range(0, 1) ? 0x040u : 0u));
    for (int i = 0; i < 8; ++i)
        self->behaviorTick[i] = 0;                  // fptr slots NULL, then...
    if (st.range(0, 1)) {                           // M145-5: arm ONE CALL slot
        s_stBehavFort = fort;
        int k = (int)st.range(0, 7);
        *(void **)((uint8_t *)self + 0x1b4 + k * 4) = (void *)&StUpd_BehaviorStub;
    }
    *(uint16_t *)((uint8_t *)def + 0x48) = (uint16_t)st.range(0, 7);   // table 0x00546768
    def->fBuildDelay44 = health_variant(st);        // +0x44 progress gate
    *(float *)((uint8_t *)def + 0x128) = health_variant(st);           // passive drain gate
    self->specialFlags = (uint32_t)st.range(0, 3) * 4u;   // +0x520 bit 2 arm

    // progress / build flags
    self->i150 = (int32_t)st.range(0, 2);
    self->i154 = (int32_t)(self->i150 ? 0 : st.range(0, 2));
    float prog = health_variant(st);
    memcpy((uint8_t *)self + 0x158, &prog, 4);
    *(int32_t *)((uint8_t *)self + 0x43c) = (int32_t)st.range(0, 3);
    *(int32_t *)((uint8_t *)self + 0x440) = (int32_t)st.range(0, 3);
    *(int8_t *)((uint8_t *)self + 0xcc) = (int8_t)st.range(0, 3);
    *(int8_t *)((uint8_t *)self + 0xcd) = (int8_t)st.range(0, 3);
    *(int32_t *)((uint8_t *)self + 0xd0) = -(int32_t)st.range(0, 4);   // no burst block
    *(int32_t *)((uint8_t *)self + 0xd4) = (int32_t)st.range(0, 4);
    self->energy = health_variant(st);              // +0x558
    self->unk554 = health_variant(st);              // +0x554 capacity
    self->primaryAlloc560 = health_variant(st);     // +0x560
    self->secondaryAlloc568 = health_variant(st);   // +0x568
    self->energySum578 = health_variant(st);        // +0x578
    float reload; reload = health_variant(st);
    memcpy((uint8_t *)self + 0x590, &reload, 4);
    st.call<UpdateTick_t>(self);
}

// ================= M136t chunk 1: 0x004403f0 RebuildAdjacentComponentSet ==========
typedef void(__attribute__((thiscall)) *RebuildAdj_t)(CFortressComponent *);
// 0x004403f0 RET 0 (asm pack, read THIS session; component.cpp:2540-2636 agrees):
// a stack CPtrSet {count 0, capacity 0x64, items Mem_Alloc(0x190)} walks
// tiles53c(+0x53c): for every entry whose LOW BYTE bit 0x40 is clear (TEST AL,0x40
// 00440448), x = xFlags[i] & 0x3f, y = yCoords[i]; the four orthogonal neighbours
// (x-1,y), (x+1,y), (x,y-1), (x,y+1) and the two diagonals keyed on the parity of y
// (odd: x+1 with y-1/y+1 and BOTH skipped when x+1 < 0 at 00440580, even: x-1) are
// looked up as fort->hexGrid (+0x2d88) with cell = (first << 5) + second and every
// index checked 0 <= v < 0x20; anything that is not `self` and not NULL goes to
// CPtrSet_AddUnique(&tempSet). Then: conduits544(+0x544) != 0 -> 0x004406e0 with
// flag 1 (frees its items AND the object), a fresh Mem_Alloc(0xc) is
// CPtrSet_CopyConstruct'ed from the temp set and stored at +0x544, and the temp
// items block is freed.
// The new set is a heap block: st.ret its count and every item mapped back to a
// fixture id (st.buf addresses are identical on both sides), then +0x544 is zeroed
// in the compared buffer. The OLD set must be heap (it is freed).
RE_SELFTEST(0x004403f0, "CFortressComponent_RebuildAdjacentComponentSet", 200)
{
    st.ignore(0x0056f920, 0x400);
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    SComponentTileList *tl = (SComponentTileList *)st.buf(2, sizeof(SComponentTileList));
    st.fill(tl, sizeof(SComponentTileList));
    uint32_t *xFlags = (uint32_t *)st.buf(3, 8 * 4);
    int32_t *yCoords = (int32_t *)st.buf(4, 8 * 4);
    st.fill(xFlags, 8 * 4);
    st.fill(yCoords, 8 * 4);
    uint8_t *comps = (uint8_t *)st.buf(5, 4 * 16);     // never dereferenced, only compared
    uint32_t *grid = (uint32_t *)((uint8_t *)fort + 0x2d88);
    st.fill(comps, 4 * 16);

    // candidate addresses the set may end up holding, in fixture-id order
    void *cand[5] = { self, comps, comps + 16, comps + 32, comps + 48 };

    static const int32_t kX[5] = { 0, 1, 5, 0x21, 0x3f };
    static const int32_t kY[7] = { -1, 0, 1, 5, 0x1f, 0x20, 40 };
    int n = (int)st.range(0, 4);
    tl->count = n;
    for (int i = 0; i < 8; ++i) {
        xFlags[i] = (uint32_t)kX[(int)st.range(0, 4)];
        if (st.range(0, 3) == 0)
            xFlags[i] |= 0x40u;                        // terrain entry: skipped (0044044a)
        yCoords[i] = kY[(int)st.range(0, 6)];
    }
    tl->ownsArrays = 0;
    tl->xFlags = xFlags;
    tl->yCoords = yCoords;
    self->tiles53c = tl;
    self->fortress = fort;
    // hexGrid cells: NULL most of the time, otherwise self (skipped by the
    // CMP ESI,EDI guards) or one of the candidate blocks.
    for (int cell = 0; cell < 32 * 32; ++cell) {
        uint32_t pick = st.range(0, 9);
        grid[cell] = (pick < 3) ? (uint32_t)(uintptr_t)self
                 : (pick < 8) ? (uint32_t)(uintptr_t)cand[pick - 3]
                              : 0u;
    }

    // old adjacency set: heap block (freed with flag 1) or none
    CPtrSet *old = (st.range(0, 1) == 0) ? 0 : (CPtrSet *)ST_MALLOC(0xc);
    st.ret(old != 0);
    if (old) {
        old->count = (int32_t)st.range(0, 6);
        old->capacity = 0x64;
        old->items = (st.range(0, 2) == 0) ? 0 : (void **)ST_MALLOC(0x10);  // freed at 004406e7
    }
    self->conduits544 = (CComponentConduits *)old;

    st.call<RebuildAdj_t>(self);

    CPtrSet *fresh = (CPtrSet *)self->conduits544;
    st.ret(fresh != 0);                                // 004406a3 alloc result
    if (fresh != 0) {
        st.ret(fresh->capacity);                       // = tempSet.count (0044326e)
        st.ret(fresh->count);
        for (int32_t j = 0; j < fresh->count && j < 32; ++j) {
            int id = -1;
            for (int k = 0; k < 5; ++k)
                if (fresh->items[j] == cand[k]) id = k;
            st.ret(id);
        }
    }
    self->conduits544 = 0;                             // sanitize the heap address
}

// ================= M136t chunk 1: 0x0043f730 CFortressComponent_Dtor ================
typedef void(__attribute__((thiscall)) *CompDtor_t)(CFortressComponent *);
// 0x0043f730 RET 0, thiscall (asm pack + the tail 0044029e-004403c9 read THIS session;
// component.cpp:2044-2501 agrees). The UN-BUILT path (0043f868 JZ -> 0043fe96) is armed:
//   def+0xc >= 11.0 (FCOMP qword [0x0053bec0], AH&1: NaN KEEPS unk3e4) -> clear +0x3e4;
//   debug-log gate [0x00574b4c] bit 0; net gate isAuthority(+0x624) && 0x00574644;
//   unlink self from fort(+0x3d88): count at +0x3d8c re-read inside the shift loop
//   (0043f7ec), DEC at 0043f7f3; 0x00429680 RecalculateAggregateStats; the
//   0x00435ed0 loop over g_pEntityListHead; [self+0x144] vtable slot 0x54 call;
//   the g_pObjListA 0x00466990 loop; CScriptVM_ClearComponentReferences (deref
//   [ECX+0x108] at 004bacf0 -> the VM global MUST point at a real block);
//   nOccupied = [tiles53c+4] taken once at 0043f859 and used by every later loop;
//   g_pHoveredComponent == self -> 0; the refund CFortress_AddResources when +0x3e8;
//   the hex clear loop (terrain entry bit 0x40 -> hexFlags &= 0xff7fffff, else
//   hexGrid cell = 0 and hexHeights cell = 0.0f; NO bound check on y, so pin
//   0 <= (xFlags & 0x3f) < 0x20 and 0 <= y < 0x20); the adjacent notify over
//   conduits544 (0043ff2e re-reads the count, NO null guard on +0x544);
//   tiles540 -> CFortressInfluenceGrid_RemoveUnitInfluence(fort+0x1d80) + the
//   ownsArrays trio of frees (0043ff82); UpdateMaxStructureHeight; the old power
//   grid (groups/items/five arrays/object) and a fresh Mem_Alloc(0x1c) grid manager
//   plus BuildConnectedGroups (the new address lands in the fort buffer -> st.ret
//   and sanitize); the conduits544 free (list + object, 004400cd); buf620 free;
//   the splash block (gated on +0x3ec ORDERED non-zero AND +0x3dc != 0 -> skipped on
//   this path); free tiles53c (+0x53c, ownsArrays trio at 004402a8); def+0x22e
//   (destroyCbIdx22e) != 0 -> MOVSX + CALL [EDX*4 + 0x00546738] (pinned 0: an
//   indirect 1998 callback with no fixture); the 0x00574644 net-session bucket walk
//   (pinned 0); 0x004201f0 FreeNetParamArray; [self+0x120] vtable slot 0 delete
//   (pinned 0, the slot is zeroed at 004403a0); and the UNCONDITIONAL frees of
//   [self+0x134] and [self+0x13c] (004403aa/004403b9) -> heap blocks or NULL.
// Heap blocks (0x005230f0) therefore: tiles53c + its arrays, tiles540 + its arrays,
// conduits544, and optionally buf134/buf13c/buf620. Globals pinned: 0x00574b4c = 0,
// 0x00574644 = 0, 0x00574c80 = 0, 0x005acc40 = 0, 0x005bc4a8 = 0, 0x005bdeac = the
// zeroed VM block. Not armed here (both would fault or need real subsystems): the
// built path (+0x3dc != 0: repair blueprint, debris bursts, DestroyHexAndCheckCalving,
// splash IDIV), the smoke-burst spawn, and the def+0x22e callback table.
RE_SELFTEST(0x0043f730, "CFortressComponent_Dtor", 96)
{
    st.ignore(0x0056f920, 0x400);
    g_bDebugLogFlags_574b4c = 0;          // 0043f759 gate (the log stub is a CRT write)
    g_NetSession_574644 = 0;              // 0043f79a and the 004402ea bucket walk
    g_pEntityListHead_574c80 = 0;         // 0043f801 loop
    g_pObjListA_5acc40 = 0;               // 0043f828 loop
    g_GameStats_5bc4a8 = 0;

    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));     // zeroed: the fort
    uint8_t *vm = (uint8_t *)st.buf(3, 0x200);                       // 004bacf0 derefs +0x108
    CFortressComponent **compArray = (CFortressComponent **)st.buf(4, 8 * 4);
    *(uint32_t *)(uintptr_t)0x005bdeac = (uint32_t)(uintptr_t)vm;    // g_MissionScriptVM
    g_pHoveredComponent = self;           // 0043f852 CMP ESI,EAX -> store 0 (0043f862)

    def->destroyCbIdx22e = 0;                                       // 004402da JZ
    def->fSize0c = (st.range(0, 1) ? 12.0f : 3.0f);                 // 0043f73f FCOMP
    self->def = def;
    self->fortress = fort;
    self->ownerFortress = (st.range(0, 1) ? fort : (CFortress *)0);
    self->unk3dc = 0;                     // the un-built path (0043f868 JZ)
    self->isAuthority = (int32_t)st.range(0, 1);
    self->obj_144 = 0;                    // 0043f819 (vtable slot 0x54)
    *(uint32_t *)((uint8_t *)self + 0x120) = 0;    // 0044038a vtable slot 0 delete
    *(uint32_t *)((uint8_t *)self + 0x69c) = 0;    // 0x004201f0 net params
    self->buf620 = (st.range(0, 2) == 0) ? (void *)0 : (void *)ST_MALLOC(0x20);  // 004400ec
    *(uint32_t *)((uint8_t *)self + 0x134) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)ST_MALLOC(8);   // 004403aa free
    *(uint32_t *)((uint8_t *)self + 0x13c) =
        (st.range(0, 2) == 0) ? 0u : (uint32_t)(uintptr_t)ST_MALLOC(8);   // 004403b9 free
    *(float *)((uint8_t *)self + 0x3ec) = health_variant(st);      // splash (gated by +0x3dc)
    *(int32_t *)((uint8_t *)self + 0x3e0) = (int32_t)st.range(0, 1);
    *(int32_t *)((uint8_t *)self + 0x3e4) = (int32_t)st.range(0, 1);
    *(int8_t *)((uint8_t *)self + 0x3e8) = (int8_t)st.range(0, 1); // the refund gate
    def->cost10 = (float)st.range(0, 30);                          // AddResources args
    def->cost14 = (float)st.range(0, 30);
    def->cost18 = (float)st.range(0, 30);

    // tiles53c: heap block (freed at 004402c5) with heap arrays (ownsArrays 1)
    SComponentTileList *tl = (SComponentTileList *)ST_MALLOC(sizeof(SComponentTileList));
    uint32_t *tx = (uint32_t *)ST_MALLOC(8 * 4);
    int32_t *ty = (int32_t *)ST_MALLOC(8 * 4);
    tl->ownsArrays = 1;
    tl->count = (int32_t)st.range(0, 4);
    tl->xFlags = tx;
    tl->yCoords = ty;
    for (int i = 0; i < 8; ++i) {
        tx[i] = (uint32_t)st.range(0, 0x1f);
        if (st.range(0, 3) == 0)
            tx[i] |= 0x40u;                       // terrain entry (0043fc39 TEST 0x40)
        ty[i] = (int32_t)st.range(0, 0x1f);
    }
    self->tiles53c = tl;
    // tiles540: heap block (freed at 0043ff9f) or none; ownsArrays 0 keeps its arrays
    // (the shared tl arrays, freed as tiles53c's) out of the double-free path.
    self->tiles540 = (st.range(0, 2) == 0) ? 0 : (SComponentTileList *)ST_MALLOC(0x10);
    if (self->tiles540) {
        self->tiles540->ownsArrays = 0;
        self->tiles540->count = 0;
        self->tiles540->xFlags = tx;
        self->tiles540->yCoords = ty;
    }
    // conduits544: heap block (list + object freed at 004400cd), count 0
    CComponentConduits *adj = (CComponentConduits *)ST_MALLOC(0xc);
    adj->count = 0;
    adj->list = 0;
    self->conduits544 = adj;
    // the fortress component list (NOT freed by the dtor): unlink self out of it.
    // Every entry below fort->componentCount must be a LIVE component: the dtor calls
    // CFortress_RecalculateAggregateStats (0x00429680) right after the unlink, and that
    // walk derefs each entry - a NULL among them faulted at 0x00429720 in 68 of the
    // first 96 cases. self is the only live block here, so the list is self repeated.
    int nComp = (int)st.range(0, 3);
    for (int i = 0; i < 8; ++i)
        compArray[i] = (i < nComp) ? self : (CFortressComponent *)0;
    fort->componentCount = nComp;
    fort->components3d90 = compArray;
    fort->coreComponent = (st.range(0, 2) == 0) ? self : 0;
    fort->powerGridMgr3d94 = 0;                   // skip the old-group frees
    // hexGrid / hexFlags / hexHeights stay zeroed (st.buf); the loop only writes cells
    // in [0, 0x400) because x and y are pinned < 0x20 above.
    st.call<CompDtor_t>(self);
    st.ret(fort->powerGridMgr3d94 != 0);          // the fresh Mem_Alloc(0x1c) manager
    st.ret(fort->componentCount);                 // the unlink DEC / shift result
    st.ret(self->unk3e4);                         // the def+0xc >= 11.0 clear
    // every freed heap address still sits in a compared buffer -> sanitize
    fort->powerGridMgr3d94 = 0;
    self->tiles53c = 0;
    self->tiles540 = 0;
    self->conduits544 = 0;
    self->buf620 = 0;
    *(uint32_t *)((uint8_t *)self + 0x134) = 0;
    *(uint32_t *)((uint8_t *)self + 0x13c) = 0;
}

// ================= M136t chunk 2 (session 533): the power-grid destructors =================
// NOTE: the old I116 note above ("0x00443340 / 0x004433c0 are NOT self-testable: they
// allocate/free through the CRT heap") is OBSOLETE - the self-test process runs inside the
// real strat.exe with the 1998 CRT live (ST_MALLOC/0x005230f0 + the 0x0056f920 heap-book-
// keeping ignore, pattern from CPtrSet_ScalarDeletingDestructor 0x004406e0 above).

typedef void(__attribute__((thiscall)) *PtrSet_Destroy_t)(CPtrSet *);
// 0x004432b0 (asm pack, read THIS session): MOV EAX,[ECX+0x8] / PUSH EAX / CALL 0x00523220
// (free) / ADD ESP,4 / RET. ONE free of self->items only: self is not freed, +0x00/+0x04
// untouched, items not cleared. items must be heap or NULL (harness-pool rule); the freed
// address stays in the compared buffer -> sanitize to 0 after the call.
RE_SELFTEST(0x004432b0, "CPtrSet_Destroy", 24)
{
    st.ignore(0x0056f920, 0x400);   // CRT heap bookkeeping (every heap body)
    CPtrSet *self = (CPtrSet *)st.buf(0, sizeof(CPtrSet));
    st.fill(self, sizeof(CPtrSet));
    void **items = (st.range(0, 2) == 0) ? (void **)0 : (void **)ST_MALLOC(0x10);
    st.ret(items != 0);
    self->items = items;
    st.call<PtrSet_Destroy_t>(self);
    self->items = 0;                // sanitize the freed heap address
}

typedef void(__attribute__((thiscall)) *GridMgrDestroy_t)(PowerGridManager *);
// 0x00443340 (asm pack, read THIS session): loop i = 0..groupCount04-1 over groups08[i];
// a non-NULL group gets free(group->items) (00443358-61) then free(group) (00443364-6a);
// the bound is RE-READ from +0x04 every iteration (0044336d) but nothing writes it. After
// the loop: free(groups08), free(+0x0c), free(+0x10), free(+0x14), free(+0x18), RET.
// The 1998 code has NO NULL guard on groups08 itself: count > 0 with groups08 == 0 faults
// at 00443351 on BOTH sides (paired-fault arm, kept to ~1/6 of the cases).
// Every freed pointer is a heap block (harness-pool rule); the mgr's own fields still hold
// freed addresses afterwards -> sanitized to 0 (the groups array itself is heap, uncom-
// pared). Entry count stays small so 24 cases cover every arm.
RE_SELFTEST(0x00443340, "CPowerGridManager_Destroy", 24)
{
    st.ignore(0x0056f920, 0x400);
    PowerGridManager *mgr = (PowerGridManager *)st.buf(0, sizeof(PowerGridManager));
    st.fill(mgr, sizeof(PowerGridManager));

    int32_t nGroups;
    switch (st.range(0, 4)) {
        case 0:  nGroups = 0; break;
        case 1:  nGroups = -(int32_t)st.range(1, 3); break;   // JLE 0044334b: loop skipped
        case 2:  nGroups = (int32_t)st.range(1, 3); break;
        case 3:  nGroups = (int32_t)st.range(1, 3); break;
        default: nGroups = (int32_t)st.range(1, 2); break;    // groups08 == 0 -> paired fault
    }
    mgr->groupCount04 = nGroups;
    const bool faultArm = (st.range(0, 4) == 4);

    CPtrSet **groups = faultArm ? (CPtrSet **)0 : (CPtrSet **)ST_MALLOC((uint32_t)(nGroups > 0 ? nGroups : 0) * 4u + 4u);
    st.ret(groups != 0);
    if (groups) {
        for (int32_t i = 0; i < nGroups; ++i) {
            CPtrSet *grp = (st.range(0, 2) == 0) ? (CPtrSet *)0 : (CPtrSet *)ST_MALLOC(0xc);
            st.ret(grp != 0);
            if (grp) {
                grp->capacity = (int32_t)st.range(0, 0x40);
                grp->count = (int32_t)st.range(0, 0x40);
                grp->items = (st.range(0, 2) == 0) ? (void **)0 : (void **)ST_MALLOC(0x10);
            }
            groups[i] = grp;
        }
    }
    mgr->groups08 = (void **)groups;

    float *f0c = (st.range(0, 2) == 0) ? (float *)0 : (float *)ST_MALLOC(0x10);
    float *f10 = (st.range(0, 2) == 0) ? (float *)0 : (float *)ST_MALLOC(0x10);
    float *f14 = (st.range(0, 2) == 0) ? (float *)0 : (float *)ST_MALLOC(0x10);
    float *f18 = (st.range(0, 2) == 0) ? (float *)0 : (float *)ST_MALLOC(0x10);
    st.ret(f0c != 0); st.ret(f10 != 0); st.ret(f14 != 0); st.ret(f18 != 0);
    mgr->sumPowerGen0c = f0c;
    mgr->sumMaxBattery10 = f10;
    mgr->sumMaxPriDemand14 = f14;
    mgr->sumMaxSecDemand18 = f18;

    st.call<GridMgrDestroy_t>(mgr);
    mgr->groups08 = 0;
    mgr->sumPowerGen0c = 0;
    mgr->sumMaxBattery10 = 0;
    mgr->sumMaxPriDemand14 = 0;
    mgr->sumMaxSecDemand18 = 0;
}

typedef void(__attribute__((thiscall)) *GridBuildGroups_t)(PowerGridManager *, CPtrSet *);
// 0x004433c0 RET 4 (asm pack, read THIS session; no float anywhere). Per component of
// pAll (nTotal cached once at 004433d3, the item bound re-read from pAll->count at
// 004433ec): scan EVERY existing group (groups08[g] is dereferenced without a NULL guard,
// 00443415/19) and skip the whole block - INCLUDING the groupCount04++ - when the
// component is already a member (JNZ 0044351b). Otherwise: new CPtrSet(0xc) with
// capacity 0x40 / count 0 / items new(0x100) (00443459-83), store at
// groups08[groupCount04], insert pComp through CPtrSet_Contains 0x00443300, set
// pComp->powerGroup548, then FloodFillGroupDFS 0x00443580 over conduits544 (+0x544,
// dereferenced without a guard at 004434ee); finally groupCount04++ (00443518).
// Tail loop 00443530-68: every member of every group gets powerGridIdx1b0 = g.
// Fixture: components/conduits/existing groups all st.buf (nothing is freed here); the
// groups08 ARRAY is heap because the function stores FRESH heap group pointers in it and
// comp->powerGroup548 takes them too (sanitized + !=0 recorded after the call). The
// pAll->count == 0 arm skips the whole first loop, the pAll item == 0 arm faults at
// 004434e0 (1998) / the mirror's store - both sides, minority (1 of 6 arms).
RE_SELFTEST(0x004433c0, "CPowerGridManager_BuildConnectedGroups", 48)
{
    st.ignore(0x0056f920, 0x400);
    const int NCOMP = 6, MAXADJ = 4, MAXOLD = 2, MAXOLDITEMS = 8;

    PowerGridManager *mgr = (PowerGridManager *)st.buf(0, sizeof(PowerGridManager));
    st.fill(mgr, sizeof(PowerGridManager));
    CFortressComponent *comps = (CFortressComponent *)st.buf(1, NCOMP * sizeof(CFortressComponent));
    st.fill(comps, NCOMP * sizeof(CFortressComponent));
    CComponentConduits *adjSets = (CComponentConduits *)st.buf(2, NCOMP * sizeof(CComponentConduits));
    st.fill(adjSets, NCOMP * sizeof(CComponentConduits));
    CFortressComponent **adjItems = (CFortressComponent **)st.buf(3, NCOMP * MAXADJ * sizeof(void *));
    st.fill(adjItems, NCOMP * MAXADJ * sizeof(void *));
    CPtrSet *pAll = (CPtrSet *)st.buf(4, sizeof(CPtrSet));
    void **allItems = (void **)st.buf(5, NCOMP * sizeof(void *));
    st.fill(allItems, NCOMP * sizeof(void *));
    CPtrSet *oldGroups = (CPtrSet *)st.buf(6, MAXOLD * sizeof(CPtrSet));
    st.fill(oldGroups, MAXOLD * sizeof(CPtrSet));
    void **oldItems = (void **)st.buf(7, MAXOLDITEMS * sizeof(void *));
    st.fill(oldItems, MAXOLDITEMS * sizeof(void *));

    int32_t nOld = (int32_t)st.range(0, MAXOLD);
    int32_t nTotal = (int32_t)st.range(0, NCOMP);
    const bool nullItemArm = (nTotal > 0 && st.range(0, 5) == 5);

    // groups08: heap so the fresh heap groups it receives are not in a compared buffer.
    CPtrSet **garr = (CPtrSet **)ST_MALLOC((uint32_t)(nOld + nTotal + 1) * 4u);
    st.ret(garr != 0);
    for (int32_t i = 0; i < nOld; ++i) {
        int32_t nk = (int32_t)st.range(0, 4);
        nk = nk > MAXOLDITEMS ? MAXOLDITEMS : nk;
        oldGroups[i].capacity = MAXOLDITEMS;
        oldGroups[i].count = nk;
        oldGroups[i].items = oldItems;                 // read-only for the scan loops
        for (int32_t k = 0; k < nk; ++k)
            oldItems[k] = &comps[st.range(0, NCOMP - 1)];
        garr[i] = &oldGroups[i];
    }
    mgr->groups08 = (void **)garr;
    mgr->groupCount04 = nOld;
    mgr->capacity00 = (int32_t)st.range(0, 0x40);      // never read by this function

    for (int32_t i = 0; i < NCOMP; ++i) {
        comps[i].powerGroup548 = NULL;
        comps[i].powerGridIdx1b0 = (int32_t)st.rand();
        comps[i].conduits544 = &adjSets[i];
        adjSets[i].list = &adjItems[i * MAXADJ];
        int32_t nAdj = (int32_t)st.range(0, MAXADJ);
        adjSets[i].count = nAdj;
        for (int32_t j = 0; j < nAdj; ++j)
            adjItems[i * MAXADJ + j] = &comps[st.range(0, NCOMP - 1)];
    }

    pAll->capacity = NCOMP;
    pAll->count = nTotal;
    pAll->items = allItems;
    for (int32_t i = 0; i < nTotal; ++i)
        allItems[i] = (nullItemArm && i == nTotal - 1)
                          ? (void *)0
                          : (void *)&comps[st.range(0, NCOMP - 1)];

    st.call<GridBuildGroups_t>(mgr, pAll);

    for (int32_t i = 0; i < NCOMP; ++i) {
        st.ret(comps[i].powerGroup548 != 0);           // the fresh heap group (or old, NULL)
        comps[i].powerGroup548 = 0;                    // sanitize the heap address
    }
    mgr->groups08 = 0;                                 // holds fresh heap group pointers
}

// ================= M136t chunk 2: the core-destroyed path =================
typedef void(__attribute__((thiscall)) *OnCoreDestroyed_t)(CFortressComponent *);
// 0x00443f80 RET (asm pack, read THIS session): MOV ECX,[ESI+0x3f0] (fortress); when
// fort->isActive (+0x4700) != 0 AND self->unk3dc (+0x3dc) != 0 it pushes EAX (low byte =
// MOV AL,[ESI+0x3f8], the upper bytes still unk3dc & 0xffffff00) and CALLs
// CFortress_StartDeathSequence 0x0043be70 (RET 4; its sig bytes 53 8a 5c 24 08 show it
// reads only that BYTE: MOV BL,[ESP+0x8]). Then ALWAYS: fort->coreComponent = 0
// (00443fa9-c3 MOV dword [ECX+0xbc],0).
// Arming therefore runs the death sequence, so it needs fort->coreComponent->def+0x48
// (MOVSX, NO NULL guard at 0043bf5c -> coreComponent pinned to self here) and the clock
// through the pinned pause globals (the 0x00442e30 pattern: no timeGetTime IAT call).
// Crt_Rand 0x005283a0 no longer hangs the selftest and is deterministic on both sides
// (f44a2659 / Q51 stale-cap note), so the old s117 "NOT self-tested" ceiling is obsolete:
// the death-sequence writes (b12c, field130, field170, flags10, flags, deathStage19c,
// deathTimer1a0, deathRandSeed1a4, tier1a8) all land in the compared fort buffer.
// Arms: isActive x unk3dc 0/non-zero (3 of 4 arms take the call), plus the def+0x48 word
// random for the tier computation.
RE_SELFTEST(0x00443f80, "CFortressComponent_OnCoreDestroyed", 32)
{
    g_ClockPauseCount_5bd960 = 1;             // clock wrapper takes the paused-at slot
    g_ClockPausedAt_5bd964 = 0x00ABCD34;      // fixed stamp: no timeGetTime IAT call
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));

    self->fortress = fort;                    // +0x3f0
    self->def = def;                          // +0x54c (coreComponent->def == self->def)
    self->unk3dc = st.range(0, 1) ? (int32_t)st.range(1, 0x7fffffffl) : 0;
    self->pad_3f8 = (uint8_t)st.rand();       // +0x3f8: the killer-player byte
    fort->isActive = st.range(0, 1) ? (int32_t)st.range(1, 0x7fffffffl) : 0;
    fort->coreComponent = self;               // 0043bf5c derefs ->coreComponent->def

    st.call<OnCoreDestroyed_t>(self);
    st.ret(fort->coreComponent == 0);         // 00443fb0 always clears it
}

// ================= M136t chunk 2: the muzzle-position helper =================
static float comp_coord(re_st_ctx &st)         // moderate finite float (x87 chain inputs)
{
    return (float)((int32_t)st.range(0, 2000) - 1000) * 0.125f;
}

typedef void(__attribute__((thiscall)) *MuzzlePos_t)(CFortressComponent *, int32_t, float *);
// 0x00444bf0 RET 8 (asm pack, read THIS session; NO "stack depth: partial" note, so the
// slot comments below are exact). pi*0.5 kept at 80-bit from 00444bf3. Rotation pair 1 ->
// fCompX at slot E-0xc: cos(fort+0x20c) RAW * localPos.x(+0x00) + [E-0x10](the dword
// FSTP of cos(fort+0x20c - pi/2), 00444c30) * localPos.z(+0x08) + fort+0x1fc (00444c61).
// Pair 2 -> slot E-0x4 with cos(fort+0x20c) RAW * localPos.z, + fort+0x200 (00444cca),
// - [E-0x10] (the 2nd cos(fort+0x20c - pi/2) FSTP, 00444c7e) * localPos.x.
// Turret angle: -(placementAngle+0x5c4) - fort heading - def+0xdc -> sinT = cos(T - pi/2)
// FSTP dword (00444d01), cosT = cos(T) RAW (00444d0e). The three outputs come from the
// projectile ARCHETYPE entry PROJ_ARCHETYPES + MOVSX(def+0x228) * 0x9c at +0x64/+0x68/
// +0x6c (00444d2f-00444d9e; the table is ZERO in the static image, session 523 read_-
// memory, so the products vanish but the chain still runs) with the centre term
// [EDI+0x294] (00444c18). Tail: TEST EBX,EBX (EBX = LEA [ESI+0x48], an integer test of
// the ADDRESS, never a field) -> CFortress_BuildRotationScaleMatrix(fort) (self-tested,
// fortress.cpp:3547) and CModelInstance_GetSubNodeWorldPositionById fastcall(ECX = self
// +0x48, EDX = nSocket, stack out). ITS OWN guards (asm read THIS session, 004d1746-5b):
// model_asset sits at sub-instance **+0x90** (component +0x48+0x90 = +0xd8, NOT +0x00) and
// the locator id is tested at 004d1759; either zero -> RET 0 at 0x004d1805. With a random
// +0xd8 the walk reaches 004d1761 `MOV EDX,[EBX+0x40]` (parent matrix = component +0x88)
// and CALL 0x004d2e10 (Mat4_MulAffine), which faults at 004d2e24 `FLD [EDX+0x10]` on that
// random pointer - that made the FIRST version of this test WEAK (57/96 faults). Both
// guards are pinned per arm; the LOD/mesh walk needs a real CModelAsset and stays open.
RE_SELFTEST(0x00444bf0, "CFortressComponent_GetMuzzleWorldPosition", 96)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    float *out = (float *)st.buf(3, 3 * sizeof(float));
    st.fill(out, 3 * sizeof(float));

    self->fortress = fort;                    // +0x3f0
    self->def = def;                          // +0x54c
    // Tail-callee guard arms (see the block comment): arm A nulls the sub-instance's
    // model_asset at component +0xd8, arm B keeps it random but passes locator id 0.
    const bool assetArm = (st.range(0, 1) == 0);
    if (assetArm)
        *(uint32_t *)((uint8_t *)self + 0x48 + 0x90) = 0;

    self->localPos.x = comp_coord(st);        // +0x00
    self->localPos.y = comp_coord(st);        // +0x04 (read? no: only +0x00/+0x08 here)
    self->localPos.z = comp_coord(st);        // +0x08
    self->placementAngle = (st.range(0, 7) == 0) ? health_variant(st) : comp_coord(st);
    fort->heading = (st.range(0, 7) == 0) ? health_variant(st) : comp_coord(st);       // +0x20c
    *(float *)((uint8_t *)fort + 0x1fc) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x200) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x294) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x204) = comp_coord(st);
    def->projType228 = (int8_t)((int32_t)st.range(0, 8) - 4);   // stays inside .data
    def->angleOffset = comp_coord(st);        // +0xdc
    int32_t nSocket = assetArm ? (int32_t)st.range(1, 0x40) : 0;

    st.call<MuzzlePos_t>(self, nSocket, out);
}

// ============ M136t chunk 2: the two weapon-spawn helpers (0x00444460 / 0x00444a10) ============
// Both end in FireComponentWeapon 0x00469f80 (or Proj_FireComponentWeaponAtMovingHex
// 0x0046a2f0, which the projectile lane keeps skipped: st_projectile.cpp:10 - the live
// active/free lists), so the fixture is the projectile lane's own 0x00469f80 recipe
// (st_projectile.cpp:1597-1655). Its five helpers are copied below as statics (each TU
// keeps its own copy; they are byte-identical to the originals).
// Crt_Rand dual seed (st_projectile.cpp:882): a self-test installs no hooks, so side 0 runs
// the 1998 rand at 0x005283a0 (which reads the PTD seed through the TLS index in the .data
// global 0x00570008) while side 1 calls crt_compat's crt_rand - one drawn seed for both.
static void st_seed_crt_rand(re_st_ctx &st)
{
    static uint32_t s_ptd[0x1D];   // fake _getptd block (0x74 B)
    static int s_tlsIdx = -1;
    if (s_tlsIdx < 0) {
        DWORD i = TlsAlloc();
        s_tlsIdx = (i == TLS_OUT_OF_INDEXES) ? 64 : (int)i;
    }
    *(uint32_t *)(uintptr_t)0x00570008 = (uint32_t)s_tlsIdx;
    TlsSetValue((DWORD)s_tlsIdx, &s_ptd[0]);
    s_ptd[0x14 / 4] = st.rand();
    crt_srand(s_ptd[0x14 / 4]);    // crt_compat mirror
}

// Proj_RelinkToActive / Proj_SpawnFromComponent aux pins (st_projectile.cpp:1070).
static void st_setup_relink(CProjectile *self, uint32_t *aux, re_st_ctx &st)
{
    void *pool[3] = { 0, (void *)self, (void *)(aux + 8) };   // byte 0x20
    self->next = (CProjectile *)pool[st.range(0, 2)];
    self->prev = (CProjectile *)pool[st.range(0, 2)];
    self->activeHead = (CProjectile **)(aux + 0);      // 00466d9c derefs this
    aux[0] = (uint32_t)(uintptr_t)pool[st.range(0, 2)];
    aux[8] = 0;
    aux[9] = 0;
}

static void st_pin_sound_gate(re_st_ctx &st, uint8_t *mgr)
{
    (void)st;
    *(uint32_t *)(mgr + 0x394) = (uint32_t)(uintptr_t)(mgr + 0x400);
    g_SoundMgr_5b78c8 = (SoundManager *)mgr;           // mgr buffer must be >= 0xC00
    RE_GLOBAL(uint32_t, 0x005ef064) = 1;
    g_SoundEnabled = 0;
}

static void st_pin_model_desc(const ProjArchetype *arch, ProjModelData *mdl)
{
    uint8_t *desc = PROJ_MODEL_DESCS + (int)arch->modelId * 0x20;
    for (int i = 0; i < 8; i++)
        *(uint32_t *)(desc + i * 4) = 0;
    *(void **)(desc + 0x00) = mdl;
}

// Integer-valued float: the ballistic draws go through (max-min)*-1000 -> x87_ftol ->
// FastMath_RandomMod(1 - steps), and IDIV by 0 (004adab9 #DE) would need steps == 1, i.e.
// a difference in (0.001, 0.002]; integer steps make that impossible.
static float proj_intfloat(re_st_ctx &st, int lo, int hi)
{
    return (float)(lo + (int32_t)st.range(0, (uint32_t)(hi - lo)));
}
static float proj_real(re_st_ctx &st, float lo, float hi)
{
    return lo + (hi - lo) * ((float)st.range(0, 1000) / 1000.0f);
}

// The archetype row of the def+0x228 index, pinned like the projectile lane's test.
static void st_pin_archetype(re_st_ctx &st, ProjArchetype *ta, ProjModelData *mdl)
{
    ta->unk_03 = (uint8_t)st.range(0, 3);           // 0046a023 dispatch byte
    ta->modelId = (int8_t)(st.range(0, 1) ? 0 : 5);
    ta->flags = st.rand();                          // 0x400000 decoy early return
    ta->maxAgeTicks = (int16_t)st.range(0, 50);
    ta->speed = proj_real(st, 0.5f, 8.0f);          // 00469fee FDIV divisor
    ta->gravity = proj_real(st, -5.0f, 5.0f);       // 0046a177 C3 arm
    ta->attract = proj_real(st, -10.0f, 10.0f);     // +0x1c vel.y (ty 2/3)
    ta->animMode = 0; ta->animChannel = 0; ta->soundCue = 0;
    ta->expireEffect = 0; ta->payload = 0; ta->collisionMask = st.rand();
    *(float *)((uint8_t *)ta + 0x30) = proj_real(st, 0.0f, 50.0f);
    *(float *)((uint8_t *)ta + 0x34) = proj_real(st, -2.0f, 2.0f);
    st_pin_model_desc(ta, mdl);
}

// Shared component/fortress/def/global pins for both spawn tests (see the two bodies).
static void st_setup_shooter(re_st_ctx &st, CProjectile *proj, CFortressComponent *comp,
                             CFortress *fort, uint8_t *def, ProjModelData *mdl,
                             uint32_t *aux, uint8_t *sndMgr, int *aidxOut)
{
    g_ProjFree = (CProjectileOrEffect *)proj;       // 0x005acc50 (00444a14 / 00444466)
    g_pObjListA_5acc40 = (CProjectileOrEffect *)0;  // decoy walk inert
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    uint32_t *beam = (uint32_t *)(uintptr_t)g_BeamSlots_5b1248;
    for (int i = 0; i < 0x200; ++i) beam[i] = 0;    // free slot 0 arm, both sides
    st_seed_crt_rand(st);
    st_setup_relink(proj, aux, st);
    st_pin_sound_gate(st, sndMgr);

    const bool special = (st.range(0, 3) == 0);
    int aidx = special ? 10 : (int)st.range(0, 20);
    if (!special && aidx == 12) aidx = 7;           // else def[0x228] 0x0c would lie
    if (special) fort->flags1d7c |= 0x20000u;
    else         fort->flags1d7c &= ~0x20000u;
    def[0x228] = special ? 0x0c : (int8_t)aidx;
    *(uint16_t *)(def + 0x48) = 0x23;               // skips ClampTargetPoint 0046a07a (Q76)
    st_pin_archetype(st, PROJ_ARCHETYPES + aidx, mdl);
    *aidxOut = aidx;

    comp->fortress = fort;                          // +0x3f0
    comp->ownerFortress = fort;                     // +0x3f4
    comp->def = (CComponentDef *)def;               // +0x54c
    *(int32_t *)((uint8_t *)comp + 0x184) = (int32_t)st.range(0, 11);   // decoy skill
    *(float *)((uint8_t *)comp + 0x188) = proj_real(st, -50.0f, 50.0f);
    comp->localPos.x = proj_real(st, -60.0f, 60.0f);
    comp->localPos.y = proj_real(st, -10.0f, 40.0f);
    comp->localPos.z = proj_real(st, -60.0f, 60.0f);
    comp->placementAngle = proj_real(st, -3.2f, 3.2f);          // +0x5c4
    *(float *)((uint8_t *)comp + 0x5b4) = proj_real(st, -20.0f, 20.0f);
    *(float *)((uint8_t *)comp + 0x5b8) = proj_real(st, -20.0f, 20.0f);
    fort->heading = proj_real(st, -3.2f, 3.2f);                  // +0x20c
    *(float *)((uint8_t *)fort + 0x1fc) = proj_real(st, -200.0f, 200.0f);
    *(float *)((uint8_t *)fort + 0x200) = proj_real(st, -200.0f, 200.0f);
    *(float *)((uint8_t *)fort + 0x204) = proj_real(st, -200.0f, 200.0f);
    *(float *)((uint8_t *)fort + 0x294) = proj_real(st, -50.0f, 50.0f);
    *(float *)(def + 0xdc) = proj_real(st, -3.2f, 3.2f);         // angleOffset
    *(float *)(def + 0x1bc) = proj_real(st, -3.2f, 3.2f);        // aimParam1bc
    // GetMuzzleWorldPosition's tail callee stays inert through its own guards
    // (model_asset at component +0xd8, or the locator id at 00444a25/00444bf0 arg1).
    if (st.range(0, 1) == 0)
        *(uint32_t *)((uint8_t *)comp + 0x48 + 0x90) = 0;
}

typedef void(__attribute__((thiscall)) *SpawnBallistic_t)(
    CFortressComponent *, int32_t, float, float, float, float);
// 0x00444a10 RET 0x14 (asm pack, read THIS session): g_ProjFree NULL -> RET (00444a1f);
// GetMuzzleWorldPosition(self, nSocket, E-0xc..E-0x4) at 00444a30; base heading
// = placementAngle + fort heading + def+0xdc + def+0x1bc (one FSTP to E-0x1c);
// steps = x87_ftol((max-min) * -1000.0f) (00444a63/75, 80-bit into the CRT _ftol - the
// mirror uses x87_ftol, session 406), FastMath_RandomMod(1 - steps) (00444a7a-81, IDIV at
// 004adab9 -> #DE only if 1-steps == 0, impossible with integer-valued arguments),
// chosen = min - rand * -0.001f (00444a8a-9e), the same for the angle offsets
// (00444aa4-00444ae1: -(base - rand*-0.001 + minAngle - pi/2) FSTP'd to E+0x4), then
// FastMath_NormalizeAngleRadians in place, ONE fort cos pair into the component-space
// aim (E-0x18/E-0x10, the aim.y term at 00444b76-7f is DEAD - overwritten by g_GroundY
// 00444b94 before use), cos/sin of the chosen angle times the chosen range, and
// FireComponentWeapon(g_ProjFree, self, &muzzle, &aim) at 00444bdc.
RE_SELFTEST(0x00444a10, "CFortressComponent_SpawnBallisticArtilleryProjectile", 200)
{
    CProjectile *proj = (CProjectile *)st.buf(0, sizeof(CProjectile));
    CFortressComponent *comp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(2, 0x7800);   // covers fort+0x7784 (004315cd)
    uint8_t *def = (uint8_t *)st.buf(3, 0x240);
    ProjModelData *mdl = (ProjModelData *)st.buf(4, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    uint32_t *aux = (uint32_t *)st.buf(6, 0x28);
    st.fill(proj, sizeof(CProjectile));
    st.fill(comp, sizeof(CFortressComponent));
    st.fill(fort, 0x7800);
    st.fill(def, 0x230);
    st.fill(mdl, 0x0e);
    mdl->frames = proj_real(st, -8.0f, 8.0f);

    int aidx = 0;
    st_setup_shooter(st, proj, comp, fort, def, mdl, aux, sndMgr, &aidx);

    bool assetArm = (*(uint32_t *)((uint8_t *)comp + 0x48 + 0x90)) == 0;
    int32_t nSocket = assetArm ? (int32_t)st.range(1, 0x40) : 0;
    float fMin = proj_intfloat(st, -20, 40);
    float fMax = fMin + proj_intfloat(st, -5, 30);
    float fMinAng = proj_real(st, -2.0f, 2.0f);
    float fMaxAng = fMinAng + proj_intfloat(st, -4, 20) * 0x1p-2f;
    st.call<SpawnBallistic_t>(comp, nSocket, fMin, fMax, fMinAng, fMaxAng);
}

typedef void(__attribute__((thiscall)) *SpawnWeapon_t)(CFortressComponent *, int32_t, float, int32_t);
// 0x00444460 RET 0xc (asm pack, read THIS session; the dump stops at 004449d6 and the
// 004446e3/00444864 blocks are the type-2 / type-1 twins of the 0044456b block, mirror
// agrees): g_ProjFree NULL -> RET; RaiseAlertTimerByIndex(fort, 4) 0x0043cbb0 (pure max
// with table 0x005464a0, session 532); GetMuzzleWorldPosition at 0044448f.
// def word +0x48 == 0x23 (CMP 0044449a, ALWAYS here because st_setup_shooter pins it to
// skip ClampTargetPoint 0x00440c00 in the fire callee - Q76) runs the lead block
// 004444a5-0044454a: angle = table[0x005768c0][nSpreadSlot] + placementAngle + fort
// heading + def+0x1bc + def+0xdc (ONE FSTP, x87expr-style chain), NormalizeAngleRadians
// in place, target.pos.y = muzzle.y, target.pos.x = def+0x1e8 range * cos(angle - pi/2)
// RAW + muzzle.x, target.type = 3 (00444532), gunnerSkill +0x184 = 4 (0044453c),
// target.pos.z = cos(angle) RAW * range + muzzle.z. So the type is 3 by construction and
// the type-1 / type-2 / other dispatch (00444550-65) keeps its 3 -> FireComponentWeapon
// 0x00469f80 arm; the 1/2 arms end in Proj_FireComponentWeaponAtMovingHex 0x0046a2f0,
// which the projectile lane keeps skipped (live active/free lists), so they stay open.
// The lateral block (0044456b-00444665 here) runs when FCOMP of fLateral with
// 0x0053beb4 leaves AH&0x40 clear, i.e. ORDERED and NOT EQUAL (0 -> NaN/inf skip):
// atan2(dx,dz) then the +/- pi/2 perpendicular offset chain (the x term keeps the cos
// UNROUNDED at 80-bit, the z term rounds it through a dword slot - see the mirror),
// then the accuracy chain (comp+0x5bc * 0.01f, clamped to k_fPerkMinDisp_53bf28 when
// fort+0x2e0 bit 0x80000 is set else to 1.0f) and FSTP to g_fWeaponInaccuracy_5acc00.
RE_SELFTEST(0x00444460, "CFortressComponent_SpawnWeaponProjectile", 200)
{
    CProjectile *proj = (CProjectile *)st.buf(0, sizeof(CProjectile));
    CFortressComponent *comp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(2, 0x7800);   // covers fort+0x7784 (004315cd)
    uint8_t *def = (uint8_t *)st.buf(3, 0x240);
    ProjModelData *mdl = (ProjModelData *)st.buf(4, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    uint32_t *aux = (uint32_t *)st.buf(6, 0x28);
    st.fill(proj, sizeof(CProjectile));
    st.fill(comp, sizeof(CFortressComponent));
    st.fill(fort, 0x7800);
    st.fill(def, 0x230);
    st.fill(mdl, 0x0e);
    mdl->frames = proj_real(st, -8.0f, 8.0f);

    int aidx = 0;
    st_setup_shooter(st, proj, comp, fort, def, mdl, aux, sndMgr, &aidx);
    *(float *)(def + 0x1e8) = proj_real(st, 1.0f, 60.0f);              // lead-block range
    *(float *)((uint8_t *)comp + 0x5bc) = proj_real(st, 0.0f, 200.0f); // accuracy5bc

    bool assetArm = (*(uint32_t *)((uint8_t *)comp + 0x48 + 0x90)) == 0;
    int32_t nSocket = assetArm ? (int32_t)st.range(1, 0x40) : 0;
    int32_t nSpread = (int32_t)st.range(0, 16);           // table 0x005768c0 dword index
    float fLat;
    switch (st.range(0, 3)) {
        case 0:  fLat = 0.0f; break;                                  // equal -> block skip
        case 1:  fLat = proj_real(st, 0.0f, 25.0f); break;            // > 0
        case 2:  fLat = -proj_real(st, 0.0f, 25.0f); break;           // < 0
        default: fLat = health_variant(st); break;                    // NaN / +-inf / 0 arms
    }
    st.call<SpawnWeapon_t>(comp, nSocket, fLat, nSpread);
}

// ================= M136t chunk 2, function 8: Comp_ComputeScreenBounds =================
typedef int(__attribute__((thiscall)) *ComputeScreenBounds_t)(CFortressComponent *,
                                                              int32_t *, int32_t *);
// 0x00445230 RET 8 (asm pack, read THIS session; the dump stops at 004457f1 and the
// 004457f1..0044586e tail plus the min-box/enforce block are the mirror's, component.cpp:
// 280-440). Gates, in asm order:
//  * 00445236-54: g_DebugDraw (0x00574a60) AND g_DebugDrawReady (0x005b75d8) gate the
//    back-buffer/z-buffer Lock pair (00445277/004452c6 `CALL [ECX+0x64]` through the
//    surface vtable at *[0x005fe234] / *[0x005fe23c]); a non-zero HRESULT goes to
//    D3DApp_ErrorToString 0x00422d60 + Stratosphere_FatalErrorBox 0x00425cb0 +
//    App_Shutdown 0x00425b00 and returns 0. BOTH globals are pinned 0 here: the mock
//    vtable (a 0x68-byte slot array in a buffer) plus g_DrawLine/g_DrawSprite stubs would
//    arm the drawing branches too, but the Lock-FAIL arm ends in App_Shutdown, which kills
//    the selftest process - so that pair stays uncovered, as do the axis/corner draw calls.
//  * 00445302-21: EAX = [0x005bde80] (the camera controller), ECX = [EAX] = its
//    targetFortress: THAT pointer is the one NULL-checked (never the controller slot),
//    then self+0x3f0 (fortress) is checked, and `cam != fort` runs the horizon test
//    (fort +0x1fc/+0x200 vs cam +0x1fc/+0x200, x87 FCOMPP of g_HorizonDist_5be624^2 with
//    dx*dx + dz*dz at 00445363: return 0 when the CARRY side is set, i.e. below-or-
//    unordered of r2 vs dist2).
//  * Mat4_Multiply 0x00427560 twice (mWorld = localMatrix(+0x48) * parentMatrix(+0x088),
//    mScreen = mWorld * g_..._5b7598) then CMatrix4x4_ProjectPointToScreen 0x004a6cd0 with
//    the centre def+0x74 and viewport 0x005b71d8; *pSize = Comp_Ftol(((clipR-clipL)/2) *
//    def->radius(+0x70) * 0x0053bf48 / (v . mScreen column + mScreen[15])) at 0044554a-87;
//    c[2] < 0 returns 0 (00445589, also inside the corner loop at 004456a7) - with random
//    matrices that is a common arm, everything before it is still compared.
//  * corner loop 004455ed-798: k = 0..3 indexes def cornerMask dwords (0xb0..) with
//    EAX 0xb0..0xc0 and ADD EAX,4 / ADD EDI,0x1c (cornerOffset[k] rows, stride 0xC),
//    b = 0..7 with the subset rule `b == 0 || (mask & b) == b`, the +/- centre offsets,
//    the running min/max of rect[0..3], and the sprite/line draws only under DebugDraw.
//  * 0044579e-7c5: grow the rect by *pSize on every side when *pSize != 0, then the
//    min-box enforcement (CMP height,0xe / SAR ...) at 004457c8..
RE_SELFTEST(0x00445230, "Comp_ComputeScreenBounds", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, 0x7800);
    st.fill(fort, 0x7800);
    uint32_t *camBlock = (uint32_t *)st.buf(3, 8);
    float *pm = (float *)st.buf(4, 16 * 4);
    st.fill(pm, 16 * 4);
    int32_t *rect = (int32_t *)st.buf(5, 4 * 4);
    int32_t *pSize = (int32_t *)st.buf(6, 4);
    CFortress *camFort = (CFortress *)st.buf(7, 0x208);
    st.fill(camFort, 0x208);

    g_DebugDraw = 0;                    // the Lock/draw/unlock blocks stay off (see above)
    g_DebugDrawReady = 0;
    g_HorizonDist_5be624 = proj_real(st, 0.0f, 600.0f);
    g_ClipLeft_5b6d50 = (int32_t)st.range(0, 200);
    g_ClipRight_5b6d58 = g_ClipLeft_5b6d50 + (int32_t)st.range(1, 1200);

    self->def = def;                            // +0x54c
    self->parentMatrix = pm;                    // +0x088 (POINTER: 16 floats)
    self->fortress = (st.range(0, 5) == 0) ? (CFortress *)0 : fort;   // +0x3f0 gate
    // the viewed fortress: [0x5bde80] is the controller, [controller] its targetFortress.
    camBlock[0] = (st.range(0, 5) == 0) ? 0u
                  : (uint32_t)(uintptr_t)((st.range(0, 1) ? camFort : fort));
    g_pCameraController_5bde80 = (CCameraController *)camBlock;
    *(float *)((uint8_t *)camFort + 0x1fc) = proj_real(st, -400.0f, 400.0f);
    *(float *)((uint8_t *)camFort + 0x200) = proj_real(st, -400.0f, 400.0f);
    *(float *)((uint8_t *)fort + 0x1fc) = proj_real(st, -400.0f, 400.0f);
    *(float *)((uint8_t *)fort + 0x200) = proj_real(st, -400.0f, 400.0f);
    *(float *)((uint8_t *)def + 0x70) = proj_real(st, 0.0f, 60.0f);   // radius

    // M145-45 (row 704 claim TRUE for the inputs): g_ViewProjMatrix (0x005b7598) and the
    // viewport block g_ViewportB_5b71d8 were never initialized (.bss zeros), so in
    // ProjectPointToScreen 0x004a6cd0 w = mScreen-last-row . point + m[15] was 0, the
    // 1.0 <= w test FALSE, c[2] = -1 -> 00445589 returned 0 right after the centre:
    // rect seed, corner loop 004455ed-798, pad 0044579e and min-box 004457c8 all cold.
    // Pin the global matrix identity on EVERY case (random localMatrix x pm then gives a
    // real w draw on the old legs too). idArm 0/1: old random matrices. idArm 2: identity
    // localMatrix/parentMatrix, finite centre (z 20..40) and cornerOffsets (z 0..10) ->
    // every corner projects z >= 0, full rect/corner/pad/min-box path runs. idArm 3:
    // cornerMask[0]=1 with cornerOffset[0][2] = centre z + 5 -> b=0 projects positive,
    // b=1 (subset rule with mask 1) negative -> `return 0` INSIDE the corner loop with
    // the centre-seeded rect left in st.buf(5).
    int idArm = (int)st.range(0, 3);
    static const float kIdent[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    float *gVP = (float *)g_ViewProjMatrix;
    for (int i = 0; i < 16; ++i) gVP[i] = kIdent[i];
    int32_t *vpB = (int32_t *)g_ViewportB_5b71d8;   // 0x004a6cd0 reads vp+4 / vp+8 only
    vpB[0] = 0;
    vpB[1] = (int32_t)st.range(0, 300);
    vpB[2] = (int32_t)st.range(0, 300);
    if (idArm >= 2) {
        for (int i = 0; i < 16; ++i) { self->localMatrix[i] = kIdent[i]; pm[i] = kIdent[i]; }
        def->centre[0] = proj_real(st, -50.0f, 50.0f);
        def->centre[1] = proj_real(st, -50.0f, 50.0f);
        def->centre[2] = (idArm == 2) ? proj_real(st, 20.0f, 40.0f)
                                      : proj_real(st, 5.0f, 15.0f);
        if (idArm == 2) {
            for (int k = 0; k < 4; ++k)
                for (int j = 0; j < 3; ++j)
                    def->cornerOffset[k][j] = (j == 2) ? proj_real(st, 0.0f, 10.0f)
                                                       : proj_real(st, -10.0f, 10.0f);
        } else {
            def->cornerMask[0] = 1;
            for (int j = 0; j < 3; ++j) def->cornerOffset[0][j] = 0.0f;
            def->cornerOffset[0][2] = def->centre[2] + 5.0f;
        }
    }

    st.call<ComputeScreenBounds_t>(self, rect, pSize);
    st.ret(*pSize);
    for (int i = 0; i < 4; ++i) st.ret(rect[i]);
}

// ===========================================================================
// M136t chunk 3 (session 533), functions 1-4: the behaviour initialisers
// Comp_InitBehavior_Compass 0x004466e0, _Oscillate 0x00446af0, _TwoParam
// 0x00446f20 and _StepSequence 0x00448df0. All asm is the pack dump of THIS
// session. Common shape: thiscall(self ECX, sub E+0x4, p E+0x8, net E+0xc),
// RET 0xc; the net != 0 arm calls CFortressComponent_ConfigureNetParam
// 0x0041f580 / SetNetParamValue 0x0041f710, both of which early-return on
// self->pNetParams == NULL (d3dapp.cpp:7165/7243 read THIS session) - pinned
// NULL, so the callee does nothing on both sides and the arm still exercises
// the target's JZ. slotData points INTO the self buffer (slotBlock[slot],
// the LinearRamp idiom) so every d[] write stays comparable.
// ===========================================================================
typedef void(__attribute__((thiscall)) *InitCompass_t)(CFortressComponent *, int,
                                                       BehaviorWord *, int);
// 0x004466e0 RET 0xc. net==0 block (004466e9 JNZ 00446833 else): SetTick 0x446860
// at [self+0x1b4+curSlot*4] (004466f7); d[0] = CFortress_GetHorizontalDistanceTo
// (fortress +0x3f0, primaryFortress at fort+0x1c38) FSTP [slotData] (0044671c);
// dz = [t+0x200]-[f+0x200], dx = [t+0x1fc]-[f+0x1fc] into the PUSH slots,
// FastMath_Atan2(dx,dz) RET 8 (00446743), d[1] = atan2 - [fort+0x20c] (00446756);
// d[6]=p[0] (00446771), d[2]=p[1] (0044677d), 1.0-then-FSTP [ECX+0xc] (00446786-89
// rounded slot), d[4]=p[2], 1-p2 at +0x14; then four FMUL p[3] re-reads of the
// ROUNDED d[2..5] slots (004467b3..004467e0); d[7]=2 (004467f2); d[8] = raw dword
// of [model+0xa] (00446805-08); d[9] = FLD 1.0 / FSUB [model+0xa] / FSTP (00446811-1a
// - the scale is read as FLOAT here, not the raw dword); animChannel[2] = 1.0f
// (00446826 FSTP-form store through d[7].i). Inputs are finite floats; dx=dz=0
// when primaryFortress == fortress (the pinned arm).
// M145-5 (this chunk) arms the two review gaps, ASM READ THIS SESSION:
//  * separate target fortress: half the cases put primaryFortress (the field
//    at fort+0x1c38 that 00446704/00446735 read) at fort+0x4000, an in-buffer
//    sub-fort whose +0x1fc..0x20c floats are pinned finite -> CFortress_
//    GetHorizontalDistanceTo 0x004af820 and FastMath_Atan2 0x004ad920 get
//    dx, dz != 0 (the old same-buffer alias forced both to 0.0f).
//  * pNetParams mock: with net != 0, self+0x69c points at a 0x100-byte st.buf.
//    ConfigParam 0x0041f580 mode 6 (0041f64e: AND/clamp chains, stores only
//    into block [self+0x69c]+slot*0x10+slot, +0..+0x14) and SetNetParamValue
//    0x0041f710 mode 6 (0041f81b: TEST EAX,0xffffff00 JLE skips the qword
//    FLDs; the byte loop touches mock +0xd only) run fully. With net == 0 the
//    tail SetParam would read block mode 0 -> caseD_0 FLD qword [ESP+0x1c] =
//    CALLER STACK (pattern-filled -> UNINIT verdict) -> pNetParams stays NULL
//    on that arm, exactly as before.
RE_SELFTEST(0x004466e0, "Comp_InitBehavior_Compass", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x7800);
    st.fill((uint8_t *)fort, 0x7800);
    uint8_t *model = (uint8_t *)st.buf(2, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(3, 4 * 4);
    st.fill(p, 4 * 4);

    int netArg = (int)st.range(0, 1);
    if (netArg) {
        void *netMock = st.buf(4, 0x100);           // mode-4/6 param blocks only
        self->pNetParams = (decltype(self->pNetParams))netMock;
    } else {
        self->pNetParams = 0;                       // callees early-return (JZ 0x41f6db)
    }
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;                        // LinearRamp idiom (uint8_t * at +0x0d8)
    *(float *)(model + 0x0a) = proj_real(st, -3.0f, 3.0f);

    self->fortress = fort;
    void *target = st.range(0, 1) ? (void *)((uint8_t *)fort + 0x4000) : (void *)fort;
    for (int o = 0x1fc; o <= 0x20c; o += 4) {       // target sub-fort: finite coords
        *(float *)((uint8_t *)fort + 0x4000 + o) = proj_real(st, -100.0f, 100.0f);
        *(float *)((uint8_t *)fort + o) = proj_real(st, -100.0f, 100.0f);
    }
    fort->primaryFortress = (CFortress *)target;    // dx,dz != 0 on the separate arm
    *(float *)((uint8_t *)fort + 0x1c38 + 4) = 0;   // keep entry 1 harmless
    for (int i = 0; i < 4; i++)
        p[i].f = proj_real(st, -8.0f, 8.0f);

    st.call<InitCompass_t>(self, (int)st.range(0, 2), p, netArg);
}

typedef void(__attribute__((thiscall)) *InitOscillate_t)(CFortressComponent *, int,
                                                         BehaviorWord *, int);
// 0x00446af0 RET 0xc. net==0 (00446afa JNZ): SetTick 0x446c10, stateFlags &= ~1
// (00446b0d-15 word at +0x438). The d[] block ALWAYS runs (both nets): d[1]=p[0]
// (00446b2d), d[8]=p[1] (00446b39), d[9]=p[2] (00446b45), d[10] = raw dword
// [self+0x598] shotEnergy (00446b4e-54), d[0] = 0 (00446b5f); d[2] = 1.0f/d[1]
// (FLD [0x53bf70]=1.0 then FDIV [EAX+0x4], FSTP +0x8 at 00446b6b); d[3] =
// (0x53bf50 doubled by FADD ST0,ST0)/d[1] (00446b7d); d[4] = [model+0xa] *
// [0x0053bf8c] (00446b91-9a), d[5] = raw dword copy (00446ba3-ac), d[6] = the
// SAME scale*const product recomputed (00446bbb-be), d[7] = raw copy again
// (00446bd3-d6). net != 0 also calls ConfigParam(self, curSlot, 0, 1)
// (00446be8); SetParam(self, curSlot, 1.0, 0, 0, 0) always (00446c00, 6 pushes,
// RET cleaned by ADD ESP,0x18).
RE_SELFTEST(0x00446af0, "Comp_InitBehavior_Oscillate", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 3 * 4);
    st.fill(p, 3 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);

    p[0].f = proj_real(st, 0.25f, 12.0f);       // period: never 0 (FDIV arms stay finite)
    p[1].f = proj_real(st, -6.0f, 6.0f);
    p[2].f = proj_real(st, -6.0f, 6.0f);

    st.call<InitOscillate_t>(self, (int)st.range(0, 2), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitTwoParam_t)(CFortressComponent *, int,
                                                        BehaviorWord *, int);
// 0x00446f20 RET 0xc. net==0 (00446f2a JNZ): SetTick 0x446fa0 (00446f32),
// stateFlags &= ~1 (00446f3d-45). Then d[0] = p[0], d[1] = p[1] raw dword copies
// (00446f57-64). net != 0: ConfigParam(self, curSlot, 6, 1) (00446f76); always
// SetParam(self, curSlot, 1) (00446f85).
RE_SELFTEST(0x00446f20, "Comp_InitBehavior_TwoParam", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    BehaviorWord *p = (BehaviorWord *)st.buf(1, 2 * 4);
    st.fill(p, 2 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];

    st.call<InitTwoParam_t>(self, (int)st.range(0, 2), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitStepSequence_t)(CFortressComponent *, int,
                                                            BehaviorWord *, int);
// 0x00448df0 RET 0xc. net==0 (00448dfb JNZ): SetTick 0x448ef0, d[7]=1 (00448e14),
// JZ tail. net!=0 block (00448e20): MOV WORD [self+0x524],0 stepCounter (00448e24);
// d[5] = x87_ftol(p[0]) via CALL 0x005283d0 (00448e2f-3a); d[1] = [model+0xa] *
// p[1] FSTP-rounded to the slot (00448e49-4f), re-FLD'd and FCOMP dword
// [0x0053bf70]=1.0 (00448e58-5b): TEST AH,0x41 / JNZ skips the store, so the
// clamp d[1] = 1.0f happens ONLY on an ordered STRICT > (NaN keeps its value);
// d[2]=p[2], d[3]=p[3] raw (00448e75-84); d[6]=1 (00448e8d), d[8]=0 (00448e9a).
// TAIL (both nets): d[4] = 4 always (00448ea9); net!=0 ConfigParam(self, curSlot,
// 4, 4) (00448ec7); SetParam(self, curSlot) - only 2 pushes, RET-cleaned by
// ADD ESP,8 (00448ed4/ed9).
RE_SELFTEST(0x00448df0, "Comp_InitBehavior_StepSequence", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);

    int netArg = (int)st.range(0, 1);
    if (netArg) {
        // M145-5: net!=0 -> ConfigParam(curSlot,4,4) at 00448ec7 then the tail
        // SetParam -> caseD_4 (0041f79e: MOV EAX,[block+4]=4 from 0041f5c3,
        // MOV ECX,[self+0xdc+EAX*4], store block+9 - asm read THIS session,
        // only mock/self-buffer traffic). net==0 keeps pNetParams NULL so the
        // tail SetParam early-returns (caseD_0 would FLD caller-stack doubles).
        void *netMock = st.buf(5, 0x100);
        self->pNetParams = (decltype(self->pNetParams))netMock;
    } else {
        self->pNetParams = 0;
    }
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, 0.0f, 2.0f);   // clamp arm needs > 1 sometimes

    // M145-5: the __ftol input at 00448e2f is no longer restricted to small
    // integers - d[5] = x87_ftol(p[0]) runs on fractional, NaN, +-huge and
    // +-0.0 arms (the 1998 __ftol 0x005283d0 maps invalid to EAX=0, proven in
    // Q113's read of its body; identical callee code on both sides here).
    switch (st.range(0, 5)) {
    case 0:  p[0].f = (float)((int32_t)st.range(0, 100) - 50); break;  // integer
    case 1:  p[0].f = proj_real(st, -50.0f, 50.0f); break;             // fractional
    case 2:  *(uint32_t *)&p[0].f = 0x7fc00000u; break;                // +qNaN
    case 3:  *(uint32_t *)&p[0].f = (st.range(0, 1) ? 0x7f800000u : 0xff800000u); break; // +-inf
    case 4:  *(uint32_t *)&p[0].f = st.range(0, 1) ? 0x4f000000u : 0xcf000000u; break;   // +-2e30
    default: *(uint32_t *)&p[0].f = st.range(0, 1) ? 0u : 0x80000000u; break;            // +-0.0
    }
    p[1].f = proj_real(st, -2.0f, 3.0f);        // scale*p1 crosses 1.0 both ways
    p[2].f = proj_real(st, -4.0f, 4.0f);
    p[3].f = proj_real(st, -4.0f, 4.0f);

    st.call<InitStepSequence_t>(self, (int)st.range(0, 2), p, netArg);
}

// ===========================================================================
// Comp_FireHandler_02 0x00445ce0 (M140l-1; asm = the pack dump of THIS session,
// 681 B, LAB_00445ce0..0x00445f86 RET 0xc, no calls). thiscall(self ECX,
// sub E+0x4, p E+0x8, n3 E+0xc).
//   n3 == 0 -> SetTick: EAX=[ECX+0x3d8] (curSlot), MOV [ECX+EAX*4+0x1b4],0x445f90
//     (00445ceb-f9), then the DWORD AND at +0x438 (MOV EAX,[ECX+0x438]; AND AL,
//     0xfe; MOV back - 00445cfc-04). n3 != 0 -> MOV WORD [ECX+0x524],0 (00445d0c).
//   Row EDX = ((sub*3)<<3 - sub)<<2 = 92*sub (00445d27-35); base 0x00546b60.
//   d[1]=sub (00445d24); d[2]=MOVSX row+0x02 (00445d38); d[3] = row+0x18 *
//   [model+0x0a] FSTP'd into the slot, RE-FLD'd, FCOMP qword [0x0053bf68] (Ghidra
//   read_memory 2026-12-02: the DOUBLE 1.0), TEST AH,0x41 / JNZ skips
//   (00445d48-70) -> 1.0f ONLY on an ordered STRICT > 1.0
//   (equal, below and NaN keep the stored value); same shape for d[4] (row+0x1c,
//   00445d79-a1), d[6] (row+0x28, 00445dba-e2), d[7] (row+0x2c, 00445deb-13),
//   and d[5]=MOVSX row+0x03 between them (00445da4).
//   d[8..11] = scale * p[0..3], the scale RE-READ at every store (00445e22/e3a/
//   e4f/e64 - the model pointer at +0x0d8 is re-loaded each time).
//   Four channel blocks: byte row+0x00, byte row+0x01, then d[2] and d[5]
//   (skip 0xff / -1). Each: FLD row float, FMUL scale, FCOM the FLOAT 1.0 at
//   [0x0053bf70] on the UNROUNDED product (TEST AH,0x41 / JNZ keeps it; FSTP
//   ST0 + FLD 1.0 only when strictly above - the opposite of the d[3] shape,
//   which rounds through memory FIRST), then FSTP [ECX + idx*4 + 0xdc]. The
//   index is MOVSX of a BYTE (00445e9c/ed5) or the d[2]/d[5] DWORD, so a store
//   reaches self-0x124 .. self+0x2bc. d[12]/d[13] copy the RAW dword back, after
//   a fresh [ECX+0x1d4] and a re-read d[2]/d[5] (00445f18-28, 00445f64-74);
//   d[0] = 0 last (00445f80).
// The fixture sits 0x400 into its buffer so a wide channel index stays inside
// compared memory instead of faulting.
// ===========================================================================
static_assert(0x400 + sizeof(CFortressComponent) <= 0x1000, "firehandler02 fixture fits");
typedef void(__attribute__((thiscall)) *FireHandler02_t)(CFortressComponent *, int,
                                                         const uint8_t *, int);
RE_SELFTEST(0x00445ce0, "Comp_FireHandler_02", 400)
{
    uint8_t *base = (uint8_t *)st.buf(0, 0x1000);
    CFortressComponent *self = (CFortressComponent *)(base + 0x400);
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    uint8_t *p = (uint8_t *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);

    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    // the scale drives BOTH clamp families (both clamp FROM ABOVE at 1.0): < 0,
    // == 0, 0 < s <= 1 (the M140l-1 arm: the old C forced these to 1.0f), > 1,
    // NaN, +-0.0 and a huge value that puts every channel above 1.0.
    switch (st.range(0, 6)) {
    case 0: *(float *)(model + 0x0a) = 0.0f; break;
    case 1: *(float *)(model + 0x0a) = -1.0f; break;
    case 2: *(float *)(model + 0x0a) = proj_real(st, 0.0f, 0.5f); break;
    case 3: *(float *)(model + 0x0a) = proj_real(st, 1.0f, 40.0f); break;
    case 4: *(uint32_t *)(model + 0x0a) = 0x7fc00000u; break;                    // qNaN
    case 5: *(uint32_t *)(model + 0x0a) = st.range(0, 1) ? 0x80000000u : 0u; break; // -0.0/0.0
    default: *(uint32_t *)(model + 0x0a) = 0x4f000000u; break;                   // +2e30
    }
    for (int i = 0; i < 4; i++) *(float *)(p + 4 * i) = proj_real(st, -8.0f, 8.0f);

    // rows 0..7 are the shipped preset rows (mostly 0xff/-1 channel bytes); a
    // quarter of the cases walk further into the following .rdata so the
    // wide-index channel stores and the d[12]/d[13] read-backs get exercised.
    int sub = (st.range(0, 3) == 0) ? (int)st.range(0, 63) : (int)st.range(0, 7);
    st.call<FireHandler02_t>(self, sub, p, (int)st.range(0, 1));
    st.ret(self->behaviorTick[slot]);        // 0x00445f90 on the n3 == 0 arm
    st.ret(self->stateFlags);                // bit 0 cleared only on that arm
    st.ret((uint32_t)self->stepCounter);     // WORD store on the other arm
    // Record the whole slot block: the buffer compare sees these too, but one
    // st.ret per site names WHICH clamp diverged (M140l-1 found d[3] this way).
    BehaviorWord *blk = (BehaviorWord *)(void *)self->slotBlock[slot];
    for (int i = 0; i < 16; i++) st.ret(blk[i].u);
}

// ===========================================================================
// Comp_TickBehavior_PulseChannel 0x00445f90 (M140l-4; asm.py/fnctx.py THIS session,
// 1,869 B, LAB_00445f90..0x004466dc plain RET). thiscall(self).
//   Gate 0x00445fa1-d1 (stepCounter word / energy vs abilityDrain), then d[0] is the
//   phase: SUB ECX,0 / DEC / DEC at 0x00446007-14 -> 0 = 0x00446022, 1 = 0x00446142,
//   2 = 0x004464e5 (BELOW the phase-1 block), anything else returns (0x0044601a).
//   Phase 0 falls into 1 (INC at 0x00446140), phase 1 into 2 (INC at 0x004464e3).
//   M140l-4: the C ran the phase-1 block on phase 2 too; the phase arm below (d[0]
//   drawn from -1..3, so phase 2 is a quarter of the cases) bites on that.
// The fixture keeps isAuthority = 0: the authority part of phase 1 spawns projectiles
// (0x00444460) and needs a live game. Everything else runs: the 0x00446271 preset
// block (row bytes +6..+9 -> animChannel and d[2..7]), both StepAnimChannel ramps
// (0x0044dd80, mode 0), the disarm and the stepCounter/cue tail. The camera
// controller [0x005bde80] is dereferenced unguarded at 0x00446665: it points at a
// buffer whose first dword is never self->fortress, so the sound cue at 0x00446680
// (g_SoundMgr is NULL at start-up) is never reached. Rows 0..31 of the preset table
// (0x00546b60, 92 B) cover 0xf (script-state bytes 0x005470c6..cd), 0x11 and 0x12.
// The fixture sits 0x400 into its buffer because MOVSX'd row bytes index animChannel
// from self-0x124 to self+0x2bc.
// ===========================================================================
typedef void(__attribute__((thiscall)) *PulseChannel_t)(CFortressComponent *);
RE_SELFTEST(0x00445f90, "Comp_TickBehavior_PulseChannel", 400)
{
    uint8_t *base = (uint8_t *)st.buf(0, 0x1000);
    CFortressComponent *self = (CFortressComponent *)(base + 0x400);
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    uint32_t *cam = (uint32_t *)st.buf(2, 0x10);
    st.fill(cam, 0x10);
    cam[0] = (uint32_t)(uintptr_t)self->fortress ^ 1u;      // never "views" this fortress
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;

    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    self->isAuthority = 0;
    *(float *)(model + 0x0a) = (st.range(0, 3) == 0) ? proj_real(st, 1.0f, 4.0f)
                                                     : proj_real(st, 0.0f, 1.0f);

    BehaviorWord *d = self->slotData;
    d[0].i = (int32_t)st.range(0, 4) - 1;                    // -1, 0, 1, 2, 3
    d[1].i = (int32_t)st.range(0, 31);
    // channel indices: -1 (skip) or a real channel; params small so the ramps end in
    // either state (StepAnimChannel returns 1 only when the velocity is 0).
    d[2].i = st.range(0, 2) ? (int32_t)st.range(0, 15) : -1;
    d[5].i = st.range(0, 2) ? (int32_t)st.range(0, 15) : -1;
    d[3].f = proj_real(st, -2.0f, 0.0f);
    d[4].f = proj_real(st, 0.0f, 2.0f);
    d[6].f = proj_real(st, -2.0f, 0.0f);
    d[7].f = proj_real(st, 0.0f, 2.0f);
    for (int i = 8; i < 16; i++) d[i].f = st.range(0, 2) ? proj_real(st, -1.0f, 1.0f) : 0.0f;

    self->stepCounter = (uint16_t)st.range(0, 1);
    self->energy = proj_real(st, 0.0f, 10.0f);
    self->abilityDrain = proj_real(st, 0.0f, 10.0f);
    self->shotEnergy = proj_real(st, 0.0f, 10.0f);
    self->unk554 = proj_real(st, -10.0f, 10.0f);

    st.call<PulseChannel_t>(self);
    // one st.ret per field so a FAIL names the site (the buffer compare sees them too)
    st.ret(self->behaviorTick[slot]);
    st.ret(self->stateFlags);
    st.ret((uint32_t)self->stepCounter);
    BehaviorWord *blk = (BehaviorWord *)(void *)self->slotBlock[slot];
    for (int i = 0; i < 16; i++) st.ret(blk[i].u);
    for (int i = 0; i < 16; i++) st.ret(self->animChannel[i]);
}

typedef void(__attribute__((thiscall)) *InitActuator_t)(CFortressComponent *, int,
                                                        BehaviorWord *, int);
// 0x004497e0 RET 0xc (asm pack, read THIS session). net==0 (004497f0 JNZ):
// SetTick 0x449900 (004497f8), stateFlags &= ~1 (00449803-14); EAX = isAuthority
// (+0x624) read at 00449809, TEST/JZ 0044981a skips the cue block: sub==0 ->
// cue 0x4c (00449847), sub==1 -> cue 0x5a (00449826), else no call. The cue call
// 00449866: MOV ECX,[0x005b78c8] then CALL 0x005223c0 SoundSetChannelPos(this=mgr,
// PUSH cue, posX +0x1fc, [0x00589a84] cam-Y, posZ +0x200, 0) - the st_pin_sound_gate
// recipe (channel table mgr+0x394 -> embedded mgr+0x400, entry stride 0x1C; cue 0x5a
// reaches mgr+0xDD8..0xDF4 so the manager buffer is 0xE10, not 0xC00).
// The d[] block ALWAYS runs: d[0]=p[0] raw (0044987b); d[1] = x87_ftol(p[1]) via
// CALL 0x005283d0 (0044987f-8f); d[2] = p[2]*[model+0xa] (00449898-9e); d[4] =
// -(p[3]*[model+0xa]) with FCHS before the FSTP (004498b3-bb); d[3] = sub raw
// (004498c4). net != 0: ConfigParam(6,1) (004498d6); SetParam(1) (004498e5).
RE_SELFTEST(0x004497e0, "Comp_InitBehavior_Actuator", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x210);
    st.fill((uint8_t *)fort, 0x210);
    uint8_t *model = (uint8_t *)st.buf(2, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(3, 4 * 4);
    st.fill(p, 4 * 4);
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0xE10);   // cue 0x5a channel entry at +0xDD8

    int netArg = (int)st.range(0, 1);
    if (netArg) {
        // M145-5: net!=0 -> ConfigParam(curSlot,6,1) (004498d6) then SetParam
        // -> mode 6 (0041f81b: block+4 = 1 from 0041f659, TEST 0xffffff00 JLE
        // skips the double FLDs, byte loop over mock+0xd only; caseD_4 tail
        // 0041f79e reads self+0xdc[4]). Both touch mock + self buffer only
        // (asm read THIS session). net==0 keeps NULL: tail caseD_0 would FLD
        // caller-stack qwords (UNINIT verdict).
        void *netMock = st.buf(5, 0x100);
        self->pNetParams = (decltype(self->pNetParams))netMock;
    } else {
        self->pNetParams = 0;
    }
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);
    self->fortress = fort;
    *(float *)((uint8_t *)fort + 0x1fc) = proj_real(st, -100.0f, 100.0f);
    *(float *)((uint8_t *)fort + 0x200) = proj_real(st, -100.0f, 100.0f);
    self->isAuthority = (st.range(0, 2) == 0) ? 0 : (int32_t)st.range(1, 4);

    st_pin_sound_gate(st, sndMgr);

    p[0].f = proj_real(st, -8.0f, 8.0f);
    // M145-5: d[1] = x87_ftol(p[1]) at 0044987f-8f now sees fractional, NaN,
    // +-inf, +-2e30 and +-0.0 inputs (1998 __ftol 0x005283d0 -> EAX=0 for the
    // invalid arms; identical callee on both sides, no memory side effects).
    switch (st.range(0, 5)) {
    case 0:  p[1].f = (float)((int32_t)st.range(0, 100) - 50); break;
    case 1:  p[1].f = proj_real(st, -50.0f, 50.0f); break;
    case 2:  *(uint32_t *)&p[1].f = 0x7fc00000u; break;
    case 3:  *(uint32_t *)&p[1].f = (st.range(0, 1) ? 0x7f800000u : 0xff800000u); break;
    case 4:  *(uint32_t *)&p[1].f = st.range(0, 1) ? 0x4f000000u : 0xcf000000u; break;
    default: *(uint32_t *)&p[1].f = st.range(0, 1) ? 0u : 0x80000000u; break;
    }
    p[2].f = proj_real(st, -6.0f, 6.0f);
    p[3].f = proj_real(st, -6.0f, 6.0f);

    // sub 0/1 arm the cue calls (0x4c / 0x5a), sub 3 arms the no-call fall-through
    // (DEC/SUB chain at 0044981e-24).
    int sub = (int)st.range(0, 2);
    if (st.range(0, 4) == 4) sub = 3;
    st.call<InitActuator_t>(self, sub, p, netArg);
}

// ===========================================================================
// Comp_TickBehavior_MuzzleLead 0x004488a0 (M140l-6a; sed slices of strat_all.asm THIS
// session, LAB_004488a0..0x00448dc4 plain RET). thiscall(self).
// Armable subset: d[0] drawn from {-1, 0, 1, 4, 6, 7} with (self + 0x400) pinned 0.
//   * cases 0/1 (0x004488c0/0x004488f1) call StepAnimChannel 0x0044dd80 (mode 0) and then
//     JMP 0x00448cda: the shared tail (asm 94523-94535, read THIS session) is
//       00448cda FLD [ESP+0xc] (the vel slot) / 00448cde FCOMP [0x0053bf74] = 0.0f
//       / 00448ce6 TEST AH,0x40 / 00448ce9 JZ 0x00448dbe / 00448cf5 INC [d]
//     so INC runs ONLY when C3 is SET: vel EQUALS 0.0f or is NaN (FpuEq). StepAnimChannel
//     mode 0 stores vel = 0.0f whenever it clamps (0044de05 MOV dword [EDX],0) and a NaN
//     vel reaches that same clamp through the 0044ddae swap arm, so drawing
//     animChannel[1] >= 0.9 (0.1 step to target 1.0) or d[1] = 0.0f/NaN arms the INC;
//     channels below 0.9 and positive vel arms keep vel != 0 (no INC). The shipped C had
//     the test inverted (`if (!FpuEq) d[0]++;`): cases 0/1 with the clamp arm drawn bite.
//   * case 4 with (self+0x400) == 0 takes LAB_00448cfe (asm 94536: MOV dword [EAX],0x1):
//     d[0] = 1, no engine calls. Case 6 with the null target only writes +0x52c = 1.0f
//     (00448db4). -1/7 take the JA default 0x00448dbe (unsigned, so negative too).
//   * NOT armable (and never drawn): case 2/3 (GetMuzzleWorldPosition +
//     Comp_SpawnAttachedEffect run the projectile engine) and case 4 with a NON-null
//     target (same calls plus the fortress move). Case 5 is left out as well: its sound
//     call 00448d76 CALL 0x005221c0 SoundAccumChannel is NOT guarded by [0x00574cd0]
//     (unlike the 0x005223c0 calls in cases 2/3/4, which the [0x00574cd0] = 1 pin skips),
//     and this session did not verify what manager buffer 0x005221c0 needs (the
//     st_pin_sound_gate recipe covers 0x005223c0 only).
// ===========================================================================
typedef void(__attribute__((thiscall)) *MuzzleLead_t)(CFortressComponent *);
RE_SELFTEST(0x004488a0, "Comp_TickBehavior_MuzzleLead", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));

    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    *(uint32_t *)((uint8_t *)self + 0x400) = 0;   // target fortress: case 4/6 null arms
    RE_GLOBAL(uint32_t, 0x00574cd0) = 1;          // skip the 0x005223c0 sound gate (cases 2-4)

    BehaviorWord *d = self->slotData;
    switch (st.range(0, 5)) {                     // -1 and 7 both take the JA default
    case 0: d[0].i = -1; break;
    case 1: d[0].i = 0;  break;
    case 2: d[0].i = 1;  break;
    case 3: d[0].i = 4;  break;
    case 4: d[0].i = 6;  break;
    default: d[0].i = 7; break;
    }

    const uint32_t kQNaN = 0x7fc00000u;
    // case 0: vel in = 0.1f (0x004488df), target 1.0 -> clamp (vel out = 0) when chan >= 0.9
    if (st.range(0, 3) == 0)      self->animChannel[1] = proj_real(st, 0.9f, 2.0f);
    else if (st.range(0, 3) == 1) memcpy(&self->animChannel[1], &kQNaN, 4);
    else                          self->animChannel[1] = proj_real(st, -5.0f, 0.9f);
    // case 1: vel in = d[1] raw dword (0x0044890d), target 0.2
    if (st.range(0, 3) == 0)      self->animChannel[2] = proj_real(st, 0.15f, 0.5f);
    else if (st.range(0, 3) == 1) memcpy(&self->animChannel[2], &kQNaN, 4);
    else                          self->animChannel[2] = proj_real(st, -2.0f, 0.15f);
    switch (st.range(0, 3)) {
    case 0: d[1].f = 0.0f; break;                            // vel never moves -> stays 0 -> INC
    case 1: memcpy(&d[1].f, &kQNaN, 4); break;               // NaN -> swap arm clamps, vel = 0
    case 2: d[1].f = proj_real(st, 0.01f, 0.1f); break;      // positive: clamps only near 0.2
    default: d[1].f = proj_real(st, -0.3f, -0.01f); break;   // negative vel arms
    }
    d[2].f = proj_real(st, -4.0f, 4.0f);                     // read only in unarmable cases
    d[3].f = proj_real(st, -4.0f, 4.0f);
    d[4].f = proj_real(st, -4.0f, 4.0f);

    st.call<MuzzleLead_t>(self);
    // one st.ret per observable site so a FAIL names it (the buffer compare sees them too)
    st.ret(self->slotData[0].u);          // INC / =1 / unchanged: the whole point of the test
    st.ret(self->energy);                 // +0x558, zeroed in case 0
    st.ret(self->animChannel[1]);
    st.ret(self->animChannel[2]);
    st.ret(self->f52c);                   // +0x52c, 1.0f in case 6
}

typedef void(__attribute__((thiscall)) *RingSpawn_t)(CFortressComponent *);
// 140l-7a (session 545, 2026-12-06): Comp_TickBehavior_RingSpawn 0x004472d0 - the asm.py dump
// was read IN FULL THIS session (LAB_004472d0..0x004476ae, SUB ESP,0x48 + PUSH ESI/EDI, plain
// RET, __thiscall(self)). The body was called "not armable" only for the ring block; every
// other path arms with four pins:
//  * self->isAuthority (+0x624) = 1 -> ready comes from the FCOMPP at 004472e1-f4 (FLD
//    shotEnergy; FLD energy; TEST AH,0x1 = C0 LESS-or-NaN -> 0, else 1, so EQUAL gives 1) and
//    Net_GetParam 0x0041fff0 is never called;
//  * self->pNetParams (+0x69c) = 0 -> the epilogue Net_SetParam 0x0041f710 (00447694-a6) reads
//    [this+0x69c], sees 0 and returns (the same arm as the 0x0044bf70 test);
//  * g_TickInFrame [0x00574cd0] = 1 -> both 0x005223c0 cue calls (00447377, 00447407) are off;
//  * d[10] (+0x28) != d[9] (+0x24) at the post-increment compare 0044744a (CMP ECX,EDX BEFORE
//    LEA EDI,[ECX+1]; MOV [EAX+0x28],EDI), so the 0x00447458-0044761e ring block never runs and
//    Comp_SpawnAttachedEffect 0x00449be0 is not called (that path needs the projectile engine
//    and the un-initialised free chain - see the 0x00449be0 test). Its x87 stores: M138k.
// Arms that carry the differential:
//  * d[8] (+0x20) drawn over -1..4: 00447328 `CMP ECX,0x3; JA 0x00447694` is UNSIGNED, so -1 and
//    4 both take the default; d[8] = 0 stores 1 at 00447338 and FALLS THROUGH into case 1.
//  * case 3 (0044764f-66: StepAnimChannel(self,&animChannel[1],1,0.0f,d[2].f,&d[4].f,0)) - that
//    callee returns 1 when its vel ends 0.0/NaN (tail FCOMP 0.0 + TEST AH,0x40 = C3, per the
//    0x0044dd80 test), so d[4] = 0.0f or NaN arms the store trio 00447675 (animChannel[1] = 0),
//    0044767b (behaviorTick[curSlot] = 0) and 00447686-8e (MOV EAX,[ESI+0x438]; OR AL,0x1;
//    MOV [ESI+0x438],EAX): bit 0 set with ALL 32 bits kept. The shipped C cleared bits 1-7 with
//    `(f & 0xffffff00u) | 1u`, so drawing stateFlags with bits 1-7 set is the bite.
//  * case 2 threshold 00447631-44: `FLD dword [EDX+0x1d4c]` loads fort->field1d4c (a uint32_t
//    dword, component.h:1201) as RAW FLOAT BITS - memcpy, exactly as component.cpp:7081 does; an
//    integer conversion is NOT the same value. FCOMP d[7].f + TEST AH,0x41 -> INC d[8] only when
//    ordered and STRICTLY greater, so the exact-equality arm must keep d[8] = 2.
RE_SELFTEST(0x004472d0, "Comp_TickBehavior_RingSpawn", 300)
{
    const uint32_t kNaNBits = 0x7fc00000u;
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    // every read of the fortress stops at +0x1d4c/+0x1d50 here (posX/posZ/posY live only in
    // the skipped cue and ring paths), so 0x1d50 bytes covers each arm
    CFortress *fort = (CFortress *)st.buf(1, 0x1d50);
    st.fill((uint8_t *)fort, 0x1d50);

    self->isAuthority = 1;
    self->pNetParams = 0;
    RE_GLOBAL(uint32_t, 0x00574cd0) = 1;              // skip the 0x005223c0 cue gate
    const int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    BehaviorWord *d = (BehaviorWord *)self->slotBlock[slot];
    self->slotData = d;
    self->fortress = fort;

    d[8].i = (int32_t)st.range(0, 5) - 1;             // -1..4 (the JA default is unsigned)
    d[10].i = (int32_t)st.range(0, 5);
    d[9].i = d[10].i + 7;                            // stays unequal across the post-increment
    d[6].i = (int32_t)st.range(0, 20);               // spawn arg (never read: see header)

    switch (st.range(0, 4)) {                        // ready = (energy >= shotEnergy)
    case 0: self->energy = 3.0f; self->shotEnergy = 3.0f; break;              // equal -> 1
    case 1: self->shotEnergy = 3.0f; memcpy(&self->energy, &kNaNBits, 4); break;  // NaN -> 0
    case 2: self->energy = proj_real(st, 4.0f, 9.0f);
            self->shotEnergy = proj_real(st, -9.0f, 4.0f); break;             // above -> 1
    case 3: self->energy = proj_real(st, -9.0f, 0.0f);
            self->shotEnergy = proj_real(st, 0.0f, 9.0f); break;              // below -> 0
    default: self->energy = proj_real(st, -5.0f, 5.0f);
             self->shotEnergy = self->energy; break;                          // equal -> 1
    }

    // StepAnimChannel lo/hi (d[1], d[2]) and its three vel slots: d[3] in case 1, d[5] in
    // case 2, d[4] in case 3. The vel draw arms both return legs (0.0f/NaN -> 1, else -> 0).
    d[1].f = proj_real(st, -4.0f, 4.0f);
    d[2].f = proj_real(st, -4.0f, 4.0f);
    switch (st.range(0, 3)) {
    case 0: d[3].f = 0.0f; d[4].f = 0.0f; break;
    case 1: memcpy(&d[3].f, &kNaNBits, 4); memcpy(&d[4].f, &kNaNBits, 4); break;
    case 2: d[3].f = proj_real(st, 0.01f, 2.0f); d[4].f = proj_real(st, 0.01f, 2.0f); break;
    default: d[3].f = proj_real(st, -2.0f, -0.01f); d[4].f = proj_real(st, -2.0f, -0.01f); break;
    }
    d[5].f = (st.range(0, 3) == 0) ? 0.0f : proj_real(st, -2.0f, 2.0f);
    self->animChannel[1] = (st.range(0, 2) == 0) ? proj_real(st, 0.9f, 2.0f)
                                                 : proj_real(st, -3.0f, 0.9f);

    // case-2 threshold pair (00447631/37), with an exact-equality arm on the raw bits
    const float thr = proj_real(st, -20.0f, 20.0f);
    memcpy(&fort->field1d4c, &thr, 4);
    d[7].f = (st.range(0, 2) == 0) ? thr : proj_real(st, -20.0f, 20.0f);

    uint32_t flags = st.rand();
    if (st.range(0, 1)) flags |= (st.rand() & 0xfeu);   // bits 1-7 set: the stateFlags bite
    self->stateFlags = flags;

    st.call<RingSpawn_t>(self);
    // one st.ret per observable site so a FAIL names it (the buffer compare sees them too)
    st.ret(self->slotData[8].u);                    // 00447338/004473af/00447641/00447646
    st.ret(self->slotData[10].u);                   // 0044744f post-increment
    st.ret(self->stateFlags);                       // 00447686-8e OR AL,0x1, all bits kept
    st.ret(self->animChannel[1]);                   // 004473bc raw copy / 00447675 zero
    st.ret(self->behaviorTick[self->curSlot]);      // 0044767b disarm
    st.ret(self->energy);                           // 00447478 (ring path never runs here)
}

typedef int(__attribute__((thiscall)) *SpawnAttached_t)(CFortressComponent *, const Vec3f *,
                                                        const Vec3f *, ProjArchetype *,
                                                        int, float *);
// 0x00449be0 RET 0x14 (asm pack, read THIS session): a 0x22C-byte CProjectile built on
// the ENGINE stack (SUB ESP,0x22c at 00449be0), not in an st.buf - so the obj's own
// bytes are never comparable; what is compared is the outPos buffer (arg5), the
// component/fortress buffers, and the fault parity.
//  * ctor: dwords +0x00..0x0c, +0xa0, +0xe8, +0xec..0x108, +0x1e0..+0x1fc, +0x200,
//    +0x208..0x210 zeroed (00449bf0-00449c95) plus the two Clear helpers 0x00403850
//    (+0x10) and 0x00405950 (+0x21c); +0xf8 = 0xFFFFFFFF (00449c2f).
//  * gate 00449c9a: g_NetSession_574644 != 0 && fortress != 0 && [fort+0x4700] == 0 ->
//    Proj_Destroy 0x00466620 + XOR EAX,EAX / RET. The gate arm is drawn 1-in-8.
//  * Proj_InitFromArchetype(obj, arch = arg3, pos = arg1) at 00449cde (push order
//    E+0x4 then E+0xc -> ECX=obj, [ESP+4] = arg3, [ESP+8] = arg1): the row comes from
//    PROJ_ARCHETYPES pinned by st_pin_archetype; collisionFlags = arch->collisionMask
//    (mirror, projectile.cpp:195 read THIS session), so an EVEN mask keeps the
//    CollisionUpdate body inert at 0046b91b, and arch->flags & ~0xF0000 + the > 0
//    pos.y pin the sweeps and the ground/impact arms off (grids, entity list and the
//    effect chain never get touched - their pins are the CollisionUpdate test's, and
//    that function is differential-tested there; only the enter/exit arms are wanted
//    here, so collisionMask bit 0 is drawn 1-in-3 and the rest stays pinned).
//  * then +0x114 = ownerPlayer byte (00449ce3), +0x70 = arg4, +0x16c..+0x174 = arg2
//    3 dwords, +0xfc = 1, +0xf8 = self, +0x11c/+0x118 = ownerFortress/fortress,
//    +0x214 = 1 (isLocal), +0x218 = 0 (00449cf0-00449d5a); CollisionUpdate(obj) at
//    00449d61; outPos = obj+0x16c..0x174 copy (00449d66-8b); ESI = [0x00574cb8] read
//    BEFORE the final Proj_Destroy at 00449d94.
//  * EXPECT a paired fault on every non-gate case AND on the gate cases: Proj_Destroy
//    reaches 00466643 CALL 0x00523220 (SmartHeap free) with +0xfc == 0, and the free
//    engine is never initialised in the selftest process - exactly the situation the
//    0x00466620 test documents (fault inside the first free, state-identical both
//    sides). Nothing past that free (second free, +0x000..0x0c clears, the RET, the
//    st.ret below) can run; buffers and fault parity carry the differential.
RE_SELFTEST(0x00449be0, "Comp_SpawnAttachedEffect", 200)
{
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x7800);
    Vec3f *initPos = (Vec3f *)st.buf(2, 0x10);
    Vec3f *copyPos = (Vec3f *)st.buf(3, 0x10);
    float *outPos = (float *)st.buf(4, 0x10);
    ProjModelData *mdl = (ProjModelData *)st.buf(5, 0x20);
    st.fill(comp, sizeof(CFortressComponent));
    st.fill((uint8_t *)fort, 0x7800);
    st.fill(initPos, 0x0c);
    st.fill((uint8_t *)copyPos, 0x0c);
    st.fill(mdl, 0x0e);
    mdl->frames = proj_real(st, -8.0f, 8.0f);

    st_seed_crt_rand(st);                        // 4 draws inside InitFromArchetype
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;

    comp->fortress = fort;
    comp->ownerFortress = fort;                  // +0x3f4
    *(uint8_t *)((uint8_t *)comp + 0x3f9) = (uint8_t)st.range(0, 0xff);  // ownerPlayer

    bool gate = (st.range(0, 7) == 0);
    if (gate)
        *(uint32_t *)((uint8_t *)fort + 0x4700) = 0;   // inactive fortress -> Destroy path
    else
        *(uint32_t *)((uint8_t *)fort + 0x4700) = st.range(1, 9);
    // the gate only tests != 0 (00449c9a CMP [0x00574644], ESI); raw store keeps the
    // typed RE_GLOBAL out of the way (void* -> typed pointer is rejected).
    RE_GLOBAL(uint32_t, 0x00574644) = gate ? 0x77777777u : 0u;

    int aidx = (int)st.range(0, 20);
    ProjArchetype *ta = PROJ_ARCHETYPES + aidx;
    st_pin_archetype(st, ta, mdl);
    ta->flags &= ~0xF0000u;                      // vtable cell tests off (CollisionUpdate recipe)
    ta->payload = 0;
    ta->collisionMask = (st.range(0, 2) == 0) ? (st.rand() | 1u) : (st.rand() & ~1u);
    ta->terrCheckMs = 0; ta->fortCheckMs = 0; ta->mineCheckMs = 0;  // row default (00466c42-ish)

    copyPos->x = (float)((int32_t)st.range(0, 80) - 40);
    copyPos->y = proj_real(st, 1.0f, 9.0f);      // pos.y > 0 keeps the ground arm off
    copyPos->z = (float)((int32_t)st.range(0, 80) - 40);

    int arg4 = (int)st.rand();
    st.call<SpawnAttached_t>(comp, initPos, copyPos, ta, arg4, outPos);
    for (int i = 0; i < 3; i++)
        st.ret(*(uint32_t *)(outPos + i));       // only reached if no fault (see header)
}

typedef void(__attribute__((thiscall)) *InitAllSlots_t)(CFortressComponent *, int);
// 0x00449f50 RET 4 (asm pack, read THIS session): six unrolled blocks i=0..5, each
// MOVSX byte [def+0x140+2i], TEST/JZ skip; on non-zero: [self+0x3d8] = i,
// [self+0x1d4] = self+0x1d8+0x40i (00449f68/ae/b4..), then PUSH net / PUSH def+0x14c+
// 0x10i / PUSH MOVSX [def+0x141+2i] / CALL [MOVSX-type*4 + 0x005477e8]. The table was
// dumped THIS session: entry 0 NULL, entry 1 = 0x0044a190 (DualSensorAnim), entries
// 17..50 and 52..63 = 0x0044dd70 = bytes c2 0c 00 = a do-nothing RET 0xc (read_memory
// THIS session), entry 51 = 0x0044dc90 (LinearChannelRamp init, differential-tested at
// 0x0044dc90). kBehaviorInit (component.cpp:115) is a cast of that SAME original table,
// so Together runs the hooked rebuilds through it. Armed: skip (0), the no-op (17) and
// the ramp init (51); the ramp's p[0] (params at def+0x14c) is pinned to an integer
// float 0..15 so its ftol channel index stays inside the animChannel block.
RE_SELFTEST(0x00449f50, "Comp_InitAllBehaviorSlots", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *def = (uint8_t *)st.buf(1, 0x240);
    st.fill(def, 0x240);
    uint8_t *model = (uint8_t *)st.buf(2, 0x10);
    st.fill(model, 0x10);

    self->pNetParams = 0;
    self->def = (CComponentDef *)def;
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);

    for (int i = 0; i < 6; i++)
        *(uint8_t *)(def + 0x140 + 2 * i) = 0;
    int e = (int)st.range(0, 5);
    def[0x140 + 2 * e] = (st.range(0, 1) ? (uint8_t)17 : (uint8_t)51);
    if (st.range(0, 2) == 0 && e > 0)            // two enabled slots at once
        def[0x140 + 2 * (e - 1)] = 17;
    for (int i = 0; i < 6; i++) {
        uint8_t t = def[0x140 + 2 * i];
        if (t == 51) {
            *(float *)(def + 0x14c + 0x10 * i + 0)  = (float)(int32_t)st.range(0, 15);
            *(float *)(def + 0x14c + 0x10 * i + 4)  = proj_real(st, -4.0f, 4.0f);
            *(float *)(def + 0x14c + 0x10 * i + 8)  = proj_real(st, -4.0f, 4.0f);
            *(float *)(def + 0x14c + 0x10 * i + 0xc) = proj_real(st, -4.0f, 4.0f);
        }
        def[0x141 + 2 * i] = (uint8_t)st.range(0, 17);  // sub (preset id for entry 1 only)
    }

    st.call<InitAllSlots_t>(self, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitType8_t)(CFortressComponent *, int,
                                                     const BehaviorWord *, int);
// M140h-1 (2026-11-30): Comp_InitBehavior_Type8 0x0044bf70, RET 0xc (asm.py dump IN
// FULL THIS session). Indexes the kBehaviorInit slot-8 preset table 0x00548598 with
// *40 (0044bfac `8d0c80 LEA ECX,[EAX+EAX*4]` + 0044bfaf `c1e103 SHL ECX,3`): byte
// +0x00 (0044bfb2 MOVSX -> d[1]), floats +0x08/+0x0c/+0x10 (0044bfdd/0044c00e/
// 0044c03f FLD x ModelScale, clamp-to-1.0f only when strictly above at 0044bff2/
// 0044c023/0044c054), bytes +0x18/+0x19 (0044c064/0044c07a MOVSX -> d[6]/d[7]),
// floats +0x1c/+0x20/+0x24 (0044c08a/0044c0c1/0044c0ec, same clamp). d[13] = arg1
// (0044bf88), d[0] = p[0] raw, d[2] = p[1]*scale and d[11] = p[2]*scale (no clamp,
// 0044bfc2/0044c123), d[12] = 0 (0044c138), tick 0x44c180 armed via behaviorTick
// [curSlot] (0044bf91). This is the differential that catches the 36-vs-40 preset
// struct bug: the five late fields only move for presetIdx >= 1, so the id ladder
// spans 0..8 (rows 0..2 hold non-zero data per read_memory 0x00548590..64f THIS
// session; higher ids read zero/garbage rows but stay inside .rdata on both sides).
// pNetParams NULL -> Net_ConfigParam 0x0041f580 / Net_SetParam 0x0041f710
// early-return (same arm as the 0x0044a190 test).
RE_SELFTEST(0x0044bf70, "Comp_InitBehavior_Type8", 240)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 3 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    // scale spans 0..3 so the six clamped table floats cross the >1.0 boundary both ways
    *(float *)(model + 0x0a) = proj_real(st, 0.0f, 3.0f);
    p[0].u = st.rand();
    p[1].f = proj_real(st, -8.0f, 8.0f);
    p[2].f = proj_real(st, -8.0f, 8.0f);

    st.call<InitType8_t>(self, (int)st.range(0, 8), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitDualSensor_t)(CFortressComponent *, int,
                                                          BehaviorWord *, int);
// 0x0044a190 RET 0xc (asm pack, read THIS session). Reads the preset row
// g_PresetDualSensor (0x00547928) at preset*28 (SHL 3 / SUB / SHL 2, 0044a1ab-bc; the
// row bytes were dumped THIS session - presets 0..17 known, t[0] channel in {1,2,3,4,
// 0x10}, t[2]/t[3] sensor ids in {1,3,5,7,8,0x15}). SetTick 0x44a540 first (0044a1a0).
// d[0] = MOVSX t[0] (0044a1bf); d[1] = [model+0xa] * p[0] (0044a1d2-dd); d[2..3] =
// t[+8], t[+0xc] * scale then clamp-to-1 (0044a1e6..0044a242, FCOMP qword [0x53bff0],
// store 1.0f only on ordered STRICT >); d[7]/d[8] = t[+0x10]/t[+0x14] * scale, stored
// at +0x1c/+0x20 with the same clamp; d[4..6]/d[9] = MOVSX t[1]/t[2]/t[3]/t[0x18]
// (0044a2a4-2e1). start = t[+4]*scale FCOM dword [0x53bff8] (0044a2f3-ff: every known
// row has t[+4] = 0, so the 1.0 clamp is NEVER taken - hole). 0044a308-1b:
// FLD d[1], FMUL dword [0x0053bffc] = -0.5f, ECX = d[0], FSUBR ST0,ST1 (ST1 = start)
// => animChannel[d[0]] = start - (d[1] * -0.5f), one FSTP, then FSTP ST0 pops start.
// Class switch (dumped tables 0x0044a47c / 0x0044a4d8, identical): id 0..4 -> 0,
// 5,6 -> 1, 7,8 -> 2, 9,10 -> 0, 0xb..0xe -> 1, 0xf..0x14 -> 0, 0x15,0x16 -> 1,
// > 0x16 -> 2. c==2 evaluates CFortressComponent_EvaluateSensorInput 0x0044dee0 with
// the RAW id (all table ids are the pointer-free 0..8 / 21 / 22 modes of that test);
// a lands at the E+0x8 arg slot (0044a375), b at E+0x4 (0044a399); d[9] != 0 forces
// c2 = 2, b = 0 (0044a3b4- b9 - t[0x18] is 0 in all read rows, hole). code switch
// 0044a3c1-2f: c1==2: a FCOMP [0x0053c000] TEST AH,0x40 (EQ-or-NaN) -> a!=0 -> 9,
// else 6/7 (+1 when b EQ-or-NaN 1.0); c1==0: 0(+c2==2)(+b1); c1==1: 3(+c2==2)(+b1);
// else -1. net != 0: ConfigParam(self, curSlot, (code==-1 ? 0 : -1), code) via the
// SETNZ/DEC trick (0044a43f-49); SetParam(self, curSlot, (double)a, (double)b) always
// (0044a450-46c). With pNetParams pinned NULL both callees early-return, so the code/
// a/b plumbing is only observable through faults; d[]/animChannel carry the compare.
RE_SELFTEST(0x0044a190, "Comp_InitBehavior_DualSensorAnim", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 1 * 4);
    st.fill(p, 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    // scale crosses 1/3.0 and 1/1008.0 so the clamp arms fire for the 1.0/3.0/1008.0
    // table floats (dumped: t[+0xc] = 1008.0f in all rows, t[+8] = 1.0f in rows 2/6/17).
    *(float *)(model + 0x0a) = proj_real(st, 0.0f, 3.0f);
    p[0].f = proj_real(st, -8.0f, 8.0f);

    // Preset ids: 0/1 (c1=0, c2=1), 2/6 (c1=1, c2=2), 9 (t3=7 -> c2=2),
    // 10 (t2=8 -> c1=2, t3=0x15 -> c2=1), 16 (t2=7, t3=8 -> both class 2).
    static const uint8_t kPresets[] = { 0, 1, 2, 6, 9, 10, 16, 3, 5, 11, 15 };
    int preset = kPresets[st.range(0, 10)];

    st.call<InitDualSensor_t>(self, preset, p, (int)st.range(0, 1));
}

// ================= M136t chunk 4 (session 534): the single-sensor anim pair =================
// asm of 0x0044a670/0x0044a8b0 (pack) read THIS session. Preset table 0x00548208 (12-byte rows,
// 32 rows) and the class jump table 0x0044a854 dumped via Ghidra read_memory THIS session:
//   sensor id -> class: 0-4,9,10,15-19 -> 0x0044a7aa (class 0, a = 0, code 1);
//   5,6,11-14,20-22 -> 0x0044a834 (class 1, a = 0, code 4); 7,8 and the JA>0x16 default
//   -> 0x0044a83e (class 2, a = CALL 0x0044dee0 sensor value, code 7 iff a == 1.0f else 9).
// The real table rows use ids 4/9/15/18/19/20 only -> class 2 is reached through preset >= 32,
// where the byte read is a ThreeAxis-table byte (0x00548388, also dumped THIS session).
typedef void(__attribute__((thiscall)) *InitSingleSensor_t)(CFortressComponent *, int,
                                                            const BehaviorWord *, int);
// 0x0044a670 RET 0xc: SetTick(0x0044a8b0) at [ESI + curSlot*4 + 0x1b4]; d[0] = int8 t[0],
// d[1] = int8 t[1] (sensor id), d[2] = float t[+4] * model+0x0a then the ClampToOne idiom
// (0044a6c5 FCOMP qword [0x0053bff0] / TEST AH,0x41: keep only when x > 1.0 ORDERED, else
// store 0x3f800000), d[3] = t[+8] same, d[4] = p[0].u, d[5] = preset, d[6..9] = 0.
// Preset 14 (0xe, 0044a75a) arms the flip-flop: d[2] = d[3] * [0x0053bfe4] (0.5f),
// d[6] = 2.0f, d[7] = animChannel[__ftol2(2.0) = 2] (0044a77f-87, CALL 0x005283d0 = CRT).
// a-slot [ESP+0x10] is written by 0044a84b FSTP dword (class 2) or zeroed at 0044a7ac: the
// FCOMP at 0044a7c1 and the SetParam FSTP qword at 0044a80b both READ IT BACK (rounding point).
// code 1/4/7/9/-1 (0044a7b4-eb OR/SUB-DEC chain); net arm: ConfigParam(self, curSlot,
// (code == -1 ? -1 : 0), code) via SETNZ/DEC (0044a7f4-a806, pNetParams NULL early-returns);
// SetParam(self, curSlot, (double)a, 0, 0) ALWAYS (0044a80b-24); tail CALL 0x0044a8b0 - the
// tick's value slot only gets written on the isAuthority arm (0x0041fff0 with pNetParams NULL
// returns WITHOUT touching the two out pointers, d3dapp.cpp:7649 read THIS session), so
// isAuthority is pinned non-NULL (net-read arm of the tick stays a documented hole).
RE_SELFTEST(0x0044a670, "Comp_InitBehavior_SingleSensorAnim", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);

    // the tick tail evaluates d[1]; the table's real ids are only reached fault-free with
    // def/fort pinned (0x0044dee0 bodies read THIS session: case 9 derefs def->voiceCue48
    // +0x48 / def+0x1ac/0x1b4 and fort->floatstone, case 15 def->energyGate1b4, case 20
    // fort->floatstone then case 9; the 0x1d80 fort is the GetPrimaryEnergyDemand recipe,
    // floatstone/f1d68..1d70 live at +0x1d68..+0x1d70 per case 19's comment).
    CFortress *fort = (CFortress *)st.buf(3, 0x1d80);
    st.fill((uint8_t *)fort, 0x1d80);
    uint8_t *defBuf = (uint8_t *)st.buf(4, 0x230);
    st.fill(defBuf, 0x230);

    self->pNetParams = 0;
    self->isAuthority = (int32_t)st.range(1, 4);
    self->fortress = fort;
    self->def = (CComponentDef *)defBuf;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);

    // jump table 0x0044a854 (read THIS session): id 0x14 = 20 is class 0 (NOT class 1), so
    // every real row (ids 4/9/15/18/19/20) is class 0; the only class-1/class-2 arms come
    // from preset >= 32, where d[1] reads a ThreeAxis row's middle byte (= row index):
    // 34 -> id 08 class 2 (mode 8 returns 0.0f, pointer-free), 35 -> id 0x0b class 1
    // (mode 11 reads only slotData[0]). Presets 0/1/5/13 give ids 9/9/4/15; 14 arms the
    // flip-flop (d[5] == preset == 14, mode 20 -> def/fort pinned above).
    // Modes 17/18 walk the global g_pObjListB_5acc08 and 19 calls GetFloatstonePointValue:
    // no preset row reaches them here (ids 12/13/18/19 rows dropped) -> documented hole.
    static const int kPresets[] = { 0, 1, 5, 13, 14, 20, 27, 32, 33, 34, 35 };
    int preset = kPresets[st.range(0, 10)];
    st.call<InitSingleSensor_t>(self, preset, p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *TickSingleSensor_t)(CFortressComponent *);
// 0x0044a8b0 RET (thiscall, no RET n): isAuthority(+0x624) != 0 -> value = EvaluateSensor
// (d[1]) rounded at 0044a8d2 FSTP dword [ESP+0xc] (the FMUL at 0044a969 reads the slot back);
// else 0x0041fff0 GetParam(self, curSlot, &value, &second) - not armed (pNetParams NULL
// leaves the slot unwritten). d[5] == 14 (0044a8f8): flip when !(animChannel[ftol(d[6])] >=
// d[7]) (0044a90d FCOMP / TEST AH,0x1 = LT-or-NaN, JZ skips): d[3] = 1.0f - d[3] (0044a917-28
// FLD/FXCH/FSTP pair) and animChannel[d[0]] = 1.0f - animChannel[d[0]] (0044a933-41);
// then d[7] = animChannel[ftol(d[6])] (0044a943-58). Target = (d3-d2)*value + d2 in 80-bit
// (0044a961-6d), 0044a970 FST [ESP+8] rounds a COPY (targetSlot) while ST0 keeps 80-bit for
// diff = target80 - chan (0044a974); sign from FCOM/FCOMP against [0x0053c000]/[0x0053c004]
// (= 0.0f / -1.0f): diff == 0 or NaN -> 0, diff < 0 or NaN -> -1.0f, else +1.0f; vel = d[4] *
// sign (FSTP [ESP+0x14]). fMin slot [ESP+8] = 0044a9e3 MIN(chan, targetSlot) (NaN -> chan),
// fMax slot [ESP+0x10] = 0x0044a9c1 MAX(chan, targetSlot) (NaN -> target) - the push order
// 0044aa07/aa0c maps [E-0x10] to fMin (arg3) and [E-0x8] to fMax (arg4). Then
// StepAnimChannel(self, &chan, d[0], fMin, fMax, &vel, 0) and SetParam(self, curSlot, (double)
// value, 0, 0) (value slot read back at 0044aa1a).
RE_SELFTEST(0x0044a8b0, "Comp_TickBehavior_SingleSensorAnim", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    self->pNetParams = 0;
    self->isAuthority = (int32_t)st.range(1, 4);   // the only arm with a written value slot
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    BehaviorWord *d = self->slotData = (BehaviorWord *)self->slotBlock[slot];

    d[0].i = (int32_t)st.range(0, 15);             // animChannel[16] index
    switch (st.range(0, 3)) {                      // sensor modes from the 0x0044dee0 fixture
        case 3: d[1].i = (int32_t)(st.range(0, 1) ? 21 : 22); break;
        case 2: d[1].i = (int32_t)st.range(0, 8); break;
        case 1: d[1].i = (int32_t)(0x17 + st.range(0, 7)); break;   // > 0x16 guard -> 0.0f
        default: d[1].i = (int32_t)st.range(0, 8); break;
    }
    d[2].f = proj_real(st, -4.0f, 4.0f);
    d[3].f = proj_real(st, -4.0f, 4.0f);
    d[4].f = proj_real(st, -8.0f, 8.0f);           // vel magnitude
    d[5].i = (st.range(0, 3) == 0) ? 14 : (int32_t)st.range(0, 13);
    d[6].u = 0x40000000u;                          // 2.0f -> ftol index 2 (inside animChannel)
    d[7].f = proj_real(st, -4.0f, 4.0f);           // flip gate compares animChannel[2] vs this
    st.call<TickSingleSensor_t>(self);
}

// ============ 0x0044aa40 ThreeAxisAnim / 0x0044ac80 TwoChannelToggle (simple inits) ============
// asm read THIS session from the pack; table 0x00548388 (3-byte rows: rows 0..20 verified -
// the middle byte equals the row index, then zeros) and 0x00548480 (2-byte rows, values seen
// 0..9) dumped with read_memory.
typedef void(__attribute__((thiscall)) *InitThreeAxis_t)(CFortressComponent *, int,
                                                         const BehaviorWord *, int);
// 0x0044aa40 RET 0xc: SetTick(0x0044aaf0) at [ESI + curSlot*4 + 0x1b4]; d[0..3] = p[0..3]
// RAW dwords (0044aa54-8a, no arithmetic); d[4..6] = sign-extended bytes t[0],t[1],t[2] of the
// 3-byte row at 0x00548388 + 3*preset (0044aa7d: LEA EAX,[EAX+EAX*2], MOVSX [EAX+0x548388+i]).
// net arm: ConfigParam(self, curSlot, 2, 0) (0044aacb-d2); SetParam(self, curSlot, 0.0, 0.0)
// always (0044aadd-ae8, ADD ESP,0x10). No model/def/fort/channel deref: the body stays in
// self + p.
RE_SELFTEST(0x0044aa40, "Comp_InitBehavior_ThreeAxisAnim", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    BehaviorWord *p = (BehaviorWord *)st.buf(1, 4 * 4);
    st.fill(p, 4 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<InitThreeAxis_t>(self, (int)st.range(0, 20), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitTwoChToggle_t)(CFortressComponent *, int,
                                                           const BehaviorWord *, int);
// 0x0044ac80 RET 0xc: SetTick(0x0044ad10); d[0] = int8 [0x00548480 + 2*preset], d[1] = int8
// [+1] (0044ac9e-acb6); stateFlags(+0x438) |= 1 (0044acb9-c2 read-modify-write);
// d[2] = preset ITSELF (0044acce MOV [ECX+8],EAX with EAX = arg1 from 0044ac94 - the C++
// mirror matches). arg2 (p) is NEVER read (no [ESP+0xc] operand in the whole body).
// net arm: ConfigParam(self, curSlot, 4, d[0]) (0044ace5-aced PUSH EAX = [d0]);
// SetParam(self, curSlot) with only 2 pushes (RET 8 at the callee - the 2-arg variant).
// Preset 0..40: 2*40+1 < 0xA0 (table ends at 0x00548520), all rows hold bytes 0..9.
RE_SELFTEST(0x0044ac80, "Comp_InitBehavior_TwoChannelToggle", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    BehaviorWord *p = (BehaviorWord *)st.buf(1, 4 * 4);   // unread by 0x0044ac80 (see above)
    st.fill(p, 4 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<InitTwoChToggle_t>(self, (int)st.range(0, 40), p, (int)st.range(0, 1));
}

// ===== M136t chunk 4 (session 534), second half: Perimeter / Cyclic / Periodic / DualSeq =====
// asm of the four VAs (pack) read THIS session; tables 0x00548520 (Perimeter, 40 B rows,
// 6 rows), 0x00548610 (Cyclic, 16 B rows, 3 rows) and 0x00548640 (DualSeq, 40 B rows: row 0
// real floats 1.0/1.5/999/0, rows 1..3 read the following pointer table - finite tiny
// floats + channel bytes only STORED, never dereferenced) all dumped via read_memory.
typedef void(__attribute__((thiscall)) *InitPerimeter_t)(CFortressComponent *, int,
                                                         const BehaviorWord *, int);
// 0x0044b5b0 RET 0xc: SetTick(0x0044ba10); d[0] = p[0].u raw; d[1] = int8 t[0], d[6] = int8
// t[1] (channel ids); d[4] = p[1] * model+0x0a; d[5] = g_pHexDistanceGrid_5bc4f0
// [(gridX<<5)+gridZ] * p[2] then if !(d5 >= p[3]) d5 = p[3] (0044b63f-4c FCOMP/TEST AH,0x1);
// d[7] = t[+0x14] * scale; d[9..11] = t[+8/+0xc/+0x10] * scale with the ClampToOne idiom
// (keep only when x > 1.0 ordered); d[12] = int8 t[0x1d]; d[13]/d[14] = t[+0x20/+0x24] *
// scale clamp; ChanSet(d[12], d[14]) at 0044b771-85 (write at [ESI + idx*4 + 0xdc] - the
// table ids are <= 0x10 so inside animChannel[16]; worst case any byte <= 0xFF still lands
// inside the self buffer, 0xdc + 0x3fc < sizeof).
// 0044b78b-7ed: px = (gridZ&1)*g_HexRowOffset_576918 + gridX*0x1.4147aep+1 - RowOffset*32,
// pz = g_HexOriginX_576908*32 - gridZ*g_HexRowPitch_576934 stay 80-bit (FILD/FADDP/FSUBP),
// rounded only by the two FCHS + FSTP dword [ESP] arg stores into FastMath_Atan2(-px,-pz);
// window = t[+0x18] + placementAngle(+0x5c4) + def(+0x54c)->angleOffset(+0xdc) (the FMUL
// 0x0053bfe4 scales PI, not the sum); bearing rounds at the FSTP [ESP+0x10] (0044b822) and
// window at the FSTP [ESP+0xc] (0044b834) - both slots are RE-READ by 0044b826/0044b838
// and 0044b8d1/0044b8db. d[2] =
// (pi/2 + bearingR - winR)/(pi+pi) then the WrapUnit pair (0044b84c-7d: subtract 1.0 while
// x > 1.0 ORDERED, NaN leaves the loop; 0044b888-9c: add 1.0 ([0x0053c004] = -1.0f, FSUB)
// while x < 0.0 ORDERED, a NaN input would loop FOREVER - every angle input is pinned
// finite so |d2|,|d3| <= ~2.1 and the loops run <= 3 iters); t[0x1c] != 0 flips
// d[2] = 1-d[2], d[3] = 1-d[3] (0044b968-8b);
// if !(d[2] >= d[3]) d[3] -= 1.0 (0044b994-aa C0 incl NaN); ChanSet(d[6], d[11]) and
// ChanSet(d[1], 0) (the 0-store at 0044b9d7 runs BEFORE the net JZ); net: ConfigParam
// (self, curSlot, 6, 3); SetParam(self, curSlot, 0.0, 0.0, 0.0) always. gridX 0..3 / gridZ
// 0..31 keeps the dist-grid read at index <= 127 (grid zero at startup, RE_NOTES:8417);
// def pinned because 0044b814 FADDs [def+0xdc] (NaN would make the wrap loops run - the
// rebuild stores 1.0f for NaN so both sides loop identically, but a bounded pin is better).
RE_SELFTEST(0x0044b5b0, "Comp_InitBehavior_PerimeterSweep", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);
    uint8_t *defBuf = (uint8_t *)st.buf(3, 0x230);
    st.fill(defBuf, 0x230);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);
    self->def = (CComponentDef *)defBuf;
    *(float *)(defBuf + 0xdc) = proj_real(st, -3.2f, 3.2f);      // angleOffset
    self->placementAngle = proj_real(st, -3.2f, 3.2f);           // +0x5c4
    self->gridX = (int32_t)st.range(0, 3);                       // (x<<5)+z <= 127
    self->gridZ = (int32_t)st.range(0, 31);
    p[1].f = proj_real(st, -8.0f, 8.0f);
    p[2].f = proj_real(st, -8.0f, 8.0f);
    p[3].f = proj_real(st, -8.0f, 8.0f);
    st.call<InitPerimeter_t>(self, (int)st.range(0, 5), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitCyclic_t)(CFortressComponent *, int,
                                                      const BehaviorWord *, int);
// 0x0044c4b0 RET 0xc: SetTick(0x0044c5e0); d[0] = p[0].u; d[1] = int8 t[0] (stored only,
// no channel deref in the init); d[2..4] = t[+4/+8/+0xc] * scale with ClampToOne
// (rows: 1.0/1.5/3.5/0/999 - the 0-floats become 1.0 via the keep-only-if->1.0 rule);
// d[5] = p[1] * scale (no clamp). net: ConfigParam(self, curSlot, 6, 2) - arg3 is the
// CONSTANT 2 (0044c5ac PUSH 0x2/PUSH 0x6, unlike TwoChannel's [d0]);
// SetParam(self, curSlot, 0.0, 0.0) always. Preset 0..2 = the three rows before 0x00548640.
RE_SELFTEST(0x0044c4b0, "Comp_InitBehavior_CyclicActuator", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);
    p[1].f = proj_real(st, -8.0f, 8.0f);
    st.call<InitCyclic_t>(self, (int)st.range(0, 2), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitPeriodic_t)(CFortressComponent *, int,
                                                        const BehaviorWord *, int);
// 0x0044ca10 RET 0xc: NO net calls at all (pack callee list empty; arg3 never read).
// Gates: [fort(+0x3f0)+0x14] bit 0x800000 set -> early return (0044ca19-20), THEN
// isAuthority(+0x624) == 0 -> early return (0044ca22-2a) - both arms drawn. Body:
// SetTick(0x0044ca90); d[0] = sub arg1 RAW (0044ca47 MOV [EDX],EAX - not a byte);
// d[1]/d[2] = p[0].u/p[1].u raw; d[3] = __ftol2(p[2].f) (0044ca64 FLD / CALL 0x005283d0
// CRT -> EAX; p[2].f pinned integer-valued so the CRT fixup path never runs); d[4] = 0.
// Only fort +0x14 is read -> a 0x40 buffer suffices.
// M145-6 (review row 156): the st.range(-1000,1000) wrap claim is STALE - this body has
// used the signed-safe (int32_t)st.range(0,2000)-1000 form since M143t. Strengthened
// instead: p[2].f was integer-only, so a rebuild that replaced the 1998 __ftol by a plain
// (int) cast was invisible. Six-arm ladder (as M145-5 used for 0x00448df0/0x004497e0)
// feeds the CALL 0x005283d0 at 0044ca67 and compares the d[3] store at 0044ca72.
RE_SELFTEST(0x0044ca10, "Comp_InitBehavior_PeriodicEffect", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x40);
    st.fill(fort, 0x40);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);
    p[2].f = (float)((int32_t)st.range(0, 2000) - 1000);
    switch ((int)st.range(0, 5)) {
    case 0: break;                                            // integer in [-1000,1000]
    case 1: p[2].f += 0.5f; break;                            // exact .5 fractional
    case 2: { uint32_t b = 0x7fc00000u; memcpy(&p[2].u, &b, 4); break; }  // qNaN
    case 3: { uint32_t b = 0x7f800000u | (st.rand() & 1u);                 // +-inf
               memcpy(&p[2].u, &b, 4); break; }
    case 4: p[2].f = (st.rand() & 1) ? 2.0e30f : -2.0e30f; break;          // out of int
    case 5: p[2].u = (st.rand() & 1) ? 0u : 0x80000000u; break;            // +-0.0
    }

    *(uint32_t *)(fort + 0x14) =
        (uint32_t)((st.range(0, 1) ? 0x800000 : 0) | (int32_t)(st.rand() & 0xffffu));
    self->fortress = (CFortress *)fort;
    self->isAuthority = (int32_t)st.range(0, 1);
    // curSlot indexes the behaviorTick write at 0044ca36 and slotData the d[0..4] stores:
    // with the fill-random values EVERY body arm faulted there (46/200 cases = 1998 code
    // AV at 0044ca36) - pin them like the other init tests.
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<InitPeriodic_t>(self, (int)st.range(0, 15), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitDualSeq_t)(CFortressComponent *, int,
                                                       const BehaviorWord *, int);
// 0x0044ce80 RET 0xc: SetTick(0x0044d080); d[0] = p[0].u; d[1] = int8 t[0];
// d[2] = p[1] * scale (no clamp); d[3..5] = t[+8/+0xc/+0x10] * scale clamp; d[6]/d[7] =
// int8 t[0x18]/t[0x19] (stored only - NO ChanSet in this init); d[8..10] =
// t[+0x1c/+0x20/+0x24] * scale clamp; d[11] = p[2] * scale; d[12] = 0 (0044d039-3d:
// MOV [ECX+0x30],0 runs BEFORE the net JZ). Row 0 floats verified 1.0/999/1.5/...;
// presets 1..3 read the pointer table after the single real row: every float there has
// exponent 0x00-0x4B (finite, clamps to 1.0) and the "channel bytes" are pointer bytes
// (stored, never used) - reads stay inside .rdata (< 0x00548740).
// net: ConfigParam(self, curSlot, 6, 2) const args (0044d04e-52);
// SetParam(self, curSlot, 0.0, 0.0) always.
RE_SELFTEST(0x0044ce80, "Comp_InitBehavior_DualChannelSequence", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x10);
    st.fill(model, 0x10);
    BehaviorWord *p = (BehaviorWord *)st.buf(2, 4 * 4);
    st.fill(p, 4 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 6);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);
    p[1].f = proj_real(st, -8.0f, 8.0f);
    p[2].f = proj_real(st, -8.0f, 8.0f);
    static const int kPresets[] = { 0, 1, 2, 3 };
    st.call<InitDualSeq_t>(self, kPresets[st.range(0, 3)], p, (int)st.range(0, 1));
}

// ============ M136t chunk 5 (session 534, LAST of M136t): 4 blind fns ============

typedef void(__attribute__((thiscall)) *InitTimedPulse_t)(CFortressComponent *, int,
                                                          const BehaviorWord *, int);
// 0x0044d2c0 RET 0xc (pack asm read THIS session): behaviorTick[curSlot] = 0x0044d330
// (0044d2c8); slotData[0] = ftol(p[0].f) (FLD [EDI] / CALL 0x005283d0 / 0044d2e6 MOV [ECX]);
// slotData[1] = p[1] RAW dword MOV (0044d2ee-91, no conversion - any bit pattern allowed);
// slotData[2] = ftol(p[2].f) (0044d2f4-fc); slotData[3] = 0 (0044d30b); then
// slotData[2]==0 -> 0x1e=30 (0044d31b TEST/JNZ, 0044d31f MOV [ESI+8]). No net calls:
// args sub/net unused (RET 0xc only). ftol inputs from proj_real (-8..8): 0x005283d0 in range.
RE_SELFTEST(0x0044d2c0, "Comp_InitBehavior_TimedPulse", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    BehaviorWord *p = (BehaviorWord *)st.buf(1, 4 * 4);
    st.fill(p, 4 * 4);

    self->pNetParams = 0;
    int slot = (int)st.range(0, 7);   // behaviorTick[7]=0x1d0, slotBlock[7]=0x398: both in-struct
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    p[0].f = proj_real(st, -8.0f, 8.0f);
    p[2].f = (st.range(0, 1) == 0) ? 0.0f : proj_real(st, -8.0f, 8.0f);   // the =30 arm
    st.call<InitTimedPulse_t>(self, (int)st.range(0, 15), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *InitProx_t)(CFortressComponent *, int,
                                                    const BehaviorWord *, int);
// 0x0044da50 RET 0xc (pack asm read THIS session): behaviorTick[curSlot] = 0x0044dac0 (0044da53);
// stateFlags(+0x438) |= 1 (0044da64-77); slotData[0] = p[0] RAW dword (0044da7d-7f);
// slotData[1].f = (float)(p[1].f*p[1].f) at 80-bit, ONE FSTP (0044da87-91 FLD/FLD ST0/FMUL ST1/
// FSTP [ECX+4], second FSTP ST0 is a pure pop); slotData[2] = ftol(p[2].f) (0044da93 CALL
// 0x005283d0); slotData[3] = rand()&0x1f (0044daa4 CALL 0x005283a0, 0044daaf AND). rand() is
// deterministic on BOTH sides via st_seed_crt_rand above (dual seed: 1998 side reads the PTD
// seed through the TLS index at 0x00570008; side 1 uses crt_compat's crt_rand mirror).
RE_SELFTEST(0x0044da50, "Comp_InitBehavior_ProximityDetector", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    BehaviorWord *p = (BehaviorWord *)st.buf(1, 4 * 4);
    st.fill(p, 4 * 4);   // p[0] stays RAW random bits - the store is a dword MOV

    self->pNetParams = 0;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    p[1].f = proj_real(st, -8.0f, 8.0f);   // square stays finite, no ftol on it
    p[2].f = proj_real(st, -8.0f, 8.0f);
    st_seed_crt_rand(st);
    st.call<InitProx_t>(self, (int)st.range(0, 15), p, (int)st.range(0, 1));
}

typedef void(__attribute__((thiscall)) *ExecTrig_t)(CFortressComponent *, uint32_t);
// 0x0044e4b0 CFortressComponent_ExecuteTriggerAction, thiscall RET 0x4 (pack asm read THIS
// session): CMP EAX,0x14 / JA -> RET (0044e4b7-bf), then switch table 0x0044e9e4 over actions
// 0..20. Fixture notes:
//  - action ladder 0..23 (21..23 hit the >0x14 guard);
//  - isAuthority(+0x624) arms every authority-gated case (2,3,9,11..15,17,18,20);
//  - case 5 (0044e587): scale = FLD [this+0xd8(model) + 0xa] * FLD def+0x14c; specialFlags
//    bit 0 (TEST DL,AL at 0044e5a7) picks toggle arm; both arms use .rdata constants
//    0x0053c038/3c/40 (0.1/0.1/10.0 - read_memory earlier chunk) on [this+0x1dc] and
//    slotData[1]; no calls;
//  - cases 9/20 call SoundSetChannelPos 0x005223c0 (unconditionally after the world-pos
//    FastMath_Cos chain): pinned by st_pin_sound_gate above (mgr+0x394 -> embedded zeroed
//    channel table, stride 0x1C; channel 0x29 -> +0x884, 0x4f -> +0xCAC, so mgr >= 0x1000;
//    DAT_005ef064=1 + g_SoundEnabled=0 stop at the deepest gate - st_projectile.cpp:1057);
//    case 9 also calls CFortress_ApplyImpactTiltImpulse 0x0049d980 (pure fort-buffer
//    arithmetic, no CALL - st_world.cpp:6361) with &comp[0x5cc] (gridX/gridZ pinned ints);
//  - case 9 hex loop 0044e6f4: i150==0 AND FCOMP energy(0x558) vs unk554(0x554) C3-gated;
//    M145-45 arms the loop BODY (row 712 claim: the old fixture kept hexFlags zero so the
//    0044e747 JZ skipped every cell): see the hexArm draw below;
//  - fire path (cases 15 after gates / 19, 0044e8d6): CALL [MOVSX(def+0x226)*4 + 0x00546a88];
//    def->fireFnIndex pinned to the no-op handler row: table[20..54] = 0x0044dd70, whose bytes
//    are c2 0c 00 = thiscall RET 0xc (Ghidra read_memory THIS session; table[0] is NULL).
//    behaviorTick(+0x1d0)[7] arms cover the "busy -> skip" branch either way.
RE_SELFTEST(0x0044e4b0, "CFortressComponent_ExecuteTriggerAction", 400)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    uint8_t *def = (uint8_t *)st.buf(1, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, sizeof(CFortress));   // zeroed (no st.fill): hexFlags
    uint8_t *model = (uint8_t *)st.buf(3, 0x10);                   // self+0x0d8 target
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0x1000);                // >= 0x400+0x50*0x1C
    st.fill(self, sizeof(CFortressComponent));
    st.fill(def, sizeof(CComponentDef));
    st.fill(model, 0x10);

    st_pin_sound_gate(st, sndMgr);
    self->fortress = fort;
    self->def = (CComponentDef *)def;
    self->model = model;
    self->pNetParams = 0;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->isAuthority = (int32_t)st.range(0, 1);
    self->i150 = (int32_t)st.range(0, 3);                    // 0 arms the case-9 loop test
    self->gridX = (int32_t)st.range(0, 31);
    self->gridZ = (int32_t)st.range(0, 31);
    // case 9 energy==unk554 gate (0044e702-13: FCOMP, TEST AH,0x40 = equal OR NaN
    // enters the hex loop; JZ skips). Equal half the time; M144-48: 1 in 3 the pair
    // is NaN (the C `==` before the fix skipped the loop there). hexFlags are all
    // zero, so the loop is empty on both sides either way - gate coverage only.
    switch (st.range(0, 2)) {
    case 0: *(uint32_t *)&self->unk554 = *(const uint32_t *)&self->energy; break;
    case 1:
        *(uint32_t *)&self->energy  = 0x7fc00000u;
        *(uint32_t *)&self->unk554  = 0x7fc00000u;
        break;
    default: break;
    }

    // fort (zeroed) pins for the FastMath_Cos world-pos chain and the attract add.
    fort->heading = proj_real(st, -3.1f, 3.1f);
    fort->posX = proj_real(st, -20.0f, 20.0f);   // +0x1fc
    fort->posZ = proj_real(st, -20.0f, 20.0f);   // +0x200
    fort->posY = proj_real(st, 0.0f, 50.0f);     // +0x294
    fort->attract = proj_real(st, -100.0f, 100.0f);
    fort->scriptAccelCmd2b4 = (int32_t)st.rand();
    self->localPos.x = proj_real(st, -10.0f, 10.0f);
    self->localPos.z = proj_real(st, -10.0f, 10.0f);
    *(float *)(model + 0x0a) = proj_real(st, 0.5f, 4.0f);
    *(float *)(def + 0x14c) = proj_real(st, -4.0f, 4.0f);
    def[0x226] = (uint8_t)(20 + (int)st.range(0, 34));   // -> no-op handler 0x0044dd70
    // def[0x227] stays whatever st.fill gave (subType into the no-op handler, ignored).

    // M145-45 (row 712): arm the case-9 hex-damage loop BODY. Old fixture kept fort
    // zeroed -> hexFlags[32][32] (+0x5784) all 0 -> 0044e747 JZ skipped every cell and
    // the voiceCue gate 0044e754-5e, the slotData damage load 0044e760/68 and the CALL
    // 0x0049ccb0 at 0044e782 never ran. Draw 0..7: six cases take the old (empty-loop or
    // gate-skipped) path, then 1/8 flag set + cell 0 (0044e752 JZ leg), 1/8 flag + mock
    // component with def->voiceCue48 != 0x6b (full chain), 1/8 same but cue == 0x6b
    // (0044e75e JZ skip leg). Fault share stays <= 3/8 (not WEAK). The callees run their
    // 1998 bytes on BOTH sides (selftest installs no hooks), so what is compared is
    // 0x0044e4b0's own loop/index/mask arithmetic plus the fort-buffer writes of
    // CFortress_ApplyImpactTiltImpulse 0x0049d980 (case 9 tail call; also run inside
    // 0x0049ccb0) and the 0x0049d3c0 flag draw on the cell==0 leg.
    // fort->isActive = 1 keeps the DAT_00574644 debug-menu path 0x0049ccf2/ce76 (0x004029f0
    // + global writes) off; slotData[0] = 1.0f pins the 0044e768 damage load.
    int hexArm = (int)st.range(0, 7);                   // 0..4 old, 5 cell0, 6 apply, 7 cue-skip
    if (hexArm >= 5) {
        // 0x0049d3c0 calls DamageAttribution_UpdateLastAttacker 0x0043ca70, which stamps
        // GameTime into fort+0x130 (first FAIL seen: eac85107 vs ebc85107 - wall clock).
        // Non-zero pause counter -> the frozen [0x005bd964] (= 0 here) is used on both sides.
        g_ClockPauseCount_5bd960 = 1;
        self->i150 = 0;
        self->unk554 = self->energy;                    // FpuEq equal-half enters the loop
        fort->isActive = 1;
        *(uint32_t *)(self->slotBlock[slot]) = 0x3f800000u;
        fort->hexFlags[3][5] = 0x10000u | 3u;           // exists + low-16 HP (0x0049d437 draw)
        if (hexArm == 5) {
            fort->hexGrid[3][5] = 0;
        } else {
            uint8_t *cell = (uint8_t *)st.buf(5, sizeof(CFortressComponent));
            st.fill(cell, sizeof(CFortressComponent));
            ((CFortressComponent *)cell)->def = (CComponentDef *)def;
            *(uint32_t *)(cell + 0x444) = 0;            // alive gate (*(iVar4+0x444)==0)
            *(uint32_t *)(cell + 0x550) = 0x3f800000u;  // HP float (0x0049cf1f fVar2)
            fort->hexGrid[3][5] = (int32_t)(uintptr_t)cell;
            *(uint16_t *)(def + 0x48) = (uint16_t)(hexArm == 7 ? 0x6b : 0x6c);  // BX gate
        }
    }

    // Body legs force action 9 (else the loop only bites when the 0..23 ladder happens to
    // draw it, ~1/24); action 9 still also appears inside the ladder on the other legs.
    st.call<ExecTrig_t>(self, hexArm >= 5 ? 9u : st.range(0, 23));
}

// Mock world-entity vtable for the radial effect's 0x00493250 call: the site does
// CALL [[this+0x38 vtable]+0xc] (thiscall ECX = the world entity, 2 stack args, RET 8 -
// st_world.cpp:7684). The stub records the two observable inputs into the compared ent
// buffer; both sides run this SAME stub (test-body code), so only what reached it differs.
static void __attribute__((thiscall)) StRadial_DamageStub(void *ent, void *hit, uint32_t dmgBits)
{
    *(uint32_t *)((uint8_t *)ent + 0x10) = dmgBits;                    // pushed strength dword
    *(uint32_t *)((uint8_t *)ent + 0x14) = (uint32_t)(uintptr_t)hit;   // EDI = editorObj + 0x14
}

typedef void(__attribute__((thiscall)) *RadialTerra_t)(CFortressComponent *, float, float, float);
// 0x0044ebb0 CFortressComponent_ApplyRadialTerrainEffect, thiscall RET 0xc (pack asm read THIS
// session). r^2 is FSTP'd TWICE (0044ebe3 [E-0x10] / 0044ebe9 [E-0x18]) -> outer == inner
// bit-identical, so the 0044ed2b FDIVP fallback is unreachable and passing objects always take
// the raw-MOV strength path 0044ed21. Fixture: g_pBuildingAndTurretObjects 0x005b74c8 -> a raw
// SDynArray {data,count,elemSize} (count 0..3, elemSize 4); each element -> a mock collision
// object (elem+0x30 = editor object, elem+0x38 = world entity for 0x00493250); the editor
// object carries the gates +0x16c/+0x170 (skip when 0 or NaN: FCOMP 0.0 / TEST AH,0x40 / JNZ)
// and the pos pair +0x14/+0x1c; world X/Z from the fort heading/pos + comp localPos chain
// (4x FastMath_Cos 0x004ada30, rebuilt: identical table on both sides). Element entry 0 ->
// the 00493255 JZ arm of 0x00493250; else the mock vtable slot 3 runs the stub above.
RE_SELFTEST(0x0044ebb0, "CFortressComponent_ApplyRadialTerrainEffect", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    uint8_t *o = (uint8_t *)st.buf(2, 0x1400);   // array + elements (0x300 bytes each)
    st.fill(self, sizeof(CFortressComponent));

    self->fortress = fort;   // 0044ebcf MOV ESI,[EDI+0x3f0]
    fort->heading = proj_real(st, -3.1f, 3.1f);
    fort->posX = proj_real(st, -20.0f, 20.0f);
    fort->posZ = proj_real(st, -20.0f, 20.0f);
    self->localPos.x = proj_real(st, -10.0f, 10.0f);
    self->localPos.z = proj_real(st, -10.0f, 10.0f);

    uint32_t *arr = (uint32_t *)o;               // {data, nCount, nElemSize} at 0x005b74c8 layout
    uint32_t *pdata = (uint32_t *)(o + 0x40);
    int n = (int)st.range(0, 3);
    arr[0] = (uint32_t)(uintptr_t)pdata;
    arr[1] = (uint32_t)n;
    arr[2] = 4;
    for (int i = 0; i < 3; ++i) {
        uint8_t *r = o + 0x100 + i * 0x300;      // [0]=elem, +0x100=ent, +0x140=evt, +0x200=editor
        pdata[i] = (uint32_t)(uintptr_t)r;
        *(uint32_t *)(r + 0x30) = (uint32_t)(uintptr_t)(r + 0x200);       // elem -> editor object
        *(uint32_t *)(r + 0x38) = (st.range(0, 2) == 0)
            ? 0u : (uint32_t)(uintptr_t)(r + 0x100);                      // 00493255 JZ arm
        *(uint32_t *)(r + 0x100) = (uint32_t)(uintptr_t)(r + 0x140);      // ent vtable
        *(void **)(r + 0x140 + 0x0c) = (void *)&StRadial_DamageStub;      // slot index 3
        // gates: pass / EQ-0 skip / NaN skip on both floats
        for (int g = 0; g < 2; ++g) {
            uint32_t m = (uint32_t)st.range(0, 3);
            float v = (m == 0) ? proj_real(st, 0.5f, 8.0f)
                    : (m == 1) ? 0.0f
                    : (m == 2) ? __builtin_nanf("0") : proj_real(st, -8.0f, -0.5f);
            *(float *)(r + 0x200 + 0x16c + g * 4) = v;
        }
        *(float *)(r + 0x200 + 0x14) = proj_real(st, -15.0f, 15.0f);
        *(float *)(r + 0x200 + 0x1c) = proj_real(st, -15.0f, 15.0f);
    }
    // 140z-V5b (session 544): the NULL-array legs. 0044ec70 TEST ECX,ECX / JZ -> 0x0044ec7d
    // (XOR EBX,EBX) -> 0044ec7f JLE -> 0x0044ed88: both blocks run when
    // g_pBuildingAndTurretObjects itself is 0, which the pin above never allowed.
    if (st.range(0, 3) == 0)
        *(uint32_t *)(uintptr_t)0x005b74c8 = 0;
    else
        *(uint32_t *)(uintptr_t)0x005b74c8 = (uint32_t)(uintptr_t)arr;   // g_pBuildingAndTurretObjects

    float rad = (st.range(0, 1) == 0) ? proj_real(st, 0.0f, 3.0f)      // mostly-out arms
                                      : proj_real(st, 30.0f, 60.0f);   // mostly-in arms
    st.call<RadialTerra_t>(self, proj_real(st, 0.0f, 8.0f), rad, proj_real(st, -5.0f, 5.0f));
}

// F10 (session 531, audit A924m / second check A724m): the mode-1 damp step constant.
// 0x00447ce0 RET: switch on slotData[0].i (0x00447cec MOV EAX,[ECX]).
//   1 (0x00447d1c-4a): 00447d1c FLD [EDX+0xdc]; 00447d22 FSUB dword [0x0053bfac]. Ghidra
//     read_memory 0x0053bfac = 89 88 88 3c = 0x3c888889 = 1/60f (0.0166666675f); the
//     rebuild had 0.0166015625f = 0x3c880000 (17/1024), so the damp ran 0.4% short and
//     needed 31 ticks from 0.5f where the original needs 30. 00447d28 FCOM [0x0053bf74]
//     (= 00 00 00 00, 0.0f) on the UNROUNDED difference, FSTP [EDX+0xdc] at 00447d2e,
//     then 00447d36 TEST AH,0x41 + 00447d39 JZ 0x00447de2: the zero store (00447d3f MOV
//     [EDX+0xdc],ESI) and d[0].i++ (00447d45-48) run only when the value is NOT strictly
//     greater than 0.
//   0 (0x00447d4f): cnt = d[1].i; 00447d52 CMP 0x1e / 00447d55 JGE 0x00447dfe for cnt >= 30.
//     Below 30: e = cnt ? cnt : 1 (00447d5b-61), step = 1 << (30 - e) with the shift count
//     taken from CL (00447d66-72), stored as int at [ESP+4] (00447d74), FILD (00447d7e) and
//     00447d84 FDIVR [0x0053bf70] (= 00 00 80 3f, 1.0f) -> t = 1/step; animChannel[0] += t
//     (00447d8c FADD / 00447d92 FSTP). isAuthority (+0x624, CMP at 00447d82, JZ 00447de0):
//     fortress(+0x3f0) +0x244 = 0, +0x23c -= d[3].f * t (00447db2-bd), +0x240 -= d[4].f * t
//     (00447dcf-dd). At cnt >= 30: authority zeroes 0x244/0x23c/0x240, then
//     animChannel[0] = 1.0f (00447e30) and d[0].i++ (00447e3a).
//   2 (0x00447cfc): behaviorTick[curSlot] = 0, stateFlags |= 1 (00447d0f OR AL,1).
//   anything else (0x00447cf6 JNZ): straight to the tail.
//   Tail (0x00447de2-96): d[1].i++ and the raw dword copy +0xdc -> +0xe8 (animChannel[3]).
// All accesses stay inside self and the pinned fortress block (highest slot written 0x244).
typedef void(__attribute__((thiscall)) *VelocityDamp_t)(CFortressComponent *);
RE_SELFTEST(0x00447ce0, "Comp_TickBehavior_VelocityDamp", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x248);       // +0x23c / +0x240 / +0x244 only
    st.fill(fort, 0x248);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;                             // mode 2 indexes behaviorTick[8] (0x1b4)
    self->slotData = (BehaviorWord *)self->slotBlock[slot];   // 0x1d8 + slot*0x40, inside self
    self->fortress = (CFortress *)fort;
    self->slotData[0].i = (int32_t)st.range(0, 3);    // modes 0,1,2 and the default arm
    // d[1] straddles the 30-tick gate; e = 1 when d[1] == 0 (00447d5b-61), and
    // 30 - d[1] stays negative for d[1] > 30 (the SHL masks the count like the 1998 code)
    self->slotData[1].i = (st.range(0, 2) == 0)
        ? (int32_t)st.range(28, 32) : (int32_t)st.range(0, 40);
    // mode 1 steps by 1/60f: 29..31 sixtieths so the strict "> 0" gate flips in one tick
    self->animChannel[0] = (st.range(0, 2) == 0)
        ? (float)(int32_t)st.range(29, 31) * (1.0f / 60.0f)
        : proj_real(st, -2.0f, 2.0f);
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<VelocityDamp_t>(self);
}

// 0x00448720 (265 B, LAB_00448720..0x00448828, SUB ESP,0x2c + PUSH ESI/EDI, plain RET)
// Comp_TickBehavior_OscillateSpawn. F10 chunk 2 (A924q) fixed an INVERTED gate here:
// 00448752 FLD [E-0x2c] (the vel copy), 00448756 FCOMP [0x0053bf74] (= 00 00 00 00, 0.0f,
// Ghidra read_memory this session), FNSTSW, 0044875e TEST AH,0x40 = C3 (EQ-or-NaN),
// 00448761 JZ 0x00448823 (= POP EDI/POP ESI/ADD ESP,0x2c/RET, asm 94163). The 1998 code
// therefore RETURNS while the copy is ordered and != 0, and only continues into the d[2]
// re-test after CFortressComponent_StepAnimChannel (0x0044dd80, wrap mode 0: on a boundary
// hit "chan = the bound slot, vel = 0") zeroed the copy.
// Arms:
//   3 (140z-V5b session 544) d[2] > 0 with the vel clamped to 0 -> the spawn chain
//     0x0044877d/7a3/7b2/7ba: two GetMuzzleWorldPosition calls (0x00444bf0, muzzle slots
//     3 and 2 - the st_setup_shooter pins make its tail callee inert, proven by the
//     0x00444a10 test) then CALL Comp_SpawnAttachedEffect 0x00449be0 with PUSH 0x005b0edc
//     = PROJ_ARCHETYPES + 109 (0x426c / 0x9c) - the exact spawnArm fixture of the
//     0x00446fa0 test at ~5807 in this file. Both authority legs (004487a3 d[3] /
//     004487b2 zero) run. The F10 m2/m3 argument swap at 004487d1/d2 is now covered too.
// (the old arm set, kept):
//   0 no boundary hit: vel stays ordered non-zero -> return, nothing else touched. Under the
//     pre-fix build this arm falls into the d[2] re-test and with d[2] < 0 runs the stop path
//     (or with d[2] > 0 the spawn path) -> the fix is what makes it match.
//   1 d[2] == 0 exactly: the copy is 0 -> continue -> d[2] == 0 -> silent return.
//   2 vel < 0 with new < fMin: the swap gate re-arms the bound, mode 0 clamps chan to fMin
//     and zeroes vel -> continue -> d[2] < 0 -> stop path: animChannel[4] = 0,
//     behaviorTick[curSlot] = 0, stateFlags |= 1 (00448804/0a/15-1d).
typedef void(__attribute__((thiscall)) *OscillateSpawn_t)(CFortressComponent *);
RE_SELFTEST(0x00448720, "Comp_TickBehavior_OscillateSpawn", 90)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;                                   // 0x3d8; stop path stores +0x1b4
    self->slotData = (BehaviorWord *)self->slotBlock[slot]; // +0x1d8 + slot*0x40, inside self
    self->isAuthority = (int32_t)st.range(0, 1);            // 0x624, spawn path only
    BehaviorWord *d = self->slotData;
    int arm = (int)(st.index % 4u);       // fixed split, 140z-V5b s544 (arm 3 = spawn)
    if (arm == 0) {                       // the gate's return arm
        d[0].f = -2.0f;                   // 00448747 PUSH d[0] = fMin
        d[1].f = 2.0f;                    // 00448746 PUSH d[1] = fMax
        float step = proj_real(st, 0.1f, 0.4f);
        self->animChannel[4] = proj_real(st, -0.5f, 0.5f);  // +0xdc + 4*4 = +0xec
        if (st.range(0, 1) == 0) step = -step;
        d[2].f = step;                    // |new| <= 0.9 stays inside [-2,2]: no clamp
    } else if (arm == 1) {                // vel copy 0, d[2] 0 -> silent return
        d[0].f = proj_real(st, -5.0f, -1.0f);
        d[1].f = d[0].f + proj_real(st, 1.0f, 5.0f);
        d[2].f = 0.0f;
        self->animChannel[4] = proj_real(st, -3.0f, 3.0f);
    } else if (arm == 2) {                // clamp at fMin -> vel 0 -> stop path
        d[0].f = -1.0f;
        d[1].f = 1.0f;
        d[2].f = -proj_real(st, 0.1f, 0.5f);
        self->animChannel[4] = proj_real(st, -2.0f, -1.1f); // new < fMin
    } else {                              // clamp at fMin, vel 0, d[2] > 0 -> spawn chain
        d[0].f = -1.0f;
        d[1].f = 1.0f;
        d[2].f = proj_real(st, 0.1f, 0.5f);           // ordered, != 0.0f -> 0x0044877d
        self->animChannel[4] = proj_real(st, -2.0f, -1.1f); // new < fMin -> clamp, vel 0
        d[3].i = (int32_t)st.range(0, 4);             // n at 004487a9 (authority != 0)
        self->isAuthority = (int32_t)st.range(0, 1);  // 004487a1 -> 004487a3 / 004487b2
        // 0x00444bf0 x2 (muzzle slots 3/2) + 0x00449be0 fixture - the 0x00444a10 test's
        // shooter plus the 0x00446fa0 test's spawnArm archetype-109 recipe (0x005b0edc).
        CProjectile *proj = (CProjectile *)st.buf(2, sizeof(CProjectile));
        CFortress *fort = (CFortress *)st.buf(3, 0x7800);
        uint8_t *def = (uint8_t *)st.buf(4, 0x240);
        ProjModelData *mdl = (ProjModelData *)st.buf(5, 0x20);
        uint8_t *sndMgr = (uint8_t *)st.buf(6, 0xC00);
        uint32_t *aux = (uint32_t *)st.buf(7, 0x28);
        st.fill((uint8_t *)proj, sizeof(CProjectile));
        st.fill((uint8_t *)fort, 0x7800);
        st.fill(def, 0x230);
        st.fill((uint8_t *)mdl, 0x0e);
        mdl->frames = proj_real(st, -8.0f, 8.0f);
        int aidx = 0;
        st_setup_shooter(st, proj, self, fort, def, mdl, aux, sndMgr, &aidx);
        ProjArchetype *ta = PROJ_ARCHETYPES + 109;
        st_pin_archetype(st, ta, mdl);
        ta->flags &= ~0xF0000u;
        ta->payload = 0;
        ta->collisionMask = (st.rand() & ~1u);
        ta->terrCheckMs = 0; ta->fortCheckMs = 0; ta->mineCheckMs = 0;
        *(uint32_t *)((uint8_t *)fort + 0x4700) = (uint32_t)st.range(1, 9);
        RE_GLOBAL(uint32_t, 0x00574644) = 0;
    }
    st.call<OscillateSpawn_t>(self);
}

// ---------------------------------------------------------------------------
// 140z-V5b chunk 3 (session 533): the E0 table handlers of the kBehaviorInit /
// fire-handler tables listed in scratch/v5b_below_e3.txt. Same self+slot
// fixture as the Consumer/LinearRamp tests above; bodies component.cpp:7836+
// (M142l-2 batch B, asm cites in the headers).
// ---------------------------------------------------------------------------

typedef void(__attribute__((thiscall)) *Init4I_t)(CFortressComponent *, int32_t,
                                                  uint32_t, uint32_t);
// 0x0044abc0 RET 0xc (component.cpp:7840): arm kTickChannelRelay in behaviorTick
// [curSlot], d[0] = preset (stack arg 0), d[1]/d[2] = int8 bytes 1/0 of the
// 10-byte preset entry at the REAL table 0x005483d0 (Ghidra read_memory THIS
// session: preset 0..9 entries have byte0 <= 0x10, byte1 <= 4).
RE_SELFTEST(0x0044abc0, "Comp_InitBehavior_ChannelRelay", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<Init4I_t>(self, (int32_t)st.range(0, 9), st.rand(), st.rand());
}

// 0x0044ac10 (component.cpp:7860): i in [0, d[1].i): dst = int8 byte 2, mode = int8
// byte 6 of entry i of preset row d[0] (table above: byte6 = 0 throughout the read
// range -> raw dword copy; mode 1 invert and other modes never fire on this table).
RE_SELFTEST(0x0044ac10, "Comp_TickBehavior_ChannelRelay", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->slotData[0].i = (int32_t)st.range(0, 9);
    self->slotData[1].i = (int32_t)st.range(0, 5) - 2;   // <=0 skip arm + loop arms
    self->slotData[2].i = (int32_t)st.range(0, 15);      // src channel
    st.call<TickConsumer_t>(self);
}

typedef void(__attribute__((thiscall)) *DefaultTbl_t)(CFortressComponent *, uint32_t,
                                                      uint32_t, uint32_t);
// 0x0044dd70 (component.cpp:7885): three-byte RET 0xc do-nothing (kBehaviorInit slots
// 17..50/52..63, fire table 0x00546a88 slots 20..54). The 1998 bytes write no register;
// the empty thiscall body compiles to "ret 0xc" (objdump checked in M142l-2).
RE_SELFTEST(0x0044dd70, "Comp_DefaultTableHandler", 64)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    st.call<DefaultTbl_t>(self, st.rand(), st.rand(), st.rand());
}

// 0x00449760 RET 0xc (component.cpp:7892): fire table slot 17 - third stack arg 0
// arms behaviorTick[curSlot] = kTickMuzzleFlash, anything else returns untouched.
RE_SELFTEST(0x00449760, "Comp_FireHandler_17", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    self->curSlot = (int32_t)st.range(0, 7);
    uint32_t a3 = (st.range(0, 1) == 0) ? 0u : (uint32_t)st.range(1, 0xffff);
    st.call<DefaultTbl_t>(self, st.rand(), st.rand(), a3);
}

// 0x0044da10 RET 0xc (component.cpp:7924): kBehaviorInit slot 15 - arms
// kTickType15 only; all three stack args unused.
RE_SELFTEST(0x0044da10, "Comp_InitBehavior_Type15", 128)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    self->curSlot = (int32_t)st.range(0, 7);
    st.call<Init4I_t>(self, (int32_t)st.rand(), st.rand(), st.rand());
}

// 0x0044da30 (component.cpp:7934): Type15 tick - isAuthority(+0x624) != 0 sets
// stepCounter(+0x524, WORD) = 1; non-authority does nothing.
RE_SELFTEST(0x0044da30, "Comp_TickBehavior_Type15", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<TickConsumer_t>(self);
}

typedef void(__attribute__((thiscall)) *Fire16_t)(CFortressComponent *, uint32_t,
                                                  const float *, uint32_t);
// 0x00449410 RET 0xc (component.cpp:7950): arg3 != 0 -> untouched; else arm
// kTickRotaryGun, stateFlags &= ~1, d[0]=0, d[1] = ModelScale*3.0f (0x0053bfc4),
// d[2] = ModelScale*p[0], d[5] = ftol(p[1]) (p[1] kept in +-15: no #INT arm),
// d[3] = d[4] = 0.
RE_SELFTEST(0x00449410, "Comp_FireHandler_16", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;   // ModelScale 0..4
    float *p = (float *)st.buf(2, 2 * sizeof(float));
    p[0] = proj_real(st, -4.0f, 4.0f);
    p[1] = proj_real(st, -15.0f, 15.0f);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    uint32_t a3 = (st.range(0, 2) == 0) ? (uint32_t)st.range(1, 0xffff) : 0u;
    st.call<Fire16_t>(self, st.rand(), p, a3);
}

// 0x00449ae0 RET 0xc (component.cpp:8089): fire slot 19 - arg3 != 0 untouched; else
// arm kTickWeaponShot, stateFlags &= ~1, d[0] = 0, d[1].f = ModelScale * p[0].
RE_SELFTEST(0x00449ae0, "Comp_FireHandler_19", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    float *p = (float *)st.buf(2, sizeof(float));
    p[0] = proj_real(st, -4.0f, 4.0f);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    uint32_t a3 = (st.range(0, 2) == 0) ? (uint32_t)st.range(1, 0xffff) : 0u;
    st.call<Fire16_t>(self, st.rand(), p, a3);
}

// 0x00448830 RET 0xc (component.cpp:8147): fire slot 14 - arg3 == 0 arms
// kTickMuzzleLead + stateFlags &= ~1; ALWAYS d[0]=0, d[1] = 0.5f/p[0], d[2] = 0.5f/p[1]
// (p kept non-zero: the ordered-divide arms only) and the +0x400 dword zeroed.
RE_SELFTEST(0x00448830, "Comp_FireHandler_14", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    float *p = (float *)st.buf(1, 2 * sizeof(float));
    p[0] = (st.range(0, 1) ? -1.0f : 1.0f) * proj_real(st, 0.05f, 4.0f);
    p[1] = (st.range(0, 1) ? -1.0f : 1.0f) * proj_real(st, 0.05f, 4.0f);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    uint32_t a3 = (st.range(0, 1) == 0) ? 0u : (uint32_t)st.range(1, 0xffff);
    st.call<Fire16_t>(self, st.rand(), p, a3);
}

// 0x00447c60 RET 0xc (component.cpp:8166): fire slot 9 - arg3 == 0 arms
// kTickVelocityDamp + stateFlags &= ~1; ALWAYS d[0]=d[1]=0, fortress f244 = 0 and
// d[3]/d[4] = the fortress velX23c/velZ240 RAW dwords.
RE_SELFTEST(0x00447c60, "Comp_FireHandler_09", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = (CFortress *)fort;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    uint32_t a3 = (st.range(0, 1) == 0) ? 0u : (uint32_t)st.range(1, 0xffff);
    st.call<DefaultTbl_t>(self, st.rand(), st.rand(), a3);
}

// 0x00449b30 (component.cpp:8112): WeaponShot tick. Arms: d[0] in 0..4 with
// animChannel[d0+4] != 1.0f -> StepAnimChannel (raw dword vel copy of d[1]);
// d[0] out of range -> ConsumeWeaponShotEnergyAndReload + clear tick + flags |= 1.
// (The == 1.0f spawn arm is not taken: SpawnWeaponProjectile needs the whole
// projectile pool fixture - covered by V8 playtest instead.)
RE_SELFTEST(0x00449b30, "Comp_TickBehavior_WeaponShot", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    self->fortress = (CFortress *)fort;                        // consume arm derefs fort
    // CFortressComponent_ConsumeWeaponShotEnergyAndReload (0x00444340) derefs
    // def->energyGate1b4 at 0044436f and may walk obj_144: same pins as its own
    // test at 1196 (def + obj_144 with +0x10 = 0).
    CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    self->def = def;
    if (st.range(0, 4)) {
        uint8_t *node = (uint8_t *)st.buf(3, 0x20);
        st.fill(node, 0x20);
        *(uint32_t *)(node + 0x10) = 0;
        self->obj_144 = node;
    } else {
        self->obj_144 = 0;
    }
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    int arm = (int)st.range(0, 3);
    if (arm == 2)
        self->slotData[0].i = (int32_t)st.range(0, 30) - 15;   // out-of-range -> consume
    else
        self->slotData[0].i = (int32_t)st.range(0, 4);
    self->slotData[1].f = proj_real(st, -2.0f, 2.0f);          // step velocity bits
    for (int c = 4; c < 9; ++c)
        if (self->animChannel[c] == 1.0f)
            self->animChannel[c] = 0.5f;                       // keep the spawn arm off
    st.call<TickConsumer_t>(self);
}

// 0x004481a0 (component.cpp:8297): ArtilleryBurst tick stop/ramp arms:
// non-authority / energy < d[0] or NaN / d[7] == 0 -> clear tick + flags |= 1;
// d[2]-- != 0 -> early return. 140z-V5b (session 544): the d[2]-- == 0 leg IS armed now
// (asm re-read this session): 004481ca DEC d[2] from 1 -> 0 -> JNZ(00448254) not taken ->
// 004481de: d[7]--, energy FSTP dword -= d[0], d[2] = d[1], [self+0x184] = 3, then
// `TEST byte [d+0x1c],1` AFTER the DEC: d[7] even (2) -> bit0 of 1 set -> 00448225
// (PUSH 2), d[7] odd (1) -> bit0 of 0 clear -> 0044822d (PUSH 0); both CALL
// CFortressComponent_SpawnBallisticArtilleryProjectile 0x00444a10 with d[3..6] (RET 0x14).
// Its first gate MOV EBX,[0x005acc50] / TEST / JZ RET exists, but the earlier 0x00444a10
// test in this chunk leaves its pins behind, so this arm runs the muzzle chain 0x00444bf0
// on ZEROED fort/def fixtures (st.buf slots arrive zeroed): deterministic on both sides;
// deeper legs may fault identically (the blocks above the CALL are already counted).
// fMax == fMin -> steps = ftol(0) = 0 -> the 004adab9 IDIV divides by 1, no #DE.
RE_SELFTEST(0x004481a0, "Comp_TickBehavior_ArtilleryBurst", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    if ((st.index & 1u) == 0u) {                              // fixed split, 140z-V5b s544
        self->isAuthority = (int32_t)st.range(0, 1);
        self->energy = proj_real(st, -8.0f, 8.0f);
        self->slotData[0].f = proj_real(st, -4.0f, 4.0f);
        self->slotData[7].i = (int32_t)st.range(0, 2);         // 0 -> stop arm
        self->slotData[2].i = (int32_t)st.range(2, 6);         // d[2]-- != 0 -> 0x00448254
    } else {
        self->isAuthority = 1;                                // [ECX+0x624] != 0
        self->energy = 5.0f;                                  // >= d[0]: FCOMP keeps C0 clear
        self->slotData[0].f = 1.0f;
        self->slotData[1].f = proj_real(st, -2.0f, 2.0f);      // copied back into d[2]
        self->slotData[2].i = 1;                              // DEC -> 0 -> 0x004481de
        self->slotData[3].i = (int32_t)st.range(0, 8);         // nSocket (arg1)
        self->slotData[4].f = 10.0f;                          // fMin  (arg2)
        self->slotData[5].f = 10.0f;                          // fMax  (arg3, == fMin)
        self->slotData[6].f = 0.0f;                           // fMinAng (arg4)
        self->slotData[7].i = (int32_t)st.range(1, 2);         // 2 -> 00448225, 1 -> 0044822d
        uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);          // zeroed fixtures
        uint8_t *def = (uint8_t *)st.buf(2, 0x240);            // def+0x228 byte 0 -> table row 0
        self->fortress = (CFortress *)fort;
        self->def = (CComponentDef *)def;
    }
    st.call<TickConsumer_t>(self);
}

typedef void(__attribute__((thiscall)) *BindCore_t)(CFortressComponent *, uint32_t);
// 0x0044a150 RET 4 (component.cpp:8333): the CORE bind - fortress+0xc4 =
// &self->abilityDrain, +0xcc = &self->pad_580[4], +0xbc coreComponent = self.
RE_SELFTEST(0x0044a150, "Comp_BindCoreComponent", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    self->fortress = (CFortress *)fort;
    st.call<BindCore_t>(self, st.rand());
}

// 0x0044a110 RET 4 (component.cpp:8342): same binds, then Comp_InitAllBehaviorSlots
// (0x00449f50, self-tested above - same code both sides) with the stack arg as net.
// def/model fixture copied from that test.
RE_SELFTEST(0x0044a110, "Comp_BindCoreComponentAndInitSlots", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    uint8_t *def = (uint8_t *)st.buf(2, 0x240);
    st.fill(def, 0x240);
    uint8_t *model = (uint8_t *)st.buf(3, 0x10);
    st.fill(model, 0x10);
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->def = (CComponentDef *)def;
    self->model = model;
    *(float *)(model + 0x0a) = proj_real(st, -4.0f, 4.0f);
    for (int i = 0; i < 6; i++) {
        *(uint8_t *)(def + 0x140 + 2 * i) = 0;                 // all slots skipped / ramp
        def[0x141 + 2 * i] = (uint8_t)st.range(0, 17);
    }
    if (st.range(0, 2) == 0)
        def[0x140] = (uint8_t)(st.range(0, 1) ? 17 : 51);
    if (def[0x140] == 51)
        *(float *)(def + 0x14c) = (float)(int32_t)st.range(0, 15);  // channel index in range
    st.call<InitAllSlots_t>(self, (int)st.range(0, 1));        // same shape (self, int)
}

// 0x0044c730 RET 0xc (component.cpp:8358): kBehaviorInit slot 10 - arm kTickType10,
// stateFlags |= 1, d[0]/d[1] = the two dwords of stack arg 2 (scan limits).
RE_SELFTEST(0x0044c730, "Comp_InitBehavior_Type10", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint32_t *p = (uint32_t *)st.buf(1, 2 * sizeof(uint32_t));
    p[0] = st.rand();
    p[1] = st.rand();
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<Fire16_t>(self, st.rand(), (const float *)p, st.rand());
}

// ---------------------------------------------------------------------------
// 140z-V5b chunk 3 part 2: fire-handler slots 6/7/8/13 (component.cpp:10238+)
// and the ticks they arm: ChannelTorque 0x004477e0, ChannelTorque2 0x00447ab0,
// SlotToggle 0x00447f70.
// ---------------------------------------------------------------------------

typedef void(__attribute__((thiscall)) *FireTbl_t)(CFortressComponent *, int,
                                                   const uint8_t *, int);
// Shared param fixture: four floats, p[1] in ftol-safe range.
// (st.buf slots cap at 7 - the s407 lesson.)
static float *st_fire4(re_st_ctx &st)
{
    float *p = (float *)st.buf(3, 4 * sizeof(float));
    p[0] = proj_real(st, -4.0f, 4.0f);
    p[1] = proj_real(st, -15.0f, 15.0f);
    p[2] = proj_real(st, -4.0f, 4.0f);
    p[3] = proj_real(st, -3.0f, 3.0f);
    return p;
}

// 0x004471b0 RET 0xc (component.cpp:10428): slot 6 - arg3==0 arms kTickRingSpawn +
// stateFlags &= ~1; then the d[0..10] fill (2.51f*p1, p2/p3*ms, d[9] = ftol(p1)),
// animChannel[1] = 0; arg3 != 0 also runs Net_ConfigParam (same code both sides).
RE_SELFTEST(0x004471b0, "Comp_FireHandler_06", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    float *p = st_fire4(st);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->pNetParams = 0;                                   // Net_SetParam/ConfigParam bail
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<FireTbl_t>(self, (int)st.rand(), (const uint8_t *)p,
                       (st.range(0, 1) == 0) ? 0 : (int)st.range(1, 99));
}

// 0x004476c0 RET 0xc (component.cpp:10238): slot 7 - d[3..6] = 1.0f-delta *p[3],
// d[8] = 0x10 (the faithful out-of-range channel store at self+0x11c), d[9] = ms
// raw, d[10] = ms*4.0f; arg3==0 arms kTickChannelTorque.
RE_SELFTEST(0x004476c0, "Comp_FireHandler_07", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    float *p = st_fire4(st);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->pNetParams = 0;                                   // Net_SetParam/ConfigParam bail
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<FireTbl_t>(self, (int)st.rand(), (const uint8_t *)p,
                       (st.range(0, 1) == 0) ? 0 : (int)st.range(1, 99));
}

// 0x00447990 RET 0xc (component.cpp:10338): slot 8 - same fill with d[8] = 2
// (in-bounds), d[10] = ms*5.0f, animChannel[2] = 1.0f; arms kTickChannelTorque2.
RE_SELFTEST(0x00447990, "Comp_FireHandler_08", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    float *p = st_fire4(st);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->pNetParams = 0;                                   // Net_SetParam/ConfigParam bail
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<FireTbl_t>(self, (int)st.rand(), (const uint8_t *)p,
                       (st.range(0, 1) == 0) ? 0 : (int)st.range(1, 99));
}

// 0x00448640 RET 0xc (component.cpp:10558): slot 13 - arg3==0 arms kTickOscillateSpawn,
// clears stateFlags bit 0 and plays cue 0x47 via SoundSetChannelPos AT THE FORTRESS
// (no authority gate). The manager fixture makes SoundSetChannelPos return at its
// first guard: entry 0x47 soundIdx = -1 (msound.cpp:2584). d[0..2] clamp from ABOVE
// at 1.0f (ms*p), d[3] raw.
RE_SELFTEST(0x00448640, "Comp_FireHandler_13", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    uint8_t *fort = (uint8_t *)st.buf(2, 0x1d74);
    st.fill(fort, 0x1d74);
    float *p = st_fire4(st);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;                                   // Net_SetParam bail (arg3 arms)
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    // Sound manager: channelTable -> 80-entry table, channel 0x47 soundIdx = -1
    uint8_t *mgr = (uint8_t *)st.buf(4, 0x400);
    st.fill(mgr, 0x400);
    uint8_t *chTab = (uint8_t *)st.buf(5, 80 * 0x1c);
    st.fill(chTab, 80 * 0x1c);
    memcpy(mgr + 0x394, &chTab, 4);                        // channelTable field
    *(int16_t *)(chTab + 0x47 * 0x1c) = -1;                // gate: soundIdx == -1
    g_SoundMgr_5b78c8 = (SoundManager *)mgr;
    st.call<FireTbl_t>(self, (int)st.rand(), (const uint8_t *)p,
                       (st.range(0, 1) == 0) ? 0 : (int)st.range(1, 99));
}

// 0x004477e0 / 0x00447ab0 (component.cpp:10275/10370): the identical ChannelTorque
// twin ticks. d[7] cost (energy -= cost decides the gate), d[8] channel (0x10 =
// faithful pad_11c slot in handler 07's data; also test plain 0..15), d[9] vel,
// d[10] max (StepAnimChannel arm), d[1]/d[3] drive the f244 turn-rate impulse with
// the heading angle normalised into (-pi, pi] (heading +-4 hits both norm arms).
// isAuthority 0/1: the non-authority arm runs the original 0x0041fff0 Net_GetParam
// bail (pNetParams = 0, like the SingleSensorAnim test at 0x0044a8b0).
static void st_chantorque_case(re_st_ctx &st, uint32_t chIdx)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x1d74);
    st.fill(fort, 0x1d74);
    ((CFortress *)fort)->heading = proj_real(st, -4.0f, 4.0f);   // both norm arms reachable
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[1].f = proj_real(st, -4.0f, 4.0f);
    d[3].f = proj_real(st, -2.0f, 2.0f);
    d[7].f = proj_real(st, -4.0f, 4.0f);
    self->energy = proj_real(st, -2.0f, 6.0f);
    d[8].i = (int32_t)chIdx;
    d[9].f = proj_real(st, -2.0f, 2.0f);
    d[10].f = 1.0f;
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<TickConsumer_t>(self);
}
RE_SELFTEST(0x004477e0, "Comp_TickBehavior_ChannelTorque", 300)
{
    st_chantorque_case(st, st.range(0, 1) ? 0x10u : st.range(0, 15));
}
RE_SELFTEST(0x00447ab0, "Comp_TickBehavior_ChannelTorque2", 300)
{
    st_chantorque_case(st, st.range(0, 1) ? 2u : st.range(0, 15));
}

// 0x00447f70 (component.cpp:10501): SlotToggle tick. d[4] active gate (energy >=
// d[5] on entry, stop arm clears tick + flags|=1), then local = energy >= d[0]
// (authority) or the net bail; local!=0 steps channel d[1] (vel at model+0x0a),
// d[3] == 0/1 sets fortress flags2e0 bit 8/bit 0, energy -= d[0]; local==0 zeroes
// the channel, kills the tick, d[4] = 0. Tail: raw dword mirror d[1] -> d[2].
RE_SELFTEST(0x00447f70, "Comp_TickBehavior_SlotToggle", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = proj_real(st, -2.0f, 2.0f);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x1d74);
    st.fill(fort, 0x1d74);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    self->energy = proj_real(st, -4.0f, 6.0f);
    d[0].f = proj_real(st, -2.0f, 3.0f);
    d[1].i = (int32_t)st.range(0, 15);
    d[2].i = (int32_t)st.range(0, 15);
    d[3].i = (int32_t)st.range(0, 3);                       // sub 0 / 1 / other
    d[4].i = (int32_t)st.range(0, 2);                       // active flag arms
    d[5].f = proj_real(st, -2.0f, 3.0f);                    // entry gate
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<TickConsumer_t>(self);
}

// 0x0044d370 RET 0xc (component.cpp:9924): kBehaviorInit slot 14 init - arms
// kTickType14, d[0..3] = p[0..3] * ModelScale (one FSTP each), d[4] = d[5] = 0,
// animChannel[1..4] cleared (raw dword 0).
RE_SELFTEST(0x0044d370, "Comp_InitBehavior_Type14", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;
    float *p = st_fire4(st);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<FireTbl_t>(self, (int)st.range(0, 2), (const uint8_t *)p, (int)st.range(0, 2));
}

// 0x0044b190 RET 0xc (component.cpp:8553): localized-shield init - d[9] = preset,
// arm kTickShield, shield window writes (+0x5dc..+0x5f0), preset-table 0x005484d0
// row: d[1] channel (dumped THIS session: rows 0..3 = channels 3/4/6/6, onScale
// 11/1000/0/0, closeTicks 60) x ModelScale clamped > 1.0f, d[6] = closeTicks,
// animChannel[d1] = d[3] raw, net arms Net_ConfigParam + Net_SetParam x3.
RE_SELFTEST(0x0044b190, "Comp_InitBehavior_Shield", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *model = (uint8_t *)st.buf(1, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 400) / 100.0f;   // clamps fire at ms>0.1
    uint32_t *pre = (uint32_t *)st.buf(2, 4 * sizeof(uint32_t));
    pre[0] = st.rand();                                          // energy gate raw
    pre[1] = st.rand();                                          // shieldCapMult raw float
    pre[2] = st.rand();                                          // minH raw
    pre[3] = st.rand();                                          // maxH raw
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->model = model;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<Init4I_t>(self, (int32_t)st.range(0, 3), (uint32_t)(uintptr_t)pre,
                      (int32_t)st.range(0, 1));
}

// 0x0044c5e0 (component.cpp:6202): Cyclic tick. Authority: go = (energy >= d[0].f),
// gate = dword at fortress byte2cc(+0x2cc); non-authority: Net_GetParam 4-push bail.
// gate&&go: (auth only) energy -= d[0], switch d[6] +=abilityDrain to fort
// field2dc/2d4/2d8; THEN BOTH step channel d[1] (lo/hi d[2]/d[3], vel &d[5]).
// Else raw dword d[4] -> animChannel[d[1]]. Tail Net_SetParam(go, gate) raw.
RE_SELFTEST(0x0044c5e0, "Comp_TickBehavior_Cyclic", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    self->energy = proj_real(st, -4.0f, 6.0f);
    self->abilityDrain = proj_real(st, -2.0f, 2.0f);
    d[0].f = proj_real(st, -2.0f, 3.0f);
    d[1].i = (int32_t)st.range(0, 15);
    d[2].f = proj_real(st, -2.0f, 0.0f);
    d[3].f = proj_real(st, 0.0f, 2.0f);
    d[4].u = st.rand();
    d[5].f = proj_real(st, -2.0f, 2.0f);
    d[6].i = (int32_t)st.range(0, 4);                        // 0/1/2 switch + default
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<TickConsumer_t>(self);
}

// 0x0044aaf0 (component.cpp:6256): ThreeAxis tick. Authority: v =
// EvaluateSensor(d[4]) (modes 0..8 read self only; mode 22 with animChannel[1]
// 0.98f-equal/NaN gives v = 1.0f -> the FpuEq trigger arm runs
// ExecuteTriggerAction(d[5]) - full ExecTrig recipe incl. st_pin_sound_gate and
// def+0x226 = 20 (fire row -> 0x0044dd70 no-op)). Non-authority: d[6] < 0 -> RET;
// else Net_GetParam 3-push bail. d[4] == 11/12 shift d[0] by +-1.0f; tail
// Net_SetParam((double)v).
RE_SELFTEST(0x0044aaf0, "Comp_TickBehavior_ThreeAxis", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *def = (uint8_t *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    def[0x226] = 20;                                        // no-op fire table row
    uint8_t *fort = (uint8_t *)st.buf(2, 0x1d74);
    st.fill(fort, 0x1d74);
    uint8_t *model = (uint8_t *)st.buf(3, 0x10);
    st.fill(model, 0x10);
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = (CFortress *)fort;
    self->def = (CComponentDef *)def;
    self->model = model;
    self->pNetParams = 0;
    self->isAuthority = (int32_t)st.range(0, 1);
    self->i150 = (int32_t)st.range(0, 3);
    self->gridX = (int32_t)st.range(0, 31);
    self->gridZ = (int32_t)st.range(0, 31);
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[0].f = proj_real(st, -8.0f, 8.0f);
    d[4].i = (st.range(0, 3) == 0) ? 22
           : (int32_t)(st.range(0, 2) == 0 ? st.range(11, 12) : st.range(0, 8));
    if (d[4].i == 22)                                       // sensor mode 22 gate
        if (st.range(0, 1)) self->animChannel[1] = 0.98f;   // equal -> v = 1.0f
        else *(uint32_t *)&self->animChannel[1] = 0x7fc00000u; // NaN -> v = 0.0f? no:
                                                              // 0044e40f C0=1 -> res 0
    d[5].i = (int32_t)st.range(0, 24);                      // trigger action ladder
    d[6].i = (int32_t)st.range(0, 2) == 0 ? -1 : (int32_t)st.range(0, 20);
    st.call<TickConsumer_t>(self);
}

// 0x0044d330 (component.cpp:6974): 56-B timed-pulse tick - d[3]++; while
// (int)d[3] < (int)d[2] return; else animChannel[d[0]] = raw dword d[1] and d[3] = 0.
RE_SELFTEST(0x0044d330, "Comp_TickBehavior_TimedPulse", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[0].i = (int32_t)st.range(0, 15);
    d[1].u = st.rand();
    d[2].i = (int32_t)st.range(0, 4);                        // counter arms: < and >=
    d[3].i = (int32_t)st.range(0, 4);
    st.call<TickConsumer_t>(self);
}

// 0x004480f0 RET 0xc (component.cpp:8269): fire slot 11 artillery loader - arg3==0
// arms kTickArtilleryBurst + stateFlags &= ~1; ALWAYS d[0] = shotEnergy raw,
// d[1] = ftol(p[1]), d[2] = 1, d[3]/d[4] = p[2]/p[3] raw, d[5]/d[6] = pad_5a0[0]/[1]
// raw, d[7] = ftol(p[0]).
RE_SELFTEST(0x004480f0, "Comp_FireHandler_11", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    float *p = st_fire4(st);
    p[0] = proj_real(st, -15.0f, 15.0f);                    // ftol arms both
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<Fire16_t>(self, st.rand(), p, (st.range(0, 1) == 0) ? 0u : (uint32_t)st.range(1, 99));
}

// 0x00447e40 RET 0xc (component.cpp:10478): fire slot 10 toggle. Already-ticking arm
// clears the tick and zeroes animChannel[d[1]]/animChannel[d[2]] (indices pinned small);
// else flag!=0 -> d[4]=0; else arm kTickSlotToggle + (authority) sound cue 0x48 at the
// fortress (+0x1fc/+0x200) - sound gate pinned like the Fire13 test (soundIdx[0x48] = -1).
// Then: d[0]=p0 raw, d[1]=ftol(p1), d[2]=ftol(p2), d[5]=p3 raw, d[3]=subType,
// stateFlags |= 1, net arms.
RE_SELFTEST(0x00447e40, "Comp_FireHandler_10", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    float *p = st_fire4(st);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    self->slotData[1].i = (int32_t)st.range(0, 15);         // pre-call channel indices
    self->slotData[2].i = (int32_t)st.range(0, 15);
    if (st.range(0, 1))
        self->behaviorTick[slot] = 1;                       // already-ticking arm
    else
        self->behaviorTick[slot] = 0;
    uint8_t *mgr = (uint8_t *)st.buf(4, 0x400);
    st.fill(mgr, 0x400);
    uint8_t *chTab = (uint8_t *)st.buf(5, 80 * 0x1c);
    st.fill(chTab, 80 * 0x1c);
    memcpy(mgr + 0x394, &chTab, 4);
    *(int16_t *)(chTab + 0x47 * 0x1c) = -1;
    *(int16_t *)(chTab + 0x48 * 0x1c) = -1;
    g_SoundMgr_5b78c8 = (SoundManager *)mgr;
    st.call<FireTbl_t>(self, (int)st.range(0, 3), (const uint8_t *)p,
                       (st.range(0, 1) == 0) ? 0 : (int)st.range(1, 99));
}

// 0x00446860 (component.cpp:6110): Compass tick. Authority: energy -= d[6], flag =
// (energy >= 0); non-auth Net_GetParam bail. flag==0: channel d[7] = 1.0f, channels
// 3/4 = 0, kill tick (auth: energy = 0). Else: StepAnimChannel(d[7], 0, d[9], vel
// d[8], wrap 1) + StepAnimChannel(3, 0, 1, vel = modelScale slot), and on authority
// the pf = fort->primaryFortress block: Atan2/cos calls (results per the body
// comments), angle d[1]+heading normalised into (-pi,pi] (heading +-4 fires both
// arms), fort->f244 -= d[2]*ang, pf->velX23c/velZ240 +- (d[3]*cos*ang*d[0]),
// GetHorizontalDistanceTo (discarded), then StepAnimChannel(4, ..., wrap 0).
RE_SELFTEST(0x00446860, "Comp_TickBehavior_Compass", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill((uint8_t *)fort, sizeof(CFortress));
    CFortress *pf = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill((uint8_t *)pf, sizeof(CFortress));
    uint8_t *model = (uint8_t *)st.buf(3, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 300) / 100.0f;
    fort->heading = proj_real(st, -4.0f, 4.0f);
    fort->primaryFortress = pf;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = fort;
    self->model = model;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    self->energy = proj_real(st, -4.0f, 6.0f);
    d[0].f = proj_real(st, -2.0f, 2.0f);
    d[1].f = proj_real(st, -4.0f, 4.0f);
    d[2].f = proj_real(st, -2.0f, 2.0f);
    d[3].f = proj_real(st, -2.0f, 2.0f);
    d[6].f = proj_real(st, -2.0f, 3.0f);                 // cost -> flag arms
    d[7].i = (int32_t)st.range(0, 15);
    d[8].f = proj_real(st, -2.0f, 2.0f);                 // pVel
    d[9].f = proj_real(st, 0.5f, 4.0f);                  // channel max
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<TickConsumer_t>(self);
}

// 0x00445a20 RET 0xc (component.cpp:10039): fire slot 1 - arg3==0 arms kTickRepairBeam;
// d[0]=1, d[1]=p0 raw, d[2]=p1 raw, d[4] = (d[2] / fort->componentCount(+0x3d8c, int,
// divide-by-zero -> inf, both sides alike)) * p2 (one FSTP round, x87expr 00445a7e),
// d[3] = ms*30.0f, animChannel[1] = 0.
RE_SELFTEST(0x00445a20, "Comp_FireHandler_01", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill((uint8_t *)fort, sizeof(CFortress));
    uint8_t *model = (uint8_t *)st.buf(2, 0x0e);
    st.fill(model, 0x0e);
    *(float *)(model + 0x0a) = (float)st.range(0, 300) / 100.0f;
    float *p = st_fire4(st);
    fort->componentCount = (st.range(0, 3) == 0) ? 0 : (int32_t)st.range(1, 6);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = fort;
    self->model = model;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    st.call<FireTbl_t>(self, (int)st.rand(), (const uint8_t *)p,
                       (st.range(0, 1) == 0) ? 0 : (int)st.range(1, 99));
}

// 0x00445ae0 (component.cpp:10074): RepairBeam tick. Gate energy >= d[2] (auth) or the
// Net_GetParam bail; local==0 -> animChannel[d0]=0 + kill tick; else StepAnimChannel
// (0, d3, vel d1, wrap 1), and on authority: FastMath_Cos world position, sound cue
// 0x52 when g_TickInFrame == 0 (gate pinned soundIdx[0x52] = -1), then
// CFortressComponent_RepairHealth(components3d90[i], d[4], 0) for componentCount
// entries (two REAL component buffers, the RepairHealth test's fill), energy -= d[2].
RE_SELFTEST(0x00445ae0, "Comp_TickBehavior_RepairBeam", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill((uint8_t *)fort, sizeof(CFortress));
    // repair-target fixture = the RepairHealth test recipe (component.cpp:4144):
    // shared def/fortS/scaler; both array entries point at ONE component buffer.
    CComponentDef *defS = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(defS, sizeof(CComponentDef));
    CFortress *fortS = (CFortress *)st.buf(3, sizeof(CFortress));
    st.fill((uint8_t *)fortS, sizeof(CFortress));
    CDamageStatScaler *scaler = (CDamageStatScaler *)st.buf(4, sizeof(CDamageStatScaler));
    st.fill((uint8_t *)scaler, sizeof(CDamageStatScaler));
    scaler->m_nStatCount = 0;
    uint8_t *snd = (uint8_t *)st.buf(5, 0x2000);              // mgr @0, table @0x1000
    st.fill(snd, 0x2000);
    uint8_t *tab = snd + 0x1000;
    memcpy(snd + 0x394, &tab, 4);                             // channelTable = @0x1000
    *(int16_t *)(tab + 0x52 * 0x1c) = -1;                     // cue 0x52 gate
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    g_SoundSfxVolIdx = 0;                                    // SoundSetChannelPos guards
    g_SoundEnabled = 0;
    g_TickInFrame = 0;
    g_NetSession_574644 = 0;                                 // RepairHealth net gate
    CFortressComponent *cA = (CFortressComponent *)st.buf(6, sizeof(CFortressComponent));
    st.fill(cA, sizeof(CFortressComponent));
    cA->def = defS;
    cA->fortress = fortS;
    cA->ownerFortress = fortS;
    cA->buf620 = scaler;
    cA->isAuthority = (int32_t)st.range(0, 1);
    static CFortressComponent *kComps[2];                     // components3d90 target
    kComps[0] = cA; kComps[1] = cA;
    fort->components3d90 = kComps;
    fort->componentCount = (st.range(0, 2) == 0) ? 0 : 2;     // 0 or 2 repairs
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->fortress = fort;
    self->pNetParams = 0;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    self->energy = proj_real(st, -4.0f, 6.0f);
    d[0].i = (int32_t)st.range(0, 15);
    d[1].f = proj_real(st, -2.0f, 2.0f);
    d[2].f = proj_real(st, -2.0f, 3.0f);
    d[3].f = proj_real(st, 0.0f, 4.0f);
    d[4].f = proj_real(st, -1.0f, 3.0f);
    self->isAuthority = (int32_t)st.range(0, 1);
    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 539) --- 0x0044ca90 Comp_TickBehavior_Periodic (component.cpp:6849,
// asm slice read THIS session via fnctx 00446c10 sibling family; body diff_emulate-swept
// M142a). Arms: d[4].i countdown RET; stateFlags&1==0 RET; energy gate picks
// (energy>=shotEnergy) when def->energyGate1b4>0 else (energy>=unk554); unk590>=unk58c
// gate; switch d[0].i: 2 = first INCLUDED target in the +0x1c38 array decides by
// dists[+0x1c58+i*4] >= d[1].f (RET) vs fire; 1 = sum comp curHealth550 vs
// d[1].f * sum def->maxHealth28 (fire unless strictly greater); 0 = angle sweep over
// the +0x1c78 list (2*d[1].f window, sets sweep byte and RETs) else array-1 walk with
// |AngleDelta| < d[1].f fires; default kind -> straight fire-byte RET. def->fireFnIndex
// pinned 0: the fire block then only re-arms nothing and updates unk590 = float(rem -
// ftol(rem)) (0x0044cbf4) - both sides write the same self cells.
RE_SELFTEST(0x0044ca90, "Comp_TickBehavior_Periodic", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CComponentDef *def = (CComponentDef *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    CFortress *fort = (CFortress *)st.buf(2, 0x3da0);      // +components3d90 at 0x3d90
    st.fill((uint8_t *)fort, 0x3da0);
    CFortress *tgt = (CFortress *)st.buf(3, 0x320);        // target stub (flags2e0..posZ)
    st.fill((uint8_t *)tgt, 0x320);
    tgt->flags2e0 = (uint32_t)st.range(0, 3);              // include-rule bits 1/2 arms

    self->def = def;
    self->fortress = fort;
    self->pNetParams = 0;
    def->fireFnIndex = 0;                                 // fire block: no table call
    def->energyGate1b4 = proj_real(st, -1.0f, 2.0f);
    def->maxHealth28 = proj_real(st, 0.0f, 3.0f);
    def->aimParam1bc = proj_real(st, -2.0f, 2.0f);
    def->angleOffset = proj_real(st, -2.0f, 2.0f);
    self->energy = proj_real(st, -2.0f, 6.0f);
    self->shotEnergy = proj_real(st, 0.0f, 3.0f);
    self->unk554 = proj_real(st, 0.0f, 3.0f);
    if (st.range(0, 3) == 0) { self->unk58c = 1.0f; self->unk590 = 0.0f; }   // gate fail
    else { self->unk58c = proj_real(st, 0.0f, 1.0f); self->unk590 = proj_real(st, 1.0f, 2.0f); }

    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[4].i = (st.range(0, 3) == 0) ? (int32_t)st.range(1, 3) : 0;   // countdown arm
    self->stateFlags = (st.range(0, 3) == 0) ? (self->stateFlags & ~1u)
                                             : (self->stateFlags | 1u);
    d[0].i = (int32_t)st.range(0, 3);                     // kinds 0/1/2 + default
    d[1].f = (st.range(0, 3) == 0) ? proj_real(st, -3.0f, -0.5f)
                                   : proj_real(st, 0.5f, 4.0f);

    // case-2 / case-0 array-1 fixtures: entries at +0x1c38, dist floats at +0x1c58
    int n1 = (int)st.range(0, 3);
    fort->targetFortCount1d38 = n1;
    fort->flags2e0 = (st.range(0, 1) ? 0x200000u : 0u) | ((uint32_t)st.rand() & 0xffffu);
    for (int i = 0; i < 3; ++i) {
        *(CFortress **)((uint8_t *)fort + 0x1c38 + i * 4) =
            (st.range(0, 2) == 0) ? NULL : tgt;
        *(float *)((uint8_t *)fort + 0x1c58 + i * 4) = proj_real(st, 0.0f, 6.0f);
    }
    // case-1 component array (entries point at self: curHealth550 + def pins)
    static CFortressComponent *kPerComps[2];
    kPerComps[0] = self; kPerComps[1] = self;
    fort->components3d90 = kPerComps;
    fort->componentCount = (int)st.range(0, 2);
    // case-0 sweep list: entries at +0x1c78, dist dwords at +0x1c98
    fort->targetFortCount1d3c = (int)st.range(0, 3);
    for (int i = 0; i < 3; ++i) {
        fort->apTargetFortList2_1c78[i] =
            (st.range(0, 2) == 0) ? NULL : (void *)tgt;
        *(float *)&fort->auTargetFortData2_1c98[i] = proj_real(st, 0.0f, 8.0f);
    }
    self->placementAngle = proj_real(st, -3.0f, 3.0f);
    fort->heading = proj_real(st, -3.0f, 3.0f);
    fort->posX = proj_real(st, -20.0f, 20.0f);
    fort->posZ = proj_real(st, -20.0f, 20.0f);
    tgt->posX = proj_real(st, -20.0f, 20.0f);
    tgt->posZ = proj_real(st, -20.0f, 20.0f);

    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 539) --- 0x0044b2e0 Comp_TickBehavior_Shield (component.cpp:9959,
// body read THIS session). Arms: isAuthority 1 (changed = absorbing5e0) / 0
// (Net_GetParam bail via pNetParams=0, then energy = unk554*energy and d[8] := garbage
// local - identical harness-stack values on both sides). "active" EDI = d[5]!=0 ||
// energy>=d[0].f (C0/NaN -> off). EDI==0 -> d[4]=0, animChannel[d[1]]=d[3] (OFF);
// EDI!=0 & changed -> (auth d[8]++), d[4]=1, animChannel[d[1]]=d[2] (ON), d[7]=d[6],
// active5dc=1; EDI!=0 & !changed -> if d[4]: d[7]-- and on hit-zero set OFF, active5dc=1.
// Tail: absorbing5e0=0, Net_SetParam bail, d[5] = EDI ? (energy>d0*0.01f) : 0. The
// shield-down voice call is gated on fortress == g_pCameraController_5bde80->targetFortress;
// camera target pinned 0 (self->fortress non-null) so that tail branch is skipped
// deterministically. d[1] pinned 0..15 (animChannel[0x10] bound).
RE_SELFTEST(0x0044b2e0, "Comp_TickBehavior_Shield", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x100);
    st.fill(fort, 0x100);
    uint8_t *cam = (uint8_t *)st.buf(2, 0x100);
    st.fill(cam, 0x100);
    *(uint32_t *)(cam + 0) = 0;                              // CCameraController targetFortress = 0
    g_pCameraController_5bde80 = (CCameraController *)cam;

    self->fortress = (CFortress *)fort;                      // != camera target -> no voice tail
    self->pNetParams = 0;                                    // Net_GetParam/Net_SetParam bail
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    // isAuthority kept 1: the non-authority path stores the uninitialized `local`
    // (Net_GetParam bails with pNetParams=0 without writing it) straight into the
    // compared d[8] - the pushed-ECX garbage differs between the two engines, so
    // that branch is not self-testable without a Net-param record fixture.
    self->isAuthority = 1;
    self->absorbing5e0 = (int32_t)st.range(0, 1);
    self->energy = proj_real(st, -1.0f, 3.0f);
    self->unk554 = proj_real(st, 0.5f, 3.0f);                // keep the energy/554 ratio finite
    d[0].f = proj_real(st, 0.0f, 3.0f);                      // activation threshold
    d[1].i = (int32_t)st.range(0, 15);                       // animChannel index (0..15)
    d[2].u = (uint32_t)st.rand();                            // ON channel value
    d[3].u = (uint32_t)st.rand();                            // OFF channel value
    d[4].i = (int32_t)st.range(0, 1);                        // active state (unchanged path)
    d[5].i = (int32_t)st.range(0, 1);                        // prev low-power flag
    d[6].i = (int32_t)st.range(0, 4);                        // d[7]=d[6] reload
    d[7].i = (int32_t)st.range(0, 4);                        // countdown (hit-zero arm)
    d[8].i = (int32_t)st.rand();                             // net param counter

    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 539) --- 0x0044dac0 Comp_TickBehavior_Proximity (component.cpp:6552,
// body read THIS session). Arms: the three early exits (g_pGameModeState_5b78d0 non-NULL
// with byte +0x16 == 0; g_bSkipTerrainRender_5b7888 != 0; countdown d[3].i > 0 -> --d[3]),
// the d[3] := d[2] reload, the (energy >= unk554) ordered gate and the stateFlags bit-0
// gate. Scan A (the +0x1c38 target-fortress list / +0x1c58 dist floats): entered unless
// field1d4c > d[0].f ordered; walks n entries applying the include rule (owner fort
// flags2e0 bit 0x80000, else target bit1-clear/bit2-set) and the trig test
// "dists[i] <= lim0 OR unordered". Scan B (active projectile list g_pObjListA_5acc40):
// list pinned NULL so no entry is walked (avoids Player_ArePlayersEnemies + the distSq
// x87 block). Distances kept > lim0 (ordered) so trig stays 0 -> the RaiseAlert + fire-
// handler-table tail (0x0044dc2d) is not entered.
RE_SELFTEST(0x0044dac0, "Comp_TickBehavior_Proximity", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    CFortress *tgt = (CFortress *)st.buf(2, 0x320);
    st.fill((uint8_t *)tgt, 0x320);
    tgt->flags2e0 = (uint32_t)st.range(0, 3);                 // include-rule bit1/bit2 arms
    uint8_t *gm = (uint8_t *)st.buf(3, 0x20);
    st.fill(gm, 0x20);
    gm[0x16] = 0;

    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;

    g_pGameModeState_5b78d0 = (st.range(0, 3) == 0) ? gm : (uint8_t *)0;  // early-return arm
    g_bSkipTerrainRender_5b7888 = (st.range(0, 3) == 0) ? 1 : 0;          // early-return arm
    d[3].i = (int32_t)st.range(0, 3);                         // >0 -> countdown RET
    d[2].i = (int32_t)st.range(0, 5);                         // reload source
    self->energy = proj_real(st, 0.0f, 4.0f);
    self->unk554 = proj_real(st, 0.0f, 4.0f);
    self->stateFlags = (st.range(0, 3) == 0) ? (self->stateFlags & ~1u)
                                             : (self->stateFlags | 1u);
    self->fortress = (CFortress *)fort;

    float lim0 = proj_real(st, 0.5f, 3.0f);
    d[0].u = *(uint32_t *)&lim0;
    float f1d4c = (st.range(0, 3) == 0) ? proj_real(st, 4.0f, 12.0f)   // acc > lim0: skip walk
                                        : proj_real(st, 0.0f, 2.0f);   // walk runs
    *(uint32_t *)(fort + 0x1d4c) = *(uint32_t *)&f1d4c;
    ((CFortress *)fort)->flags2e0 = (st.range(0, 1) ? 0x80000u : 0u)
                                    | ((uint32_t)st.rand() & 0xffffu);
    int n = (int)st.range(0, 3);
    *(int32_t *)(fort + 0x1d38) = n;                          // targetFortCount1d38
    for (int i = 0; i < n; ++i) {
        *(CFortress **)(fort + 0x1c38 + i * 4) = (st.range(0, 2) == 0) ? NULL : tgt;
        float dv = proj_real(st, 6.0f, 30.0f);                // dists[i] > lim0 -> no trig
        *(float *)(fort + 0x1c58 + i * 4) = dv;
    }
    g_pObjListA_5acc40 = (CProjectileOrEffect *)0;            // Scan B: empty list

    // 140z-V5b (session 544): the trigger tail. Owner fort bit 0x80000 CLEAR so the node
    // check runs (0044db6f), node flags2e0 = 3 -> TEST AL,1 set (0044db79) and TEST AL,2
    // set -> 0044db7d; dist 1.0 <= d[0] 10.0 ordered -> AH&0x41 -> JNZ 0044db93 (flag 1)
    // -> 0044db9b JNZ -> 0044dc35: RaiseAlertTimerByIndex(fort, 4) 0x0043cbb0 (pure max,
    // session 532 note), [self+0x3d8] = 7, slotData -> self+0x398, then the fire-handler
    // table call CALL [EDX*4 + 0x00546a88] with EDX = MOVSX byte [def+0x226]: def[0x226]
    // = 1 -> entry 1 = 0x00445a20 (src/data/data.c:3883 - entry 0 is NULL), arg2 =
    // [def+0x214] = a zeroed 0x10-byte slot, arg3 = 0. The handler runs as 1998 code on
    // both sides (no hooks in the self-test); if its own fixture guards fail it faults
    // identically - the three counted blocks are entered before it.
    if ((int)(st.index % 4u) == 3) {      // fixed split, 140z-V5b s544
        g_pGameModeState_5b78d0 = (uint8_t *)0;
        g_bSkipTerrainRender_5b7888 = 0;
        d[3].i = 0; d[2].i = 5;                               // reload, no countdown
        self->energy = 4.0f; self->unk554 = 0.0f;             // energy >= unk554
        self->stateFlags |= 1u;                              // 0x438 bit 0 (same dword)
        float lim0 = 10.0f;
        d[0].u = *(uint32_t *)&lim0;
        float f1d4c = 0.0f;                                  // != d[0] -> walk runs
        *(uint32_t *)(fort + 0x1d4c) = *(uint32_t *)&f1d4c;
        ((CFortress *)fort)->flags2e0 &= ~0x80000u;           // 0044db66 not taken
        *(int32_t *)(fort + 0x1d38) = 1;
        *(CFortress **)(fort + 0x1c38) = tgt;
        tgt->flags2e0 = 3;
        float dv = 1.0f;                                     // <= lim0 -> trig
        *(float *)(fort + 0x1c58) = dv;
        uint8_t *def = (uint8_t *)st.buf(4, 0x240);           // zeroed
        uint8_t *arg2 = (uint8_t *)st.buf(5, 0x10);           // zeroed float quad
        self->def = (CComponentDef *)def;
        def[0x226] = 1; def[0x227] = 0;
        *(uint32_t *)(def + 0x214) = (uint32_t)(uintptr_t)arg2;
    }

    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 540) --- 0x00449900 Comp_TickBehavior_Actuator (component.cpp:6342,
// body asm-annotated THERE). isAuthority pinned 1 (non-auth Net_GetParam bail leaves
// `flag` garbage, and the switch on d[3].i plus the energy stores all depend on it).
// Arms: d[3] 0/1/default; flag via energy vs d[0].f (equal edge armed); d[3]=0:
// fort->flags2e0 |= 0x10, off -> anim[d1]=0/energy=0/tick-off/stateFlags, on -> energy
// -= d[0].f + StepAnimChannel(&anim[d1], d1, 0, 1, &d2, 1); d[3]=1: |= 4, on -> raw
// 1.0f stores, off -> !FpuEq(d5,0) StepAnimChannel(&d5,1,0,1,&d4,0)+energy/anim clears
// vs d5==0 full stop. Net_SetParam bail via pNetParams=0.
RE_SELFTEST(0x00449900, "Comp_TickBehavior_Actuator", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x400);            // flags2e0 at +0x2e0
    st.fill(fort, 0x400);
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->isAuthority = 1;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[0].f = proj_real(st, 0.0f, 3.0f);
    self->energy = (st.range(0, 3) == 0) ? d[0].f : proj_real(st, -1.0f, 4.0f);
    d[1].i = (int32_t)st.range(0, 15);                      // anim channel
    d[2].f = proj_real(st, -2.0f, 2.0f);                    // vel for path 0
    d[3].i = (int32_t)st.range(0, 2);                       // mode 0/1/default
    d[4].f = proj_real(st, -2.0f, 2.0f);                    // vel for path 1
    d[5].f = (st.range(0, 1)) ? 0.0f : proj_real(st, 0.01f, 2.0f);
    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 540) --- 0x0044a540 Comp_TickBehavior_DualSensor (component.cpp:6284,
// body asm-annotated THERE). isAuthority pinned 1 (non-auth leaves v,w garbage: the
// v>0.0f gate and the w-vs-1.0f copy both branch on them). Sensor-id arms copied from
// the PASSing ThreeAxis test (22 = animChannel[1] gate, 11/12, 0..8; gridX/gridZ/i150
// pins kept). Arms: v>0 ordered -> prod/t, StepAnimChannel with wrap d[4] (2 may negate
// t -> FpuEq fails -> d[1] negated); v<=0: d[9]!=0 nothing, else w-vs-1.0f picks
// d[8]/d[7] raw dword into anim[d[0]]. Net_SetParam(double,double) bails.
RE_SELFTEST(0x0044a540, "Comp_TickBehavior_DualSensor", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *def = (uint8_t *)st.buf(1, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    uint8_t *fort = (uint8_t *)st.buf(2, 0x1d74);
    st.fill(fort, 0x1d74);
    self->def = (CComponentDef *)def;
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->isAuthority = 1;
    self->i150 = (int32_t)st.range(0, 3);
    self->gridX = (int32_t)st.range(0, 31);
    self->gridZ = (int32_t)st.range(0, 31);
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[0].i = (int32_t)st.range(0, 15);                      // anim channel
    d[1].f = proj_real(st, -4.0f, 4.0f);                    // scale
    d[2].f = proj_real(st, -4.0f, 0.0f);                    // lo
    d[3].f = proj_real(st, 0.0f, 4.0f);                     // hi
    d[4].i = (int32_t)st.range(0, 2);                       // wrap mode (2 negates t)
    d[5].i = (st.range(0, 3) == 0) ? 22
           : (st.range(0, 2) == 0 ? (int32_t)st.range(11, 12) : (int32_t)st.range(0, 8));
    if (d[5].i == 22)
        if (st.range(0, 1)) self->animChannel[1] = 0.98f;   // sensor 22 gate -> ~1
        else *(uint32_t *)&self->animChannel[1] = 0x7fc00000u;
    d[6].i = (st.range(0, 2) == 0) ? (int32_t)st.range(0, 8)
                                   : (st.range(0, 3) == 0 ? 22 : (int32_t)st.range(11, 12));
    d[7].u = st.rand();                                     // preset value w!=1
    d[8].u = st.rand();                                     // preset value w==1
    d[9].i = (int32_t)st.range(0, 1);                       // v<=0: skip arm
    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 540) --- 0x0044d080 Comp_TickBehavior_DualSequence (component.cpp:6411,
// body asm-annotated THERE, A991q-corrected). isAuthority pinned 1 (non-auth bails
// Net_GetParam with go/u garbage and both drive every store). Authority arms: u via
// d[12]!=0 ordered / scriptAccelCmd2b4&4 / (energy>=unk554) ordered; go via energy vs
// d[0].f; go -> FAddToU32(brakeThrustBits2c0, abilityDrain). u&&go: cue 0x6a when
// g_TickInFrame==0 with st_pin_sound_gate, else cue skipped; d[12]=1.0f,
// field178[5]=10, energy -= d0 clamped >=0; StepAnimChannel(&anim[d1], d1, d3, d4, &d2, 1);
// d[6]!=-1: FpuEq(d8,d9) equal-or-NaN raw copy vs StepAnimChannel(d8,d9,&d11,d7).
// !u||!go: d[12]=0, raw d[5]/d[10] copies. pad_440 nonzero skips the middle block.
RE_SELFTEST(0x0044d080, "Comp_TickBehavior_DualSequence", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    uint8_t *sndMgr = (uint8_t *)st.buf(2, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->isAuthority = 1;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[0].f = proj_real(st, 0.0f, 2.0f);                     // go threshold
    self->energy = (st.range(0, 3) == 0) ? d[0].f : proj_real(st, -1.0f, 3.0f);
    self->unk554 = proj_real(st, -1.0f, 3.0f);
    self->abilityDrain = proj_real(st, 0.0f, 2.0f);
    d[1].i = (int32_t)st.range(0, 15);
    d[2].f = proj_real(st, -2.0f, 2.0f);                    // vel
    d[3].f = proj_real(st, -4.0f, -0.5f);                   // lo
    d[4].f = proj_real(st, 0.5f, 4.0f);                     // hi
    d[5].u = st.rand();                                     // raw anim value (!u||!go)
    d[6].i = (st.range(0, 3) == 0) ? -1 : (int32_t)st.range(0, 15);
    d[7].u = (uint32_t)st.range(0, 2);                      // wrap for the d[6] step
    d[8].u = st.rand();
    d[9].u = (st.range(0, 2) == 0) ? d[8].u : st.rand();    // FpuEq arms
    d[10].u = st.rand();
    d[11].f = proj_real(st, -2.0f, 2.0f);
    d[12].f = (st.range(0, 2) == 0) ? 0.0f : proj_real(st, 0.01f, 2.0f);
    ((CFortress *)fort)->scriptAccelCmd2b4 = (uint32_t)((st.range(0, 1) ? 4u : 0u) | (st.rand() & 3u));
    ((CFortress *)fort)->brakeThrustBits2c0 = (uint32_t)st.rand();
    memcpy(self->pad_440, "\x00\x00\x00\x00", 4);
    if (st.range(0, 3) == 0) *(uint32_t *)self->pad_440 = st.rand() | 1u;
    g_TickInFrame = (st.range(0, 1) == 0) ? 0 : 1;          // cue gate
    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 540) --- 0x00443fc0 CFortressComponent_OnDestroyed_ScatterFloatstones
// (component.cpp:5428, asm-annotated THERE). The "NOT self-testable" note assumed the
// FloatstoneBurst tail must run; it need not: the 32x32 hexFlags walk (+0x5784, strides
// 0x80/4, bit 0x10000), the f1d68/nHex share (silent div-by-zero when nHex==0) and the
// world-position cos chain all run BEFORE the 0x00444169 authority `continue` and the
// 0x0044417f share!=0&&ordered skip. Arms: unk3dc==0 early RET; nHex==0 (share NaN/Inf);
// isAuthority==0 (full walk, no burst); share==0.0 with hexes (C3 -> no burst); and a
// burst arm (minority - FloatstoneBurst 0x0046b120 with zeroed pool globals may fault
// PAIRED; other arms carry the test if it does). Fort buffer must span hexFlags: 0x5784
// + 0x1000 + slack.
typedef void(__attribute__((thiscall)) *OnDestroyed_t)(CFortressComponent *);
RE_SELFTEST(0x00443fc0, "CFortressComponent_OnDestroyed_ScatterFloatstones", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x6800);
    st.fill(fort, 0x6800);
    self->fortress = (CFortress *)fort;

    self->unk3dc = (st.range(0, 3) == 0) ? 0 : (int32_t)st.range(1, 5);
    self->isAuthority = (int32_t)st.range(0, 1);
    uint32_t nh = st.range(0, 2);                 // hexes set: 0 / 1-3
    for (uint32_t i = 0; i < nh; i++)
        *(uint32_t *)(fort + 0x5784 + i * 0x80u + (i & 7u) * 4u) |= 0x00010000u;
    float f1d68;
    if (nh > 0 && st.range(0, 2) == 0) f1d68 = 0.0f;        // share 0.0 -> skip burst
    else f1d68 = proj_real(st, -100.0f, 100.0f);
    *(float *)(fort + 0x1d68) = f1d68;
    ((CFortress *)fort)->heading = proj_real(st, -3.2f, 3.2f);
    ((CFortress *)fort)->posX = proj_real(st, -40.0f, 40.0f);
    ((CFortress *)fort)->posY = proj_real(st, -10.0f, 20.0f);
    ((CFortress *)fort)->posZ = proj_real(st, -40.0f, 40.0f);

    st.ignore(0x0056f920, 0x400);                 // burst arm allocates via CRT
    st.call<OnDestroyed_t>(self);
}

// 140z-V5b (session 540) --- 0x0044c180 Comp_TickBehavior_Type8 (component.cpp:8684,
// body asm-annotated THERE). The body comment's "NOT armable" claim is retracted:
// with isAuthority=1 the flagA/flagB gates compute from energy/unk554/d[12] (no
// net-record needed, Net_Get/SetParam bail via pNetParams=0) and both cue calls run
// over the st_pin_sound_gate manager exactly as proven in the DualSequence test.
// Arms: pad_440 zero/nonzero (flagA), d[12] 0/!=0 (flagB gate), scriptAccelCmd2b4
// bits 0/1 (drain FADD into fwdThrustBits2bc m32fp, channel work vs raw d5/d10
// copies), g_TickInFrame 0/1 (cue 0x3c/0x5f at the fort), energy<d0 unrounded-reset
// (energy=0, d[12]=0, flagB=0), FpuEq(d8,d9) copy vs second stepper (A924y order),
// d[13]==1 third stepper (fVel 0.05f / -0.05f gate-false), and the final
// d[12]=(energy>d0*0x53bfe4) re-stamp + cue 0xd2 when camera.targetFortress==fort.
RE_SELFTEST(0x0044c180, "Comp_TickBehavior_Type8", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    uint8_t *sndMgr = (uint8_t *)st.buf(2, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    uint8_t *cam = (uint8_t *)st.buf(3, 0x100);
    st.fill(cam, 0x100);
    *(uint32_t *)cam = (st.range(0, 2) == 0) ? (uint32_t)(uintptr_t)fort : 0u; // targetFortress
    g_pCameraController_5bde80 = (CCameraController *)cam;

    self->fortress = (CFortress *)fort;
    self->pNetParams = 0;
    self->isAuthority = 1;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    d[0].f = proj_real(st, 0.0f, 3.0f);
    self->energy = proj_real(st, 0.0f, 4.0f);
    self->unk554 = proj_real(st, 0.0f, 4.0f);
    self->abilityDrain = proj_real(st, 0.0f, 2.0f);
    memcpy(self->pad_440, "\x00\x00\x00\x00", 4);
    if (st.range(0, 3) == 0) *(uint32_t *)self->pad_440 = st.rand() | 1u;
    ((CFortress *)fort)->scriptAccelCmd2b4 = st.rand() & 3u;
    *(float *)&((CFortress *)fort)->fwdThrustBits2bc = proj_real(st, -5.0f, 5.0f);
    ((CFortress *)fort)->posX = proj_real(st, -20.0f, 20.0f);
    ((CFortress *)fort)->posZ = proj_real(st, -20.0f, 20.0f);
    g_TickInFrame = (st.range(0, 1) == 0) ? 0 : 1;
    d[1].i = (int32_t)st.range(0, 15);
    d[2].f = proj_real(st, -2.0f, 2.0f);
    d[3].f = proj_real(st, -4.0f, -0.5f);
    d[4].f = proj_real(st, 0.5f, 4.0f);
    d[5].f = proj_real(st, -2.0f, 2.0f);
    d[6].i = (int32_t)st.range(0, 15);
    d[7].i = (int32_t)st.range(0, 2);
    d[8].f = proj_real(st, -3.0f, 3.0f);
    d[9].u = (st.range(0, 2) == 0) ? *(uint32_t *)&d[8].f : (uint32_t)st.rand();
    d[10].f = proj_real(st, -2.0f, 2.0f);
    d[11].f = proj_real(st, -2.0f, 2.0f);
    d[12].i = (int32_t)st.range(0, 1);
    d[13].i = (int32_t)st.range(0, 2);                       // 0/1/other
    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 540) --- 0x0044c770 Comp_TickBehavior_Type10 (component.cpp:8367,
// body asm-annotated THERE). Proximity-family early exits (g_pGameModeState_5b78d0
// byte +0x16, g_bSkipTerrainRender_5b7888, (energy>=unk554) ordered, stateFlags bit0)
// + the aim-point scan: heading-pi cos chain -> aimX/aimZ, list1 (+0x1c38/1d38,
// include rule flags2e0 bit 0x80000 else target bit0-set&bit1-clear) with
// trig = sqrtl - t->radius NOT (diff > d[1]) ordered. trig -> def->fireData214[0x10]
// (byte +0x224) arms the LOS cancel pass over list2 (+0x1c78/1d3c, losDistFactor20c *
// d[1], C0 rule BREAKS the scan on clear), then RaiseAlertTimerByIndex(fort,4),
// curSlot=7, slotData=self+0x398 and the fire table row def->fireFnIndex=0. Target
// buffers are 0x1d74 (radius read at +0x1c18, unlike Proximity's 0x320 stub).
RE_SELFTEST(0x0044c770, "Comp_TickBehavior_Type10", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1d74);
    st.fill(fort, 0x1d74);
    CFortress *tgt = (CFortress *)st.buf(2, 0x1d74);
    st.fill((uint8_t *)tgt, 0x1d74);
    uint8_t *def = (uint8_t *)st.buf(3, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    uint8_t *gm = (uint8_t *)st.buf(4, 0x20);
    st.fill(gm, 0x20);
    gm[0x16] = 0;
    tgt->flags2e0 = (uint32_t)st.range(0, 3);

    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;
    g_pGameModeState_5b78d0 = (st.range(0, 3) == 0) ? gm : (uint8_t *)0;
    g_bSkipTerrainRender_5b7888 = (st.range(0, 3) == 0) ? 1 : 0;
    self->energy = proj_real(st, 0.0f, 6.0f);
    self->unk554 = proj_real(st, 0.0f, 6.0f);
    self->stateFlags = (st.range(0, 3) == 0) ? (self->stateFlags & ~1u)
                                             : (self->stateFlags | 1u);
    self->fortress = (CFortress *)fort;
    self->def = (CComponentDef *)def;
    def[0x226] = 0;                                    // fireFnIndex -> table row 0
    def[0x224] = (uint8_t)(st.range(0, 1) ? st.range(1, 200) : 0);  // LOS pass flag
    *(float *)&def[0x20c] = proj_real(st, 0.1f, 2.0f);  // losDistFactor20c

    float lim0 = proj_real(st, 0.5f, 3.0f);
    d[0].u = *(uint32_t *)&lim0;
    float lim1 = proj_real(st, 0.5f, 20.0f);
    d[1].u = *(uint32_t *)&lim1;
    float f1d4c = (st.range(0, 3) == 0) ? proj_real(st, 4.0f, 12.0f)   // acc > lim0: skip scan
                                        : proj_real(st, 0.0f, 2.0f);
    *(uint32_t *)(fort + 0x1d4c) = *(uint32_t *)&f1d4c;
    ((CFortress *)fort)->flags2e0 = (st.range(0, 1) ? 0x80000u : 0u) | ((uint32_t)st.rand() & 0xffffu);
    ((CFortress *)fort)->heading = proj_real(st, -3.2f, 3.2f);
    ((CFortress *)fort)->posX = proj_real(st, -30.0f, 30.0f);
    ((CFortress *)fort)->posZ = proj_real(st, -30.0f, 30.0f);
    self->localPos.x = proj_real(st, -8.0f, 8.0f);
    self->localPos.z = proj_real(st, -8.0f, 8.0f);
    tgt->posX = proj_real(st, -25.0f, 25.0f);
    tgt->posZ = proj_real(st, -25.0f, 25.0f);
    tgt->radius = proj_real(st, 0.5f, 8.0f);

    int n = (int)st.range(0, 3);
    *(int32_t *)(fort + 0x1d38) = n;
    for (int i = 0; i < n; ++i)
        *(CFortress **)(fort + 0x1c38 + i * 4) = (st.range(0, 2) == 0) ? NULL : tgt;
    int n2 = (int)st.range(0, 3);
    *(int32_t *)(fort + 0x1d3c) = n2;
    for (int i = 0; i < n2; ++i)
        *(void **)(fort + 0x1c78 + i * 4) = (st.range(0, 2) == 0) ? NULL : (void *)tgt;

    st.call<TickConsumer_t>(self);
}

// 140z-V5b (session 540) --- 0x00446fa0 Comp_TickBehavior_TwoParam (component.cpp
// TwoParam body; walk + chain math asm-annotated THERE). Arms: isAuthority pinned 1
// (the non-authority Net_GetParam bail with pNetParams=0 leaves the flag an
// uninitialized local that drives the branch and the tail Net_SetParam arg - the
// Shield-session reason); flag = (energy >= d[0].f) ordered / NaN -> 0. flag!=0:
// Comp_StepAnimChannel x2 (vel float at model+0x0a), energy -= d[0].f (FSTP round),
// the cos/cos chain into the st.buf fortress, then the g_pEntityListHead_574c80 walk
// over st.buf CFortress nodes (node->next NULL terminates; stores controlsLocked1c34=8,
// f244/velX23c/velZ240=0 when NOT (hyp - radius > d[1].f) ordered - NaN stores, not
// armed). flag==0: stateFlags |= 1, animChannel[3]/[5]=0, behaviorTick cleared.
// Net_Get/SetParam bail via pNetParams = 0 on both sides.
RE_SELFTEST(0x00446fa0, "Comp_TickBehavior_TwoParam", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x1d74);
    st.fill((uint8_t *)fort, 0x1d74);
    uint8_t *model = (uint8_t *)st.buf(2, 0x40);
    st.fill(model, 0x40);
    uint8_t *nodeA = (uint8_t *)st.buf(3, 0x1d74);
    st.fill(nodeA, 0x1d74);
    uint8_t *nodeB = (uint8_t *)st.buf(4, 0x1d74);
    st.fill(nodeB, 0x1d74);

    self->fortress = (CFortress *)fort;
    self->model = model;
    self->pNetParams = 0;
    self->isAuthority = 1;
    int slot = (int)st.range(0, 7);
    self->curSlot = slot;
    self->slotData = (BehaviorWord *)self->slotBlock[slot];
    BehaviorWord *d = self->slotData;

    float e = proj_real(st, -2.0f, 4.0f);
    float d0 = proj_real(st, 0.0f, 2.0f);
    if (st.range(0, 3) == 0) e = d0;                       // energy == d0 gate edge
    self->energy = e;
    d[0].f = d0;
    d[1].f = proj_real(st, -1.0f, 4.0f);                   // walk range
    float vel = proj_real(st, 0.0f, 2.0f);
    memcpy(model + 0x0a, &vel, 4);                         // vel float at model+0x0a

    fort->heading = proj_real(st, -3.2f, 3.2f);
    fort->posX = proj_real(st, -30.0f, 30.0f);
    fort->posY = proj_real(st, -10.0f, 10.0f);
    fort->posZ = proj_real(st, -30.0f, 30.0f);
    self->localPos.x = proj_real(st, -8.0f, 8.0f);
    self->localPos.z = proj_real(st, -8.0f, 8.0f);

    // entity list: NULL, or 1-2 st.buf nodes with next chain
    uint32_t larm = st.range(0, 2);
    if (larm == 0) {
        g_pEntityListHead_574c80 = (CFortress *)0;
    } else {
        *(uint32_t *)(nodeA) = (larm == 2) ? (uint32_t)(uintptr_t)nodeB : 0u; // next
        *(uint32_t *)(nodeB) = 0;
        g_pEntityListHead_574c80 = (CFortress *)nodeA;
        for (uint32_t k = 0; k < 2; k++) {
            uint8_t *nd = k ? nodeB : nodeA;
            *(float *)(nd + offsetof(CFortress, posX)) = proj_real(st, -25.0f, 25.0f);
            *(float *)(nd + offsetof(CFortress, posZ)) = proj_real(st, -25.0f, 25.0f);
            *(float *)(nd + offsetof(CFortress, radius)) = proj_real(st, 0.5f, 4.0f);
        }
    }

    st.call<TickConsumer_t>(self);
}

// ==================== 140z-V5b session 541: the spawn-family E0 ticks ====================
// 0x00449780 Comp_TickBehavior_MuzzleFlash (asm read THIS session, 00449780..004497d5 RET,
// 86 B, thiscall ECX only; SUB ESP,0x24 then PUSH ESI):
//   LEA EAX,[ESP] (E-0x24) / PUSH EAX / PUSH 0x1 / CALL 0x00444bf0      00449783-8d
//   LEA ECX,[ESP+0x10] (E-0x18) / PUSH ECX / PUSH 0x2 / CALL 0x00444bf0 00449792-9b
//   PUSH [ESP+0x1c] (E-0xc outPos) / PUSH 0x47c35000 (100000.0f) / PUSH 0x5b0edc /
//   PUSH [ESP+0x1c] (E-0x18 m2) / PUSH [ESP+0x4] (E-0x24 m1) / CALL 0x00449be0
//                                                    004497a0-bb (RET 0x14)
//   MOV EDX,[ESI+0x3d8]; MOV dword [ESI+EDX*4+0x1b4],0 -> behaviorTick[curSlot] = 0
//                                                    004497c0-c6
//   POP ESI / ADD ESP,0x24 / RET                                       004497d1-d5
// 0x005b0edc - PROJ_ARCHETYPES (globals.h: 0x005acc70) = 0x426c = 109 * 0x9c, so the row is
// PROJ_ARCHETYPES[109]. The fixture is the pins of the two PASSing callee tests (0x00444bf0
// muzzle position + 0x00449be0 spawn): the 0x00444bf0 "asset arm" (sub-instance model_asset
// at self+0xd8 == 0) is the one that guards ANY non-zero locator, and MuzzleFlash passes
// locators 1 and 2, so that arm is pinned here. Expect PAIRED faults on every case: the
// spawn's Proj_Destroy reaches the SmartHeap free engine that is never initialised in this
// process (documented in the 0x00449be0 test), so the 004497c0 disarm store never runs;
// the differential carries the two argument setups plus the shared buffers.
RE_SELFTEST(0x00449780, "Comp_TickBehavior_MuzzleFlash", 200)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x7800);
    st.fill((uint8_t *)fort, 0x7800);
    CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill((uint8_t *)def, sizeof(CComponentDef));
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    st.fill((uint8_t *)mdl, 0x20);
    mdl->frames = proj_real(st, -8.0f, 8.0f);

    self->fortress = fort;                    // +0x3f0
    self->ownerFortress = fort;               // +0x3f4
    self->def = def;                          // +0x54c
    *(uint8_t *)((uint8_t *)self + 0x3f9) = (uint8_t)st.range(0, 0xff);  // ownerPlayer
    *(uint32_t *)((uint8_t *)self + 0x48 + 0x90) = 0;   // self+0xd8: muzzle asset arm

    self->localPos.x = comp_coord(st);        // +0x00
    self->localPos.y = comp_coord(st);        // +0x04
    self->localPos.z = comp_coord(st);        // +0x08
    self->placementAngle = (st.range(0, 7) == 0) ? health_variant(st) : comp_coord(st);
    fort->heading = (st.range(0, 7) == 0) ? health_variant(st) : comp_coord(st);
    *(float *)((uint8_t *)fort + 0x1fc) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x200) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x204) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x294) = comp_coord(st);
    def->projType228 = (int8_t)((int32_t)st.range(0, 8) - 4);   // stays inside .data
    def->angleOffset = comp_coord(st);        // +0xdc

    self->curSlot = (int32_t)st.range(0, 7);  // [ESI+0x3d8] of the 004497c0 store

    st_seed_crt_rand(st);                     // 4 draws inside Proj_InitFromArchetype
    g_GameStats_5bc4a8 = 0;
    bool gate = (st.range(0, 7) == 0);        // the 00449c9a spawn gate arm
    *(uint32_t *)((uint8_t *)fort + 0x4700) = gate ? 0u : (uint32_t)st.range(1, 9);
    RE_GLOBAL(uint32_t, 0x00574644) = gate ? 0x77777777u : 0u;

    ProjArchetype *ta = PROJ_ARCHETYPES + 109;         // the PUSH 0x5b0edc row
    st_pin_archetype(st, ta, mdl);
    ta->flags &= ~0xF0000u;                            // vtable-cell tests off
    ta->payload = 0;
    ta->collisionMask = (st.range(0, 2) == 0) ? (st.rand() | 1u) : (st.rand() & ~1u);
    ta->terrCheckMs = 0; ta->fortCheckMs = 0; ta->mineCheckMs = 0;

    st.call<TickConsumer_t>(self);
    st.ret(self->behaviorTick[self->curSlot]);   // 004497c0 disarm (only when no fault)
}

// 0x004494b0 Comp_TickBehavior_RotaryGun (asm read THIS session, LAB_004494b0..0x00449757,
// 680 B, thiscall ECX, SUB ESP,0x34 + PUSH ESI/EDI, plain RET): the prologue fills the two
// 6-entry stack tables turretChannel[6] = {2,3,4,5,7,6} (004494c0/0f/10/14/20/38) and
// turretSocket[6] = {2,7,6,5,4,3} (004494bb..00449510), then switches on d[3]
// (MOV ECX,[EAX+0xc] 004494e3; SUB/JZ 00449518 -> phase 0 at 00449562; DEC/JZ 0044951b ->
// phase 1 straight to the tail 004496de; DEC/JNZ 00449522 -> 00449752 RET for any other
// value; phase 2 = 00449528: d[6]-- (0044952b-2c), JNZ 00449538 RET, d[4]++ with the ==6
// wrap (0044954b-50) and d[3] = 0 (00449559)).
// Phase 0: authority gate CMP [ESI+0x624],EDX / JZ 004496d5 (00449562-68) -> the aim block
// stores self+0x410 = 3, self+0x184 = 4 and the target triple at +0x418/+0x41c/+0x420 from
// six FastMath_Cos 0x004ada30 calls over fort+0x20c/0x1fc/0x200/0x294 and localPos+0x00/+0x08
// (x87expr lines quoted in component.cpp:8010-8060), then
// CFortressComponent_SpawnWeaponProjectile(self, turretSocket[d[4]], 0.0f, 0) at 004496cb-d0
// (RET 0xc). That callee starts with MOV EDI,[0x005acc50] / TEST / JZ 0x004449f8
// (00444466-70, read THIS session): with that global pinned 0 it returns before touching
// self->fortress, def or the live projectile lists, so the whole tick is fault-free and only
// the callee's own firing body stays with its own test (0x00444460).
// d[3]++ on both paths (004496db), then the tail 004496de: FCOMP animChannel[turretChannel
// [d[4]]] against d[1].f + TEST AH,1 + JZ 00449735 -> NOT below (ordered >=): animChannel[ch]
// = raw d[0] dword, d[3]++, d[6] = raw d[5] dword; else StepAnimChannel 0x0044dd80 with the
// RAW dword copy of d[2] as the velocity cell (00449703-08), wrap 0.
RE_SELFTEST(0x004494b0, "Comp_TickBehavior_RotaryGun", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x7800);
    st.fill((uint8_t *)fort, 0x7800);
    self->fortress = fort;                        // +0x3f0 (0044956e)
    RE_GLOBAL(uint32_t, 0x005acc50) = 0;          // 00444466: fire callee takes its RET early
    self->isAuthority = (int32_t)st.range(0, 1);  // +0x624 (00449562)

    self->curSlot = (int32_t)st.range(0, 7);
    self->slotData = (BehaviorWord *)self->slotBlock[self->curSlot];
    BehaviorWord *d = self->slotData;
    static const int32_t chOf[6] = {2, 3, 4, 5, 7, 6};   // 004494c0-00449500
    d[0].f = proj_real(st, -2.0f, 0.0f);          // channel reset / fMin
    d[1].f = proj_real(st, 0.0f, 3.0f);           // charge target / fMax
    d[2].u = st.rand();                           // raw dword velocity cell (00449703-08)
    d[3].i = (int32_t)st.range(0, 3);             // phase 0 / 1 / 2 / 3 = default RET
    d[4].i = (int32_t)st.range(0, 5);             // turret index: both tables are 6 long
    d[5].i = (int32_t)st.range(0, 4);             // cooldown start (0044974f raw copy)
    d[6].i = (int32_t)st.range(1, 5);             // cooldown counter (0044952b DEC)
    int ch = chOf[d[4].i];
    float a = proj_real(st, -1.0f, 3.5f);
    if (st.range(0, 3) == 0) a = d[1].f;          // ordered-equal tail arm (004496f2)
    self->animChannel[ch] = a;

    fort->heading = proj_real(st, -3.2f, 3.2f);   // +0x20c
    *(float *)((uint8_t *)fort + 0x1fc) = proj_real(st, -30.0f, 30.0f);
    *(float *)((uint8_t *)fort + 0x200) = proj_real(st, -30.0f, 30.0f);
    *(float *)((uint8_t *)fort + 0x294) = proj_real(st, -10.0f, 20.0f);
    self->localPos.x = proj_real(st, -8.0f, 8.0f);   // +0x00
    self->localPos.z = proj_real(st, -8.0f, 8.0f);   // +0x08

    st.call<TickConsumer_t>(self);
    st.ret(d[3].i);                               // 004496db / 0044973f / 00449559
    st.ret(d[4].i);                               // 00449541-50 turret wrap
    st.ret(d[6].i);                               // 0044952b DEC / 0044974f copy
    st.ret(self->animChannel[ch]);                // 00449737 raw store / 0044972a stepper
    st.ret(self->target.type);                    // 0044969c (+0x410)
    st.ret(self->gunnerSkill);                    // 004496a6 (+0x184)
}

// 0x0044ba10 Comp_TickBehavior_Perimeter (asm read THIS session for the gate/frame/loop
// sites: the tail spin loops 0044be2b-0044be7d and 0044bea1-0044becf, the store tail
// 0044becf-0044bf03, and the body map in component.cpp:7256-7390; 1360 B, thiscall ECX,
// SUB ESP,0xc + PUSH EBX/ESI/EDI, plain RET, no spawn and no heap anywhere): the
// perimeter-sweep tick. Authority computes go = (energy >= d[0].f) ordered
// (0044ba28-3f FCOMP + TEST AH,1) and BL = fort->scriptVelCmd2a8; mid =
// float((d[2].f + d[3].f) * 0.5f) is FSTP'd to a slot re-read as float32 (volatile in the
// body). go == 0 jumps to the store tail (0044becf, ran = 0). go != 0:
// pad_440 == 0 -> fort->turnThrustBits2ac = float(d[5].f * abilityDrain + old)
// (0044bab3-dc); then one of three scans by BL bit0 / bit1 / neither, each sharing the
// first clamp, the delta-abs block and the third clamp (component.cpp:7275-7299, the
// 0044bcbf/0044bdc6 FCHS-vs-FLD-ST0 rule from session 504), and the else scan has the
// ch == mid or unordered pre-test skip at 0044bd3b-4b.
// Then the two channel loops: while (anim[d[1]] > 1.0f ordered) anim[d[1]] -= 1.0f
// (0044be3b FCOMP 0x0053bff8 + TEST AH,0x41, JNZ exits at 0044be7d, so a NaN channel
// leaves that loop) and while NOT (anim[d[1]] >= 0.0f ordered) anim[d[1]] -= -1.0f
// (0044be8d FCOMP 0x0053c000 + TEST AH,1): a NaN channel would SPIN THERE forever, so
// every channel this index can reach is pinned to a moderate finite float.
// Store tail: ran -> energy -= d[0].f (0044bed9 FSTP +0x558), StepAnimChannel(&anim[d[6]],
// d[6], d[9].f, raw d[10] dword, &d[4], 1) at 0044bf03, anim[d[12]] = raw d[13]; not ran ->
// anim[d[6]] = raw d[11], anim[d[12]] = raw d[14]; then Net_SetParam(self, curSlot, go,
// BL & 1, BL & 2) (0044bf54; bails with pNetParams = 0). isAuthority pinned 1: the
// non-authority Net_GetParam 0x0044ba6c leaves go/o2/o3 unwritten in the original when it
// bails (the Shield/TwoParam reason).
RE_SELFTEST(0x0044ba10, "Comp_TickBehavior_Perimeter", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x1d74);
    st.fill((uint8_t *)fort, 0x1d74);
    uint8_t *sndMgr = (uint8_t *)st.buf(2, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    float camY = proj_real(st, -10.0f, 30.0f);           // g_DefaultWeatherCamY_589a84
    memcpy((void *)(uintptr_t)0x00589a84, &camY, 4);

    self->fortress = fort;
    self->pNetParams = 0;
    self->isAuthority = 1;                              // 0044ba18
    g_TickInFrame = (st.range(0, 1) == 0) ? 0 : 1;       // cue gate 0044bb08/bbea

    self->curSlot = (int32_t)st.range(0, 7);
    self->slotData = (BehaviorWord *)self->slotBlock[self->curSlot];
    BehaviorWord *d = self->slotData;
    d[0].f = proj_real(st, 0.0f, 2.0f);
    self->energy = (st.range(0, 3) == 0) ? d[0].f : proj_real(st, -1.0f, 3.0f);  // go gate
    self->abilityDrain = proj_real(st, 0.0f, 2.0f);
    fort->scriptVelCmd2a8 = (int32_t)st.range(0, 3);    // BL: bit0/bit1 pick the scan
    d[1].i = (int32_t)st.range(0, 15);                  // the loop channel index
    d[6].i = (int32_t)st.range(0, 15);                  // store-tail channel
    d[12].i = (int32_t)st.range(0, 15);                 // raw-store channel
    d[2].f = proj_real(st, -3.0f, 3.0f);
    d[3].f = proj_real(st, -3.0f, 3.0f);
    d[4].f = proj_real(st, -2.0f, 2.0f);                // tail velocity cell (by address)
    d[5].f = proj_real(st, -2.0f, 2.0f);                // turnThrustBits2ac factor
    d[9].f = proj_real(st, -4.0f, -0.5f);
    d[10].u = st.rand();
    d[11].u = st.rand();
    d[13].u = st.rand();
    d[14].u = st.rand();
    for (int i = 0; i < 0x10; i++)                      // finite: the >=0 loop spins on NaN
        self->animChannel[i] = proj_real(st, -2.0f, 4.0f);
    if (st.range(0, 3) == 0)                            // arm the >1.0f decrement loop
        self->animChannel[d[1].i] = proj_real(st, 2.0f, 6.0f);
    if (st.range(0, 3) == 0)                            // the ch == mid pre-test arm:
        self->animChannel[d[1].i] =                     // the same 80-bit chain the 0044ba9d
            (float)(((long double)d[2].f + (long double)d[3].f)  // ab FLD/FSUB... FSTP wrote
                    * (long double)0.5f);
    fort->posX = proj_real(st, -20.0f, 20.0f);
    fort->posZ = proj_real(st, -20.0f, 20.0f);
    memcpy(self->pad_440, "\x00\x00\x00\x00", 4);       // f440: scan selector
    if (st.range(0, 3) == 0) *(uint32_t *)self->pad_440 = st.rand() | 1u;

    st.call<TickConsumer_t>(self);
    st.ret(self->energy);                               // 0044bed9 (ran arm)
    st.ret(self->animChannel[d[1].i]);                  // 0044be57 / 0044bea9 loops
    st.ret(self->animChannel[d[6].i]);                  // 0044bf03 / 0044bf23
    st.ret(self->animChannel[d[12].i]);                 // 0044bf14 / 0044bf36
    st.ret(fort->turnThrustBits2ac);                    // 0044badc
}

// 0x00448ef0 Comp_TickBehavior_StepSequence (asm/gate sites read THIS session through the
// frame map and body annotation in component.cpp:7419-7700, re-confirmed against
// decomp/strat_all.asm for the sites used below; 0x00448ef0..0x0044940b RET, thiscall ECX,
// SUB ESP,0x28 + PUSH EBX/EBP/ESI/EDI, plain RET): the step-sequence effect tick.
//   non-authority (CMP [ESI+0x624] / JZ 0x004493db): Net_GetParam(self, curSlot, &v) then
//     animChannel[d[4]] = v; RET. Left unarmed: with pNetParams = 0 that callee bails and
//     the original's v slot is unwritten frame memory (the TwoParam/Shield reason).
//   authority: stepCounter(+0x524 word) != 0 -> AX = 1, else AX = (energy >= abilityDrain
//     +0x57c) ordered (00448f10-21); AX == 0 -> the STOP arm: animChannel[d[4]] = 0,
//     stateFlags |= 1, behaviorTick[curSlot] = 0, Net_SetParam, RET (00448f38-7b).
//   otherwise the Oscillate-shaped cos chain writes chainX/Y/Z (E-0x24/E-0x20/E-0x1c) from
//     fort+0x20c/0x1fc/0x294/0x200 and localPos, chainY = float(posY - (-4.0f)), then the
//     target switch on self->target.type(+0x410) (00449038-43) fills tgt[0..2] =
//     E-0x18/E-0x14/E-0x10 for type 1 (target COMPONENT at +0x414: its +0x3f0 fortress and
//     localPos), type 2 (that pointer as a FORTRESS, chain factors from self->target.pos.x/z
//     at +0x418/+0x420) and type 3 (raw dwords + the g_DefaultWeatherCamY_589a84 slot).
//     Type 0 / >= 4 leaves the three slots unwritten in the ORIGINAL (the rebuild holds the
//     fixed kStepTargetSlot), so that value is only reachable when nothing reads it.
//   d[6]-- (004491c3); > 0 -> straight to the tail 0044934e. Else SoundSetChannelPos
//     (0x005223c0, cue 0x60) over the chain slots, d[6] = d[5], ConsumeWeaponShotEnergyAndReload
//     0x00444340, the inverted stepCounter recompute (00449209-29) with the camera voice cue
//     0xd0 when fortress == *(CFortress**)g_pCameraController_5bde80, then
//     Comp_SpawnAttachedEffect(self, &chainSlots, tgt, PROJ_ARCHETYPES[109] (PUSH 0x005b0edc),
//     d[3].i, outPos) at 0044927f. Success and fail both end in
//     d[8].f = float(sqrtl(...) * ...) clamped to 1.0f when ordered > 1.0f (00449347).
//   Tail 0044934e: animChannel[d[4]] = RAW d[8] dword (00449357), Net_SetParam, and either
//     "d[7] != 0 -> zero d[7], RET" (004493d0) or the disarm block anim[d4] = 0, d[8] = 0,
//     stateFlags |= 1, d[6] = 1, behaviorTick[curSlot] = 0, Net_SetParam (0044937c-cf).
// Arms: STOP (AX = 0), the d[6] > 0 clean tail (the spawn never runs, so no fault), and a
// minority spawn arm with target.type 1..3 pinned (that callee's Proj_Destroy faults the
// same way on both sides - see the 0x00449be0 test).
RE_SELFTEST(0x00448ef0, "Comp_TickBehavior_StepSequence", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x1d74);
    st.fill((uint8_t *)fort, 0x1d74);
    CFortress *tf = (CFortress *)st.buf(2, 0x1d74);
    st.fill((uint8_t *)tf, 0x1d74);
    CFortressComponent *tc = (CFortressComponent *)st.buf(3, sizeof(CFortressComponent));
    st.fill(tc, sizeof(CFortressComponent));
    uint8_t *def = (uint8_t *)st.buf(7, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    tc->fortress = tf;                                    // 00449120 [EBX+0x3f0]

    float camY = proj_real(st, -10.0f, 30.0f);            // g_DefaultWeatherCamY_589a84
    memcpy((void *)(uintptr_t)0x00589a84, &camY, 4);
    uint8_t *cam = (uint8_t *)st.buf(5, 0x100);           // camera controller (cue 0xd0)
    st.fill(cam, 0x100);
    *(uint32_t *)cam = (st.range(0, 2) == 0) ? (uint32_t)(uintptr_t)fort : 0u;
    g_pCameraController_5bde80 = (CCameraController *)cam;

    self->fortress = fort;
    tc->fortress = tf;
    self->pNetParams = 0;
    self->isAuthority = 1;                                // 00448efb
    self->def = (CComponentDef *)def;   // 00449204 -> ConsumeWeaponShotEnergyAndReload
                                      // derefs def+0x1b4 at 0044435b/0044436f
    self->obj_144 = 0;                // ... and 004443bd CALL 0x00482290 otherwise
    self->curSlot = (int32_t)st.range(0, 7);
    self->slotData = (BehaviorWord *)self->slotBlock[self->curSlot];
    BehaviorWord *d = self->slotData;
    d[1].f = proj_real(st, 0.01f, 2.0f);
    d[2].f = proj_real(st, 0.01f, 2.0f);                  // fail-chain FDIV divisor
    d[3].i = (int32_t)st.rand();                          // spawn arg4
    d[4].i = (int32_t)st.range(0, 15);                    // animChannel index (+0xdc[16])
    d[6].i = (int32_t)st.range(0, 4);                     // step counter (004491c3 DEC)
    d[7].u = (st.range(0, 1) ? st.rand() | 1u : 0u);      // tail selector 004493d0
    d[8].f = proj_real(st, -1.5f, 1.5f);
    d[5].i = (int32_t)st.range(0, 4);

    bool stopArm = (st.range(0, 3) == 0);                 // AX = 0 -> the stop path
    self->stepCounter = (uint16_t)(stopArm ? 0 : (int32_t)st.range(0, 1));
    self->abilityDrain = proj_real(st, 1.0f, 5.0f);
    self->energy = stopArm ? proj_real(st, -2.0f, 0.9f)
                           : proj_real(st, 1.0f, 8.0f);
    bool spawnArm = (!stopArm && d[6].i <= 1);            // d[6]-- reaches <= 0
    if (spawnArm) d[6].i = 1;
    int ttype = spawnArm ? (int32_t)st.range(1, 3) : (int32_t)st.range(0, 5);
    self->target.type = ttype;                            // +0x410
    self->target.obj = (ttype == 1) ? (void *)tc : (void *)tf;   // +0x414
    self->target.pos.x = proj_real(st, -20.0f, 20.0f);    // +0x418
    self->target.pos.y = proj_real(st, -10.0f, 20.0f);    // +0x41c
    self->target.pos.z = proj_real(st, -20.0f, 20.0f);    // +0x420
    self->localPos.x = proj_real(st, -8.0f, 8.0f);
    self->localPos.z = proj_real(st, -8.0f, 8.0f);
    fort->heading = proj_real(st, -3.2f, 3.2f);
    fort->posX = proj_real(st, -30.0f, 30.0f);
    fort->posY = proj_real(st, -10.0f, 20.0f);            // +0x294 (chainY = posY + 4.0f)
    fort->posZ = proj_real(st, -30.0f, 30.0f);
    tf->heading = proj_real(st, -3.2f, 3.2f);             // type-1/2 target chains
    tf->posX = proj_real(st, -30.0f, 30.0f);
    tf->posY = proj_real(st, 1.0f, 9.0f);                 // tgt[1]: pos.y > 0 keeps the
                                                          // spawn's ground arm off (0x00449be0)
    tf->posZ = proj_real(st, -30.0f, 30.0f);
    tc->localPos.x = proj_real(st, -8.0f, 8.0f);          // type-1 FMUL [EBX]/[EBX+8]
    tc->localPos.z = proj_real(st, -8.0f, 8.0f);
    for (int i = 0; i < 0x10; i++)                        // finite channels (no NaN feeds the
        self->animChannel[i] = proj_real(st, -3.0f, 3.0f); // tail compare chains)
    g_TickInFrame = (st.range(0, 1) == 0) ? 0 : 1;
    if (spawnArm) {                                       // the callee fixture of 0x00449be0
        ProjArchetype *ta = PROJ_ARCHETYPES + 109;        // PUSH 0x005b0edc (0x426c / 0x9c)
        ProjModelData *mdl = (ProjModelData *)st.buf(6, 0x20);
        st.fill((uint8_t *)mdl, 0x20);
        mdl->frames = proj_real(st, -8.0f, 8.0f);
        st_seed_crt_rand(st);
        st_pin_archetype(st, ta, mdl);
        ta->flags &= ~0xF0000u;
        ta->payload = 0;
        ta->collisionMask = (st.rand() & ~1u);
        ta->terrCheckMs = 0; ta->fortCheckMs = 0; ta->mineCheckMs = 0;
        *(uint32_t *)((uint8_t *)fort + 0x4700) = (uint32_t)st.range(1, 9);
        RE_GLOBAL(uint32_t, 0x00574644) = 0;
    }

    st.call<TickConsumer_t>(self);
    st.ret(self->animChannel[d[4].i]);                    // 00448f41 / 00449357 / 004493a4
    st.ret(d[6].i);                                       // 004491c3 DEC / 004491f6 / 004493c4
    st.ret(d[7].u);                                       // 004493d0 zero arm
    st.ret(d[8].u);                                       // 00449347 clamp / 004493b0 zero
    st.ret(self->stepCounter);                            // 00448f2f MOV word
    st.ret(self->stateFlags);                             // 00448f54 / 004493bc OR 1
    st.ret(self->behaviorTick[self->curSlot]);            // 00448f5d / 004493c8 disarm
}

// 0x00446c10 Comp_TickBehavior_Oscillate (body map + asm sites component.cpp:6649-6780,
// asm read THIS session for 00446c10-00446d94: the two StepAnimChannel calls, the muzzle
// pair, the S2 round-trip slot and the authority gate CMP [ESI+0x624] / JZ 0x00446e6e at
// 00446d26-2e; 912 B, thiscall ECX, SUB ESP,0x40 + 4 pushes, plain RET): the
// oscillating-turret tick. isAuthority pinned 1: the non-authority arm gets v and the
// scratch float from Net_GetParam(self, curSlot, &v, &c34) (0x00446e80), which bails with
// pNetParams = 0 and leaves BOTH frame slots unwritten in the original (the TwoParam /
// Shield reason), so that path cannot be compared.
// Authority flow: ConsumeWeaponShotEnergyAndReload 0x00444340 (00446c23);
// `if (!(energy >= 0.0f)) energy = 0` (00446c28 FCOMP 0x0053bf74 + TEST AH,1);
// StepAnimChannel(self,&anim[3],3,0.0f,d[4].f,&d[5],1) 00446c62 and
// StepAnimChannel(self,&anim[4],4,0.0f,d[6].f,&d[7],1) 00446c84 (the &d[k] cells are the
// slotData dwords themselves); animChannel[2] = d[2].f * d[0].f (FSTP +0xe4 00446c9d);
// animChannel[4] = 1.0f raw (00446caf); A = float(0x0053bf58 * 5.5f) into the E-0x38 slot
// (volatile in the body); GetMuzzleWorldPosition(self,1,&m1) 00446cb9 and (self,2,&m2)
// 00446cc7, then m2[1] = g_DefaultWeatherCamY_589a84 (00446cf0);
// S2 = float(sqrtl(dx*dx+dz*dz) + A_slot) into the re-read E-0x3c slot;
// val = GetEffectiveMaxRange() * def+0xe0; the divide arm (00446d1c FDIV / 00446d20 FSTP
// anim[4]) runs when NOT (val >= S2) ordered.
// Authority block 00446d34-00446e01: the cos chain (FastMath_Cos 0x004ada30 four times)
// into chainX/chainZ, fort->posY raw into the slot the cue takes, SoundSetChannelPos(mgr,
// 0x66, ...) when g_TickInFrame == 0 (00446dd4), v = raw animChannel[4], then
// Comp_SpawnAttachedEffect(self, (int)&m1, m2 as pos, PROJ_ARCHETYPES[103]
// (0x005b0b34 - 0x005acc70 = 0x3ec4 = 103 * 0x9c), d[9].u, outPos) at 00446e27. The
// success block (00446e30-68) rebuilds v from the spawn output (one rounded ex factor,
// both ez factors unrounded, / S2 slot); the spawn's Proj_Destroy faults the same way on
// both sides (see the 0x00449be0 test), so the fault parity plus everything up to it is the
// differential there. Common tail 00446e88: anim[5] = anim[4] = v; d[0].f -= -1.0f
// (00446ea0); CLEAR arm (anim[4] = anim[3] = anim[5] = 0, behaviorTick[curSlot] = 0,
// stateFlags |= 1) when d[0].f >= d[1].f ordered OR FpuEq(energy, 0.0f);
// Net_SetParam(self, curSlot, (double)v) bails.
RE_SELFTEST(0x00446c10, "Comp_TickBehavior_Oscillate", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x7800);
    st.fill((uint8_t *)fort, 0x7800);
    CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill((uint8_t *)def, sizeof(CComponentDef));
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    ProjModelData *mdl = (ProjModelData *)st.buf(4, 0x20);
    st.fill((uint8_t *)mdl, 0x20);
    mdl->frames = proj_real(st, -8.0f, 8.0f);

    float camY = proj_real(st, 1.0f, 9.0f);       // m2[1] 00446cf0; > 0 keeps the spawn's
                                                  // ground arm off (the 0x00449be0 recipe)
    memcpy((void *)(uintptr_t)0x00589a84, &camY, 4);

    self->fortress = fort;
    self->ownerFortress = fort;
    self->def = def;
    self->pNetParams = 0;
    self->isAuthority = 1;                        // 00446c23 / 00446d26
    *(uint8_t *)((uint8_t *)self + 0x3f9) = (uint8_t)st.range(0, 0xff);
    *(uint32_t *)((uint8_t *)self + 0x48 + 0x90) = 0;   // muzzle asset arm (locators 1, 2)
    self->obj_144 = 0;   // 00446c23 ConsumeWeaponShotEnergyAndReload: obj_144 != 0 makes
                       // 004443bd CALL 0x00482290 walk a node chain (+0x10, byte +0x1a);
                       // st.fill garbage faults there in ~99% of cases (the WEAK report).
                       // The UI branch belongs to the 0x00444340 test.

    self->localPos.x = comp_coord(st);
    self->localPos.y = comp_coord(st);
    self->localPos.z = comp_coord(st);
    self->placementAngle = (st.range(0, 7) == 0) ? health_variant(st) : comp_coord(st);
    fort->heading = (st.range(0, 7) == 0) ? health_variant(st) : comp_coord(st);
    *(float *)((uint8_t *)fort + 0x1fc) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x200) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x204) = comp_coord(st);
    *(float *)((uint8_t *)fort + 0x294) = comp_coord(st);
    def->projType228 = (int8_t)((int32_t)st.range(0, 8) - 4);
    def->angleOffset = comp_coord(st);
    *(float *)((uint8_t *)def + 0xe0) = proj_real(st, 0.2f, 3.0f);   // rangeScale_e0 (00446d0b)

    self->curSlot = (int32_t)st.range(0, 7);
    self->slotData = (BehaviorWord *)self->slotBlock[self->curSlot];
    BehaviorWord *d = self->slotData;
    d[0].f = proj_real(st, -3.0f, 3.0f);          // tail += 1.0 and the >= d[1] clear gate
    d[1].f = proj_real(st, -2.0f, 4.0f);
    if (st.range(0, 3) == 0) d[1].f = d[0].f + 1.0f;      // the ordered-equal edge
    d[2].f = proj_real(st, -3.0f, 3.0f);          // animChannel[2] product
    d[4].f = proj_real(st, -2.0f, 2.0f);          // stepper velocities
    d[6].f = proj_real(st, -2.0f, 2.0f);
    d[5].u = st.rand();
    d[7].u = st.rand();
    d[9].u = st.rand();                           // spawn arg4
    self->energy = (st.range(0, 3) == 0) ? 0.0f : proj_real(st, -2.0f, 4.0f);
    for (int i = 0; i < 0x10; i++)
        self->animChannel[i] = proj_real(st, -2.0f, 3.0f);
    g_TickInFrame = (st.range(0, 1) == 0) ? 0 : 1;        // cue 0x66 gate (00446dd4)

    st_seed_crt_rand(st);
    g_GameStats_5bc4a8 = 0;
    ProjArchetype *ta = PROJ_ARCHETYPES + 103;    // the PUSH 0x005b0b34 row
    st_pin_archetype(st, ta, mdl);
    ta->flags &= ~0xF0000u;
    ta->payload = 0;
    ta->collisionMask = (st.range(0, 2) == 0) ? (st.rand() | 1u) : (st.rand() & ~1u);
    ta->terrCheckMs = 0; ta->fortCheckMs = 0; ta->mineCheckMs = 0;
    bool gate = (st.range(0, 7) == 0);            // the 00449c9a inactive-fortress arm
    *(uint32_t *)((uint8_t *)fort + 0x4700) = gate ? 0u : (uint32_t)st.range(1, 9);
    RE_GLOBAL(uint32_t, 0x00574644) = gate ? 0x77777777u : 0u;

    st.call<TickConsumer_t>(self);
    st.ret(self->animChannel[2]);                 // 00446c9d product
    st.ret(self->animChannel[3]);                 // 00446c62 stepper / clear arm
    st.ret(self->animChannel[4]);                 // 1.0f / divide / v
    st.ret(self->animChannel[5]);                 // 00446e88 v copy / clear arm
    st.ret(self->energy);                         // 00446c3b reset
    st.ret(d[0].u);                               // 00446ea0 += 1.0
    st.ret(self->stateFlags);                     // clear arm OR 1
    st.ret(self->behaviorTick[self->curSlot]);    // clear arm disarm
}

// 140z-V5b (session 542): 0x0044d410 Comp_TickBehavior_Type14. Asm read THIS session
// (decomp/strat_all.asm 99606..99760 = 0044d410..0044d647) plus the stage-2 table read
// through the mirror's sites; the Q133/Q105 blocker ("no differential can match the cue
// slots") is only true for stage-2 paths that SKIPPED stage-1 case 5, and the state is a
// persisted slotData dword, so this row IS armable:
//   stage 1 switches on dword [slotData+0x10]: 0044d41f MOV ECX,[ESI+0x1d4];
//     0044d425 MOV EAX,[ECX+0x10]; 0044d428 CMP EAX,5 + JA 0x0044d63e (default);
//     0044d430 JMP [EAX*4+0x44d9d8]. Pinning that dword to 5 jumps straight into caseD_5
//     (0044d521) - the arm that WRITES the three frame slots.
//   frame map with ESP = E-0x20 in the body (SUB ESP,0x14 + PUSH EBX/ESI/EDI), FastMath_Cos
//     0x004ada30 popping its argument with RET 4 and ApplyRadialTerrainEffect with RET 0xc,
//     recounted at every site THIS session: 0044d52d PUSH ECX (E-0x24) then 0044d544
//     MOV [ESP+0x1c],EAX = E-0x08 from [EBX+0x294] (fortress posY); 0044d591 PUSH ECX
//     (E-0x24) then 0044d592 FSTP [ESP+0x18] = E-0x0c (world X); 0044d5fd/5fe/608 push the
//     three radial arguments (E-0x24/-0x28/-0x2c) and 0044d609 FSTP [ESP+0x28] = E-0x04
//     (world Z). The cos saves are E-0x10 (0044d556/0044d5a4, re-loaded at 0044d560/0044d5c9)
//     and the argument slots; energy: 0044d5c3 FSUB [EAX+0x138] -> 0044d5db FSTP [ESI+0x558].
//   stage 2 switches on dword [slotData+0x14] (0044d63e-50, CMP 6 / JA 0x0044d9ce) and its
//     cases 1 (first branch), 4, 5, 6 call SoundSetChannelPos 0x005223c0 with cue 0x6d and
//     the three slots - all behind the g_TickInFrame test (0044d693-99, 0044d805-0b,
//     0044d8b6-bc, 0044d92f-35), so the cue is armed ONLY in the case-5 arm and stays off
//     elsewhere (no frame residue enters the comparison on the other arms).
//   the case-5 tail: 0044d610 CALL 0x0044ebb0, then 0044d615-26 FCOMP [0x0053c000] /
//     TEST AH,0x41 / JZ stage2 (strictly greater, ordered), otherwise LAB_0044d628
//     ([+0x10] = 0, [+0x14] = 1) and stage 2.
// Fixtures: g_005b74c8 (the terrain-feature owner 0x0044ea40 / 0x0044ebb0 walk) pinned 0 ->
//   0x0044ea40 returns 1e6 (sqrt of its 1e12 seed) and 0x0044ebb0 does nothing (both are
//   covered by their own tests); the cue callee uses st_pin_sound_gate; self+0xd8 (model)
//   is a st.buf because stage-2 cases 1/4/5/6 pass ModelScale(self), which reads [model+0x0a]
//   with no guard. No heap and no Crt_Rand anywhere on these paths.
RE_SELFTEST(0x0044d410, "Comp_TickBehavior_Type14", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x7800);
    st.fill((uint8_t *)fort, 0x7800);
    CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill((uint8_t *)def, sizeof(CComponentDef));
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0x1000);
    st_pin_sound_gate(st, sndMgr);
    uint8_t *model = (uint8_t *)st.buf(4, 0x40);
    st.fill(model, 0x40);
    self->model = model;                              // +0xd8 (ModelScale, no guard)
    *(float *)(model + 0x0a) = proj_real(st, 0.2f, 2.0f);   // finite scale, never NaN

    self->fortress = fort;                            // +0x3f0 (0044d527)
    self->def = def;                                  // +0x54c (0044d46b)
    RE_GLOBAL(uint32_t, 0x005b74c8) = 0;              // feature list: no walk in either callee
    fort->heading = proj_real(st, -3.2f, 3.2f);       // +0x20c (0044d534/550/573/59e)
    *(float *)((uint8_t *)fort + 0x1fc) = proj_real(st, -30.0f, 30.0f);  // 0044d587 (world X)
    *(float *)((uint8_t *)fort + 0x200) = proj_real(st, -30.0f, 30.0f);  // 0044d5cf (world Z)
    *(float *)((uint8_t *)fort + 0x294) = proj_real(st, -10.0f, 20.0f);  // 0044d53e -> E-0x08
    self->localPos.x = proj_real(st, -8.0f, 8.0f);    // [ESI] (0044d566/5d7)
    self->localPos.z = proj_real(st, -8.0f, 8.0f);    // [ESI+8] (0044d570/5b6)
    *(float *)((uint8_t *)def + 0x130) = (st.range(0, 2) == 0)
        ? 1e9f : proj_real(st, 0.0f, 500000.0f);      // the stage-1 case 1/3 gates (0044d471/4bd)
    *(float *)((uint8_t *)def + 0x134) = proj_real(st, 0.5f, 30.0f);    // 0044d4d8 / 0044d5e1
    *(float *)((uint8_t *)def + 0x138) = proj_real(st, 0.0f, 5.0f);     // 0044d5c3 energy -=
    *(float *)((uint8_t *)def + 0x13c) = proj_real(st, 0.1f, 4.0f);     // 0044d5e7 raw PUSH EDX

    self->curSlot = (int32_t)st.range(0, 7);
    self->slotData = (BehaviorWord *)self->slotBlock[self->curSlot];
    BehaviorWord *d = self->slotData;
    for (int i = 0; i < 4; i++)                       // the stage-2 velocity cells d[0..3]
        d[i].f = proj_real(st, -2.0f, 2.0f);
    int s1 = (int)st.range(0, 6);                     // 0..5 = the real stage-1 states,
    d[4].i = (s1 == 6) ? (int32_t)st.range(7, 9) : s1; // 6 = the JA-default arm (0044d42a)
    d[5].i = (int32_t)st.range(0, 7);                 // stage 2: 0..6 plus its own default
    self->energy = proj_real(st, -1.0f, 6.0f);        // 0044d437 gate, 0044d5db -=, 0044d615
    self->unk554 = proj_real(st, -1.0f, 3.0f);        // 0044d43d FCOMP operand
    for (int i = 0; i < 0x10; i++)
        self->animChannel[i] = proj_real(st, -1.0f, 2.0f);
    if (d[5].i == 2 || d[5].i == 4)
        self->animChannel[1] = (st.range(0, 1) == 0) ? 1.0f : proj_real(st, -2.0f, 2.0f);
    // cue 0x6d reads E-0x0c/E-0x08/E-0x04: armed only when THIS call ran stage-1 case 5,
    // which is their only writer; every other stage-1 state keeps g_TickInFrame != 0.
    g_TickInFrame = (d[4].i == 5 && st.range(0, 2) != 0) ? 0 : 1;

    st.call<TickConsumer_t>(self);
    st.ret(d[4].i);                                   // 0044d45d/48d/4ad/4f6/511, reset 0044d62e
    st.ret(d[5].i);                                   // 0044d637 / 0044d783 / 0044d7d4 / 0044d8a8
    st.ret(self->energy);                             // 0044d5db
    st.ret(self->animChannel[1]);                     // 0044d6e3/7e2/835/8e1/95a
    st.ret(self->animChannel[2]);                     // 0044d6e3.. / steppers
    st.ret(self->animChannel[3]);                     // 0044d443 raw 0 and the steppers
    st.ret(self->animChannel[4]);                     // 0044d71b/891/923/9c9 stepper
}

// 0x0044ad10 Comp_TickBehavior_TwoChannel (asm sites read THIS session through the A991m
// re-reads quoted in component.cpp:6989-7046 and 7130-7219; 3072 B, 0x0044ad10..0x0044b0f0
// RET plus the non-authority RETs at 0x0044b155/0x0044b18c, thiscall ECX, SUB ESP,0x18 +
// 4 pushes; no spawn, no heap and no sound cue anywhere in it): the two-channel turret
// tracker. Non-authority (0044b0f1) takes lim from Net_GetParam(self, curSlot, &lim) and is
// left unarmed (that callee bails with pNetParams = 0 and lim stays frame residue - the
// TwoParam/Shield reason). Authority:
//   lim = (def->energyGate1b4 > 0.0f ordered) ? shotEnergy : unk554 (0044ad2d);
//   stepCounter(+0x524 word): AX = 1 if non-zero else (energy >= abilityDrain) ordered,
//   stored back (0044ad56-81); d[2].i == 20 && AX -> EvaluateSensorInput(self,20) with the
//   80-bit C3 test (0044ad97-0044ada4). Then four gate breaks to the Net_SetParam tail:
//   !(energy >= lim), !(unk590 >= unk58c), !(stateFlags & 1), stepCounter == 0.
//   Camera pair 0044adf8: camFort = *[0x005bde80], rayHit = camFort ? camFort->+0x138 : 0.
//   def byte +0x228 != 0 -> UpdateWeaponTargetingAndFire 0x00441290 -> tail; else the
//   rayHit && (stateFlags & 8) && fortress == camFort && ownerFortress == camFort arm of the
//   same call; then fort->flags(+0x14) bit 0x800000 -> tail.
//   maxR = float(GetEffectiveMaxRange() * def->rangeScale_e0); the scan-skip test compares
//   the 80-bit (fort->field1d4c as raw float bits - g_0053c008) with maxR UNROUNDED and
//   skips only when that is ordered greater (0044ae73-88, TEST AH,0x41/JZ).
//   The Oscillate-shaped cos chain gives chainX/chainZ; walk A over
//   fort->primaryFortress(+0x1c38, count +0x1d38) with the include rule
//   (fort->flags2e0 & 0x80000) || !(t->flags2e0 & 1) || (t->flags2e0 & 2), the u factor pair
//   rounded once by the 0044af76 FST, hit when NOT (hyp - t->radius > maxR) ordered ->
//   fire = 1 and the walk ends. Walk B (only when def byte +0x224 != 0) over
//   apTargetFortList2_1c78(+0x1d3c) keeps the 80-bit hyp (its FST only fills a scratch slot)
//   and CLEARS fire when def->losDistFactor20c(raw bits) * maxR >= hyp - radius ORDERED.
//   Fire tail: Fort_RaiseAlertTimerByIndex(fort, 4) 0x0043cbb0, curSlot := 7 with
//   slotData := self+0x398, the fire table [0x00546a88][def->fireFnIndex](self,
//   def->fireFnArg, def->fireData214, 0) (0044b0c3), then curSlot is RESTORED (0044b0ca).
//   That table was dumped THIS session: entry 0 is NULL (that is the 00000000 call fault the
//   0x0044c770 test shows), entry 1 = 0x00445a20 and entry 2 = 0x00445ce0, both differential-
//   tested FireHandlers -> fireFnIndex is pinned to 1..2 here.
RE_SELFTEST(0x0044ad10, "Comp_TickBehavior_TwoChannel", 300)
{
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(1, 0x1d74);
    st.fill((uint8_t *)fort, 0x1d74);
    CFortress *tgt = (CFortress *)st.buf(2, 0x1d74);
    st.fill((uint8_t *)tgt, 0x1d74);
    uint8_t *def = (uint8_t *)st.buf(3, sizeof(CComponentDef));
    st.fill(def, sizeof(CComponentDef));
    uint8_t *cam = (uint8_t *)st.buf(4, 0x200);
    st.fill(cam, 0x200);

    self->def = (CComponentDef *)def;
    self->fortress = fort;
    self->ownerFortress = fort;
    self->pNetParams = 0;
    self->isAuthority = 1;
    self->curSlot = (int32_t)st.range(0, 6);          // 7 is the re-arm slot
    self->slotData = (BehaviorWord *)self->slotBlock[self->curSlot];
    self->slotData[2].i = (int32_t)st.range(0, 9);    // != 20: the sensor block stays with
                                                      // the 0x0044dee0 test
    // gates: mostly pass so the scan runs, sometimes fail for the break-to-tail arms
    bool passGates = (st.range(0, 4) != 0);
    float gate = proj_real(st, 0.5f, 3.0f);
    *(float *)(def + 0x1b4) = (st.range(0, 1) ? gate : -gate);   // energyGate1b4 picks the lim
    self->shotEnergy = gate;
    self->unk554 = gate;
    self->energy = passGates ? gate : (float)(gate - 1.0);
    self->unk590 = passGates ? 2.0f : 0.0f;
    self->unk58c = passGates ? 1.0f : 3.0f;
    self->stateFlags = (uint32_t)((passGates ? 1u : 0u) | (st.rand() & 0xf0u));
    self->stepCounter = (uint16_t)(passGates ? (int32_t)st.range(0, 1) : 0);
    self->abilityDrain = proj_real(st, 0.0f, 1.0f);

    *(uint32_t *)cam = (st.range(0, 2) == 0) ? (uint32_t)(uintptr_t)fort : 0u;  // +0 targetFortress
    g_pCameraController_5bde80 = (CCameraController *)cam;
    fort->rayHitValid138 = (uint32_t)(st.range(0, 2) ? 0u : 1u);
    *(uint8_t *)(def + 0x228) = (uint8_t)((st.range(0, 5) == 0) ? 1 : 0); // targeting-call arm
    fort->flags = (uint32_t)(st.rand() & ~0x800000u); // the 0044ae45 break stays rare
    *(uint32_t *)((uint8_t *)fort + 0x1d4c) =         // field1d4c raw bits
        (st.range(0, 3) == 0) ? (uint32_t)0x43c00000u : (uint32_t)0x41200000u;
    *(float *)(def + 0xe0) = proj_real(st, 0.2f, 3.0f);      // rangeScale_e0
    *(float *)(def + 0x20c) = proj_real(st, 0.1f, 2.0f);     // losDistFactor20c (raw bits)
    def[0x226] = (uint8_t)st.range(1, 2);                    // fireFnIndex: table rows 1/2
    def[0x224] = (uint8_t)(st.range(0, 1) ? (int32_t)st.range(1, 200) : 0);  // walk B flag
    *(int32_t *)(def + 0x214) = (int32_t)st.range(0, 4);     // fireData214[0]

    fort->heading = proj_real(st, -3.2f, 3.2f);
    fort->posX = proj_real(st, -30.0f, 30.0f);
    fort->posZ = proj_real(st, -30.0f, 30.0f);
    self->localPos.x = proj_real(st, -8.0f, 8.0f);
    self->localPos.z = proj_real(st, -8.0f, 8.0f);
    fort->flags2e0 = (uint32_t)((st.range(0, 1) ? 0x80000u : 0u) | ((uint32_t)st.rand() & 0xffffu));
    tgt->flags2e0 = (uint32_t)st.range(0, 3);
    tgt->posX = proj_real(st, -25.0f, 25.0f);
    tgt->posZ = proj_real(st, -25.0f, 25.0f);
    tgt->radius = proj_real(st, 0.5f, 8.0f);

    int n = (int)st.range(0, 3);
    *(int32_t *)((uint8_t *)fort + 0x1d38) = n;
    for (int i = 0; i < n; ++i)
        *(CFortress **)((uint8_t *)fort + 0x1c38 + i * 4) = (st.range(0, 2) == 0) ? NULL : tgt;
    int n2 = (int)st.range(0, 3);
    *(int32_t *)((uint8_t *)fort + 0x1d3c) = n2;
    for (int i = 0; i < n2; ++i)
        *(void **)((uint8_t *)fort + 0x1c78 + i * 4) = (st.range(0, 2) == 0) ? NULL : (void *)tgt;

    st.call<TickConsumer_t>(self);
    st.ret(self->stepCounter);                        // 0044ad81 store (and the sensor zero)
    st.ret(self->stateFlags);                         // gate read / other arms keep it
    st.ret(self->curSlot);                            // 0044b099 = 7 then 0044b0ca restore
    st.ret(self->behaviorTick[7]);                    // the fire handler's slot-7 re-arm
    st.ret(fort->flags2e0);                         // unchanged: the alert
                                      // array (Fort_RaiseAlertTimerByIndex
                                      // 0x0043cbb0) lives in this buffer
}
