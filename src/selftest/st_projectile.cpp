// Differential self-tests for the projectile code (src/game/projectile.cpp). See src/core/selftest.h.
// T7 chunk 1 (session 217).
// I80 final chunk (session 401):
// RE_SELFTEST_SKIP(0x00467620): physics sim step - every interesting arm walks the live
//   fortress list (0x00574c80), the active/free projectile lists (0x005acc40/0x005acc50) and
//   calls the ORIGINAL Player_ArePlayersEnemies 0x0043caf0; types 1/6 spawn sub-munitions into
//   the pool (0x00467380/0x0046e8f0, heap + net register). Whole body read IN FULL vs the asm
//   (decomp/strat_all.asm lines 133897..135432) and Ghidra C this session instead.
// I81 chunk 1 (session 402):
// RE_SELFTEST_SKIP(0x0046a2f0): fires a real weapon: Proj_SpawnFromComponent 0x004671d0 links
//   the projectile into the live active/free lists (0x005acc40/0x005acc50) and the ORIGINAL
//   un-rebuilt callees 0x00442930/0x00440c00/0x00469e20 walk live fortress motion and the
//   component's fortress. Whole body read IN FULL vs decomp/strat_all.asm lines
//   137147..137800 this session instead.
// I81 chunks 2+3 (session 403):
// RE_SELFTEST_SKIP(0x0046ac50): radial debris spawn: Crt_Rand (0x005283a0) hangs the selftest
//   process (same reason as 0x0046e8f0 above), and Proj_SpawnFromFortress links into the live
//   active/free lists; model load touches the live PROJ_MODEL_DESCS table. Whole body read IN
//   FULL vs decomp/strat_all.asm 0046ac50..0046ae33 this session instead.
// RE_SELFTEST_SKIP(0x0046d1d0): walks the live fortress list (0x00574c80), its hex grids and
//   the un-rebuilt damage/harvest/net callees 0x0049ccb0/0x0049ca70/0x0043c9a0/0x00402d60.
//   Whole body (1484 B) read IN FULL vs decomp/strat_all.asm 0046d1d0..0046d799 and its x87
//   stack symbolically traced (scratch/probe.py) this session instead.
#include "../core/selftest.h"
#include "../game/projectile.h"
#include "../game/shared_structs.h" // H2 (session 186): SBeamSlot - one definition there
#include "../data/globals.h"

typedef void(__attribute__((thiscall)) *OnFortDestroyed_t)(CProjectile *, CFortress *);
// 0x00466670 RET 4: ownerFort(+0x110)/sourceFort(+0x114) = 0 when == f; the ORIGINAL callees
// Target_OnFortGone 0x00444230 run on target(+0x11c)/source(+0x130): when type == 2 and
// obj == f, type := 3 and the stored pos is taken fortress-local -> world (f heading +0x20c,
// posX +0x1fc, posY +0x294, posZ +0x200 via FastMath_Cos). Then when parentMatrix(+0x050)
// == f->matrix(+0x02c): pos/prevPos/terrCheckPos/fortCheckPos local->world, parentMatrix = 0.
// Junk pointers are only compared, never dereferenced (obj is only deref'd when == f).
RE_SELFTEST(0x00466670, "Proj_OnFortressDestroyed", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    st.fill(self, sizeof(CProjectile));
    CFortress *f = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    // f->heading stays the random dword from st.fill: real yaws, 1e30, Inf, NaN, denormals
    // AND the (2^31,2^63) __ftol window that caught the FastMath_Cos int-cast bug.
    self->ownerFort = st.range(0, 1) ? f : (CFortress *)(uintptr_t)st.rand();
    self->sourceFort = st.range(0, 1) ? f : (CFortress *)(uintptr_t)st.rand();
    self->target.type = (int32_t)st.range(0, 3);
    self->target.obj = st.range(0, 3) == 0 ? (void *)f : (void *)(uintptr_t)st.rand();
    self->source.type = (int32_t)st.range(0, 3);
    self->source.obj = st.range(0, 3) == 0 ? (void *)f : (void *)(uintptr_t)st.rand();
    self->parentMatrix = st.range(0, 1) ? f->matrix : (float *)(uintptr_t)st.rand();
    st.call<OnFortDestroyed_t>(self, f);
}

typedef void(__attribute__((thiscall)) *LinkActive_t)(CProjectile *);
// 0x00467020 thiscall, RET: node fields +0 prev, +4 next, +8 list anchor. Unlink self first
// (00467020-00467034: if next != 0 -> next->prev = prev; if prev != 0 -> prev->next = next),
// then push at the head (00467037-0046704c: EAX=[self+8] is ALWAYS deref'd at 0046703a:
// self->prev = *anchor; *anchor = self; self->next = anchor (00467040-43);
// if ([self] != 0) [self->prev + 4] = self). All pointers kept inside test buffers: prev/next/
// anchor-head drawn from {NULL, self, anchor, nA, nB}; writes only ever hit +0/+4 of those.
RE_SELFTEST(0x00467020, "Proj_LinkActive", 400)
{
    uint8_t *self   = (uint8_t *)st.buf(0, 0x0C);
    uint8_t *anchor = (uint8_t *)st.buf(1, 0x10);
    uint8_t *nA     = (uint8_t *)st.buf(2, 0x10);
    uint8_t *nB     = (uint8_t *)st.buf(3, 0x10);
    st.fill(self, 0x0C); st.fill(anchor, 0x10); st.fill(nA, 0x10); st.fill(nB, 0x10);
    void *pool[4] = { self, anchor, nA, nB };
    *(void **)(self + 0x0) = st.range(0, 1) ? pool[st.range(0, 3)] : (void *)0;
    *(void **)(self + 0x4) = st.range(0, 1) ? pool[st.range(0, 3)] : (void *)0;
    *(void **)(self + 0x8) = anchor;                                     // 0046703a derefs this
    *(void **)(anchor + 0x0) = st.range(0, 1) ? pool[st.range(0, 3)] : (void *)0;
    *(void **)(anchor + 0x4) = 0;
    st.call<LinkActive_t>((CProjectile *)self);
}

// float helper: half clean values in [lo/4, hi/4], half raw random bits (NaN/Inf/denormal
// classes) - both sides draw the same sequence.
static float st_float_mix(re_st_ctx &st, int lo, int hi)
{
    if (st.range(0, 1))
        return (float)((int32_t)st.range(0, (uint32_t)(hi - lo)) + lo) / 4.0f;
    union { uint32_t u; float f; } bits;
    bits.u = st.rand();
    return bits.f;
}

typedef int(__attribute__((thiscall)) *AdvAnimChan_t)(CProjectile *, int, float, float, float *, uint32_t);
// 0x00469b10 thiscall(self; stack: arg1 chan -> ESI (00469b15), arg2, arg3, arg4 step* -> EDX
// (00469b10 MOV EDX,[ESP+0x10]), arg5 mode), RET 0x14.
// v = *step + self->anim[chan] (00469b1a-29, anim = 17 floats at +0xa4 -> chan kept 0..16;
// stored back at 00469b29; from 00469b3f on the code uses the FLOAT-rounded frame copy of v,
// which the rebuild must reproduce with an explicit round-trip - 80-bit excess precision
// broke the mode-2 cancellation, case 91 FAIL of the first run).
// MACHINE gate semantics, PROBE-PROVEN session 218 (PR3: step=+0, anim=5, mx=4, mode 0 ->
// return 0, nothing changed; PR4: step=+1, anim=5, mx=4, mode 0 -> anim:=mx, *step:=0, ret 1):
//  *step > 0: v >= arg3 -> upper switch table 0x00469c88 (mode>3 -> ret 0), else ret 0:
//    case0 00469b66 anim=arg3,*step=0,ret1; case1 00469b6f anim = v-(arg3-arg2),ret1;
//    case2 00469b8e anim = v-(model(+0xa0)->frames(+0xa)+*step), *step=-*step,ret1;
//    case3 shared 00469c5b bounce.
//  *step == 0 (PR3): ret 0, nothing touched.
//  *step < 0 or NaN: v < arg2 or NaN -> lower switch table 0x00469c98 (mode>3 -> ret 0):
//    case0 00469bf0 anim=arg2,*step=0,ret1; case1 00469c0d anim = v+(arg3-arg2),ret1;
//    case2 00469c2c *step=-*step; anim = model->frames + v + (-oldstep),ret1; case3 shared.
// NOTE: read LITERALLY, the TEST AH,0x41/JNZ at 00469b3d and TEST AH,1/JZ at 00469bc3 in the
// Ghidra dump imply the MIRROR structure (mx-arm only at step==+-0, positive step returns 0)
// - that reading made the rebuild fail PR3/PR4/PR1-style cases; the machine and 500 random
// cases agree with the Ghidra C model. Possible Ghidra mis-decode around 00469b30-00469bd6:
// LEAD for a future session (re-disassemble those bytes with objdump from original/strat.exe).
// (The rebuild at projectile.cpp:517 names arg2 animMin, arg3 animMax; the test draws them
// as plain floats, order not assumed.)
RE_SELFTEST(0x00469b10, "Proj_AdvanceAnimChannel", 500)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    st.fill(self, sizeof(CProjectile));
    ProjModelData *mdl = (ProjModelData *)st.buf(1, 0x20);
    st.fill(mdl, 0x20);
    float *step = (float *)st.buf(2, 4);
    st.fill(step, 4);
    self->model = mdl;                                   // 00469b8e/00469c39 deref
    int chan = (int)st.range(0, 16);                     // ECX+ESI*4+0xa4 in anim[17]
    self->anim[chan] = st_float_mix(st, -400, 400);
    // step classes: 0.0, small neg, small pos, raw bits -> reach both switches and both
    // no-trigger return-0 paths
    switch (st.range(0, 3)) {
    case 0: *step = 0.0f; break;
    case 1: *step = -(float)st.range(1, 40) / 4.0f; break;
    case 2: *step =  (float)st.range(1, 40) / 4.0f; break;
    default: { union { uint32_t u; float f; } b; b.u = st.rand(); *step = b.f; } break;
    }
    float arg2 = st_float_mix(st, -400, 400);
    float arg3 = st_float_mix(st, -400, 400);
    uint32_t mode = st.range(0, 5);                      // 0..3 switch, 4/5 -> default
    st.ret(st.call<AdvAnimChan_t>(self, chan, arg2, arg3, step, mode));
}

typedef void(__attribute__((thiscall)) *OnCompDestroyed_t)(CProjectile *, CFortressComponent *);
// 0x00466990 RET 4: the ORIGINAL callees Target_OnCompGone 0x004441f0 run on
// target(+0x11c)/source(+0x130): when type == 1 and obj == c, type := 2, pos := the three
// dwords at c+0x00 (the component's fortress-local position) and obj := the dword at
// c+0xfc (inside animChannel). Only compared, the stored obj value is never dereferenced.
RE_SELFTEST(0x00466990, "Proj_OnComponentDestroyed", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    st.fill(self, sizeof(CProjectile));
    CFortressComponent *c = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    st.fill(c, sizeof(CFortressComponent));
    self->target.type = (int32_t)st.range(0, 3);
    self->target.obj = st.range(0, 3) == 0 ? (void *)c : (void *)(uintptr_t)st.rand();
    self->source.type = (int32_t)st.range(0, 3);
    self->source.obj = st.range(0, 3) == 0 ? (void *)c : (void *)(uintptr_t)st.rand();
    st.call<OnCompDestroyed_t>(self, c);
}

typedef void(__attribute__((thiscall)) *StepAnim_t)(CProjectile *);
// 0x004699e0 thiscall, RET. ESI=self; ECX=self->arch(+0x144) DEREFERENCED at 004699e9
// (MOVSX [ECX+0x40] = animMode, signed); mode > 5 -> return (004699ed JA). Jump table
// 0x00469af4, chan arg = (int8)[arch+0x41] MOVSX (kept 0..16 for the anim[] index):
// case1 004699fd: AdvAnimChan(chan, animMin(+0x18c), animMax(+0x190), &animStep(+0x188), 1).
// case3 00469a22: if (animLoops(+0x198) != 0) same call mode 1; if ret != 0 DEC animLoops;
//   animLoops == 0 falls into case2 (JZ 00469a5f).
// case2 00469a5f: AdvAnimChan(chan, +0x18c, animEnd(+0x194), &+0x188, 0); if ret != 0
//   store 1 at pendingDestroy(+0x1c0) (00469a86).
// case4 00469a92: FLD vel.x/y/z (+0x154/158/15c); FCOMP dword kF_Zero(0x0053c42c); FNSTSW;
//   TEST AH,0x40 (C3 = EQUAL-or-NaN) / JZ 0x00469af2 return. Each component must be
//   0.0f, -0.0f or NaN to pass its gate; all three pass -> call like case1 with mode 1
//   (PUSH 1 at 00469acb, common tail 00469ad1..00469aed). (M145-17: the old comment read
//   the flag as "> 0 or NaN"; asm re-dump THIS session says equal-or-NaN.)
// case5 00469acf: same call with mode 0. case0/default 00469af2: return.
// AdvanceAnimChannel is called at the ORIGINAL 0x00469b10 on both sides (no hooks in
// selftest); this test therefore compares only the StepAnimation body itself.
RE_SELFTEST(0x004699e0, "Proj_StepAnimation", 500)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    st.fill(self, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    st.fill(arch, sizeof(ProjArchetype));
    self->arch = arch;                                   // 004699e9 derefs [ECX+0x40]
    arch->animMode = (int8_t)st.range(0, 6);             // covers all six arms
    arch->animChannel = (int8_t)st.range(0, 16);         // anim[17] bound (shared chan)
    self->animMin = st_float_mix(st, -400, 400);
    self->animMax = st_float_mix(st, -400, 400);
    self->animEnd = st_float_mix(st, -400, 400);
    self->animStep = st_float_mix(st, -400, 400);
    self->anim[st.range(0, 16)] = st_float_mix(st, -400, 400);
    self->animLoops = (int32_t)st.range(0, 3);
    // case4 gates (asm-proven above): ONLY 0.0f/-0.0f/NaN components pass. Arm every leg
    // through one uint32_t view of the field: 0-2 all pass -> CALL 0x00469b10 mode 1;
    // 3/4/5 exactly one component non-zero -> return at gate 1/2/3; else random mix.
    uint32_t *vbits = (uint32_t *)&self->vel;                    // +0x154/158/15c
    switch (st.range(0, 6)) {
    case 0: vbits[0] = 0x00000000u; vbits[1] = 0x00000000u; vbits[2] = 0x00000000u; break;
    case 1: vbits[0] = 0x7FC00000u; vbits[1] = 0x7FC00000u; vbits[2] = 0x7FC00000u; break;
    case 2: vbits[0] = 0x80000000u; vbits[1] = 0x7FC00000u; vbits[2] = 0x00000000u; break;
    case 3: vbits[0] = 0x40800000u; vbits[1] = 0x7FC00000u; vbits[2] = 0x7FC00000u; break;
    case 4: vbits[0] = 0x00000000u; vbits[1] = 0xC1200000u; vbits[2] = 0x7FC00000u; break;
    case 5: vbits[0] = 0x7FC00000u; vbits[1] = 0x80000000u; vbits[2] = 0x3F800000u; break;
    default: {
        for (int i = 0; i < 3; i++) {
            float f = st_float_mix(st, -100, 100);
            uint32_t b;
            memcpy(&b, &f, sizeof b);                            // bit copy, one view of vel
            vbits[i] = b;
        }
        break;
    }
    }
    st.call<StepAnim_t>(self);
}

typedef CFortress *(__attribute__((thiscall)) *FindFort_t)(CProjectile *);
// 0x004692e0 thiscall, RET, returns CFortress*. 004692e0 MOV EDX,[0x00574c80] (list head):
// NULL -> return 0 (004692ef). 004692f5 ESI=self->ownerFort(+0x110); its +0x2a0 (team) is
// DEREFERENCED unconditionally at 004692fb. Walk nodes through +0x000 (0046937b): skip when
// node->team == owner->team (00469301-07 JZ); else
// d2 = (posZ(self+0x174) - f->posZ[+0x200])^2 + (posX(self+0x16c) - f->posX[+0x1fc])^2
// - f->radius^2 (x87 00469309-49; note 0046932b FST + 00469337 FMUL m32: d2 uses the FLOAT-
// rounded copies dx',dz' times the unrounded register values - rebuilt dx*dx' + dz*dz').
// FCOM kF_Zero(0x0053c42c) 0046934d: d2 < 0 OR unordered -> d2 = 0 (0046935c). Keep node
// when best==0 or d2 < best (00469362-77; FCOM
// unordered TEST AH,1 also updates; bestD FSTPed as FLOAT to [ESP+0x10], re-read at the tail).
// Tail 00469381: best==0 -> return 0; else FCOMPP-style gate (0046938b-004693a1, r*r from
// 00469394): machine returns 0 iff best2 > rad*rad - PROBE-PROVEN (session 218): best2 =
// 100.0: rad 0 or 9 -> NULL, rad 100 -> fort. The textbook flag reading of TEST AH,0x41 +
// JZ implies "NULL only on EXACT equality" and contradicts the probes: LEAD for objdump.
// arch is deref'd only when best != 0: still point it at a valid ProjArchetype buffer.
RE_SELFTEST(0x004692e0, "Proj_FindNearestEnemyFortress", 300)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    st.fill(self, sizeof(CProjectile));
    CFortress *forts = (CFortress *)st.buf(1, 4 * sizeof(CFortress));
    st.fill(forts, 4 * sizeof(CFortress));
    CFortress *owner = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(owner, sizeof(CFortress));
    ProjArchetype *arch = (ProjArchetype *)st.buf(3, sizeof(ProjArchetype));
    st.fill(arch, sizeof(ProjArchetype));

    int n = (int)st.range(0, 4);                       // list length 0..4
    for (int i = 0; i < 4; i++)
        forts[i].next = (i + 1 < n) ? &forts[i + 1] : 0;
    g_pEntityListHead_574c80 = n ? &forts[0] : (CFortress *)0;   // .data head, reset+compared per side
    self->ownerFort = owner;                           // 004692fb derefs team
    self->arch = arch;
    owner->team = (int32_t)st.range(0, 2);             // small team ids: hit the skip arm too
    for (int i = 0; i < 4; i++) {
        forts[i].team = (int32_t)st.range(0, 2);
        forts[i].posX = st_float_mix(st, -400, 400);
        forts[i].posZ = st_float_mix(st, -400, 400);
        forts[i].radius = st_float_mix(st, -400, 400); // squared: sign irrelevant
    }
    self->pos.x = st_float_mix(st, -400, 400);
    self->pos.z = st_float_mix(st, -400, 400);
    arch->searchRadius = st.range(0, 1) ? (float)st.range(0, 300) : st_float_mix(st, -400, 400);
    st.ret(st.call<FindFort_t>(self));
}

typedef void(__attribute__((thiscall)) *AcquireHex_t)(CProjectile *);
// 0x00468c70 thiscall, RET. AL = arch(+0x144)->targetMode(+0x38, MOVSX DEC CMP5, >6 or <1 ->
// 004692a3 reads the UNINITIALIZED slot [ESP+0x24] as EBP: targetMode kept 1..6).
// modes 1/3/5 (00468ca6/00468f53/004690fb): EBP = CALL 0x004692e0 result (original);
// modes 2/4/6: EBP = self->ownerFort(+0x110).
// EBP == 0 -> tail A (00468f15): target.type(+0x11c)=3, copy pos(+0x16c..174) into
// target.pos(+0x124..12c), target+0xc(+0x128)=0, return.
// EBP != 0: three near-identical blocks per mode group (case1 00468cb7, case3 00468f62,
// case5 0046910a): heading [EBP+0x20c] PUSHed twice through CALL 0x004ada30 (FastMath_Cos,
// original on both sides), sin = the second (0x0053c410*0x0053c420 = pi/2 minus) result,
// dx = pos.x(+0x16c)-fort->posX(+0x1fc), dz = pos.z(+0x174)-fort->posZ(+0x200) rotated by
// (cos,sin) -> [ESP+0x40]; walk 32x32 EBX = fort+0x2d88 (hexGrid), row step 0x80, col +4:
// skip when !(hexFlags +0x5784 & 0x10000); case1/3 need hexGrid cell == 0 (00468d6f,
// 00469016 JNZ skip), case5 needs != 0 (004691c4 JZ skip); case1 also the neighbour switch
// (00468d7a table 0x004692c4, parity DL&1): all six index candidates [EBP+ECX*4+0x2d88]
// zero -> skip cell. Hex centre coords from FILD(row),FILD(col) x g_HexHalfW(0x005acbfc),
// g_HexZ0(0x005acbc4), g_HexRowZ(0x005acc6c), kF_2_51(0x0053c418), [0x0053c490]; dist^2
// FCOM [ESP+0x18] (init 0x47c35000 = 100000.0f, 00468c83), C0=1 -> also UNORDERED updates,
// best stored [ESP+0x28]/[ESP+0x30] -> [ESP+0x34]/[ESP+0x3c]. Reads of [ESP+0x2c] and the
// [ESP+0x38] stores are DEAD (00468ee5 zeroes [ESP+0x38] before its only read).
// Tail 00468eb9 (shared, EBP still != 0): FCOMPP-shape gate at 00468ec3-00468ed9 (same as
// 0x004692e0's, where probes prove store iff best <= r*r): tail A when best > r*r; else
// target(+0x11c)=2, target.obj(+0x120)=EBP,
// target.pos = ([ESP+0x34], 0, [ESP+0x3c]) - the best CELL centre, not the fortress pos.
// Fixture: F = the grid fortress (returned by 0x004692e0 when its team differs from owner
// O's; O is full-size too, case2/4/6 walks O's grid). Force at least one qualifying cell
// per mode group so [ESP+0x34]/[ESP+0x3c] are always written: hexFlags[0][0]|0x10000 with
// hexGrid[0][0]=0 and hexGrid[0][1]!=0 (case1 neighbour), hexFlags[5][7]+hexGrid[5][7]!=0
// (case5). tail A covered by ownerFort=NULL (even modes) and by F->team == O->team or
// g_pEntityListHead_574c80=NULL (odd modes).
RE_SELFTEST(0x00468c70, "Proj_AcquireTargetHex", 150)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    st.fill(self, sizeof(CProjectile));
    CFortress *F = (CFortress *)st.buf(1, sizeof(CFortress));   // 0x6784
    st.fill(F, sizeof(CFortress));
    CFortress *O = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(O, sizeof(CFortress));
    ProjArchetype *arch = (ProjArchetype *)st.buf(3, sizeof(ProjArchetype));
    st.fill(arch, sizeof(ProjArchetype));

    int mode = (int)st.range(1, 6);
    arch->targetMode = (int8_t)mode;
    arch->searchRadius = (float)st.range(0, 30000) / 4.0f;      // 0..7500 < 100000.0: store
    //   (best <= r*r) and tail-A (best > r*r) both occur; a scoring cell is guaranteed by
    //   the forced flags, keeping the original's uninitialised [ESP+0x34]/[+0x3c] unreachable
    self->arch = arch;
    self->ownerFort = (mode % 2 == 0 && st.range(0, 2) == 0) ? (CFortress *)0 : O;

    F->next = O->next = 0;
    if (st.range(0, 3) == 0) g_pEntityListHead_574c80 = (CFortress *)0;   // tail A via empty list
    else {
        F->next = 0;
        g_pEntityListHead_574c80 = F;
        O->team = (int32_t)st.range(0, 1);                      // equal teams -> 0x004692e0 NULL
        F->team = (int32_t)st.range(0, 1);
    }
    // ALL coordinates clean and bounded: the rebuilt code stores 0 where the original copies
    // UNINITIALISED [ESP+0x34]/[ESP+0x3c] (documented deviation, projectile.cpp) - that pair
    // is only written when some candidate scores < 100000.0. Bounds below give: |dx|,|dz| <=
    // 75 -> rotated |lx|,|lz| <= 75*sqrt(2) ~ 106; halfW <= 1.25 -> hx in [-40,79]; |z0| <=
    // 0.75, rowZ <= 1 -> hz in [-56,24]; kind0 d = ex^2+ez^2 <= ~61000; the kind1/2 linear
    // score <= ~13000 -> at least the first qualifying cell always beats 100000.0.
    F->posX = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    F->posZ = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    F->radius = (float)st.range(0, 100) / 4.0f;
    F->heading = (float)((int32_t)st.range(0, 25) - 12) / 4.0f;  // FastMath_Cos arg
    O->posX = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    O->posZ = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    O->heading = (float)((int32_t)st.range(0, 25) - 12) / 4.0f;
    self->pos.x = (float)((int32_t)st.range(0, 100) - 50) / 4.0f;
    self->pos.z = (float)((int32_t)st.range(0, 100) - 50) / 4.0f;

    // grid cells + flags on BOTH fortresses (case2/4/6 walk O): flags 50% on, cells
    // random zero/nonzero so both cell-value tests flip.
    for (int r = 0; r < 32; r++)
        for (int c = 0; c < 32; c++) {
            int on = st.range(0, 1) ? 0x10000 : (int32_t)st.rand();
            F->hexFlags[r][c] = (uint32_t)on;
            O->hexFlags[r][c] = (uint32_t)on;
            F->hexGrid[r][c] = st.range(0, 3) == 0 ? 0 : (int32_t)st.rand();
            O->hexGrid[r][c] = st.range(0, 3) == 0 ? 0 : (int32_t)st.rand();
        }
    F->hexFlags[0][0] |= 0x10000; F->hexGrid[0][0] = 0; F->hexGrid[0][1] = 0x77;
    F->hexFlags[5][7] |= 0x10000; F->hexGrid[5][7] = 0x77;
    O->hexFlags[0][0] |= 0x10000; O->hexGrid[0][0] = 0; O->hexGrid[0][1] = 0x77;
    O->hexFlags[5][7] |= 0x10000; O->hexGrid[5][7] = 0x77;

    g_HexHalfW = (float)st.range(1, 5) / 4.0f;                 // 0.25 .. 1.25 (bss: zero at
    g_HexZ0 = (float)((int32_t)st.range(0, 6) - 3) / 4.0f;     // selftest start, so set here)
    g_HexRowZ = (float)st.range(1, 4) / 4.0f;                  // 0.25 .. 1.0
    st.call<AcquireHex_t>(self);
}

// 0x0046c840 ExecuteSpecialPayload (P068f, session 270) gets NO self-test: payload arms
// allocate/free 0x6a0-byte components on the GAME heap (Mem_Alloc 0x00523420 / Mem_Free
// 0x00523220), construct them (0x0043dce0), send over the net proxy (0x00402df0), reach the
// unit model loader (0x004cc540 -> needs the renderer, st_world_editor.cpp:18) and the
// fortress hex grids at g_pLastHitFortress_574ca8 / g_ImpactDefObject_574cac, and payload 3
// draws FastMath_RandomMod (0x004adab0 - hangs the selftest process, see below). Body
// asm-checked IN FULL instead (RE_NOTES session 270).
// 0x0046b8f0 CollisionUpdate (P068e, session 269) gets NO self-test: it needs the
// fortress list (0x00574c80), four spatial grid tables (0x005b7510/5b7520/5b74d0/5b74b8)
// full of objects with real vtables (cell slot +0x0c/+0x10 calls), the effect manager
// (g_EffectFree + PROJ_ARCHETYPES) and the stats screen - none constructible from st.buf
// buffers without running half the game. Body asm-checked IN FULL instead (RE_NOTES s269).
// 0x0046ab40 ApplyAccuracyScatter and 0x0046b120 FloatstoneBurst get NO self-test on
// purpose: they call the game CRT rand (0x005283a0, whose first instruction CALLs the CRT
// per-thread-data locator 0x0052bdf0) and FastMath_RandomMod (0x004adab0, same reason).
// That locator cannot complete under STRAT_RE_SELFTEST (CRT startup never runs) - the exact
// hang documented for FastMath_RandomMod above (st_fastmath.cpp, 2026-10-31): the first
// P068a/P068b self-test body did hang the process and was watchdog-killed twice on
// 2026-11-03 (session 267). Both bodies are asm-checked IN FULL instead (RE_NOTES s267).

typedef void (__attribute__((thiscall)) *Fortress_TransformLocalPointToWorld_t)(void *, float *);
// 0x0046e500 thiscall(self=fortress, float *pt), RET 4. Local->world of one point: heading
// +0x20c and posX/posY/posZ +0x1fc/+0x294/+0x200, sin via FastMath_Cos(h - pi/2). The
// FastMath_Cos callee (0x004ada30) is patched to the rebuild on BOTH sides and itself
// self-tested wide (st_fastmath.cpp:50), so a fully random heading is safe here.
RE_SELFTEST(0x0046e500, "Fortress_TransformLocalPointToWorld", 300)
{
    CFortress *fortress = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fortress, sizeof(CFortress));
    float *pt = (float *)st.buf(1, 3 * sizeof(float));
    st.fill(pt, 3 * sizeof(float));
    st.call<Fortress_TransformLocalPointToWorld_t>(fortress, pt);
}

typedef float (__attribute__((thiscall)) *Proj_PredictInterceptTime_t)(void *, void *, const float *);
// 0x004693c0 thiscall(self=projectile, f=fortress, P=local aim), RET 8: returns flight time t
// (rounded float) and writes self->vel.x/z (+0x154/+0x15c). A956c (session 530) made this
// x87-shape-sensitive (volatile float slot copies vs the unrounded long double ST0, see the
// projectile.cpp header), so the differential guards the rounding semantics.
// Q51/M135c: CRT MT/PTD startup in selftest.cpp now keeps _getptd/_set_errno live, so the
// MOVING-fortress branch (f->flags & 0x200 -> FastMath_NormalizeAngleRadians 0x004adac0 ->
// _CIfmod 0x0052840a) runs cleanly without hanging. Exercise not-moving, raw-bit moving, and
// structured moving (straight-line + turning circle, all sign/threshold arms) cases.
RE_SELFTEST(0x004693c0, "Proj_PredictInterceptTime", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c0);
    st.fill(self, 0x1c0);
    CFortress *f = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(f, sizeof(CFortress));
    float *P = (float *)st.buf(2, 3 * sizeof(float));
    st.fill(P, 3 * sizeof(float));
    ProjArchetype *arch = (ProjArchetype *)st.buf(3, sizeof(ProjArchetype));
    st.fill(arch, sizeof(ProjArchetype));
    *(void **)(self + 0x144) = arch;   // self->arch, read as [EBX+0x144] (0046948f/004697c5)

    auto rf = [&](float lo, float hi) -> float {
        return lo + (hi - lo) * ((float)(st.rand() & 0xffffu) / 65535.0f);
    };

    uint32_t arm = st.range(0, 7);
    if (arm == 0) {
        // Original raw-bit not-moving arm (0x004694a8 TEST AH,0x2 -> JZ)
        f->flags &= ~0x200u;
    } else if (arm == 1) {
        // Raw-bit moving arm (exercises NaN/Inf/extreme floats through _CIfmod)
        f->flags |= 0x200u;
    } else {
        // Structured finite moving arms covering all keep/sign/straight/turning branches
        f->flags |= 0x200u;
        *(float *)(self + 0x16c) = rf(-200.0f, 200.0f); // self->pos.x
        *(float *)(self + 0x174) = rf(-200.0f, 200.0f); // self->pos.z
        f->posX = rf(-200.0f, 200.0f);
        f->posZ = rf(-200.0f, 200.0f);
        f->heading = rf(-6.28f, 6.28f);
        f->f220 = rf(-6.28f, 6.28f);
        P[0] = rf(-50.0f, 50.0f);
        P[1] = rf(-50.0f, 50.0f);
        P[2] = rf(-50.0f, 50.0f);
        arch->speed = rf(20.0f, 150.0f);

        float spd = rf(-60.0f, 60.0f);
        if (spd > -1.0f && spd < 1.0f) spd = (spd < 0.0f) ? -5.0f : 5.0f;
        f->f250 = spd;
        f->f244 = rf(-1.5f, 1.5f);
        if (arm == 2) {
            // Opposite sign: f42c * f250 < 0 -> keep = false -> straight line
            f->f42c = -spd;
            f->f430 = rf(-1.0f, 1.0f);
        } else if (arm == 3) {
            // Same sign, |f42c - f250| > |f250 * 0.125| -> keep = false
            f->f42c = spd * rf(1.25f, 2.0f);
            f->f430 = rf(-1.0f, 1.0f);
        } else if (arm == 4) {
            // Close speed, but |f430| > |f244| * 4 or t*|f430|*0.5 > 1.5 -> keep = false
            f->f42c = spd * rf(0.92f, 1.08f);
            float a244 = f->f244 < 0.0f ? -f->f244 : f->f244;
            f->f430 = (st.range(0, 1) ? 1.0f : -1.0f) * (a244 * 5.0f + 2.0f);
        } else if (arm == 5) {
            // keep = true, |w| <= 0.001 -> straight line (0x004696f4)
            f->f42c = spd * rf(0.92f, 1.08f);
            f->f244 = rf(-0.5f, 0.5f);
            if (f->f244 > -0.05f && f->f244 < 0.05f) f->f244 = 0.2f;
            f->f430 = rf(-0.0008f, 0.0008f);
        } else {
            // keep = true, |w| > 0.001 -> circular chord turning branch (0x00469604)
            f->f42c = spd * rf(0.92f, 1.08f);
            f->f244 = (st.range(0, 1) ? 1.0f : -1.0f) * rf(0.2f, 1.2f);
            f->f430 = (st.range(0, 1) ? 1.0f : -1.0f) * rf(0.02f, 0.4f);
        }
    }
    float r = st.call<Proj_PredictInterceptTime_t>(self, f, P);
    st.ret(r);
}

typedef void (__attribute__((thiscall)) *Proj_RegisterIncomingWarning_t)(void *, void *);
// 0x0046ea70 thiscall(self=projectile, void *fortress), RET 4.
// Checks type descriptor at +0x144 for byte 0x3c at offset 1, reads guided array at
// fortress+0x1b4 and count at +0x1d4 (max 8). Registers self if not already present.
RE_SELFTEST(0x0046ea70, "Proj_RegisterIncomingWarning", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x150);
    st.fill(self, 0x150);
    uint8_t *typeDesc = (uint8_t *)st.buf(1, 0x10);
    st.fill(typeDesc, 0x10);
    uint8_t *fortress = (uint8_t *)st.buf(2, 0x200);
    st.fill(fortress, 0x200);

    *(void **)(self + 0x144) = typeDesc;
    if (st.range(0, 3) != 0) {
        typeDesc[1] = 0x3c;
    }

    void *targetFort = st.range(0, 4) == 0 ? nullptr : fortress;
    int32_t count = (int32_t)st.range(0, 9);
    *(int32_t *)(fortress + 0x1d4) = count;

    void **guided = (void **)(fortress + 0x1b4);
    for (int i = 0; i < 8; ++i) {
        guided[i] = (void *)(uintptr_t)st.rand();
    }
    if (count > 0 && st.range(0, 1)) {
        guided[st.range(0, count < 8 ? (uint32_t)(count - 1) : 7)] = self;
    }

    st.call<Proj_RegisterIncomingWarning_t>(self, targetFort);
}

// ---- I52 chunk 3 (P069e): beam records 0x00470a70 / 0x00470a90 / 0x00470ad0,
// font glyph scan 0x00471650. (0x0046f0d0 sprite blit is NOT self-testable: live
// back buffer surface; 0x004715f0 font init got its test in T18, session 279,
// with a faked [0x005b3930] header and fake atlas.) ----
// SBeamSlot: ONE definition in ../game/shared_structs.h (H2, session 186).

typedef void (__cdecl *Beam_ClearAll_t)(void);
// 0x00470a70: zeroes duration (+0x04) in all 64 beam slots (stride 0x20 at 0x005b1248).
RE_SELFTEST(0x00470a70, "Beam_ClearAll", 100)
{
    st.fill(g_BeamSlots_5b1248, 64 * sizeof(SBeamSlot));
    st.call<Beam_ClearAll_t>();
}

typedef void (__cdecl *Beam_UpdateTimers_t)(void);
// 0x00470a90: elapsed += [0x005bd948] stored first, duration zeroed when elapsed >=
// duration; free slots untouched.
RE_SELFTEST(0x00470a90, "Beam_UpdateTimers", 200)
{
    *(int32_t *)(uintptr_t)0x005bd948 = (int32_t)st.range(0, 50);
    SBeamSlot *slots = g_BeamSlots_5b1248;
    for (int i = 0; i < 64; ++i) {
        if (st.range(0, 2) == 0) {
            slots[i].duration = 0;
            slots[i].elapsed = (int32_t)st.rand();      // free: garbage, must stay
        } else {
            slots[i].duration = (int32_t)st.range(10, 100);
            slots[i].elapsed = (int32_t)st.range(0, 120);
        }
    }
    st.call<Beam_UpdateTimers_t>();
}

typedef void (__attribute__((fastcall)) *Beam_AddBeam_t)(const int32_t *, const int32_t *, float);
// 0x00470ad0 fastcall(ECX=pos, EDX=target, [ESP+4]=float duration) RET 4: first free
// slot, else strictly-largest elapsed (maxv starts 0); duration via __ftol (random
// float bits exercise the out-of-range arm), elapsed 0, then 6 position dwords.
RE_SELFTEST(0x00470ad0, "Beam_AddBeam", 300)
{
    int32_t *pos = (int32_t *)st.buf(0, 3 * sizeof(int32_t));
    st.fill(pos, 3 * sizeof(int32_t));
    int32_t *target = (int32_t *)st.buf(1, 3 * sizeof(int32_t));
    st.fill(target, 3 * sizeof(int32_t));

    SBeamSlot *slots = g_BeamSlots_5b1248;
    bool leave_free = st.range(0, 1) != 0;
    for (int i = 0; i < 64; ++i) {
        if (leave_free && i == 17) {
            slots[i].duration = 0;
            slots[i].elapsed = 0;
        } else {
            slots[i].duration = (int32_t)st.range(1, 500);
            slots[i].elapsed = (int32_t)st.range(0, 1500) - 500; // incl. negatives (all < 0 -> slot 0)
        }
    }

    float dur;
    if (st.range(0, 3) == 0) {
        union { uint32_t u; float f; } bits;
        bits.u = st.rand();
        dur = bits.f;                                    // may be NaN/inf/huge
    } else {
        dur = (float)((int32_t)st.range(0, 1500) - 1000);
    }

    st.call<Beam_AddBeam_t>(pos, target, dur);
}

typedef void (__attribute__((fastcall)) *Font_ParseGlyphRange_t)(int32_t, int32_t *, int32_t, int32_t);
// 0x00471650 fastcall(ECX=font, EDX=ptr {col,row}, [ESP+4]=slot, [ESP+8]=rows) RET 8:
// rec+0x00 counts the markers straight down from base+0x500 (stride 0x280); per row the
// gap then the run go into rec+0x10+slot*12 as {col+i, row+2, runLen}. Random col/row
// pin the base address (the prep test only tried col=row=0).
RE_SELFTEST(0x00471650, "Font_ParseGlyphRange", 300)
{
    int32_t font = (int32_t)st.range(0, 4);
    int32_t col = (int32_t)st.range(0, 8);
    int32_t row = (int32_t)st.range(0, 4);
    int32_t *ptr = (int32_t *)st.buf(0, 2 * sizeof(int32_t));
    ptr[0] = col;
    ptr[1] = row;
    int32_t slot = (int32_t)st.range(0, 64);
    int32_t rows = (int32_t)st.range(1, 8);

    uint8_t *atlas = (uint8_t *)st.buf(1, 0x4000);
    st.fill(atlas, 0x4000);
    uint32_t off = (uint32_t)row * 0x280u + (uint32_t)col;

    int h_steps = (int)st.range(0, 3);
    for (int s = 0; s < h_steps; ++s)
        atlas[off + 0x500u + (uint32_t)s * 0x280u] = (uint8_t)st.range(1, 255);
    atlas[off + 0x500u + (uint32_t)h_steps * 0x280u] = 0;      // stop the column scan

    int pos = 1;
    for (int r = 0; r < rows; ++r) {
        int zero_cnt = (int)st.range(1, 4);
        for (int k = 0; k < zero_cnt; ++k)
            atlas[off + (uint32_t)pos++] = 0;
        int nz_cnt = (int)st.range(1, 6);
        for (int k = 0; k < nz_cnt; ++k)
            atlas[off + (uint32_t)pos++] = (uint8_t)st.range(1, 255);
    }
    atlas[off + (uint32_t)pos] = 0;                            // ends the last run

    *(uint8_t **)((uintptr_t)0x005b41b8u + (uint32_t)font * 0x608u + 4) = atlas;
    st.call<Font_ParseGlyphRange_t>(font, ptr, slot, rows);
}

// ---- I52 chunk 5 (P069h/P069i): the 16-bit software blitters 0x0046f8e0 / 0x004704c0
// and the sheet binder 0x00470750. Local views of projectile.cpp's TU-local structs
// (the SBeamSlot pattern above). ----
struct StClipRect {
    int32_t left, top, right, bottom;
};
static_assert(sizeof(StClipRect) == 0x10, "StClipRect");

struct StSheet {
    int16_t  width;        // +0x00
    uint8_t  unk_02[2];
    uint8_t *atlas;        // +0x04
    uint8_t  unk_08[4];
    uint8_t *palette;      // +0x0c
    uint8_t  unk_10[4];
    uint8_t **rows8;       // +0x14
    uint16_t **rows16;     // +0x18
    void    *surface;      // +0x1c
    uint8_t  unk_20[4];
};
static_assert(sizeof(StSheet) == 0x24, "StSheet");
static_assert(offsetof(StSheet, rows8) == 0x14, "StSheet::rows8");
static_assert(offsetof(StSheet, rows16) == 0x18, "StSheet::rows16");

struct StDesc {
    int16_t x, y, srcX, srcY, w, h, hotX, hotY;   // +0x00 .. +0x0e
    void   *pixA, *pixB;                          // +0x10 / +0x14
};
static_assert(sizeof(StDesc) == 0x18, "StDesc");

struct StEntry {
    StDesc  desc;      // +0x00
    int8_t  selA;      // +0x18
    int8_t  selB;      // +0x19
    int16_t unk_1a;    // +0x1a
};
static_assert(sizeof(StEntry) == 0x1c, "StEntry");

// Builds a 16-bit sheet (header + 32 row pointers + 32x32 words) inside `mem`; every
// fourth pixel is forced to 0 so the color-key path has transparent source pixels.
static StSheet *st_make_sheet16(re_st_ctx &st, uint8_t *mem, int cols, int rows)
{
    StSheet *sh = (StSheet *)mem;
    uint16_t **rowPtrs = (uint16_t **)(mem + sizeof(StSheet));
    uint16_t *pix = (uint16_t *)(rowPtrs + rows);
    st.fill(pix, (size_t)rows * cols * sizeof(uint16_t));
    for (int i = 0; i < rows * cols; i += 4)
        pix[i] = 0;
    for (int r = 0; r < rows; ++r)
        rowPtrs[r] = pix + (size_t)r * cols;
    sh->width = (int16_t)cols;
    sh->rows16 = rowPtrs;
    return sh;
}

typedef void (__attribute__((fastcall)) *TileBlit16_t)(
    int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t,
    const StEntry *, const StClipRect *, int32_t);
// 0x0046f8e0 fastcall(ECX = dest x, EDX = dest y; w, h, ox, oy, maskX, maskY, tile, clip,
// colorKey on the stack), RET 0x24: clipped rectangle filled with the wrapping 16-bit tile
// pattern, phase taken from the ORIGINAL x/y. Two different sheets sit at desc +0x10 and
// +0x14 so a wrong sheet offset shows as a mismatch instead of a fault.
RE_SELFTEST(0x0046f8e0, "Sprite_TileBlit16Bit", 300)
{
    uint16_t *frame = (uint16_t *)st.buf(0, 64 * 64 * sizeof(uint16_t));
    st.fill(frame, 64 * 64 * sizeof(uint16_t));

    int32_t *rowTab = (int32_t *)st.buf(1, 64 * sizeof(int32_t));
    for (int i = 0; i < 64; ++i)
        rowTab[i] = i * 64;

    StClipRect *clip = (StClipRect *)st.buf(2, sizeof(StClipRect));
    clip->left = (int32_t)st.range(0, 16);
    clip->top = (int32_t)st.range(0, 16);
    clip->right = (int32_t)st.range(clip->left + 1, 64);
    clip->bottom = (int32_t)st.range(clip->top + 1, 64);

    StEntry *tile = (StEntry *)st.buf(3, sizeof(StEntry));
    st.fill(tile, sizeof(StEntry));
    tile->desc.srcX = (int16_t)st.range(0, 15);
    tile->desc.srcY = (int16_t)st.range(0, 15);

    const int kSheetBytes = (int)sizeof(StSheet) + 32 * sizeof(uint16_t *) + 32 * 32 * (int)sizeof(uint16_t);
    StSheet *shA = st_make_sheet16(st, (uint8_t *)st.buf(4, kSheetBytes), 32, 32);
    StSheet *shB = st_make_sheet16(st, (uint8_t *)st.buf(5, kSheetBytes), 32, 32);
    tile->desc.pixA = shA;
    tile->desc.pixB = shB;

    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 64;
    g_BackBufferBits = (uint32_t)(uintptr_t)frame;

    int32_t x = (int32_t)st.range(0, 80) - 10;
    int32_t y = (int32_t)st.range(0, 80) - 10;
    int32_t w = (int32_t)st.range(0, 64);
    int32_t h = (int32_t)st.range(0, 64);
    int32_t ox = (int32_t)st.range(0, 31);
    int32_t oy = (int32_t)st.range(0, 31);
    int32_t colorKey = (int32_t)st.range(0, 1);

    st.call<TileBlit16_t>(x, y, w, h, ox, oy, 15, 15, tile, clip, colorKey);
}

typedef void (__attribute__((fastcall)) *MaskedBlit16_t)(
    int32_t, int32_t, const StEntry *, const StEntry *, const StClipRect *, int32_t);
// 0x004704c0 fastcall(ECX = dest x, EDX = dest y; sprite, mask sprite, clip, colorKey on
// the stack), RET 0x10: hotX/hotY-anchored 16-bit blit, gated by the 8-bit mask sheet
// placed at mask->desc.x/y in destination coordinates.
RE_SELFTEST(0x004704c0, "Sprite_MaskedBlit16Bit", 300)
{
    StEntry *spr = (StEntry *)st.buf(0, sizeof(StEntry));
    st.fill(spr, sizeof(StEntry));
    StEntry *mask = (StEntry *)st.buf(1, sizeof(StEntry));
    st.fill(mask, sizeof(StEntry));

    StClipRect *clip = (StClipRect *)st.buf(2, sizeof(StClipRect));
    clip->left = 0;
    clip->top = 0;
    clip->right = 32;
    clip->bottom = 32;

    const int kOne16 = (int)sizeof(StSheet) + 32 * (int)sizeof(uint16_t *)
                     + 32 * 32 * (int)sizeof(uint16_t);
    uint8_t *s16 = (uint8_t *)st.buf(3, 2 * kOne16);
    StSheet *shA = st_make_sheet16(st, s16, 32, 32);
    StSheet *shB = st_make_sheet16(st, s16 + kOne16, 32, 32);
    spr->desc.pixA = shA;
    spr->desc.pixB = shB;

    // two 8-bit mask sheets (header + 32 row pointers + 32*32 bytes) in one slot
    uint8_t *s8 = (uint8_t *)st.buf(4, 2 * ((int)sizeof(StSheet) + 32 * (int)sizeof(uint8_t *) + 32 * 32));
    for (int k = 0; k < 2; ++k) {
        uint8_t *base = s8 + k * ((int)sizeof(StSheet) + 32 * (int)sizeof(uint8_t *) + 32 * 32);
        StSheet *mh = (StSheet *)base;
        uint8_t **rowPtrs = (uint8_t **)(base + sizeof(StSheet));
        uint8_t *pix = (uint8_t *)(rowPtrs + 32);
        st.fill(pix, 32 * 32);
        for (int i = 0; i < 32 * 32; i += 3)
            pix[i] = 0;
        for (int r = 0; r < 32; ++r)
            rowPtrs[r] = pix + (size_t)r * 32;
        mh->width = 32;
        mh->rows8 = rowPtrs;
        if (k == 0) mask->desc.pixA = mh; else mask->desc.pixB = mh;
    }

    int32_t *rowTab = (int32_t *)st.buf(5, 32 * sizeof(int32_t));
    for (int i = 0; i < 32; ++i)
        rowTab[i] = i * 32;
    uint16_t *fb = (uint16_t *)st.buf(6, 32 * 32 * sizeof(uint16_t));
    st.fill(fb, 32 * 32 * sizeof(uint16_t));

    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 32;
    g_BackBufferBits = (uint32_t)(uintptr_t)fb;

    spr->desc.srcX = (int16_t)st.range(0, 4);
    spr->desc.srcY = (int16_t)st.range(0, 4);
    spr->desc.w = (int16_t)st.range(1, 16);
    spr->desc.h = (int16_t)st.range(1, 16);
    spr->desc.hotX = (int16_t)st.range(0, 4);
    spr->desc.hotY = (int16_t)st.range(0, 4);

    mask->desc.srcX = (int16_t)st.range(0, 4);
    mask->desc.srcY = (int16_t)st.range(0, 4);
    mask->desc.w = (int16_t)st.range(1, 16);
    mask->desc.h = (int16_t)st.range(1, 16);
    mask->desc.x = (int16_t)st.range(0, 8);
    mask->desc.y = (int16_t)st.range(0, 8);

    int32_t x = (int32_t)st.range(0, 16);
    int32_t y = (int32_t)st.range(0, 16);
    int32_t colorKey = (int32_t)st.range(0, 1);

    st.call<MaskedBlit16_t>(x, y, spr, mask, clip, colorKey);
}

// 140z-V5b (session 539): the radar terrain blits' span-mask argument (projectile.cpp
// RadarSpanMask): three int16 arrays, length patch->h.
struct StSpanMask {
    int16_t *leftMargin;   // +0x00
    int16_t *activeSpan;   // +0x04
    int16_t *rightMargin;  // +0x08
};
static_assert(sizeof(StSpanMask) == 0xc, "StSpanMask");

typedef void (__attribute__((fastcall)) *RadarBlit8_t)(
    const StDesc *, const StSpanMask *, float, float, float, float);
// 0x0046fab0 fastcall(ECX = patch desc (StDesc: x/y(+0/+2) = DEST coords, w/h(+8/+0xa)
// = patch size), EDX = span mask) + floats yaw, scale, cx, cy, RET 0x10: rotated
// 8-bit radar patch from the terrain sheet g_pRadarSpriteSheet_5b7124 (BlitSheet:
// width +0x00, height +0x02, rows8 +0x14). Arms: scale = 0, cx = cy = 0 ->
// x0=y0=P=Q=0, all four corner probes pass -> UNCLIPPED pixel loop; scale = 0,
// cx = 100 -> x0 >> 16 = 100 >= dimW -> clipped loop skips every pixel (dest only
// advances); scale = 0.25 with random yaw/cx/cy -> small a/b/c fixed-point steps,
// coordinates straddle the 8x8 sheet edge (mixed fast/clipped arms). Destination
// frame bytes at g_BackBufferBits are compared through st.buf.
RE_SELFTEST(0x0046fab0, "Radar_TerrainBlit8Bit", 300)
{
    uint8_t *fb = (uint8_t *)st.buf(0, 256);          // 16x16-pixel dest frame (bytes)
    st.fill(fb, 256);

    int32_t *rowTab = (int32_t *)st.buf(1, 16 * sizeof(int32_t));
    for (int i = 0; i < 16; ++i)
        rowTab[i] = i * 16;

    StDesc *patch = (StDesc *)st.buf(2, sizeof(StDesc));
    st.fill(patch, sizeof(StDesc));
    patch->x = (int16_t)st.range(0, 2);
    patch->y = (int16_t)st.range(0, 3);
    patch->w = (int16_t)st.range(1, 4);
    patch->h = (int16_t)st.range(0, 4);

    int16_t *spanBuf = (int16_t *)st.buf(3, 3 * 8 * sizeof(int16_t));
    for (int i = 0; i < 8; ++i)
        spanBuf[i] = st.range(0, 1) ? (int16_t)st.range(1, 2) : 0;        // left
    for (int i = 0; i < 8; ++i)
        spanBuf[8 + i] = (int16_t)st.range(0, 2);                         // active
    for (int i = 0; i < 8; ++i)
        spanBuf[16 + i] = (int16_t)st.range(0, 2);                        // right
    StSpanMask span;  // local: the callee only reads it
    span.leftMargin = spanBuf;
    span.activeSpan = spanBuf + 8;
    span.rightMargin = spanBuf + 16;

    // 8x8 8-bit terrain sheet: header + 8 row pointers + 64 pixels in one slot
    uint8_t *sheetMem = (uint8_t *)st.buf(4, (int)sizeof(StSheet) + 8 * 4 + 64);
    StSheet *sh = (StSheet *)sheetMem;
    uint8_t **srows = (uint8_t **)(sheetMem + sizeof(StSheet));
    uint8_t *spix = (uint8_t *)(srows + 8);
    st.fill(spix, 64);
    for (int i = 0; i < 64; i += 3)
        spix[i] = 0;
    for (int r = 0; r < 8; ++r)
        srows[r] = spix + (size_t)r * 8;
    sh->width = 8;
    *(int16_t *)(sheetMem + 0x02) = 8;   // height word (BlitSheet +0x02)
    sh->rows8 = srows;                   // 8-bit variant reads the +0x14 row table

    g_pRadarSpriteSheet_5b7124 = sh;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 16;
    g_BackBufferBits = (uint32_t)(uintptr_t)fb;

    float yaw = (float)st.range(0, 628) / 100.0f;
    int arm = st.range(0, 2);
    float scale = arm == 2 ? 0.25f : 0.0f;
    float cx = arm == 1 ? 100.0f : (arm == 2 ? (float)st.range(-1, 1) : 0.0f);
    float cy = arm == 2 ? (float)st.range(-1, 1) : 0.0f;

    st.call<RadarBlit8_t>(patch, &span, yaw, scale, cx, cy);
}

typedef void (__attribute__((fastcall)) *RadarBlit16_t)(
    const StDesc *, const StSpanMask *, float, float, float, float);
// 0x0046fe70: the 16-bit twin of 0x0046fab0 (same control flow; projectile.cpp:6545).
// Source words from rows16 (+0x18) with word-0 transparency, dest addressing is
// word-scaled: bits + (rowStart[y] + x) * 2, per-pixel +2, row advance
// (rightMargin + rowSkip) * 2. Same arm design as the 8-bit test above.
RE_SELFTEST(0x0046fe70, "Radar_TerrainBlit16Bit", 300)
{
    uint8_t *fb = (uint8_t *)st.buf(0, 512);          // 16x16-pixel dest frame (words)
    st.fill(fb, 512);

    int32_t *rowTab = (int32_t *)st.buf(1, 16 * sizeof(int32_t));
    for (int i = 0; i < 16; ++i)
        rowTab[i] = i * 16;

    StDesc *patch = (StDesc *)st.buf(2, sizeof(StDesc));
    st.fill(patch, sizeof(StDesc));
    patch->x = (int16_t)st.range(0, 2);
    patch->y = (int16_t)st.range(0, 3);
    patch->w = (int16_t)st.range(1, 4);
    patch->h = (int16_t)st.range(0, 4);

    int16_t *spanBuf = (int16_t *)st.buf(3, 3 * 8 * sizeof(int16_t));
    for (int i = 0; i < 8; ++i)
        spanBuf[i] = st.range(0, 1) ? (int16_t)st.range(1, 2) : 0;
    for (int i = 0; i < 8; ++i)
        spanBuf[8 + i] = (int16_t)st.range(0, 2);
    for (int i = 0; i < 8; ++i)
        spanBuf[16 + i] = (int16_t)st.range(0, 2);
    StSpanMask span;
    span.leftMargin = spanBuf;
    span.activeSpan = spanBuf + 8;
    span.rightMargin = spanBuf + 16;

    // 8x8 16-bit terrain sheet: header + 8 row pointers + 64 words in one slot
    uint8_t *sheetMem = (uint8_t *)st.buf(4, (int)sizeof(StSheet) + 8 * 4 + 128);
    StSheet *sh = (StSheet *)sheetMem;
    uint16_t **srows = (uint16_t **)(sheetMem + sizeof(StSheet));
    uint16_t *spix = (uint16_t *)(srows + 8);
    st.fill((uint8_t *)spix, 128);
    for (int i = 0; i < 64; i += 3)
        spix[i] = 0;
    for (int r = 0; r < 8; ++r)
        srows[r] = spix + (size_t)r * 8;
    sh->width = 8;
    *(int16_t *)(sheetMem + 0x02) = 8;
    sh->rows16 = srows;   // 16-bit variant reads the +0x18 row table

    g_pRadarSpriteSheet_5b7124 = sh;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 16;
    g_BackBufferBits = (uint32_t)(uintptr_t)fb;

    float yaw = (float)st.range(0, 628) / 100.0f;
    int arm = st.range(0, 2);
    float scale = arm == 2 ? 0.25f : 0.0f;
    float cx = arm == 1 ? 100.0f : (arm == 2 ? (float)st.range(-1, 1) : 0.0f);
    float cy = arm == 2 ? (float)st.range(-1, 1) : 0.0f;

    st.call<RadarBlit16_t>(patch, &span, yaw, scale, cx, cy);
}

typedef void (__cdecl *BindSheets_t)(void);
// 0x00470750 cdecl RET: scans the ".X" cursor animation markers at 0x0054ad10 into the
// per-cursor start table at 0x005b1a68, resets the cursor globals, and binds the seven
// sheet globals into the +0x10/+0x14 slots of the three layout tables (selectors at
// +0x18/+0x19, MOVSX then unsigned <= 6). Table pointers and sheet slots are pointed at
// test memory / distinct junk values; the random selector bytes decide which entries move.
RE_SELFTEST(0x00470750, "SpriteManager_BindSpriteSheetPointers", 300)
{
    uint8_t *tabB = (uint8_t *)st.buf(0, 0x9a0);      // [0x005b1a8c]
    st.fill(tabB, 0x9a0);
    uint8_t *tabA = (uint8_t *)st.buf(1, 0x1b90);     // [0x005b1a5c]
    st.fill(tabA, 0x1b90);
    uint8_t *tabC = (uint8_t *)st.buf(2, 0x888);      // [0x005b1a50]
    st.fill(tabC, 0x888);

    g_SpriteBase = tabB;
    g_pUiLayoutData_5b1a5c = tabA;
    g_pHudAnchors_5b1a50 = tabC;

    g_pFontAtlasHdr_5b3930 = (uint8_t *)(uintptr_t)0x11110000;
    g_pSheetGui2_5b3ecc = (uint8_t *)(uintptr_t)0x22220000;
    g_pSheetBlit_5b1aa8 = (uint8_t *)(uintptr_t)0x33330000;
    g_pSheetBlit2_5b387c = (uint8_t *)(uintptr_t)0x44440000;
    g_pSheetBuild_5b3fac = (uint8_t *)(uintptr_t)0x55550000;
    g_pSheetEdit_5b3ee0 = (uint8_t *)(uintptr_t)0x66660000;
    g_pSheetEdit2_5b3a54 = (uint8_t *)(uintptr_t)0x77770000;

    st.call<BindSheets_t>();
}

typedef void (__cdecl *FontInitAll_t)(void);
// 0x004715f0 Font_InitAllFonts: cdecl, plain RET. No longer SKIP - it only
// touches fixed .data and read-only .rdata. The loop 0x004715ff-0x00471646 runs
// for EBX = 0x005b41bc + font*0x608 while EBX < 0x005b5fe4 (5 fonts): store
// [0x005b3930]+4 (0x0047160a/0x00471610) as rec+4 of the 0x005b41b8 record,
// then three calls to the ORIGINAL Font_ParseGlyphRange 0x00471650 (installed
// no hook in a self-test run) with EDX = the {col,row} pair at 0x005565c0
// (ESI += 8 per call, 15 pairs, never reset per font) and slots 0x20/0x40/0x60
// with rows 0x20. Seed: [0x005b3930] points at a small header whose +4 is the
// fake atlas. The 15 table pairs are col=0, row=0x129..0x1d1 (Ghidra read_memory
// of 0x005565c0 THIS session), so the highest scan start is 0x1d1*0x280+0x500.
// The atlas is a period-4 0x00/0xFF pattern so every gap/run scan stays inside
// it, and per pair st.range(0,3) marker bytes (0xFF) at base+0x500+s*0x280
// followed by a forced 0 stop the column scan. The record area is fixed .data:
// reset identically on both sides and covered by the .data/.bss comparison.
RE_SELFTEST(0x004715f0, "Font_InitAllFonts", 100)
{
    uint8_t *hdr = (uint8_t *)st.buf(0, 0x10);
    st.fill(hdr, 0x10);
    uint8_t *atlas = (uint8_t *)st.buf(1, 0x4A000);
    *(uint32_t *)(hdr + 4) = (uint32_t)(uintptr_t)atlas;

    uint32_t phase = st.range(0, 3);
    for (uint32_t i = 0; i < 0x4A000u; ++i)
        atlas[i] = (uint8_t)(((i + phase) & 3) ? 0xFF : 0x00);
    for (uint32_t p = 0; p < 15; ++p) {
        uint32_t off = *(const uint32_t *)(0x005565c0u + p * 8u + 4u) * 0x280u
                     + *(const uint32_t *)(0x005565c0u + p * 8u);
        uint32_t steps = st.range(0, 3);
        for (uint32_t s = 0; s < steps; ++s)
            atlas[off + 0x500u + s * 0x280u] = 0xFF;
        atlas[off + 0x500u + steps * 0x280u] = 0x00;   // stop the marker scan
    }

    g_pFontAtlasHdr_5b3930 = hdr;
    st.call<FontInitAll_t>();
}

typedef void(__attribute__((thiscall)) *ProjSubmitRender_t)(CProjectile *, void *);
// 0x00469cb0 Proj_SubmitRender: thiscall, RET 4. Exercises both branches
// (modelId == 0x1a && matrixInit != 0 via Vec3_Normalize/Vec3_CrossProduct, and
// else via Euler_ToMatrixZXY with zero angles). arch->flags has 0x200200 forced
// so Render_EnqueueModel is skipped cleanly without a live render queue.
RE_SELFTEST(0x00469cb0, "Proj_SubmitRender", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    self->arch = arch;
    arch->modelId = (st.range(0, 1) == 0) ? 0x1a : (int8_t)st.range(0, 30);
    arch->flags |= 0x200200u;
    self->matrixInit = st.range(0, 1);
    self->pos.x = st_float_mix(st, -2000, 2000);
    self->pos.y = st_float_mix(st, -2000, 2000);
    self->pos.z = st_float_mix(st, -2000, 2000);
    if (st.range(0, 7) == 0) {
        self->vel.x = 0.0f;
        self->vel.y = 0.0f;
        self->vel.z = 0.0f;
    } else {
        self->vel.x = st_float_mix(st, -500, 500);
        self->vel.y = st_float_mix(st, -500, 500);
        self->vel.z = st_float_mix(st, -500, 500);
    }
    st.call<ProjSubmitRender_t>(self, (void *)(uintptr_t)st.rand());
}

// ---------------------------------------------------------------------------
// M138h (Tier A asmc signedness audit): the MOVSX EAX,byte [ECX+0x3] at
// 0x0046a1f4 (pack asm dump) was verified asmc-ok: the C reads
// `const int8_t ty = arch->unk_03` (unk_03 is uint8_t, projectile.h:31 - grep
// THIS session), and the asm DEC EAX / JZ / SUB EAX,2 / JNZ chain equals
// ty==3 / ty==1 / else, with bytes >= 0x80 as negative (never 1 or 3) on both
// sides. Not testable - see the skip row.
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x0046a1b0): FireWorldTurretAtPos calls Proj_SpawnFromWorldEntity (0x00466d80, CALL at 0x0046a1d6 in the pack asm dump) and Proj_ApplyDecoyAttraction (0x00469e20, CALL at 0x0046a1e9). The rebuilt projectile.cpp:265-272 body (read THIS session) shows 0x00466d80 runs Proj_RelinkToActive + Proj_NetRegister (live 0x005acc40/0x005acc50 lists + net register), and the 0x00469e20 body at projectile.cpp:1266+ reads the Crt_Rand-driven flare scan and fortress motion (same blocker as the 0x0046a2f0 and 0x0046ac50 rows above).

// ===========================================================================
// M136q chunk 1 (session 522): the lifecycle functions 0x00466a90 / 0x00466590 /
// 0x00466620. All asm quoted below is the pack dump of THIS session.
// ===========================================================================

// Crt_Rand dual seed - the same recipe as st_fortress.cpp:2319 (M136p b2c2). A
// self-test installs NO hooks, so the original side runs the 1998 rand at 0x005283a0
// while the rebuilt body calls crt_compat's crt_rand; seeding BOTH from one drawn
// value makes the two sequences equal. [ptd+0x14] is the 1998 seed slot; its TLS
// index is the .data global 0x00570008 (TlsAlloc here once per process).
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

typedef void(__attribute__((thiscall)) *ProjInit_t)(CProjectile *, ProjArchetype *, const Vec3f *);
// 0x00466a90 thiscall(self, arg1 arch -> +0x144, arg2 pos -> +0x16c/0x160/0x1d4/0x1ec),
// RET 8. Four Crt_Rand draws (CALL 0x005283a0 at 00466b70, 00466bec, 00466c39, 00466c86:
// age=+0x19c rand&7, and the three check timers now=([0x005bd938]) - rand&(ms-1)).
// The model comes from 0x004599d0 (Ghidra THIS session, project name
// ModelDesc_ResolveLoaded): with descriptor[+0xC]==0 it returns the descriptor itself and
// the caller's MOV EAX,[EAX] (00466b4c) reads desc+0x00; with +0xC = array and +8 = index
// it returns array+index*4 (004599d3-...: the load path is skipped when array[index]!=0).
// Both arms drawn. Descriptor address = 0x005bb558 + MOVSX byte[arch+1] << 5 (00466b3a-41).
// PROJ_RAND_SCALE table at 0x0054aa58 (00466ce1 FLD [EAX*4+0x54aa58]), kD_One at
// 0x0053c438 (FCOMP/FCOM at 00466d00/00466d19/0x00466d38 -> the > 1.0-or-unordered arms).
// animChannel is MOVSX'd and used as FSTP [ESI+EAX*4+0xa4] (00466cbd/cc1) -> kept 0..16.
RE_SELFTEST(0x00466a90, "Proj_InitFromArchetype", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    Vec3f *pos = (Vec3f *)st.buf(2, 0x20);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint32_t *mdescArr = (uint32_t *)st.buf(4, 0x20);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(pos, 0x0c);
    st.fill(mdl, 0x0e);              // only +0x0a frames is read (00466cb7 FLD [EDX+0xa])
    mdl->frames = st_float_mix(st, -8, 8);
    st_seed_crt_rand(st);

    arch->modelId = (int8_t)st.range(0, 30);
    uint8_t *desc = PROJ_MODEL_DESCS + (int)arch->modelId * 0x20;
    for (int i = 0; i < 8; i++)     // whole 0x20 entry, both sides identical
        *(uint32_t *)(desc + i * 4) = 0;
    if (st.range(0, 1)) {
        *(void **)(desc + 0x00) = mdl;                        // +0xC==0 -> return desc
    } else {
        mdescArr[0] = (uint32_t)(uintptr_t)mdl;               // array[0] != 0 -> no load
        *(uint32_t *)(desc + 0x08) = 0;                       // index
        *(uint32_t *)(desc + 0x0c) = (uint32_t)(uintptr_t)mdescArr;
    }
    arch->animChannel = (int8_t)st.range(0, 16);              // anim[17] bound
    arch->animSpeed = st_float_mix(st, -8, 8);
    arch->animStart = st_float_mix(st, -8, 8);
    arch->animMin = st_float_mix(st, -8, 8);
    arch->animMax = st_float_mix(st, -8, 8);
    arch->animEnd = st_float_mix(st, -8, 8);
    // check periods: half powers of two (the real table), half raw -> Proj_PeriodShift's
    // JBE (<=1) and loop arms, and the rand&(ms-1) mask (ms==0 -> mask 0xFFFFFFFF)
    for (int i = 0; i < 3; i++) {
        uint32_t ms = st.range(0, 1) ? (1u << st.range(0, 5)) : st.rand();
        *(uint32_t *)((uint8_t *)arch + 0x80 + i * 4) = ms;   // +0x80/+0x84/+0x88
    }
    st.call<ProjInit_t>(self, arch, pos);
}

typedef CProjectile *(__attribute__((thiscall)) *Deactivate_t)(CProjectile *, int);
// 0x00466590 thiscall(self, unused arg pushed, RET 4 at 00466618). RETURNS the old +0x000
// (MOV EAX,[ESI] at 004665ea, kept through the pool push). Callees pinned inert-but-walked:
//  * 0x00435f80 CFortress_OnProjectileDestroyed (Ghidra THIS session): with the fortress
//    buffer's +0x3d8c (component count), +0x1b34 (VM ptr) and +0x1d4 (guided count) zero it
//    only compares +0x1ac/+0x1b0 -> inert; the list itself is walked (next at +0x000).
//  * 0x004bad50 CScriptVM_ClearProjectileReferences (Ghidra THIS session): compares
//    VM+0x110/+0x114, walks VM+0xE4[dword] for VM+0xE8 entries (count drawn 0..3).
//  * 0x00444300 CAttackTarget_OnEntityDestroyed (Ghidra THIS session): acts only when
//    target+0 == 4 and target+4 == self, then copies self+0x16c/0x170/0x174 (in-buffer)
//    -> the arm is forced on the q node half the cases.
//  * 0x00419f80 Proj_NetUnregister (Ghidra THIS session): ENTIRE body gated on
//    g_NetSession_574644 != 0 -> pinned to 0, so the callee does nothing.
// self->+0000/+0004 (next/prev) stay in {0, self, q} so the unlink never leaves buffers;
// +0x0C (freeHead) points at aux[0], the pool head slot (004665fe-00466613).
RE_SELFTEST(0x00466590, "Proj_DeactivateAndReturnToPool", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    CProjectile *q = (CProjectile *)st.buf(1, sizeof(CProjectile));
    CFortress *fort = (CFortress *)st.buf(2, 0x6800);   // deliberately NOT filled: zeroed
    uint8_t *vm = (uint8_t *)st.buf(3, 0x200);          // script VM, zeroed + explicit sets
    uint32_t *aux = (uint32_t *)st.buf(4, 0x40);
    st.fill(self, sizeof(CProjectile));
    st.fill(q, sizeof(CProjectile));
    CProjectile *r = (CProjectile *)st.buf(5, sizeof(CProjectile));
    void *pool[4] = { 0, self, q, r };
    self->next = (CProjectile *)pool[st.range(0, 3)];
    self->prev = (CProjectile *)pool[st.range(0, 3)];
    self->freeHead = (CProjectile **)(aux + 0);         // 004665fe derefs +0x0C
    aux[0] = (uint32_t)(uintptr_t)pool[st.range(0, 3)]; // current pool head
    self->activeHead = (CProjectile **)(aux + 4);

    fort->next = 0;
    g_pEntityListHead_574c80 = fort;

    int vcount = (int)st.range(0, 3);                        // VM+0xE8 loop count
    *(int32_t *)(vm + 0xe8) = vcount;
    *(uint32_t *)(vm + 0xe4) = (uint32_t)(uintptr_t)(vm + 0x120);
    for (int i = 0; i < 3; i++)
        *(uint32_t *)(vm + 0x120 + i * 4) =
            (i < vcount) ? (st.range(0, 2) == 0 ? (uint32_t)(uintptr_t)self
                                                : (uint32_t)(uintptr_t)q)
                         : 0u;
    if (st.range(0, 1)) *(uint32_t *)(vm + 0x110) = (uint32_t)(uintptr_t)self;
    if (st.range(0, 1)) *(uint32_t *)(vm + 0x114) = (uint32_t)(uintptr_t)self;
    g_MissionScriptVM_5bdeac = vm;

    // the 004665c2 walk visits q then r: the chain must terminate and must NOT contain
    // self (its +0000/+0004 are the unlink fields - a cycle there hangs the walk, and a
    // hanging case looks exactly like a passing-but-slow run).
    q->next = st.range(0, 1) ? r : 0;
    r->next = 0;
    r->prev = 0;
    g_pObjListA_5acc40 = q;
    if (st.range(0, 1)) { q->target.type = 4; q->target.obj = self; }   // forced write arm
    if (st.range(0, 1)) { q->source.type = 4; q->source.obj = self; }
    g_NetSession_574644 = 0;                                 // 0x00419f80 body gate

    st.ret(st.call<Deactivate_t>(self, 0));                   // old +0x000 (004665ea)
}

typedef void(__attribute__((thiscall)) *Destroy_t)(CProjectile *);
// 0x00466620 thiscall, RET. Virtual destructor of the owned object at +0xE8:
// 00466630 MOV EAX,[ECX] / 00466632 PUSH 0x1 / 00466634 CALL dword ptr [EAX] (asm.py THIS
// session: ECX = subObj, one arg PUSHed before CALL [EAX] and nothing ADDs ESP after the
// call - 00466636 immediately re-reads ESI - so it is a thiscall slot-0 call with ONE
// callee-pop stack arg: the stub must RET 4). The fake vtable slot 0 therefore points at
// the `c2 04 00` RET 4 gadget at 0x004016f1 (the tail RET of CreateEntityProxy 0x00401600;
// bytes seen with Ghidra read_memory THIS session). The previous stub 0x00401018 (`c3`,
// bare RET) left ESP 4 bytes low, so Proj_Destroy's own POP EDI / POP ESI / RET
// (00466665-67) returned through the wrong stack slot and the outcome depended on the
// harness stack layout: the 142-C1 -O0 lane FAILed case 0 (original "access violation at
// 00000000", rebuilt no fault) - the arm tested the gadget, not the function (142-fix-5).
// Mem_Free: 00466636 MOV ECX,[ESI+0xfc] / 00466642 PUSH ECX / 00466643 CALL 0x00523220,
// then 00466648 MOV EDX,[ESI+0x104] / 00466651 PUSH EDX / 00466652 CALL again (ADD ESP,4
// at 0046664e/00466657) - the 1998 SmartHeap free; the proxy-build crt_compat bridge
// routes crt_free to that same 1998 engine (src/core/crt_compat.cpp:50-57), so BOTH
// sides run it. +0xFC/+0x104 are pinned 0 (no random pointer could ever be freed) and
// free(0) completes without faulting on both sides, so with the RET 4 stub the WHOLE
// body runs: the dtor call, the +0xE8 clear (0046663c), both frees and the four
// +0x000..+0x00C clears (0046665a-63). Observed 2026-12-02: 400 cases, NO faulted case
// on either lane; the 200/400 both-sides faults at 00000188 seen with the old bare-RET
// stub were the ESP-drifted POP EDI/POP ESI/RET returning into the harness stack.
RE_SELFTEST(0x00466620, "Proj_Destroy", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x22C);
    st.fill(self, 0x22C);
    *(uint32_t *)(self + 0xfc) = 0;
    *(uint32_t *)(self + 0x104) = 0;
    if (st.range(0, 1)) {
        *(uint32_t *)(self + 0xe8) = 0;                      // 0046662e JZ arm
    } else {
        uint8_t *obj = (uint8_t *)st.buf(1, 0x10);
        uint32_t *vt = (uint32_t *)st.buf(2, 0x10);
        vt[0] = 0x004016f1u;                                 // RET 4 stub (callee pops the 1)
        *(uint32_t *)obj = (uint32_t)(uintptr_t)vt;          // +0x000 = vtable
        *(uint32_t *)(self + 0xe8) = (uint32_t)(uintptr_t)obj;
    }
    st.call<Destroy_t>((CProjectile *)self);
}

// ===========================================================================
// M136q chunk 2 (session 522): Proj_SpawnFromWorldEntity 0x00466d80,
// Proj_SpawnEffect 0x00466e50, Proj_SpawnFromFortress 0x00467050,
// Proj_SpawnFromComponent 0x004671d0, Proj_SpawnSubMunition 0x00467380.
// Common ground, all read THIS session (pack asm + Ghidra decompiles):
//  * the relink at the head of each spawner (00466d85-00466db4, 00467055-00467084,
//    004671d5-00467205, 00467385-004673b5) and the CALL 0x00467020 at 00466e59:
//    [ESI+8] (activeHead) is ALWAYS deref'd (00466d9c-00466d9f) - it is a pointer to the
//    list's head slot; +0000 = next, +0004 = prev (the unlink writes prev+0 and next+4).
//  * Proj_NetRegister 0x00419e70 (Ghidra THIS session): with g_NetSession_574644 == 0 the
//    whole body collapses to self+0x214 (isLocal) = param1; the id table / rate-timer /
//    timeGetTime paths all sit behind that gate, so the net arms stay unreachable here
//    (0x00466e50's sub-id alloc 0x004070c0 and send 0x00402b60 likewise, both behind
//    g_NetSession_574644 at 00466e8a/00466ed1).
//  * SoundSetChannelPos 0x005223c0 (Ghidra THIS session): derefs mgr+0x394 (channel table,
//    entry stride 0x1C, index (short)cue) BEFORE its gates, so the manager is pinned with
//    an embedded zeroed table; DAT_005ef064 = 1 and g_SoundEnabled (0x00544eac,
//    globals.h:1061) = 0 stop it at the deepest reachable gate - no sound object, no
//    g_pCameraController_5bde80 deref. Cues kept -1 or 0..0x40.
//  * Proj_InitFromArchetype is entered at the ORIGINAL 0x00466a90 on BOTH sides (the
//    rebuilt spawners call the RE_FUNC VA and the selftest installs no hooks), so each
//    spawner fixture also pins the 0x005bb558 model descriptor and seeds the 1998 rand.
// ===========================================================================

// Shared relink fixture: aux[0] is the active-list head slot, the fake node lives at
// byte 0x20 of the aux area (aux is a uint32_t * -> index 8; a "aux + 0x20" pointer
// arithmetic slip put it past the buffer and every relink unlinked into the guard page).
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

// Pin the PROJ_MODEL_DESCS (0x005bb558) entry the modelId indexes: 0x004599d0 with
// desc+0x0C == 0 returns desc itself, and the caller's MOV EAX,[EAX] (00466b4c) then
// yields desc+0x00 = the test model.
static void st_pin_model_desc(const ProjArchetype *arch, ProjModelData *mdl)
{
    uint8_t *desc = PROJ_MODEL_DESCS + (int)arch->modelId * 0x20;
    for (int i = 0; i < 8; i++)
        *(uint32_t *)(desc + i * 4) = 0;
    *(void **)(desc + 0x00) = mdl;
}

// Archetype fields the original InitFromArchetype derefs or indexes unsafely.
static void st_setup_arch(ProjArchetype *arch, re_st_ctx &st, int allowGuided)
{
    arch->modelId = (allowGuided && st.range(0, 3) == 0) ? (int8_t)0x3c
                                                         : (int8_t)st.range(0, 30);
    arch->animChannel = (int8_t)st.range(0, 16);       // FSTP [ESI+EAX*4+0xa4] (00466cc1)
    arch->soundCue = (int16_t)(st.range(0, 2) == 0 ? -1 : (int)st.range(0, 0x40));
    for (int i = 0; i < 3; i++)                        // +0x80/0x84/0x88 periods
        *(uint32_t *)((uint8_t *)arch + 0x80 + i * 4) =
            st.range(0, 1) ? (1u << st.range(0, 5)) : st.rand();
}

typedef void(__attribute__((thiscall)) *SpawnWorld_t)(CProjectile *, ProjArchetype *,
                                                      const Vec3f *, uint8_t *);
// 0x00466d80 thiscall(self, arch, pos, ent), RET 0xC (00466e29/00466e47). Sound gate:
// cue != -1 (00466dd4) AND self+0x214 != 0 (00466de0 - NetRegister just stored 1 there).
// ent == 0 -> ownerId(+0x10C) = 0xff (00466e19); else ownerId = ent[0x174] | 0x10
// (00466e2c/00466e3c); both paths zero +0x114/+0x110 (00466e01-0d) and +0x1C0.
RE_SELFTEST(0x00466d80, "Proj_SpawnFromWorldEntity", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    uint8_t *posb = (uint8_t *)st.buf(2, 0x40);        // +0x20 aux: head slot / fake node
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint8_t *ent = (uint8_t *)st.buf(4, 0x180);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(posb, 0x0c);
    st.fill(mdl, 0x0e);
    st.fill(ent, 0x178);
    mdl->frames = st_float_mix(st, -8, 8);
    st_seed_crt_rand(st);
    st_setup_arch(arch, st, 0);
    st_pin_model_desc(arch, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    const Vec3f *pos = (const Vec3f *)posb;
    st.call<SpawnWorld_t>(self, arch, pos, st.range(0, 1) ? ent : (uint8_t *)0);
}

typedef void(__attribute__((thiscall)) *SpawnEff_t)(CProjectile *, ProjArchetype *,
                                                    const Vec3f *, CFortress *, int32_t);
// 0x00466e50 thiscall(self, arch, pos, f, netId), RET 0x10 (00467017). Arms reached with
// g_NetSession_574644 pinned 0: netId != 0 -> Proj_NetRegister(self,0,netId) only
// (00466e7b-0x00466e85); netId == 0 -> the else at 00466ec6: NetRegister(self,1,0), the
// 00466ed1/00466eda session gates skip the send, then cue != -1 (00466ef5) and either the
// fortress-rotation block (f != 0, 00466f08-00466fb4: two FastMath_Cos 0x004ada30 pairs on
// f+0x20C plus f+0x1FC/0x294/0x200 and pos - the results go only to the sound call, they
// never touch memory, so the x87 shape cannot diverge visibly) or the plain copy
// (f == 0, 00466fb6-00466fbb). Tail: ownerId = f ? f[0x12D] : 0xFF, +0x118 = f and
// +0x50 = f+0x2C when f != 0 (00466ffe-07), +0x110/+0x114/+0x1C0 = 0.
// NOT reachable here: the sub-id arm 00466e97-00466ec1 (0x004070c0 + a live session) and
// the send 00466ee7-ef (0x00402b60 on f+0x4728); both need a real CNetWorldSyncManager.
RE_SELFTEST(0x00466e50, "Proj_SpawnEffect", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    uint8_t *posb = (uint8_t *)st.buf(2, 0x40);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    CFortress *fort = (CFortress *)st.buf(4, 0x6800);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(posb, 0x0c);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    // fortress fields the rotation block reads; the rest stays zero (sub-id fields
    // +0x472C/0x4730 are behind the session gate, never read here)
    fort->heading = st_float_mix(st, -20, 20);
    fort->posX = st_float_mix(st, -2000, 2000);
    fort->posY = st_float_mix(st, -2000, 2000);
    fort->posZ = st_float_mix(st, -2000, 2000);
    fort->ownerId = (int8_t)st.range(0, 0x30);
    st_seed_crt_rand(st);
    st_setup_arch(arch, st, 0);
    st_pin_model_desc(arch, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    const Vec3f *pos = (const Vec3f *)posb;
    CFortress *f = st.range(0, 3) == 0 ? (CFortress *)0 : fort;
    int32_t netId = st.range(0, 2) == 0 ? (int32_t)st.range(1, 0x7fff) : 0;
    st.call<SpawnEff_t>(self, arch, pos, f, netId);
}

typedef void(__attribute__((thiscall)) *SpawnFort_t)(CProjectile *, ProjArchetype *,
                                                     CFortress *, const Vec3f *);
// 0x00467050 thiscall(self, arch, f, pos), RET 0xC. Sound gate is cue only (004670a4,
// NO isLocal test, unlike 0x00466d80). f+0x1D7C bit 8 -> damage = 0x47C35000 (004670d7-e0);
// f+0x2E0 bit 0x100000 -> maxAge = __ftol(maxAgeTicks * 0x53c41c) via CALL 0x005283d0
// (004670fd-0x00467114, the CRT __ftol; the int16 value is always exact, no NaN window);
// else maxAge = MOVSX word[arch+8] (0046711c). The +0x2E0 read at 004670ea is UNGUARDED:
// f == 0 faults (kept non-NULL so the case set stays informative). Guided arm
// (modelId == 0x3C, 00467126): count f+0x1D4 drawn 0..8 with the dup-scan 00467147
// sometimes matching self; the write f+0x1B4[n] stays inside the buffer (n < 8).
// Proj_CountShot (00467179) is pinned off through g_GameStats_5bc4a8 = 0.
RE_SELFTEST(0x00467050, "Proj_SpawnFromFortress", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    uint8_t *posb = (uint8_t *)st.buf(2, 0x40);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    CFortress *fort = (CFortress *)st.buf(4, 0x6800);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(posb, 0x0c);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    st.fill((uint8_t *)fort + 0x100, 0x200);            // includes +0x12D ownerId
    fort->flags1d7c = st.rand();                        // bit 8 arm (004670d7)
    fort->flags2e0 = st.rand();                         // bit 0x100000 arm (004670f6)
    int n = (int)st.range(0, 8);
    fort->guidedCount = n;                              // 00467136 CMP 8 / JLE arms
    for (int i = 0; i < 8; i++)
        fort->guided[i] = (i < n) ? (st.range(0, 3) == 0 ? self : (CProjectile *)0)
                                  : (CProjectile *)0;
    st_seed_crt_rand(st);
    st_setup_arch(arch, st, 1);
    st_pin_model_desc(arch, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<SpawnFort_t>(self, arch, fort, (const Vec3f *)posb);
}

typedef void(__attribute__((thiscall)) *SpawnComp_t)(CProjectile *, ProjArchetype *,
                                                     CFortressComponent *, const Vec3f *);
// 0x004671d0 thiscall(self, arch, component, pos), RET 0xC. Component fields (asm
// 00467244-00467326): +0x3F0 -> self+0x114 sourceFort, +0x3F4 -> self+0x110 ownerFort
// (the +0x2E0 read at 00467283 is UNGUARDED -> +0x3F4 must be a real fortress buffer),
// +0x3F9 -> ownerId byte, +0x130 = 1 / +0x134 = component (00467316-1c) and the target
// block copied from component+0x410 (REP MOVSD 5 dwords at 00467326). Same
// +0x1D7C-bit8 / +0x2E0-bit0x100000 / modelId 0x3C guided / stats-off structure as
// 0x00467050.
RE_SELFTEST(0x004671d0, "Proj_SpawnFromComponent", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    uint8_t *posb = (uint8_t *)st.buf(2, 0x40);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    CFortressComponent *comp = (CFortressComponent *)st.buf(4, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(5, 0x6800);
    uint8_t *sndMgr = (uint8_t *)st.buf(6, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(posb, 0x0c);
    st.fill(mdl, 0x0e);
    st.fill((uint8_t *)comp + 0x3e0, 0x50);             // +0x3F0..0x3F9 and +0x410 target
    mdl->frames = st_float_mix(st, -8, 8);
    comp->fortress = st.range(0, 1) ? fort : (CFortress *)0;   // +0x3F0 (never deref'd here)
    comp->ownerFortress = fort;                         // +0x3F4, deref'd at 00467283
    st.fill((uint8_t *)fort + 0x100, 0x200);
    fort->flags1d7c = st.rand();
    fort->flags2e0 = st.rand();
    int n = (int)st.range(0, 8);
    fort->guidedCount = n;
    for (int i = 0; i < 8; i++)
        fort->guided[i] = (i < n) ? (st.range(0, 3) == 0 ? self : (CProjectile *)0)
                                  : (CProjectile *)0;
    st_seed_crt_rand(st);
    st_setup_arch(arch, st, 1);
    st_pin_model_desc(arch, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<SpawnComp_t>(self, arch, comp, (const Vec3f *)posb);
}

typedef void(__attribute__((thiscall)) *SpawnSub_t)(CProjectile *, ProjArchetype *,
                                                    CProjectile *, const Vec3f *);
// 0x00467380 thiscall(self, arch, parent, pos), RET 0xC. Inherits from parent
// (004673f4-004674ef): +0x114 <- parent+0x114, +0x110 <- parent+0x110 (its +0x2E0 read at
// 00467431 IS guarded by TEST/JZ at 0046742d - so parent+0x110 may be 0 and the maxAge
// half then keeps the InitFromArchetype value), +0x10C <- parent+0x10C, and the source
// (parent+0x130, 5 dwords, 004674dc) plus target (parent+0x11C, 5 dwords, 004674ef)
// blocks. The guided arm (00467472-0x004674b9) uses self+0x110 (== parent's), so the same
// count/dup fixture applies when it is the fortress buffer.
RE_SELFTEST(0x00467380, "Proj_SpawnSubMunition", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    uint8_t *posb = (uint8_t *)st.buf(2, 0x40);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    CProjectile *parent = (CProjectile *)st.buf(4, sizeof(CProjectile));
    CFortress *fort = (CFortress *)st.buf(5, 0x6800);
    uint8_t *sndMgr = (uint8_t *)st.buf(6, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(posb, 0x0c);
    st.fill(mdl, 0x0e);
    st.fill(parent, sizeof(CProjectile));
    mdl->frames = st_float_mix(st, -8, 8);
    parent->sourceFort = st.range(0, 1) ? fort : (CFortress *)0;
    parent->ownerFort = st.range(0, 3) == 0 ? (CFortress *)0 : fort;   // the TEST/JZ arm
    st.fill((uint8_t *)fort + 0x100, 0x200);
    fort->flags1d7c = st.rand();
    fort->flags2e0 = st.rand();
    int n = (int)st.range(0, 8);
    fort->guidedCount = n;
    for (int i = 0; i < 8; i++)
        fort->guided[i] = (i < n) ? (st.range(0, 3) == 0 ? self : (CProjectile *)0)
                                  : (CProjectile *)0;
    st_seed_crt_rand(st);
    st_setup_arch(arch, st, 1);
    st_pin_model_desc(arch, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<SpawnSub_t>(self, arch, parent, (const Vec3f *)posb);
}

// ===========================================================================
// M136q chunk 3 (session 523): 0x00467550 / 0x0046ab40 / 0x00469e20 /
// 0x0046aea0 / 0x0046ae40. All asm quoted below is the pack dump of THIS
// session. PROJ_ARCHETYPES (0x005acc70) is all-zero in the static image
// (Ghidra read_memory 0x005b02a0 THIS session: the table is filled at game
// load), so real indices give a safe all-zero archetype (modelId 0, animChannel
// 0, soundCue 0, periods 0). kDepositSparkArch_54a9b8 holds indices 88/88/89/90
// for every group (read_memory 0x0054a9b8 THIS session).
// ===========================================================================

typedef void(__attribute__((thiscall)) *SpawnVel_t)(CProjectile *, ProjArchetype *,
                                                    const Vec3f *, const Vec3f *);
// 0x00467550 thiscall(self, arch E+0x4, pos E+0x8, vel E+0xc), RET 0xC.
// Proj_SpawnEffect(self, arch, pos, 0, 0) (00467563), then THREE RAW DWORD
// copies vel[arg3] -> self+0x154/158/15c (00467572-00467585) and
// self->gravity = [arch+0x28] via self+0x144 re-loaded after the call
// (0046757c/00467588-8b -> +0x17c). Fixture = the 0x00466e50 one (522).
RE_SELFTEST(0x00467550, "Proj_SpawnWithVelocity", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    uint8_t *posb = (uint8_t *)st.buf(2, 0x40);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint8_t *velb = (uint8_t *)st.buf(4, 0x10);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(posb, 0x0c);
    st.fill(mdl, 0x0e);
    st.fill(velb, 0x0c);               // raw-copied: sNaN/Inf patterns stay bit-exact
    mdl->frames = st_float_mix(st, -8, 8);
    st_seed_crt_rand(st);
    st_setup_arch(arch, st, 0);
    st_pin_model_desc(arch, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    st.call<SpawnVel_t>(self, arch, (const Vec3f *)posb, (const Vec3f *)velb);
}

typedef void(__attribute__((thiscall)) *Scatter_t)(CProjectile *, CFortressComponent *);
// 0x0046ab40 thiscall(self, gun), RET 4 (0046ac44). The old "Crt_Rand hangs"
// comment is DEAD (Crt_Rand deterministic since f44a2659; st_seed_crt_rand above).
// fv = (kF_100 - gun[0x5bc]) * kF_0_01, x gun[0x3f4] ? [owner+0x1bb8], x
// kScatterScale[gun[0x184]] (0046ab76 FLD [EDX*4+0x54aaa8] - unsign-checked index,
// the table is .data image bytes on both sides), x kF_0_2 if gun[0x3f0]->0x2e0 &
// 0x80000 (that read at 0046ab7d is UNGUARDED: +0x3F0 must be a buffer); then
// per axis (r = (Crt_Rand() & 0x1ff) - 0x100, three CALL 0x005283a0 at
// 0046ab97/abd0/0046ac09): vel = fv*vel_old * (r * kF_1_512) + vel_old, each
// FSTP dword to +0x154/158/15c.
RE_SELFTEST(0x0046ab40, "ApplyAccuracyScatter", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    CFortressComponent *comp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(2, 0x6800);
    st.fill(self, sizeof(CProjectile));
    st.fill((uint8_t *)comp + 0x180, 8);            // +0x184 scatter-table index
    st.fill((uint8_t *)comp + 0x5b8, 0x10);         // +0x5bc accuracy float
    comp->fortress = fort;                          // +0x3F0, deref'd 0046ab70/7d
    comp->ownerFortress = st.range(0, 1) ? fort : (CFortress *)0;   // +0x3F4 guard 0046ab66
    *(int32_t *)((uint8_t *)comp + 0x184) = (int32_t)st.range(0, 11);
    *(float *)((uint8_t *)comp + 0x5bc) = st_float_mix(st, -100.0f, 100.0f);
    fort->flags2e0 = st.rand();                     // 0x80000 arm (0046ab7d)
    *(float *)((uint8_t *)fort + 0x1bb8) = st_float_mix(st, 0.0f, 2.0f);
    st_seed_crt_rand(st);
    st.call<Scatter_t>(self, comp);
}

// 0x00469e20 thiscall(self, gun E+0x4, aim E+0x8, out E+0xc), RET 0xC. No callees
// except Crt_Rand (00469e98). out = *aim raw (00469e2e-3e); early-return arms:
// arch[0x144]+0x04 & 0x400000 (00469e47) or arch+0x01 == 5 (00469e54). gun != 0:
// range = PROJ_SKILL_DECOY[gun+0x184] (00469e78; table image: ff ff ff 0 0 0 0 ff
// ff 0 0 1f at 0x0054aa78 - read_memory THIS session), >>2 if gun->fortress
// (+0x3F0, UNGUARDED [EDX+0x2e0] read at 00469e72)+0x2e0 & 0x80000; range == 0 ->
// return. gun == 0: range = 0xff. r = (Crt_Rand() + range) & range; rsq = round32(r*r)
// (00469ec3 FSTP). Walk g_pObjListA_5acc40 by +0x000 (00469f53): a node counts when
// q[0x144]->[0x01] == 5 (00469ed5) and C0( dx80*dxF + dz80*dz80 , rsq ) - the
// FST [ESP+0x28] rounded-dx product chain is exactly what x87expr shows and the
// rebuilt body keeps (00469ef1/ef9); best-so-far via FCOM [ESP+0x24] / FSTP
// (00469f28/f4b), found-priority first-wins then strictly-closer (TEST BL +
// 00469f2e). out xyz = best only when BL != 0 (00469f5d).
RE_SELFTEST(0x00469e20, "Proj_ApplyDecoyAttraction", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    CFortressComponent *comp = (CFortressComponent *)st.buf(2, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(3, 0x6800);
    uint8_t *aimb = (uint8_t *)st.buf(4, 0x20);     // aim +0x00, out +0x10
    CProjectile *q1 = (CProjectile *)st.buf(5, sizeof(CProjectile));
    CProjectile *q2 = (CProjectile *)st.buf(6, sizeof(CProjectile));
    ProjArchetype *qarch = (ProjArchetype *)st.buf(7, sizeof(ProjArchetype));
    Vec3f *aim = (Vec3f *)aimb, *out = (Vec3f *)(aimb + 0x10);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(q1, sizeof(CProjectile));
    st.fill(q2, sizeof(CProjectile));
    st.fill((uint8_t *)qarch, 4);
    st.fill(aimb, 0x18);
    self->arch = arch;                              // +0x144
    arch->flags = st.rand();                        // 0x400000 arm
    arch->modelId = (int8_t)(st.range(0, 3) == 0 ? 5 : st.range(0, 30));
    // the walk chain: never a cycle, terminates, arch pointers inside buffers
    q1->arch = qarch; q2->arch = qarch;
    q1->next = st.range(0, 1) ? q2 : (CProjectile *)0;
    q2->next = (CProjectile *)0;
    q2->prev = (CProjectile *)0;
    qarch->modelId = (int8_t)(st.range(0, 1) ? 5 : 4);   // the == 5 filter (00469ed5)
    comp->fortress = fort;                          // +0x3F0 deref'd 00469e66/72
    *(int32_t *)((uint8_t *)comp + 0x184) = (int32_t)st.range(0, 11);  // skill/decoy idx
    fort->flags2e0 = st.rand();                     // 0x80000 SAR arm
    g_pObjListA_5acc40 = st.range(0, 2) == 0 ? (CProjectileOrEffect *)0 : q1;
    st_seed_crt_rand(st);
    st.call<ProjDecoyFn>(self, st.range(0, 3) == 0 ? (CFortressComponent *)0 : comp,
                         aim, out);
}

typedef void(__attribute__((thiscall)) *SpawnPart_t)(CProjectile *, int32_t, float,
                                                     uint32_t, float, int32_t, const float *);
// 0x0046aea0 thiscall(self, tmplIdx E+0x4, p1 E+0x8, p2bits E+0xc, p3 E+0x10,
// spreadIdx E+0x14, mat E+0x18), RET 0x18. Row = (float *)(&0x0054aae0[idx*0x1C] + 2):
// five floats f6..f10 (0046aebc-aee MOVs from [EAX*1 + 0x54aae0..f0]; the 0x54aae0
// region is image .data, values 2.0 0.7 0.5 0.2 0.1 per row - read_memory THIS
// session). mat != 0: raw v = (p1, p2bits, p3) (0046aef0-08). mat == 0: two_f6 =
// FSTP-rounded f6+f6 into [ESP+0x44] (0046af0e-10, reloaded by FMUL [ESP+0x44] at
// af34/af5c), v.x/v.z = (rand&0xff)*kF_1_512 * two_f6 + p - f6 (four Crt_Rand
// draws at af14/af44 before the spawn). Then Proj_SpawnEffect(self, PROJ_ARCHETYPES
// + tmplIdx*0x9C, &v, 0, 0) (0046af8b), self+0x1b4 = 0, then five more draws
// (&3 animStep scatter, &0xff vel.y between table f7/f8, &0xff +/-FCHS vel.x/vel.z
// around the rounded (f9-f10) FSTP at 0046affc), and for mat != 0 the matrix rotate
// (three rows, FADDP pairing per the pack listing) and gravity = arch[+0x28] raw
// (0046b0fa-0104). tmplIdx 0..71 stays inside the (all-zero) archetype table.
RE_SELFTEST(0x0046aea0, "SpawnParticleSpread", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    uint8_t *posb = (uint8_t *)st.buf(1, 0x40);     // relink aux + the v on stack
    ProjModelData *mdl = (ProjModelData *)st.buf(2, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0xC00);
    float *mat = (float *)st.buf(4, 0x30);          // read up to [EDI + 0x28] (0046b096)
    st.fill(self, sizeof(CProjectile));
    st.fill(mdl, 0x0e);
    st.fill((uint8_t *)mat, 0x2c);                  // random matrix incl. NaN rows
    mdl->frames = st_float_mix(st, -8, 8);
    int32_t tmpl = (int32_t)st.range(0, 71);
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + tmpl, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    st.call<SpawnPart_t>(self, tmpl, st_float_mix(st, -50, 50), st.rand(),
                         st_float_mix(st, -50, 50), (int32_t)st.range(0, 5),
                         st.range(0, 2) == 0 ? (const float *)0 : mat);
}

typedef void(__attribute__((fastcall)) *Burst_t)(uint32_t group, int32_t count, float p1,
                                                 uint32_t p2, float p3, int32_t idx,
                                                 uint32_t mat);
// 0x0046ae40 fastcall(ECX = group, EDX = count), stack p1..mat, RET 0x14 (0046ae9c).
// Per iteration: Crt_Rand (0046ae4e), g_EffectFree head checked AFTER the draw
// (0046ae53-5e: head == 0 -> return), lookup = kDepositSparkArch[(r&3) + group*4]
// (table = 88/88/89/90 four times, read_memory THIS session -> all-zero real
// archetypes), then the vec3 (p1, p2bits, p3) staged via SUB ESP,0xc (0046ae71-83)
// and SpawnParticleSpread(head, lookup, ..., idx, mat) (0046ae8e). The head nodes
// must form a pop-able chain: relink 0x00467020 (dumped THIS session) does
// prev ? *prev = next, so prev must be the &g_EffectFree slot itself for the pop.
// Observed (session 523): 46 of 400 cases fault IDENTICALLY on both sides inside
// the 1998 chain at 0x00466cb7 (`FLD dword ptr [EDX + 0xa]` = the model frames
// read in Proj_InitFromArchetype, decomp/strat_all.asm line 133112); the state
// before the fault matched on every such case (same policy as the documented
// both-side fault cases of 0x00466620 / 0x00431b30).
RE_SELFTEST(0x0046ae40, "ParticleSpawnBurst", 400)
{
    CProjectile *n1 = (CProjectile *)st.buf(0, 0x22C);
    CProjectile *n2 = (CProjectile *)st.buf(1, 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(2, 0x100);   // aux+16 (dword) lives inside
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0xC00);
    float *mat = (float *)st.buf(5, 0x30);
    st.fill(mdl, 0x0e);
    st.fill((uint8_t *)mat, 0x2c);
    mdl->frames = st_float_mix(st, -8, 8);
    CProjectileOrEffect *gh = (CProjectileOrEffect *)(uintptr_t)&g_EffectFree;
    n1->next = n2; n1->prev = gh; n1->activeHead = (CProjectileOrEffect **)(aux + 16);
    n2->next = (CProjectileOrEffect *)0; n2->prev = gh;
    n2->activeHead = (CProjectileOrEffect **)(aux + 16);
    aux[16] = 0;
    g_EffectFree = (CProjectileOrEffect *)n1;       // 0-count arm still draws nothing
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + 88, mdl);   // modelId 0 for 88/89/90
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    st.call<Burst_t>((uint32_t)st.range(0, 3), (int32_t)st.range(0, 3),
                     st_float_mix(st, -50, 50), st.rand(), st_float_mix(st, -50, 50),
                     (int32_t)st.range(0, 5),
                     st.range(0, 2) == 0 ? 0u : (uint32_t)(uintptr_t)mat);
}

typedef void(__attribute__((thiscall)) *Life_t)(CProjectile *);
// 0x00469840 thiscall(self), RET. isLocal(+0x214)==0 -> only Proj_StepAnimation
// (004699cb via 004699c9). Expire arm (00469852): NOT(C3(expireAge,0)) and NOT
// (C0(FILD age, expireAge)) -> A/B effect block; otherwise (0046992c) the
// maxAgeTicks(arch+8, WORD) != 0 && age(+0x19c) > maxAge(+0x1a0) block, which
// writes g_EffectResult_574cb8 = 10 unconditionally (00469953), the expireEffect
// arch[+0x60] (MOVSX index into PROJ_ARCHETYPES[e]) spawn gated on
// collisionFlags(+0x148) & g_ExpireFlagMask (0046995d) and arch+0x74 payload ->
// ExecuteSpecialPayload 0x0046c840. PINNED OFF: arch->payload = 0 - that callee
// is a later M136q chunk and its damage/net arms are not fixtureable from here
// (skip rows 0x0046d1d0 explain the same blocker).
// The A/B block: EDI = g_EffectFree; SpawnEffect(EDI, PROJ_ARCHETYPES+76*0x9C
// = 0x005afac0, &self->pos, 0, 0) (0046989c), raw copies EDI+0x160.. = self
// prevPos, EDI+0x154.. = self vel, +0x178 prevVelY, +0x17c gravity
// (004698a1-004698ef), then RELOAD g_EffectFree (004698f5) - relink 0x00467020
// popped the head (prev = the head slot variable), so the second call gets the
// next node (0x005afb5c = PROJ_ARCHETYPES+77*0x9C). pendingDestroy(+0x1c0)=1.
// StepAnimation (004699e0, dump THIS session): switch MOVSX byte arch+0x40 over
// 6 cases, all calling 0x00469b10 with self+0x188..0x198 (step/min/max/loops)
// and MOVSX channel arch+0x41 - the channel indexes self+0xa4[chan] so it is
// pinned 0..16 (same rule as st_setup_arch.animChannel); case 2/3-mode reads
// self+0x0A0 model +0x0a (Ghidra 0x00469b10 THIS session) -> model pinned.
// The expire archetypes are the all-zero table entries 76/77 -> modelId 0.
RE_SELFTEST(0x00469840, "Proj_UpdateLifetime", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    ProjModelData *mdl = (ProjModelData *)st.buf(2, 0x20);
    CProjectile *fx1 = (CProjectile *)st.buf(3, 0x22C);
    CProjectile *fx2 = (CProjectile *)st.buf(4, 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(5, 0x100);   // activeHead slot lives at aux+16 (dword)
    uint8_t *sndMgr = (uint8_t *)st.buf(6, 0xC00);
    st.fill(self, sizeof(CProjectile));
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    self->arch = arch;
    self->model = mdl;                              // 0x00469b10 case-2 deref +0x0a
    self->subObj = 0;
    arch->animMode = (int8_t)(int)st.range(0, 12) - 3;  // switch arms incl. negative/default
    arch->animChannel = (int8_t)st.range(0, 16);    // self+0xa4[chan] bound
    arch->maxAgeTicks = (int16_t)st.range(0, 20);
    arch->expireEffect = (int8_t)(st.range(0, 2) == 0 ? 0 : (76 + (int)st.range(0, 1)));
    arch->payload = 0;                              // 0x0046c840 gated off (see above)
    arch->soundCue = 0;
    // the effect free-list head: 0, one node (pop -> 0), or a two-node chain
    CProjectileOrEffect *gh = (CProjectileOrEffect *)(uintptr_t)&g_EffectFree;
    fx1->prev = gh; fx1->activeHead = (CProjectileOrEffect **)(aux + 16); aux[16] = 0;
    fx2->next = (CProjectileOrEffect *)0; fx2->prev = gh;
    fx2->activeHead = (CProjectileOrEffect **)(aux + 16);
    fx1->next = st.range(0, 1) ? (CProjectileOrEffect *)fx2 : (CProjectileOrEffect *)0;
    g_EffectFree = st.range(0, 2) == 0 ? (CProjectileOrEffect *)0 : (CProjectileOrEffect *)fx1;
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + 76, mdl);
    st_pin_model_desc(PROJ_ARCHETYPES + 77, mdl);
    if (arch->expireEffect)
        st_pin_model_desc(PROJ_ARCHETYPES + (int)arch->expireEffect, mdl);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    st.call<Life_t>(self);
}

typedef void(__attribute__((thiscall)) *FireComp_t)(CProjectile *, CFortressComponent *,
                                                    const Vec3f *, const Vec3f *);
// 0x00469f80 thiscall(self, comp E+0x4, pos E+0x8, aim E+0xc), RET 0xC (body
// comment G0223 already records the four epilogue/scatter arms; re-read against
// the pack asm THIS session and unchanged: dispatch is MOVSX byte [arch+0x03],
// ty==3 -> 0046a034, ty==2 -> 0046a04f, ty==1 -> 0046a074, else 0046a19d - all
// POP EDI;POP ESI;ADD ESP,0x18;RET 0xC, scatter only on the ty==1 tail 0046a198).
// Fixture: comp->def = a 0x230 buffer (projType228 -> archetype index, +0x48 word
// 0x23 skips ClampTargetPoint 0046a07a), comp->fortress/ownerFortress = a fort
// buffer (flags1d7c bit 0x20000 + def[0x228]==0x0c -> kSpecialWeaponArch =
// PROJ_ARCHETYPES + 0x618 = index 10, 00469fb2), and the TARGET archetype table
// entry is written by this test (.data image, both sides read the same bytes):
// unk_03 = ty arm, modelId 0/5, speed +0x2c, gravity +0x28, attract +0x1c,
// +0x30 min-flight clamp, +0x34 vy scale. Beam_AddBeam 0x00470ad0 scans
// g_BeamSlots_5b1248 (0x800 B, slot+4 = active: first zero slot breaks, Ghidra
// THIS session) and writes slot[10..18] ftol(duration) - the table is zeroed
// before every call here. ClampTargetPoint 0x00440c00 (Ghidra THIS session)
// reads comp+0x5c4/0x5b4/0x5b8/0x54c->def+0xdc/0xe0/0x1bc/0x1c8..0x1d8/0x200 and
// comp+0x3f0->fort+0x2e0 (UNGUARDED) - all inside buffers. Decoy walk:
// g_pObjListA_5acc40 pinned 0 (the loop is covered by its own test above).
RE_SELFTEST(0x00469f80, "FireComponentWeapon", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    CFortressComponent *comp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
    CFortress *fort = (CFortress *)st.buf(2, 0x6800);
    uint8_t *def = (uint8_t *)st.buf(3, 0x240);
    uint8_t *posb = (uint8_t *)st.buf(4, 0x40);     // relink aux + pos
    ProjModelData *mdl = (ProjModelData *)st.buf(5, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(6, 0xC00);
    uint8_t *aimb = (uint8_t *)st.buf(7, 0x20);
    st.fill(self, sizeof(CProjectile));
    st.fill(def, 0x230);
    st.fill(posb, 0x0c);
    st.fill(aimb, 0x0c);
    st.fill(mdl, 0x0e);
    st.fill((uint8_t *)comp + 0x180, 8);            // +0x184 decoy skill
    st.fill((uint8_t *)comp + 0x3e0, 0x50);         // +0x3F0..0x3F9, +0x410 target
    st.fill((uint8_t *)comp + 0x5b0, 0x20);         // +0x5b4/5b8/5c4 floats
    st.fill((uint8_t *)fort + 0x100, 0x200);        // +0x20c heading, +0x2e0 flags
    mdl->frames = st_float_mix(st, -8, 8);
    int special = st.range(0, 3) == 0;
    int aidx = special ? 10 : (int)st.range(0, 20);
    if (!special && aidx == 12) aidx = 7;           // else def[0x228] 0x0c would lie
    if (special) fort->flags1d7c |= 0x20000u;
    else         fort->flags1d7c &= ~0x20000u;
    def[0x228] = special ? 0x0c : (int8_t)aidx;
    // 0x23 ALWAYS: skips ClampTargetPoint 0x00440c00 (0046a07a). Session 523's
    // -Together run, case 225: the component-lane rebuild of 0x00440c00 stores
    // one v component 1 ULP off the 1998 value (beam slot byte at 0x005b1258:
    // original b9 vs rebuilt b8) -> clamp coverage belongs to that function's
    // own test, not here (RE_NOTES "Session 523", FABLE_QUEUE row Q76).
    *(uint16_t *)(def + 0x48) = 0x23;
    ProjArchetype *ta = PROJ_ARCHETYPES + aidx;
    ta->unk_03 = (uint8_t)st.range(0, 3);           // 0046a023 dispatch byte
    ta->modelId = (int8_t)(st.range(0, 1) ? 0 : 5);
    ta->flags = st.rand();                          // 0x400000 decoy early return
    ta->maxAgeTicks = (int16_t)st.range(0, 50);
    ta->speed = st_float_mix(st, 0.5f, 8.0f);       // 00469fee FDIV divisor
    ta->gravity = st_float_mix(st, -5.0f, 5.0f);    // 0046a177 C3 arm
    ta->attract = st_float_mix(st, -10.0f, 10.0f);  // +0x1c vel.y (ty 2/3)
    ta->animMode = 0; ta->animChannel = 0; ta->soundCue = 0;
    ta->expireEffect = 0; ta->payload = 0; ta->collisionMask = st.rand();
    *(float *)((uint8_t *)ta + 0x30) = st_float_mix(st, 0.0f, 50.0f);
    *(float *)((uint8_t *)ta + 0x34) = st_float_mix(st, -2.0f, 2.0f);
    comp->def = (CComponentDef *)def;               // +0x54c
    comp->fortress = fort;                          // +0x3F0 (ClampTargetPoint gate)
    comp->ownerFortress = fort;                     // +0x3F4 (scatter, scatter)
    *(int32_t *)((uint8_t *)comp + 0x184) = (int32_t)st.range(0, 11);
    uint32_t *beam = (uint32_t *)(uintptr_t)g_BeamSlots_5b1248;
    for (int i = 0; i < 0x200; i++) beam[i] = 0;    // free slot 0 arm, both sides
    g_pObjListA_5acc40 = (CProjectileOrEffect *)0;  // decoy walk inert here
    st_seed_crt_rand(st);
    st_pin_model_desc(ta, mdl);
    st_setup_relink(self, (uint32_t *)posb, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<FireComp_t>(self, comp, (const Vec3f *)posb, (const Vec3f *)aimb);
}

typedef void(__attribute__((thiscall)) *Phys_t)(CProjectile *);
// 0x004675a0 thiscall(self), RET. Raw slot copies FIRST (004675a3-004675d5):
// +0x158 prevVelY <- vel.y(+0x158)? no: MOV EAX,[ESI+0x158]; MOV [ESI+0x178],EAX
// = prevVelY(+0x178) = vel.y(+0x158); then pos(+0x16c/170/174) -> prevPos
// (+0x160/164/168) all raw dwords (the C F32_Copy / Vec3f assignment mirrors
// them - body re-read vs asm THIS session, agrees). isLocal(+0x214) != 0 ->
// CALL 0x00467620 (004675df); else CALL 0x0041a5f0 with g_TickInFrame - that
// callee's FIRST statement is *(g_NetSession_574644 + 4) (Ghidra THIS session),
// so without a real session the ghost arm faults on both sides; isLocal is
// pinned != 0 and the ghost arm is not covered by this test. The send gate
// (004675f4-00467619) needs g_NetSession != 0 -> pinned 0, dead.
// 0x00467620 (the physics step whose old I80 skip row cited live-list walks):
// the session-522 pins make those lists empty - g_pObjListA_5acc40, the combat
// free head 0x005acc50, the entity list 0x00574c80 and both effect lists are 0,
// the archetype comes from a BUFFER (physicsType +0x02 drawn 0..12 incl. the
// 1/6 sub-munition arms, free-pool 0 -> no spawn), target/source blocks zeroed
// so the targeting callees stay inert, and Crt_Rand is seeded.
RE_SELFTEST(0x004675a0, "Proj_UpdatePhysicsStep", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, sizeof(CProjectile));
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, sizeof(ProjArchetype));
    ProjModelData *mdl = (ProjModelData *)st.buf(2, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0xC00);
    st.fill(self, sizeof(CProjectile));
    self->collisionFlags = 0;                       // physics default arm never ORs flags in
    st.fill(arch, sizeof(ProjArchetype));
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    // physicsType PINNED 0 -> the 0x00467620 switch falls to its JA-default arm
    // (MOVSX, DEC, CMP 0xb, JA; projectile.cpp:481/1036): integration + common
    // tail only. Session 523's -Together run, case 397: the rebuilt switch arms
    // differ from the 1998 code in self+0x148 collisionFlags -> the type arms
    // stay for the 0x00467620 audit chunk (same file, later M136q chunk).
    arch->physicsType = 0;
    arch->collisionMask = 0;
    arch->modelId = 5;                              // not 8/0x15: tail posture block skipped
    arch->flags = st.rand();
    arch->speed = st_float_mix(st, -8.0f, 8.0f);
    arch->gravity = st_float_mix(st, -5.0f, 5.0f);
    arch->attract = st_float_mix(st, -10.0f, 10.0f);
    arch->f20 = st_float_mix(st, -20.0f, 20.0f);
    arch->f24 = st_float_mix(st, -20.0f, 20.0f);
    arch->maxAgeTicks = (int16_t)st.range(0, 50);
    arch->hazardRadius14 = st_float_mix(st, 0.0f, 100.0f);
    arch->soundCue = 0;
    arch->animMode = 0; arch->animChannel = 0; arch->expireEffect = 0; arch->payload = 0;
    for (int i = 0; i < 3; i++)                     // +0x80/84/88 check periods
        *(uint32_t *)((uint8_t *)arch + 0x80 + i * 4) =
            st.range(0, 1) ? (1u << st.range(0, 5)) : 0u;
    self->subObj = 0; self->buf0fc = 0; self->buf104 = 0;
    self->ownerFort = 0; self->sourceFort = 0; self->attachedFort = 0;
    self->parentMatrix = 0;
    // target(+0x11C)/source(+0x130) blocks (5 dwords each, 00467326 REP MOVSD x5):
    // zeroed -> the targeting callees of 0x00467620 stay inert
    for (int i = 0; i < 5; i++) {
        *(uint32_t *)((uint8_t *)self + 0x11c + i * 4) = 0;
        *(uint32_t *)((uint8_t *)self + 0x130 + i * 4) = 0;
    }
    self->arch = arch; self->model = mdl;           // AFTER the raw block writes
    self->isLocal = (int32_t)st.range(1, 3);        // ghost arm faults w/o session (see above)
    self->netId = (int32_t)st.range(0, 0x400);      // +0x218 (net id, unused gated 0)
    g_TickInFrame = (int32_t)st.range(0, 5);
    g_TicksThisFrame = (int32_t)st.range(0, 10);
    g_pObjListA_5acc40 = (CProjectileOrEffect *)0;
    RE_GLOBAL(CProjectileOrEffect *, 0x005acc50) = (CProjectileOrEffect *)0;
    g_pEntityListHead_574c80 = (CFortress *)0;
    g_EffectFree = (CProjectileOrEffect *)0;
    RE_GLOBAL(CProjectileOrEffect *, 0x005acbd8) = (CProjectileOrEffect *)0;
    st_seed_crt_rand(st);
    st_pin_model_desc(arch, mdl);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<Phys_t>(self);
}

typedef void(__thiscall *ChunkFx_t)(CProjectile *, int32_t, uint32_t, uint32_t, uint32_t,
                                    float, int32_t, const float *);
// 0x0046b430 thiscall(self, arch, xraw, yraw, zraw, size, idx, mat), RET 0x1c (0046b6d1).
// Table rows read THIS session (Ghidra read_memory 0x0054aad8 len 56): the kSpreadRow
// 0x0054aad8 rows 0/1 = {lo=1, hi=2, floats 2.0,0.7,0.75,0.2,0.1} (stride 0x1C); the
// chunk float row 0x0054aae0+idx*0x1C feeds t0..t4 (tb[0..4]). The spawn archetype is
// the REAL PROJ_ARCHETYPES entry arch: kChunkArchBase 0x0054a9a8 = {53,57,61} (dumped
// THIS session) and FloatstoneBurst adds cnt 0..3, so the range 53..64 is exercised;
// the static image is zero there (session 523) -> modelId 0, soundCue 0 != -1 (gate
// pinned), maxAge 0. Crt_Rand x6 (pinned deterministic). The mat arm reads 11 floats
// at EDI+0x00..0x28 (0046b646..0046b6a9) and rewrites vel.x/y/z (the pack body's
// FST-slot rotation chain 0046b606..0046b6b9). Tail: +0x17c := [[self+0x144]+0x28]
// (0046b6bc) - self+0x144 is set by the Proj_SpawnEffect 0x00466e50 callee (pinned
// fixture: relink aux + model desc + sound gate + session/stats 0).
// PINNED OFF: the f=0 (net-proxy) arm inside Proj_SpawnEffect and the x/z-random arm
// when mat != 0 - those live in the callee, not this function.
RE_SELFTEST(0x0046b430, "Proj_SpawnChunkEffect", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(1, 0x100);
    ProjModelData *mdl = (ProjModelData *)st.buf(2, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0xC00);
    float *mat = (float *)st.buf(4, 0x30);
    st.fill(self, 0x22C);
    st.fill(mdl, 0x0e);
    st.fill((uint8_t *)mat, 0x2c);
    mdl->frames = st_float_mix(st, -8, 8);
    self->arch = PROJ_ARCHETYPES + 53;          // pre-set; callee overwrites +0x144
    st_seed_crt_rand(st);
    int32_t ar = (int32_t)st.range(53, 64);
    st_pin_model_desc(PROJ_ARCHETYPES + ar, mdl);
    st_setup_relink(self, aux, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<ChunkFx_t>(self, ar,
                       st.rand(), st.rand(), st.rand(),   // raw float bits (incl NaN/Inf)
                       st_float_mix(st, -20, 20), (int32_t)st.range(0, 1),
                       st.range(0, 2) == 0 ? (const float *)0 : mat);
}

typedef void(__thiscall *HexSurf_t)(CFortress *, int32_t, float, float, float);
// 0x0046b6e0 thiscall(self = CFortress *, archIdx, x, y, z), RET 0x10 (0046b797/0046b7b5).
// c1 = kF_2_51 * kF_Half and c2 = 2*c1 come from image constants; v.y = y - kF_m0_1b
// single FSTP (0046b70e..0046b732 chain re-read THIS session from the pack asm:
// FLD y / FSUB [0x0053c4c0] sits BEFORE the FXCH, so y-(-0.1) is stored first and the
// r-chain for v.x continues on ST - the pack body matches that order). Crt_Rand x2.
// isActive(+0x4700)==0 arm (0046b766 JZ -> 0046b79a): PUSH 0 / archIdx / &v with
// ECX = [fort+0x4728], CALL CNetEntityProxy_SendUnsequencedEffect_28 0x00402ab0.
// Ghidra THIS session: its FIRST statement is `if (*(this+8) == 0) return 1;` -> with
// +0x4728 pointing at a zeroed in-fortress proxy (fort+0x4730; +8 at fort+0x4738
// forced 0) the callee touches NO net state and the arm is headless-safe. The
// connected leg (proxy+8 != 0 -> opcode table + CNetTransport_SendPacketByPeerMask)
// stays runtime-only. isActive!=0 -> +0xe4: NULL arm
// tails out (0046b770 JZ) after computing v; non-NULL -> Proj_SpawnEffect(e4,
// PROJ_ARCHETYPES+archIdx, &v, fort, 0) with the pinned callee fixture. archIdx 60..69:
// all-zero image entries, unused by the other tests in this file.
RE_SELFTEST(0x0046b6e0, "SpawnHexSurfaceEffect", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, 0x6800);
    CProjectile *e4 = (CProjectile *)st.buf(1, 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(2, 0x100);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0xC00);
    st.fill((uint8_t *)fort, 0x6800 > 0x472C ? 0x6800 : 0x472C);
    st.fill(e4, 0x22C);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    fort->heading = st_float_mix(st, -20, 20);
    fort->posX = st_float_mix(st, -2000, 2000);
    fort->posY = st_float_mix(st, -2000, 2000);
    fort->posZ = st_float_mix(st, -2000, 2000);
    if (st.range(0, 2) == 0) {                    // 1/3 of cases: net-proxy arm (0046b79a)
        fort->isActive = 0;
        *(uint8_t **)((uint8_t *)fort + 0x4728) = (uint8_t *)fort + 0x4730;
        *(uint32_t *)((uint8_t *)fort + 0x4738) = 0;   // proxy+8 == 0 -> callee returns 1
    } else {
        fort->isActive = (int32_t)st.range(1, 3);      // +0x4728 never dereffed here
    }
    int32_t ar = (int32_t)st.range(60, 69);
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + ar, mdl);
    st_setup_relink(e4, aux, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    *(void **)((uint8_t *)fort + 0xe4) =
        st.range(0, 1) ? (void *)e4 : (void *)0;
    st.call<HexSurf_t>(fort, ar,
                       st_float_mix(st, -50, 50), st_float_mix(st, -50, 50),
                       st_float_mix(st, -50, 50));
}

typedef void(__attribute__((fastcall)) *WorldVel_t)(int32_t, uint32_t, float, float, float,
                                                    uint32_t, uint32_t);
// 0x0046b7c0 fastcall(ECX = idx, EDX unused), stack x(E+0x4),y(E+0x8),z(E+0xc),p4,p5,
// RET 0x14 (0046b8df). g_EffectFree head (0046b7d2): NULL -> tail after the constant
// store; else Proj_SpawnEffect(head, PROJ_ARCHETYPES+idx, &v, 0, 0) - the head node
// must be pop-able (prev = &g_EffectFree slot, session 523 rule). The tail gate reads
// (int8)[PROJ_ARCHETYPES + idx*0x9c + 0x03] == 2: 0046b8a3 MOVSX EAX,[ESI + 0x5acc73]
// with ESI = idx*0x9c, and 0x5acc73 - PROJ_ARCHETYPES(0x5acc70) = +0x03 (M145-17: the
// old body wrote entry+0x73 - wrong field, arm never ran). Only with the gate byte 2:
// vel.y := arch+0x1c (0046b8af [ESI+0x5acc8c]), vel.x := p4, vel.z := p5 RAW and
// +0x17c := 0 (0046b8b5..cf), on the object EDI = [0x005acbe8] = g_EffectFree.
// idx 100..103: PROJ_ARCHETYPES entries in the image-zeroed region (session 523
// verified 0x005b02a0 area zero; entry 100 = 0x005B0980), unused by other tests here;
// entry byte +0x03 is written per case and RESTORED to 0 at the end of the body so the
// image state stays as every other test found it. v.y clamped to 1.0 unless
// (y > 1 ordered) - 0046b856 FCOMP kF_One / TEST AH,0x41 JZ-skip. Crt_Rand x3.
RE_SELFTEST(0x0046b7c0, "SpawnWorldSpaceWithVel", 400)
{
    CProjectile *n1 = (CProjectile *)st.buf(0, 0x22C);
    CProjectile *n2 = (CProjectile *)st.buf(1, 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(2, 0x100);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0xC00);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    int32_t idx = (int32_t)st.range(100, 103);
    uint8_t *arch03 = (uint8_t *)PROJ_ARCHETYPES + idx * 0x9C + 0x03;  // 0046b8a3 gate byte
    *(uint8_t *)arch03 = (uint8_t)(st.range(0, 1) ? 2 : 0);
    CProjectileOrEffect *gh = (CProjectileOrEffect *)(uintptr_t)&g_EffectFree;
    n1->next = n2; n1->prev = gh; n1->activeHead = (CProjectileOrEffect **)(aux + 16);
    n2->next = (CProjectileOrEffect *)0; n2->prev = gh;
    n2->activeHead = (CProjectileOrEffect **)(aux + 16);
    aux[16] = 0;
    g_EffectFree = st.range(0, 3) == 0 ? (CProjectileOrEffect *)0
                                       : (CProjectileOrEffect *)n1;
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + idx, mdl);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    st.call<WorldVel_t>(idx, st.rand(),
                        st_float_mix(st, -50, 50), st_float_mix(st, -2, 3),
                        st_float_mix(st, -50, 50), st.rand(), st.rand());
    *(uint8_t *)arch03 = 0;                     // leave the table as found (zeros)
}

typedef void(__attribute__((fastcall)) *Stone_t)(uint32_t, int32_t, uint32_t, uint32_t,
                                                 uint32_t, float, uint32_t);
// 0x0046b120 fastcall(ECX = type, EDX = idx), stack p1(E+0x4),p2,p3,amount(E+0x10),
// matrix(E+0x14), RET 0x14 (0046b422). Group arms type 0x10000/0x20000/0x40000 add
// amount to the float counters 0x005acbbc/0x005acc04/0x005acc20 (FST rounded 0046b256/
// 1d8/157, C0(acc,thr) returns while acc < thr or NaN) and accumulate g_5b1220 (only
// 0x10000) or g_5b1224 (both other groups), then zero the counter. The kChunkLimits
// table (0x00589920, rows at +0x00/+0x10/+0x20, four floats each, +0x08 = threshold)
// is ALL ZERO in the image (Ghidra read_memory 0x00589920 len 96 THIS session) so the
// body's fixed .data is not a dependency: the test WRITES per-case float values there
// and the counters before calling (writable .data, only the two M136q floatstone
// functions read them). iv2 = row[idx][0] + FastMath_RandomMod(hi-lo); rows 0/1 =
// {1,2} read THIS session -> iv2 = 1; ratio = sumv/L[3] (FDIV 0046b2ee; L[3] = 0 ->
// inf -> ftol INT_MIN -> JLE tail arm), scale arm iv2*ratio with L[3] >= 2 keeps the
// loop <= 20 iterations. rem slot E-0x24 seeded from the RELOADED arg slot (0046b1ad
// MOV [ESP+0x44],EAX then 0046b2c9) - that reload is why sumv is volatile in the body.
// Loop per chunk: rem==0/NaN returns (0046b34b C3), size chain one 80-bit expression
// FST'd once (x87expr shape in the body comment), size > rem clamp (0046b38e C0/JNZ),
// cnt = count(size >= L[j]) - 1 clamped (0046b3b8..cf), then Proj_SpawnChunkEffect(
// g_pProjectileList_5acc28, kChunkArchBase_54a9a8[group=0x54a9a8 {53,57,61}]+cnt, ...).
// PINNED: type never outside the three arms - the JNZ tail (0046b147) reaches
// FDIV [ESP+0x30] with the L/row slots never written (original reads its own
// uninitialised stack slots; the rebuilt body keeps tidx = 0 + zero L[] as the
// fixed-value stand-in, so an UNINIT probe would fire on the 1998 side alone).
// g_pProjectileList_5acc28 node: relink aux + model desc (archetype 53..64 all-zero)
// + sound gate; callee Proj_SpawnChunkEffect armed above (same fixture rules).
RE_SELFTEST(0x0046b120, "FloatstoneBurst", 400)
{
    CProjectile *p = (CProjectile *)st.buf(0, 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(1, 0x100);
    ProjModelData *mdl = (ProjModelData *)st.buf(2, 0x20);
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0xC00);
    float *mat = (float *)st.buf(4, 0x30);
    st.fill(p, 0x22C);
    st.fill(mdl, 0x0e);
    st.fill((uint8_t *)mat, 0x2c);
    mdl->frames = st_float_mix(st, -8, 8);
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + 53, mdl);   // entries 53..64: modelId 0
    st_setup_relink(p, aux, st);
    st_pin_sound_gate(st, sndMgr);
    p->arch = PROJ_ARCHETYPES + 53;                 // callee overwrites +0x144 anyway
    g_pProjectileList_5acc28 = p;
    // The three group tables (row*0x10 + j*4); j==2 is the threshold slot as well.
    // BOUNDS ARE THE TEST DESIGN: st_float_mix's raw-bit tail can make the accumulator
    // ~1e37; with a NEGATIVE threshold the acc >= thr test continues, sumv ~ 1e37 and
    // iv2 = ftol(1 * sumv/L3) becomes ~2e9 -> the 0046b347..0046b415 chunk loop runs
    // for minutes (observed: both sides "time-out (3 s)", and the partial vel writes
    // at loop midpoint made one run look like a 1-ULP g_5b1224 FAIL). L[3] therefore
    // never gets raw bits (0 or 2..40 only, so a positive sumv scales by at most ~x50),
    // and amount/counter/threshold raw garbage keeps |ftol(iv2*ratio)| small or pushes
    // it negative (ftol out-of-range -> INT_MIN -> the 0046b341 JLE tail arm).
    for (int g = 0; g < 3; g++) {
        float *row = (float *)(uintptr_t)(0x00589920 + g * 0x10);
        row[0] = st.range(0, 1) ? 0.0f : st_float_mix(st, -10.0f, 10.0f);
        row[1] = st.range(0, 1) ? 0.0f : st_float_mix(st, -10.0f, 10.0f);
        row[2] = st_float_mix(st, -50.0f, 50.0f);            // threshold (gate arm both ways)
        row[3] = st.range(0, 1) ? 0.0f : (float)st.range(2, 40);  // ratio divisor: never raw
    }
    // amount/pre-counter stay plain integers so |sumv| <= 50 and the scaled loop count
    // <= ~25*iv2max; NaN/Inf/threshold arms come from the raw limit and counter rows.
    RE_GLOBAL(float, 0x005acbbc) = (float)(int32_t)st.range(0, 10);
    RE_GLOBAL(float, 0x005acc04) = (float)(int32_t)st.range(0, 10);
    RE_GLOBAL(float, 0x005acc20) = (float)(int32_t)st.range(0, 10);
    RE_GLOBAL(float, 0x005b1220) = st_float_mix(st, -20.0f, 20.0f);
    RE_GLOBAL(float, 0x005b1224) = st_float_mix(st, -20.0f, 20.0f);
    uint32_t type = (uint32_t)(0x10000u << (int)st.range(0, 2));
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<Stone_t>(type, (int32_t)st.range(0, 1), st.rand(), st.rand(), st.rand(),
                     (float)(int32_t)((int32_t)st.range(0, 50) - 10),
                     st.range(0, 2) == 0 ? 0u : (uint32_t)(uintptr_t)mat);
}

typedef void(__attribute__((thiscall)) *Payload_t)(CProjectile *);
// 0x0046c840 thiscall(self), plain RET (0046c8d2/980/d176...). kind = MOVSX byte
// arch+0x74; DEC/CMP 6/JA dispatch table 0x0046d180 (kind 0 / 8 / 0xFF -> return).
// Case-by-case kind+phase plan (each unsafe callee arm PINNED by the phase gate):
//  kind 1 (phase 1): def(+0x548) vec count 1..3, data[i] -> comp buffers; loop
//    re-loads the vec each round and stores ftol(arch+0x78) (exact -1000..1000 float,
//    CALL 0x005283d0) at comp+0x43c (0046c8a4..c8; count == cached n so the
//    past-end NULL store of 0046c8b7 never fires).
//  kind 2 (phase 1): vec count 0 -> 0046c903 JLE return (the ApplyDirectDamageAtHex
//    0x0049ccb0 / PROJ_ARCHETYPES+72 spawn loop is the damage lane, pinned).
//  kind 3/5 (phase 2): the CMP 3 / CMP 1 gates return (hex-grid + damage/net callees).
//  kind 4 (phase 1): def+0x440 := ftol(arch+0x78) (0046cd77..7f).
//  kind 6 (phase 3): g_TargetFortress_574ca8 = my fort buffer with +0x4700 != 0
//    (host arm): +0x16c field16c (0 -> clear +0x190/194 first), ftol(arch+0x20) ->
//    +0x16c, then vel.x/z * arch+0x1c / arch+0x2c (arch+0x2c may be 0 -> inf, the
//    FSTP keeps it) + accumulators (asm 0046ce9f..ed THIS session). The CLIENT arm
//    0046cefb calls CGameEntity_SendVelocityImpulse_12 -> pinned (+0x4700 never 0).
//  kind 7 (phase 0 -> pendingDestroy=1 at 0046d16c; phase 10 -> walk
//    g_pObjListB_5acc08 chain of my buffers: +0x214 != 0, (cArch flags XOR selfArch
//    flags) & 0xF0000 == 0, c+0x1b4 >= self+0x1b4 (else the FCOMP C0 skips), dist
//    dx*dx32 + dz*dz vs volatile bestDist (A956h shape in the body). best found ->
//    merge: +0x1b4 sums, thr row = kChunkLimits group of selfArch flags & 0xF0000
//    (PINNED to 0x10000/0x20000/0x40000 - the else arm uses bestDist's FLOAT BITS as
//    kChunkArchBase_54a9a8 index, an out-of-image read in retail too), cnt from the
//    thr compares, best->arch := PROJ_ARCHETYPES+(53/57/61+cnt <= 64, zero entries),
//    model slot ms = PROJ_MODEL_DESCS + selfArch->modelId(0): ms->table = desc[0] =
//    mdl != 0 and mdl[0] forced != 0 (else the loader==0 arm raises the fatal box -
//    0046d10d/0046d12f, NEVER from the selftest), best->model := ms->table[0] raw,
//    pendingDestroy. best == NULL -> self->age = 0 (0046d15e).
// g_pObjListB_5acc08 is RESTORED to 0 at body end (other tests must not see the chain).
RE_SELFTEST(0x0046c840, "ExecuteSpecialPayload", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    ProjArchetype *selfArch = (ProjArchetype *)st.buf(1, 0xA0);
    uint8_t *big = (uint8_t *)st.buf(2, 0x6800);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint8_t *def = big;                           // 0x550
    uint8_t *vec = big + 0x550;                   // +0x04 count, +0x08 data
    void **dataArr = (void **)(big + 0x560);
    uint8_t *comp0 = big + 0x570;                 // 3 x 0x450 (writes at +0x43c/+0x440)
    CProjectile *cand1 = (CProjectile *)(big + 0x1860);
    CProjectile *cand2 = (CProjectile *)(big + 0x1A8C);
    ProjArchetype *carch1 = (ProjArchetype *)(big + 0x1CB8);
    ProjArchetype *carch2 = (ProjArchetype *)(big + 0x1D58);
    uint8_t *fort = big + 0x1DF8;                 // 0x4800 (fields up to +0x4700)
    st.fill(self, 0x22C);
    st.fill((uint8_t *)selfArch, 0xA0);
    st.fill(big, 0x6800);
    st.fill(mdl, 0x0e);
    if (*(int32_t *)mdl == 0) *(int32_t *)mdl = 1;   // ms->table[0] != 0 (no fatal box)
    int32_t kind = (int32_t)st.range(1, 8);
    if (kind == 8) kind = -1;                      // byte 0xFF -> dispatch JA return
    selfArch->payload = (uint8_t)kind;
    selfArch->payloadF78 = (float)(int32_t)((int32_t)st.range(0, 2000) - 1000);   // ftol exact
    selfArch->f20 = (float)(int32_t)((int32_t)st.range(0, 400) - 200);
    selfArch->modelId = 0;
    selfArch->flags = (uint32_t)st.range(0, 2) == 0 ? 0x00010000u
                      : ((uint32_t)st.range(0, 1) ? 0x00020000u : 0x00040000u);
    self->arch = selfArch;
    self->ownerFort = (CFortress *)(uintptr_t)st.rand();
    switch (kind) {
    case 1: case 2: case 4:
        g_EffectResult_574cb8 = 1;
        g_ImpactDefObject_574cac = (CFortressComponent *)def;
        *(void **)(def + 0x548) = vec;
        *(int32_t *)(vec + 0x4) = kind == 2 ? 0 : (int32_t)st.range(1, 3);
        *(void **)(vec + 0x8) = dataArr;
        dataArr[0] = comp0; dataArr[1] = comp0 + 0x450; dataArr[2] = comp0 + 0x900;
        break;
    case 3: case 5:
        g_EffectResult_574cb8 = 2;                 // phase gate returns (callee arms pinned)
        break;
    case 6:
        g_EffectResult_574cb8 = 3;
        *(int32_t *)(fort + 0x4700) = (int32_t)st.range(1, 3);   // host arm (client callee off)
        *(int32_t *)(fort + 0x16c) = (int32_t)st.range(0, 2) == 0 ? 0 : (int32_t)st.rand();
        g_TargetFortress_574ca8 = (CFortress *)fort;
        break;
    case 7: {
        g_EffectResult_574cb8 = st.range(0, 1) ? (int32_t)st.range(11, 40) : 10;
        // (11..40: phase != 10 -> 0046d16c pendingDestroy; the gate is CMP 0xa so any
        //  other value takes the same arm)
        *(float *)((uint8_t *)self + 0x1b4) = (float)(int32_t)st.range(0, 40);
        CProjectile *chain = st.range(0, 2) == 0 ? (CProjectile *)0 : cand1;
        cand1->next = st.range(0, 1) ? cand2 : (CProjectile *)0;
        cand2->next = (CProjectile *)0;
        CProjectile *candArr[2] = { cand1, cand2 };
        int candN = cand1->next ? 2 : 1;
        for (int ci = 0; ci < candN; ci++) {
            CProjectile *c = candArr[ci];
            c->isLocal = (int32_t)st.range(1, 3);
            c->arch = (ci == 0) ? carch1 : carch2;
            *(uint32_t *)((uint8_t *)c->arch + 0x04) = selfArch->flags;  // XOR gate
            *(float *)((uint8_t *)c + 0x1b4) = (float)(int32_t)st.range(0, 40);
            *(float *)((uint8_t *)c + 0x16c) = st_float_mix(st, -20, 20);
            *(float *)((uint8_t *)c + 0x174) = st_float_mix(st, -20, 20);
        }
        g_pObjListB_5acc08 = chain;
        break;
    }
    default:                                        // dispatch return arm
        g_EffectResult_574cb8 = (int32_t)st.range(0, 40);
        break;
    }
    st_pin_model_desc(PROJ_ARCHETYPES + 53, mdl);   // modelId 0 for 53..64
    g_HexRow_574cb0 = (int32_t)st.range(0, 31);     // never reached (phase gates), keep tidy
    g_HexCol_574cb4 = (int32_t)st.range(0, 31);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<Payload_t>(self);
    g_pObjListB_5acc08 = (CProjectile *)0;          // leave the list slot as found
}

typedef uint32_t(__attribute__((thiscall)) *FortChk_t)(CProjectile *, uint32_t);
// 0x0046d7a0 thiscall(self, fortBits), RET 4. Walks g_pEntityListHead_574c80:
// +0x14 bit 0x10000000 (0046d7bb), kFortKindBit_558ef8[fort+0x24] & fortBits
// (0046d7cb), then sourceFort(+0x114) CMP (0046d7d4): fort == source needs
// collisionFlags bit 0x200 (0046d7e2 TEST AH,0x2) or the raycast is SKIPPED
// (0046d7f5 XOR ECX,ECX -> 0046d809 TEST/JZ 0046d82c), flag := (coll >> 0xa) & 1
// (0046d7ec); non-source (0046d7f9) takes bit >> 0xd and ALWAYS reaches the
// callee. CALL 0x0049c1d0 site (asm THIS session): PUSH ESI(flag) / PUSH EDX
// (LEA slot E-0x8 = hexOut) / PUSH EBP(self), MOV ECX,EDI (fortress!), RET 0xc
// (0046d816) - digest 957 correction confirmed.
// M145-16: the review row was TRUE (every arm took the skip). Now three arms
// (srcarm): source+0x200 clear (skip, the old behaviour), source+0x200 SET
// (0046d7e7 flag = coll>>10), NON-source (0046d7f9, self+0x114 = a junk address,
// flag = coll>>13); fortBits = g_adwBitMask_558ef8[kind] (table read THIS session:
// 1,2,4,8 at 0x00558ef8) so both filter gates pass whenever fort+0x14 bit is set.
// The raycast Fortress_RaycastHexGridAndShields 0x0049c1d0 (REBUILT in
// world.cpp:23353ff, decompiled THIS session) is made deterministic: history ring
// fort+0x434..0x4a8 pinned 0.0f with head fort+0x494 = 0..7 and age
// g_TickCounter - self->spawnTick in 1..8 (the 0 branch reads fort+0x1fc/200/20c,
// also pinned 0; de90/524 ring rule); angle pins keep every FastMath_Cos/ftol
// delta small so the step loop bounds at |coord delta| <= ~4 steps of 0.00439
// (0x0053cee8 read_memory THIS session; loop exits at param_3 < 0.0 = 0x0053ced0).
// Grids inside the 0x7800 fort buffer: hexFlags +0x5784 and the shield-projector
// list grid +0x1d88 all ZERO, heights +0x6784 = -100000.0f (never >= the height
// gate: local_38 = proj+0x170 - fort+0x294 = 130 vs 0x0053ced8 = 128.0 gate, so
// the flags/height legs RUN and fail on height) -> return 0 (no hit) both sides.
// Dome pretest off (fort+0x2e0 bit 4 = 0), proj+0x130 = 0 (shield-excl lookup
// short-circuit). STILL UNARMED below: the r==1/3/4 dispatch 0046d83e..0046d94f
// (needs a grid hit, then ApplyDirectDamageAtHex 0x0049ccb0 / AddHarvested-
// Resource 0x00402d60 / 0x0043c9a0 fixtures - separate line, see fixlog row).
RE_SELFTEST(0x0046d7a0, "Proj_CheckFortress3DHexGrid", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    uint8_t *fort = (uint8_t *)st.buf(1, 0x7800);
    st.fill(self, 0x22C);
    st.fill(fort, 0x7800);
    *(void **)(fort + 0x00) = 0;                       // single-node list
    *(uint32_t *)(fort + 0x14) =
        st.range(0, 1) ? ((uint32_t)st.rand() | 0x10000000u) : ((uint32_t)st.rand() & ~0x10000000u);
    const uint32_t kind = (uint32_t)st.range(0, 3);    // 0046d7c4 idx into the bit table
    *(uint32_t *)(fort + 0x24) = kind;
    g_pEntityListHead_574c80 = st.range(0, 3) == 0 ? (CFortress *)0 : (CFortress *)fort;
    const uint32_t srcarm = st.range(0, 2);            // M145-16: 0046d7d4/e5/0b arms
    uint32_t coll = (uint32_t)st.rand();
    if (srcarm == 0)
        self->sourceFort = (CFortress *)fort;          // skip arm (0046d7f5)
    else if (srcarm == 1) {
        self->sourceFort = (CFortress *)fort;
        coll |= 0x200u;                                // 0046d7e7 pass arm, flag = coll>>10
    } else
        self->sourceFort = (CFortress *)(uintptr_t)st.rand();   // non-source, flag = coll>>13
    self->collisionFlags = (int32_t)coll;
    // 0x0049c1d0 pins (asm/Ghidra THIS session; ring layout 0x434+idx*8 x/y,
    // 0x474+idx*4 angle, 0x494 head):
    for (int i = 0x434; i < 0x4ac; i += 4) *(uint32_t *)(fort + i) = 0;
    *(uint32_t *)(fort + 0x494) = (uint32_t)st.range(0, 7);
    *(uint32_t *)(fort + 0x20c) = 0;                   // angle (iVar4 == 0 branch too)
    *(uint32_t *)(fort + 0x1fc) = 0;
    *(uint32_t *)(fort + 0x200) = 0;
    *(float *)(fort + 0x294) = 0.0f;                   // posY -> local_38 = 130
    *(uint32_t *)(fort + 0x2e0) = (uint32_t)st.rand() & ~4u;   // dome pretest OFF
    for (int i = 0; i < 0x400; ++i) {                  // hexFlags: no wall anywhere
        *(uint32_t *)(fort + 0x5784 + i * 4) = 0;
        *(float *)(fort + 0x6784 + i * 4) = -100000.0f;// height gate: 130 <= -1e5 FALSE
        *(uint32_t *)(fort + 0x1d88 + i * 4) = 0;      // shield lists: empty cell
    }
    uint8_t *sp = (uint8_t *)self;                     // (element-sized self+N would fault)
    *(float *)(sp + 0x16c) = 1.0f;                     // segment end (ftol delta small)
    *(float *)(sp + 0x170) = 130.0f;
    *(float *)(sp + 0x174) = 1.0f;
    *(float *)(sp + 0x1ec) = 0.0f;                     // segment start
    *(uint32_t *)(sp + 0x1f0) = 0;
    *(uint32_t *)(sp + 0x1f4) = 0;
    const int32_t spawn = (int32_t)st.range(0, 20);
    self->spawnTick = spawn;                           // +0x204 (raycast age src)
    g_TickCounter = spawn + (int32_t)st.range(1, 8);   // age 1..8, ring index in 0..7
    g_TickInFrame = 0;
    *(uint32_t *)(sp + 0x130) = 0;                     // shield-excl source (iVar6)
    *(uint32_t *)(sp + 0x134) = 0;
    st.ret(st.call<FortChk_t>(self, g_adwBitMask_558ef8[kind]));
    g_TickCounter = 0;
    g_TickInFrame = 0;
}

typedef void(__attribute__((thiscall)) *CollUpd_t)(CProjectile *);
// 0x0046b8f0 thiscall(self), plain RET (0046c572). Arms exercised, everything unsafe
// PINNED: isLocal(+0x214) both ways (0046b907 JZ); collisionFlags bit 0 (0046b91b);
// fort sweep bit 0x1000: timer +0x1f8/+0x1fc both ways (fortCheckMs != 0 so the
// 0046b96d DIV never traps; the not-due arm takes 0046b94c JC 0046bcf5), and
// g_pEntityListHead_574c80 = 0 makes the bitfield rebuild (0046b9a7..) and the whole
// candidate/state-table/dome/mode switch inert (i184 stays 0 -> 0046ba39 JZ 0046bcc2
// pos-copy + spawnTick tail); i180(+0x180) drawn > 0xf sometimes to take the rebuild
// entry. Grid sweep bit 0x4000: timer +0x1e0/+0x1e4 both ways (Ms != 0),
// FK_PackPoint 0x004e0150 on integer x/z, arch->flags & 0xF0000 == 0 (the vtable-slot
// +0x10 cell tests of grids A/B are a later lane) and ALL FOUR GRIDS NULL
// (g_TerrainGrid/g_CollisionGridB_5b7520/C_5b74d0/D_5b74b8 = 0 -> every
// Grid_FindCell yields NULL, 0046be11/ea8/... walks the empty header only).
// Ground arm (hitFlag 0 && NOT(pos.y > 0), 0046c420..): lerp clip to y=0 all-80-bit
// one FSTP per coord (body x87 comments match the x87expr shape), then
// Proj_ImpactHitCommon(self, 8, kImpactMasks_54a9e8[8] = 0x800000 (dumped THIS
// session)): collisionFlags & 0x800000, expire byte arch+0x60 (0 or 1..90),
// g_EffectFree head pop-able chain (prev = &g_EffectFree slot, session 523 rule) ->
// Proj_SpawnEffect 0x00466e50 pinned fixture; arch->payload = 0 pins the
// ExecuteSpecialPayload call; bit 0x4000000 -> pendingDestroy.
// M145-46 (row 739 TRUE: list + all four grids NULL kept the fortress sweep, the
// mask/state loops and the grid-cell walk cold): 1/3 of the cases arm the
// fortress-list sweep (single memset-zero fortress: AABB match at kind radius 64,
// forced mask rebuild i180 = 0x10, timer +0x1fc = the 0x0054a8b8 tick-table due
// value, kind via +0x24 -> kFortKindBit_558ef8, then 0x0046de90 + the mode-switch
// table 0x54aa18 -> dome/hex/NarrowTop callees run inert on the zeroed fortress)
// and 1/3 arm two grid descriptors (g_TerrainGrid 0x005b7510 + g_CollisionGridC_
// 5b74d0) with a real sorted cell {key = FK_PackPoint 0x004e0150(pos.x, pos.z),
// 1 object} and a mock object whose vtable slot +0xc is the native recording
// stub below (hit/miss drawn; out = three dyadic floats; obj+0x34 gate for the
// 0x00464680 leg drawn). NOT reachable remains: grids 0x5b74b8/0x5b7520 (the
// 0x493250 + net block and the 4th cell loop), the vtable +0x10 cell tests
// (arch flags & 0xF0000 pinned 0) and the fortress r != 0 TriggerImpactEffects
// chain; the body was read IN FULL vs asm 0046b8f0..0046c572 in an earlier
// session and re-checked against the pack asm now.
namespace {
// thiscall(obj, proj+0x1d4, &pos, &out[3]) - the grid object's vtable slot +0xc
// collision test. w[5] = wantHit (pre-armed), w[6..8] out floats, w[9..11] the
// call record; both sides run the same native stub through the same vtable.
int32_t __attribute__((thiscall)) pc_GridObjCheck(uint8_t *self, void *seg,
                                                  float *pin, float *pout)
{
    uint32_t *w = (uint32_t *)self;
    w[9] = 0x43484B31u;                       // "1KHC": the slot ran
    w[10] = (uint32_t)(uintptr_t)seg;         // must be proj+0x1d4
    w[11] = pin ? *(const uint32_t *)pin : 0xFFFFFFFFu;
    if (w[5] && pout)
        for (int i = 0; i < 3; ++i) pout[i] = (float)(int32_t)w[6 + i];
    return (int32_t)w[5];
}
void pc_GridFixture(uint8_t *p, int32_t key, uint32_t wantHit,
                    int32_t ox, int32_t oy, int32_t oz, uint32_t flag34)
{
    uint32_t *d = (uint32_t *)p;
    d[0] = (uint32_t)(uintptr_t)(p + 8);      // desc {cells, count}
    d[1] = 1;
    d[2] = (uint32_t)key;                     // cell {key, nObj, objs}
    d[3] = 1;
    d[4] = (uint32_t)(uintptr_t)(p + 20);
    d[5] = (uint32_t)(uintptr_t)(p + 24);     // objs[0] = object
    d[6] = (uint32_t)(uintptr_t)(p + 88);     // obj+0x00 = vtable
    d[7] = d[8] = d[9] = d[10] = 0;
    d[11] = wantHit;                          // obj+0x14
    d[12] = (uint32_t)ox; d[13] = (uint32_t)oy; d[14] = (uint32_t)oz;
    d[15] = d[16] = d[17] = d[18] = 0;
    d[19] = flag34;                           // obj+0x34 (0x00464680 gate)
    for (int i = 0; i < 22; ++i) d[22 + i] = 0;
    d[22 + 3] = (uint32_t)(uintptr_t)&pc_GridObjCheck;  // vtable slot +0xc
}
} // namespace
RE_SELFTEST(0x0046b8f0, "CollisionUpdate", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, 0xA0);
    uint8_t *big = (uint8_t *)st.buf(2, 0x6800);
    CProjectile *n1 = (CProjectile *)big;
    CProjectile *n2 = (CProjectile *)(big + 0x22C);
    uint32_t *aux = (uint32_t *)(big + 0x458);
    ProjModelData *mdl = (ProjModelData *)(big + 0x558);
    uint8_t *sndMgr = big + 0x578;                    // 0xC00
    st.fill(self, 0x22C);
    st.fill((uint8_t *)arch, 0xA0);
    arch->flags = (uint32_t)st.rand() & ~0xF0000u;    // vtable cell-test arm pinned off
    arch->payload = 0;                                // payload callee pinned off
    arch->expireEffect = st.range(0, 3) == 0 ? 0 : (int8_t)st.range(1, 90);
    arch->modelId = 0; arch->soundCue = 0; arch->animChannel = 0;
    self->arch = arch;
    self->isLocal = st.range(0, 3) == 0 ? 0 : (int32_t)st.range(1, 3);
    uint32_t fl = 1u;                                  // bit 0: enter the pass
    if (st.range(0, 1)) fl |= 0x1000u;
    if (st.range(0, 1)) fl |= 0x4000u;
    if (st.range(0, 2) == 0) fl |= 0x800000u;          // ground-arm spawn gate (mask[8])
    if (st.range(0, 3) == 0) fl |= 0x4000000u;         // pendingDestroy tail
    self->collisionFlags = (int32_t)fl;
    self->i180 = (int32_t)st.range(0, 20);             // > 0xf takes the rebuild entry
    self->i184 = (int32_t)st.rand();
    self->fortCheckMs = (int32_t)(st.range(0, 3) == 0 ? 1u : st.range(1u, 0x7FFFFFFFu));
    self->fortCheckNext = (int32_t)st.rand();
    self->terrCheckMs = (int32_t)(st.range(0, 3) == 0 ? 1u : st.range(1u, 0x7FFFFFFFu));
    self->terrCheckNext = (int32_t)st.rand();
    self->pos.x = (float)(int32_t)((int32_t)st.range(0, 80) - 40);   // integer x/z for FK_PackPoint
    self->pos.y = st_float_mix(st, -8, 8);             // the <= 0 ground arm both ways
    self->pos.z = (float)(int32_t)((int32_t)st.range(0, 80) - 40);
    self->terrCheckPos.x = (float)(int32_t)((int32_t)st.range(0, 80) - 40);
    self->terrCheckPos.y = st_float_mix(st, -8, 8);
    self->terrCheckPos.z = (float)(int32_t)((int32_t)st.range(0, 80) - 40);
    self->prevPos.x = (float)(int32_t)((int32_t)st.range(0, 80) - 40);
    self->prevPos.y = (float)(int32_t)((int32_t)st.range(0, 80) - 40);
    self->prevPos.z = (float)(int32_t)((int32_t)st.range(0, 80) - 40);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    st.fill((uint8_t *)n1, 0x22C);
    st.fill((uint8_t *)n2, 0x22C);
    CProjectileOrEffect *gh = (CProjectileOrEffect *)(uintptr_t)&g_EffectFree;
    n1->next = n2; n1->prev = gh; n1->activeHead = (CProjectileOrEffect **)(aux + 16);
    n2->next = (CProjectileOrEffect *)0; n2->prev = gh;
    n2->activeHead = (CProjectileOrEffect **)(aux + 16);
    aux[16] = 0;
    g_EffectFree = (CProjectileOrEffect *)n1;
    g_pEntityListHead_574c80 = (CFortress *)0;
    RE_GLOBAL(uint32_t, 0x005b7510) = 0;               // g_TerrainGrid
    RE_GLOBAL(uint32_t, 0x005b7520) = 0;               // g_CollisionGridB_5b7520
    RE_GLOBAL(uint32_t, 0x005b74d0) = 0;               // g_CollisionGridC_5b74d0
    RE_GLOBAL(uint32_t, 0x005b74b8) = 0;               // g_CollisionGridD_5b74b8
    g_TickInFrame = (int32_t)st.range(0, 5);
    g_TickCounter = (int32_t)st.rand();
    g_GameMs = (int32_t)st.rand();
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + 1, mdl);       // modelId 0 for every zero entry
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    // M145-46: fortress-list / grid arms (see the header note).
    uint32_t due = *(uint32_t *)(uintptr_t)(0x0054a8b8u +
                     RE_GLOBAL(uint32_t, 0x00574cd0u) * 4u) + RE_GLOBAL(uint32_t, 0x005bd938u);
    uint32_t aarm = st.range(0, 2);           // 0 old all-NULL, 1 fort list, 2 grids
    if (aarm == 1) {
        uint8_t *gf = big + 0x1800;           // memset-zero fortress (callee-inert)
        memset(gf, 0, 0x4800);
        *(uint32_t *)(gf + 0x24) = (uint32_t)st.range(0, 3);   // kind -> kind bit
        *(float *)(gf + 0x1fc) = 0.0f;
        *(float *)(gf + 0x200) = 0.0f;
        *(float *)(gf + 0x1c1c) = 64.0f;      // AABB radius (proj pos is inside)
        *(float *)(gf + 0x1c20) = 64.0f;      // state-table codes
        *(float *)(gf + 0x298) = 32.0f;       // candidate best radius
        g_pEntityListHead_574c80 = (CFortress *)gf;
        self->collisionFlags = (self->collisionFlags | 0x1000) & ~0x200;  // 46d7a0 skip
        self->fortCheckMs = 1;
        self->fortCheckNext = (int32_t)due;   // sweep due right now
        self->i180 = 0x10;                    // force the mask rebuild
    } else if (aarm == 2) {
        auto FK = (int32_t(__attribute__((stdcall)) *)(float, float))(uintptr_t)0x004e0150;
        int32_t key = FK(self->pos.x, self->pos.z);
        pc_GridFixture(big + 0x1200, key, (uint32_t)st.range(0, 1), 4, 5, 6, 0u);
        pc_GridFixture(big + 0x1400, key, 1u, 40, 50, 60, (uint32_t)st.range(0, 1));
        RE_GLOBAL(uint32_t, 0x005b7510) = (uint32_t)(uintptr_t)(big + 0x1200);
        RE_GLOBAL(uint32_t, 0x005b74d0) = (uint32_t)(uintptr_t)(big + 0x1400);
        self->collisionFlags |= 0x4000;
        self->terrCheckMs = 1;
        self->terrCheckNext = (int32_t)due;
    }
    st.call<CollUpd_t>(self);
}

typedef void(__thiscall *Impact_t)(CProjectile *, uint32_t);
// 0x0046c590 thiscall(self, kindArg), RET 0x4 (0046c82d). kind := 2 when arch->flags
// (t[+0x04]) bit 0x800000 && phase == 1, or bit 0x1000000 && phase == 1 &&
// def(g_ImpactDefObject_574cac)+0x54c byte +0x3e & 7 == 3 (def buffer self-references
// +0x54c here); else kind = kindArg. mi = phase(+1 if g_pLastHitFortress_574ca8 ==
// self+0x110) indexes kImpactMasks_54a9e8 (values read THIS session: idx0 = 0,
// idx1..0xA = 0x10000..0x20000, idx0xB = 0): phase == 0 only enters with
// ownerFort == fort (mi 1). mask & collisionFlags(+0x148) gate the body (0046c60c JZ).
// iv7 = MOVSX byte arch+0x60+kind-1 (kind 1..4; kind 5/6 leave iv7 = 0 -> tail arm);
// bit 0x400 rerolls via FastMath_RandomMod(100) vs float arch+0x78 (keeps unless
// C0(rr, f78) clear, 0046c659..61). iv7 != 0 -> fort+0xe4 node (NULL = skip body,
// 0046c67b) else Proj_SpawnEffect / (fort+0x4700 == 0: net callee - PINNED OFF, keep
// +0x4700 != 0). iv7 == 0x41 && phase == 1 -> 0x4e; iv7 == 0x48 -> V.y -= 7
// (0046c72e..38 reload). Rotation: two FastMath_Cos on fort->heading, C FSTP'd to the
// arg1 slot BEFORE the second call (0046c6a7), S at 0046c6d0 - volatile floats per
// pack A956g. Particle arm (0046c79e): (iv7 != 0x41 ? 1 : 0) == phase i.e. iv7 != 65
// AND phase == 0 -> 4x Crt_Rand + kDepositSparkArch_54a9b8[r&3] (88/88/89/90, session
// 523) SpawnParticleSpread on the pop-able g_EffectFree chain (prev = head slot,
// session 523 rule); head turns NULL after 2 pops -> 3rd round breaks (0046c7d2).
// Tail: arch->payload (+0x74) = 0 PINNED (ExecuteSpecialPayload is a separate armed
// test); flags bit 0x4000000 -> +0x1c0 := 1.
RE_SELFTEST(0x0046c590, "TriggerImpactEffects", 400)
{
    uint8_t *big = (uint8_t *)st.buf(0, 0x8800);
    CProjectile *self = (CProjectile *)st.buf(1, 0x22C);
    ProjArchetype *arch = (ProjArchetype *)st.buf(2, 0xA0);
    // carve from big: fort, e4, n1, n2, aux, def(0x550), mdl, sndMgr
    CFortress *fort = (CFortress *)big;
    CProjectile *e4 = (CProjectile *)(big + 0x6800);
    CProjectile *n1 = (CProjectile *)(big + 0x6A2C);
    CProjectile *n2 = (CProjectile *)(big + 0x6C58);
    uint32_t *aux = (uint32_t *)(big + 0x6E84);
    uint8_t *def = big + 0x6F84;                 // 0x550: def+0x54c -> def itself
    ProjModelData *mdl = (ProjModelData *)(big + 0x74D4);
    uint8_t *sndMgr = big + 0x74F4;              // 0xC00 -> ends 0x80F4 < 0x8800
    st.fill(self, 0x22C);
    st.fill((uint8_t *)fort, 0x6800);
    st.fill(e4, 0x22C);
    st.fill((uint8_t *)arch, 0xA0);
    arch->payload = 0;                           // callee pinned off
    arch->payloadF78 = st_float_mix(st, 0.0f, 100.0f);
    arch->soundCue = 0;
    for (int k = 0; k < 4; k++)                  // iv7 source bytes 0..127 only
        *(uint8_t *)((uint8_t *)arch + 0x60 + k) =
            st.range(0, 3) == 0 ? 0 : (uint8_t)st.range(53, 100);
    fort->heading = st_float_mix(st, -20, 20);
    fort->posX = st_float_mix(st, -2000, 2000);
    fort->posY = st_float_mix(st, -2000, 2000);
    fort->posZ = st_float_mix(st, -2000, 2000);
    fort->isActive = (int32_t)st.range(1, 3);    // net-proxy arm pinned off
    *(void **)((uint8_t *)fort + 0xe4) = st.range(0, 1) ? (void *)e4 : (void *)0;
    *(void **)(def + 0x54c) = def;               // def[+0x3e] & 7 test inside own buffer
    def[0x3e] = (uint8_t)st.rand();
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    int32_t phase = (int32_t)st.range(0, 10);
    g_EffectResult_574cb8 = phase;
    g_ImpactDefObject_574cac = (CFortressComponent *)def;
    g_TargetFortress_574ca8 = fort;   // canonical name for the "last hit fortress" global
    self->arch = arch;
    self->ownerFort = st.range(0, 1) ? fort : (CFortress *)(uintptr_t)st.rand();
    CProjectileOrEffect *gh = (CProjectileOrEffect *)(uintptr_t)&g_EffectFree;
    n1->next = n2; n1->prev = gh; n1->activeHead = (CProjectileOrEffect **)(aux + 16);
    n2->next = (CProjectileOrEffect *)0; n2->prev = gh;
    n2->activeHead = (CProjectileOrEffect **)(aux + 16);
    aux[16] = 0;
    g_EffectFree = (CProjectileOrEffect *)n1;
    st_seed_crt_rand(st);
    st_pin_model_desc(PROJ_ARCHETYPES + 88, mdl);  // 88/89/90 and iv7 rows: modelId 0
    st_setup_relink(e4, aux, st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<Impact_t>(self, (uint32_t)st.range(1, 6));
}

// ===========================================================================
// M136q chunk 5 (session 525): 0x0046e5b0 Proj_CopyStateFrom, 0x0046e0e0
// Fortress_DestroyAttachedEffectsByMask, 0x0046e1b0 Fortress_DestroyAttached-
// HexEffectsByMask, 0x0046e2b0 Fortress_ConvertAttachedEffectsToWorldProjectiles.
// Body asm = the pack dump of THIS session; the four shared destroy callees were
// probed in Ghidra THIS session and are fixture-safe under pinned gates:
//  * Proj_NetUnregister 0x00419f80: the WHOLE body sits inside
//    `if (g_NetSession_574644 != 0)` -> pinned 0 it is a plain RET.
//  * CScriptVM_ClearProjectileReferences 0x004bad50: clears VM+0x110/+0x114 when
//    they equal the node, then walks the dword array VM+0xe4[0..VM+0xe8) -
//    a ZEROED VM buffer makes it a pure no-op.
//  * CAttackTarget_OnEntityDestroyed 0x00444300: writes only when the target's
//    type dword == 4 and obj == node; then copies node+0x16c/0x170/0x174 into
//    target+8/+0x0C/+0x10 (all inside the n3 buffer).
//  * CFortress_OnProjectileDestroyed 0x00435f80: component loop f+0x3d8c (pin 0),
//    scriptVM gate f+0x1b34 (pin 0), f+0x1ac/+0x1b0 compares, proj-array
//    f+0x1b4.. count f+0x1d4 (pin 0) -> only the two identity compares run.
// List layout (component.h:1757, CProjectileOrEffect 0x22C): +0x00 next,
// +0x04 prev, +0x08/+0x0C = POINTERS TO THE HEAD SLOT of the active/free list
// (a prev of &headSlot is the documented pseudo-node form). The destroy trio
// pushes the freed node onto the list at node+0x0C (0046e17e..95 / 0046e274..8b /
// 0046e4cc..e3), so prev may legally end up = the head-slot ADDRESS.
// ===========================================================================

typedef void(__attribute__((thiscall)) *CopyState_t)(CProjectileOrEffect *, CProjectileOrEffect *);
// 0x0046e5b0 thiscall(self, src), RET 4. Field-for-field verbatim vs the pack asm:
// REP MOVSD 0x3f dwords +0x10..+0x10C (0046e5b9-c7), +0xE8 = 0 (0046e5c9 = [EAX+0xd8]),
// the two heap blocks (count d+0x100 * 12 -> +0xFC 0046e5d3..; count d+0x108 * 4 ->
// +0x104 0046e610.., CRT_malloc 0x005230f0), then the single/inline-triple copies in
// the exact asm order (0046e64a..0046e8e4; +0x118 last, after the pops at 0046e8dc).
// M145-16: the review row was TRUE (both counts pinned 0). Armed: n1 = +0x100 * 12
// bytes -> malloc(0x005230f0) into +0xFC (0046e5d3..), n2 = +0x108 * 4 -> +0x104
// (0046e610..), n1/n2 in 0..3 - the 0 arm keeps the XOR-EAX NULL store (0046e5df /
// 0046e619). src's +0xFC/+0x104 point at pinned st.buf blocks (copy source, only
// read); the malloc'd DST blocks are per-run heap, so each pointer is recorded as
// "NULL iff count == 0", its content is compared dword-by-dword against the source
// block via st.ret (dword counts n*3 / n - the asm byte tail never runs, (n*12)&3
// and (n*4)&3 are always 0, Ghidra's dead `iVar2 = 0` loops), then the raw heap
// value is nulled in the compared dst buffer. The leaked malloc blocks (the copy
// never frees the old +0xFC - like the asm) fall under the SmartHeap st.ignore.
RE_SELFTEST(0x0046e5b0, "Proj_CopyStateFrom", 400)
{
    st.ignore(0x0056f920, 0x400);
    CProjectileOrEffect *self = (CProjectileOrEffect *)st.buf(0, 0x22C);
    CProjectileOrEffect *src  = (CProjectileOrEffect *)st.buf(1, 0x22C);
    uint32_t *sb1 = (uint32_t *)st.buf(2, 0x30);   // 3 dwords per n1 unit
    uint32_t *sb2 = (uint32_t *)st.buf(3, 0x20);   // 1 dword per n2 unit
    st.fill(self, 0x22C);
    st.fill(src, 0x22C);
    st.fill(sb1, 0x30);
    st.fill(sb2, 0x20);
    const uint32_t n1 = st.range(0, 3);            // 0046e5d3 count (n1*12 bytes)
    const uint32_t n2 = st.range(0, 3);            // 0046e610 count (n2*4 bytes)
    *(uint32_t *)((uint8_t *)src + 0x100) = n1;
    *(uint32_t *)((uint8_t *)src + 0x108) = n2;
    *(uint32_t *)((uint8_t *)src + 0xFC) = (uint32_t)(uintptr_t)sb1;
    *(uint32_t *)((uint8_t *)src + 0x104) = (uint32_t)(uintptr_t)sb2;
    st.call<CopyState_t>(self, src);
    uint32_t *d1 = *(uint32_t **)((uint8_t *)self + 0xFC);
    uint32_t *d2 = *(uint32_t **)((uint8_t *)self + 0x104);
    st.ret((d1 != 0) == (n1 != 0));                // malloc vs XOR-EAX arm
    st.ret((d2 != 0) == (n2 != 0));
    if (d1) for (uint32_t i = 0; i < n1 * 3; ++i) st.ret(d1[i] == sb1[i]);
    if (d2) for (uint32_t i = 0; i < n2; ++i) st.ret(d2[i] == sb2[i]);
    *(uint32_t *)((uint8_t *)self + 0xFC) = 0;     // per-run heap ptrs out of the
    *(uint32_t *)((uint8_t *)self + 0x104) = 0;    // compared dst buffer
}

// 0x0046e0e0 thiscall(fort, mask), RET 4. Walks fort+0x00d4; on a mask hit
// (node+0x144 -> arch+0x04 & mask, 0046e103-0c) runs the destroy chain then
// unlinks + pushes the node onto *freeHead at node+0x0C and steps EDX = the OLD
// +0x00 (0046e16c MOV EDX,EAX before the relink). NOT-reachable arms here:
typedef void(__attribute__((thiscall)) *FortKillMask_t)(CFortress *, uint32_t);
// the freeHead head-slot already pointing at another live node keeps everything
// in buffers; every node prev/next outside a buffer is pinned NULL so the
// 0046e16c..7b writes stay in-bounds.
RE_SELFTEST(0x0046e0e0, "Fortress_DestroyAttachedEffectsByMask", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, 0x6800);
    uint8_t *big = (uint8_t *)st.buf(1, 0x458);            // n1,n2 (0x22C each)
    CProjectileOrEffect *n1 = (CProjectileOrEffect *)big;
    CProjectileOrEffect *n2 = (CProjectileOrEffect *)(big + 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(2, 0x40);           // head slot + fake node at 0x20
    uint8_t *vm = (uint8_t *)st.buf(3, 0x200);             // left ZEROED: 0x004bad50 no-op
    ProjArchetype *arch = (ProjArchetype *)st.buf(4, 0xA0);
    CProjectileOrEffect *n3 = (CProjectileOrEffect *)st.buf(5, 0x22C);  // g_pObjListA
    st.fill((uint8_t *)fort, 0x6800);
    st.fill(big, 0x458);
    st.fill((uint8_t *)arch, 0xA0);
    st.fill((uint8_t *)n3, 0x22C);
    *(uint32_t *)((uint8_t *)fort + 0x4700) =
        st.range(0, 4) == 0 ? 0u : (uint32_t)st.range(1, 3);          // 0046e0e9 early RET arm
    *(void **)((uint8_t *)fort + 0x00) = 0;                           // single-fortress list
    *(uint32_t *)((uint8_t *)fort + 0x3d8c) = 0;                      // 0x00435f80 gates
    *(uint32_t *)((uint8_t *)fort + 0x1b34) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x1d4) = 0;
    *(void **)((uint8_t *)fort + 0x1ac) = 0;
    *(void **)((uint8_t *)fort + 0x1b0) = 0;
    *(void **)((uint8_t *)fort + 0x0d4) = st.range(0, 5) == 0 ? 0 : (void *)n1;  // 0046e0f7 arm
    n1->next = n2; n2->next = 0;
    n1->prev = st.range(0, 2) == 0 ? (CProjectileOrEffect *)0
                                   : (CProjectileOrEffect *)(aux + 8);  // writable fake node
    n2->prev = (CProjectileOrEffect *)0;
    aux[8] = 0; aux[9] = 0;
    n1->freeHead = (CProjectileOrEffect **)aux;           // 0046e17e (+0x0c)
    n2->freeHead = (CProjectileOrEffect **)aux;
    aux[0] = 0;                                           // step-to-NULL clean push
    n1->arch = arch; n2->arch = arch; n3->arch = arch;
    n3->next = 0;
    arch->flags = (uint32_t)st.rand();                    // 0046e109 test [arch+4],mask
    *(uint32_t *)((uint8_t *)n3 + 0x130) = st.range(0, 2) == 0 ? 4u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n3 + 0x134) = st.range(0, 2) == 0 ? (void *)n1 : (void *)st.rand();
    *(uint32_t *)((uint8_t *)n3 + 0x11c) = st.range(0, 2) == 0 ? 4u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n3 + 0x120) = st.range(0, 2) == 0 ? (void *)n2 : (void *)st.rand();
    g_pEntityListHead_574c80 = st.range(0, 3) == 0 ? (CFortress *)0 : fort;   // 0046e112/1a
    g_MissionScriptVM_5bdeac = vm;                        // 0046e12a
    g_pObjListA_5acc40 = n3;                              // 0046e136
    g_NetSession_574644 = 0;                              // 0x00419f80 whole body off
    st.call<FortKillMask_t>(fort, (uint32_t)st.rand());
}

typedef void(__attribute__((thiscall)) *FortKillHex_t)(CFortress *, uint32_t, const int32_t *);
// 0x0046e1b0 thiscall(fort, mask, hex), RET 8. = 0x0046e0e0 plus the hex test at
// 0046e1e7-0202: node+0x14C == hex[0] && node+0x150 == hex[1], each JNZ to the
// +0x00 step (0046e292). Same pinned destroy chain.
RE_SELFTEST(0x0046e1b0, "Fortress_DestroyAttachedHexEffectsByMask", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, 0x6800);
    uint8_t *big = (uint8_t *)st.buf(1, 0x458);
    CProjectileOrEffect *n1 = (CProjectileOrEffect *)big;
    CProjectileOrEffect *n2 = (CProjectileOrEffect *)(big + 0x22C);
    uint32_t *aux = (uint32_t *)st.buf(2, 0x40);           // head slot + fake node at 0x20
    uint8_t *vm = (uint8_t *)st.buf(3, 0x200);
    ProjArchetype *arch = (ProjArchetype *)st.buf(4, 0xA0);
    CProjectileOrEffect *n3 = (CProjectileOrEffect *)st.buf(5, 0x22C);
    int32_t *hex = (int32_t *)st.buf(6, 8);
    st.fill((uint8_t *)fort, 0x6800);
    st.fill(big, 0x458);
    st.fill((uint8_t *)arch, 0xA0);
    st.fill((uint8_t *)n3, 0x22C);
    *(uint32_t *)((uint8_t *)fort + 0x4700) =
        st.range(0, 4) == 0 ? 0u : (uint32_t)st.range(1, 3);
    *(void **)((uint8_t *)fort + 0x00) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x3d8c) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x1b34) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x1d4) = 0;
    *(void **)((uint8_t *)fort + 0x1ac) = 0;
    *(void **)((uint8_t *)fort + 0x1b0) = 0;
    *(void **)((uint8_t *)fort + 0x0d4) = st.range(0, 5) == 0 ? 0 : (void *)n1;
    n1->next = n2; n2->next = 0;
    n1->prev = st.range(0, 2) == 0 ? (CProjectileOrEffect *)0
                                   : (CProjectileOrEffect *)(aux + 8);
    n2->prev = (CProjectileOrEffect *)0;
    aux[8] = 0; aux[9] = 0;
    n1->freeHead = (CProjectileOrEffect **)aux;
    n2->freeHead = (CProjectileOrEffect **)aux;
    aux[0] = 0;
    n1->arch = arch; n2->arch = arch; n3->arch = arch;
    n3->next = 0;
    arch->flags = (uint32_t)st.rand();
    hex[0] = (int32_t)((int32_t)st.range(0, 6) - 3);                    // 0046e1ed/0x1fd
    hex[1] = (int32_t)((int32_t)st.range(0, 6) - 3);
    n1->hexRow14c = st.range(0, 2) == 0 ? hex[0] : (int32_t)st.rand();
    n1->hexCol150 = st.range(0, 2) == 0 ? hex[1] : (int32_t)st.rand();
    n2->hexRow14c = st.range(0, 2) == 0 ? hex[0] : (int32_t)st.rand();
    n2->hexCol150 = st.range(0, 2) == 0 ? hex[1] : (int32_t)st.rand();
    *(uint32_t *)((uint8_t *)n3 + 0x130) = st.range(0, 2) == 0 ? 4u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n3 + 0x134) = st.range(0, 2) == 0 ? (void *)n1 : (void *)st.rand();
    *(uint32_t *)((uint8_t *)n3 + 0x11c) = st.range(0, 2) == 0 ? 4u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n3 + 0x120) = st.range(0, 2) == 0 ? (void *)n2 : (void *)st.rand();
    g_pEntityListHead_574c80 = st.range(0, 3) == 0 ? (CFortress *)0 : fort;
    g_MissionScriptVM_5bdeac = vm;
    g_pObjListA_5acc40 = n3;
    g_NetSession_574644 = 0;
    st.call<FortKillHex_t>(fort, (uint32_t)st.rand(), hex);
}

// 0x0046e2b0 thiscall(fort, mask), RET 4. Per mask hit: skip when node == fort+0x1B0
// or fort+0x1AC (0046e2e8-0fa); take np = g_ProjFree 0x005acc50, inline-relink it
// (0046e30e-33a, head slot at np+0x08 like st_setup_relink), Proj_CopyStateFrom
// (0046e340), NULL the +0x110/+0x114 that == fort, 0x00444230 on &np+0x130 then
// &np+0x11c, and when np+0x50 == &fort+0x2C rotate pos (x87expr THIS session:
// 0046e3fb x = ((ret_0046e3b9 * pz) + (cos * px)) + posX; 0046e40f y = py + posY
// (+0x294); 0046e421 z = ((cos * pz) - (sin * px)) + posZ) plus the three
// 0x0046e500 transforms, then np+0x118 = 0 either way; then the same destroy
// chain + free-push as 0x0046e0e0 and step EDX (old +0x00, 0046e4ba).
// PINNED: node+0x100/+0x108 = 0 (the nested 0x0046e5b0 must not malloc, same
// per-run-pointer rule as the CopyState test above).
typedef void(__attribute__((thiscall)) *FortConvert_t)(CFortress *, uint32_t);
RE_SELFTEST(0x0046e2b0, "Fortress_ConvertAttachedEffectsToWorldProjectiles", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, 0x6800);
    uint8_t *big = (uint8_t *)st.buf(1, 0x684);            // n1,n2,n3 (0x22C each)
    CProjectileOrEffect *n1 = (CProjectileOrEffect *)big;
    CProjectileOrEffect *n2 = (CProjectileOrEffect *)(big + 0x22C);
    CProjectileOrEffect *n3 = (CProjectileOrEffect *)(big + 0x458);
    CProjectile *np = (CProjectile *)st.buf(2, 0x22C);
    uint32_t *auxA = (uint32_t *)st.buf(3, 0x40);          // np relink fixture
    uint32_t *auxB = (uint32_t *)st.buf(4, 0x40);          // freeHead slot + fake node 0x20
    uint8_t *vm = (uint8_t *)st.buf(5, 0x200);             // zeroed
    ProjArchetype *arch = (ProjArchetype *)st.buf(6, 0xA0);
    st.fill((uint8_t *)fort, 0x6800);
    st.fill(big, 0x684);
    st.fill((uint8_t *)np, 0x22C);
    st.fill((uint8_t *)arch, 0xA0);
    *(uint32_t *)((uint8_t *)fort + 0x4700) =
        st.range(0, 4) == 0 ? 0u : (uint32_t)st.range(1, 3);
    *(void **)((uint8_t *)fort + 0x00) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x3d8c) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x1b34) = 0;
    *(uint32_t *)((uint8_t *)fort + 0x1d4) = 0;
    *(void **)((uint8_t *)fort + 0x0d4) = st.range(0, 5) == 0 ? 0 : (void *)n1;
    *(void **)((uint8_t *)fort + 0x1b0) = st.range(0, 3) == 0 ? (void *)n1 : (void *)0;
    *(void **)((uint8_t *)fort + 0x1ac) = st.range(0, 3) == 0 ? (void *)n2 : (void *)0;
    n1->next = n2; n2->next = 0;
    n1->prev = st.range(0, 2) == 0 ? (CProjectileOrEffect *)0
                                   : (CProjectileOrEffect *)(auxB + 8);
    n2->prev = (CProjectileOrEffect *)0;
    auxB[8] = 0; auxB[9] = 0;
    n1->freeHead = (CProjectileOrEffect **)auxB;
    n2->freeHead = (CProjectileOrEffect **)auxB;
    auxB[0] = 0;
    n1->arch = arch; n2->arch = arch; n3->arch = arch;
    n3->next = 0;
    arch->flags = (uint32_t)st.rand();
    *(uint32_t *)((uint8_t *)n1 + 0x100) = 0;              // nested CopyState: no heap
    *(uint32_t *)((uint8_t *)n1 + 0x108) = 0;
    *(uint32_t *)((uint8_t *)n2 + 0x100) = 0;
    *(uint32_t *)((uint8_t *)n2 + 0x108) = 0;
    *(void **)((uint8_t *)n1 + 0x110) = st.range(0, 1) ? (void *)fort : (void *)st.rand();
    *(void **)((uint8_t *)n1 + 0x114) = st.range(0, 1) ? (void *)fort : (void *)st.rand();
    *(void **)((uint8_t *)n2 + 0x110) = st.range(0, 1) ? (void *)fort : (void *)st.rand();
    *(void **)((uint8_t *)n2 + 0x114) = st.range(0, 1) ? (void *)fort : (void *)st.rand();
    *(void **)((uint8_t *)n1 + 0x050) = st.range(0, 1) ? (void *)((uint8_t *)fort + 0x2c)
                                                       : (void *)st.rand();
    *(void **)((uint8_t *)n2 + 0x050) = st.range(0, 1) ? (void *)((uint8_t *)fort + 0x2c)
                                                       : (void *)st.rand();
    // 0x00444230 arms through the copy: type 2 + obj == fort sometimes
    *(uint32_t *)((uint8_t *)n1 + 0x130) = st.range(0, 2) == 0 ? 2u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n1 + 0x134) = st.range(0, 2) == 0 ? (void *)fort : (void *)st.rand();
    *(uint32_t *)((uint8_t *)n1 + 0x11c) = st.range(0, 2) == 0 ? 2u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n1 + 0x120) = st.range(0, 2) == 0 ? (void *)fort : (void *)st.rand();
    *(uint32_t *)((uint8_t *)n2 + 0x130) = st.range(0, 2) == 0 ? 2u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n2 + 0x134) = st.range(0, 2) == 0 ? (void *)fort : (void *)st.rand();
    st_seed_crt_rand(st);                                 // 0x00444230 local->world path
    st_setup_relink(np, auxA, st);                        // np from the free list
    g_ProjFree = st.range(0, 3) == 0 ? (CProjectileOrEffect *)0 : (CProjectileOrEffect *)np;
    g_pEntityListHead_574c80 = st.range(0, 3) == 0 ? (CFortress *)0 : fort;
    g_MissionScriptVM_5bdeac = vm;
    g_pObjListA_5acc40 = n3;
    *(uint32_t *)((uint8_t *)n3 + 0x130) = st.range(0, 2) == 0 ? 4u : (uint32_t)st.rand();
    *(void **)((uint8_t *)n3 + 0x134) = st.range(0, 2) == 0 ? (void *)n1 : (void *)st.rand();
    g_NetSession_574644 = 0;
    st.call<FortConvert_t>(fort, (uint32_t)st.rand());
}

// ===========================================================================
// M136q chunk 5b (session 525): 0x0046dff0 Fortress_SpawnAttachedHexEffect and
// 0x0046e8f0 Proj_SpawnRadialSubMunitions. Both x87 chains quoted from
// `x87expr.py` runs THIS session (see the bodies in projectile.cpp).
// ===========================================================================

typedef void(__attribute__((thiscall)) *AttachHex_t)(CFortress *, int32_t, const int32_t *);
// 0x0046dff0 thiscall(fort, archIdx E+0x4, hex E+0x8), RET 8. mgr = fort+0xE4 (0046dff0,
// NULL -> return at 0046dffb); hex[0..1] go to mgr+0x14C/+0x150 (0046e00b-16); x87expr THIS
// session: 0046e061 x = ((hex[1]&1 * g_005acbfc) + (int mgr+0x14c * g_0053c418)) -
// (g_005acbfc * g_0053c490); 0046e094 z = (g_005acbc4 * g_0053c490) - (int mgr+0x150 *
// g_005acc6c); height = [fort + (hex[0]*0x20+hex[1])*4 + 0x6784] when PROJ_ARCHETYPES[archIdx]
// flags & 0x40000000 (0046e09a-a6), else 0.15f (0046e0b3). Tail: Proj_SpawnEffect
// (0x00466e50) on mgr with the contiguous [x,y,z] stack block, f = fort, netId 0.
// Fixture = the session-522 0x00466e50 one (relink on mgr, net/sound gates, archetype pin);
// hex stays small so the grid read lives inside the 0x6A00 fort buffer, and the row fields
// are pinned explicitly (the image table is all-zero, session 523).
// M145-16: the review row was HALF stale - the st.range(-4,4) wrap it names is already
// fixed (explicit -4 offset, session M143t); the TRUE gap is the fort+0xE4 == 0
// early-return arm (0046dffb JZ after MOV EAX,[ECX+0xE4] 0046dff0), never exercised with
// mgr always pinned non-NULL. Armed below with mgrNull (1/4 of the cases).
RE_SELFTEST(0x0046dff0, "Fortress_SpawnAttachedHexEffect", 400)
{
    CFortress *fort = (CFortress *)st.buf(0, 0x6A00);
    CProjectileOrEffect *mgr = (CProjectileOrEffect *)st.buf(1, 0x22C);
    ProjModelData *mdl = (ProjModelData *)st.buf(2, 0x20);
    uint32_t *aux = (uint32_t *)st.buf(3, 0x40);
    uint8_t *sndMgr = (uint8_t *)st.buf(4, 0xC00);
    int32_t *hex = (int32_t *)st.buf(5, 8);
    st.fill((uint8_t *)fort, 0x6A00);
    st.fill((uint8_t *)mgr, 0x22C);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    *(void **)((uint8_t *)fort + 0x00) = 0;
    const bool mgrNull = (st.range(0, 3) == 0);           // M145-16: 0046dffb early-return arm
    *(void **)((uint8_t *)fort + 0xe4) = mgrNull ? (CProjectileOrEffect *)0 : mgr;  // 0046dff0/0046e0cc ECX
    st_setup_relink((CProjectile *)mgr, aux, st);          // 00466e59 CALL 0x00467020
    const bool gridarm = st.range(0, 1) != 0;              // 0046e098 JZ arm both ways
    const int32_t idx = (int32_t)st.range(0, 3);
    ProjArchetype *row = PROJ_ARCHETYPES + idx;            // 0046e0c2 LEA [EDX+0x5acc70]
    row->flags = gridarm ? ((uint32_t)st.rand() | 0x40000000u)
                         : ((uint32_t)st.rand() & ~0x40000000u);
    st_setup_arch(row, st, 0);
    st_pin_model_desc(row, mdl);
    hex[0] = gridarm ? (int32_t)st.range(0, 3)  : (int32_t)((int32_t)st.range(0, 8) - 4);
    hex[1] = gridarm ? (int32_t)st.range(0, 31) : (int32_t)((int32_t)st.range(0, 8) - 4);
    st_seed_crt_rand(st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<AttachHex_t>(fort, idx, hex);
}

typedef void(__attribute__((thiscall)) *Radial_t)(CProjectile *, int32_t, int32_t,
                                                  float, float, float);
// 0x0046e8f0 thiscall(self, count E+0x4, archIdx E+0x8, radius E+0xC, dy E+0x10, d17c
// E+0x14), RET 0x14. x87expr THIS session: 0046e910 step = ((pi+pi)/int count) BEFORE the
// 0046e918 JLE; 0046e914 angle = kF_Zero; 0046ea5c angle = angle + step per iteration;
// 0046e95f np+0x158 = self+0x158 + dy; 0046e96f np+0x17C = self+0x17C + d17c; 0046e99c
// np+0x154 = (Cos(angle-pi/2) * radius) + self+0x154; 0046e9b1 np+0x15C = (Cos(angle) *
// radius) + self+0x15C; jitter 0046e9e5/0046ea19/0046ea4d: v = ((rand>>7 * kF_1_512) *
// (v * kF_0_8)) + v over +0x154/158/15C. Spawn callee = Proj_SpawnSubMunition 0x00467380
// (session-522 fixture; g_ProjFree 0x005acc50 pinned to np or NULL for the 0046e92f JZ arm;
// the free-list head is NOT rewritten, the same np is reused per iteration both sides).
// Crt_Rand is deterministic since f44a2659 - the old "hangs the selftest" note is stale.
RE_SELFTEST(0x0046e8f0, "Proj_SpawnRadialSubMunitions", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    CProjectile *np = (CProjectile *)st.buf(1, 0x22C);
    CFortress *fort = (CFortress *)st.buf(2, 0x6800);
    ProjModelData *mdl = (ProjModelData *)st.buf(3, 0x20);
    uint32_t *aux = (uint32_t *)st.buf(4, 0x40);
    uint8_t *sndMgr = (uint8_t *)st.buf(5, 0xC00);
    st.fill((uint8_t *)self, 0x22C);
    st.fill((uint8_t *)np, 0x22C);
    st.fill((uint8_t *)fort, 0x6800);
    st.fill(mdl, 0x0e);
    mdl->frames = st_float_mix(st, -8, 8);
    self->sourceFort = st.range(0, 1) ? fort : (CFortress *)0;      // 0x00467380 arms (522)
    self->ownerFort = st.range(0, 3) == 0 ? (CFortress *)0 : fort;
    st.fill((uint8_t *)fort + 0x100, 0x200);
    fort->flags1d7c = st.rand();
    fort->flags2e0 = st.rand();
    int n = (int)st.range(0, 8);
    fort->guidedCount = n;
    for (int i = 0; i < 8; i++)
        fort->guided[i] = (i < n) ? (st.range(0, 3) == 0 ? np : (CProjectile *)0)
                                  : (CProjectile *)0;
    const int32_t idx = (int32_t)st.range(0, 3);
    ProjArchetype *row = PROJ_ARCHETYPES + idx;                     // 0046e947 LEA + 0x5acc70
    row->flags = (uint32_t)st.rand();
    st_setup_arch(row, st, 1);
    st_pin_model_desc(row, mdl);
    st_setup_relink(np, aux, st);
    g_ProjFree = st.range(0, 3) == 0 ? (CProjectileOrEffect *)0 : (CProjectileOrEffect *)np;
    st_seed_crt_rand(st);
    st_pin_sound_gate(st, sndMgr);
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.call<Radial_t>(self, (int32_t)((int32_t)st.range(0, 4) - 1), idx,
                      st_float_mix(st, -30, 30), st_float_mix(st, -30, 30),
                      st_float_mix(st, -30, 30));
}

// ===========================================================================
// M136q chunk 5c (session 525): 0x0046de90 Proj_CheckFortressDomeSphere and
// 0x0046d960 Proj_CheckFortressHullPolygonCollision. Filter/history-ring pins as
// in the 0x0046d7a0 test (session 524): +0x14 bit both ways, kind 0..3 into
// kFortKindBit_558ef8, ownerFort + collisionFlags 0x200 arm, ring head f+0x494
// pinned 0..7 with age from g_TickCounter/spawnTick (g_TickInFrame = 0).
// ===========================================================================

typedef uint32_t(__attribute__((thiscall)) *DomeChk_t)(CProjectile *, uint32_t);
// 0x0046de90 thiscall(self, fortBits), RET 4. x87expr THIS session 0046df45/4b: dx/dz are
// rounded FST slots (0046df51/57 FMUL the RAW register difference by the ROUNDED slot,
// 0046df6b compare ((dx*dxslot + dz*dzslot) + dy*dy) * g_0053c498 with f+0x1c24, C0 set
// (below OR unordered) = hit; FSTP ST0 discards). On a hit: g_00574ca8/0x00574cb8 = 5,
// Fortress_ClampProjectileHitToDomeShield 0x0049e130 (Ghidra 525: reads self+0x1EC/0x1F0/
// 0x1F4/0x16C..0x174, f+0x1FC/0x200, f+0x1c18 = sphere radius, all locals into
// Math3D_IntersectLineWithSphereOrigin; radius pinned 0), then collisionFlags bit 0x40
// gates 0x0049de60 (flags1d7c & 2 -> damage = 0 first; Ghidra 525: absorbed output = 4
// when f+0x4700 == 0 and g_NetSession/g_GameStats pinned 0 - the component/dome walk
// needs a nonzero isActive fortress and is PINNED OFF). physicsType == 3 early return
// and the always-taken ownerFort skip (0046def9 test CH,2 is dead: both arms fall to
// 0046df96) both covered. Return = absorbed (0 or 4) via st.ret.
RE_SELFTEST(0x0046de90, "Proj_CheckFortressDomeSphere", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    ProjArchetype *arch = (ProjArchetype *)st.buf(1, 0xA0);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x6800);
    st.fill((uint8_t *)self, 0x22C);
    st.fill((uint8_t *)arch, 0xA0);
    st.fill(fort, 0x6800);
    self->arch = arch;
    arch->physicsType = st.range(0, 1) ? 3 : (uint8_t)st.range(0, 2);   // 0046dea7 arm
    *(void **)(fort + 0x00) = 0;
    *(uint32_t *)(fort + 0x14) =
        st.range(0, 1) ? ((uint32_t)st.rand() | 0x20000000u) : ((uint32_t)st.rand() & ~0x20000000u);
    *(uint32_t *)(fort + 0x24) = (uint32_t)st.range(0, 3);              // 0046dede table
    *(uint32_t *)(fort + 0x2e0) =
        st.range(0, 1) ? ((uint32_t)st.rand() | 4u) : ((uint32_t)st.rand() & ~4u);  // 0046df14
    *(uint32_t *)(fort + 0x1c18) = 0;                                  // clamp: no sphere
    *(void **)(fort + 0x4700) = 0;                                     // 0x0049de60 -> abs=4
    g_pEntityListHead_574c80 = st.range(0, 3) == 0 ? (CFortress *)0 : (CFortress *)fort;
    self->ownerFort = st.range(0, 1) ? (CFortress *)fort : (CFortress *)(uintptr_t)st.rand();
    self->collisionFlags = (int32_t)st.rand();                         // bit 0x40 both ways
    g_NetSession_574644 = 0;
    g_GameStats_5bc4a8 = 0;
    st.ret(st.call<DomeChk_t>(self, (uint32_t)st.rand()));
}

typedef uint32_t(__attribute__((thiscall)) *HullChk_t)(CProjectile *, uint32_t);
// 0x0046d960 thiscall(self, fortBits), RET 4. Front half exercised: pose/history-ring
// selection (age 0 / 1..8 / >8 + ring wrap via f+0x494 pinned 0..7, g_TickInFrame = 0),
// the two FastMath_Cos pairs, the U/V vs W1/W2 ordering pairs (0046db6a / 0046db99 JZ arms,
// NaN keeps the A-side value in the lo slot) and the AABB reject/accept + min/max clip
// selects (TEST AH,0x41 vs TEST AH,1 NaN asymmetry, f+0x3dd0..0x3ddc from st.fill).
// M145-46: the hit arm IS armed now (see the hitArm block in the body): a square
// hull + crossing segment make 0x0049a6d0 keep edges and 0x0049ab70 return 1,
// reaching the 0x0046dcc2 hit block (DAT trio stores, reprojection, and
// 0x0049ca70 with flags &0xF0000 == 0). The return-2 arms of the uVar8 != 0
// side (0x0043c9a0 / 0x00402d60, 0046dd01..) stay unexercised: they need the
// net/harvest object universe. The body's
// U/V/W1/W2 float shape matches the M140i-8 comments; x87expr cannot resolve the
// register-slot aliasing there, so the differential run is the check.
RE_SELFTEST(0x0046d960, "Proj_CheckFortressHullPolygonCollision", 400)
{
    CProjectile *self = (CProjectile *)st.buf(0, 0x22C);
    uint8_t *fort = (uint8_t *)st.buf(1, 0x6800);
    st.fill((uint8_t *)self, 0x22C);
    st.fill(fort, 0x6800);
    *(void **)(fort + 0x00) = 0;
    *(uint32_t *)(fort + 0x14) =
        st.range(0, 1) ? ((uint32_t)st.rand() | 0x20000000u) : ((uint32_t)st.rand() & ~0x20000000u);
    *(uint32_t *)(fort + 0x24) = (uint32_t)st.range(0, 3);              // 0046d9b8 table
    *(uint32_t *)(fort + 0x3d98) = 0;                                  // hull edge count = 0
    *(void **)(fort + 0x3d9c) = 0;                                     // never deref'd
    *(uint32_t *)(fort + 0x45b0) = 1;                                  // overwritten by Clip
    *(uint32_t *)(fort + 0x494) = (uint32_t)st.range(0, 7);             // ring head (524 rule)
    const int32_t spawn = (int32_t)st.range(0, 20);
    self->spawnTick = spawn;
    g_TickCounter = spawn + (int32_t)st.range(0, 15);                   // age 0..15, never <0
    g_TickInFrame = 0;
    g_pEntityListHead_574c80 = st.range(0, 3) == 0 ? (CFortress *)0 : (CFortress *)fort;
    self->ownerFort = st.range(0, 1) ? (CFortress *)fort : (CFortress *)(uintptr_t)st.rand();
    self->collisionFlags =
        st.range(0, 3) == 0 ? (int32_t)((uint32_t)st.rand() | 0x200u)
                            : (int32_t)((uint32_t)st.rand() & ~0x200u);   // 0046d9cf arm
    // M145-46 (row TRUE: +0x3d98 pinned 0 kept the whole hit path cold): 1/4 of
    // the draws build a hull so Fortress_ClipHullEdgesToAABB 0x0049a6d0 (Ghidra
    // THIS session: reads [fort+0x3d98] vertex count + [fort+0x3d9c] float2
    // pairs, keeps Cohen-Sutherland-acceptable edges at [fort+0x3de0], count ->
    // +0x45b0) and Fortress_IntersectSegmentWithHull 0x0049ab70 (Ghidra THIS
    // session; rebuilt + 300-case self-tested at st_world.cpp:7409, walks those
    // indices with end = i+1 mod count, returns 1 and writes hexOut + the
    // farthest point) EXECUTE. hitGeo=1 segment (-20,0)->(20,0) crosses the
    // 4-vertex square hull at (+-5,0) (2 crossings -> 0x49ab70 = 1 -> the
    // 0x0046dcc2 block: DAT_00574cb8=3, DAT_00574ca8=fort, reprojection,
    // arch flags &0xF0000 == 0 -> ApplySplashDamageAtHex 0x0049ca70 with the
    // component cells +0x2d88 and hexFlags +0x4784 zeroed (NULL cell walk,
    // popcount 0); stats/net globals 0); hitGeo=0 segment (-20,0)->(-30,0) has
    // every vertex on one side -> clip count 0 -> the 0046dcb8 continue leg.
    // Hex-table globals (image-zero, runtime-written) pinned dyadic like the
    // st_world twin so hexOut=(1,0)-ish stays inside the fort fixture.
    bool hitArm = (st.range(0, 3) == 0);
    uint32_t fortBits = (uint32_t)st.rand();
    if (hitArm) {
        bool hitGeo = (st.range(0, 1) == 0);
        uint8_t *verts = fort + 0x6000;                    // 4 float2 pairs
        static const float sq[8] = { -5, -5, 5, -5, 5, 5, -5, 5 };
        *(uint32_t *)(fort + 0x3d98) = 4;
        *(void **)(fort + 0x3d9c) = verts;
        for (int i = 0; i < 8; ++i) memcpy(verts + i * 4, &sq[i], 4);
        uint8_t *ps = (uint8_t *)self;                     // byte offsets (NOT self + n)
        *(float *)(fort + 0x3dd0) = -6.0f;                 // hull AABB (0xf74..0xf77)
        *(float *)(fort + 0x3dd4) = -6.0f;
        *(float *)(fort + 0x3dd8) =  6.0f;
        *(float *)(fort + 0x3ddc) =  6.0f;
        *(float *)(fort + 0x20c) = 0.0f;                   // cos pair (1, 0)
        *(float *)(fort + 0x1fc) = 100.0f;
        *(float *)(fort + 0x200) = 50.0f;
        *(float *)(ps + 0x16c) = 80.0f;                    // start -> V=-20, U=0
        *(float *)(ps + 0x174) = 50.0f;
        *(float *)(ps + 0x1ec) = hitGeo ? 120.0f : 70.0f;  // end -> W1=+20 / -30
        *(float *)(ps + 0x1f4) = 50.0f;                    // W2=0
        g_TickCounter = (int32_t)(self->spawnTick -
                                 (int32_t)RE_GLOBAL(uint32_t, 0x00574cd0u));  // age 0
        *(uint32_t *)(fort + 0x14) |= 0x20000000u;          // filter bit 0046d99f
        self->collisionFlags |= 0x200;                     // 0046d9cf owner skip off
        uint8_t *arch = fort + 0x6100;
        memset(arch, 0, 0xA0);                             // arch+4 flags & 0xF0000 == 0
        *(void **)(ps + 0x144) = arch;
        memset(fort + 0x2d88, 0, 0x1000);                  // component cells NULL
        memset(fort + 0x4784, 0, 0x1000);                  // hexFlags4784 -> no splash
        RE_GLOBAL(float, 0x005b745cu) = 0.0f;
        RE_GLOBAL(float, 0x005b746cu) = 0.5f;
        RE_GLOBAL(float, 0x005b7474u) = 0.25f;
        RE_GLOBAL(float, 0x005b7488u) = 1.0f;
        RE_GLOBAL(float, 0x005b748cu) = 0.0f;
        g_GameStats_5bc4a8 = 0;
        g_NetSession_574644 = 0;
        fortBits = *(uint32_t *)(uintptr_t)(0x00558ef8u + *(uint32_t *)(fort + 0x24) * 4);
    }
    st.ret(st.call<HullChk_t>(self, fortBits));
    g_TickCounter = 0;
    g_TickInFrame = 0;
}

// ===========================================================================
// M136q chunk 6 (session 526): the cursor/sprite blit plumbing
// 0x0046f0d0 Sprite_BlitHardwareSurface, 0x0046f0b0 Sprite_BlitHardwareWrapper,
// 0x0046ed90 Cursor_RenderSoftwareCursor.
//
// Shared fixture (asm read against the pack listing THIS session):
//  - a FAKE back buffer at [0x005fe230]: the body loads its vtable (MOV EDX,[ECX]
//    0046f1e8) and calls slot +0x14 (CALL [EDX+0x14] 0046f208, stdcall 6 args,
//    callee pops 0x18). The mock Blt writes its arguments and the two RECT
//    CONTENTS into the surface buffer itself - st.buf bytes are compared byte
//    for byte, so the clip/clamp math, the SetRect results and the flag build
//    (NEG/SBB/AND 0x8000 + ADD 0x1000000, 0046f1e4..ef) all become observable.
//  - a FAKE HUD block at [0x005b6dfc] for the dirty-rect callee 0x0047df70
//    (PUSH 1; PUSH dirty; PUSH h; PUSH w; PUSH y; PUSH x; ECX=[0x5b6dfc],
//    0046f19d..a4). In the self-test NO hooks are installed, so that callee runs
//    as ORIGINAL code on both sides; the offsets +0x13d4/+0x13d8 (list1/list2)
//    and +0x13dc/+0x13e0 (counts, kept 0) are the asm-cited ones from
//    world.cpp:7467-7491. With both counts 0 CHudManager_MergeDirtyRectLists
//    returns the argument list (the stack rect) - the copy lands in st.buf, no heap.
//  - desc->pixA(+0x10)/pixB(+0x14) must be READABLE: the body loads the source
//    surface from pix+0x1c (0046f1fa..01, after the dirty call), so they point at
//    a st.buf. The loaded value is only passed to the mock (never deref'd).
// ===========================================================================

namespace {
// stdcall, 6 args, callee pops 0x18 - the COM Blt form both sides call.
int32_t __attribute__((stdcall)) pc_MockBlt(void *self, int32_t *dst, void *srcSurf,
                                            int32_t *src, uint32_t flags, void *priv)
{
    uint32_t *w = (uint32_t *)self;            // w[0] = the vtable pointer, record from w[1]
    w[1] = 0x424C545Au;                        // "ZTLB": written only when a Blt happened
    w[2] = (uint32_t)(uintptr_t)srcSurf;       // desc pix+0x1c value
    w[3] = flags;                              // 0x1000000 (+0x8000 iff bltFlag != 0)
    w[4] = (uint32_t)(uintptr_t)priv;          // always 0 at this call site
    for (int i = 0; i < 4; ++i) w[5 + i] = dst ? (uint32_t)dst[i] : 0xCCCCCCCCu;
    for (int i = 0; i < 4; ++i) w[9 + i] = src ? (uint32_t)src[i] : 0xCCCCCCCCu;
    return 0;
}

// Fake g_pBackBuffer_5fe230 (slot sSurf) with its vtable (slot sVtbl): only slot 5
// (+0x14, Blt) is filled - 0x0046f0d0 is the only callee reached here.
void pc_SetupBackBuffer(re_st_ctx &st, int sSurf, int sVtbl)
{
    void **vt = (void **)st.buf(sVtbl, 0x80);
    memset(vt, 0, 0x80);
    vt[0x14 / 4] = (void *)&pc_MockBlt;
    uint8_t *surf = (uint8_t *)st.buf(sSurf, 0x40);
    memset(surf, 0, 0x40);
    *(uint32_t *)(surf + 0x00) = (uint32_t)(uintptr_t)vt;
    *(volatile uint32_t *)(uintptr_t)0x005fe230 = (uint32_t)(uintptr_t)surf;
}

// Fake g_HudState_5b6dfc block (slot sHud) whose dirty lists point at `lists`.
void pc_SetupHud(re_st_ctx &st, int sHud, void *lists)
{
    uint8_t *h = (uint8_t *)st.buf(sHud, 0x1400);
    memset(h, 0, 0x1400);
    *(uint32_t *)(h + 0x13d4) = (uint32_t)(uintptr_t)lists;   // currDirtyList1
    *(uint32_t *)(h + 0x13d8) = (uint32_t)(uintptr_t)lists;   // currDirtyList2
    // +0x13dc / +0x13e0 counts stay 0 (merge takes the empty-list shortcut)
    *(volatile uint32_t *)(uintptr_t)0x005b6dfc = (uint32_t)(uintptr_t)h;
}
} // namespace

typedef void (__attribute__((fastcall)) *BlitHw_t)(int32_t, int32_t, int32_t *, int32_t *,
                                                   int32_t, int32_t);
// 0x0046f0d0: fastcall(ECX = dest x, EDX = dest y; stack desc, clip[4], bltFlag, dirty),
// RET 0x10. Arms covered: the g_ClipEnabled_574afc + odd-x pixel swap (TEST BL,0x1,
// AND 0xfffffffe, 0046f10d..115), all four clip clamps, the h/w > 0 gate (0046f183..8d),
// the dirty-rect call (dirty 0..3: 0 skips, 1/2 write into the fake lists, 3 does
// nothing in AddDirtyRect), the two SetRects through [0x00600730] and the mock Blt.
// Clip rects are kept sane (right > left, bottom > top) like every real caller's.
RE_SELFTEST(0x0046f0d0, "Sprite_BlitHardwareSurface", 400)
{
    int32_t *desc = (int32_t *)st.buf(0, 0x40);
    st.fill((uint8_t *)desc, 0x40);
    uint8_t *pix = (uint8_t *)st.buf(1, 0x40);        // pixA/pixB backing (+0x1c readable)
    st.fill(pix, 0x40);
    *(uint32_t *)((uint8_t *)desc + 0x10) = (uint32_t)(uintptr_t)pix;
    *(uint32_t *)((uint8_t *)desc + 0x14) = (uint32_t)(uintptr_t)(pix + 0x20);
    int32_t *lists = (int32_t *)((uint8_t *)desc + 0x28);   // HUD dirty-list target (untouched by the blit)

    int32_t *clip = (int32_t *)st.buf(2, 0x10);
    clip[0] = (int32_t)((int32_t)st.range(0, 250) - 50);
    clip[1] = (int32_t)((int32_t)st.range(0, 250) - 50);
    clip[2] = clip[0] + (int32_t)st.range(0, 320);
    clip[3] = clip[1] + (int32_t)st.range(0, 240);

    pc_SetupBackBuffer(st, 3, 4);
    pc_SetupHud(st, 5, lists);
    g_ClipEnabled_574afc = (int32_t)st.range(0, 1);

    st.call<BlitHw_t>((int32_t)((int32_t)st.range(0, 800) - 100), (int32_t)((int32_t)st.range(0, 600) - 100),
                      desc, clip, (int32_t)st.range(0, 3), (int32_t)st.range(0, 3));
}

typedef void (__attribute__((fastcall)) *BlitWrap_t)(int32_t *, int32_t *, int32_t, int32_t);
// 0x0046f0b0: fastcall(desc in ECX, clip in EDX, a, b on the stack), RET 8. Forwarder:
// MOVSX EDX,[ECX+2] (y) BEFORE ECX is overwritten, MOVSX ECX,[ECX] (x); pushes b, a,
// clip, desc (so a = bltFlag, b = dirty at 0x0046f0d0). The mock Blt records the
// forwarded x/clip/desc/a,b, so the sign extension and the arg order are checked.
RE_SELFTEST(0x0046f0b0, "Sprite_BlitHardwareWrapper", 300)
{
    int32_t *desc = (int32_t *)st.buf(0, 0x40);
    st.fill((uint8_t *)desc, 0x40);
    uint8_t *pix = (uint8_t *)st.buf(1, 0x40);
    st.fill(pix, 0x40);
    *(uint32_t *)((uint8_t *)desc + 0x10) = (uint32_t)(uintptr_t)pix;
    *(uint32_t *)((uint8_t *)desc + 0x14) = (uint32_t)(uintptr_t)(pix + 0x20);
    int32_t *lists = (int32_t *)((uint8_t *)desc + 0x28);

    int32_t *clip = (int32_t *)st.buf(2, 0x10);
    clip[0] = (int32_t)((int32_t)st.range(0, 250) - 50);
    clip[1] = (int32_t)((int32_t)st.range(0, 250) - 50);
    clip[2] = clip[0] + (int32_t)st.range(0, 320);
    clip[3] = clip[1] + (int32_t)st.range(0, 240);

    pc_SetupBackBuffer(st, 3, 4);
    pc_SetupHud(st, 5, lists);
    g_ClipEnabled_574afc = (int32_t)st.range(0, 1);

    st.call<BlitWrap_t>(desc, clip, (int32_t)st.range(0, 3), (int32_t)st.range(0, 3));
}

typedef void (__attribute__((cdecl)) *RenderCursor_t)(void);
// 0x0046ed90: cdecl, RET 0. g_nCursorHW_5b1aa0 != 0 -> immediate return (0046ed97 JNZ,
// 1 in 4 cases). Else the tick countdown with the store BEFORE the test (MOV ... 0046eda1,
// JG 0046eda6), the anim advance + period reset (0046eda8..ba), the 'X' wrap to
// g_abCursorAnimStart_5b1a68[active] (0046edbf..d5), then the desc lookup
// (marks[anim] * 0x1c off g_SpriteBase, 0046eddb..fe) and the tail call with
// PUSH 2,1,clip,desc + ECX/EDX = [0x5b7874]/[0x5b7878]. All of it observable: the
// globals are in the compared .data, the blit args in the mock's surface buffer.
// marks[] is drawn from 0..11 with 1/6 chance of 'X' so the desc offset (<= 0x158)
// stays inside the 0x1c00 sheet and the wrap arm is reached.
RE_SELFTEST(0x0046ed90, "Cursor_RenderSoftwareCursor", 400)
{
    uint8_t *sheet = (uint8_t *)st.buf(0, 0x1c00);
    st.fill(sheet, 0x1c00);
    uint8_t *pix = (uint8_t *)st.buf(1, 0x40);
    st.fill(pix, 0x40);
    for (int i = 0; i < 0x1c00 / 0x1c; ++i) {       // every desc: readable pixA/pixB
        *(uint32_t *)(sheet + i * 0x1c + 0x10) = (uint32_t)(uintptr_t)pix;
        *(uint32_t *)(sheet + i * 0x1c + 0x14) = (uint32_t)(uintptr_t)(pix + 0x20);
    }
    *(volatile uint32_t *)(uintptr_t)0x005b1a8c = (uint32_t)(uintptr_t)sheet;  // g_SpriteBase

    // The two cursor tables are SHORT: g_abCursorAnimStart_5b1a68 has one byte per
    // cursor ([0x0054ad08] = 8 in the image) and the cursor STATE globals sit right
    // behind it (g_nCursorAnim 0x5b1a7c, g_nCursorPeriod 0x5b1a80, g_nCursorActive
    // 0x5b1a84, g_SpriteBase 0x5b1a8c, g_nCursorHW 0x5b1aa0) - writing 64 bytes there
    // clobbers them (seen in this test's first run: g_SpriteBase became a fill value).
    // marks[] holds data only through 0x0054ad3a (image bytes 00 58 01 58 02 58 ...
    // 17 58, i.e. frame 0..0x17 with 'X' separators; Ghidra read_memory 0x0054ad08
    // THIS session), then 0x0054ad3b..0x0054ad42 are zero and a WORD table (0x18, 0x11,
    // 0x10, 0x0f, 0x07, 0x07) begins at 0x0054ad43. This test writes 36 marks bytes
    // (through 0x0054ad33) and 8 starts bytes, so it stays clear of both.
    uint8_t *marks = (uint8_t *)(uintptr_t)0x0054ad10;    // g_abCursorAnimMarks_54ad10
    uint8_t *starts = (uint8_t *)(uintptr_t)0x005b1a68;   // g_abCursorAnimStart_5b1a68
    for (int i = 0; i < 36; ++i)
        marks[i] = (st.range(0, 5) == 0) ? 'X' : (uint8_t)st.range(0, 11);
    for (int i = 0; i < 8; ++i) starts[i] = (uint8_t)st.range(0, 35);

    g_nCursorActive_5b1a84 = (int32_t)st.range(0, 7);
    g_nCursorAnim_5b1a7c = (int32_t)st.range(0, 34);
    g_nCursorTicks_5b1a4c = (int32_t)st.range(0, 4);
    g_nCursorPeriod_5b1a80 = (int32_t)st.range(1, 20);
    g_nCursorHW_5b1aa0 = st.range(0, 3) == 0 ? 1 : 0;
    g_CursorX_5b7874 = (int32_t)((int32_t)st.range(0, 764) - 64);
    g_CursorY_5b7878 = (int32_t)((int32_t)st.range(0, 564) - 64);
    g_ClipEnabled_574afc = (int32_t)st.range(0, 1);

    int32_t *clip = (int32_t *)(uintptr_t)0x005b3f98;     // g_ScreenClipRect_5b3f98
    clip[0] = (int32_t)((int32_t)st.range(0, 250) - 50);
    clip[1] = (int32_t)((int32_t)st.range(0, 250) - 50);
    clip[2] = clip[0] + (int32_t)st.range(0, 320);
    clip[3] = clip[1] + (int32_t)st.range(0, 240);

    int32_t *lists = (int32_t *)st.buf(6, 0x40);
    pc_SetupBackBuffer(st, 2, 3);
    pc_SetupHud(st, 4, lists);

    st.call<RenderCursor_t>();
}

// M145-16: game crt_malloc thunk (st_vfs.cpp:393 ST_VFS_MALLOC) - the pair of the
// crt_free inside CSoftwareCursorManager_DestroyCursorSprite 0x004e24f0.
static void *st_prj_crt_malloc(uint32_t n) { return ((void *(*)(uint32_t))(uintptr_t)0x005230f0)(n); }
typedef void (__attribute__((cdecl)) *DestroyHwCursors_t)(void);
// 0x0046ec70: cdecl, RET 0. The hardware cursor table at 0x0054ac08 has 8 entries of 0x20
// (count [0x0054ad08] = 8 in the image - Ghidra read_memory 0x0054ad08 THIS session); the
// body walks the sprite-slot dword at entry+0x1c (= 0x0054ac24, stride 0x20) and zeroes it,
// so every write lands in the compared .data. count is drawn -2..9: that covers the
// <= 0 gate (0046ec78), the per-iteration count re-read (0046eca4) and entries beyond the
// count (never touched).
// M145-16: the review row was HALF stale (the st.range(-2,9) wrap is already
// st.range(0,11)-2); the true gap was the mgr != 0 leg 0046ec8e..9e, now armed
// (3/4 of the cases). mgr = an st.buf block with +0x5c = 0 so
// CSoftwareCursorManager_DestroyCursorSprite 0x004e24f0 (Ghidra THIS session) skips
// CSoftwareCursorManager_SetActiveCursorSprite 0x004e2530 (sprite != mgr+0x5c), and
// the sprite block has +0x00 = 0 so the vtable +8 surface Release is skipped; the
// callee then only crt_frees the block. Slots hold 0 or a 0x005230f0 crt_malloc
// block (the pair of the callee's crt_free) - a random junk slot value is only
// drawn when mgr == 0, where the slot is never freed. Sprites at i >= count are
// not walked (0046ecaf) and stay heap values in the compared table -> recorded and
// nulled in the body after the call; the block leaks (both sides equally) under
// the SmartHeap-window st.ignore.
RE_SELFTEST(0x0046ec70, "Cursor_DestroyHardwareCursors", 300)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *tbl = (uint8_t *)(uintptr_t)0x0054ac08;
    const bool mgrOn = (st.range(0, 2) != 0);               // 0046ec90 JZ arm
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x80);
    if (mgrOn) {
        st.fill(mgr, 0x80);
        *(uint32_t *)(mgr + 0x5c) = 0;                      // != every sprite
    }
    uint32_t *heapSpr[8];
    for (int i = 0; i < 8; ++i) {
        *(uint32_t *)(tbl + i * 0x20 + 0x00) = (uint32_t)st.range(0, 1);   // hwFlag
        uint32_t *slot = (uint32_t *)(tbl + i * 0x20 + 0x1c);
        heapSpr[i] = 0;
        if (!mgrOn)
            *slot = st.range(0, 2) ? (uint32_t)st.rand() : 0u;
        else if (st.range(0, 2) == 0)
            *slot = 0;
        else {
            uint32_t *sp = (uint32_t *)st_prj_crt_malloc(0x18);   // crt_free'd by callee
            st.ret(sp != 0);
            sp[0] = 0;                                       // no vtable Release
            heapSpr[i] = sp;
            *slot = (uint32_t)(uintptr_t)sp;
        }
    }
    g_CursorTableCount_54ad08 = (int32_t)((int32_t)st.range(0, 11) - 2);
    // count can be 9: the loop (0046ecaf JL) walks entry 8, whose slot cell 0x0054ad24
    // is beyond the 8 pinned entries - without a pin its .data value is a junk "sprite"
    // and 0x004e24f0 derefs *junk (16 both-side faults at 0x004e2505).
    *(uint32_t *)(tbl + 8 * 0x20 + 0x1c) = 0;
    *(volatile uint32_t *)(uintptr_t)0x00574be0 = (uint32_t)(uintptr_t)(mgrOn ? mgr : 0);
    st.call<DestroyHwCursors_t>();
    for (int i = 0; i < 8; ++i)                              // heap ptrs out of the table
        if (heapSpr[i]) {
            uint32_t *slot = (uint32_t *)(tbl + i * 0x20 + 0x1c);
            st.ret(*slot == 0 || *slot == (uint32_t)(uintptr_t)heapSpr[i]);
            *slot = 0;
        }
}

typedef void (__attribute__((thiscall)) *SetActiveCursor_t)(int32_t);
// 0x0046ecc0: "thiscall" form with ECX = the cursor index, plain RET (0046ed80). Arms:
// same index with [0x005b1230] == 0 -> straight to 0046ed78 (half the cases), the idx vs
// [0x0054ad08] gate (CMP/JGE 0046ece9, idx -2..10) and the SOFTWARE tail: [0x5b1a84] = idx
// stored BEFORE the hw test (0046ecdf), [0x5b1aa0] = 0, [0x5b1230] = 0 (0046ed24) and
// anim = zero-extended byte [0x005b1a68 + active] with active RE-READ at 0046ed1c
// (0046ed2b/31) - all in the compared .data.
// M145-16: the review row was HALF stale (st.range(-2,10) is already st.range(0,12)-2);
// the true gaps were mgr == 0 pinning away the null-sprite call 0046ed16 (PUSH 0 /
// CALL 0x004e2530, ECX = [0x00574be0] from 0046ecd9) and the hardware block
// 0046ed39..73. Both armed now. mgrOn (3/4): mgr = an st.buf block whose CRITICAL_SECTION
// at +0x140 the body INITIALISES (Q: zeroed CS = hang, memory selftest-kernel-critical-
// section), +0x130 = 0 (SetEvent(NULL) fails benignly), +0x98 != 0 and the save-under
// RECTs mgr+0x9c.. == mgr+0x60.. == 0 == spr+0x04..0x10 so the DDrawUtil_CreateOffscreen-
// Surface block (Ghidra 0x004e2530) is skipped; mgr+0x58 = 1 in the null arm (param_2 == 0
// returns before the tail, and +0x58 == 1 skips its UpdateAndBlitCursor), 0 in the
// hardware arm (spr != 0: first block skipped by mgr+0x5c == 0, tail skipped by +0x58 == 0).
// hwArm needs 0 <= idx < count and entry+0x00 pinned 1; entry+0x1c is pinned to a HEAP
// fake sprite so the 0x004e2270 load path (DDraw bitmap + Mem_Alloc) stays off - the
// fake sprite has +0x00 = 0 (no vtable +0x60 GetSurface / ReLoadBitmapSurface),
// +0x9c = 1 (mgr+0x88 = 0xffffffff), RECTs mgr+0x60.. == mgr+0x9c.. == 0 (DDrawUtil_-
// CreateOffscreenSurface block off), and its timeGetTime cell is on the un-compared
// heap; mgr+0x5c and the table slot keep the raw heap pointer -> recorded, then nulled.
// Non-mgrOn cases keep the old all-off pins (and negative idx forces the out-of-table
// flag cell to 0 so hw cannot go 1 there).
RE_SELFTEST(0x0046ecc0, "Cursor_SetActiveCursor", 300)
{
    // Gate FAIL 2026-11-29: case 297 differed only at 0x0056f974 (SmartHeap bookkeeping
    // inside the 0x0056f920..0x0056fd1f engine window): this body leaks its fake-sprite
    // block (st_prj_crt_malloc, never freed) and the two sides' allocation histories
    // differ. Same recipe as lines 2369/2983 of this file (memory selftest-heap-leak-
    // needs-crt-stdio-ignore). No behaviour claim involved.
    st.ignore(0x0056f920, 0x400);
    uint8_t *tbl = (uint8_t *)(uintptr_t)0x0054ac08;
    g_CursorTableCount_54ad08 = (int32_t)st.range(0, 9);
    const int32_t idx = (int32_t)((int32_t)st.range(0, 12) - 2);
    const bool mgrOn = (st.range(0, 2) != 0);
    // entry 8's flag cell IS the count global (0x54ac08 + 8*0x20 = 0x0054ad08): with
    // mgrOn and idx >= 8 force idx >= count so the SIGNED CMP/JGE at 0046ece9 gives
    // hw = 0 and the un-pinnable cell is never read.
    if (mgrOn && idx >= 8 && g_CursorTableCount_54ad08 > 8)
        g_CursorTableCount_54ad08 = 8;
    const bool inTable = (mgrOn && idx >= 0 && idx < 8 && idx < g_CursorTableCount_54ad08);
    const bool hwArm = (inTable && st.range(0, 1) != 0);        // 0046ed00 MOV EAX,1
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x180);
    st.fill(mgr, 0x180);
    // The fake sprite is a HEAP block: st.ignore only masks global .data/.bss
    // (selftest.cpp:844 - st.buf cells are compared raw), and 0x004e2530 writes
    // timeGetTime() into it (Ghidra's `param_2[0x2b]` is an INT index: byte
    // +0xAC; +0xA0 zeroed, +0xA8 read). Heap is not a compared region, so that
    // cell vanishes from the diff; the block leaks under the SmartHeap ignore.
    uint8_t *spr = (uint8_t *)st_prj_crt_malloc(0xC0);
    st.ret(spr != 0);
    for (int i = 0; i < 0xC0; ++i) spr[i] = 0;                  // +0x00 = 0: no vtable call
    *(uint32_t *)(spr + 0x9c) = 1;                              // mgr+0x88 = 0xffffffff arm
    if (mgrOn) {
        InitializeCriticalSection((LPCRITICAL_SECTION)(mgr + 0x140));
        *(uint32_t *)(mgr + 0x5c) = 0;                          // != spr at entry
        *(uint32_t *)(mgr + 0x98) = 1;                          // + EqualRect -> block off
        *(uint32_t *)(mgr + 0x130) = 0;                         // SetEvent handle
        *(uint32_t *)(mgr + 0x58) = hwArm ? 0u : 1u;            // see comment
        for (int r = 0; r < 4; ++r) {                           // RECTs equal -> create-off
            *(uint32_t *)(mgr + 0x60 + r * 4) = 0;              // block OFF (else
            *(uint32_t *)(mgr + 0x9c + r * 4) = 0;              // DDrawUtil faults)
        }
    }
    for (int i = 0; i < 8; ++i) {
        uint32_t flag, slot1c;
        if (!mgrOn) {
            flag = (uint32_t)st.range(0, 1);
            slot1c = 0;
        } else if (i == idx) {
            flag = hwArm ? 1u : 0u;
            slot1c = hwArm ? (uint32_t)(uintptr_t)spr : 0u;
        } else {
            flag = 0u;                                          // hw decided by entry[idx] only
            slot1c = 0u;
        }
        *(uint32_t *)(tbl + i * 0x20 + 0x00) = flag;
        *(uint32_t *)(tbl + i * 0x20 + 0x1c) = slot1c;
    }
    if (mgrOn && idx < 0)                                       // keep hw = 0 off-table
        *(uint32_t *)(tbl + (ptrdiff_t)idx * 0x20) = 0;         // CMP/JGE is SIGNED (0046ece9)
    uint8_t *starts = (uint8_t *)(uintptr_t)0x005b1a68;   // ONE byte per cursor (8)
    for (int i = 0; i < 8; ++i) starts[i] = (uint8_t)st.range(0, 200);

    *(volatile uint32_t *)(uintptr_t)0x00574be0 = (uint32_t)(uintptr_t)(mgrOn ? mgr : 0);
    g_nCursorActive_5b1a84 = st.range(0, 1) ? idx : (int32_t)((int32_t)st.range(0, 12) - 2);
    g_bManagerSpriteSet_5b1230 = (uint8_t)st.range(0, 1);
    g_nCursorHW_5b1aa0 = (int32_t)st.rand();              // rewritten except in the early arm
    g_nCursorAnim_5b1a7c = (int32_t)st.rand();
    st.call<SetActiveCursor_t>(idx);
    if (hwArm) {
        st.ret(*(volatile uint32_t *)(uintptr_t)0x005b1aa0 == 1);       // 0046ed0b store
        st.ret(*(uint32_t *)(mgr + 0x5c) == (uint32_t)(uintptr_t)spr);  // callee stored spr
        *(uint32_t *)(mgr + 0x5c) = 0;                                  // per-run heap value
        *(uint32_t *)(tbl + (size_t)idx * 0x20 + 0x1c) = 0;             // out of compared data
    }
}

// ---------------------------------------------------------------------------
// 143-R1 (2026-11-28): the four software sprite blitters of the g_DrawSprite /
// g_pfnDrawGlyphRun slots. The rebuild used the ADDRESS sheet+0x14 / +0x18 as the row
// table where the asm loads the table POINTER from there (0046eede, 0046f024, 0046f5a4,
// 0046f6c7: MOV reg,[reg+0x14/0x18]) - the mission-start HUD crash. The sheet built here
// has a real rows8 AND rows16 pointer table, different from the header bytes, so that
// error shows as a mismatch/fault. Frame 64x64, sheets 32x32, w/h/srcX/srcY <= 15/16, so
// every read stays in the sheet even before clipping.
// ---------------------------------------------------------------------------
static StSheet *st_make_sheet_both(re_st_ctx &st, uint8_t *mem, int cols, int rows,
                                   const uint16_t *pal16)
{
    StSheet *sh = (StSheet *)mem;
    st.fill(sh, sizeof(StSheet));                    // header noise (unk fields, atlas...)
    uint8_t **r8 = (uint8_t **)(mem + sizeof(StSheet));
    uint16_t **r16 = (uint16_t **)(r8 + rows);
    uint8_t *p8 = (uint8_t *)(r16 + rows);
    uint16_t *p16 = (uint16_t *)(p8 + (size_t)rows * cols);
    st.fill(p8, (size_t)rows * cols);
    st.fill(p16, (size_t)rows * cols * sizeof(uint16_t));
    for (int i = 0; i < rows * cols; i += 3) { p8[i] = 0; p16[i] = 0; }  // transparent pixels
    for (int r = 0; r < rows; ++r) {
        r8[r] = p8 + (size_t)r * cols;
        r16[r] = p16 + (size_t)r * cols;
    }
    sh->width = (int16_t)cols;
    sh->rows8 = r8;
    sh->rows16 = r16;
    uint32_t palv = (uint32_t)(uintptr_t)pal16;      // +0x10: GlyphRun16's word palette
    memcpy(sh->unk_10, &palv, 4);
    return sh;
}

static StClipRect *st_blit_setup(re_st_ctx &st, StDesc **pdesc, uint16_t **ppal16)
{
    uint16_t *frame = (uint16_t *)st.buf(0, 64 * 64 * sizeof(uint16_t));
    st.fill(frame, 64 * 64 * sizeof(uint16_t));
    int32_t *rowTab = (int32_t *)st.buf(1, 64 * sizeof(int32_t));
    for (int i = 0; i < 64; ++i) rowTab[i] = i * 64;
    StClipRect *clip = (StClipRect *)st.buf(2, sizeof(StClipRect));
    clip->left = (int32_t)st.range(0, 16);
    clip->top = (int32_t)st.range(0, 16);
    clip->right = (int32_t)st.range((uint32_t)clip->left + 1, 64);
    clip->bottom = (int32_t)st.range((uint32_t)clip->top + 1, 64);
    uint16_t *pal16 = (uint16_t *)st.buf(3, 256 * sizeof(uint16_t));
    st.fill(pal16, 256 * sizeof(uint16_t));
    const int kSheet = (int)sizeof(StSheet) + 32 * (int)(sizeof(uint8_t *) + sizeof(uint16_t *))
                     + 32 * 32 * 3;
    StSheet *sh = st_make_sheet_both(st, (uint8_t *)st.buf(4, kSheet), 32, 32, pal16);
    StDesc *d = (StDesc *)st.buf(5, sizeof(StDesc));
    st.fill(d, sizeof(StDesc));
    d->srcX = (int16_t)st.range(0, 15);
    d->srcY = (int16_t)st.range(0, 15);
    d->w = (int16_t)st.range(0, 16);
    d->h = (int16_t)st.range(0, 16);
    d->hotX = (int16_t)st.range(0, 8);
    d->hotY = (int16_t)st.range(0, 8);
    d->pixA = sh;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 64;
    g_BackBufferBits = (uint32_t)(uintptr_t)frame;
    *pdesc = d;
    if (ppal16) *ppal16 = pal16;
    return clip;
}

typedef void (__attribute__((fastcall)) *SpriteDraw_t)(int32_t, int32_t, const StDesc *,
                                                        const StClipRect *, int32_t);
typedef void (__attribute__((fastcall)) *GlyphRun_t)(int32_t, int32_t, const uint8_t *,
                                                      const StDesc *, const StClipRect *);

// 0x0046ee20 Sprite_Draw8Bit fastcall(x, y; desc, clip, flag) RET 0xc - 8-bit frame,
// rows8 table (0046eede).
RE_SELFTEST(0x0046ee20, "Sprite_Draw8Bit", 300)
{
    StDesc *d;
    StClipRect *clip = st_blit_setup(st, &d, NULL);
    int32_t x = (int32_t)st.range(0, 80) - 10, y = (int32_t)st.range(0, 80) - 10;
    st.call<SpriteDraw_t>(x, y, d, clip, (int32_t)st.range(0, 1));
}

// 0x0046ef60 Sprite_Draw16Bit - 16-bit frame, rows16 table (0046f024).
RE_SELFTEST(0x0046ef60, "Sprite_Draw16Bit", 300)
{
    StDesc *d;
    StClipRect *clip = st_blit_setup(st, &d, NULL);
    int32_t x = (int32_t)st.range(0, 80) - 10, y = (int32_t)st.range(0, 80) - 10;
    st.call<SpriteDraw_t>(x, y, d, clip, (int32_t)st.range(0, 1));
}

// 0x0046f4f0 GlyphRun_Blit8Bit fastcall(x, y; colors, desc, clip) RET 0xc - rows8
// (0046f5a4), colors[pixel-1] remap.
RE_SELFTEST(0x0046f4f0, "GlyphRun_Blit8Bit", 300)
{
    StDesc *d;
    StClipRect *clip = st_blit_setup(st, &d, NULL);
    uint8_t *colors = (uint8_t *)st.buf(6, 256);
    st.fill(colors, 256);
    int32_t x = (int32_t)st.range(0, 80) - 10, y = (int32_t)st.range(0, 80) - 10;
    st.call<GlyphRun_t>(x, y, colors, d, clip);
}

// 0x0046f610 GlyphRun_Blit16Bit - rows8 (0046f6c7) + word palette [sheet+0x10] (0046f6c4).
RE_SELFTEST(0x0046f610, "GlyphRun_Blit16Bit", 300)
{
    StDesc *d;
    StClipRect *clip = st_blit_setup(st, &d, NULL);
    uint8_t *colors = (uint8_t *)st.buf(6, 256);
    st.fill(colors, 256);
    int32_t x = (int32_t)st.range(0, 80) - 10, y = (int32_t)st.range(0, 80) - 10;
    st.call<GlyphRun_t>(x, y, colors, d, clip);
}

// ---------------------------------------------------------------------------
// 140z-V5b chunk 3 (session 533): the four remaining kBlitFnSlots software
// blitters - the z-buffer pair 0x0046f220 (8-bit, projectile.cpp:6118) /
// 0x0046f380 (16-bit, :6189) and the 8-bit siblings of the tested 16-bit
// Tile/Masked blits: 0x0046f750 (sibling of 0x0046f8e0) and 0x00470240
// (sibling of 0x004704c0). Same 64x64 frame / 32x32 sheet recipe as the
// I52/143-R1 tests above; st_make_sheet_both carries rows8 (+0x14) AND
// rows16 (+0x18) so a wrong table choice mismatches instead of faulting.
// ---------------------------------------------------------------------------

typedef int32_t (__attribute__((fastcall)) *BlitZ_t)(int32_t, int32_t, int32_t,
                                                     const StDesc *, const StClipRect *);

// Frame 64x64 (WORD-sized slot: the 8-bit twin byte-addresses its first 4096 bytes,
// the 16-bit twin uses the whole slot), z-buffer 64x64 words with the same row-table
// shape (g_pBuf_5bc4e8 entries are PIXEL indices, projectile.cpp:6112/6150).
static StClipRect *st_blitz_setup(re_st_ctx &st, StDesc **pdesc)
{
    uint16_t *frame = (uint16_t *)st.buf(0, 64 * 64 * sizeof(uint16_t));
    st.fill(frame, 64 * 64 * sizeof(uint16_t));
    int32_t *rowTab = (int32_t *)st.buf(1, 64 * sizeof(int32_t));
    for (int i = 0; i < 64; ++i) rowTab[i] = i * 64;
    StClipRect *clip = (StClipRect *)st.buf(2, sizeof(StClipRect));
    clip->left = (int32_t)st.range(0, 16);
    clip->top = (int32_t)st.range(0, 16);
    clip->right = (int32_t)st.range((uint32_t)clip->left + 1, 64);
    clip->bottom = (int32_t)st.range((uint32_t)clip->top + 1, 64);
    uint16_t *zbuf = (uint16_t *)st.buf(3, 64 * 64 * sizeof(uint16_t));
    st.fill(zbuf, 64 * 64 * sizeof(uint16_t));
    int32_t *zRowTab = (int32_t *)st.buf(4, 64 * sizeof(int32_t));
    for (int i = 0; i < 64; ++i) zRowTab[i] = i * 64;
    const int kBoth = (int)sizeof(StSheet) + 32 * (int)(sizeof(uint8_t *) + sizeof(uint16_t *))
                    + 32 * 32 * 3;
    StSheet *sh = st_make_sheet_both(st, (uint8_t *)st.buf(5, kBoth), 32, 32, frame);
    StDesc *d = (StDesc *)st.buf(6, sizeof(StDesc));
    st.fill(d, sizeof(StDesc));
    d->srcX = (int16_t)st.range(0, 15);
    d->srcY = (int16_t)st.range(0, 15);
    d->w = (int16_t)st.range(0, 16);
    d->h = (int16_t)st.range(0, 16);
    d->hotX = (int16_t)st.range(0, 8);
    d->hotY = (int16_t)st.range(0, 8);
    d->pixA = sh;
    d->pixB = sh;
    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 64;
    g_FramePitch2_5b3f88 = 64;                      // 6115/6171: z row advance
    g_BackBufferBits = (uint32_t)(uintptr_t)frame;  // 0x5b8a08 = the 16-bit twin's g_FrameBits
    g_ZBufferBits = (uint32_t)(uintptr_t)zbuf;      // 0x005b7fe8
    g_pBuf_5bc4e8 = zRowTab;                        // z row table (pixel indices)
    *pdesc = d;
    return clip;
}

// 0x0046f220 fastcall(x, y, z, desc, clip) RET 0xc, returns the "drew" flag (6122/6174):
// source BYTE 0 skips with NO z read/write; else store when zbuf >= z16, zbuf = z16.
RE_SELFTEST(0x0046f220, "Sprite_BlitZ8Bit", 300)
{
    StDesc *d;
    StClipRect *clip = st_blitz_setup(st, &d);
    int32_t x = (int32_t)st.range(0, 80) - 10, y = (int32_t)st.range(0, 80) - 10;
    int32_t z = (int32_t)st.range(0, 0xffff);
    st.call<BlitZ_t>(x, y, z, d, clip);
}

// 0x0046f380 same shape; source is the WORD image (rows16 at +0x18), whole-word 0
// transparent, dest word-addressed (6216-24), z test on the low word of z (6225).
RE_SELFTEST(0x0046f380, "Sprite_BlitZ16Bit", 300)
{
    StDesc *d;
    StClipRect *clip = st_blitz_setup(st, &d);
    int32_t x = (int32_t)st.range(0, 80) - 10, y = (int32_t)st.range(0, 80) - 10;
    int32_t z = (int32_t)st.range(0, 0xffff);
    st.call<BlitZ_t>(x, y, z, d, clip);
}

// 0x0046f750: 9 stack args like the 16-bit twin 0x0046f8e0 (w, h, ox, oy, maskX, maskY,
// tile, clip, colorKey), RET 0x24. Pixels are BYTES: rows8 at +0x14, dst =
// g_BackBufferBits + rowStart5b9a38[y] + x byte-addressed (6256-58).
RE_SELFTEST(0x0046f750, "Sprite_TileBlit8Bit", 300)
{
    uint8_t *frame = (uint8_t *)st.buf(0, 64 * 64);
    st.fill(frame, 64 * 64);

    int32_t *rowTab = (int32_t *)st.buf(1, 64 * sizeof(int32_t));
    for (int i = 0; i < 64; ++i)
        rowTab[i] = i * 64;

    StClipRect *clip = (StClipRect *)st.buf(2, sizeof(StClipRect));
    clip->left = (int32_t)st.range(0, 16);
    clip->top = (int32_t)st.range(0, 16);
    clip->right = (int32_t)st.range(clip->left + 1, 64);
    clip->bottom = (int32_t)st.range(clip->top + 1, 64);

    StEntry *tile = (StEntry *)st.buf(3, sizeof(StEntry));
    st.fill(tile, sizeof(StEntry));
    tile->desc.srcX = (int16_t)st.range(0, 15);
    tile->desc.srcY = (int16_t)st.range(0, 15);

    const int kBoth = (int)sizeof(StSheet) + 32 * (int)(sizeof(uint8_t *) + sizeof(uint16_t *))
                    + 32 * 32 * 3;
    StSheet *shA = st_make_sheet_both(st, (uint8_t *)st.buf(4, kBoth), 32, 32, NULL);
    StSheet *shB = st_make_sheet_both(st, (uint8_t *)st.buf(5, kBoth), 32, 32, NULL);
    tile->desc.pixA = shA;
    tile->desc.pixB = shB;

    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 64;
    g_BackBufferBits = (uint32_t)(uintptr_t)frame;

    int32_t x = (int32_t)st.range(0, 80) - 10;
    int32_t y = (int32_t)st.range(0, 80) - 10;
    int32_t w = (int32_t)st.range(0, 64);
    int32_t h = (int32_t)st.range(0, 64);
    int32_t ox = (int32_t)st.range(0, 31);
    int32_t oy = (int32_t)st.range(0, 31);
    int32_t colorKey = (int32_t)st.range(0, 1);

    st.call<TileBlit16_t>(x, y, w, h, ox, oy, 15, 15, tile, clip, colorKey);
}

// 0x00470240: (x, y; spr, mask, clip, colorKey) RET 0x10, the 8-bit sibling of
// 0x004704c0 - sprite rows8 at +0x14 (6349), dest byte-addressed (6350-51), the
// per-pixel 8-bit mask gate (6352-55) as in the 16-bit twin's test above.
RE_SELFTEST(0x00470240, "Sprite_MaskedBlit8Bit", 300)
{
    StEntry *spr = (StEntry *)st.buf(0, sizeof(StEntry));
    st.fill(spr, sizeof(StEntry));
    StEntry *mask = (StEntry *)st.buf(1, sizeof(StEntry));
    st.fill(mask, sizeof(StEntry));

    StClipRect *clip = (StClipRect *)st.buf(2, sizeof(StClipRect));
    clip->left = 0;
    clip->top = 0;
    clip->right = 32;
    clip->bottom = 32;

    const int kBoth = (int)sizeof(StSheet) + 32 * (int)(sizeof(uint8_t *) + sizeof(uint16_t *))
                    + 32 * 32 * 3;
    uint8_t *sA = (uint8_t *)st.buf(3, 2 * kBoth);
    spr->desc.pixA = st_make_sheet_both(st, sA, 32, 32, NULL);
    spr->desc.pixB = st_make_sheet_both(st, sA + kBoth, 32, 32, NULL);
    uint8_t *sM = (uint8_t *)st.buf(4, 2 * kBoth);
    mask->desc.pixA = st_make_sheet_both(st, sM, 32, 32, NULL);
    mask->desc.pixB = st_make_sheet_both(st, sM + kBoth, 32, 32, NULL);

    int32_t *rowTab = (int32_t *)st.buf(5, 32 * sizeof(int32_t));
    for (int i = 0; i < 32; ++i)
        rowTab[i] = i * 32;
    uint8_t *fb = (uint8_t *)st.buf(6, 32 * 32);
    st.fill(fb, 32 * 32);

    g_RowStartTable_5b9a38 = rowTab;
    g_FrameWidth_5b3f90 = 32;
    g_BackBufferBits = (uint32_t)(uintptr_t)fb;

    spr->desc.srcX = (int16_t)st.range(0, 4);
    spr->desc.srcY = (int16_t)st.range(0, 4);
    spr->desc.w = (int16_t)st.range(1, 16);
    spr->desc.h = (int16_t)st.range(1, 16);
    spr->desc.hotX = (int16_t)st.range(0, 4);
    spr->desc.hotY = (int16_t)st.range(0, 4);

    mask->desc.srcX = (int16_t)st.range(0, 4);
    mask->desc.srcY = (int16_t)st.range(0, 4);
    mask->desc.w = (int16_t)st.range(1, 16);
    mask->desc.h = (int16_t)st.range(1, 16);
    mask->desc.x = (int16_t)st.range(0, 8);
    mask->desc.y = (int16_t)st.range(0, 8);

    int32_t x = (int32_t)st.range(0, 16);
    int32_t y = (int32_t)st.range(0, 16);
    int32_t colorKey = (int32_t)st.range(0, 1);

    st.call<MaskedBlit16_t>(x, y, spr, mask, clip, colorKey);
}
