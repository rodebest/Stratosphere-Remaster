// Rebuilt from strat.exe v1.00: CProjectileOrEffect (projectiles, resource chunks, visual
// effects) - Phase 2 Milestone 67, range 0x00466590..0x00469e20.
// Every function was mapped from decomp/strat_all.asm (convention, stack args, RET n, x87 order).
// Floating point: each expression keeps the original operand order (x87 is not associative),
// and FCOM branches use the X87_* helpers so NaN takes the same path as in the original.
// Functions of this batch call each other through their original VA (see projectile.h).
#include "projectile.h"
#include "world.h"     // CWorldModelSlot (the 0x20 model-record slot read by payload 7, I51 chunk 4)
#include "strat.h"
#include "x87.h"   // x87_ftol (MSVC __ftol 0x005283d0 truncation), I51
#include "shared_structs.h" // H2 (session 186): SBeamSlot - one definition there
#include <math.h>
#include <string.h>
#include <stddef.h>   // offsetof (I52 chunk 3 static asserts)
#include "../data/globals.h"

// I51 chunk 4: ExecuteSpecialPayload (0x0046c840) is rebuilt at the bottom of this file;
// forward declaration so the bodies above (0046c80b/0046bfc6/0046c109 call sites) reach
// the RE_REPLACE'd version.
void __attribute__((thiscall)) ExecuteSpecialPayload(CProjectile *self);

// I52 chunk 1: the two hull checks (0x0046d7a0 / 0x0046de90) are rebuilt at the bottom of
// this file; forward declarations so CollisionUpdate's mode switch (0046bcac/0046bb95) and
// case 1/2 arms reach the RE_REPLACE'd versions instead of the old FortHullCheckFn macros.
uint32_t __attribute__((thiscall)) Proj_CheckFortress3DHexGrid(CProjectile *self, uint32_t fortBits);
uint32_t __attribute__((thiscall)) Proj_CheckFortressDomeSphere(CProjectile *self, uint32_t fortBits);

// I52 chunk 4: Proj_CheckFortressHullPolygonCollision (0x0046d960),
// Fortress_ConvertAttachedEffectsToWorldProjectiles (0x0046e2b0) and
// Proj_SpawnRadialSubMunitions (0x0046e8f0) are rebuilt further down this file; forward
// declarations so the call sites 0046bcb6 / 0x0049c1d0-side users and the header macro
// Proj_SpawnRadialSubMunitions (projectile.h:180) reach the RE_REPLACE'd versions.
uint32_t __attribute__((thiscall)) Proj_CheckFortressHullPolygonCollision(CProjectile *self, uint32_t fortBits);
// NarrowTop (0x0046d1d0, I81 chunk 2+3 session 403) rebuilt further down; forward decl so
// CollisionUpdate's case arms (its old FortHullCheckFn RE_FUNC macro was dropped) and the
// 0x0046d7a0 sibling area reach the C version.
uint32_t __attribute__((thiscall)) NarrowTop(CProjectile *self, uint32_t teamMask);
void __attribute__((thiscall)) Fortress_ConvertAttachedEffectsToWorldProjectiles(CFortress *self, uint32_t mask);
// Proj_CopyStateFrom (0x0046e5b0, rebuilt in chunk 2) is defined further down this file; 0x0046e2b0
// above calls it in-TU, and Fortress_TransformLocalPointToWorld (0x0046e500) is defined before it.
void __attribute__((thiscall)) Proj_CopyStateFrom(CProjectileOrEffect *self, CProjectileOrEffect *src);
void __attribute__((thiscall)) Proj_SpawnRadialSubMunitions(CProjectile *self, int32_t count,
                                                            int32_t archIdx, float radius,
                                                            float dy, float d17c);

// I52 chunk 3: Beam_AddBeam (0x00470ad0) is rebuilt at the bottom of this file; the old
// BeamAddFn/RE_FUNC macro pair in projectile.h is removed, so the call site 0046a0f6
// (ECX = EDX = &v, float duration on the stack, RET 4) reaches the RE_REPLACE'd version.
void __attribute__((fastcall)) Beam_AddBeam(const int32_t *pos, const int32_t *target, float duration);

namespace {

// Unlink from the current list and push onto *activeHead. Inlined by the original in
// 0x466d80/0x467050/0x4671d0/0x467380 and identical to 0x467020.
inline void Proj_RelinkToActive(CProjectile *p)
{
    if (p->prev)
        p->prev->next = p->next;
    if (p->next)
        p->next->prev = p->prev;
    CProjectile **head = p->activeHead;
    p->next = *head;
    *head = p;
    p->prev = (CProjectile *)p->activeHead;  // head variable acts as a node (next at +0)
    if (p->next)
        p->next->prev = p;
}

// Fortress-local -> world transform used 4x by 0x466670 (same op order in all four blocks).
// M142-fix-3 (1998 x87 replay of block 1 0x004666c6-0x00466773): cos#1 result round-trips
// dword (004666ea FSTP [ESP+0x20] / 004666f7 FLD), and cos#2 result is spilled rounded for
// only one operand (004666fd FST [ESP+0xc] / 00466711 FLD - the sf in c*z - sf*x); both are
// exact float32 table values either way. The two products, the FADDP (00466729) and the two
// FADD mem (00466733/0046673f) stay on the FPU stack until ONE FSTP dword per result
// (00466747/00466757/0046676b). c/s/x/y/z are therefore long double (docs/excess_precision_
// audit.md rule) so -ffloat-store cannot round the sums before the final store; value-identical
// in the default -O2 build (float->long double widening). Block 2 004667de FADDP ST3/FSUBP
// 004667e6 and block 4 00466917 FADDP/00466949 FSUBP are the same commutative pair.
inline void Fort_LocalToWorld(Vec3f *v, CFortress *f)
{
    long double c = FastMath_Cos(f->heading);
    long double s = FastMath_Cos(f->heading - kF_Pi * kF_Half);
    long double x = v->x, y = v->y, z = v->z;
    v->x = (c * x + s * z) + f->posX;
    v->y = y + f->posY;
    v->z = (c * z - s * x) + f->posZ;
}

// Shot statistics shared by the three weapon spawners (0x467179 / 0x467328 / 0x4674f8).
inline void Proj_CountShot(CProjectile *p, int8_t slotArg)
{
    if (g_GameStats_5bc4a8 && CGameStatsScreen_GetActiveSlotOrDefault(g_GameStats_5bc4a8, p->isLocal, slotArg) && !(p->ownerId & 0x10))
        CGameStatsScreen_AddShotsFired(g_GameStats_5bc4a8, p->ownerId, 1);
}

// Guided-weapon registration (model 0x3C) in the owner fortress (0x467126 etc.).
inline void Fort_AddGuided(CFortress *f, CProjectile *p)
{
    int32_t n = f->guidedCount;
    if (n >= 8)
        return;
    for (int32_t i = 0; i < n; i++)
        if (f->guided[i] == p)
            return;
    f->guided[n] = p;
    f->guidedCount = f->guidedCount + 1;
}

} // namespace

// 0x466590: thiscall(int unused), RET 4. Clears every reference to this projectile (fortresses,
// script VM, other projectiles' targets), unregisters it from the network and returns it to
// its free list. RETURNS the old active-list next: 0x004665ea MOV EAX,[ESI] after NetUnregister,
// before the unlink, and EAX is untouched until RET. Every caller walks a list with it
// (p = Deactivate(p): 0x004e4926, 0x004acb45, 0x0041a9cb, 0x004a40c9). W11 session 5: the void
// version left a stray EAX for those loops.
CProjectile *__thiscall Proj_DeactivateAndReturnToPool(CProjectile *self, int unused)
{
    (void)unused;
    for (CFortress *f = g_pEntityListHead_574c80; f; f = f->next)
        Fort_OnProjDestroyed(f, self);
    CScriptVM_ClearProjectileReferences(g_MissionScriptVM_5bdeac, self);
    for (CProjectile *q = g_pObjListA_5acc40; q; q = q->next) {
        Target_OnEntityGone(&q->source, self);
        Target_OnEntityGone(&q->target, self);
    }
    Proj_NetUnregister(self);
    CProjectile *const oldNext = self->next;          // 0x004665ea MOV EAX,[ESI]
    if (self->prev)
        self->prev->next = self->next;
    if (self->next)
        self->next->prev = self->prev;
    CProjectile **head = self->freeHead;
    self->next = *head;
    *head = self;
    self->prev = (CProjectile *)self->freeHead;
    if (self->next)
        self->next->prev = self;
    return oldNext;                                   // EAX since 0x004665ea
}
RE_REPLACE_SIG(0x00466590, Proj_DeactivateAndReturnToPool, "projectile", "56578b3d80");

// 0x466620: thiscall(), RET. Destructor body: deletes the owned object at +0xE8 (vtable slot 0
// with 1 = delete), frees the two heap blocks and clears the list links.
void __thiscall Proj_Destroy(CProjectile *self)
{
    if (self->subObj)
        (*(DtorFn *)*(void **)self->subObj)(self->subObj, 1);
    self->subObj = 0;
    Mem_Free(self->buf0fc);
    Mem_Free(self->buf104);
    self->freeHead = 0;
    self->activeHead = 0;
    self->prev = 0;
    self->next = 0;
}
RE_REPLACE_SIG(0x00466620, Proj_Destroy, "projectile", "568bf15733");

// 0x466670: thiscall(CFortress *f), RET 4. Fortress f is being destroyed: drop it as owner and
// source, downgrade both attack targets, and if this projectile is attached to f, convert its
// position, previous position and both check positions to world space and detach it.
void __thiscall Proj_OnFortressDestroyed(CProjectile *self, CFortress *f)
{
    if (self->ownerFort == f)
        self->ownerFort = 0;
    if (self->sourceFort == f)
        self->sourceFort = 0;
    Target_OnFortGone(&self->source, f);
    Target_OnFortGone(&self->target, f);
    if (self->parentMatrix != f->matrix)
        return;
    Fort_LocalToWorld(&self->pos, f);
    Fort_LocalToWorld(&self->prevPos, f);
    Fort_LocalToWorld(&self->terrCheckPos, f);
    Fort_LocalToWorld(&self->fortCheckPos, f);
    self->parentMatrix = 0;
}
RE_REPLACE_SIG(0x00466670, Proj_OnFortressDestroyed, "projectile", "83ec105356");

// 0x466990: thiscall(CFortressComponent *c), RET 4. Component c is being destroyed.
void __thiscall Proj_OnComponentDestroyed(CProjectile *self, CFortressComponent *c)
{
    Target_OnCompGone(&self->source, c);
    Target_OnCompGone(&self->target, c);
}
RE_REPLACE_SIG(0x00466990, Proj_OnComponentDestroyed, "projectile", "56578b7c24");

// 0x466a90: thiscall(ProjArchetype *a, const Vec3f *pos), RET 8. Common spawn initialisation:
// position, archetype, model, random start age, check timers (power-of-two periods with a random
// phase), animation channel state.
#undef Proj_InitFromArchetype  // H1: projectile.h macro vs this definition (world_editor.cpp pattern)
void __thiscall Proj_InitFromArchetype(CProjectile *self, ProjArchetype *a, const Vec3f *pos)
{
    self->pos = *pos;
    self->prevPos = *pos;
    self->terrCheckPos = *pos;
    self->fortCheckPos = *pos;
    self->source.type = 0;
    self->target.type = 0;
    self->spawnTick = g_TickCounter + g_TickInFrame;
    self->cruiseStage = 0;
    self->arch = a;
    self->collisionFlags = a->collisionMask;
    self->model = (ProjModelData *)*CEditorModelDescriptor_GetOrLoadModelPtr(PROJ_MODEL_DESCS + a->modelId * 0x20);
    self->i180 = 0xf;
    self->i184 = 0;
    F32_SetBits(&self->accX, 0);
    F32_SetBits(&self->accZ, 0);
    self->age = Crt_Rand() & 7;
    a = self->arch;
    self->maxAge = a->maxAgeTicks;
    F32_SetBits(&self->expireAge, 0);
    self->matrixInit = 0;
    F32_SetBits(&self->prevVelY, 0);
    F32_SetBits(&self->vel.x, 0);
    F32_SetBits(&self->vel.y, 0);
    F32_SetBits(&self->vel.z, 0);
    F32_Copy(&self->damage, &a->baseDamage);

    self->terrCheckMs = a->terrCheckMs;
    self->terrCheckShift = Proj_PeriodShift(self->terrCheckMs);
    int32_t now = g_GameMs;
    self->terrCheckNext = now - (int32_t)(Crt_Rand() & (self->terrCheckMs - 1));

    self->fortCheckMs = self->arch->fortCheckMs;
    self->fortCheckShift = Proj_PeriodShift(self->fortCheckMs);
    now = g_GameMs;
    self->fortCheckNext = now - (int32_t)(Crt_Rand() & (self->fortCheckMs - 1));

    self->mineCheckMs = self->arch->mineCheckMs;
    self->mineCheckShift = Proj_PeriodShift(self->mineCheckMs);
    now = g_GameMs;
    self->mineCheckNext = now - (int32_t)(Crt_Rand() & (self->mineCheckMs - 1));

    memset(self->anim, 0, sizeof(self->anim));  // REP STOSD 0x11 dwords at 0x466ca9
    a = self->arch;
    self->anim[a->animChannel] = self->model->frames * a->animStart;

    a = self->arch;
    ProjModelData *m = self->model;
    self->animStep = (float)((long double)PROJ_RAND_SCALE[Crt_Rand() & 7]
                             * (long double)a->animSpeed * (long double)m->frames);
    // A956a (session 529): the asm keeps the FMUL product in ST(0) at 80-bit for
    // the > 1.0 test (FLD [EDI+4ch/50h/54h], FMUL [EBP+0xa], FST field rounds the
    // FIELD at 0x00466cfa/0x00466d1f/0x00466d3e, then FCOMP qword [0x0053c438]
    // = kD_One at 0x00466d00/0x00466d19/0x00466d38 compares the UNROUNDED
    // product; FNSTSW/TEST AH,0x41 jumps when <= 1.0 or unordered). long double
    // matches that shape. No observable difference here: if the float-rounded
    // product is exactly 1.0f the 1.0f clamp rewrites the same bits, and float
    // rounding never takes a value <= 1.0 above 1.0.
    long double v = (long double)a->animMin * m->frames;
    self->animMin = v;
    if (v > kD_One)
        self->animMin = 1.0f;
    v = (long double)a->animMax * m->frames;
    self->animMax = v;
    if (v > kD_One)
        self->animMax = 1.0f;
    v = (long double)a->animEnd * m->frames;
    self->animEnd = v;
    if (v > kD_One)
        self->animEnd = 1.0f;
    self->animLoops = a->animLoops;
    self->parentMatrix = 0;
    self->attachedFort = 0;
    self->isLocal = 0;
    self->netId = 0;
}
RE_REPLACE_SIG(0x00466a90, Proj_InitFromArchetype, "projectile", "8b44240853");
// H1: re-activate the projectile.h macro right after the definition (its old
// Proj_InitFromArchetype_VA text was this same RE_FUNC cast), so the calls below keep
// going through the 0x00466a90 VA (= A/B-able) and the machine code stays identical.
#define Proj_InitFromArchetype RE_FUNC(ProjInitFn, 0x00466a90)

// 0x466d80: thiscall(ProjArchetype *a, const Vec3f *pos, uint8_t *ent), RET 0xC. Spawns a shot of
// a world entity (turret, hazard) ent (byte +0x174 = owner id) or of nobody (ent = 0).
void __thiscall Proj_SpawnFromWorldEntity(CProjectile *self, ProjArchetype *a, const Vec3f *pos, uint8_t *ent)
{
    Proj_RelinkToActive(self);
    Proj_InitFromArchetype(self, a, pos);
    Proj_NetRegister(self, 1, 0);
    if (a->soundCue != -1 && self->isLocal)
        SoundSetChannelPos(g_SoundMgr_5b78c8, a->soundCue, pos->x, pos->y, pos->z, 0);
    self->sourceFort = 0;
    self->ownerFort = 0;
    if (!ent) {
        self->ownerId = (int8_t)0xff;
        self->pendingDestroy = 0;
        return;
    }
    self->pendingDestroy = 0;
    self->ownerId = (int8_t)(ent[0x174] | 0x10);
}
RE_REPLACE_SIG(0x00466d80, Proj_SpawnFromWorldEntity, "projectile", "53568bf157");

// 0x466e50: thiscall(ProjArchetype *a, const Vec3f *pos, CFortress *f, int32_t netId), RET 0x10.
// Spawns an effect, optionally attached to fortress f (pos is then fortress-local). netId != 0
// binds a remote id; a host-side fortress effect takes a sub-object id; otherwise it gets a new
// local id, is replicated to the other players and plays its sound at the world position.
#undef Proj_SpawnEffect
void __thiscall Proj_SpawnEffect(CProjectile *self, ProjArchetype *a, const Vec3f *pos, CFortress *f, int32_t netId)
{
    Proj_LinkActive_VA(self);
    Proj_InitFromArchetype(self, a, pos);
    if (netId) {
        Proj_NetRegister(self, 0, netId);
    } else if (g_NetSession_574644 && f && f->subIdLimit != f->nextSubId) {
        int32_t id;
        CGameEntity_AllocateSubObjectNetId(f, &id);
        Proj_NetRegister(self, 0, id);
    } else {
        Proj_NetRegister(self, 1, 0);
        if (g_NetSession_574644 && f)
            CNetEntityProxy_SendSequencedEffect_30(f->netProxy, self->netId, a->id, pos);
        if (a->soundCue != -1) {
            float x, y, z;
            if (f) {
                // A956a x87 shape (session 529): s/s2 are spilled to a 4-byte
                // slot and reloaded across the next FastMath_Cos call (0x00466f37
                // FSTP [ESP+0x24] / 0x00466f41 FLD; 0x00466f85/0x00466f92), so
                // volatile forces that store; c/c2 are consumed straight from
                // ST(0) after the CALLs (0x00466f3c CALL then 0x00466f47 FMUL
                // [EDI]; 0x00466f8a CALL then 0x00466f8f FMUL [EDI+8]), so long
                // double. No observable difference either way: FastMath_Cos
                // 0x004ada30 is a float TABLE lookup (Ghidra this session: FLD
                // table entry, optional negate) so its return value is already
                // an exact float and the spill cannot round anything.
                volatile float s = FastMath_Cos((float)((long double)f->heading
                                                        - (long double)kF_Pi * (long double)kF_Half));
                long double c = FastMath_Cos(f->heading);
                y = f->posY;  // 0x466f1e: the local y is not added (original behaviour)
                x = (float)((c * (long double)pos->x + (long double)s * (long double)pos->z)
                            + (long double)f->posX);
                volatile float s2 = FastMath_Cos((float)((long double)f->heading
                                                         - (long double)kF_Pi * (long double)kF_Half));
                long double c2 = FastMath_Cos(f->heading);
                z = (float)((c2 * (long double)pos->z + (long double)f->posZ)
                            - (long double)s2 * (long double)pos->x);
            } else {
                x = pos->x;
                y = pos->y;
                z = pos->z;
            }
            SoundSetChannelPos(g_SoundMgr_5b78c8, a->soundCue, x, y, z, 0);
        }
    }
    self->sourceFort = 0;
    self->ownerFort = 0;
    if (!f)
        self->ownerId = (int8_t)0xff;
    else
        self->ownerId = f->ownerId;
    if (f) {
        self->attachedFort = f;
        self->parentMatrix = f->matrix;
    }
    self->pendingDestroy = 0;
}
RE_REPLACE_SIG(0x00466e50, Proj_SpawnEffect, "projectile", "83ec0c5355");
#define Proj_SpawnEffect RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, const void *, void *, int32_t), 0x00466e50)

// 0x467020: thiscall(), RET. Moves this to the head of its active list.
void __thiscall Proj_LinkActive(CProjectile *self)
{
    Proj_RelinkToActive(self);
}
RE_REPLACE_SIG(0x00467020, Proj_LinkActive, "projectile", "8b410485c0");

// 0x467050: thiscall(ProjArchetype *a, CFortress *f, const Vec3f *pos), RET 0xC. Shot fired by
// fortress f. f == 0 is dereferenced at 0x4670ea (+0x2E0) like the original.
void __thiscall Proj_SpawnFromFortress(CProjectile *self, ProjArchetype *a, CFortress *f, const Vec3f *pos)
{
    Proj_RelinkToActive(self);
    Proj_InitFromArchetype(self, a, pos);
    Proj_NetRegister(self, 1, 0);
    if (a->soundCue != -1)
        SoundSetChannelPos(g_SoundMgr_5b78c8, a->soundCue, pos->x, pos->y, pos->z, 0);
    self->sourceFort = f;
    self->ownerFort = f;
    if (f && (f->flags1d7c & 8))
        F32_SetBits(&self->damage, 0x47c35000);  // 100000.0f
    ProjArchetype *pa = self->arch;
    if (f->flags2e0 & 0x100000)
        self->maxAge = (int32_t)(pa->maxAgeTicks * kF_1_2);
    else
        self->maxAge = pa->maxAgeTicks;
    if (pa->modelId == 0x3c && f)
        Fort_AddGuided(f, self);
    int8_t id = self->ownerFort->ownerId;
    self->ownerId = id;
    Proj_CountShot(self, id);
    self->parentMatrix = 0;
    self->pendingDestroy = 0;
}
RE_REPLACE_SIG(0x00467050, Proj_SpawnFromFortress, "projectile", "53568bf157");

// 0x4671d0: thiscall(ProjArchetype *a, CFortressComponent *c, const Vec3f *pos), RET 0xC.
// Shot fired by weapon component c; takes c's target and records c as the source.
// ownerFort == 0 is dereferenced at 0x467283 like the original.
void __thiscall Proj_SpawnFromComponent(CProjectile *self, ProjArchetype *a, CFortressComponent *c, const Vec3f *pos)
{
    Proj_RelinkToActive(self);
    Proj_InitFromArchetype(self, a, pos);
    Proj_NetRegister(self, 1, 0);
    if (a->soundCue != -1)
        SoundSetChannelPos(g_SoundMgr_5b78c8, a->soundCue, pos->x, pos->y, pos->z, 0);
    self->sourceFort = c->fortress;
    CFortress *f = c->ownerFortress;
    self->ownerFort = f;
    if (f && (f->flags1d7c & 8))
        F32_SetBits(&self->damage, 0x47c35000);  // 100000.0f
    ProjArchetype *pa = self->arch;
    if (self->ownerFort->flags2e0 & 0x100000)
        self->maxAge = (int32_t)(pa->maxAgeTicks * kF_1_2);
    else
        self->maxAge = pa->maxAgeTicks;
    f = self->ownerFort;
    if (pa->modelId == 0x3c && f)
        Fort_AddGuided(f, self);
    self->ownerId = c->ownerPlayer;
    self->source.type = 1;
    self->source.obj = c;
    self->target = c->target;
    Proj_CountShot(self, self->ownerId);
    self->parentMatrix = 0;
    self->pendingDestroy = 0;
}
RE_REPLACE_SIG(0x004671d0, Proj_SpawnFromComponent, "projectile", "538bd95556");

// 0x467380: thiscall(ProjArchetype *a, CProjectile *parent, const Vec3f *pos), RET 0xC.
// Sub-munition: inherits owner, source fortress, owner id, source and target from parent.
void __thiscall Proj_SpawnSubMunition(CProjectile *self, ProjArchetype *a, CProjectile *parent, const Vec3f *pos)
{
    Proj_RelinkToActive(self);
    Proj_InitFromArchetype(self, a, pos);
    Proj_NetRegister(self, 1, 0);
    if (a->soundCue != -1)
        SoundSetChannelPos(g_SoundMgr_5b78c8, a->soundCue, pos->x, pos->y, pos->z, 0);
    self->sourceFort = parent->sourceFort;
    CFortress *f = parent->ownerFort;
    self->ownerFort = f;
    if (f && (f->flags1d7c & 8))
        F32_SetBits(&self->damage, 0x47c35000);  // 100000.0f
    if (self->ownerFort) {
        if (self->ownerFort->flags2e0 & 0x100000)
            self->maxAge = (int32_t)(self->arch->maxAgeTicks * kF_1_2);
        else
            self->maxAge = self->arch->maxAgeTicks;
    }
    f = self->ownerFort;
    if (self->arch->modelId == 0x3c && f)
        Fort_AddGuided(f, self);
    int8_t id = parent->ownerId;
    self->ownerId = id;
    self->source = parent->source;
    self->target = parent->target;
    self->parentMatrix = 0;
    Proj_CountShot(self, id);
    self->pendingDestroy = 0;
}
RE_REPLACE_SIG(0x00467380, Proj_SpawnSubMunition, "projectile", "538bd95556");

// 0x467550: thiscall(ProjArchetype *a, const Vec3f *pos, const Vec3f *vel), RET 0xC. Unattached
// effect with an initial velocity and the archetype's gravity.
void __thiscall Proj_SpawnWithVelocity(CProjectile *self, ProjArchetype *a, const Vec3f *pos, const Vec3f *vel)
{
    Proj_SpawnEffect(self, a, pos, 0, 0);
    self->vel = *vel;
    F32_Copy(&self->gravity, &self->arch->gravity);
}
RE_REPLACE_SIG(0x00467550, Proj_SpawnWithVelocity, "projectile", "8b44240856");

// 0x4675a0: thiscall(), RET. One simulation tick: save previous state, then simulate locally or
// apply network updates; the owner sends a state update on the last tick of the frame.
void __thiscall Proj_UpdatePhysicsStep(CProjectile *self)
{
    F32_Copy(&self->prevVelY, &self->vel.y);
    self->prevPos = self->pos;
    if (self->isLocal)
        Proj_SimulateMovementStep(self);
    else
        Proj_NetReceive(self, g_TickInFrame);
    if (g_NetSession_574644 && self->isLocal && g_TickInFrame == g_TicksThisFrame - 1)
        Proj_NetSendState(self);
}
RE_REPLACE_SIG(0x004675a0, Proj_UpdatePhysicsStep, "projectile", "568bf18b86");

// 0x00467620: thiscall(), RET. The per-tick movement simulation of one LOCAL projectile/effect
// ("Proj_Simulate" in docs/subsystems/terrain_map.md; last M067 fn, I80 final chunk, 5555 B).
// pos += vel, then a switch on arch->physicsType (+0x02, MOVSX, DEC/CMP 0xb, JA default, outer
// jump table 0x00468bd4), then the type-8/0x15 posture block and age++ (0x00468a41..0x00468bce:
// RET after POPx4 + ADD ESP,0x14 -> plain RET 0).
// The shared bodies (apply_gravity, the 0.95 submerged drag, the water/ground impact bounce and
// the +/-0.4 roller bounce of types 6/9) exist ONCE in the image and are reached from several
// arms through the nested jump tables (JMP [ECX*4+0x00468c14] seen at 0x00467af3); the rebuild
// models that with gotos. Case 12's state bodies are inlined copies.
// THIS session (asm 133897..135432 of decomp/strat_all.asm read whole): every call site, RET n
// and .rdata constant below was seen. Two reply/Ghidra deviations FIXED:
//  - the '+' (0x2b) branch gate is anim[1] >= 0.0 (0x0046780c FCOMP kF_Zero; TEST AH,0x40; JNZ
//    post), NOT Ghidra's "!= 0.0": anim[1] == 0.0 DOES enter the branch;
//  - every "stop bouncing" guard tests the !(a > b) flag pair (TEST AH,0x41, zeroing also for
//    UNORDERED) - modelled with X87_C0C3, Ghidra's plain "<=" is wrong for NaN.
// Distance sums stay 80-bit (exact FMULs, FADDP, FSQRT, ONE float rounding) -> long doubles.
// g_GroundY (0x00589a90) is the water/buoyancy surface of types 3/5/12;
// g_DefaultWeatherCamY_589a84 (0x00589a84) the ground base of types 7/11.
// H1 (2026-11-13): the projectile.h macro (was Proj_Simulate_VA) now carries the
// rebuilt name; undefine it here so the definition and the RE_REPLACE_SIG at :1050
// below use the identifier. The VA call at :468 keeps the macro; nothing later does.
#undef Proj_SimulateMovementStep
void __attribute__((thiscall)) Proj_SimulateMovementStep(CProjectile *self)
{
    // 0x00467629..0x0046767c: three FADD dwords, each sum rounded once at its own FST/FSTP.
    // x87expr THIS session:
    //   00467655 slot[E-0xc] = ([ESI+0x154] + [ESI+0x16c])   (FST dword -> x)
    //   00467667 slot[E-0x14] = ([ESI+0x158] + [ESI+0x170])  (FST dword -> y)
    //   0046766d slot[E-0x10] = ([ESI+0x15c] + [ESI+0x174])  (FST dword -> z)
    //   00467673/76/7c FSTP dword [EBP=+0x16c]/[+0x170]/[+0x174] (same rounded values)
    // Those slots, not the FPU values, are what every later test and subtraction reads
    // (004678b3/00467b23/00467e7d FCOMPP of the y slot; 0046851f FLD [ESP+0x10];
    // 0046881d/00468823 FSUB [ESP+0x18]/[ESP+0x14] for the case-7 intercept;
    // 0046797b/00467981 read the fields as dwords). projectile.cpp has NO
    // `#pragma GCC optimize("excess-precision=standard")` (grep THIS session: the only
    // "excess-precision" text in the file is the comment at :1101), so under the
    // -std=gnu++17 default -fexcess-precision=fast g++ may keep the 80-bit sum in a
    // register for the compares AND for the later reads of pos.x/pos.y/pos.z
    // (store-forwarding). volatile float makes every use a real dword round-trip, which
    // is what 1998 does (review 1126 #18, ledger F3).
    long double s80x = (long double)self->vel.x + (long double)self->pos.x;
    long double s80y = (long double)self->vel.y + (long double)self->pos.y;
    long double s80z = (long double)self->vel.z + (long double)self->pos.z;
    volatile float newX = (float)s80x;   // slot E-0xc
    volatile float newY = (float)s80y;   // slot E-0x14
    volatile float newZ = (float)s80z;   // slot E-0x10
    self->pos.x = newX;                  // FSTP [EBP], EBP = self+0x16c
    self->pos.y = newY;                  // the water/ground state machines use this float
    self->pos.z = newZ;

    ProjArchetype *a = self->arch;               // 0x0046765f MOV ECX,[ESI+0x144]
    uint8_t state;
    uint8_t turnDir;
    long double sumSq;
    long double pitch80;
    float ac;
    // Declared at function scope (not in case 12): the switch has gotos into it and C++
    // rejects a jump that crosses an initialization ("jump to case label", seen in the
    // syntax check of this session).
    volatile float vxs, vzs;   // 0x004682a7/0x004682ad velocity dword reload (type 12)

    switch (a->physicsType) {
    case 1: {
        float oldVy = self->vel.y;
        volatile float newVy = (float)((long double)oldVy - (long double)self->gravity);     // 0x00467697..0x004676b1
        self->vel.y = newVy;
        if (a->modelId == 0x2b) {                // CMP CL,0x2b '+' 0x004676ba
            // G0221/asm re-read THIS session: 0x00467806 FLD [ESI+0xa8]=anim[1],
            // 0x0046780c FCOMP [0x0053c42c]=0.0f, 0x00467814 TEST AH,0x40 (C3 only:
            // equal or unordered), 0x00467817 JNZ 0x00468a41. The block runs for
            // anim[1] < 0 OR > 0 (any nonzero, ordered); == 0.0f or NaN skips it.
            // Old !X87_C0 (a >= 0) entered at == 0.0 and skipped negatives: wrong.
            if (!X87_C3(self->anim[1], kF_Zero)) {   // not (== 0.0 or unordered)
                CFortressComponent *comp = (CFortressComponent *)self->source.obj; // [ESI+0x134]
                CComponentDef *def = comp->def;      // 0x0046782d MOV EDX,[EAX+0x54c]
                float ang = (float)((long double)self->sourceFort->heading   // FLD [EDI+0x20c]
                                    + (long double)def->angleOffset          // FADD [EDX+0xdc]
                                    + (long double)def->aimParam1bc          // FADD [EDX+0x1bc]
                                    + (long double)comp->placementAngle);    // FADD [EAX+0x5c4]
                FastMath_NormalizeAngleRadians(&ang);          // LEA ECX,[ESP+0x18]; 0x0046784f
                // 0x00467854..0x00467870: (ang+pi) / (2*pi): FLD pi, FADD pi, FLD/sum, FADD
                // ST,ST, FDIVP - ONE division in 80-bit.
                self->anim[1] = (float)(((long double)ang + (long double)kF_Pi)
                                        / ((long double)kF_Pi + (long double)kF_Pi));
                self->anim[2] = self->model->frames * kF_3_5;  // FLD [+0xa] FMUL 3.5 0x00467876
            }
        } else if (a->modelId == 0x39) {         // CMP CL,0x39 '9' 0x004676c3
            // 0x004676d0..0x00467734: three-way float sign select kF_Zero/kF_Neg1/kF_One.
            float sOld = (oldVy == kF_Zero) ? kF_Zero : ((oldVy < kF_Zero) ? kF_Neg1 : kF_One);
            float sNew = (newVy == kF_Zero) ? kF_Zero : ((newVy < kF_Zero) ? kF_Neg1 : kF_One);
            if (sOld != sNew) {                  // FCOMPP + JZ 0x0046774b
                for (int i = 6; i != 0; --i) {   // MOV EBX,6; DEC/JNZ 0x004677f1
                    CProjectile *sub = g_ProjFree;          // 0x00467750 MOV EDI,[0x005acc50]
                    if (sub != NULL) {
                        // 0x0046775e..67 PUSH EBP(&pos)/PUSH ESI(self)/PUSH 0x5acd0c,
                        // MOV ECX,EDI, CALL 0x467380 (RET 0xC).
                        Proj_SpawnSubMunition_VA(sub, PROJ_ARCH_CLUSTER, self, &self->pos);
                        sub->vel = self->vel;                // raw dword copies 0x0046776c..
                        F32_Copy(&sub->gravity, &self->gravity);   // 0x00467790/0x00467796
                        // FILD int; FSUB kF_1000; FMUL kF_Neg0_001; FSUBR [EDI+0x154/15c]:
                        // whole chain 80-bit, one rounding:
                        int rx = FastMath_RandomMod(0x7d1);  // MOV ECX,0x7d1 0x0046779c
                        long double jx = ((long double)rx - (long double)kF_1000)
                                         * (long double)kF_Neg0_001;
                        sub->vel.x = (float)((long double)sub->vel.x - jx);
                        int rz = FastMath_RandomMod(0x7d1);  // MOV ECX,0x7d1 0x004677aa
                        long double jz = ((long double)rz - (long double)kF_1000)
                                         * (long double)kF_Neg0_001;
                        sub->vel.z = (float)((long double)sub->vel.z - jz);
                    }
                }
                self->pendingDestroy = 1;        // 0x004677f7 MOV [ESI+0x1c0],1
            }
        }
        break;
    }

    case 2:
        break;                                   // switchD_...caseD_2 = the post block

    case 3:
        // 0x00467890..0x004678c6: vel.y == 0 AND NOT(y < water-1.0) AND NOT(water+1.0 < y)
        // (the -1.0/1.0 at 0x0053c440/0x0053c444). Masks read THIS session:
        //  00467890 FCOMP 0.0 + 00467898 TEST AH,0x40 (C3) + JZ away: UNORDERED also
        //   reaches the block - the `==` keeps the C polarity, see FABLE_QUEUE Q110.
        //  004678b3 FCOMPP + TEST AH,0x1 + JNZ away: C0 = (newY < groundY-1) OR unordered,
        //   so an unordered newY LEAVES the block: `!(a < b)` in C is wrong for NaN.
        //  004678ce FCOMPP + TEST AH,0x41 + JZ away: leaves only on strict greater, which
        //   C's `!(b < a)` already reproduces (NaN stays) - unchanged.
        if (self->vel.y == kF_Zero &&
            !X87_C0(newY, (long double)g_GroundY - (long double)kF_One) &&
            !(g_GroundY - kF_Neg1 < newY)) {
            self->pos.y = g_GroundY;             // 0x00467d?? raw dword copy (no flag write
                                                 // here - types 5/12 write 0x7fff377, 3 does not)
            uint32_t next = (uint32_t)self->mineCheckNext;
            if (Proj_CheckTimerDue((uint32_t)PROJ_TICK_MS[g_TickInFrame] + (uint32_t)g_GameMs,
                                   &next, (uint32_t)self->mineCheckMs)) {   // 0x004678e6..0x0046792c
                self->mineCheckNext = (int32_t)next;
                self->accX = 0.0f;
                self->accZ = 0.0f;
                for (CFortress *fort = g_pEntityListHead_574c80; fort != NULL; fort = fort->next) {
                    if (fort->flags & 0x100) {   // TEST AH,0x1; NO enemy check in type 3
                        // M140i-8 (0046797b/81 FST [ESP+0x18]/[0x1c] round dx,dz; 00467987/8d
                        // FMUL those slots = raw*ROUNDED factors; 0046799b FST [ESP+0x10]
                        // rounds d2; 004679b2 FLD slot !=0 guard; 004679bf FLD slot FSQRT =
                        // sqrt of the ROUNDED d2; 004679dd/e1 FSTP round nx/nz reloaded at
                        // 00467a03/07). x87expr: "004679dd slot = (slot / sqrt(slot))".
                        long double dx = (long double)fort->posX - (long double)self->pos.x;
                        long double dz = (long double)fort->posZ - (long double)self->pos.z;
                        volatile float dxr = (float)dx, dzr = (float)dz;
                        long double d2 = dx * (long double)dxr + dz * (long double)dzr;
                        volatile float d2r = (float)d2;
                        long double r = (long double)g_HorizonDist_5be624;
                        if (d2 < r * r &&          // 0046799f FCOMPP on the RAW d2
                            (d2r < 0.0f || d2r > 0.0f)) {  // 004679b2 FLD [ESP+0x10] != 0 guard
                            long double dist = x87_fsqrt(d2r); // sqrt of the ROUNDED d2 (004679c3)
                            volatile float nx = (float)((long double)dxr / dist);
                            volatile float nz = (float)((long double)dzr / dist);
                            if (!(dist >= (long double)kF_5)) dist = kF_5; // FCOM raw dist, AH&1
                            long double force = ((long double)fort->attract * (long double)a->attract)
                                                / dist;
                            self->accX = (float)((long double)self->accX + (long double)nx * force);
                            self->accZ = (float)((long double)self->accZ + (long double)nz * force);
                        }
                    }
                }
            }
            self->vel.x = (float)((long double)self->accX - (long double)self->vel.x * (long double)kF_Neg0_9);  // 0x00467a4b/53 (+ LAB_00467d42)
            self->vel.z = (float)((long double)self->accZ - (long double)self->vel.z * (long double)kF_Neg0_9);
            break;
        }
        state = 0;                               // 0x00467abc FCOMP [0x00589a90], state=1 +2
        if (g_GroundY < newY) state = 1;
        if (g_GroundY < self->prevPos.y) state = (uint8_t)(state + 2);
        switch (state) {
        case 0: goto water_submerged;
        case 1: case 3: goto apply_gravity;
        case 2: goto water_impact;
        default: break;
        }
        break;

    case 4:
        state = 0;
        if (g_GroundY < newY) state = 1;
        if (g_GroundY < self->prevPos.y) state = (uint8_t)(state + 2);
        switch (state) {
        case 0: goto water_submerged;
        case 1: case 3: goto apply_gravity;
        case 2: goto water_impact;
        default: break;
        }
        break;
    case 5:
        // Same gate shape as type 3, read THIS session at 0x00467b00/00467b23/0x00467b3e:
        // TEST AH,0x40 + JZ away / TEST AH,0x1 + JNZ away / TEST AH,0x41 + JZ away.
        if (self->vel.y == kF_Zero &&
            !X87_C0(newY, (long double)g_GroundY - (long double)kF_One) &&
            !(g_GroundY - kF_Neg1 < newY)) {
            self->collisionFlags = 0x7fff377;    // 0x00467b51 MOV [ESI+0x148],0x7fff377
            self->pos.y = g_GroundY;             // 0x00467b5b raw dword copy of [0x00589a90]
            uint32_t next = (uint32_t)self->mineCheckNext;
            if (Proj_CheckTimerDue((uint32_t)PROJ_TICK_MS[g_TickInFrame] + (uint32_t)g_GameMs,
                                   &next, (uint32_t)self->mineCheckMs)) {   // 0x00467b61..0x00467ba7
                self->mineCheckNext = (int32_t)next;
                self->accX = 0.0f;
                self->accZ = 0.0f;
                for (CFortress *fort = g_pEntityListHead_574c80; fort != NULL; fort = fort->next) {
                    if ((fort->flags & 0x100) != 0 &&
                        Player_ArePlayersEnemies((uint8_t)self->ownerId, (uint8_t)fort->ownerId) != 0) {
                            // 0x00467bd5/0x00467bdb MOV DL,[EDI+0x12d]; MOV CL,[ESI+0x10c];
                            // CALL 0x0043caf0 (fastcall CL,DL; TEST AL,AL)
                        long double dx = (long double)fort->posX - (long double)self->pos.x;
                        long double dz = (long double)fort->posZ - (long double)self->pos.z;
                        long double dist = x87_fsqrt(dz * dz + dx * dx);
                        // M144-51: 00467c15 FCOM 5.0f; FNSTSW; TEST AH,0x1 (C0 = LESS-or-
                        // UNORDERED); JZ 0x00467c2a skip; FSTP ST0 + FLD 5.0f -> a NaN dist
                        // clamps to 5.0 and the force block then runs (dx/dz stay NaN).
                        // `dist < 5.0f` is false for NaN, so use the !(>=) form (same as the
                        // type-3/12 clamps in this body). clamp FIRST (unlike type 3).
                        if (!(dist >= (long double)kF_5)) dist = kF_5;
                        if (dist >= (long double)kD_Zero) {  // 0x00467c2a FCOM qword kD_Zero:
                                                             // skips when <0 or unordered
                            long double force = (long double)a->attract / dist;
                            self->accX = (float)((long double)self->accX
                                                 + (dx / dist) * force);
                            self->accZ = (float)((long double)self->accZ
                                                 + (dz / dist) * force);
                        }
                    }
                }
                for (CProjectile *other = g_pObjListA_5acc40; other != NULL; other = other->next) {
                    if (other->arch->modelId == 5) {   // loop body 0x00467c7a..0x00467d42:
                                                       // clamp 0x00467cc9, zero guard 0x00467cde,
                                                       // *0.5 force 0x00467cf4
                        long double dx = (long double)other->pos.x - (long double)self->pos.x;
                        long double dz = (long double)other->pos.z - (long double)self->pos.z;
                        long double dist = x87_fsqrt(dz * dz + dx * dx);
                        if (!(dist >= (long double)kF_5)) dist = kF_5;   // M144-51: 00467cc9
                        // FCOM 5.0f; TEST AH,0x1; JZ 0x00467cde -> clamp also for NaN.
                        if (dist >= (long double)kF_Zero) {   // 0x00467cde: skips on NaN
                            long double force = ((long double)a->attract * (long double)kF_Half)
                                               / dist;
                            self->accX = (float)((long double)self->accX
                                                 + (dx / dist) * force);
                            self->accZ = (float)((long double)self->accZ
                                                 + (dz / dist) * force);
                        }
                    }
                }
            }
            self->vel.x = (float)((long double)self->accX - (long double)self->vel.x * (long double)kF_Neg0_9);   // LAB_00467d42 0x00467d4e/56
            self->vel.z = (float)((long double)self->accZ - (long double)self->vel.z * (long double)kF_Neg0_9);
            break;
        }
        // V067 mechanical fix kept: declaration split from the init so the gotos from cases 3/4
        // do not cross an initialization; "state" is not read at those labels.
        state = 0;
        if (g_GroundY < newY) state = 1;
        if (g_GroundY < self->prevPos.y) state = (uint8_t)(state + 2);
        switch (state) {
        case 0:
        water_submerged:
            self->vel.x = self->vel.x * kF_0_95;               // 0x00467dd7/0x00467de7 [0x0053c45c]
            self->vel.y = (float)((long double)self->gravity * (long double)kF_Half
                                  + (long double)self->vel.y);   // FMUL [0x0053c420] 0x00467dc5
            self->vel.z = self->vel.z * kF_0_95;
            break;
        case 1: case 3:
            goto apply_gravity;
        case 2:
        water_impact: {
            long double bvy87 = (long double)self->vel.y * (long double)kF_Neg0_3;  // 0x00467e0c FMUL
            volatile float bvy = (float)bvy87;                                       // 0x00467e26 FST
            float bvx = self->vel.x * kF_0_3;                  // 0x00467e1e/0x00467e2c [0x0053c464]
            float bvz = self->vel.z * kF_0_3;
            self->pos.y = g_GroundY;
            self->vel.y = bvy;
            self->vel.x = bvx;
            self->vel.z = bvz;
            if (bvy87 < (long double)kF_Zero) bvy87 = -bvy87;  // FCHS (0x004684ef/00468756)
            if (X87_C0C3(bvy87, self->gravity))                // FCOMP [ESI+0x17c]; TEST AH,0x41
                self->vel.y = 0.0f;                            // (0x00468758..73 shared)
            break;
        }
        default: break;
        }
        break;

    case 6:
        if (newY <= g_GroundY && (double)self->vel.y <= kD_Zero) {
            if (self->vel.y == kF_Zero) {
                self->collisionFlags = 0x7fff377;              // 0x0046860a
                self->gravity = 0.0f;
                self->vel.x = self->vel.x * kF_0_97;           // FMUL [0x0053c484] 0x00468674
                self->pos.y = g_GroundY;
                self->vel.z = self->vel.z * kF_0_97;           // 0x0046867c
                if ((int32_t)a->maxAgeTicks <= self->age &&   // (int)(short)[arch+8] vs age
                    self->isLocal != 0) {                     // +0x214
                    Proj_SpawnRadialSubMunitions(self, 0x10, 5, 1.0f, 0, 0);
                        // 0x004686d6..0x004686e1 PUSH 1.0f/5/0x10 + 2 more, ECX=ESI, RET 0x14
                }
                break;
            }
            goto water_bounce_0_4;                             // LAB_004686eb shared with type 9
        }
        goto apply_gravity;

    case 7:
        switch (self->cruiseStage) {
        case 0:
            // 0x0046878e FLD [arch+0x24]; 00468791 FADD [0x00589a84] (the sum stays 80-bit);
            // 00468797 FCOMP [ESP+0x10] (the newY slot, see the entry spill); 0046879d TEST
            // AH,0x41; 004687a0 JZ 0x00468a41. Away only on STRICTLY greater, so an
            // UNORDERED newY enters: C's `<=` skipped it (review 1126 #18).
            if (X87_C0C3((long double)a->f24 + (long double)g_DefaultWeatherCamY_589a84,
                         (long double)newY)) {
                self->cruiseStage = 1;
                if (a->targetMode == 0)
                    self->cruiseStage = 3;                     // no midcourse: state += 2
                self->vel.y = 0.0f;
                self->cruiseTimer = 0.0f;
            }
            break;
        case 1: case 2: {
            float timer = self->cruiseTimer - kF_One;
            self->cruiseTimer = timer;
            // 0x004688d2 / 0x004689ed: FLD 0.0, FCOMPP, TEST AH,0x41 (skip when unordered or
            // EQUAL to 0, i.e. Ghidra's "0.0 < timer"), then TEST AH,0x40 (skip when positive).
            // Both together: continue when timer == 0 OR timer < 0.
            if (X87_C3(timer, kF_Zero) || timer <= kF_Zero) {
                volatile float t;
                int32_t mode = self->target.type;
                if (mode == 1) {
                    CFortressComponent *comp = (CFortressComponent *)self->target.obj;
                    self->target.pos = comp->localPos;         // 3 dword copies 0x0046886x
                    t = Proj_PredictInterceptTime_VA(self, comp->fortress, &self->target.pos);
                        // 0x0046889b MOV EAX,[EAX+0x3f0]; PUSH EAX; ECX=ESI; CALL RET 8
                } else if (mode == 2) {
                    t = Proj_PredictInterceptTime_VA(self, (CFortress *)self->target.obj,
                                                     &self->target.pos);   // LAB_004688a2/LAB_004689bd
                } else if (mode == 3) {
                    long double dx87 = (long double)self->target.pos.x - (long double)self->pos.x;
                    long double dz87 = (long double)self->target.pos.z - (long double)self->pos.z;
                    volatile float dx = (float)dx87;           // 00468829 FST (dx87*dx + dz87*dz87)
                    t = (float)(x87_fsqrt(dx87 * (long double)dx + dz87 * dz87) / (long double)a->speed);
                    self->vel.x = (float)((long double)dx / (long double)t);
                    self->vel.z = (float)(dz87 / (long double)t);
                } else {
                    t = kF_Zero;
                }
                self->cruiseTimer = t;
                if (t > kF_20)                                 // FCOM [0x0053c488] 0x004688a9
                    self->cruiseTimer = kF_20;
                // 0x004688c6 FLD [ESI+0x1d0] (a re-read of the FSTP dword, not the FPU
                // value) + 004688cc FCOMP [0x0053c430] (2.0f) + TEST AH,0x1 + JZ away;
                // the same pair at 0x004689e7 for stage 2. C0 = (timer < 2) OR UNORDERED,
                // so a NaN timer takes the dive/stop branch (review 1126 #18).
                if (X87_C0(self->cruiseTimer, kF_2)) {
                    if (self->cruiseStage == 1) {              // 0x004688d6-88e9: TEST
                        Proj_AcquireTargetHex_VA(self);        // AL,[ESI+0x1cc]/JZ: type 2
                    } else {                                   // takes the dive instead:
                        self->vel.x = 0.0f;
                        self->vel.z = 0.0f;
                        self->vel.y = -a->f20;
                        F32_Copy(&self->gravity, &a->gravity); // dword copy arch+0x28 -> +0x17c
                    }
                    self->cruiseStage = self->cruiseStage + 1;
                }
            }
            break;
        }
        case 3:
            goto apply_gravity;
        default:
            break;
        }
        break;

    case 8:
        if (self->accX == kF_Zero && self->accZ == kF_Zero) {
            F32_Copy(&self->accX, &self->vel.x);   // raw dword MOVs
            F32_Copy(&self->accZ, &self->vel.z);
        }
        if (newY <= g_GroundY && (double)self->vel.y <= kD_Zero) {
            if (self->vel.y == kF_Zero) {
                self->collisionFlags = 0x7fff377;  // 0x00468682 region (vel_y==0 arm)
                self->pos.y = g_GroundY;
                break;
            }
            long double bvy87 = (long double)self->vel.y * (long double)kF_Neg0_4;   // FMUL 0x00468497
            volatile float bvy = (float)bvy87;                                       // FST 0x004684b1
            float bvx = self->vel.x * kF_0_4;
            float bvz = self->vel.z * kF_0_4;
            self->collisionFlags = 0x7fff377;      // then the stores (0x004684cb+)
            self->accX = 0.0f;
            self->accZ = 0.0f;
            self->pos.y = g_GroundY;
            self->vel.y = bvy;
            self->vel.x = bvx;
            self->vel.z = bvz;
            if (bvy87 < (long double)kF_Zero) bvy87 = -bvy87;
            if (X87_C0C3(bvy87, self->gravity))
                self->vel.y = 0.0f;
            break;
        }
        goto apply_gravity;

    case 9:
        if (newY <= g_GroundY && (double)self->vel.y <= kD_Zero) {
            if (self->vel.y == kF_Zero) {
                self->gravity = 0.0f;              // 0x0046847c region
                self->pos.y = g_GroundY;
                self->collisionFlags = 0x7fff377;
                self->vel.x = 0.0f;
                self->vel.z = 0.0f;
                break;
            }
        water_bounce_0_4:                           // LAB_004686eb (also from type 6)
            self->collisionFlags = 0x7fff377;       // 0x004684cb
            self->vel.y = self->vel.y * kF_Neg0_4;  // FMUL [0x0053c480] 0x004686ff..870f (FSTP)
            volatile float bvy9 = self->vel.y;
            self->pos.y = g_GroundY;
            self->vel.x = self->vel.x * kF_0_4;     // FMUL [0x0053c470]
            self->vel.z = self->vel.z * kF_0_4;
            if (bvy9 < kF_Zero) bvy9 = -bvy9;
            if (X87_C0C3(bvy9, self->gravity))
                self->vel.y = 0.0f;
            break;
        }
        goto apply_gravity;

    case 10:
    apply_gravity:                                  // 0x00468295 FLD/FSUB/FSTP [ESI+0x158]
        self->vel.y = self->vel.y - self->gravity;
        break;

    case 11: {
        // 0x00468513 FLD [0x00589a84]; 00468519 FSUB [0x0053c47c]; 00468527 FSTP dword
        // [ESP+0x18]: floorY becomes a ROUNDED float slot and both compares below FCOMP
        // that dword (0046852b with the newY slot, 00468541 with [ESI+0x164]), each
        // TEST AH,0x41 + JNZ over the state store = strict greater only, which C's `<`
        // already matches. The volatile round-trip stops g++ from comparing the 80-bit
        // FSUB result (no excess-precision pragma in this TU; review 1126 #18).
        volatile float floorY = (long double)g_DefaultWeatherCamY_589a84
                              - (long double)kF_NegHalf;
        state = 0;
        if (floorY < newY) state = 1;
        if (floorY < self->prevPos.y) state = (uint8_t)(state + 2);
        switch (state) {
        case 0:
            self->vel.y = (float)((long double)self->gravity * (long double)kF_Half
                                  + (long double)self->vel.y);
            break;
        case 1: case 3:
            goto apply_gravity;
        case 2: {
            self->pos.y = floorY;
            long double bvy87 = -((long double)a->attract * (long double)self->vel.y);
            volatile float bvy = (float)bvy87;           // FCHS; FSTP 0x00468597..9d
            self->vel.y = bvy;
            if (bvy87 < (long double)kF_Zero) bvy87 = -bvy87;
            if (X87_C0C3(bvy87, self->gravity))
                self->vel.y = 0.0f;
            break;
        }
        default: break;
        }
        break;
    }

    case 12:
        // Gate read THIS session at 0x00467e5a/0x00467e7d/0x00467e98: TEST AH,0x40 + JZ
        // away / TEST AH,0x1 + JNZ away / TEST AH,0x41 + JZ away (as types 3 and 5).
        if (self->vel.y == kF_Zero &&
            !X87_C0(newY, (long double)g_GroundY - (long double)kF_One) &&
            !(g_GroundY - kF_Neg1 < newY)) {
            self->collisionFlags = 0x7fff377;            // 0x00467ea5
            self->pos.y = g_GroundY;
            turnDir = 0;                                 // BL (has_target) cleared at branch top
            uint32_t next = (uint32_t)self->mineCheckNext;
            if (Proj_CheckTimerDue((uint32_t)PROJ_TICK_MS[g_TickInFrame] + (uint32_t)g_GameMs,
                                   &next, (uint32_t)self->mineCheckMs)) {   // 0x00467ec1..0x00467f07
                self->mineCheckNext = (int32_t)next;
                self->accX = 0.0f;
                self->accZ = 0.0f;
                for (CFortress *fort = g_pEntityListHead_574c80; fort != NULL; fort = fort->next) {
                    if ((fort->flags & 0x100) != 0 &&
                        Player_ArePlayersEnemies((uint8_t)self->ownerId, (uint8_t)fort->ownerId) != 0) {
                            // MOV DL,[EDI+0x12d]; MOV CL,[ESI+0x10c]; CALL 0x0043caf0 0x00467f31/3d
                        // M140i-8 (00467f63/69 FST [ESP+0x18]/[0x1c] round dx,dz; 00467f6f/75
                        // FMUL slots = raw*ROUNDED; 00467f7d FST [ESP+0x10] rounds dist;
                        // 00467f81 FCOM qword 0.0 on the RAW dist; 00467f94 FLD [ESP+0x10] then
                        // FCOMP [arch+0x24] = gate on the ROUNDED dist; 00467faa/fb0
                        // FDIV dword [ESP+0x10] = dxr/distROUNDED (quotients stay 80-bit);
                        // 00467fb4 FLD dist slot FCOM 5.0f: <5 or unordered -> FLD 5.0 else
                        // 00467fcd re-FLD the ROUNDED slot).
                        long double dx = (long double)fort->posX - (long double)self->pos.x;
                        long double dz = (long double)fort->posZ - (long double)self->pos.z;
                        volatile float dxr = (float)dx, dzr = (float)dz;
                        long double dist80 = x87_fsqrt(dx * (long double)dxr + dz * (long double)dzr);
                        volatile float distR = (float)dist80;
                        if (dist80 > 0.0L && distR < (long double)a->f24) {
                            long double nx = (long double)dxr / (long double)distR;
                            long double nz = (long double)dzr / (long double)distR;
                            long double fdiv = (distR < kF_5) ? (long double)kF_5
                                                              : (long double)distR;
                            long double force = (long double)a->attract / fdiv;
                            turnDir = 1;
                            self->accX = (float)((long double)self->accX + nx * force);
                            self->accZ = (float)((long double)self->accZ + nz * force);
                        }
                    }
                }
                for (CProjectile *other = g_pObjListA_5acc40; other != NULL; other = other->next) {
                    if (other->arch->modelId == 5 &&
                        Player_ArePlayersEnemies((uint8_t)self->ownerId, (uint8_t)other->ownerId) != 0) {
                            // CMP byte[arch+1],5 0x00468022; MOV DL,[EDI+0x10c] 0x0046802c
                        // M140i-8 (0046805e/64 FST [ESP+0x18]/[0x1c] round dx,dz; 0046806a/70
                        // FMUL slots = raw*ROUNDED; FSQRT 00468076 on that sum; NO dist slot
                        // here - 004680b3..fd FDIV ST0,ST3 uses the clamped RAW dist).
                        long double dx = (long double)other->pos.x - (long double)self->pos.x;
                        long double dz = (long double)other->pos.z - (long double)self->pos.z;
                        volatile float dxr = (float)dx, dzr = (float)dz;
                        long double dist = x87_fsqrt(dx * (long double)dxr + dz * (long double)dzr);
                        if (!(dist >= (long double)kF_5)) dist = kF_5;  // clamp FIRST (0x00468078-87:
                                                   // FCOM 5.0f, TEST AH,1: <5 OR unordered -> FLD 5.0)
                        if (dist > (long double)kF_Zero && dist < (long double)a->f24) {
                                    // FCOM kF_Zero 0x0046808d (TEST AH,0x40: skips on NaN),
                                    // FCOM [arch+0x24] 0x004680a0 (JZ unless strict dist < range)
                            turnDir = 1;
                            long double force = ((long double)a->attract * (long double)kF_0_4)
                                               / dist;
                            self->accX = (float)((long double)self->accX
                                                 + ((long double)dxr / dist) * force);
                            self->accZ = (float)((long double)self->accZ
                                                 + ((long double)dzr / dist) * force);
                        }
                    }
                }
            }
            self->vel.x = (float)((long double)self->accX - (long double)self->vel.x * (long double)kF_Neg0_9);   // 0x00468109..0x0046812f
            self->vel.z = (float)((long double)self->accZ - (long double)self->vel.z * (long double)kF_Neg0_9);
            float spd = a->f20;                                  // MOV EDX,[ECX+0x20] 0x0046813b
            if (turnDir != 0) {                                  // TEST BL,BL 0x0046813e
                Proj_AdvanceAnimChannel_VA(self, 1, 1.0f, 1.0f, &spd, 0);
                    // 0x00468146-5b PUSH slot/1.0f/1.0f/1 (+a5), ECX=ESI, RET 0x14
            } else {
                spd = -spd;                                      // FLD/FCHS/FSTP 0x00468165-74
                Proj_AdvanceAnimChannel_VA(self, 1, 0.0f, 0.0f, &spd, 0);   // 0x00468178-7e
            }
        } else {
            self->collisionFlags = 0x7fff377;                    // (0x0046818e)
            state = 0;
            if (g_GroundY < newY) state = 1;
            if (g_GroundY < self->prevPos.y) state = (uint8_t)(state + 2);
            switch (state) {
            case 0:
                self->vel.x = self->vel.x * kF_0_95;             // FMUL [0x0053c45c] 0x004681ea/0x004681fa
                self->vel.y = (float)((long double)self->gravity * (long double)kF_Half
                                      + (long double)self->vel.y);   // [0x0053c420] 0x004681d8
                self->vel.z = self->vel.z * kF_0_95;
                break;
            case 1: case 3:
                self->vel.y = self->vel.y - self->gravity;       // 0x00468295 copy
                break;
            case 2: {
                long double bvy87 = (long double)self->vel.y * (long double)kF_Neg0_3;  // [0x0053c460] 0x0046821f
                self->pos.y = g_GroundY;                         // FSTP [0x00589a90] 0x00468257
                self->vel.y = (float)bvy87;
                self->vel.x = self->vel.x * kF_0_3;              // [0x0053c464] 0x00468231/0x0046823f
                self->vel.z = self->vel.z * kF_0_3;
                if (bvy87 < (long double)kF_Zero) bvy87 = -bvy87;  // FCHS 0x00468275-7a
                if (X87_C0C3(bvy87, self->gravity))
                    self->vel.y = 0.0f;                          // 0x0046827c..0x00468293
                break;
            }
            default: break;
            }
        }
        // Heading steering (0x004682a7..0x004683f4), runs for both arms of type 12:
        // 0x004682a7..0x004682cf (read THIS session): both velocities are RE-LOADED from
        // the fields (MOV EAX,[ESI+0x15c] -> slot E-0xc, MOV EDX,[ESI+0x154] -> slot
        // E-0x14) and each product uses a dword memory operand (FMUL dword [ESP+0x10],
        // FXCH, FMUL dword [ESP+0x18]) before FADDP - so the state bodies above must have
        // rounded vel.x/vel.z to float, and x87expr gives the sum as
        // "(slot[E-0x14]*slot[E-0x14]) + (slot[E-0xc]*slot[E-0xc])" = x^2 + z^2, 80-bit.
        // Without the volatile round-trip g++ (-fexcess-precision=fast, no pragma in this
        // TU) forwards the unrounded FSTP value of lines above into this expression.
        vxs = self->vel.x;
        vzs = self->vel.z;                                     // 0x004682ad / 0x004682a7
        sumSq = (long double)vxs * (long double)vxs
              + (long double)vzs * (long double)vzs;           // FMULs/FADDP 0x004682bb-2c
        if (sumSq > (long double)kF_0_001) {                     // FCOMP [0x0053c474] 0x004682cf
            float maxTurn = 0.01f;
            if (self->age < 20) maxTurn = kF_5;                  // MOV [ESP+0x14] slots 0x004682e6/0x004682f3
            volatile float atanRes = (float)FastMath_Atan2(self->vel.x, self->vel.z);
            long double th87 = (long double)atanRes
                             / ((long double)kF_Pi + (long double)kF_Pi);  // 0x00468305..18
            if (th87 < (long double)kF_Zero) th87 = th87 - (long double)kF_Neg1;
            long double diff87 = (long double)self->anim[3] - th87;        // 0x0046832f
            volatile float diff = (float)diff87;                           // 0x0046833d FST
            long double absDiff87 = (diff87 < (long double)kF_Zero) ? -diff87 : diff87;
            if (X87_C0C3(absDiff87, maxTurn)) {                  // 0x0046834a FCOMP + AH&0x41
                self->anim[3] = (float)th87;                     // 0x00468355 FSTP
            } else if ((!X87_C0C3(diff, kF_Zero) && X87_C0(diff, kF_Half)) || X87_C0(diff, kF_NegHalf)) {
                long double h87 = (long double)self->anim[3] - (long double)maxTurn;
                self->anim[3] = (float)h87;                      // 0x004683a5 FST
                if (h87 < (long double)kF_Zero)
                    self->anim[3] = (float)(h87 - (long double)kF_Neg1);  // 0x004683bc FSTP
            } else {
                long double h87 = (long double)maxTurn + (long double)self->anim[3];
                self->anim[3] = (float)h87;                      // 0x004683d7 FST
                if (!X87_C0C3(h87, kF_One))
                    self->anim[3] = (float)(h87 - (long double)kF_One);   // 0x004683ee FSTP
            }
        }
        break;

    default:
        break;
    }

    // ---- 0x00468a41: posture block for modelId 8 / 0x15, then age++ ----
    if (a->modelId == 0x08 || a->modelId == 0x15) {              // CMP AL,8 / CMP AL,0x15 0x00468a4a/e
        self->anim[1] = kF_0_25;                                 // MOV [ESI+0xa8],0x3e800000
        self->anim[2] = kF_Zero;                                 // MOV [ESI+0xac],0
        volatile float atanYaw = (float)FastMath_Atan2(self->vel.x, self->vel.z);
        long double ac87 = (long double)atanYaw / ((long double)kF_Pi + (long double)kF_Pi);
                                                                 // 0x00468a56-8b
        self->anim[2] = (float)ac87;                             // 0x00468a95 FST
        if (ac87 < (long double)kF_Zero)
            self->anim[2] = (float)(ac87 - (long double)kF_Neg1);  // 0x00468aa2..a8
        long double inv87 = (long double)kF_One - (long double)self->anim[2];
        volatile float invYaw = (float)inv87;
        self->anim[2] = invYaw;                                  // 0x00468ad0 FSTP
        // 0x00468ac6 FCOM 0.5 + TEST AH,0x1: JNZ keeps +0.5 (inv87 < 0.5 or NaN), else -0.5:
        ac = (float)((long double)invYaw + (X87_C0(inv87, kF_Half) ? (long double)kF_Half
                                                                   : (long double)kF_NegHalf));
        self->anim[2] = ac;                                      // 0x00468b1c
        pitch80 = (long double)FastMath_Atan2(
            self->vel.y, (float)x87_fsqrt((long double)self->vel.z * (long double)self->vel.z
                                      + (long double)self->vel.x * (long double)self->vel.x));
        pitch80 = (pitch80 + pitch80) / (long double)kF_Pi;      // FADD ST,ST; FDIV pi 0x00468b2f/37
        self->anim[1] = (float)pitch80;                          // FSTP [ESI+0xa8] 0x00468b43
        turnDir = 0;                                             // XOR/MOV ECX,0x1 0x00468b5c/0x00468bcf
        if (!X87_C0C3(self->anim[2], kF_Half)) {                 // 0x00468b37 FCOMP 0.5 + AH&0x41
            self->anim[2] = (float)((long double)kF_One - (long double)self->anim[2]);
            turnDir = 1;
        }
        long double a1 = (long double)self->anim[1];
        if (a1 < 0.0L) a1 = -a1;
        long double scaled87 = (long double)self->anim[2] - a1 * (long double)self->anim[2];
        self->anim[2] = (float)scaled87;                         // 0x00468b8a FST
        if (turnDir != 0)
            self->anim[2] = (float)((long double)kF_One - scaled87);  // 0x00468b92..9a
        self->anim[1] = (float)((long double)kF_0_25
                                - (long double)self->anim[1] * (long double)kF_0_25);  // 0x00468ba2..bb4
    }
    self->age = self->age + 1;                                   // 0x00468bba..0x00468bc8 INC/MOV
}
RE_REPLACE_SIG(0x00467620, Proj_SimulateMovementStep, "projectile", "83ec145355");

// 0x4692e0: thiscall(), RET; returns CFortress*. Nearest fortress of another team, by
// horizontal distance to its edge squared (dx*dx + dz*dz - radius*radius, clamped at 0; the
// clamp at 0x46935c also fires for UNORDERED), kept iff that value <= searchRadius squared -
// the Ghidra C model, PROBES session 218 confirm it as machine-true (bestD=100.0:
// searchRadius 0 or 9 -> NULL, 100 -> returns the fortress). The textbook reading of the
// tail FCOMPP + TEST AH,0x41 + JZ implies the OPPOSITE ("NULL only on EXACT equality") and
// is contradicted by the probes - LEAD: objdump the raw bytes of 0x469398 (Ghidra shows
// DE D9) and re-derive. Rebuilt rounding matches the FPU: dx,dz register values MULTIPLIED
// by their float-rounded frame copies (0x46932b FST + 0x469337 FMUL m32); bestD is FSTPed
// as float and re-read by the tail.
CFortress *__thiscall Proj_FindNearestEnemyFortress(CProjectile *self)
{
    CFortress *best = 0;
    float bestD = 0.0f;
    CFortress *f = g_pEntityListHead_574c80;
    if (f) {
        int32_t team = self->ownerFort->team;
        for (; f; f = f->next) {
            if (team == f->team)
                continue;
            // long double: dx/dz stay unrounded x87 registers (FSUB 0x469315/0x46931d); a
            // 'float' here only worked while g++ skipped the rounding (-fexcess-precision=fast).
            long double dx = (long double)self->pos.x - (long double)f->posX;
            long double dz = (long double)self->pos.z - (long double)f->posZ;
            volatile float vdx = (float)dx;       // 0x46932b/0x469331 FST to the frame
            volatile float vdz = (float)dz;       // (float-rounded copies)
            long double r = f->radius;            // FLD [EDX+0x1c18]; r*r = FMUL ST3 80-bit
            // 0x469337/0x46933d FMUL m32: the register value times the ROUNDED copy; FADDP
            // + FSUBP (0x469347/0x469349, DE pop form) give dx*dx' + dz*dz' - r*r (the
            // r*r operand at 0x469343 IS used - Ghidra C right, my first reading today wrong).
            long double d = (dx * (long double)vdx + dz * (long double)vdz) - r * r;
            if (X87_C0(d, kF_Zero))
                d = kF_Zero;
            if (!best || X87_C0(d, bestD)) {
                volatile float vf = d; // 0x469371 FSTP stores bestD as FLOAT and 0x46938e
                bestD = vf;            // reloads it; d itself must stay 80-bit for the FCOMs
                best = f;
            }
        }
    }
    if (best) {
        // 0x46938b-0x4693a1 tail: the machine keeps best iff bestD <= rad*rad - PROBES
        // session 218 (bestD=100.0: rad 0/9 -> NULL, rad 100 -> fort). X87_C0C3 = !(a > b).
        long double rad = self->arch->searchRadius;   // rad*rad = FMUL ST2, 80-bit 0x469394
        if (!X87_C0C3(bestD, rad * rad))
            return 0;
        return best;
    }
    return 0;
}
RE_REPLACE_SIG(0x004692e0, Proj_FindNearestEnemyFortress, "projectile", "8b15804c57");

// 0x469840: thiscall(), RET. End-of-life check (local projectiles only), then animation step.
// A custom expiry (+0x1A4 != 0, age >= it) spawns archetypes 76 and 77 from the effect pool and
// destroys this; the normal end (age > maxAge, archetype life != 0) spawns the archetype's
// expire effect, runs its special payload and destroys it if collision flag 0x4000000 is set.
void __thiscall Proj_UpdateLifetime(CProjectile *self)
{
    if (self->isLocal) {
        if (!X87_C3(self->expireAge, kF_Zero) && !X87_C0((double)self->age, self->expireAge)) {
            CProjectile *fx = g_EffectFree;
            if (fx) {
                Proj_SpawnEffect(fx, PROJ_ARCH_EXPIRE_A, &self->pos, 0, 0);
                fx->prevPos = self->prevPos;
                fx->vel = self->vel;
                F32_Copy(&fx->prevVelY, &self->prevVelY);
                F32_Copy(&fx->gravity, &self->gravity);
                fx = g_EffectFree;
            }
            if (fx) {
                Proj_SpawnEffect(fx, PROJ_ARCH_EXPIRE_B, &self->pos, 0, 0);
                self->pendingDestroy = 1;
                Proj_StepAnimation_VA(self);
                return;
            }
            self->pendingDestroy = 1;
        } else if (self->arch->maxAgeTicks != 0 && self->age > self->maxAge) {
            g_EffectResult_574cb8 = 10;
            if (self->collisionFlags & g_ExpireFlagMask) {
                int8_t e = self->arch->expireEffect;
                if (e && g_EffectFree)
                    Proj_SpawnEffect(g_EffectFree, &PROJ_ARCHETYPES[e], &self->pos, 0, 0);
            }
            if (self->arch->payload)
                ExecuteSpecialPayload(self);
            if (self->collisionFlags & 0x4000000)
                self->pendingDestroy = 1;
        }
    }
    Proj_StepAnimation_VA(self);
}
RE_REPLACE_SIG(0x00469840, Proj_UpdateLifetime, "projectile", "568bf1578b");

// 0x4699e0: thiscall(), RET. Animation loop modes (archetype +0x40): 1 wrap, 2 play once then
// destroy, 3 wrap animLoops times then play once, 4 wrap while not moving, 5 clamp.
void __thiscall Proj_StepAnimation(CProjectile *self)
{
    ProjArchetype *a = self->arch;
    switch ((uint32_t)(int32_t)a->animMode) {
    case 1:
        Proj_AdvanceAnimChannel_VA(self, a->animChannel, self->animMin, self->animMax, &self->animStep, 1);
        return;
    case 3:
        if (self->animLoops) {
            if (Proj_AdvanceAnimChannel_VA(self, a->animChannel, self->animMin, self->animMax, &self->animStep, 1))
                self->animLoops--;
            return;
        }
        /* fall through */
    case 2:
        if (Proj_AdvanceAnimChannel_VA(self, a->animChannel, self->animMin, self->animEnd, &self->animStep, 0))
            self->pendingDestroy = 1;
        return;
    case 4:
        if (!X87_C3(self->vel.x, kF_Zero) || !X87_C3(self->vel.y, kF_Zero) || !X87_C3(self->vel.z, kF_Zero))
            return;
        Proj_AdvanceAnimChannel_VA(self, a->animChannel, self->animMin, self->animMax, &self->animStep, 1);
        return;
    case 5:
        Proj_AdvanceAnimChannel_VA(self, a->animChannel, self->animMin, self->animMax, &self->animStep, 0);
        return;
    default:
        return;
    }
}
RE_REPLACE_SIG(0x004699e0, Proj_StepAnimation, "projectile", "568bf18b8e");

// 0x469b10: thiscall(int chan, float min, float max, float *step, uint32_t mode), RET 0x14;
// returns 1 when the channel hit the end of its range. Logic in Proj_AnimChannelStep (header).
int __thiscall Proj_AdvanceAnimChannel(CProjectile *self, int chan, float mn, float mx, float *step, uint32_t mode)
{
    return Proj_AnimChannelStep(&self->anim[chan], step, mn, mx, mode, self->model, kF_Neg2);
}
RE_REPLACE_SIG(0x00469b10, Proj_AdvanceAnimChannel, "projectile", "8b54241056");

// 0x469cb0: thiscall(void *renderQueue), RET 4. Builds the world matrix (archetype model 0x1A
// is aligned with its flight direction once the matrix exists; everything else, and the first
// frame, uses the Euler helper with zero angles) and queues the model unless flags 0x200200.
void __thiscall Proj_SubmitRender(CProjectile *self, void *queue)
{
    if (self->arch->modelId == 0x1a && self->matrixInit) {
        float d[3], u[3], r[3];
        d[0] = self->pos.x - self->prevPos.x;
        d[1] = self->pos.y - self->prevPos.y;
        d[2] = self->pos.z - self->prevPos.z;
        Vec3_Normalize(d);
        memcpy(u, &self->matrix[8], sizeof(u));   // +0x30 row 2
        Vec3_Cross(r, u, d);
        Vec3_Normalize(r);
        Vec3_Cross(u, d, r);
        self->matrix[8] = u[0];
        self->matrix[9] = u[1];
        self->matrix[10] = u[2];
        self->matrix[4] = d[0];
        self->matrix[5] = d[1];
        self->matrix[6] = d[2];
        self->matrix[0] = r[0];
        memcpy(&self->matrix[12], &self->pos, 12);  // +0x40 translation
        self->matrix[1] = r[1];
        self->matrix[2] = r[2];
    } else {
        float angles[3] = {0.0f, 0.0f, 0.0f};
        Euler_ToMatrixZXY(&self->pos.x, angles, self->matrix);
        self->matrixInit = 1;
    }
    ProjArchetype *a = self->arch;
    if (!(a->flags & 0x200200))
        Render_EnqueueModel(queue, self->matrix, a->modelId);
}
RE_REPLACE_SIG(0x00469cb0, Proj_SubmitRender, "projectile", "83ec30568b");

// 0x469e20: thiscall(CFortressComponent *gun, const Vec3f *aim, Vec3f *out), RET 0xC. Decoy
// flares (archetype model 5): out = aim, unless the shot can be decoyed and a flare lies within
// a random radius (gunner-skill table; /4 with fortress flag 0x80000; 0xFF without a gun) of
// aim - then out = the nearest such flare.
// 0x469e20: thiscall(CFortressComponent *gun, const Vec3f *aim, Vec3f *out), RET 0xC. Decoy
// flares (archetype model 5): out = aim, unless the shot can be decoyed and a flare lies within
// a random radius (gunner-skill table; /4 with fortress flag 0x80000; 0xFF without a gun) of
// aim - then out = the nearest such flare.
// A956c (asm re-read THIS session, 00469e20..00469f74, 343 B): the x87 stack holds the 80-bit
// values; the 32-bit slot stores are FST (dx32 [ESP+0x28] 00469ef1, rsq [ESP+0x10] 00469ec3)
// and FSTP (bestD [ESP+0x24] 00469f28/f4b) without/with pop. d = dx80*dx32 + dz80*dz80
// (00469ef9 FMUL [ESP+0x28] vs the unrounded top, 00469eff FMUL ST2 = dz80*dz80 - dz is NOT
// rounded for its own product); comparisons FCOM the dword slots (00469f05 vs rsq, 00469f2e vs
// bestD). volatile float = the rounded slot copy, long double = the unrounded ST0.
void __thiscall Proj_ApplyDecoyAttraction(CProjectile *self, CFortressComponent *gun, const Vec3f *aim, Vec3f *out)
{
    *out = *aim;
    ProjArchetype *a = self->arch;
    if (a->flags & 0x400000)
        return;
    if (a->modelId == 5)
        return;
    int32_t range;
    if (gun) {
        range = PROJ_SKILL_DECOY[gun->gunnerSkill];
        if (gun->fortress->flags2e0 & 0x80000)
            range >>= 2;
        if (!range)
            return;
    } else {
        range = 0xff;
    }
    int32_t r = (Crt_Rand() + range) & range;
    long double rf = (long double)r;              // 00469eb3 FILD [ESP+0x28]
    volatile float rsq = (float)(rf * rf);        // 00469ec3 FSTP [ESP+0x10]
    bool found = false;
    // M136q s523 differential (FAIL case 138: out.x bit 0x40 set on the rebuilt
    // side): the best position travels as RAW DWORDS (00469f14/1a/20 and
    // 00469f39/3f/45 MOV EDI/ESI/EDX,[ECX+0x16c..], 00469f65-6a MOV [EAX],...),
    // so an sNaN pos stays sNaN. A `float` lvalue copy would quiet it.
    uint32_t bx = 0, by = 0, bz = 0;
    volatile float bestD = 0;                     // 00469f28/f4b FSTP [ESP+0x24]
    for (CProjectile *q = g_pObjListA_5acc40; q; q = q->next) {
        if (q->arch->modelId != 5)
            continue;
        long double dz80 = (long double)q->pos.z - (long double)aim->z;  // 00469edb FLD/00469eec FSUB
        long double dx80 = (long double)q->pos.x - (long double)aim->x;  // 00469ee1 FLD/00469ee7 FSUB
        volatile float dx = (float)dx80;          // 00469ef1 FST [ESP+0x28] (no pop)
        long double d = dx80 * (long double)dx + dz80 * dz80;  // 00469ef9/00469eff/00469f01
        if (!X87_C0(d, rsq))                      // 00469f05 FCOM [ESP+0x10] + TEST AH,0x1
            continue;
        if (found && !X87_C0(d, bestD))           // 00469f2e FCOM [ESP+0x24]
            continue;
        bx = *(const uint32_t *)&q->pos.x;        // 00469f14 MOV EDI,[ECX+0x16c]
        by = *(const uint32_t *)&q->pos.y;        // 00469f1a MOV ESI,[ECX+0x170]
        bz = *(const uint32_t *)&q->pos.z;        // 00469f20 MOV EDX,[ECX+0x174]
        found = true;
        bestD = (float)d;
    }
    if (found) {
        *(uint32_t *)&out->x = bx;                // 00469f65 MOV [EAX],EDI
        *(uint32_t *)&out->y = by;                // 00469f67
        *(uint32_t *)&out->z = bz;                // 00469f6a
    }
}
RE_REPLACE_SIG(0x00469e20, Proj_ApplyDecoyAttraction, "projectile", "83ec108b54");

// 0x4693c0: thiscall(CFortress *f, const Vec3f *local), RET 8; returns float (ST0) = flight
// time. Cruise-missile lead prediction: converts the fortress-local aim point to world space,
// then 3 times predicts where fortress f will be after the current flight time (standing still,
// moving straight or turning on a circle, from its speed/turn fields) and recomputes the flight
// time at the archetype's horizontal speed. Sets vel.x / vel.z from the last solution (vel.y is
// left alone). Only x/z are used; the y of the aim point is ignored.
// A956c (asm re-read THIS session, 004693c0..0046982e, 1137 B, RET 8): x87 SHAPE fix. The
// stack holds 80-bit values; 32-bit rounding happens only at FST/FSTP dword slots and at
// FMUL/FADD/FSUB/FDIV dword operands (slot copies). Key verified points: tZ is FST'd to
// [ESP+0x30] WITHOUT pop (0x00469471) while dz80 subtracts pos.z from the UNROUNDED ST0
// (0x00469475); dx/dz FST'd to [ESP+0x14]/[ESP+0x18] (0x0046947d/87) then the products are
// 80-bit x slot-rounded (0x00469481/8b), FSQRT at 80-bit (0x0046949c) and FDIV dword speed
// (0x0046949e); the loop tail stores s5 with FST [ESP+0x38] (0x0046979f) and multiplies
// s5_80 * P->z unrounded (0x004697a3 FMUL [EDI+8]) but reloads the 32-bit copy for
// s5 * P->x (0x004697a6 FLD + 0x004697ac FMUL [EDI]); wx80/wz80 keep 80-bit through the
// FSUBs (0x004697d2/da); twoPi is FADD ST0,ST0 of the 80-bit Pi (0x0046960a) and A/B/C/D/C2/
// aw are never stored to 32-bit (0x00469501..0x004695f3); r/w/tX/tZ/dx/dz/t/heading ARE dword
// slots. volatiles force the store/reload; long doubles keep the unrounded ST0 semantics.
float __thiscall Proj_PredictInterceptTime(CProjectile *self, CFortress *f, const Vec3f *P)
{
    volatile float arg = (float)((long double)f->heading - (long double)kF_Pi * (long double)kF_Half);
    volatile float s1 = FastMath_Cos(arg);
    long double c1 = FastMath_Cos(f->heading);
    volatile float tX = (float)((c1 * (long double)P->x + (long double)s1 * (long double)P->z) + (long double)f->posX);  // L2c
    arg = (float)((long double)f->heading - (long double)kF_Pi * (long double)kF_Half);
    volatile float s2 = FastMath_Cos(arg);
    long double c2 = FastMath_Cos(f->heading);
    long double tZ80 = (c2 * (long double)P->z + (long double)f->posZ) - (long double)s2 * (long double)P->x;
    volatile float tZ = (float)tZ80;  // 0x00469471 FST [ESP+0x30], tZ80 stays in ST0
    long double dx80 = (long double)tX - (long double)self->pos.x;  // tX reloaded from its slot
    long double dz80 = tZ80 - (long double)self->pos.z;             // unrounded tZ80
    volatile float dx = (float)dx80;  // L14 (0x0046947d FST [ESP+0x14])
    volatile float dz = (float)dz80;  // L18 (0x00469487 FST [ESP+0x18])
    volatile float t = (float)(x87_fsqrt(dx80 * (long double)dx + dz80 * (long double)dz) / (long double)self->arch->speed);
    float heading = 0.0f;  // L1c, always written before use

    for (int pass = 3; pass; pass--) {  // MOV EBP,3 0x00469495; DEC/JNZ 0x004697cb/0x00469801
        if (!(f->flags & 0x200)) {  // 0x4694a8 TEST AH,0x2: not moving (MOV stores to the slots)
            tX = f->posX;
            tZ = f->posZ;
            heading = f->heading;
        } else {
            volatile float r = f->f42c;  // L10 (0x004694e8)
            volatile float w = f->f430;  // L3c (0x004694ec)
            bool keep = false;
            if (!X87_C0(f->f42c * f->f250, kF_Zero)) {  // FCOMP [0x0053c42c] 0x004694f0
                long double A = (long double)f->f42c - (long double)f->f250;  // 80-bit, never stored
                if (X87_C0(A, kF_Zero))
                    A = -A;                    // FCOM + FCHS 0x0046950d
                long double B = (long double)f->f250 * (long double)kF_0_125;  // [0x0053c494]
                if (X87_C0(B, kF_Zero))
                    B = -B;
                if (X87_C0C3(A, B)) {          // FCOMP/FNSTSW 0x00469539
                    long double C = (long double)f->f430;
                    if (X87_C0(C, kF_Zero))
                        C = -C;
                    long double D = (long double)f->f244;
                    if (X87_C0(D, kF_Zero))
                        D = -D;
                    if (X87_C0C3(C, D * (long double)kF_4)) {  // [0x0053c498]
                        long double C2 = (long double)f->f430;
                        if (X87_C0(C2, kF_Zero))
                            C2 = -C2;
                        if (X87_C0C3(((long double)t * C2) * (long double)kF_Half, kF_1_5))  // FLD [ESP+0x38] 0x00469594
                            keep = true;
                    }
                }
            }
            if (!keep) {  // 0x4695af: r = f250 (slot), w slot = 0.0f
                r = f->f250;
                w = 0.0f;
            }
            if (X87_C0(r, kF_Zero))
                r = (float)(-(long double)r);  // FLD slot, FCHS, FSTP slot 0x004695d2..d8
            long double aw = (long double)w;   // FLD slot twice 0x004695dc/e6, never stored back
            if (X87_C0(aw, kF_Zero))
                aw = -aw;
            if (X87_C0C3(aw, kF_0_001)) {  // FCOMP [0x0053c474] 0x004695f3; JNZ 0x004696f4: straight line
                arg = (float)((long double)f->f220 - (long double)kF_Pi * (long double)kF_Half);
                volatile float s4 = FastMath_Cos(arg);
                tX = (float)((((long double)r * (long double)s4) * (long double)t) + (long double)f->posX);
                long double c4 = FastMath_Cos(f->f220);
                tZ = (float)(((c4 * (long double)r) * (long double)t) + (long double)f->posZ);
            } else {  // turning: chord of the circle travelled in time t
                long double twoPi = (long double)kF_Pi + (long double)kF_Pi;  // FADD ST0,ST0 0x0046960a
                volatile float wt = (float)((long double)w * (long double)t);
                volatile float rad = (float)(((twoPi / (long double)w) * (long double)r) / twoPi);
                arg = (float)((long double)wt - (long double)kF_Pi * (long double)kF_Half);
                volatile float sw = FastMath_Cos(arg);
                volatile float ax = (float)((long double)rad * (long double)sw);
                arg = (float)((long double)wt * (long double)kF_Half);
                long double ch = FastMath_Cos(arg);
                volatile float q = (float)((long double)ax / ch);  // FDIVR [slot] 0x00469674: ax32 / ch80
                volatile float hw = (float)((((long double)t - (long double)kF_Neg1) * (long double)w) * (long double)kF_NegHalf);
                arg = (float)(((long double)f->f220 - (long double)hw) - (long double)kF_Pi * (long double)kF_Half);
                volatile float s3 = FastMath_Cos(arg);
                tX = (float)((long double)q * (long double)s3 + (long double)f->posX);
                arg = (float)((long double)f->f220 - (long double)hw);
                long double c3 = FastMath_Cos(arg);
                tZ = (float)(c3 * (long double)q + (long double)f->posZ);
            }
            float nh = (float)((long double)f->f244 * (long double)t + (long double)f->heading);
            FastMath_NormalizeAngleRadians(&nh);
            heading = nh;
        }
        volatile float c5 = FastMath_Cos(heading);
        arg = (float)((long double)heading - (long double)kF_Pi * (long double)kF_Half);
        long double s5_80 = FastMath_Cos(arg);
        volatile float s5 = (float)s5_80;  // FST [ESP+0x38] 0x0046979f keeps s5_80 in ST0
        long double wx80 = ((long double)c5 * (long double)P->x + s5_80 * (long double)P->z) + (long double)tX;
        long double wz80 = ((long double)c5 * (long double)P->z + (long double)tZ) - (long double)s5 * (long double)P->x;
        dx80 = wx80 - (long double)self->pos.x;   // FSUB [EBX+0x16c] 0x004697da, 80-bit
        dz80 = wz80 - (long double)self->pos.z;   // FSUB [EBX+0x174] 0x004697d2, 80-bit
        dx = (float)dx80;                         // FST [ESP+0x14] 0x004697e8
        dz = (float)dz80;                         // FST [ESP+0x18] 0x004697e2
        t = (float)(x87_fsqrt(dx80 * (long double)dx + dz80 * (long double)dz) / (long double)self->arch->speed);
    }
    self->vel.x = (float)((long double)dx / (long double)t);  // FLD [slot]/FDIV [slot] 0x00469807
    self->vel.z = (float)((long double)dz / (long double)t);  // 0x00469818
    return t;  // FLD [ESP+0x2c] (E+0x4 arg1) at 0x00469826 (the rounded slot copy)
}
RE_REPLACE_SIG(0x004693c0, Proj_PredictInterceptTime, "projectile", "83ec24d905");

// 0x468c70: thiscall(), RET. Cruise-missile target selection on a fortress hex grid. Archetype
// targetMode 1/3/5 search the nearest enemy fortress (0x4692e0), 2/4/6 use the owner fortress.
// Mode 1/2: empty hexes next to an occupied one, nearest by Euclidean distance in fortress-local
// space; 3/4: empty hexes, 5/6: occupied hexes, both ranked by the original's linear score
// ((((hx - lx*hx) - lx) + hz) - lz*hz) - lz (as in the asm, 0x469070..0x4690a2). If a hex
// scored within searchRadius^2 the target becomes (2, fortress, hx, 0, hz), else
// (3, -, own position with y = 0).
// Deviation: the original leaves the best-hex locals [ESP+0x34]/[ESP+0x3c] (and, for a mode
// outside 1..6, the fortress pointer at [ESP+0x24]) uninitialised and stores them into
// target.pos whenever NO hex scored below the 100000.0 start value and searchRadius >=
// 316.23 (tail store gate is best <= searchRadius^2, 0x468ed0); this version uses 0 there.
// Self-tested 0x00468c70 (session 218) with coordinates scaled so at least one hex always
// scores and searchRadius < 100000 keeps that reachable - this deviation is not reachable
// in the test.
void __thiscall Proj_AcquireTargetHex(CProjectile *self)
{
    float best;
    F32_SetBits(&best, 0x47c35000);  // 100000.0f
    float bx = 0.0f, bz = 0.0f;      // [ESP+0x34] / [ESP+0x3c]
    int8_t mode = self->arch->targetMode;
    uint32_t sel = (uint32_t)((int32_t)mode - 1);
    CFortress *f = 0;
    if (sel <= 5) {
        int kind = (int)(sel >> 1);  // 0: modes 1/2, 1: modes 3/4, 2: modes 5/6
        if (mode == 1 || mode == 3 || mode == 5)
            f = Proj_FindNearestEnemyFortress_VA(self);
        else
            f = self->ownerFort;
        if (!f)
            goto world;
        float c = FastMath_Cos(f->heading);
        float s = FastMath_Cos(f->heading - kF_Pi * kF_Half);
        float dx = self->pos.x - f->posX;
        float dz = self->pos.z - f->posZ;
        float lx = c * dx - s * dz;  // 00468d55 FSTP slot: rounded, re-read as slot everywhere
        // M140i-8: lz has NO slot in the original - x87expr prints it as the raw expression
        // tree (s*dx + c*dz of the rounded slots) inside every score/distance line
        // (00468e5b/004690a4): kept 80-bit on the stack. The four factors are float-exact,
        // each product is exact in long double; a two-term FADD is commutative.
        long double lz = (long double)s * (long double)dx + (long double)c * (long double)dz;
        const int32_t *grid = &f->hexGrid[0][0];
        for (int32_t j = 0; j < 32; j++) {
            for (int32_t i = 0; i < 32; i++) {
                if (!(f->hexFlags[i][j] & 0x10000))
                    continue;
                int32_t cell = f->hexGrid[i][j];
                float hx, hz;
                long double d;                 // compared RAW vs the rounded best slot (00468e5b/004690a4)
                if (kind == 0) {
                    if (cell != 0)
                        continue;
                    int32_t k;
                    for (k = 0; k < 6; k++) {  // neighbours (0x4692c4 table); no bounds check
                        int32_t di = 0, dj = 0;
                        switch (k) {
                        case 0: di = -1; break;
                        case 1: dj = -1; di = (j & 1) ? 0 : -1; break;
                        case 2: dj = -1; di = (j & 1) ? 1 : 0; break;
                        case 3: di = 1; break;
                        case 4: dj = 1; di = (j & 1) ? 1 : 0; break;
                        case 5: dj = 1; di = (j & 1) ? 0 : -1; break;
                        }
                        if (grid[((di + i) << 5) + dj + j] != 0)
                            break;
                    }
                    if (k >= 6)
                        continue;
                    // M140i-8 (x87expr, modes 1/2): hx/hz are stored as FLOAT for the answer
                    // (00468e35/00468e3f FSTP) but RECOMPUTED RAW 80-bit in the distance
                    // (00468e5b expands the int-products again); ex = hx_raw - lx is stored
                    // rounded (00468e47 FSTP) and multiplied by the RAW ex; the ez factor
                    // pair is raw x raw (lz stays the unrounded product-sum).
                    long double hx80 = ((long double)(float)i * (long double)kF_2_51
                                        + (long double)(float)(j & 1) * (long double)g_HexHalfW)
                                       - (long double)g_HexHalfW * (long double)kF_32;
                    long double hz80 = (long double)g_HexZ0 * (long double)kF_32
                                       - (long double)(float)j * (long double)g_HexRowZ;
                    hx = (float)hx80;                       // rounded copy: the answer local
                    hz = (float)hz80;
                    long double ex80 = hx80 - (long double)lx;
                    volatile float exr = (float)ex80;       // 00468e47 FSTP [ESP+0x20]
                    long double ez80 = hz80 - lz;
                    d = ex80 * (long double)exr + ez80 * ez80;   // 00468e5b FADDP order
                } else {
                    if (kind == 1 ? cell != 0 : cell == 0)
                        continue;
                    // M142-fix-3: 1998 builds hx/hz 80-bit (FILD ints, FMUL mem raw,
                    // FADDP 00469054, FSUBP ST2 00469056/0046908c) and rounds ONCE at
                    // FSTP [ESP+0x24] 0046906a / FSTP [ESP+0x30] 00469090; only those
                    // rounded slots are re-read by the score (00469070/0046907e/00469096).
                    // long double locals keep that until the float assignment (fstore-safe).
                    hx = (float)(((long double)(float)i * kF_2_51
                                  + (long double)(float)(j & 1) * g_HexHalfW)
                                 - (long double)g_HexHalfW * kF_32);   // 0046906a FSTP
                    hz = (float)((long double)g_HexZ0 * kF_32
                                 - (long double)(float)j * g_HexRowZ); // 00469090 FSTP
                    // M140i-8: 004690a4 reads hx/hz/lx from their rounded SLOTS
                    // (0046906a/00469090/00468ffa FSTP) and only lz as the raw product-sum;
                    // d itself is compared RAW and stored rounded only into best (004690b7).
                    d = (((((long double)hx - (long double)lx * (long double)hx)
                           - (long double)lx) + (long double)hz)
                         - lz * (long double)hz) - lz;
                }
                if (X87_C0(d, best)) {
                    bx = hx;
                    bz = hz;
                    volatile float vf = d; // 0x468e6e FSTP [ESP+0x18]: the running best is
                    best = vf;             // kept as FLOAT and re-read by every FCOM
                }
            }
        }
    }
    if (f) {
        // 0x468ec3-0x468ed9: same tail as 0x4692e0 (probe-proven model there): store iff
        // best <= r*r; best is the float-rounded running best (FSTP/FCOM [ESP+0x18]).
        // M142-fix-3: r*r is the raw FMUL ST2 at 00468ecc - never spilled, so compute it
        // in long double (-ffloat-store would round the float product before the compare).
        float r = self->arch->searchRadius;
        if (X87_C0C3(best, (long double)r * (long double)r)) {
            self->target.pos.x = bx;
            F32_SetBits(&self->target.pos.y, 0);
            self->target.pos.z = bz;
            self->target.obj = f;
            self->target.type = 2;
            return;
        }
    }
world:
    self->target.type = 3;
    self->target.pos = self->pos;
    F32_SetBits(&self->target.pos.y, 0);
}
RE_REPLACE_SIG(0x00468c70, Proj_AcquireTargetHex, "projectile", "83ec3c5355");

// ============================================================================
// I51 (M068 reply, P068a/P068b prep): weapon-fire and particle-spawn functions after the
// M067 range (0x00469f80..0x0046b120). NOTE: the "fortress" argument the prep called
// CFortress is a CFortressComponent (the weapon): +0x3f0 fortress / +0x3f4 ownerFortress /
// +0x54c def are component.h CFortressComponent members.
// ============================================================================

// .rdata tables of this range (Ghidra read_memory 0x0054a9a0 +0x160 THIS session: 0x0054a9a8
// holds 53,57,61; 0x0054a9b8 three copies of 88,88,89,90; 0x0054aaa8 the eight floats
// 0.8,1.7,0.9,1.4,1.0,1.05,1.1,1.15). Row strides 0x1C and the 0x00589920 limit blocks are
// from the M068 reply; exercised by the 0x0046b120 / 0x0046ab40 differential tests.
#define kChunkArchBase_54a9a8    ((const int32_t *)(uintptr_t)0x0054a9a8u)
#define kDepositSparkArch_54a9b8 ((const uint32_t *)(uintptr_t)0x0054a9b8u)
#define kScatterScale_54aaa8     ((const float *)(uintptr_t)0x0054aaa8u)
#define kSpreadRow_54aad8(i)     ((const int32_t *)(uintptr_t)(0x0054aad8u + (uint32_t)(i) * 0x1cu))
#define kChunkLimits_589920(t, j) \
    (*(const float *)(uintptr_t)(0x00589920u + (uint32_t)(t) * 0x10u + (uint32_t)(j) * 4u))
// Floatstone chunk accumulators (scriptvm.cpp:2590 has the uint32 views g_uField_5acbbc/
// 5acc04/5acc20, written from the dwords 0x00589928/38/48 = these rows' limit j=2) and the
// harvest totals (g_5b1220/g_5b1224 int32 views in globals.h, menu.cpp resets); FLOAT here.

// 0x0046b430: thiscall(CProjectile *, int32 arch, uint32 x, uint32 y, uint32 z, float size,
// int32 idx, const float *matrix), RET 0x1C. Layout VERIFIED at the call site THIS session
// (0046b3db..0046b40d): pushes in source order arch, x, y, z, size, idx, matrix - the last
// three come from the size local slot (0046b38a FST [ESP+0x14] E-0x20), the saved EDX and arg4 ([ESP+0x44] E+0x10); the
// x/y/z of the caller's args 0..2 are copied into the frame (SUB ESP,0xc + three MOVs).
// RET 0x1C confirmed at the callee tail: 0046b6cf POP ESI/EBX, ADD ESP,0x20, c21c00.
// REBUILT below this session (I51 chunk 2); called directly in-TU by FloatstoneBurst.
void __thiscall Proj_SpawnChunkEffect(CProjectile *, int32_t arch, uint32_t x, uint32_t y,
                                      uint32_t z, float size, int32_t idx, const float *mat);

typedef void(__thiscall *AccuracyScatterFn)(CProjectile *, CFortressComponent *);
#define ApplyAccuracyScatter_VA RE_FUNC(AccuracyScatterFn, 0x0046ab40)

// Standalone archetype record at 0x005ad288 (not an index into PROJ_ARCHETYPES: the delta
// from 0x005acc70 is 0x618, not a multiple of 0x9C) used by the special weapon (M068 reply).
#define kSpecialWeaponArch ((const ProjArchetype *)(uintptr_t)0x005ad288u)

// 0x469f80: thiscall(CFortressComponent *comp, const Vec3f *pos, const Vec3f *aim), RET 0xC,
// ECX = the projectile. Body read IN FULL vs decomp/strat_all.asm 00469f80..0046a1a2 (549 B)
// THIS session. The prep mislabelled the signature: the [EDI+0x3f0/0x54c] reads are the
// CFortressComponent fortress/def, and the "float speed p2" it saw is arch->speed copied
// over the DEAD pos argument slot (00469ff9 MOV [ESP+0x34],EDX writes entry+0x8 = the pos
// argument, already consumed by the 0x4671d0 call at 00469fde).
// Weapon def byte +0x228 selects the archetype row (MOVSX -> 0x5acc70 + id*156); if the
// fortress flags1d7c bit 0x20000 is set and that byte == 0xC, kSpecialWeaponArch is used
// instead (00469f91..fb7). Spawn via Proj_SpawnFromComponent, aim via
// Proj_ApplyDecoyAttraction; arch byte +0x03 (1 = ballistic lead, 2 = straight + fixed vy,
// 3 = vertical-only fixed vy) selects the branch. x87 intermediates that the original KEEPS
// at 80-bit (never FST'd) are reproduced with long double; every FST/FSTP round-trip is an
// explicit (float) cast. NOT TESTABLE (needs pools/archetypes/beam table): asm-checked.
void __thiscall FireComponentWeapon(CProjectile *self, CFortressComponent *comp,
                                    const Vec3f *pos, const Vec3f *aim)
{
    Vec3f v;
    const ProjArchetype *spawn;
    const uint8_t *def = (const uint8_t *)comp->def;
    if (comp->fortress->flags1d7c & 0x20000 && def[0x228] == 0x0c)   // 00469f91/00469fa3
        spawn = kSpecialWeaponArch;
    else
        spawn = PROJ_ARCHETYPES + *(const int8_t *)(def + 0x228);    // 00469fc5..fd4
    Proj_SpawnFromComponent_VA(self, (ProjArchetype *)spawn, comp, pos);

    volatile float speed = self->arch->speed;        // 00469fee FLD [arch+0x2c] raw bits
    Proj_ApplyDecoyAttraction_VA(self, comp, aim, &v);
    if (X87_C3(v.y, 0.0f))                           // 0046a002 FCOMP kF_Zero TEST AH,0x40
        speed = (float)((long double)speed + (long double)speed); // 0046a017 FADD ST0,ST0

    const int8_t ty = self->arch->unk_03;            // 0046a023 MOVSX byte [arch+0x03]
    if (ty == 2) {                                   // 0046a04f
        self->vel.y = self->arch->attract;           // 0046a04f MOV EAX,[EAX+0x1c]; +0x158
        self->vel.x = 0.0f;                          // 0046a058..66 XOR EAX,EAX stores
        self->vel.z = 0.0f;
        self->gravity = 0.0f;
    } else if (ty == 3) {                            // 0046a034
        self->gravity = 0.0f;                        // 0046a037 MOV [ESI+0x17c],0
        self->vel.y = self->arch->attract;           // 0046a034 MOV EDX,[EAX+0x1c]; +0x158
    } else if (ty == 1) {                            // 0046a074
        if (*(const uint16_t *)(def + 0x48) != 0x23) // 0046a07a CMP word [def+0x48],0x23
            ClampTargetPoint(comp, &v, &self->pos, comp->fortress->heading); // 0046a097..9c

        long double dx87 = (long double)v.x - (long double)self->pos.x;   // 0046a0a5..a9
        long double dz87 = (long double)v.z - (long double)self->pos.z;   // 0046a0a1..b1
        volatile float dx = (float)dx87;            // 0046a0bf FST [ESP+0x14]
        volatile float dz = (float)dz87;            // 0046a0c5 FST [ESP+0x1c]
        // 0046a0cb FMUL [ESP+0x14]: dx80 * the FST'd dx32 (same for dz), sum + FSQRT stay
        // 80-bit; FST [ESP+0x24] stores the rounded dist, re-loaded later for the vy ratio.
        long double dist87 = x87_fsqrt(dx87 * (long double)dx + dz87 * (long double)dz);
        volatile float dist = (float)dist87;
        long double flight87 = dist87 / (long double)speed;               // 0046a0dd FDIV mem
        volatile float flight = (float)flight87;                          // 0046a0e1 FST +0x28
        const float archMin30 = *(const float *)((const uint8_t *)self->arch + 0x30);
        if (X87_C0(flight87, archMin30))             // 0046a0e5 FCOMP [arch+0x30] TEST AH,0x1
            flight = archMin30;

        Beam_AddBeam((const int32_t *)&v, (const int32_t *)&v, flight); // 0046a0f6..0046a103 (ECX=EDX=&v, RET 4)

        const float scale34 = *(const float *)((const uint8_t *)self->arch + 0x34);
        volatile float vy = (float)(((long double)dist / (long double)flight) // 0046a108..12f
                                    * (long double)scale34);
        self->vel.y = vy;
        long double yd = (long double)v.y - (long double)self->pos.y;     // 0046a116 kept 80-bit
        long double q = (yd + yd) / (long double)flight;                  // 0046a135
        self->vel.x = (float)((long double)dx / (long double)flight);     // 0046a149..165
        self->vel.z = (float)((long double)dz / (long double)flight);     // 0046a14d..16b
        self->gravity = (float)(((long double)vy + (long double)vy - q)   // 0046a139..171
                                / ((long double)flight - (long double)kF_One));
        if (X87_C3(self->arch->gravity, 0.0f))       // 0046a177 FCOMP kF_Zero TEST AH,0x40
        {
            self->vel.y = 0.0f;                      // 0046a189/18f XOR EAX,EAX stores
            self->gravity = 0.0f;
        }
        // G0223/asm re-read THIS session: the scatter call belongs ONLY to the
        // ty==1 tail: 0x0046a195 PUSH EDI; MOV ECX,ESI; CALL 0x0046ab40, then falls
        // into the epilogue at 0x0046a19d. ty==3 returns at 0x0046a047..4c, ty==2 at
        // 0x0046a06c..71, and any other ty via JNZ 0x0046a19d (0x0046a02e) - all
        // four epilogues are POP EDI;POP ESI;ADD ESP,0x18;RET 0xc WITHOUT scatter.
        ApplyAccuracyScatter_VA(self, comp);         // 0046a198 CALL 0x0046ab40 (PUSH EDI, RET 4)
    }
}
RE_REPLACE_SIG(0x00469f80, FireComponentWeapon, "src/game/projectile.cpp", "83ec185657");

// 0x46a2f0: thiscall(CProjectile *self, CFortressComponent *comp, const Vec3f *muzzle,
// CFortress *predFort, const Vec3f *localOffset, int32_t addBeam), RET 0x14 (c21400 at
// 0046a41b AND 0046ab37 - both epilogues pop 5 args + locals + the 4 saved regs; entry
// MOV EAX,[ESP+4] = comp, ECX = the projectile, SUB ESP,0x7c + PUSH EBX/EBP/ESI/EDI =
// 8b44240483ec7c). Body read IN FULL vs decomp/strat_all.asm 0046a2f0..0046ab37 (2122 B)
// THIS session. Fires a component weapon at a hex on a (possibly moving) fortress with a
// 3-iteration lead-prediction loop:
//  - Archetype select as in FireComponentWeapon (def byte +0x228 MOVSX -> PROJ_ARCHETYPES
//    + id*0x9C), but here the special is flags1d7c & 0x20000 AND byte == 0x1E (0046a303/
//    0046a315) and the record is 0x005ad018 (PUSH 0046a327) = PROJ_ARCHETYPES + 6*0x9C:
//    an IN-TABLE row (row 6), not a standalone record like kSpecialWeaponArch.
//  - Muzzle transformed into the self->sourceFort(+0x114) frame via FastMath_Cos yaw /
//    yaw-PI*0.5 pairs (0046a361..0046a3f2): localMuzzleX/Y slots +0x4c/+0x44.
//  - arch byte +0x03: 1 -> lead branch (0046a41e); 3 -> vel.y = arch+0x1c, gravity = 0 and
//    RETURN without scatter (0046a401..0046a41b); anything else -> epilogue at 0046ab30.
//  - Loop x3 (counter slot +0x2c, MOV 3 at 0046a59a, JNZ bottom 0046a9dd): lead80 =
//    FSQRT(dX80*dX80 + dZ80*dZ32)/arch->speed (0046a5b8..0046a5e8 - note dX is squared in
//    80-bit, dZ through its FST'd 32-bit copy 0046a5d2), clamped by arch+0x30 with
//    FCOMP/TEST AH,1 (NaN clamps, 0046a5ef); Fort_PredictMotion (00442930 thiscall RET 8,
//    0046a600..0c) gives predPos + predicted heading; targetX/Y/Z rebuilt from localOffset
//    around it (0046a63e..0046a688).
//  - Target fortress advance when flags & 0x200 (TEST AH,2 0046a695): else take pos/yaw as
//    is and JMP 0046a95d. Smoothed motion f42c/f430 passes four gates (product sign C0
//    0046a6e1, |f42c-f250| > |f250*0.125| 0046a728, |f430| > |f244|*4 0046a76b FCOMPP,
//    lead*|f430|*0.5 > 1.5 0046a799) - any fail jumps to the shared fallback at 0046a7a0
//    (lin = f250, ang = 0). fabs of both, then straight-line when |ang| <= 0.001 (FCOMP
//    0046a7e4 + TEST AH,0x41 JNZ -> NaN straight-line too) else the arc/chord formula
//    (0046a7fb..0046a92e), then yaw = f244*lead + heading normalised IN A SLOT by
//    FastMath_NormalizeAngleRadians ECX (0046a934/50 - Ghidra C drops the ECX).
//  - After the loop: Proj_ApplyDecoyAttraction_VA in = copy at +0x74, out = the +0x38
//    triple; ClampTargetPoint(comp, target, origin, comp->fortress->heading captured at
//    0046a5a4..b4); Beam_AddBeam ECX = the pre-loop target triple (slots +0x80/84/88,
//    0046aa42..52), EDX = clamped target, stack float = leadTime, RET 4; parabolic
//    vel/gravity stores (0046aa57..0046ab0c - both sqrts mix an 80-bit value with the
//    FST'd 32-bit copy: loop dX87*dX32 + dZ87*dZ87 (0046a5d2/da/e0), post-loop
//    fX87*fX32 + fZ87*fZ32 (0046aa85/95); vel.x/vel.z use the RELOADED 32-bit slots
//    (0046aadc FLD [ESP+0x1c] E-0x70 / 0046aae0 FLD [ESP+0x20] E-0x6c, 0046aae8 FDIV [ESP+0x10] E-0x7c), not the 80-bit diffs); gravity==0-or-NaN zeroes
//    vel.y/gravity (TEST AH,0x40 at 0046ab17); ApplyAccuracyScatter_VA (0046ab28, RET 4).
// NOT self-testable (live projectile pool + un-rebuilt 0x442930/0x4671d0 + fortress
// fields): asm-checked in full; see RE_SELFTEST_SKIP note in st_projectile.cpp.
void __attribute__((thiscall)) Proj_FireComponentWeaponAtMovingHex(
    CProjectile *self, CFortressComponent *comp, const Vec3f *muzzle,
    CFortress *predFort, const Vec3f *localOffset, int32_t addBeam)
{
    const uint8_t *def = (const uint8_t *)comp->def;
    const ProjArchetype *spawn;
    if ((comp->fortress->flags1d7c & 0x20000) != 0 && def[0x228] == 0x1e)  // 0046a303..15
        spawn = PROJ_ARCHETYPES + 6;                    // 0046a327 PUSH 0x5ad018
    else
        spawn = PROJ_ARCHETYPES + *(const int8_t *)(def + 0x228);  // 0046a337..53 (LEA 5*id SHL 3 SUB id = id*0x9C)

    Proj_SpawnFromComponent_VA(self, (ProjArchetype *)spawn, comp, muzzle); // 0046a354

    CFortress *targ = self->sourceFort;                 // 0046a35b [+0x114]
    volatile float cosT = FastMath_Cos(targ->heading);  // 0046a367/68 -> FSTP [ESP+0x20]
    volatile float sinT = FastMath_Cos((float)((long double)targ->heading
                                               - (long double)kF_Pi * (long double)kF_Half));  // 0046a36d..0046a3af
    volatile float dxm = (float)((long double)muzzle->x - (long double)targ->posX);  // 0046a3b9
    volatile float dzm = (float)((long double)muzzle->z - (long double)targ->posZ);  // 0046a3c5
    volatile float localMuzzleX = (float)((long double)sinT * (long double)dxm
                                          + (long double)cosT * (long double)dzm);   // FSTP [ESP+0x4c] 0046a3f2
    volatile float localMuzzleZ = (float)((long double)cosT * (long double)dxm
                                          - (long double)sinT * (long double)dzm);   // FSTP [ESP+0x44] 0046a3ed

    const int8_t ty = self->arch->unk_03;               // 0046a3e5 MOVSX byte [arch+0x03]
    if (ty == 3) {                                      // 0046a3f8 SUB EAX,2 -> JNZ fall
        self->gravity = 0.0f;                           // 0046a404 MOV [EBX+0x17c],0
        self->vel.y = self->arch->attract;              // 0046a401/0e [arch+0x1c] -> +0x158
        return;                                         // 0046a414..1b
    }
    if (ty != 1)
        return;                                         // 0046a3fb JNZ 0046ab30

    float targetY = predFort->posY;                     // 0046a43c/42 [EBP+0x294]
    volatile float sinP = FastMath_Cos((float)((long double)predFort->heading
                                               - (long double)kF_Pi * (long double)kF_Half));  // 0046a41e..0046a449
    volatile float cosP = FastMath_Cos(predFort->heading);       // 0046a44e..60
    volatile float targetX = (float)((long double)sinP * (long double)localOffset->z
                                     + (long double)cosP * (long double)localOffset->x
                                     + (long double)predFort->posX);  // 0046a465..0046a497 FSTP
    volatile float targetZ = (float)(((long double)cosP * (long double)localOffset->z
                                      + (long double)predFort->posZ)
                                     - (long double)sinP * (long double)localOffset->x);  // 0046a4a3..0046a4e5
    sinT = FastMath_Cos((float)((long double)targ->heading
                                - (long double)kF_Pi * (long double)kF_Half)); // 0046a4dd..0046a524
    cosT = FastMath_Cos(targ->heading);                 // 0046a50b..0046a529
    volatile float originX = (float)((long double)sinT * (long double)localMuzzleX
                                     + (long double)cosT * (long double)localMuzzleZ
                                     + (long double)targ->posX);  // 0046a52e..0046a557 FSTP
    volatile float originZ = (float)(((long double)cosT * (long double)localMuzzleX
                                      + (long double)targ->posZ)
                                     - (long double)sinT * (long double)localMuzzleZ);  // 0046a568..0046a5aa
    float originY = targ->posY;                         // 0046a501/07 [ESI+0x294] -> +0x5c
    Vec3f initPos = { targetX, targetY, targetZ };      // 0046a4c6..0046a4fa slots +0x80/84/88
    float shooterYaw = comp->fortress->heading;         // 0046a5a4..b4 -> slot +0x34
    volatile float leadTime = 0.0f;                     // frame slot +0x10, live after the
                                                        // loop (beam duration, velocity)
    for (int32_t iter = 3; iter != 0; --iter) {         // 0046a59a / 0046a9cc..dd JNZ
        long double dX87 = (long double)targetX - (long double)originX; // 0046a5bc..c0
        long double dZ87 = (long double)targetZ - (long double)originZ; // 0046a5b8/c6
        // F2 G0224 r2: 0046a5d2 FST [ESP+0x1c] stores dX (ST0 after both FSUBs),
        // 0046a5da FMUL [ESP+0x1c] = dX87*dX32, 0046a5e0 FMUL ST2 = dZ87*dZ87 (80-bit).
        volatile float dX32 = (float)dX87;              // 0046a5d2 FST [ESP+0x1c]
        ProjArchetype *arch = self->arch;               // 0046a5cc
        long double lead87 = x87_fsqrt(dX87 * (long double)dX32 + dZ87 * dZ87)
                             / (long double)arch->speed; // 0046a5e4..0046a5e8 FSQRT/FDIV +0x2c
        const float archMin30 = *(const float *)((const uint8_t *)arch + 0x30);
        leadTime = (float)lead87;                       // 0046a5eb FST [ESP+0x10]
        if (X87_C0(lead87, archMin30))                  // 0046a5ef FCOMP [arch+0x30] vs unrounded ST0
            leadTime = archMin30;                       // 0046a5f4 TEST AH,1: < or NaN clamps

        Vec3f predPos;
        float predYaw = Fort_PredictMotion(predFort, &predPos, leadTime); // 0046a600..0c RET 8
        volatile float cosPY = FastMath_Cos(predYaw);   // 0046a615..2d
        volatile float sinPY = FastMath_Cos((float)((long double)predYaw
                                                    - (long double)kF_Pi * (long double)kF_Half)); // 0046a61f..48
        targetX = (float)((long double)cosPY * (long double)localOffset->x
                          + (long double)sinPY * (long double)localOffset->z
                          + (long double)predPos.x);    // 0046a63e..0046a676
        targetZ = (float)(((long double)cosPY * (long double)localOffset->z
                           + (long double)predPos.z)
                          - (long double)sinPY * (long double)localOffset->x);  // 0046a670..84
        targetY = predPos.y;                            // 0046a67a..88

        CFortress *t = self->sourceFort;                // 0046a67e
        float nextOriginY = t->posY;                    // 0046a68f/98 -> slot +0x54
        volatile float nextX, nextZ, nextYaw;
        if ((t->flags & 0x200) == 0) {                  // 0046a68c TEST AH,0x2 (flags +0x14)
            nextX = t->posX;                            // 0046a69e..b8
            nextZ = t->posZ;
            nextYaw = t->heading;
        } else {
            float lin = t->f42c, ang = t->f430;         // 0046a6cd..dd
            if (!((long double)t->f250 * (long double)t->f42c >= 0.0L)) {
                // 0046a6c1..ec FLD f250; FMUL f42c; FCOMP kF_Zero; TEST AH,1 JNZ -> C0
                // (product < 0 OR NaN)
                lin = t->f250; ang = 0.0f;              // 0046a7a0..ae shared fallback
            } else {
                long double diff = (long double)t->f42c - (long double)t->f250;
                // M144-51: the 1998 fabs pattern is FCOM 0.0f; FNSTSW; TEST AH,0x1
                // (C0 = LESS-or-UNORDERED); JZ skip; FCHS - asm 0046a6fe-70b, 0046a719-726,
                // 0046a73b-748, 0046a750-75d, 0046a776-783, 0046a7be-7c9, 0046a7dd-7e2
                // (all read THIS session), so a NaN is negated as well. `x < 0.0` is false
                // for NaN and left the sign bit alone.
                if (!(diff >= 0.0L)) diff = -diff;      // 0046a6f2..0b fabs (AH,0x1)
                long double tol = (long double)t->f250 * (long double)kF_0_125;
                if (!(tol >= 0.0L)) tol = -tol;         // 0046a70d..26 fabs (AH,0x1)
                if (diff > tol) {                       // 0046a728..33 FCOMP + TEST AH,0x41
                    lin = t->f250; ang = 0.0f;          //   JZ: strictly-greater falls back
                } else {                                //   (NaN -> C3+C0 -> no jump)
                    long double sa = (long double)t->f430;
                    if (!(sa >= 0.0L)) sa = -sa;        // 0046a735..48 fabs (AH,0x1: NaN flips too)
                    long double ra = (long double)t->f244;
                    if (!(ra >= 0.0L)) ra = -ra;        // 0046a74a..5d fabs (AH,0x1)
                    if (sa > ra * (long double)kF_4) {  // 0046a75f..6e FCOMPP + TEST AH,0x41
                        lin = t->f250; ang = 0.0f;      //   JZ strictly-greater
                    } else if ((long double)leadTime * sa * (long double)kF_Half
                               > (long double)kF_1_5) { // 0046a770..0046a79e: TEST AH,0x41
                        lin = t->f250; ang = 0.0f;      //   JNZ keeps smoothed -> fall into
                    }                                   //   fallback only when > 1.5
                }
            }
            volatile float linAbs = lin;                // 0046a7b2..c9 fabs + FSTP back
            if (!(linAbs >= 0.0f)) linAbs = -linAbs;    // M144-51: 0046a7b6 FCOMP 0.0f; TEST
            // AH,0x1; JZ 0x0046a7cd skip; FLD/FCHS/FSTP -> a NaN lin is stored NEGATED.
            volatile float angAbs = ang;                // 0046a7cd..e2 fabs (ST kept)
            if (!(angAbs >= 0.0f)) angAbs = -angAbs;    // M144-51: 0046a7d1 FCOMP 0.0f; TEST
            // AH,0x1; JZ 0x0046a7e4 skip; FLD [ESP+0x14]; FCHS -> NaN ang negated in ST too.
            if (!(angAbs > kF_0_001)) {                 // 0046a7e4..f5 FCOMP + TEST AH,0x41
                //   JNZ: <= or NaN -> straight-line branch at 0046a8e5
                volatile float sinM = FastMath_Cos((float)((long double)t->f220
                                                           - (long double)kF_Pi * (long double)kF_Half)); // 0046a8e5..0046a904
                nextX = (float)(((long double)linAbs * (long double)sinM
                                 * (long double)leadTime) + (long double)t->posX);
                                                        // 0046a8fe..0046a91d
                nextZ = (float)(((long double)FastMath_Cos(t->f220) * (long double)linAbs
                                 * (long double)leadTime) + (long double)t->posZ);
                                                        // 0046a90c..0046a938
            } else {                                    // arc branch 0046a7fb..0046a8df
                long double twoPi = (long double)kF_Pi + (long double)kF_Pi; // 0046a7fb
                volatile float turn_f = (float)((long double)ang * (long double)leadTime); // 0046a81a FSTP
                // F2 G0224 r1: 0046a80d FLD ST2 (twoPi), a80f FDIV ang, a814 FMUL
                // linAbs, then 0046a828 FDIV ST0,ST2 divides by twoPi again -> ratio
                // = ((twoPi/ang)*linAbs)/twoPi; FSTP to [ESP+0x20->frame+0x1c] at
                // 0046a832 makes it float32 before a854 FMUL [sinTurn]. (src had
                // omitted the final FDIV, leaving an extra 2*pi in chord.)
                volatile float arcRatio = (float)(((twoPi / (long double)ang)
                                                   * (long double)linAbs) / twoPi); // 0046a80f..32
                volatile float sinTurn = FastMath_Cos((float)((long double)turn_f
                                                              - (long double)kF_Pi * (long double)kF_Half));
                                                        // 0046a82c..50 FSTP
                volatile float cosHalf = FastMath_Cos((float)((long double)turn_f * (long double)kF_Half));
                                                        // 0046a844..60
                // M138l (x87expr 0x0046a2f0): 0046a859 FSTP ROUNDS (arcRatio*sinTurn) to
                // float BEFORE 0046a865 FDIVR (ST0 = chordProd_f / cosHalf reg) - the
                // old single-rounding expression missed that m32 round trip.
                volatile float chordProd = (float)((long double)arcRatio * (long double)sinTurn);
                                                        // 0046a854 FMUL slot E-0x68; 0046a859 FSTP
                                                        // slot E-0x68 (the same cell)
                volatile float chord = (float)((long double)chordProd / (long double)cosHalf);
                                                        // 0046a865 FDIVR; 0046a888 FSTP
                volatile float halfStep = (float)(((long double)leadTime - (long double)kF_Neg1)
                                                  * (long double)ang * (long double)kF_NegHalf);
                                                        // 0046a86a..9c FSTP (-0.5 slot 0x53c47c)
                volatile float sinAvg = FastMath_Cos((float)(((long double)t->f220 - (long double)halfStep)
                                                             - (long double)kF_Pi * (long double)kF_Half));
                                                        // 0046a8a0..b6 FSTP
                volatile float cosAvg = FastMath_Cos((float)((long double)t->f220 - (long double)halfStep));
                                                        // 0046a8be..d6
                nextX = (float)((long double)chord * (long double)sinAvg + (long double)t->posX);
                nextZ = (float)((long double)cosAvg * (long double)chord + (long double)t->posZ);
                                                        // 0046a8e3/0046a92e..38
            }
            nextYaw = (float)((long double)t->f244 * (long double)leadTime
                              + (long double)t->heading);  // 0046a93c..46 FSTP slot
            float ny = nextYaw;
            FastMath_NormalizeAngleRadians(&ny);        // 0046a934 LEA ECX / 0046a950 CALL
            nextYaw = ny;
        }
        volatile float cosNY = FastMath_Cos(nextYaw);   // 0046a95d..75
        volatile float sinNY = FastMath_Cos((float)((long double)nextYaw
                                                    - (long double)kF_Pi * (long double)kF_Half)); // 0046a967..90
        volatile float oX = (float)((long double)cosNY * (long double)localMuzzleZ
                                    + (long double)sinNY * (long double)localMuzzleX
                                    + (long double)nextX); // 0046a986..0046a9c4
        volatile float oZ = (float)(((long double)cosNY * (long double)localMuzzleX
                                     + (long double)nextZ)
                                    - (long double)sinNY * (long double)localMuzzleZ); // 0046a9be..0046a9d0
        originX = oX; originZ = oZ; originY = nextOriginY; // 0046a9c4..d5 slot stores
    }

    Vec3f tempPos = { targetX, targetY, targetZ };      // 0046a9e3..0046aa0b copy +0x74
    Vec3f targetPos = { targetX, targetY, targetZ };    // the +0x38/0x3c/0x40 triple
    Proj_ApplyDecoyAttraction_VA(self, comp, &tempPos, &targetPos);
                                                        // 0046aa06..12 (in=copy, out=+0x38)
    Vec3f originPos = { originX, originY, originZ };
    ClampTargetPoint(comp, &targetPos, &originPos, shooterYaw);  // 0046aa17..28 RET 0xc
    if (addBeam != 0 && predFort == self->sourceFort)   // 0046aa2d..0046aa40 (XOR EDI,EDI
        Beam_AddBeam((const int32_t *)&initPos, (const int32_t *)&targetPos, leadTime);
                                                        // 0046aa42..52 ECX/EDX + float, RET 4

    ProjArchetype *arch = self->arch;
    long double fX87 = (long double)targetPos.x - (long double)self->pos.x; // 0046aa5b..67
    long double fZ87 = (long double)targetPos.z - (long double)self->pos.z; // 0046aa57/6b
    volatile float fX32 = (float)fX87;                  // 0046aa79 FST [ESP+0x1c]
    volatile float fZ32 = (float)fZ87;                  // 0046aa7f FST [ESP+0x20]
    long double fY87 = (long double)targetPos.y - (long double)self->pos.y; // 0046aa99/9d
    volatile float t2 = (float)((long double)leadTime - (long double)kF_Neg1);  // 0046aa6d/71 FSUB -1.0 -> FSTP +0x10
    // F2 G0224 r3: 0046aa95 FMUL [ESP+0x20] runs with ST0 = fZ87 (80-bit) against the
    // fZ32 slot - not fZ32*fZ32.
    long double dist87 = x87_fsqrt(fX87 * (long double)fX32
                               + fZ87 * (long double)fZ32);
                                                        // 0046aa85..aa FSQRT at 0046aaa9
    const float archArc34 = *(const float *)((const uint8_t *)arch + 0x34);
    volatile float vy = (float)(dist87 / (long double)t2 * (long double)archArc34); // 0046aaaf..0046aac4
    self->vel.y = vy;
    // F2 G0224 r4: 0046aadc/aae0 FLD dword [ESP+0x1c]/[ESP+0x20] reload the 32-bit
    // fX32/fZ32 slots before 0046aae8/a5ee FDIV [ESP+0x10] - not the 80-bit values.
    self->vel.x = (float)((long double)fX32 / (long double)t2); // 0046aaec..f8 FSTP +0x154
    self->vel.z = (float)((long double)fZ32 / (long double)t2); // 0046ab00 FSTP +0x15c
    self->gravity = (float)(((long double)vy + (long double)vy
                             - (fY87 + fY87) / (long double)t2)
                            / ((long double)t2 - (long double)kF_One));
                                                        // 0046aad2..0046ab06 FSTP +0x17c
    if (X87_C3(arch->gravity, 0.0f)) {                  // 0046ab0f..1a FCOMP + TEST AH,0x40
        self->vel.y = 0.0f;                             //   (== or NaN)
        self->gravity = 0.0f;                           // 0046ab1c/22 XOR EAX,EAX stores
    }
    ApplyAccuracyScatter_VA(self, comp);                // 0046ab28 PUSH comp, RET 4
}
RE_REPLACE_SIG(0x0046a2f0, Proj_FireComponentWeaponAtMovingHex, "world", "8b44240483");

// 0x46ab40: thiscall(CFortressComponent *gun), RET 4 (c20400 0046ac44). Body read IN FULL
// vs decomp/strat_all.asm 0046ab40..0046ac44 (263 B) THIS session. Jitter the projectile
// velocity (+0x154/158/15c) three times (order vx, vy, vz, one rand each):
// fv = (100 - [gun+0x5bc]) * 0.01 * [owner fortress(+0x3f4) +0x1bb8 when != 0]
//      * kScatterScale_54aaa8[[gun+0x184]] * 0.2 when gun->fortress(0x3f0)->flags2e0 & 0x80000,
// kept at 80-bit until ONE FSTP (0046ab91) - hence the long double accumulator; and
// new = fl32((fv32*old32) * ((FILD(rand&0x1FF)-0x100)/512) + old32) with the x87 products
// 80-bit (GCC FLT_EVAL_METHOD=2 reproduces that, same as the M067 batch).
// NOT self-testable: rand (0x005283a0 -> CRT locator 0x0052bdf0) hangs the selftest process.
void __attribute__((thiscall)) ApplyAccuracyScatter(CProjectile *self, CFortressComponent *gun)
{
    long double fv87 = ((long double)kF_100 - (long double)*(const float *)((const uint8_t *)gun + 0x5bc))
                       * (long double)kF_0_01;
    CFortress *owner = gun->ownerFortress;
    if (owner != NULL)
        fv87 *= (long double)*(const float *)((const uint8_t *)owner + 0x1bb8);
    int32_t idx = *(int32_t *)((uint8_t *)gun + 0x184);
    fv87 *= (long double)kScatterScale_54aaa8[idx];
    if (gun->fortress->flags2e0 & 0x80000)
        fv87 *= (long double)kF_0_2;
    volatile float fv = (float)fv87;   // 0046ab91 FSTP [ESP+0xc]; FLD [ESP+0xc] at 0046abae/abe7/ac20 (A956d)

    int32_t r = (int32_t)(Crt_Rand() & 0x1ffu) - 0x100;
    float old_vx = self->vel.x;
    self->vel.x = (float)(((long double)fv * (long double)old_vx)
                          * ((long double)r * (long double)kF_1_512) + (long double)old_vx);

    r = (int32_t)(Crt_Rand() & 0x1ffu) - 0x100;
    float old_vy = self->vel.y;
    self->vel.y = (float)(((long double)fv * (long double)old_vy)
                          * ((long double)r * (long double)kF_1_512) + (long double)old_vy);

    r = (int32_t)(Crt_Rand() & 0x1ffu) - 0x100;
    float old_vz = self->vel.z;
    self->vel.z = (float)(((long double)fv * (long double)old_vz)
                          * ((long double)r * (long double)kF_1_512) + (long double)old_vz);
}
RE_REPLACE_SIG(0x0046ab40, ApplyAccuracyScatter, "src/game/projectile.cpp", "518b442408");

// Model-load helpers used by Fortress_SpawnRadialDebrisRing (0x0046ac50) below and by
// CollisionUpdate/ExecuteSpecialPayload further down (moved up from the CollisionUpdate
// section; single definitions, all uses follow them).
// "Unable to load unit %d\n" (0046ad17/0046d12a PUSH 0x54229c; string noted world.h:213).
#define kStrUnableToLoadUnit_54229c ((const char *)(uintptr_t)0x0054229cu)
#define Stratosphere_FatalErrorBox  RE_FUNC(void (__cdecl *)(const char *fmt, ...), 0x00425cb0) // component.cpp:71 name
// LoadUnit_LoadOrCompileUnitModel: name + thiscall(loader; table, arg0..arg3) RET 0x14 from
// world.cpp:1040 / world_editor.cpp:786 (checked here: 5 pushes + ECX=[slot+4], no ADD ESP
// at 0046d122 and at the 0046ac50 site 0046ad0f).
// 0x004cc540 is __fastcall(ECX = model name, EDX = slot index, stack: table, a0..a3),
// RET 0x14: it reads EDX at 0x004cc54c (MOV [ESP+0x30],EDX) and 0x004cc573 (CMP
// [EBP+EDX*4],0); every original caller leaves EDX = slot+0x08 live from its own
// table[index] check (e.g. 0x0041a732, 0x004729a8). Declared thiscall until
// 2026-11-08 -> EDX was garbage -> W11 crash at 0x004cc573 on mission load.
#define LoadUnit_LoadOrCompileUnitModel \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *loader, int32_t index, int32_t *table, int32_t arg0, \
                                               int32_t arg1, int32_t arg2, int32_t arg3), 0x004cc540)

// Rock model-index table (8 entries picked from Crt_Rand() & 7, 0046acd7
// MOV ESI,[EAX*4+0x0054abd8]) giving PROJ_MODEL_DESCS slots (SHL 5 + 0x005bb558).
#define kRockModelIdx_54abd8   ((const int32_t *)(uintptr_t)0x0054abd8u)

// 0x0046ac50: __thiscall(CFortress *self, int32_t count, int32_t archIdx, float x, float y,
// float z, float speed), RET 0x18 (c21800 at 0046ae33; both exits). Body read IN FULL vs
// decomp/strat_all.asm 0046ac50..0046ae33 (486 B) THIS session. Spawns `count` radial debris
// projectiles of archetype archIdx around self at position (x,y,z): step = fl32((2*Pi)/count)
// computed in 80-bit BEFORE the count<=0 test (0046ac53..65; division-by-zero gives inf, the
// x87 way - never reached when count<=0 anyway), start angle = fl32((Crt_Rand()&0xff) *
// kF_1_256) (0046ac69..8a: the count argument slot [ESP+0x10] is reused as the float angle
// accumulator - same slot-scratch trick as Proj_SpawnRadialSubMunitions 0x0046e8f0).
// Per iteration re-reads g_ProjFree; a NULL pool skips ONLY the spawn (angle/counter still
// advance, 0046aca8 JZ 0046ae16). Proj_SpawnFromFortress(np, PROJ_ARCHETYPES[archIdx], self,
// &x-arg) (0046acca; the callee reads the three consecutive stack args as a float triple,
// RET 0xc). Rock model: slot = PROJ_MODEL_DESCS + kRockModelIdx_54abd8[Crt_Rand()&7]*0x20,
// the CWorldModelSlot load-if-null dance (0046ace7..0046ad31; Stratosphere_FatalErrorBox branch ADD ESP,8,
// LoadUnit RET 0x14 with ECX=loader - Ghidra drops it, the row in the reply file confirms).
// Writes: +0x17c gravity = 0 (the reply's "m_fAccelY" is component.h's gravity), +0x0a0 model,
// +0x154 vel.x = fl32(cos_f(fl32(angle - Pi*Half)) * speed), +0x15c vel.z = fl32(cos_f(angle)
// * speed) (the sin-by-cos form; the float(angle-Pi*Half) rounding at 0046ad54 FSTP is the
// argument store), then THREE jitter chains +0x154/+0x158/+0x15c (0046ad7a..0046ae10):
// r = Crt_Rand() SAR 7 (arithmetic: signed [-256,255]), v = fl32(v + (r*kF_1_512)*(v*kF_0_8))
// with both products and the FADD re-reading v from memory kept 80-bit (identical chain to
// Proj_SpawnRadialSubMunitions 0046e9b7..0046ea4d). Loop tail 0046ae16..26: angle = fl32(angle
// + step); DEC counter; JNZ. NOT self-testable (Crt_Rand hangs the selftest process, st_
// projectile.cpp note; live g_ProjFree pool + un-rebuilt spawn/damage callees).
void __attribute__((thiscall)) Fortress_SpawnRadialDebrisRing(
    CFortress *self, int32_t count, int32_t archIdx, float x, float y, float z, float speed)
{
    // volatile: step/angle0/angle are 32-bit stack slots in the original (FSTP [ESP+0x8]
    // FSTP [ESP+0x8] (slot E-0x4) 0046ac65; FSTP [ESP+0x10] 0046ac8a; FLD [ESP+0x20]/FADD [ESP+0x18]/FSTP [ESP+0x20]
    // 0046ae16..22 - the angle rounds to float EVERY iteration). A956d, slots re-read this
    // session; step FILD'd from the count slot, 2*Pi by FADD ST0,ST0 (0046ac59) - kept.
    volatile float step = (float)(((long double)kF_Pi + (long double)kF_Pi)
                                  / (long double)count);        // 0046ac53..65
    volatile float angle0 = (float)((long double)(Crt_Rand() & 0xff)
                                    * (long double)kF_1_256);   // 0046ac69..8a (0053c4b0 = kF_1_256)
    if (count <= 0)                                             // 0046ac82 TEST / JLE
        return;
    volatile float angle = angle0;
    for (int32_t n = count; n != 0; n--) {                      // 0046ae1e DEC / 0046ae26 JNZ
        CProjectile *np = g_ProjFree;                           // 0046aca0 [0x005acc50]
        if (np != NULL) {
            const Vec3f pos = { x, y, z };                      // 0046acb8 LEA [ESP+0x28]
            Proj_SpawnFromFortress(np, PROJ_ARCHETYPES + archIdx, self, &pos);  // 0046acca
            // model slot (0046acd4..e1: rand&7 -> index table -> *0x20 + 0x005bb558)
            CWorldModelSlot *ms = (CWorldModelSlot *)(uintptr_t)PROJ_MODEL_DESCS
                                  + kRockModelIdx_54abd8[Crt_Rand() & 7];
            if (ms->table != 0 && ms->table[ms->index] == 0) {  // 0046ace7..f5
                if (ms->loader == 0)                            // 0046acfc JZ 0046ad16
                    Stratosphere_FatalErrorBox(kStrUnableToLoadUnit_54229c, ms->index);   // 0046ad1c
                else
                    LoadUnit_LoadOrCompileUnitModel(ms->loader, ms->index, ms->table,
                                                    ms->arg0, ms->arg1, ms->arg2, ms->arg3);
                // 0046ad0f CALL, no ADD ESP: RET 0x14 (ECX=loader, the float-arg PUSH ECX
                // at 0046ad43 is scratch overwritten by the FSTP - like 0046e8f0)
            }
            int32_t desc = ms->table != 0 ? ms->table[ms->index] : ms->single;  // 0046ad24..31
            np->gravity = 0.0f;                                 // 0046ad33 [EDI+0x17c]
            np->model = (ProjModelData *)(uintptr_t)desc;       // 0046ad3d [EDI+0xa0]
            np->vel.x = (float)((long double)FastMath_Cos((float)((long double)angle
                                 - (long double)kF_Pi * (long double)kF_Half))
                               * (long double)speed);           // 0046ad44..65
            np->vel.z = (float)((long double)FastMath_Cos(angle)
                              * (long double)speed);            // 0046ad6b..74
            static const uint32_t jitterOff[3] = { 0x154, 0x158, 0x15c };  // 0046ad8a/abe/adf2
            for (int i = 0; i < 3; i++) {
                float *v = (float *)((uint8_t *)np + jitterOff[i]);
                const int32_t r = Crt_Rand() >> 7;              // 0046ad7f SAR EAX,0x7
                *v = (float)((long double)*v
                           + ((long double)r * (long double)kF_1_512)
                           * ((long double)*v * (long double)kF_0_8));   // 0046ad90..a8
            }
        }
        angle = (float)((long double)angle + (long double)step); // 0046ae16..22
    }
}
RE_REPLACE_SIG(0x0046ac50, Fortress_SpawnRadialDebrisRing, "world", "83ec0cd905");

// 0x46b120: fastcall(uint32 type, int32 idx, uint32 x, uint32 y, uint32 z, float amount,
// uint32 matrix), RET 0x14 (c21400 0046b422). Body read IN FULL vs decomp/strat_all.asm
// 0046b120..0046b422 (773 B) THIS session. Adds the harvested amount to the per-floatstone-
// type accumulator (0x005acbbc/c04/c20); while it stays below its limit (row+8 of the
// 0x00589920 blocks) it returns - the gate is FCOMP + TEST AH,0x1 (C0), so NaN also returns.
// The b157/b1d8/b256 stores are FST (NOT FSTP): the 80-bit sum stays in ST0, so FCOMP
// compares the UNROUNDED sum; only harvest (FADD [acc] at b174/b1f5/b273) and sumv reload
// the rounded global (MOV at b19a/b21b/b299).
// Crossing the limit: harvest total += acc (0x005b1220 for type 0x10000, 0x005b1224 for
// 0x20000/0x40000), acc := 0, and the row's four limit floats are loaded INSIDE the matched
// branch only (an unknown type keeps the frame slots = stack garbage; callers never do that).
// sumv = acc-after-add. Chunk count iv2 = lo + FastMath_RandomMod(hi - lo) from the 0x0054aad8
// rows; when ratio = sumv/L[3] (kept 80-bit) is > 1.0 ordered, iv2 = __ftol(iv2 * ratio)
// (0046b2fe..0046b31a - the digest correction). f1 = fl32(1/iv2) but fA = fl32((1/iv2)80 *
// -0.1) from the UNROUNDED 1/iv2 (0046b32d..0046b33d: FDIVR, FST slot, FMUL). Per chunk:
// rem32 == 0 or NaN (C3 at 0046b34b) ends the function; size = fl32(((fA - f1) * r/512 + f1)
// * sumv) as one 80-bit chain (0046b36a..0046b38a); clamped to rem when size80 > rem; the
// bucket loop compares FCOMP + TEST AH,0x1 (C0) so NaN counts as "not >= limit" (0046b3bc);
// archetype = kChunkArchBase_54a9a8[tidx] + cnt. NOT self-testable (rand hangs the selftest
// process); asm-checked (A956e: volatile sumv/rem/f1/fA/size + UNROUNDED acc80/size80 gates
// applied; A956e's own "corrected body" still compared the rounded a at b15d/b1de/b25c - the
// FST-not-FSTP shape above is what the asm shows).
// D11 (94e038a6) typed these five slots RE_GLOBAL(int32_t) in globals.h (scriptvm.cpp copies them as
// raw dwords, menu/savegame zero them). Here they are FLOATS (FLD/FST/FADD at 0x0046b157-0x0046b2a7),
// so read and write them through a float view; through the int32 name every store converted.
#define F32(g) (*(float *)&(g))
void __attribute__((fastcall)) FloatstoneBurst(
    uint32_t type, int32_t idx, uint32_t p1, uint32_t p2, uint32_t p3, float amount, uint32_t matrix)
{
    float L[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    int32_t tidx = 0;
    volatile float sumv = amount;              // [ESP+0x44] slot: written by MOV, reloaded
                                               //   by FLD at b2ee (ratio) and FMUL at b386

    if (type == 0x10000u) {
        long double acc80 = (long double)amount + (long double)F32(g_nProjCounter_5acbbc);
        F32(g_nProjCounter_5acbbc) = (float)acc80;       // 0046b256 FST: rounded store, ST0 stays 80-bit
        if (X87_C0(acc80, (long double)kChunkLimits_589920(0, 2)))   // 0046b25c FCOMP UNROUNDED
            return;
        float a = F32(g_nProjCounter_5acbbc);            // 0046b299 MOV: reload the rounded global
        F32(g_5b1220) = (float)((long double)F32(g_5b1220) + (long double)a); // b26d/73/93
        F32(g_nProjCounter_5acbbc) = kF_Zero;            // 0046b2a7 FSTP zero
        tidx = 0;
        sumv = a;
        for (int j = 0; j < 4; j++)
            L[j] = kChunkLimits_589920(0, j);
    } else if (type == 0x20000u) {
        long double acc80 = (long double)amount + (long double)F32(g_nProjCounter_5acc04);
        F32(g_nProjCounter_5acc04) = (float)acc80;       // 0046b1d8 FST (same shape as b256)
        if (X87_C0(acc80, (long double)kChunkLimits_589920(1, 2)))   // 0046b1de FCOMP UNROUNDED
            return;
        float a = F32(g_nProjCounter_5acc04);            // 0046b21b MOV reload
        F32(g_5b1224) = (float)((long double)F32(g_5b1224) + (long double)a); // b1ef/f5/215
        F32(g_nProjCounter_5acc04) = kF_Zero;            // 0046b228 FSTP zero
        tidx = 1;
        sumv = a;
        for (int j = 0; j < 4; j++)
            L[j] = kChunkLimits_589920(1, j);
    } else if (type == 0x40000u) {
        long double acc80 = (long double)amount + (long double)F32(g_nProjCounter_5acc20);
        F32(g_nProjCounter_5acc20) = (float)acc80;       // 0046b157 FST (same shape as b256)
        if (X87_C0(acc80, (long double)kChunkLimits_589920(2, 2)))   // 0046b15d FCOMP UNROUNDED
            return;
        float a = F32(g_nProjCounter_5acc20);            // 0046b19a MOV reload
        F32(g_5b1224) = (float)((long double)F32(g_5b1224) + (long double)a); // b16e/74/194
        F32(g_nProjCounter_5acc20) = kF_Zero;            // 0046b1a7 FSTP zero
        tidx = 2;
        sumv = a;
        for (int j = 0; j < 4; j++)
            L[j] = kChunkLimits_589920(2, j);
    }

    volatile float rem = sumv;                 // [ESP+0x10] slot: FLD'd every use (b347, b3a1)
    int32_t lo = kSpreadRow_54aad8(idx)[0];   // chunk count bounds row @0x0054aad8, stride 0x1C
    int32_t hi = kSpreadRow_54aad8(idx)[1];   // (the particle float row 0x0054aae0 = row+8,
                                              //  read by 0x0046aea0: digest line 924)
    int32_t iv2 = lo + FastMath_RandomMod(hi - lo);

    long double ratio = (long double)sumv / (long double)L[3];   // 0046b2ee FDIV, kept 80-bit
    if (ratio > (long double)kF_One)                             // 0046b2fe FCOM, scale iff >1
        iv2 = x87_ftol((long double)iv2 * ratio);                // 0046b311 CALL __ftol

    long double inv87 = (long double)kF_One / (long double)iv2;  // 0046b32d FDIVR (iv2 == 0 ->
    volatile float f1 = (float)inv87;                            //   inf via FST [ESP+0x18] b333
    volatile float fA = (float)(inv87 * (long double)kF_m0_1);   // 0046b337 FMUL on the UNROUNDED
                                                 //   inv87 before FSTP [ESP+0x20] (b33d)

    if (iv2 <= 0)
        return;                                                  // 0046b341 JLE -> tail

    for (int32_t i = 0; i < iv2; ++i) {
        if (X87_C3(rem, 0.0f))                                   // 0046b34b FCOMP 0, TEST AH,0x40
            return;

        int32_t r = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
        // one 80-bit chain (0046b36a..0046b386: FILD, FSUB slots, FMUL 1/512, FMULP, FADD f1,
        // FMUL sumv), rounded once by FST [ESP+0x14] at b38a; ST0 stays 80-bit for b38e:
        long double size80 = (((long double)fA - (long double)f1)
                              * ((long double)r * (long double)kF_1_512)
                              + (long double)f1) * (long double)sumv;
        volatile float size = (float)size80;
        if (size80 > (long double)rem)  // 0046b38e FCOMP [ESP+0x10] vs UNROUNDED size80;
            size = rem;                 //   NaN (C3/C0 set) skips; slot := rem32 (b399/9d)
        rem = (float)((long double)rem - (long double)size);  // 0046b3a1/0046b3b4 fl32(rem-size)

        int32_t cnt = 0;
        for (int32_t j = 0; j < 4; ++j)
            if (!X87_C0(size, L[j]))  // 0046b3bc FCOMP + TEST AH,0x1: NaN counts as NOT >=
                ++cnt;
        cnt -= 1;
        if (cnt < 0)                  // 0046b3cc DEC EDX / JNS / XOR
            cnt = 0;

        if (g_pProjectileList_5acc28 == NULL)   // 0046b3d1..d9 JZ -> tail
            return;

        Proj_SpawnChunkEffect((CProjectile *)g_pProjectileList_5acc28,
                              kChunkArchBase_54a9a8[tidx] + cnt, p1, p2, p3, size, idx,
                              (const float *)(uintptr_t)matrix);
    }
}
#undef F32
RE_REPLACE_SIG(0x0046b120, FloatstoneBurst, "src/game/projectile.cpp", "83ec2481f9");

// 0x46aea0: thiscall(int32 tmplIdx, float x, uint32 y, float z, int32 idx, const float *mat),
// RET 0x18 (c21800 0046b10f). Body read IN FULL vs decomp/strat_all.asm 0046aea0..0046b10f
// (626 B) THIS session. Bounds row = 0x0054aae0 + idx*0x1C (digest line 924 correction: the
// AI placeholder for 0x0054aad8 (the kSpreadRow_54aad8 table) is only the lo/hi pair, read by
// 0x0046b120). Without a matrix the
// spawn point is jittered +-tb0 around (x,y,z); the effect is Proj_SpawnEffect(self,
// PROJ_ARCHETYPES + tmplIdx, &v, NULL, 0) (0046af8b); +0x1b4 := 0; animStep(+0x188) gets a
// (rand&3)/4 * old jitter; vel.y/vx/vz come from the row's 5 float bounds with (rand&0xFF)/512
// and a raw-rand bit-0x40 sign flip on X and Z (eight rand calls in this exact order:
// x-spread, z-spread, animStep, vy, vx, flip-x, vz, flip-z). With a matrix the velocity is
// rotated by its first three rows; the asm keeps every product/sum on the 80-bit FPU stack
// with ONE rounding per component (FSTP at 0046b0bd/b0d6/b0ef), so the C++ uses long double.
// Tail: self+0x17c := arch(+0x144)+0x28 raw dword. NOT self-testable (rand); asm-checked
// (A956e: volatile float two_f6/tmp + long double rotation applied this session).
typedef void(__thiscall *SpawnParticleSpreadFn)(CProjectile *, int32_t, float, uint32_t,
                                                float, int32_t, const float *);
#define SpawnParticleSpread_VA RE_FUNC(SpawnParticleSpreadFn, 0x0046aea0)

void __thiscall SpawnParticleSpread(CProjectile *self, int32_t tmplIdx, float p1, uint32_t p2,
                                    float p3, int32_t idx, const float *mat)
{
    const float *tb = (const float *)(kSpreadRow_54aad8(idx) + 2);  // 0x0054aae0 + idx*0x1C
    float f6 = tb[0], f7 = tb[1], f8 = tb[2], f9 = tb[3], f10 = tb[4];
    Vec3f v;

    if (mat != NULL) {                       // 0046aef0: raw copy of the three args
        v.x = p1;
        F32_SetBits(&v.y, p2);
        v.z = p3;
    } else {                                 // 0046af0a: random spread in x/z
        volatile float two_f6 = f6 + f6;     // 0046af0a FLD [ESP+0x40] (E+0x14 arg5), 0046af0e..10 FADD ST0,ST0 + FSTP [ESP+0x44] (E+0x18 arg6);
                                             //   FMUL [ESP+0x44] at af34/af5c reloads the float
        int32_t r1 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
        v.x = (float)(((long double)r1 * (long double)kF_1_512) * (long double)two_f6
                      + (long double)p1 - (long double)f6);   // 0046af2a..40, one FSTP
        F32_SetBits(&v.y, p2);               // 0046af26 MOV slot (raw bits)
        int32_t r2 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
        v.z = (float)(((long double)r2 * (long double)kF_1_512) * (long double)two_f6
                      + (long double)p3 - (long double)f6);   // 0046af52..68
    }

    Proj_SpawnEffect(self, PROJ_ARCHETYPES + tmplIdx, &v, NULL, 0);   // 0046af6c..8b
    *(uint32_t *)((uint8_t *)self + 0x1b4) = 0;                          // 0046af90

    int32_t r3 = (int32_t)((uint32_t)Crt_Rand() & 3u);
    float scat = self->animStep;                                         // +0x188
    self->animStep = (float)(((long double)r3 * (long double)scat) * (long double)kF_0_25
                             + (long double)scat);                       // 0046af9a..bc

    int32_t r4 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    self->vel.y = (float)(((long double)f7 - (long double)f8)
                          * ((long double)r4 * (long double)kF_1_512)
                          + (long double)f8);                            // 0046afc2..ee

    volatile float tmp = f9 - f10;           // 0046aff4 FLD [ESP+0x1c] (E-0x10) - 0046aff8 FSUB [ESP+0xc] (E-0x20), FSTP [ESP+0x40] (E+0x14 arg5) at 0046affc: ROUNDED to float32,
                                             //   reloaded by FMUL [ESP+0x40] at b018/b049
    int32_t r5 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    self->vel.x = (float)(((long double)r5 * (long double)kF_1_512) * (long double)tmp
                          + (long double)f10);                           // 0046b000..20
    if ((uint32_t)Crt_Rand() & 0x40u)                                    // 0046b022..2f FCHS
        self->vel.x = -self->vel.x;

    int32_t r7 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    self->vel.z = (float)(((long double)r7 * (long double)kF_1_512) * (long double)tmp
                          + (long double)f10);                           // 0046b031..51
    if ((uint32_t)Crt_Rand() & 0x40u)                                    // 0046b057..68 FCHS
        self->vel.z = -self->vel.z;

    if (mat != NULL) {                     // 0046b06e..f7 rotate: FXCH/FADDP traced; products
                                           //   and sums stay 80-bit, one FSTP per component
        long double x = self->vel.x, y = self->vel.y, z = self->vel.z;
        self->vel.x = (float)(((long double)mat[2] * z + (long double)mat[1] * y)
                              + (long double)mat[0] * x);   // 0046b09b/ae: (m2z+m1y)+m0x
        self->vel.y = (float)(((long double)mat[4] * x + (long double)mat[6] * z)
                              + (long double)mat[5] * y);   // 0046b0c3: (m6z+m4x)+m5y
        self->vel.z = (float)(((long double)mat[9] * y + (long double)mat[10] * z)
                              + (long double)mat[8] * x);   // 0046b0e8/ed: (m9y+m10z)+m8x
    }

    self->gravity = self->arch->gravity;   // 0046b0fa..0104: raw dword arch(+0x144)+0x28
}
RE_REPLACE_SIG(0x0046aea0, SpawnParticleSpread, "src/game/projectile.cpp", "83ec205356");

// 0x46ae40: fastcall(uint32 group, int32 count, uint32 a0, uint32 a1, uint32 a2, uint32 a3,
// uint32 a4), RET 0x14 (c21400 0046ae9c). Body read IN FULL vs decomp/strat_all.asm
// 0046ae40..0046ae9c (95 B) THIS session. Spawns `count` particles (loop skipped when
// count <= 0, 0046ae4a JLE signed); each iteration calls rand BEFORE the free-effects test
// (0046ae4e/0046ae53: CALL rand, then [0x005acbe8] == NULL ends the whole burst, not just
// the iteration), and forwards all five stack args unchanged to SpawnParticleSpread with
// archetype kDepositSparkArch_54a9b8[(rand & 3) + group * 4]. The five forwarded parameters
// are declared with the callee's exact types (float bit-for-bit, no integer<->float C
// conversion). NOT self-testable (rand); asm-checked.
void __attribute__((fastcall)) ParticleSpawnBurst(uint32_t group, int32_t count, float p1,
                                                  uint32_t p2, float p3, int32_t idx,
                                                  uint32_t mat)
{
    for (int32_t i = 0; i < count; ++i) {
        uint32_t r = (uint32_t)Crt_Rand();
        CProjectile *g = g_EffectFree;
        if (g == NULL)
            return;
        int32_t lookup = (int32_t)kDepositSparkArch_54a9b8[(r & 3u) + group * 4u];
        SpawnParticleSpread_VA(g, lookup, p1, p2, p3, idx, (const float *)(uintptr_t)mat);
    }
}
RE_REPLACE_SIG(0x0046ae40, ParticleSpawnBurst, "src/game/projectile.cpp", "535556578b");

// 0x46a1b0: thiscall(int32 archIdx, const Vec3f *muzzlePos, const Vec3f *aimPos,
// uint8_t *ent), RET 0x10 (c21000 0046a21b). Body re-read vs decomp/strat_all.asm
// 0046a1b0..0046a21b THIS session (F2 chunk 6, audit G0223 rows 2-3 CONFIRMED):
// 0046a1b9 MOV EAX,[ESP+0x18] = entry [ESP+4] = arg0 = ARCHETYPE INDEX
// (0046a1c3 LEA EDX,[EAX+EAX*4], 0046a1c7 SHL 3, 0046a1ca SUB, 0046a1ce
// LEA EAX,[EDX*4+0x5acc70] = PROJ_ARCHETYPES + arg0*0x9c);
// 0046a1bf MOV ECX,[ESP+0x1c] = arg1 = muzzle position, pushed at 0046a1c6 (and
// arg3 pushed at 0046a1b8) -> CALL 0x466d80 Proj_SpawnFromWorldEntity(self, arch,
// arg1, arg3). After that call (callee pops ent/arg1/arch) 0046a1db MOV EDX,[ESP+0x1c]
// = arg2 = AIM position, pushed at 0046a1e4 -> 0046a1e9 CALL 0x469e20
// Proj_ApplyDecoyAttraction(self, NULL, arg2, &v). The earlier rebuild had arg0 as an
// unused dummy and used arg1 as the index with arg2 passed to BOTH calls - wrong.
// Spawns via Proj_SpawnFromWorldEntity, resolves the aim via Proj_ApplyDecoyAttraction
// (self, NULL, aimPos, &v), then arch byte +0x03: type 1 = ballistic lead, type 3 = fixed vy from arch
// +0x1c, type 2 / others = no-op (digest: "type 2 does nothing"). Unlike 0x00469f80: NO
// clamp, NO beam, NO scatter, NO doubled speed - and vel.x/vel.z divide the UNROUNDED
// 80-bit dx/dz (no FST reload), while the flight time t is kept 80-bit too (only the
// FLD/FCOM and the vy ratio use the FST'd dist32, 0046a244..0046a264). NOT self-testable
// (no direct rand here, but the spawn path needs entity state; the chunk marks it NOT
// TESTABLE): asm-checked.
void __thiscall FireWorldTurretAtPos(CProjectile *self, int32_t archIdx,
                                     const Vec3f *muzzlePos, const Vec3f *aimPos,
                                     uint8_t *ent)
{
    Vec3f v;
    Proj_SpawnFromWorldEntity_VA(self, PROJ_ARCHETYPES + archIdx, muzzlePos, ent);
    Proj_ApplyDecoyAttraction_VA(self, NULL, aimPos, &v);

    ProjArchetype *arch = self->arch;
    const int8_t ty = arch->unk_03;
    if (ty == 3) {                                   // 0046a204
        self->gravity = 0.0f;                        // 0046a207 MOV [ESI+0x17c],0
        self->vel.y = arch->attract;                 // 0046a204 MOV EAX,[ECX+0x1c]; +0x158
    } else if (ty == 1) {                            // 0046a21e
        long double dx = (long double)v.x - (long double)self->pos.x;   // 80-bit, never rounded
        long double dz = (long double)v.z - (long double)self->pos.z;
        long double dist87 = x87_fsqrt(dx * dx + dz * dz);                  // FMUL reg*reg + FSQRT
        float dist32 = (float)dist87;                                   // FST [ESP+0x20]
        long double t = dist87 / (long double)arch->speed;              // FDIV [ECX+0x2c]
        if (!(t >= (long double)*(const float *)((const uint8_t *)arch + 0x30)))
            t = (long double)*(const float *)((const uint8_t *)arch + 0x30);  // FCOM/TEST AH,1
        const float scale34 = *(const float *)((const uint8_t *)arch + 0x34);
        float vy = (float)(((long double)dist32 / t) * (long double)scale34); // 0046a25a..77
        self->vel.y = vy;
        long double yd = (long double)v.y - (long double)self->pos.y;
        long double q = (yd + yd) / t;                                 // 0046a27d FDIV ST0,ST2
        self->vel.x = (float)(dx / t);                                 // 0046a295..0154
        self->vel.z = (float)(dz / t);                                 // 0046a299..015c
        self->gravity = (float)(((long double)vy + (long double)vy - q)
                                / (t - (long double)kF_One));          // 0046a27f..017c
        if (X87_C3(arch->gravity, 0.0f))                               // 0046a2b7..c5 C3
        {
            self->vel.y = 0.0f;                                        // 0046a2c7/0046a2d1
            self->gravity = 0.0f;
        }
    }                                                                // ty==2 / other: no-op
}
RE_REPLACE_SIG(0x0046a1b0, FireWorldTurretAtPos, "src/game/projectile.cpp", "8b44241083");

// ============================================================================
// I51 chunk 2 (session 268): 0x0046b430 / 0x0046b6e0 (P068c_prep, bodies read
// IN FULL vs decomp/strat_all.asm; NOT self-testable, they call CRT rand).
// ============================================================================

// 0x46b430: thiscall(int32 arch, uint32 x, uint32 yRaw, uint32 z, float size, int32 idx,
// const float *mat), RET 0x1C (c21c00 0046b6d1). Body read IN FULL vs
// decomp/strat_all.asm 0046b430..0046b6d4 (676 B) THIS session. Same bounds-row table as
// 0x0046aea0 SpawnParticleSpread: tb = 0x0054aae0 + idx*0x1C (kSpreadRow_54aad8(idx)+2),
// loaded even on the matrix path (0046b44c..); without a matrix the spawn point gets a
// +-tb0 jitter around (x,yRaw,z) (v.y raw bits, 0046b4ae MOV slot). Proj_SpawnEffect
// (self, PROJ_ARCHETYPES + arch, &v, NULL, 0) at 0046b4fc..8b, then self+0x1b4 := size
// raw (0046b524 MOV EAX,[ESP+0x40]). Eight rand calls in the same order and shapes as
// 0x0046aea0 (x-jitter, z-jitter, animStep(rand&3)/4 jitter 0046b536..4c, vel.y from
// tb1-tb2 0046b566..7e, vel.x from the ROUNDED tb3-tb4 (FSTP 0046b58c) 0046b59e..b0,
// sign flip on rand bit 0x40 0046b5b7, vel.z 0046b5cf..e1, flip 0046b5ec).
// The matrix path (0046b5fe..b6b9) is NOT the 0x46aea0 rotation: it first PRE-SCALES
// vel (vy := vy+vy FADD ST0,ST0, vx := vx*kF_0_33, vz := vz*kF_0_33, kF_0_33 =
// 0.33f @0x0053c4bc per Ghidra read_memory 0x0053c4bc THIS session; the three are stored
// 0046b634/3c/40, C32 also kept at [ESP+0x44]), then rotates with MIXED widths: m0/m1/m2
// multiply the 80-bit A, m8/m9/m10 multiply the ROUNDED C32, m4/m5/m6 the exact doubled
// B (B32 == B80, doubling a float is exact). x87-stack trace of 0046b606..b9 reproduced
// term by term (the d9ca FXCH ST2 at 0046b683 confirmed against the raw bytes and
// strat_all.asm line 138564; the fnctx/objdump dump text of that byte was misleading).
// Tail: self+0x17c := raw dword arch(+0x144)+0x28 (0046b6bc..c6) = gravity.
void __thiscall Proj_SpawnChunkEffect(CProjectile *self, int32_t arch, uint32_t xraw,
                                      uint32_t yraw, uint32_t zraw, float size,
                                      int32_t idx, const float *mat)
{
    const float *tb = (const float *)(kSpreadRow_54aad8(idx) + 2);  // 0x0054aae0 + idx*0x1C
    float t0 = tb[0], t1 = tb[1], t2 = tb[2], t3 = tb[3], t4 = tb[4];
    // The x/z parameter slots are FLOAT bit patterns (FADD dwords at 0046b4c8/0046b4f0
    // and 0046b4cc/0046b4f4 read them as coords); the prototype keeps the chunk-1
    // call-site types (uint32_t slots), so reinterpret the bits, never convert.
    float xf, zf;
    F32_SetBits(&xf, xraw);
    F32_SetBits(&zf, zraw);
    Vec3f v;

    if (mat != NULL) {                       // 0046b480: raw copy of the three slots
        F32_SetBits(&v.x, xraw);
        F32_SetBits(&v.y, yraw);
        F32_SetBits(&v.z, zraw);
    } else {                                 // 0046b49a: random spread in x/z
        volatile float two_t0 = t0 + t0;     // 0046b49e..a0 FADD ST0,ST0 + FSTP [ESP+0x48];
                                             //   FMUL [ESP+0x48] at b4c4/b4ec reloads the float
        int32_t r1 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
        v.x = (float)(((long double)r1 * (long double)kF_1_512) * (long double)two_t0
                      + (long double)xf - (long double)t0);   // 0046b4ba..d0, one FSTP
        F32_SetBits(&v.y, yraw);             // 0046b4ae MOV slot (raw bits)
        int32_t r2 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
        v.z = (float)(((long double)r2 * (long double)kF_1_512) * (long double)two_t0
                      + (long double)zf - (long double)t0);   // 0046b4e2..f8
    }

    Proj_SpawnEffect(self, PROJ_ARCHETYPES + arch, &v, NULL, 0);        // 0046b4fc..8b
    *(float *)((uint8_t *)self + 0x1b4) = size;                         // 0046b524 raw slot

    int32_t r3 = (int32_t)((uint32_t)Crt_Rand() & 3u);
    self->animStep = (float)(((long double)r3 * (long double)self->animStep)
                             * (long double)kF_0_25 + (long double)self->animStep); // 0046b536..4c

    int32_t r4 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    self->vel.y = (float)(((long double)t1 - (long double)t2)
                          * ((long double)r4 * (long double)kF_1_512)
                          + (long double)t2);                           // 0046b566..7e FMULP
    volatile float tmp = (float)((long double)t3 - (long double)t4);
                                             // 0046b584 FLD [ESP+0x1c] (E-0x10) - 0046b588 FSUB [ESP+0xc] (E-0x20), FSTP [ESP+0x44] (E+0x18 arg6) at 0046b58c: ROUNDED float32,
                                             //   reloaded by FMUL [ESP+0x44] at b5a8/b5d9
    int32_t r5 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    self->vel.x = (float)(((long double)r5 * (long double)kF_1_512) * (long double)tmp
                          + (long double)t4);                           // 0046b59e..b0
    if ((uint32_t)Crt_Rand() & 0x40u)                                   // 0046b5b2..bf FCHS
        self->vel.x = -self->vel.x;

    int32_t r7 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    self->vel.z = (float)(((long double)r7 * (long double)kF_1_512) * (long double)tmp
                          + (long double)t4);                           // 0046b5cf..e1
    if ((uint32_t)Crt_Rand() & 0x40u)                                   // 0046b5e7..f8 FCHS
        self->vel.z = -self->vel.z;

    if (mat != NULL) {                     // 0046b606..b9 (see block comment)
        long double B87 = (long double)self->vel.y + (long double)self->vel.y;
        long double A87 = (long double)self->vel.x * (long double)kF_0_33;
        volatile float c32 = (float)((long double)self->vel.z
                                     * (long double)kF_0_33);  // 0046b62e FST [ESP+0x44] slot
        long double C32 = (long double)c32;  //   (not FSTP: B87/A87 stay unrounded on ST)
        self->vel.x = (float)((mat[0] * A87 + mat[8] * C32) + mat[4] * B87);
        self->vel.y = (float)((mat[1] * A87 + mat[9] * C32) + mat[5] * B87);
        self->vel.z = (float)(mat[6] * B87 + (mat[2] * A87 + mat[10] * C32));
    }

    self->gravity = self->arch->gravity;   // 0046b6bc..c6: raw dword [arch(+0x144)+0x28]
}
RE_REPLACE_SIG(0x0046b430, Proj_SpawnChunkEffect, "src/game/projectile.cpp", "83ec205356");

// 0x402ab0: thiscall(void *netProxy, uint32 a0, uint32 a1, const Vec3f *pos), RET 4
// (no ADD ESP after the 0046b7ac site; CNetEntityProxy method, slot name per M068 reply).
// NOT rebuilt; called from SpawnHexSurfaceEffect's network branch below.
typedef void(__thiscall *SendUnsequencedEffect28Fn)(void *, uint32_t, uint32_t, const Vec3f *);
#define CNetEntityProxy_SendUnsequencedEffect_28 RE_FUNC(SendUnsequencedEffect28Fn, 0x00402ab0)

// 0x46b6e0: thiscall(int32 archIdx, float x, float y, float z), RET 0x10 (c21000 both
// exits 0046b797/0046b7b5). Body read IN FULL vs decomp/strat_all.asm 0046b6e0..0046b7b8
// (216 B) THIS session. Hex-surface effect slightly above (x,y,z): c1 = fl32(kF_2_51*kF_Half)
// via FST (b6f2, keeps the 80-bit) and c2 = fl32(80bit-double of that product) at 0046b6e3..f8
// (the 2.51 hex column spacing; both values exact, A956e volatile/long double shape applied), v.x/v.z get a
// (rand&0xFF)/512 * c2 jitter minus c1 (0046b70a..32 / 0046b74a..62; the FXCH pair at
// 0046b718/724 FSTPs y+0.1 to [ESP+0x14] FIRST, the scatter lands in v.x), v.y = y -
// kF_m0_1b (0x0053c4c0 = -0.1f, a second copy of -0.1: y + 0.1, NO rand, digest 931).
// Path picked by fortress+0x4700 (isActive): != 0 -> Proj_SpawnEffect(fort+0xe4,
// PROJ_ARCHETYPES + archIdx, &v, self, 0) (0046b768..8e; pos is fortress-LOCAL there;
// NULL +0xe4 skips, JZ 0046b770); == 0 -> CNetEntityProxy_SendUnsequencedEffect_28 on
// fort+0x4728 (netProxy) with (0, archIdx, &v) (0046b79a..ac).
void __thiscall SpawnHexSurfaceEffect(CFortress *self, int32_t archIdx, float x, float y, float z)
{
    long double c180 = (long double)kF_2_51 * (long double)kF_Half;  // 0046b6e3/0046b6e9 FLD/FMUL
    volatile float c1 = (float)c180;                                // 0046b6f2 FST [ESP+0x4] (FST,
                                                                    //   ST0 stays 80-bit)
    volatile float c2 = (float)(c180 + c180);                       // 0046b6f6/0046b6f8 FADD
                                                 //   ST0,ST0 on the UNROUNDED 80-bit + FSTP;
                                                 //   values exact (*0.5, *2: mantissa unchanged)
    Vec3f v;
    int32_t r1 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    v.x = (float)(((long double)r1 * (long double)kF_1_512) * (long double)c2
                  + (long double)x - (long double)c1);             // 0046b70a..32
    v.y = (float)((long double)y - (long double)kF_m0_1b);         // 0046b70e..12 y-(-0.1), FSTP
                                                 //   [ESP+0x14] b726 rounds once (80-bit chain)
    int32_t r2 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    v.z = (float)(((long double)r2 * (long double)kF_1_512) * (long double)c2
                  + (long double)z - (long double)c1);             // 0046b74a..62

    if (self->isActive != 0) {                        // 0046b740/0046b74e TEST
        void *e4 = *(void **)((const uint8_t *)self + 0xe4);       // 0046b768
        if (e4 != NULL)
            Proj_SpawnEffect((CProjectile *)e4, PROJ_ARCHETYPES + archIdx, &v, self, 0);
    } else {
        CNetEntityProxy_SendUnsequencedEffect_28(self->netProxy, 0,
                                                 (uint32_t)archIdx, &v);   // 0046b79a..ac
    }
}
RE_REPLACE_SIG(0x0046b6e0, SpawnHexSurfaceEffect, "src/game/projectile.cpp", "83ec18d905");

// 0x46b7c0: fastcall(int32 idx ECX, uint32 EDX UNUSED, float x, float y, float z,
// uint32 p4, uint32 p5), RET 0x14 (c21400 0046b8df). Body read IN FULL vs
// decomp/strat_all.asm 0046b7c0..0046b8e2 (290 B) THIS session. World-space effect off
// the free-effects head g_EffectFree (0x005acbe8, ECX=EDI at 0046b89c); NULL head
// skips EVERYTHING (0046b7da FSTP then JZ 0046b8d9 - the c1 FLD/FMUL/FSTP prologue runs
// regardless). c1 = kF_2_51 * kF_Half (1.255) and two = c1+c1 at 0046b7c3/7e6; all three
// coords get a (rand&0xFF)/512 * two jitter minus c1 (x [0x18], y [0x1c], z [0x20], three
// rand calls in x,y,z order at 0046b7f0/0046b818/0046b840). The y clamp (0046b852 FLD
// [0x1c] FCOMP kF_One, FNSTSW/TEST AH,0x41 JZ 0046b881) follows x87.h: AH&0x41 =
// "yv <= 1.0 or unordered" -> yv := 1.0f, i.e. clamp unless strictly above 1.0 (NaN
// clamps; the comparison uses the ROUNDED stored y, FSTP 0046b83c comes first). Spawn:
// Proj_SpawnEffect(g_EffectFree, PROJ_ARCHETYPES + idx, &v, NULL, 0) (0046b881..9e).
// ONLY when MOVSX byte [arch+0x03] == 2 (0046b8a3/aa JNZ): vel.y := arch->attract
// (arch+0x1c, 0046b8af), vel.x := p4 and vel.z := p5 RAW bits (0046b8b5/b9), gravity
// (+0x17c) := 0 (digest 926 correction: no velocity otherwise).
void __attribute__((fastcall)) SpawnWorldSpaceWithVel(int32_t idx, uint32_t unusedEdx,
                                                      float x, float y, float z,
                                                      uint32_t p4, uint32_t p5)
{
    (void)unusedEdx;
    CProjectile *g = g_EffectFree;                 // 0046b7d2 MOV EDI,[0x005acbe8]

    // A956f/A756f (asm THIS session): FLD [0x0053c418=2.51f]/FMUL [0x0053c420=0.5f] stay
    // 80-bit; ONE 32-bit store FSTP [ESP+0xc] 0046b7da, reloaded per use (FLD 0046b7e6,
    // FSUB [0xc] 0046b810/838/86f) -> volatile float forces the 24-bit round at the store.
    volatile float c1 = (float)((long double)kF_2_51 * (long double)kF_Half);   // 0046b7c3..da
    if (g == NULL)                                  // 0046b7de/da JZ tail
        return;
    // 0046b7e6 FLD [ESP+0xc] (slot E-0x18), 0046b7ea FADD ST0,ST0, 0046b7ec FSTP [ESP+0x10]; the slot is
    // reloaded by FMUL [0x10] at 0046b808/830/864 -> volatile float (A956f, second OK).
    volatile float two = (float)((long double)c1 + (long double)c1);            // 0046b7e6..ec
    Vec3f v;
    int32_t r1 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    v.x = (float)(((long double)r1 * (long double)kF_1_512) * (long double)two
                  + (long double)x - (long double)c1);             // 0046b7fe..814
    int32_t r2 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    v.y = (float)(((long double)r2 * (long double)kF_1_512) * (long double)two
                  + (long double)y - (long double)c1);             // 0046b826..3c
    if (x87_c0c3((ld)v.y, (ld)kF_One))              // 0046b852..77: y <= 1 or NaN
        v.y = kF_One;                               // 0046b879 MOV 0x3f800000
    int32_t r3 = (int32_t)((uint32_t)Crt_Rand() & 0xffu);
    v.z = (float)(((long double)r3 * (long double)kF_1_512) * (long double)two
                  + (long double)z - (long double)c1);             // 0046b84e..73

    const ProjArchetype *t = PROJ_ARCHETYPES + idx;
    Proj_SpawnEffect(g, (ProjArchetype *)t, &v, NULL, 0);          // 0046b881..9e

    if ((int8_t)t->unk_03 == 2) {                   // 0046b8a3 MOVSX, 0046b8aa SUB 2
        g->vel.y = t->attract;                      // 0046b8af/bd arch+0x1c raw
        F32_SetBits(&g->vel.x, p4);                 // 0046b8c3 raw slot [0x34]
        F32_SetBits(&g->vel.z, p5);                 // 0046b8c9 raw slot [0x38]
        g->gravity = 0.0f;                          // 0046b8cf MOV [EDI+0x17c],0
    }
}
RE_REPLACE_SIG(0x0046b7c0, SpawnWorldSpaceWithVel, "src/game/projectile.cpp", "83ec18d905");

// 0x46c840: thiscall(), RET 0 (no stack args, no cleanup at the 0046c80b site). REBUILT at
// the end of this file (I51 chunk 4, session 270); declared at the top of this file.

// Impact-phase globals (this session's asm: TriggerImpactEffects 0046c59f/5f2/66d/74c/79e;
// 0x00574cb8 is the "impact phase" per digest 2097 - the repo slot name is
// g_EffectResult_574cb8, globals.h:708). 0x00574ca8 holds the last-hit fortress
// (RE_NOTES:8759 named it g_pLastHitFortress), 0x00574cac an object whose +0x54c is a
// weapon def (the type CFortressComponent is a hypothesis - digest 945 (2) "type names of
// the 0x574cac object are guesses; offsets are exact").
#define g_pLastHitFortress_574ca8 RE_GLOBAL(CFortress *, 0x00574ca8u)
#define g_ImpactDefObject_574cac  RE_GLOBAL(CFortressComponent *, 0x00574cacu)
// Phase(+1) impact-effect mask table (0046c5fd dword index; contents not read yet).
#define kImpactMasks_54a9e8 ((const uint32_t *)(uintptr_t)0x0054a9e8u)

// 0x46c590: thiscall(uint32 kindArg), RET 4 (c20400 0046c82d; single caller 0046c566 in
// CollisionUpdate 0x46b8f0). Body read IN FULL vs decomp/strat_all.asm
// 0046c590..0046c830 (672 B) THIS session; jump table 0046c830..83c = cases kind-1 in
// 0..3 reading MOVSX arch bytes +0x60..+0x63.
// kind: arch(+0x144)->flags(+0x04) & 0x800000 && phase == 1 -> 2; else flags &
// 0x1000000 && phase == 1 && ((byte[def(+0x54c) of [0x00574cac]]+0x3e) & 7) == 3 -> 2;
// else kindArg (0046c5ac..e6: EDX is preloaded with 2 before the AND/CMP, overwritten on
// the 0046c5e6 fallthrough).
// mask = kImpactMasks_54a9e8[phase + (g_pLastHitFortress_574ca8 == self->ownerFort)];
// gate self->collisionFlags & mask (0046c5ea..0c -> JZ tail).
// flags & 0x400: iv7 is DROPPED unless x87 C0 of FILD(FastMath_RandomMod(100)) vs
// float[arch+0x78] is set (0046c655..63 TEST AH,0x1 JNZ keeps; x87.h: C0 = "a < b OR
// unordered" - a NaN at arch+0x78 KEEPS iv7, where the prep's C '<' would drop it).
// World->fortress-local V (only when fort+0xe4 != NULL, which also gates the net branch,
// JZ 0046c79e): C = FastMath_Cos(heading) FSTP [0x28], S = FastMath_Cos((float)(h80 -
// pi80*0.5)) FSTP [0x10] (FSUBP chain 0046c69b..a3, one rounding; same shape as
// explore.cpp:228-236 and Fort_LocalToWorld above); dx/dz stay 80-bit (never FST'd),
// V.x = (float)(dx*C32 - dz*S32) (FSUBP ST3 0046c6ef), V.z = (float)(dz*C32 + dx*S32)
// (FADDP 0046c717), V.y = (float)(pos.y80 - posY) (0046c71d..23).
// iv7 == 0x41 && phase == 1 -> iv7 = 0x4e (0046c73e..47); iv7 == 0x48 -> V.y -= kF_7
// (7.0f @0x0053c4c4) (0046c729..3c).
// fort->isActive (+0x4700) != 0: Proj_SpawnEffect(fort+0xe4, PROJ_ARCHETYPES + iv7, &V,
// fort, 0) (0046c75b..75 - &V is the .x slot). == 0: CNetEntityProxy_SendUnsequenced
// _Effect_28(fort->netProxy, self->netId(+0x218), iv7, &V) then self+0x1c0 := 1
// (0046c77c..94; the same RET-4 callee as 0x46b6e0, whose first arg is 0 = no netId).
// Particles iff (iv7 == 0x41 ? 1 : 0) == phase (0046c79e..ae signed CMP): exactly 4
// iterations (INC/CMP 4 JL 0046c7c2), CALL rand BEFORE the g_EffectFree NULL test
// (NULL breaks the whole burst, 0046c7d2), then SpawnParticleSpread(g_EffectFree,
// kDepositSparkArch_54a9b8[rand & 3], pos.x, pos.y raw, pos.z raw, 0, NULL) - the raw
// SUB ESP,0xc dword block at 0046c7d8 lands on the callee's (float, uint32, float) slots.
// Tail: arch byte +0x74 (payload) != 0 -> ExecuteSpecialPayload(self); then
// self->collisionFlags & 0x4000000 -> self+0x1c0 := 1.
void __thiscall TriggerImpactEffects(CProjectile *self, uint32_t kindArg)
{
    const ProjArchetype *t = self->arch;                       // 0046c598
    const uint32_t fl = t->flags;                              // 0046c5a9 [ECX+0x04]
    const int32_t phase = g_EffectResult_574cb8;               // 0046c59f

    uint32_t kind;
    if ((fl & 0x800000u) != 0 && phase == 1) {                 // 0046c5ac..be
        kind = 2;
    } else if ((fl & 0x1000000u) != 0 && phase == 1) {         // 0046c5c0..e4
        const uint8_t *def = (const uint8_t *)g_ImpactDefObject_574cac->def;  // 0046c5cd/5d2
        if ((def[0x3e] & 7) == 3)
            kind = 2;                                          // 0046c5db preloaded
        else
            kind = kindArg;                                    // 0046c5e6
    } else {
        kind = kindArg;                                        // 0046c5e6
    }

    uint32_t mi = (uint32_t)phase;                             // 0046c5f0 MOV EAX,EDI
    if (g_pLastHitFortress_574ca8 == self->ownerFort)          // 0046c5f2..fc
        mi += 1u;
    const uint32_t mask = kImpactMasks_54a9e8[mi];             // 0046c5fd
    if ((self->collisionFlags & mask) != 0) {                  // 0046c604..0c JZ tail
    int32_t iv7 = 0;                                           // 0046c615 XOR EDI
    uint32_t sw = kind - 1u;                                   // 0046c612 LEA / 0046c617 JA
    if (sw <= 3u)
        iv7 = (int32_t)(int8_t)((const uint8_t *)t)[0x60 + sw]; // MOVSX arch+0x60..63

    if ((fl & 0x400u) != 0) {                                  // 0046c639..3f
        int32_t rr = FastMath_RandomMod(100u);                 // 0046c641..46 ECX=100
        const float f78 = *(const float *)((const uint8_t *)t + 0x78);
        if (!x87_c0((ld)rr, (ld)f78))                          // 0046c659..61 AH&0x1:
            iv7 = 0;                    // keep iff rr < f78 or unordered (NaN keeps)
    }
    if (iv7 != 0) {                                            // 0046c665..67 JZ tail
        CFortress *F = g_pLastHitFortress_574ca8;              // 0046c66d
        void *e4 = *(void **)((const uint8_t *)F + 0xe4);      // 0046c673
        if (e4 != NULL) {                                      // 0046c679..7b JZ particles
            // A956g/A756g (asm re-walked THIS session): C is FSTP'd to [ESP+0x28] (slot E+0x4,
            // arg1) 0046c6a7 [ESP+0x28] BEFORE the second FastMath_Cos runs, S to [ESP+0x10] at 0046c6d0;
            // the rotation consumes both as FMUL mem32 reloads (0046c6d7/dd, 0046c70d/13)
            // -> volatile float forces the real 24-bit store (FastMath_Cos returns exact
            // floats per A656a, so this is faithfulness of shape).
            volatile float C = FastMath_Cos(F->heading);       // 0046c683..a7 FSTP [0x28]
            volatile float S = FastMath_Cos(
                (float)((ld)F->heading - (ld)kF_Pi * (ld)kF_Half)); // 0046c695..d0 [0x10]
            const ld c80 = (ld)C, s80 = (ld)S;                 // one slot reload each
            const ld dx = (ld)self->pos.x - (ld)F->posX;       // 0046c6ba..c0 (80-bit)
            const ld dz = (ld)self->pos.z - (ld)F->posZ;       // 0046c6b4..c8 (80-bit)
            Vec3f V;
            V.x = (float)(dx * c80 - dz * s80);                // 0046c6d4..f9 FSUBP ST3
            V.z = (float)(dz * c80 + dx * s80);                // 0046c6fd..19 FADDP
            *(volatile float *)&V.y =                          // 0046c71d..23 FSTP [0x1c]
                (float)((ld)self->pos.y - (ld)F->posY);

            if (iv7 == 0x41) {                                 // 0046c6d4/0046c727 JZ
                if (g_EffectResult_574cb8 == 1)
                    iv7 = 0x4e;                                // 0046c747
            } else if (iv7 == 0x48) {                          // 0046c729..2c
                *(volatile float *)&V.y =                      // 0046c72e FLD [0x1c],
                    (float)((ld)*(volatile float *)&V.y - (ld)kF_7); // FSUB [0x0053c4c4],
            }                                                  // 0046c738 FSTP [0x1c]

            if (F->isActive != 0) {                            // 0046c751..59
                Proj_SpawnEffect((CProjectile *)e4, PROJ_ARCHETYPES + iv7, &V, F, 0);
            } else {
                CNetEntityProxy_SendUnsequencedEffect_28(F->netProxy,
                        (uint32_t)self->netId, (uint32_t)iv7, &V);   // 0046c77c..8f
                *(uint32_t *)((uint8_t *)self + 0x1c0) = 1;          // 0046c794
            }
        }

        if ((int32_t)(iv7 == 0x41 ? 1 : 0) == g_EffectResult_574cb8) {  // 0046c79e..ae
            for (int32_t i = 0; i < 4; ++i) {
                uint32_t r = (uint32_t)Crt_Rand();             // 0046c7c2 BEFORE the test
                CProjectile *g = g_EffectFree;                 // 0046c7c7
                if (g == NULL)
                    break;                                     // 0046c7d2 JZ tail
                int32_t tmplIdx = (int32_t)kDepositSparkArch_54a9b8[r & 3u]; // 0046c7db
                SpawnParticleSpread(g, tmplIdx, self->pos.x, f2u(self->pos.y),
                                    self->pos.z, 0, NULL);     // 0046c7e2..f2 (raw bits)
            }
        }
    }
    }

    if (t->payload != 0)                                       // 0046c7fc..807
        ExecuteSpecialPayload(self);                           // 0046c80b
    if (self->collisionFlags & 0x4000000u)                     // 0046c810
        *(uint32_t *)((uint8_t *)self + 0x1c0) = 1;            // 0046c81c
}
RE_REPLACE_SIG(0x0046c590, TriggerImpactEffects, "src/game/projectile.cpp", "83ec14538b");

// ------------------------------------------------------------------ 0x0046b8f0

// Spatial grid tables A..D at 0x005b7510 / 0x005b7520 / 0x005b74d0 / 0x005b74b8: a header
// {cells*, count} plus 12-byte cells {key, count, objs**} sorted by signed key and binary
// searched (asm 0046bd8f..0046be11 and its four clones). Table A (0x005b7510) is the same
// global camera.cpp/explore_render.cpp call g_TerrainGrid, with the identical layout
// (TerrainGridHdr/TerrainCell, explore_render.cpp:115-125); re-declared here with void*
// object pointers - D-task to unify the two views (RE_NOTES session 269).
struct CollGridCell {
    int32_t key;      // +0x00 packed grid key (from FK_PackPoint 0x004e0150)
    int32_t count;    // +0x04
    void  **objs;     // +0x08
};
static_assert(sizeof(CollGridCell) == 0x0c, "CollGridCell");
struct CollGridHdr {
    CollGridCell *cells;  // +0x00
    int32_t       count;  // +0x04
};
static_assert(sizeof(CollGridHdr) == 0x08, "CollGridHdr");

#define g_TerrainGrid             RE_GLOBAL(CollGridHdr *, 0x005b7510u) // grid A (camera.cpp:995 / explore_render.cpp:70 same VA)
#define g_CollisionGridB_5b7520   RE_GLOBAL(CollGridHdr *, 0x005b7520u)
#define g_CollisionGridC_5b74d0   RE_GLOBAL(CollGridHdr *, 0x005b74d0u) // obj+0x34 -> world floatstone (0x00464680)
#define g_CollisionGridD_5b74b8   RE_GLOBAL(CollGridHdr *, 0x005b74b8u) // hits damaged via 0x00493250

// 0x00558ef8 = 1<<kind (bytes read with Ghidra read_memory THIS session: 01 02 04 08 ...).
// Same table as g_pDirMask_558ef8 (camera.cpp:666) / g_adwBitMask_558ef8 (scriptvm.cpp:752) -
// three TU-local names for one VA, D-task reconciliation candidate.
#define kFortKindBit_558ef8    ((const uint32_t *)(uintptr_t)0x00558ef8u)
// 9x9 (esi + edx*9) fort-crossing state table; first 16 dwords read this session (0/1
// pattern). esi/edx encode which sides of the fort box current/previous position are on.
#define kFortStateTab_558ba8   ((const uint32_t *)(uintptr_t)0x00558ba8u)
// 0x00589a8c: the float right after g_DefaultWeatherCamY_589a84 (water/threshold pair,
// compared as Y bounds in the fort mode select below). Semantics not established.
#define g_WaterY2_589a8c       RE_GLOBAL(const float, 0x00589a8cu)

// The four fortress hull checks (M068b packet / P069a + P069f preps: same names). All
// __thiscall(CProjectile*, uint32_t fortBits), RET 4 (PUSH bits at 0046bb92/82/92/9c/bb6,
// no ADD ESP). All four are REBUILT in this file (I52 chunk 1 + I81 session 403) - the
// forward declarations at the top make the calls below reach the rebuilt code, so the old
// FortHullCheckFn RE_FUNC macros are gone (NarrowTop's dropped with its integration).
// Proj_CheckFortressHullPolygonCollision (0x0046d960) is REBUILT in this file (I52 chunk 4);
// its RE_FUNC macro was dropped so the call site 0046bcb6 (case 3) reaches the C version.
// FK_PackPoint (0x004e0150, RE_REPLACE'd in fastkey.cpp; scenevis.cpp calls the same VA
// FK_PackPoint): stdcall(x, z) RET 8, packed key (st_fastkey.cpp:24).
#define FK_PackPoint RE_FUNC(int32_t (__attribute__((stdcall)) *)(float, float), 0x004e0150)
// 0x00493250: thiscall(cell obj, hit pos, damage dword from proj+0x1bc), RET 8
// (0046c292/93 PUSH, no ADD ESP). "FwdDamage" per P068e prep; the AI index calls it
// CCollisionObject::ForwardDamageToWorldEntity - undecided, M079 chunk will reconcile.
#define FwdDamage           RE_FUNC(void(__attribute__((thiscall)) *)(void *obj, const float *hit, float damage), 0x00493250)
// 0x0051b0a0: thiscall(stats, slot, amount), RET 8 (0046c2cb/cc PUSH, no ADD ESP); the
// name is fixed by P108i/M081/M082 preps. StatsAddShotsFn (projectile.h:113) is the
// matching 2-int thiscall shape of its sibling 0x0051b060 AddShotsFired.
#define CGameStatsScreen_AddShotsHit  RE_FUNC(StatsAddShotsFn, 0x0051b0a0)
// 0x00464680: RE_REPLACE'd in entities.cpp; call through the original VA (repo convention,
// projectile.h:175). thiscall(obj, proj, hit), RET 8.
#define Floatstone_OnHit    RE_FUNC(void(__attribute__((thiscall)) *)(void *world34, CProjectile *proj, const float *hit), 0x00464680)

// Grid cell virtual calls (CALL [EDX+0x10] / CALL [EAX+0xc], args pushed, RET by the
// callee): slot +0x10 = test against the projectile itself (1 stack arg, RET 4), slot
// +0x0c = segment test (from, to, out hit; RET 0xc). Type names are hypotheses; offsets
// are asm-exact.
typedef uint32_t(__attribute__((thiscall)) *CollObjProjTestFn)(void *obj, CProjectile *proj);
typedef uint32_t(__attribute__((thiscall)) *CollObjSegmentHitFn)(void *obj, const float *from, const float *to, float *outHit);

// 0046bdb2..0046bddb (and its four clones): binary search over the 12-byte cell array,
// signed keys, (lo+hi) SAR'd; returns the cell or NULL.
static CollGridCell *Grid_FindCell(CollGridHdr *grid, int32_t key)
{
    CollGridCell *cells = grid ? grid->cells : NULL;
    int32_t lo = 0;
    int32_t hi = (grid ? grid->count : 0) - 1;
    if (hi >= 0) {
        do {
            int32_t mid = (lo + hi) >> 1;
            int32_t k = cells[mid].key;
            if (k == key)
                return &cells[mid];
            if (k >= key) hi = mid - 1;   // 0046bdbf JZ / 7d05 JGE
            else          lo  = mid + 1;
        } while (hi >= lo);
    }
    return NULL;
}

// The impact-common block, inlined at all five hit sites (0046bf69, 0046c0ac, 0046c211,
// 0046c3a0, 0046c4b7): phase write, mask-gated expire-archetype spawn off g_EffectFree,
// payload call, 0x04000000 -> pendingDestroy. The spawned archetype is
// PROJ_ARCHETYPES + MOVSX(arch->expireEffect) (0046bf9a..aa: LEA *5, SHL 3, SUB -> *0x9c),
// pos = the &self->pos slot [ESP+0x20] (E-0x24) stored at 0046bd6a.
static void Proj_ImpactHitCommon(CProjectile *self, int32_t phase, uint32_t mask)
{
    g_EffectResult_574cb8 = phase;                            // 0046bf6f
    if (self->collisionFlags & mask) {                        // 0046bf7f
        int8_t exp = self->arch->expireEffect;                // 0046bf89 byte +0x60
        if (exp != 0 && g_EffectFree != NULL)                 // 0046bf8e / bf98
            Proj_SpawnEffect(g_EffectFree, PROJ_ARCHETYPES + (int32_t)exp,
                             &self->pos, NULL, 0);            // 0046bfb1 CALL 0x466e50
    }
    if (self->arch->payload != 0)                             // 0046bfc0 byte +0x74
        ExecuteSpecialPayload(self);                          // 0046bfc6 CALL 0x46c840
    if (self->collisionFlags & 0x4000000u)                    // 0046bfcb
        self->pendingDestroy = 1;                             // 0046bfd7 +0x1c0
}

// 0x46b8f0: thiscall(CProjectile *self), plain RET (0046c572; frame 0x2c + 4 pushes).
// Body read IN FULL vs decomp/strat_all.asm 0046b8f0..0046c579 (3210 B) THIS session;
// 12 direct callees from fnctx match the 12 call sites exactly. Master per-frame
// collision pass: (1) flag 0x1000 fortress sweep - timer +0x1f8/+0x1fc, every 16th call
// (+0x180 counter) rebuilds a "which fort boxes contain me" bitfield +0x184 from the list
// at 0x00574c80 (box radius +0x1c1c), then for each candidate fort (radius +0x1c20) the
// pair of 4-sided containment codes for current and previous (fortCheckPos +0x1ec)
// position indexes kFortStateTab_558ba8[esi + edx*9]; passing cells OR their kind bit
// (kFortKindBit_558ef8[fort+0x24]) into sel and track max node+0x298; sel != 0 calls the
// dome-shield check first, and on miss a 6-comparison code (vs g_DefaultWeatherCamY_589a84
// and g_WaterY2_589a8c) indexes a mode table - in THIS exe's image the 16 entries at
// 0x0054aa18 hold mask-shaped dwords (0x01000000/0x02000000/0x03000000/0x04000000, read
// with Ghidra read_memory this session) so "val-1 <= 3" never holds and the hex-grid/
// NarrowTop/hull calls are NOT selected (reproduced by reading the table at runtime);
// (2) flag 0x4000 grid/ground sweep - timer +0x1e0/+0x1e4, key = FK_PackPoint(pos.x,
// pos.z), binary search in four grids. arch->flags & 0xf0000 templates: vtable slot +0x10
// tests in grids A and B (break on non-zero). Otherwise: segment tests (vtable slot +0x0c)
// of prev(terrCheckPos +0x1d4)->pos against grids A (hit: phase 7, mask
// kImpactMasks_54a9e8[7]), C (+ obj+0x34 world floatstone 0x00464680, phase 7), D
// (phase 9, mask [9], FwdDamage + stats AddShotsHit when slot byte +0x10c has no 0x10),
// B (phase 7); when none hit and pos.y <= 0 (or NaN): ground-plane crossing
// t = prevY / (prevY - posY) (FDIVR 0046c46f), pos := (lerpX, 0, lerpZ), phase 8, mask
// [8]. Each hit runs Proj_ImpactHitCommon. Fort hits (r != 0) trigger
// TriggerImpactEffects(self, r) and return; the second r test at 0046c55b/5f is dead
// (r != 0 always exits at 0046bcf7) but kept. Self-tested (session 524,
// RE_SELFTEST(0x0046b8f0)): the sweep runs with the fortress list and all four grids
// NULL, so the grid-object/vtable arms and the r != 0 chain are pinned off; the timer
// gates (Ms != 0 so the DIV never traps), both pos-copy tails, FK_PackPoint, the empty
// Grid_FindCell headers and the ground-clip + Proj_ImpactHitCommon(8) arm all execute.
void __attribute__((thiscall)) CollisionUpdate(CProjectile *self)
{
    if (self->isLocal == 0)                     // 0046b8fb [EBX+0x214]; JZ 0046c56b
        return;
    g_EffectResult_574cb8 = 0;                  // 0046b90d
    if ((self->collisionFlags & 1u) == 0)       // 0046b91b TEST AL,1; JZ 0046c55f (r=0)
        return;
    uint32_t r = 0;                             // [ESP+0x1c]

    if (self->collisionFlags & 0x1000u) {       // 0046b927 TEST AH,0x10
        // now = PROJ_TICK_MS[g_TickInFrame] + g_GameMs; timer block 0046b930..0046b94c
        uint32_t now = (uint32_t)PROJ_TICK_MS[g_TickInFrame] + (uint32_t)g_GameMs;
        uint32_t nextF = (uint32_t)self->fortCheckNext;
        if (Proj_CheckTimerDue(now, &nextF, self->fortCheckMs)) {   // 0046b952..75 DIV ESI
            self->fortCheckNext = (int32_t)nextF;

            int32_t cnt = self->i180 + 1;       // 0046b97b..8a
            self->i180 = cnt;
            if (cnt > 0xf) {                    // rebuild the fort bitfield (+0x184)
                self->i184 = 0;                 // 0046b993
                for (CFortress *node = g_pEntityListHead_574c80; node != NULL; node = node->next) {
                    long double r1 = *(const float *)((uint8_t *)node + 0x1c1c);
                    long double nx = node->posX, nz = node->posZ;
                    long double px = self->pos.x, pz = self->pos.z;
                    // TEST AH,0x41 JZ-skip = "x <= p or unordered" / TEST AH,1 JNZ-skip
                    // = "p > x+?" pair, 0046b9b9..06:
                    if (!((nx - r1) > px) && ((nx + r1) >= px) &&
                        !((nz - r1) > pz) && ((nz + r1) >= pz)) {
                        uint32_t kind = *(const uint32_t *)((uint8_t *)node + 0x24);
                        self->i184 |= (int32_t)kFortKindBit_558ef8[kind];   // 0046ba15..1d
                    }
                }
                self->i180 = 0;                 // 0046ba2d
            }

            if (self->i184 != 0) {              // 0046ba33
                long double maxv = kF_Zero;     // 0046ba3f FLD [0x53c42c], 80-bit across
                uint32_t sel = 0;               //   the loop, FSTP dword only at 0046bb86
                for (CFortress *node = g_pEntityListHead_574c80; node != NULL; node = node->next) {
                    uint32_t bit = kFortKindBit_558ef8[*(const uint32_t *)((uint8_t *)node + 0x24)];
                    if ((bit & (uint32_t)self->i184) == 0)      // 0046ba69 JZ next
                        continue;
                    long double r2 = *(const float *)((uint8_t *)node + 0x1c20);
                    long double nx = node->posX, nz = node->posZ;
                    long double px2 = node->prevPosX204, pz2 = node->prevPosZ208;
                    long double qx = self->pos.x, qz = self->pos.z;
                    long double ox = self->fortCheckPos.x, oz = self->fortCheckPos.z;
                    // each side test increments on "boxSide <= pos" (TEST AH,0x41 JZ skips
                    // the increment only for strictly-greater ordered, 0046ba7f..e0):
                    uint32_t esi = 0, edx = 0;
                    if (!((nx - r2) > qx)) esi = 1;      // 0046ba8c MOV
                    if (!((nx + r2) > qx)) esi += 1;
                    if (!((nz - r2) > qz)) esi += 3;
                    if (!((nz + r2) > qz)) esi += 3;
                    if (!((px2 - r2) > ox)) edx = 1;     // 0046bafe MOV
                    if (!((px2 + r2) > ox)) edx += 1;    // 0046bb1c INC
                    if (!((pz2 - r2) > oz)) edx += 3;
                    if (!((pz2 + r2) > oz)) edx += 3;
                    if (kFortStateTab_558ba8[esi + edx * 9] == 0)   // 0046bb55..63
                        continue;
                    sel |= bit;                           // 0046bb6b OR EDI,EBP
                    long double v298 = *(const float *)((uint8_t *)node + 0x298);
                    if (!(maxv >= v298))                  // 0046bb65 FCOM, C0 incl NaN ->
                        maxv = v298;                      // 0046bb76 FLD
                }
                float maxvF = (float)maxv;                // 0046bb86 FSTP dword

                if (sel != 0) {                           // 0046bb8a
                    r = Proj_CheckFortressDomeSphere(self, sel);   // 0046bb95
                    if (r == 0) {                         // 0046bba0 JNZ 0046bcc2
                        // +0x1b8 = vx^2+vy^2+vz^2 (80-bit sum of the FMULs, one FSTP
                        // 0046bbd4..ea; FXCH ST2 0046bbe8 keeps sumsq on top)
                        long double vx = self->vel.x, vy = self->vel.y, vz = self->vel.z;
                        *(float *)((uint8_t *)self + 0x1b8) = (float)(vx * vx + vy * vy + vz * vz);
                        long double mvk = (long double)maxvF + (long double)g_DefaultWeatherCamY_589a84; // 0046bbf2 FADD
                        long double p2y = self->fortCheckPos.y, py = self->pos.y;
                        int32_t c = 0;                    // 0046bbf0..c69 six compares
                        if (!(p2y > mvk)) c = 1;
                        if (!(p2y > (long double)g_DefaultWeatherCamY_589a84)) c += 1;
                        if (!(p2y > (long double)g_WaterY2_589a8c)) c += 1;
                        if (mvk >= py) c += 4;            // 0046bc38 TEST AH,1 JNZ-skip
                        if (!(py > (long double)g_DefaultWeatherCamY_589a84)) c += 4;
                        if (!(py > (long double)g_WaterY2_589a8c)) c += 4;
                        uint32_t mode = kImpactMasks_54a9e8[12 + c] - 1;  // 0046bc6c..73
                        if (mode <= 3) {                  // 0046bc76 JA 0046bcc2
                            switch (mode) {               // jump table 0046c57c
                            case 0: r = Proj_CheckFortress3DHexGrid(self, sel); break;          // 0046bcac
                            case 1:                                                    // 0046bc82
                                r = Proj_CheckFortress3DHexGrid(self, sel);
                                if (r == 0) r = NarrowTop(self, sel);
                                break;
                            case 2:                                                    // 0046bc9c
                                r = NarrowTop(self, sel);
                                if (r == 0) r = Proj_CheckFortress3DHexGrid(self, sel);
                                break;
                            case 3: r = Proj_CheckFortressHullPolygonCollision(self, sel); break; // 0046bcb6
                            }
                        }
                    }
                }
                // pos -> fortCheckPos +0x1ec..1f4 (0046bcc2..df) and spawnTick (0046bce2)
                self->fortCheckPos = self->pos;
                self->spawnTick = (int32_t)((uint32_t)g_TickCounter + (uint32_t)g_TickInFrame);
            } else {
                self->fortCheckPos = self->pos;           // 0046ba39 JZ 0046bcc2
                self->spawnTick = (int32_t)((uint32_t)g_TickCounter + (uint32_t)g_TickInFrame);
            }
        }
        if (r != 0) {                                     // 0046bcf5 JNZ 0046c563
            TriggerImpactEffects(self, r);                // 0046c566 CALL 0x46c590 RET 4
            return;
        }
    } else if (r != 0) {                                  // unreachable, kept faithful
        TriggerImpactEffects(self, r);
        return;
    }

    // 0046bcfd: grid/ground sweep, gate flag 0x4000
    if (self->collisionFlags & 0x4000u) {                 // 0046bd03 TEST AH,0x40
        uint32_t now = (uint32_t)PROJ_TICK_MS[g_TickInFrame] + (uint32_t)g_GameMs;  // 0046bd0c..24
        uint32_t nextT = (uint32_t)self->terrCheckNext;
        if (Proj_CheckTimerDue(now, &nextT, self->terrCheckMs)) {   // 0046bd2e..51
            self->terrCheckNext = (int32_t)nextT;
            int32_t key = FK_PackPoint(self->pos.x, self->pos.z);   // 0046bd57..76
            if (self->arch->flags & 0xf0000u) {           // 0046bd82 TEST [arch+4],0xf0000
                // projectile-test cells (vtable +0x10, RET 4): grid A, break leads to B
                CollGridCell *cell = Grid_FindCell(g_TerrainGrid, key);   // 0046bd8f
                if (cell != NULL && cell->objs != NULL && cell->count > 0) {
                    for (int32_t i = 0; i < cell->count; i++) {
                        void *obj = cell->objs[i];
                        CollObjProjTestFn fn = (CollObjProjTestFn)(*(void ***)obj)[4];
                        if (fn(obj, self) != 0)           // 0046be01 JNZ 0046be11
                            break;
                    }
                }
                cell = Grid_FindCell(g_CollisionGridB_5b7520, key);       // 0046be11
                if (cell != NULL && cell->objs != NULL && cell->count > 0) {
                    for (int32_t i = 0; i < cell->count; i++) {
                        void *obj = cell->objs[i];
                        CollObjProjTestFn fn = (CollObjProjTestFn)(*(void ***)obj)[4];
                        if (fn(obj, self) != 0)           // 0046be91 JNZ 0046c539 (tail)
                            break;
                    }
                }
            } else {
                float hit[3];                             // frame slots [0x30/0x34/0x38]
                int32_t hitFlag = 0;                      // [ESP+0x20], set 0 at 0046beb5
                // grid A, segment tests (vtable +0x0c, RET 0xc), phase 7 mask [7]
                CollGridCell *cell = Grid_FindCell(g_TerrainGrid, key);   // 0046bea8
                if (cell != NULL && cell->objs != NULL && cell->count > 0) {
                    for (int32_t i = 0; i < cell->count; i++) {
                        void *obj = cell->objs[i];
                        CollObjSegmentHitFn fn = (CollObjSegmentHitFn)(*(void ***)obj)[3];
                        if (fn(obj, &self->terrCheckPos.x, &self->pos.x, hit) != 0) {
                            self->pos.x = hit[0];         // 0046bf4f..66 (pos = hit)
                            self->pos.y = hit[1];
                            self->pos.z = hit[2];
                            Proj_ImpactHitCommon(self, 7, kImpactMasks_54a9e8[7]); // 0x54aa04
                            hitFlag = 1;                  // 0046bfe1
                            break;
                        }
                    }
                }
                // grid C, phase 7; a hit also feeds obj+0x34 to Floatstone_OnHit
                cell = Grid_FindCell(g_CollisionGridC_5b74d0, key);       // 0046bfed
                if (cell != NULL && cell->objs != NULL && cell->count > 0) {
                    for (int32_t i = 0; i < cell->count; i++) {
                        void *obj = cell->objs[i];
                        CollObjSegmentHitFn fn = (CollObjSegmentHitFn)(*(void ***)obj)[3];
                        if (fn(obj, &self->terrCheckPos.x, &self->pos.x, hit) != 0) {
                            self->pos.x = hit[0];         // 0046c092..a9
                            self->pos.y = hit[1];
                            self->pos.z = hit[2];
                            Proj_ImpactHitCommon(self, 7, kImpactMasks_54a9e8[7]); // 0046c0ac
                            hitFlag = 1;                  // 0046c128
                            void *world34 = *(void **)((uint8_t *)obj + 0x34);  // 0046c133
                            if (world34 != NULL)          // 0046c136 JZ 0046c145
                                Floatstone_OnHit(world34, self, hit);    // 0046c140, RET 8
                            break;
                        }
                    }
                }
                // grid D, phase 9; damage + stats, then hitFlag
                cell = Grid_FindCell(g_CollisionGridD_5b74b8, key);       // 0046c145
                if (cell != NULL && cell->objs != NULL && cell->count > 0) {
                    for (int32_t i = 0; i < cell->count; i++) {
                        void *obj = cell->objs[i];
                        CollObjSegmentHitFn fn = (CollObjSegmentHitFn)(*(void ***)obj)[3];
                        if (fn(obj, &self->terrCheckPos.x, &self->pos.x, hit) != 0) {
                            self->pos.x = hit[0];         // 0046c1f0..0e
                            self->pos.y = hit[1];
                            self->pos.z = hit[2];
                            Proj_ImpactHitCommon(self, 9, kImpactMasks_54a9e8[9]); // 0x54aa0c
                            FwdDamage(obj, hit, self->damage);           // 0046c296, RET 8
                            if (g_GameStats_5bc4a8 != NULL) {            // 0046c29b
                                if (CGameStatsScreen_GetActiveSlotOrDefault(  // 0046c2b3 RET 8
                                        g_GameStats_5bc4a8, self->isLocal,
                                        self->ownerId) != 0) {
                                    if ((self->ownerId & 0x10) == 0)     // 0046c2c2 TEST AL,0x10
                                        CGameStatsScreen_AddShotsHit(    // 0046c2d2 RET 8
                                            g_GameStats_5bc4a8,
                                            (int)self->ownerId, 1);
                                }
                            }
                            hitFlag = 1;                  // 0046c2d7
                            break;
                        }
                    }
                }
                // grid B, phase 7
                cell = Grid_FindCell(g_CollisionGridB_5b7520, key);       // 0046c2df
                if (cell != NULL && cell->objs != NULL && cell->count > 0) {
                    for (int32_t i = 0; i < cell->count; i++) {
                        void *obj = cell->objs[i];
                        CollObjSegmentHitFn fn = (CollObjSegmentHitFn)(*(void ***)obj)[3];
                        if (fn(obj, &self->terrCheckPos.x, &self->pos.x, hit) != 0) {
                            self->pos.x = hit[0];         // 0046c386..9d
                            self->pos.y = hit[1];
                            self->pos.z = hit[2];
                            Proj_ImpactHitCommon(self, 7, kImpactMasks_54a9e8[7]); // 0046c3a0
                            hitFlag = 1;                  // 0046c418
                            break;
                        }
                    }
                }
                // ground plane (0046c420): no cell hit and pos.y <= 0 (or NaN, JZ fires
                // only on ordered "pos.y > 0"): clip prev->pos onto y=0, all 80-bit,
                // one FSTP per coordinate.
                if (hitFlag == 0) {
                    if (!((long double)self->pos.y > (long double)kF_Zero)) {  // 0046c430..41
                        long double prevY = self->terrCheckPos.y, posY = self->pos.y;
                        long double prevX = self->terrCheckPos.x, posX = self->pos.x;
                        long double prevZ = self->terrCheckPos.z, posZ = self->pos.z;
                        long double t = prevY / (prevY - posY);          // FSUB 0046c45f,
                                                                         // FDIVR 0046c46f
                        self->pos.x = (float)(prevX + (posX - prevX) * t);  // 0046c465..a3
                        self->pos.y = 0.0f;                              // ESI=0 -> +0.0f
                        self->pos.z = (float)(prevZ + (posZ - prevZ) * t);   // 0046c475..b4
                        Proj_ImpactHitCommon(self, 8, kImpactMasks_54a9e8[8]); // 0x54aa08
                    }
                }
            }
            self->terrCheckPos = self->pos;               // 0046c539..58 (all in-timer paths)
        }
    }

    if (r != 0)                  // 0046c55b/55f/563: dead (r != 0 returned at 0046bcf7),
        TriggerImpactEffects(self, r);   // kept because the original has the test
}
RE_REPLACE_SIG(0x0046b8f0, CollisionUpdate, "src/game/projectile.cpp", "83ec2c5355");

// ---- 0x0046c840 ExecuteSpecialPayload (prepared by P068f_prep; I51 chunk 4) ----
// thiscall(CProjectile *self), plain RET. Body read IN FULL vs decomp/strat_all.asm
// 0046c840..0046d17d (2366 B, asm lines 140065..140784) THIS session. Dispatch (0046c857):
// MOVSX byte [arch+0x74], DEC, unsigned CMP 6 -> the dword jump table 0x0046d180 selects
// payload 1..7 (the two further tables 0x0046d19c / 0x0046d1b4 are the hex-neighbour
// direction tables used INSIDE payloads 3 and 5; their semantics - odd/even column rules
// - were checked against both tables and live in Proj_HexStep below). NOT self-testable
// (heap alloc/free, the unit model loader, net proxy sends, fortress component state);
// asm-checked.

// Row/col of the hex being acted on this impact (adjacent int32 .data slots; the pair
// address 0x00574cb0 is pushed as a hexPos everywhere here, e.g. 0046cabc PUSH 0x574cb0).
#define g_HexRow_574cb0 RE_GLOBAL(int32_t, 0x00574cb0u)
#define g_HexCol_574cb4 RE_GLOBAL(int32_t, 0x00574cb4u)
// (kStrUnableToLoadUnit_54229c / Stratosphere_FatalErrorBox / LoadUnit_LoadOrCompileUnitModel moved up
// above Fortress_SpawnRadialDebrisRing near the top of this file.)

// Pointer vector at CFortressComponent+0x548 (pad_548 in component.h): {cap+0, count+4,
// data+8}; 0046c886..b2. g_ImpactDefObject_574cac+0x548 is the component list payload
// 1/2/4 iterate.
struct CompPtrVec {
    uint32_t cap;       // +0x00
    int32_t  count;     // +0x04
    void   **data;      // +0x08
};
static_assert(sizeof(CompPtrVec) == 0x0c, "CompPtrVec size");
static_assert(offsetof(CompPtrVec, count) == 0x04 && offsetof(CompPtrVec, data) == 0x08, "CompPtrVec fields");

// Original callees whose own chunks have not landed yet - names from the prep/AI index,
// hypotheses until their milestone's reply is integrated. RET n proven at THIS call site
// (no ADD ESP after the CALL -> the callee cleans): 0x402df0 RET 0xc (0046cb86), 0x43dce0
// RET 0x1c with ECX = fresh 0x6a0 memory (0046cb5e; MOV ECX,EAX/ESI at 0046cc81/cac3),
// 0x43f730 RET (ECX = the component, 0046ca2a), 0x429d20 RET (ECX = fortress, 0046cb69),
// 0x49ca70/0x49ccb0 RET 0xc (ECX = fortress, 0046cd4f/cd32), 0x407080 RET 0x8 (ECX =
// fortress; RET 0x8 seen at 004070b0 via Ghidra THIS session). The game allocator pair
// 0x00523420/0x00523220 cdecl, caller ADD ESP,4 at 0046ca44/ca35.
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // name of fortfile.cpp:73
#define CNetEntityProxy_SendPeerBuildTile_2A \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *proxy, CFortress *owner, \
                                               const int32_t *hexPos, int32_t compIdx), 0x00402df0)
#define CGameEntity_SendVelocityImpulse_12 \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *fort, float vx, float vz), 0x00407080)
#define CFortress_SelectHighestPriorityRepairBlueprint \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *fort), 0x00429d20)
#define CFortressComponent_Ctor \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *mem, CFortress *fort, CFortress *owner, \
                                               const int32_t *hexPos, int32_t rndDir, \
                                               const uint8_t *compDef, int32_t one, \
                                               const void *source130), 0x0043dce0)
#define CFortressComponent_Dtor RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *c), 0x0043f730)
#define ApplySplashDamageAtHex \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *fort, const int32_t *hexPos, \
                                               uint32_t value, CProjectile *source), 0x0049ca70)
#define ApplyDirectDamageAtHex \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, float, void *), 0x0049ccb0)
// (LoadUnit_LoadOrCompileUnitModel moved up above Fortress_SpawnRadialDebrisRing.)

// One step of the odd/even hex grid (both direction jump tables of 0x0046c840 agree, asm
// 0046cba5..0046cbdf and 0046cdc9..0x46ce03; "col" = g_HexCol_574cb4 low bit, TEST AL,1):
// dir 0 row-1; 1 col-1, row-1 iff col even; 2 col-1, row+1 iff col odd; 3 row+1;
// 4 col+1, row+1 iff col odd; 5 col+1, row-1 iff col even. (dir 0 and 3 never test parity;
// the Ghidra C fell through caseD_0 and made dir 0 look odd-parity-gated - wrong, the jump
// table entry for dir 0 points at 0046cbdc/0046ce00 directly.)
static inline void Proj_HexStep(int32_t dir, int32_t col, int32_t *dRow, int32_t *dCol)
{
    int32_t r = 0, c = 0;
    const int32_t odd = col & 1;
    switch (dir) {
    case 0: r = -1; break;                       // 0046cbdc / 0046ce00 (unconditional)
    case 1: c = -1; r = odd ? 0 : -1; break;     // 0046cbac / 0046cdd0
    case 2: c = -1; r = odd ? 1 : 0; break;      // 0046cbb5 / 0046cdd9
    case 3: r = 1; break;                        // 0046cbcc / 0046cdf0
    case 4: c = 1;  r = odd ? 1 : 0; break;      // 0046cbc3 / 0046cde7
    case 5: c = 1;  r = odd ? 0 : -1; break;     // 0046cbd3 / 0046cdf7
    default: break;                              // dir > 5 handled by CMP before the table
    }
    *dRow = r;
    *dCol = c;
}

void __attribute__((thiscall)) ExecuteSpecialPayload(CProjectile *self)
{
    ProjArchetype *arch = self->arch;                        // 0046c848 [EDX+0x144]
    int32_t kind = (int32_t)(int8_t)arch->payload;           // 0046c857 MOVSX
    if ((uint32_t)(kind - 1) > 6u)                           // 0046c85b DEC / CMP 6 / JA
        return;                                              // 0x0046d176

    switch (kind) {
    case 1: {   // 0x0046c86c: set +0x43c on every component of the impact-def object
        if (g_EffectResult_574cb8 != 1)
            return;                                          // 0046c873 JNZ d176
        CFortressComponent *cB = g_ImpactDefObject_574cac;   // 0046c879
        if (cB == NULL)
            return;
        int32_t n = (*(CompPtrVec **)((uint8_t *)cB + 0x548))->count;  // 0046c88e cached
        if (n <= 0)
            return;                                          // 0046c893 JLE
        for (int32_t i = 0; i < n; i++) {                    // 0046c89b..d0 loop
            CompPtrVec *vec = *(CompPtrVec **)((uint8_t *)cB + 0x548);
            void *comp = (i < vec->count) ? vec->data[i] : 0;  // 0046c8a4..b7 (0 if past end;
                                                               //   the store below then hits
                                                               //   0x43c like the original)
            int32_t val = x87_ftol((long double)self->arch->payloadF78);  // 0046c8b9..c2
            *(int32_t *)((uint8_t *)comp + 0x43c) = val;     // 0046c8c8
        }
        return;                                              // 0046c8d2 epilogue
    }

    case 2: {   // 0x0046c8da: direct hex damage per component + a fixed spark effect
        if (g_EffectResult_574cb8 != 1)
            return;
        CFortressComponent *cB = g_ImpactDefObject_574cac;   // 0046c8e7
        if (cB == NULL)
            return;
        CompPtrVec **pvec = (CompPtrVec **)((uint8_t *)cB + 0x548);   // 0046c8f4 LEA EBX
        int32_t n = (*pvec)->count;                          // 0046c8fe cached
        if (n <= 0)
            return;
        for (int32_t i = 0; i < n; i++) {                    // 0046c90b..7c loop
            CompPtrVec *vec = *pvec;
            CFortressComponent *comp =
                (CFortressComponent *)((i < vec->count) ? vec->data[i] : 0);  // 0046c90f..1e
            ApplyDirectDamageAtHex(comp->fortress, &comp->gridX,        // 0046c927..38
                                   F32_FromBits(self->arch->payloadValue), self); // [arch+0x7c] + comp+0x5cc
            if (g_ProjFree != NULL) {                        // 0046c93d [0x005acc50]
                Vec3f pv;                                    // 0046c95a..6a (0, 7.0f, 0)
                pv.x = 0.0f; pv.y = 7.0f; pv.z = 0.0f;
                // 0x005af850 = PROJ_ARCHETYPES + 72 (0x5af850-0x5acc70 = 0x2BE0 = 72*0x9C).
                Proj_SpawnEffect(g_ProjFree, PROJ_ARCHETYPES + 72, &pv, comp->fortress, 0); // 0046c972
            }
        }
        return;
    }

    case 3: {   // 0x0046c984: build/replace a fortress component at the impact hex
        int32_t ph = g_EffectResult_574cb8;                  // 0046c984..91
        if (ph != 3 && ph != 1)
            return;
        CFortress *owner = self->ownerFort;                  // 0046c997 [EDX+0x110]
        CFortress *fort = g_pLastHitFortress_574ca8;         // 0046c99d
        if (fort == owner)
            return;                                          // 0046c9a9 JZ
        int16_t w = arch->payloadComp;                       // 0046c9af MOV DX,[EBX+0x76]
        int32_t row = g_HexRow_574cb0, col = g_HexCol_574cb4;
        // (row << 5) + col cell index 0046c9bd..cb (no bounds test): used below as
        // hexFlags[row][col].

        if (w == 0x19) {                                     // 0046c9b7 replace-core form
            if ((fort->hexFlags[row][col] & 0x10000) == 0)   // 0046c9cd JZ -> plain return
                return;
            if (fort->isActive == 0) {                       // 0046c9e6 JZ 0046caca
                CNetEntityProxy_SendPeerBuildTile_2A(fort->netProxy, owner, &g_HexRow_574cb0, 0x19);
                return;                                      // 0046cb7a..92
            }
            CFortressComponent *occ =
                (CFortressComponent *)(uintptr_t)fort->hexGrid[row][col];  // 0046c9ee
            if (occ != NULL) {
                if (occ == occ->fortress->coreComponent)     // 0046c9ff JZ d176
                    return;                                  // never replace the core itself
                occ->unk3dc = 1;                             // 0046ca12..24 (+0x3e0/+0x3ec = 0
                occ->unk3e0 = 0;                             //   via EDI, +0x3e4 = 1 via EBX)
                occ->unk3e4 = 1;
                occ->unk3ec = 0;
                CFortressComponent_Dtor(occ);                // 0046ca2a ECX = occ
                Mem_Free(occ);                               // 0046ca30 (PUSH/ADD ESP,4)
            }
            void *mem = Mem_Alloc(0x6a0);                    // 0046ca38/0046ca67
            if (mem != NULL) {
                const void *src = &self->source;             // 0046ca59 [EDI+0x130]
                int32_t compIdx = (int32_t)arch->payloadComp;// 0046ca61 MOVSX [arch+0x76]
                const uint8_t *compDef = g_unitRecordBlock_576988 + compIdx * 0x268;
                int32_t rndDir = FastMath_RandomMod(6);      // 0046caab (ECX=6)
                CFortressComponent_Ctor(mem, fort, owner, &g_HexRow_574cb0, rndDir,
                                        compDef, 1, src);    // 0046cb5e RET 0x1c
            }
            CFortress_SelectHighestPriorityRepairBlueprint(fort);   // 0046cb69 (alloc-fail too)
            return;
        }

        // w != 0x19 (0x0046cad1): build w at the impact hex, else at the first free neighbour
        if ((fort->hexFlags[row][col] & 0x10000) != 0 &&
            fort->hexGrid[row][col] == 0) {                  // 0046cafe JNZ -> neighbour walk
            if (fort->isActive == 0) {                       // 0046cb0c JZ 0046cb76
                CNetEntityProxy_SendPeerBuildTile_2A(fort->netProxy, owner, &g_HexRow_574cb0,
                                                     (int32_t)w);
                return;
            }
            void *mem = Mem_Alloc(0x6a0);                    // 0046cb13
            if (mem != NULL) {
                const void *src = &self->source;             // 0046cb23
                int32_t compIdx = (int32_t)arch->payloadComp;// 0046cb38
                const uint8_t *compDef = g_unitRecordBlock_576988 + compIdx * 0x268;
                CFortressComponent_Ctor(mem, fort, owner, &g_HexRow_574cb0, 0,  // rnd 0 0046cb53
                                        compDef, 1, src);
            }
            CFortress_SelectHighestPriorityRepairBlueprint(fort);   // 0046cb69
            return;
        }

        // neighbour walk 0..5 (0046cb93..0046cc24); pair = {nr, nc} of the tested hex
        int32_t pair[2];
        int32_t dir;
        for (dir = 0; dir < 6; dir++) {                      // dir kept; 6 = exhausted (0046cc1b)
            col = g_HexCol_574cb4;                           // 0046cb95 re-read every round
            int32_t dRow, dCol;
            Proj_HexStep(dir, col, &dRow, &dCol);
            int32_t nr = row + dRow, nc = col + dCol;        // ESI/EBP + EDI / EDX + EAX
            pair[0] = nr; pair[1] = nc;                      // 0046cbe9/0046cbed slots
            if (nr < 0 || nr >= 32 || nc < 0 || nc >= 32)    // 0046cbed..cbfb
                continue;
            if ((fort->hexFlags[nr][nc] & 0x10000) == 0)     // 0046cc02 JZ next
                continue;
            if (fort->hexGrid[nr][nc] != 0)                  // 0046cc0f JNZ next
                continue;
            // free neighbour (0046cc29)
            if (fort->isActive == 0) {                       // 0046cc31 JZ 0046cca1
                CNetEntityProxy_SendPeerBuildTile_2A(fort->netProxy, owner, pair,
                                                     (int32_t)self->arch->payloadComp); // MOVSX 0046ccab
            } else {
                void *mem = Mem_Alloc(0x6a0);                // 0046cc38
                if (mem != NULL) {
                    const void *src = &self->source;         // 0046cc4e
                    int32_t compIdx = (int32_t)self->arch->payloadComp;  // 0046cc57
                    const uint8_t *compDef = g_unitRecordBlock_576988 + compIdx * 0x268;
                    CFortressComponent_Ctor(mem, fort, owner, pair, 0, compDef, 1, src);
                }
                CFortress_SelectHighestPriorityRepairBlueprint(fort);   // 0046cc8e
            }
            return;                                          // 0046cccf CMP 6 JNZ d176
        }

        // dir == 6: no free neighbour (0046cccb)
        col = g_HexCol_574cb4;                               // 0046ccd8 (EBP/EDI idx recomputed
                                                             //   0046ccde..e3 as (row << 5) + col)
        CFortressComponent *occ =
            (CFortressComponent *)(uintptr_t)fort->hexGrid[row][col];   // 0046cce6
        if (occ != NULL && occ->ownerFortress != occ->fortress)  // 0046ccf1..fd
            return;
        if (row >= 0 && row < 32 && col >= 0 && col < 32 &&  // 0046cd03..20
            (fort->hexFlags[row][col] & 0x10000) != 0) {
            ApplyDirectDamageAtHex(fort, &g_HexRow_574cb0,   // 0046cd32
                                   F32_FromBits(self->arch->payloadValue), self);
        } else {
            ApplySplashDamageAtHex(fort, &g_HexRow_574cb0,   // 0046cd4f
                                   self->arch->payloadValue, self);
        }
        return;
    }

    case 4: {   // 0x0046cd5c: +0x440 of the impact-def object = ftol(arch+0x78)
        if (g_EffectResult_574cb8 != 1)
            return;
        CFortressComponent *cB = g_ImpactDefObject_574cac;   // 0046cd69
        if (cB == NULL)
            return;
        int32_t val = x87_ftol((long double)arch->payloadF78);  // 0046cd77 FLD [EBX+0x78]
        *(int32_t *)((uint8_t *)cB + 0x440) = val;           // 0046cd7f
        return;
    }

    case 5: {   // 0x0046cd8d: direct damage on every flagged neighbour hex (no occ test)
        int32_t ph = g_EffectResult_574cb8;
        if (ph != 3 && ph != 1)
            return;
        CFortress *fort = g_pLastHitFortress_574ca8;         // 0046cda0
        if (fort == NULL)
            return;
        int32_t pair[2];
        for (int32_t d = 0; d < 6; d++) {                    // 0046cdb5..0046ce52
            int32_t r = g_HexRow_574cb0, c = g_HexCol_574cb4;  // both re-read per round
            int32_t dRow, dCol;
            Proj_HexStep(d, c, &dRow, &dCol);                // same table, ESI/EDI swapped
            r += dRow; c += dCol;
            pair[0] = r; pair[1] = c;                        // 0046ce0d/0046ce11
            if (r < 0 || r >= 32 || c < 0 || c >= 32)        // 0046ce11..0046ce1f
                continue;
            if ((fort->hexFlags[r][c] & 0x10000) == 0)       // 0046ce26 TEST ...,EBP(0x10000)
                continue;
            ApplyDirectDamageAtHex(fort, pair, F32_FromBits(self->arch->payloadValue), self);  // 0046ce43
            fort = g_pLastHitFortress_574ca8;                // 0046ce48 reload (callee may swap it)
        }
        return;                                              // 0046ce58 epilogue
    }

    case 6: {   // 0x0046ce60: velocity impulse on the last-hit fortress
        int32_t ph = g_EffectResult_574cb8;
        if (ph != 3 && ph != 1)
            return;
        CFortress *fort = g_pLastHitFortress_574ca8;         // 0046ce73
        if (fort == NULL)
            return;
        if (fort->isActive == 0) {                           // 0046ce83 JZ 0046cefb (client)
            // 0046cefb..0046cf23: two single-rounded 80-bit chains; topmost pushed arg =
            // vel.x * arch+0x1c / arch+0x2c (FXCH dance 0046cf0d..0046cf20).
            float vx = (float)((long double)self->vel.x *
                               (long double)arch->attract / (long double)arch->speed);
            float vz = (float)((long double)self->vel.z *
                               (long double)arch->attract / (long double)arch->speed);
            CGameEntity_SendVelocityImpulse_12(fort, vx, vz);
            return;
        }
        // host (0046ce8b): +0x16c int impulse flag, +0x190/+0x194 float accumulators
        if (fort->field16c == 0) {                           // 0046ce8b JNZ skip clears
            *(float *)((uint8_t *)fort + 0x190) = 0.0f;      // 0046ce93/0046ce99
            *(float *)((uint8_t *)fort + 0x194) = 0.0f;
        }
        fort->field16c = x87_ftol((long double)arch->f20);   // 0046ce9f..b1
        *(float *)((uint8_t *)fort + 0x190) =                // 0046ceb7..cf one chain incl FADD
            (float)((long double)self->vel.x * (long double)self->arch->attract
                    / (long double)self->arch->speed
                    + (long double)*(float *)((uint8_t *)fort + 0x190));
        *(float *)((uint8_t *)fort + 0x194) =                // 0046ced5..ed (vel.z)
            (float)((long double)self->vel.z * (long double)self->arch->attract
                    / (long double)self->arch->speed
                    + (long double)*(float *)((uint8_t *)fort + 0x194));
        return;
    }

    case 7: {   // 0x0046cf30: merge this effect's +0x1b4 into the best neighbour effect
        if (g_EffectResult_574cb8 != 10) {                   // 0046cf30 -> 0046d16c
            self->pendingDestroy = 1;                        // 0046d16c [EDX+0x1c0]=1
            return;
        }
        CProjectile *best = NULL;                            // EDI
        // A956h (asm THIS session): [ESP+0x18] is a live 32-bit FLOAT SLOT the original
        // reloads as dword (FCOM 0046cfb7) AND as raw bits (MOV EBX 0046d09f), and writes
        // rounded (FSTP 0046cfc2) -> volatile float; a plain local could stay 80-bit.
        volatile float bestDist = 1000000.0f;                // 0046cf49 MOV slot [ESP+0x18]
        float selfVal = *(float *)((uint8_t *)self + 0x1b4); // raw slot (projectile.cpp s267 style)
        for (CProjectile *c = g_pObjListB_5acc08; c != NULL; c = c->next) {  // 0046cf3d / cfcc
            if (c == self)                                   // 0046cf53
                continue;
            if (c->isLocal == 0)                             // 0046cf57 [+0x214]==0 skip
                continue;
            if (((c->arch->flags ^ arch->flags) & 0xf0000u) != 0)  // 0046cf5f..72
                continue;
            float cVal = *(float *)((uint8_t *)c + 0x1b4);
            if (!(cVal >= selfVal))                          // 0046cf74..85 FLD c FCOMP self,
                continue;                                    //   C0 (c<self or NaN) -> skip
            long double dx = (long double)c->pos.x - (long double)self->pos.x;
            long double dz = (long double)c->pos.z - (long double)self->pos.z;
            // 0046cfa3 FST [ESP+0x14] (NO pop): dx is rounded into a 32-bit slot while the
            // 80-bit dx stays; 0046cfab FMUL dword [ESP+0x14] = dx80 * dx32, 0046cfb1
            // FMUL ST2 squares dz UNROUNDED (asymmetric quirk). volatile float dx_f forces
            // the real 24-bit store + reload (A956h; second check not yet available).
            volatile float dx_f = (float)dx;
            long double dist = dx * (long double)dx_f + dz * dz;
            if (!(dist >= (long double)bestDist)) {          // 0046cfb7..c0 FCOM dword slot;
                bestDist = (float)dist;                      //   C0 set also on NaN -> update
                best = c;
            }
        }
        if (best == NULL) {                                  // 0046cfd2 -> 0046d15e
            self->age = 0;                                   // 0046d15e [EDX+0x19c] = 0
            return;
        }
        best->age = 0;                                       // 0046cfda
        // 0046cfe6 FADD reads the ROUNDED [EDI+0x1b4] slot; 0046cfec FSTP writes the sum
        // back rounded (volatile float prevents store-forwarding the unrounded 80-bit
        // sum). selfVal was FLD'd from its own slot at 0046cfe0 (unchanged in the loop).
        volatile float bestVal = *(volatile float *)((uint8_t *)best + 0x1b4);
        *(volatile float *)((uint8_t *)best + 0x1b4) =       // 0046cfe0..ec FLD self FADD FSTP
            (float)((long double)selfVal + (long double)bestVal);

        // limit row (0x00589920 block group) and the group index stored in the old bestDist
        // slot (Ghidra shows local_14 reused: 0/1/2 written as dwords, else it keeps the
        // FLOAT BITS of bestDist - 0046d09f MOV EBX,[ESP+0x18]; reproduced, never "fixed").
        uint32_t group;
        float thr[4] = { 0.0f, 0.0f, 0.0f, 0.0f };           // original leaves [ESP+0x1c..0x28]
                                                             //   stack garbage in the else arm;
        uint32_t myKind = self->arch->flags & 0xf0000u;      //   0x0046cff8 never 0 in retail
        if (myKind == 0x10000u) {
            for (int j = 0; j < 4; j++) thr[j] = kChunkLimits_589920(0, j);
            group = 0;
        } else if (myKind == 0x20000u) {
            for (int j = 0; j < 4; j++) thr[j] = kChunkLimits_589920(1, j);
            group = 1;
        } else if (myKind == 0x40000u) {
            for (int j = 0; j < 4; j++) thr[j] = kChunkLimits_589920(2, j);
            group = 2;
        } else {
            union { float f; uint32_t u; } gb; gb.f = bestDist;
            group = gb.u;                                    // 0046d09f (as-is, no thr loads)
        }
        int32_t cnt = 0;                                     // ESI
        bestVal = *(volatile float *)((uint8_t *)best + 0x1b4); // re-FLD per round at 0046d0ae
        for (int j = 0; j < 4; j++)                          // 0046d0a9..c2
            if (!X87_C0((double)bestVal, (double)thr[j]))    // FCOMP + TEST AH,1: NaN does NOT
                cnt++;                                       //   count as >= (s267 convention)
        cnt -= 1;
        if (cnt < 0) cnt = 0;                                // 0046d0c4..c7

        // new archetype for the survivor: kChunkArchBase_54a9a8[group] + cnt (0046d0c9..dc,
        // IMUL 0x9C + 0x005acc70) - the same table pair FloatstoneBurst (0x0046b120) uses.
        best->arch = PROJ_ARCHETYPES + (kChunkArchBase_54a9a8[group] + cnt);

        // model slot: PROJ_MODEL_DESCS (0x005bb558) + MOVSX(arch+0x01)*0x20 - THIS effect's
        // archetype (0046d0e8 reloads [self+0x144], not best's). Slot == CWorldModelSlot
        // (world.h:211).
        CWorldModelSlot *ms =
            (CWorldModelSlot *)(uintptr_t)PROJ_MODEL_DESCS + (int32_t)self->arch->modelId;
        if (ms->table != 0 && ms->table[ms->index] == 0) {   // 0046d0fb..08
            if (ms->loader == 0)                             // 0046d10d JZ 0046d129
                Stratosphere_FatalErrorBox(kStrUnableToLoadUnit_54229c, ms->index);   // 0046d12f (ADD ESP,8)
            else
                LoadUnit_LoadOrCompileUnitModel(ms->loader, ms->index, ms->table,
                                                ms->arg0, ms->arg1, ms->arg2, ms->arg3);
        }
        int32_t desc = ms->table != 0 ? ms->table[ms->index] : ms->single;  // 0046d137..0046d144
        best->model = (ProjModelData *)(uintptr_t)desc;      // 0046d146 [EDI+0xa0]
        self->pendingDestroy = 1;                            // 0046d14c
        return;                                              // 0046d15d
    }

    default:
        return;                                              // unreachable: dispatch bounds it
    }
}
RE_REPLACE_SIG(0x0046c840, ExecuteSpecialPayload, "src/game/projectile.cpp", "83ec1c8bd1");

// Harvest callees of the shared LAB_0046d6fc (NarrowTop) and the 0x0046d7a0 sibling:
// 0x0043c9a0 / 0x00402d60 thiscall RET 8 (PUSH EAX/EDX, no ADD ESP at 0046d725..29/736);
// names from the P069a prep (moved here from below so NarrowTop's calls reach them).
#define CFortress_AddHarvestedResource \
    RE_FUNC(void(__attribute__((thiscall)) *)(CFortress *fort, uint32_t kind, uint32_t value), 0x0043c9a0)
#define Net_SendPeerAction29 \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *proxy, uint32_t kind, uint32_t value), 0x00402d60)

// Perimeter geo-word table for the second fortress hex grid: shapeIdx -> int16 word
// (0046d56e MOVSX EDX,word [EDX*0x2 + 0x00546358]; same table read raw in explore.cpp:543).
#define kHexGeoWords_546358  ((const int16_t *)(uintptr_t)0x00546358u)
// Corner offset pair table, stride 8 (0046d5c2/0046d5c8 FLD [ECX+0x5b11f0]/[+0x5b11f4];
// same table read raw in explore.cpp:551/555).
struct HexCornerOff { float dx; float dz; };
static_assert(sizeof(HexCornerOff) == 0x08, "hex corner entry (stride 8 at 0046d5bc SHL 3)");
#define g_aHexCorners_5b11f0 ((const HexCornerOff *)(uintptr_t)0x005b11f0u)

// 0x0046d1d0: __thiscall(CProjectile *self, uint32_t teamMask), RET 0x4 (c20400 at
// 0046d799). Body read IN FULL vs decomp/strat_all.asm 0046d1d0..0046d799 (1484 B) THIS
// session (x87 stack symbolically traced: scratch/probe.py) - several arithmetic pairings
// in the M068b reply's version are WRONG and corrected here (see below). Tests whether the
// projectile's swept segment from fortCheckPos(+0x1ec/0x1f0/0x1f4, its position when the
// previous fort-check ran) to pos(+0x16c/0x170/0x174) crosses the top plane
// g_DefaultWeatherCamY_589a84 inside a fortress top hex. Per fortress (loop LAB_0046d246):
// flags(+0x14) & 0x8000000, kind bit kFortKindBit_558ef8[fort+0x24] within teamMask, and not
// the owner (+0x110) unless collisionFlags(+0x148) bit 0x200. t, hitX, hitZ computed in
// 80-bit then rounded to float (FSTP [+0x38]/[+0x3c], t discarded 0046d23d) BEFORE the NULL
// list check (0046d1fd/JZ 0046d791). Local frame = rotate (hit-fort) by c=Cos(heading +0x20c)
// and s=Cos(fl32(heading - Pi*Half)) (the sin-by-cos form, slots [+0x10]=c [+0x14]=s):
// dX = s*relX + c*relZ = localZ (FSTP +0x38 as float), gridZ = (g_HexZBias +
// g_HexZ0*32) - fl32(localZ) (0046d307..1d); localX = c*relX - s*relZ (FSTP +0x34 float),
// gridX = g_HexHalfW + g_HexHalfW*32 + fl32(localX) (0046d357..69). row = ftol(gridZ/
// g_HexRowZ) (0046d36d), adjGridX = gridX - g_HexHalfW when row odd (0046d383 JZ/FSUB),
// col = ftol(adjGridX/kF_2_51) (0046d393). hexCoords pair slots: +0x24 = col (hex[0]),
// +0x28 = row (hex[1]) - the damage callees do [0]*0x20+[1] (RE_NOTES session 135).
// remZ = gridZ - row*g_HexRowZ and remX = adjGridX - col*kF_2_51 stay 80-bit. The slant
// adjust (0046d3c6 FCOMP g_HexSlantZ + TEST AH,1 JZ) runs when remZ < g_HexSlantZ OR NaN,
// and its inner branch compares REMZ (not remX - the reply's pairing was wrong) against
// g_HexHalfW (0046d3d7 FCOM + TEST AH,0x41): remZ > halfW arm cross = (remX - slant)*halfW
// - (remZ - kF_2_51)*slant, adjust when > 0.0 strict (NaN skips, 0046d418 JNZ); the other
// arm cross = remZ*halfW - slant*remX, adjust when !(cross > 0.0) i.e. X87_C0C3 (0046d452
// TEST AH,0x41/JZ). Adjust: row--, then col++ (new row even) in the first arm, col-- (new
// row odd) in the second (0046d41d/427/42d, 0046d459/467/469). NOTE (V068b fix, kept): the
// harvest resType = arch->flags(+0x144 -> +0x04) & 0xf0000 is live in EDX at both sites
// (0046d4f1/0046d6e2) so it is hoisted into one C variable for the shared LAB_0046d6fc.
// Bounds (0046d474..90): col,row both [0,32) else next fortress. hexFlags(+0x5784) flat
// index (col<<5 + row) = hexFlags[col][row] (0046d496 SHL ECX(=col),5 / LEA +EBP(=row)):
// bit 0x10000 set -> INTERIOR hit: g_EffectResult_574cb8 = 3, g_pLastHitFortress_574ca8 = f,
// pos.x = hitX, pos.z = hitZ, pos.y = fort posY(+0x294) - kF_m0_1b (SUB -0.1 = +0.1,
// 0046d4dc..e8), result = 1, then resType != 0 && X87_C0(self+0x1b8 < fort+0x29c) -> shared
// harvest block (JNZ 0046d509); else flags1d7c bit 2 zeroes damage(+0x1bc) and
// ApplyDirectDamageAtHex(0x0049ccb0 RET 0xc, 0046d531). Bit clear -> second grid
// hexFlags4784(+0x4784)[col][row] = shapeIdx -> geo word; (geo & 0x200) gate (TEST DH,0x2);
// cell center centerX = fl32((row&1)*g_HexHalfW + col*kF_2_51 - g_HexHalfW*32) (slot +0x2c),
// centerZ = fl32(g_HexZ0*32 - row*g_HexRowZ) (slot +0x30) - the reply had these pairings
// swapped/wrong (probe-verified against 0046d57f..0046d5e4); corners v1 = g_aHexCorners_5b11f0
// [geo & 7], v2 = [(geo >> 3) & 7] each offset by (centerX, centerZ). PERIMETER edge test
// (0046d5f4..0046d655, FPU-traced; the reply's cross2 second factor was wrong):
// cross1 = (v1x-cX)*(localZ-v1z) - (v1z-cZ)*(localX-v1x),
// cross2 = (cX-v2x)*(localZ-cZ) - (cZ-v2z)*(localX-cX), and with u_i = !(cross_i > 0.0)
// (NaN counts as u_i TRUE - 0x40/0x41 flag tests, 0046d64c TEST DH,0x40 selects):
// geo & 0x4000 -> inside = u1 || u2; else inside = u1 && u2. On inside: same store block,
// then resType != 0 && X87_C0(...) -> harvest; else flags1d7c bit 2 zeroes damage and
// ApplySplashDamageAtHex(0x0049ca70, 0046d781). Every path JMPs to loop step LAB_0046d786.
// Shared harvest block (LAB_0046d6fc, RE_NOTES session 135): result = 2 (0046d701 MOV EBX,2
// BEFORE the net test - returned 2 even when skipped); skip when g_pGameModeState_5b78d0 !=
// NULL with byte +0x16 == 0 (0046d708/0f JZ -> loop step); else g_pLastHitFortress_574ca8
// +0x4700 (isActive) != 0 -> CFortress_AddHarvestedResource(0x0043c9a0 RET 8) else
// Net_SendPeerAction29(netProxy +0x4728, RET 8); args (resType, self+0x1b4) pushed at
// 0046d725/26. NOT self-testable (live fortress list, un-rebuilt damage/harvest/net callees).
uint32_t __attribute__((thiscall)) NarrowTop(CProjectile *self, uint32_t teamMask)
{
    CFortress *f = g_pEntityListHead_574c80;                   // 0046d1d8 [0x00574c80]
    uint32_t result = 0;                                       // 0046d1de XOR-equivalent MOV EBX,0

    const long double t = ((long double)g_DefaultWeatherCamY_589a84
                           - (long double)self->fortCheckPos.y)
                        / ((long double)self->pos.y - (long double)self->fortCheckPos.y);
    volatile float hitX = (float)(((long double)self->pos.x - (long double)self->fortCheckPos.x)
                                  * t + (long double)self->fortCheckPos.x);   // FSTP [+0x38]
    volatile float hitZ = (float)(((long double)self->pos.z - (long double)self->fortCheckPos.z)
                                  * t + (long double)self->fortCheckPos.z);   // FSTP [+0x3c]

    if (f == NULL)                                             // 0046d1fd TEST / JZ 0046d791
        return result;

    do {
        if ((f->flags & 0x8000000u) != 0                       // 0046d246 TEST,0x8000000
            && (kFortKindBit_558ef8[*(const uint32_t *)((const uint8_t *)f + 0x24)]
                & teamMask) != 0                               // 0046d253..61
            && (f != self->ownerFort                           // 0046d267 CMP [ESI+0x110]
                || (self->collisionFlags & 0x200u) != 0)) {    // 0046d277 TEST CH,0x2
            volatile float c = FastMath_Cos(f->heading);       // 0046d28a (slot +0x10)
            volatile float s = FastMath_Cos((float)((long double)f->heading
                                                    - (long double)kF_Pi * (long double)kF_Half)); // 0046d2ad (+0x14)
            // F2 G0231 r4: 0046d2e3/0046d2ef FSTP dword [ESP+0x18]/[ESP+0x1c] truncate
            // relX/relZ to float32; all four coordinate products reload the 32-bit
            // slots (0046d2e9, 0046d2f5, 0046d33f, 0046d34b FMUL dword ptr [ESP+0x18/0x1c]).
            volatile float relX = (float)((long double)hitX - (long double)f->posX);  // FSTP +0x18
            volatile float relZ = (float)((long double)hitZ - (long double)f->posZ);  // FSTP +0x1c
            volatile float halfZ = (float)((long double)g_HexZ0 * (long double)kF_32);   // +0x20
            volatile float localZ = (float)((long double)s * (long double)relX
                                            + (long double)c * (long double)relZ);       // FADDP -> +0x38
            // F2 G0231 r5: 0046d333 FST [ESP+0x48] keeps an 80-bit copy of gridZ;
            // 0046d337 FDIV [0x005acc6c] divides the UNROUNDED value (row = ftol of
            // that at 0046d36d); only remZ (0046d3b8 FSUBR [ESP+0x48]) uses the 32-bit copy.
            const long double gridZ80 = (long double)g_HexZBias + (long double)halfZ
                                        - (long double)localZ;
            volatile float gridZ = (float)gridZ80;                         // FST +0x48
            volatile float halfX = (float)((long double)g_HexHalfW * (long double)kF_32); // +0x1c
            volatile float localX = (float)((long double)c * (long double)relX
                                            - (long double)s * (long double)relZ);        // FSTP +0x34
            volatile float gridX = (float)((long double)g_HexHalfW + (long double)halfX
                                           + (long double)localX);         // FSTP +0x44

            int32_t row = x87_ftol(gridZ80 / (long double)g_HexRowZ);             // ftol 0046d36d
            const long double adjX = ((row & 1) != 0)                         // 0046d383 JZ
                ? (long double)gridX - (long double)g_HexHalfW : (long double)gridX;
            int32_t col = x87_ftol(adjX / (long double)kF_2_51);             // ftol 0046d393

            long double remZ = (long double)gridZ
                             - (long double)row * (long double)g_HexRowZ;     // 0046d3b8
            long double remX = adjX - (long double)col * (long double)kF_2_51; // 0046d3be

            // F2 G0231 r1-r3 (all confirmed vs asm + Ghidra decompile this session):
            // 0046d3d7 FCOM [0x005acbfc] tests remX (NOT remZ) against g_HexHalfW;
            // 0046d3ea TEST AH,0x41 JNZ 0046d434 -> top-LEFT block unless remX is
            // STRICTLY greater (review 1126 #19: 0x41 = C0|C3, so "less, equal or
            // unordered" all take the jump - the old "equal falls through" note was
            // wrong; x87expr 0046d3d7: `compare in0 with g_005acbfc:float`);
            // 0046d3df FSUB [0x005acc38] pre-computes (remZ - g_HexSlantZ) BEFORE the
            // branch and feeds both blocks. The earlier rebuild tested remZ and used
            // swapped/inverted multipliers in both cross products.
            if (X87_C0(remZ, g_HexSlantZ)) {                    // 0046d3c6 FCOMP; AH,1; JZ skip
                const long double remZmS = remZ - (long double)g_HexSlantZ; // 0046d3df
                if ((long double)remX > (long double)g_HexHalfW) {           // top-right, d3ec fallthrough
                    const long double cross =
                        (long double)g_HexSlantZ * (remX - (long double)kF_2_51)
                      - remZmS * (long double)g_HexHalfW;         // 0046d3ee..d40e
                    if (cross > 0.0L) {    // 0046d410 FCOMP qword [0x0053c468]=0.0;
                                           // 0046d418 TEST AH,0x41 JNZ skips on <0, ==0 or NaN
                        row = row - 1;                          // 0046d41d DEC EBP
                        if ((row & 1) == 0)                     // 0046d424 AND EAX,1 / JNZ
                            col = col + 1;                      // 0046d42d INC ECX
                    }
                } else {                                        // LAB_0046d434, remX < halfW or NaN
                    const long double cross =
                        remZmS * (long double)g_HexHalfW
                      + (long double)g_HexSlantZ * remX;          // 0046d434..d448 (FCHS x2)
                    if (!(cross >= 0.0L)) {                     // 0046d44a FCOMP 0.0; d452
                                           // TEST AH,1 JZ skips C0==0 -> adjust when <0 or NaN
                        row = row - 1;                          // 0046d459 DEC EBP
                        if ((row & 1) != 0)                     // 0046d460 AND / JZ
                            col = col - 1;                      // 0046d469 DEC ECX
                    }
                }
            }

            uint32_t resType = 0;          // FIX(V068b): hoisted - EDX live into the shared
                                           // harvest block (AND EDX,0xf0000 0046d4f1/0046d6e2)
            if (!(col < 0 || col >= 32 || row < 0 || row >= 32)) {  // 0046d474..90 -> step
                int32_t hexPair[2];        // asm slots: +0x24 = col, +0x28 = row; the damage
                                           // callees index [0]*0x20 + [1] (RE_NOTES s.135)
                hexPair[0] = col;
                hexPair[1] = row;
                if ((f->hexFlags[col][row] & 0x10000u) != 0) {  // 0046d49c (col<<5)+row
                    g_EffectResult_574cb8 = 3;                  // 0046d4b5
                    g_pLastHitFortress_574ca8 = f;              // 0046d4bf
                    self->pos.x = hitX;                         // 0046d4c5 [+0x16c]
                    result = 1;                                 // 0046d4d1 MOV EBX,1
                    self->pos.z = hitZ;                         // 0046d4d6 [+0x174]
                    self->pos.y = (float)((long double)f->posY
                                          - (long double)kF_m0_1b);          // +0x170 = y + 0.1
                    resType = self->arch->flags & 0xf0000u;     // 0046d4ee/4f1
                    const float yieldV = *(const float *)((const uint8_t *)self + 0x1b8);
                    const float thrV = *(const float *)((const uint8_t *)f + 0x29c);
                    if (resType != 0 && X87_C0(yieldV, thrV))
                        goto handle_harvest;                    // 0046d509 JNZ LAB_0046d6fc
                    // inline reads of +0x1bc: the C++ gotos must not cross an initialization
                    // in the perimeter (else) block's scope.
                    if (f->flags1d7c & 2u)                      // 0046d50f TEST AL,2
                        *(uint32_t *)&self->damage = 0;         // +0x1bc float bits
                    ApplyDirectDamageAtHex(f, hexPair,
                        self->damage, self);                    // 0046d531 RET 0xc
                } else {
                const int16_t geo = kHexGeoWords_546358[f->hexFlags4784[col][row]]; // 0046d567/6e
                if ((geo & 0x200) != 0) {                       // 0046d576 TEST DH,0x2
                    volatile float cX = (float)((long double)(row & 1) * (long double)g_HexHalfW
                                                + (long double)col * (long double)kF_2_51
                                                - (long double)halfX);           // slot +0x2c
                    volatile float cZ = (float)((long double)halfZ
                                                - (long double)row * (long double)g_HexRowZ); // +0x30
                    const HexCornerOff *o1 = &g_aHexCorners_5b11f0[geo & 7];  // 0046d5b7/8
                    const HexCornerOff *o2 = &g_aHexCorners_5b11f0[(geo >> 3) & 7]; // 0046d5bf/80
                    const long double v1x = (long double)o1->dx + (long double)cX; // 0046d5d7
                    volatile float v1x_f = (float)v1x;          // 0046d608 FST [ESP+0x4c]
                    const long double v1z = (long double)o1->dz + (long double)cZ; // 0046d5e4
                    const long double v2x = (long double)o2->dx + (long double)cX; // 0046d5f4
                    const long double v2z = (long double)o2->dz + (long double)cZ; // 0046d5fa
                    const long double cross1 = ((long double)v1x - (long double)cX)
                                                 * ((long double)localZ - v1z)
                                             - ((long double)v1z - (long double)cZ)
                                                 * ((long double)localX - (long double)v1x_f);
                    volatile float cross2_f = (float)(((long double)cX - v2x)
                                                        * ((long double)localZ - (long double)cZ)
                                                    - ((long double)cZ - v2z)
                                                        * ((long double)localX - (long double)cX)); // 0046d655 FSTP
                    const bool u1 = X87_C0C3(cross1, 0.0);      // 0046d659 unrounded cross1 vs 0.0
                    const bool u2 = X87_C0C3(cross2_f, 0.0);    // 0046d66c/684 rounded cross2 vs 0.0
                    const bool inside = (geo & 0x4000) ? (u1 || u2) : (u1 && u2); // 0046d64c
                    if (inside) {                               // 0046d696 TEST EBP,EBP JZ step
                        g_EffectResult_574cb8 = 3;              // 0046d6a6
                        g_pLastHitFortress_574ca8 = f;          // 0046d6b0
                        self->pos.x = hitX;                     // 0046d6b6
                        result = 1;                             // 0046d6c2 MOV EBX,1
                        self->pos.z = hitZ;                     // 0046d6c7
                        self->pos.y = (float)((long double)f->posY
                                              - (long double)kF_m0_1b);       // 0046d6cd..d9
                        resType = self->arch->flags & 0xf0000u; // 0046d6df/e2
                        const float yv = *(const float *)((const uint8_t *)self + 0x1b8);
                        const float tv = *(const float *)((const uint8_t *)f + 0x29c);
                        if (resType != 0 && X87_C0(yv, tv))
                            goto handle_harvest;                // fallthrough 0046d6fa
                        if (f->flags1d7c & 2u)                  // 0046d73d/75f TEST AL,2
                            *(uint32_t *)&self->damage = 0;
                        ApplySplashDamageAtHex(f, hexPair,
                            *(const uint32_t *)&self->damage, self);     // 0046d781 RET 0xc
                    }
                }
                }   // end perimeter else (geo-table initializations end here so the
                    // interior goto handle_harvest above crosses no live initialization)
                goto next_fort;            // every hit path JMPs to LAB_0046d786
handle_harvest:                            // LAB_0046d6fc..0046d781 (shared)
                result = 2;                                   // 0046d701 MOV EBX,2
                if (g_pGameModeState_5b78d0 == NULL
                    || g_pGameModeState_5b78d0[0x16] != 0) {   // 0046d708/0f JZ -> step
                    CFortress *hit = g_pLastHitFortress_574ca8; // 0046d711 (re-read)
                    uint32_t amt = *(const uint32_t *)((const uint8_t *)self + 0x1b4); // 0046d71f
                    if (hit->isActive != 0)                   // 0046d717 [ECX+0x4700]
                        CFortress_AddHarvestedResource(hit, resType, amt);    // 0046d729 RET 8
                    else
                        Net_SendPeerAction29(hit->netProxy, resType, amt);   // 0046d736 RET 8
                }
            }
        }
next_fort:                                     // LAB_0046d786 loop step
        f = f->next;
    } while (f != NULL);                       // 0046d78a JNZ 0046d246

    return result;
}
RE_REPLACE_SIG(0x0046d1d0, NarrowTop, "world", "83ec445356");

// ================= I52 chunk 1 (P069a_prep), session 272: four M069 functions =================
// All four are NOT self-testable (they need the live fortress list, its hex grid / dome-shield
// subsystems, the effect pool and the script VM), so each body below was read against
// decomp/strat_all.asm IN FULL in THIS session.

// Not-yet-rebuilt callees of this chunk, RET n proven at the call sites (pushes + no ADD ESP):
// 0x0049c1d0 Fortress_RaycastHexGridAndShields is DEFINED in src/game/world.cpp as of
// I93 chunk 4 (session 488); the component.h prototype makes the call at 0x0046d816
// bind direct (its own RE_FUNC macro was deleted by that chunk). RET 0xc stays:
// PUSH ESI/EDX/EBP at 0046d811..14, result test at 0046d81b.
// 0x0043c9a0 RET 8 (0046d8cb/d4), 0x00402d60 RET 8 (0046d8cb/f2). Names from the P069a prep.
// (CFortress_AddHarvestedResource / Net_SendPeerAction29 moved up above NarrowTop.)

// 0x0046d7a0: thiscall(CProjectile *self, uint32_t fortBits), RET 4 (c20400 at 0046d83b and
// every other exit). Body read IN FULL vs asm 0046d7a0..0046d95b THIS session. Walks the
// fortress list 0x00574c80; for each fort with flags(+0x14) & 0x10000000 and kind bit
// kFortKindBit_558ef8[fort+0x24] inside fortBits, it raycasts the hex columns and shields
// through 0x0049c1d0. The flag passed is bit 10 of collisionFlags when the fort is the
// projectile's sourceFort (+0x114, and bit 9 0x200 must be set or the fort is skipped),
// else bit 13. r==1 -> pick kind 3 (g_EffectResult_574cb8) + pick fortress (0x00574ca8), then:
// arch->flags & 0xf0000 == 0 -> direct damage (0x0049ccb0) and return 1; otherwise, when
// FCOMP shows self+0x1b8 < fort+0x29c (NaN included, 0046d88f/95/9d/a0) the hit "spills over":
// return 2 if [0x005b78d0] exists with byte +0x16 == 0, else the host adds the harvested
// resource (0x0043c9a0, fort+0x4700 != 0) or the peer proxy sends it (0x00402d60, through
// fort+0x4728) and return 2; when fort+0x29c >= self+0x1b8 -> direct damage and return 1.
// fort+0x1d7c bit 2 zeroes self+0x1bc (damage) before every damage call. r==3/4 -> pick
// fortress only, return r; anything else continues the walk. NOT self-testable.
uint32_t __attribute__((thiscall)) Proj_CheckFortress3DHexGrid(CProjectile *self, uint32_t fortBits)
{
    int32_t hit[2];                                     // 8-byte buffer, LEA [ESP+0x10] 0046d80d
    for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next) {  // 0046d7a7/2c
        if ((f->flags & 0x10000000u) == 0)              // 0046d7bb
            continue;
        if ((kFortKindBit_558ef8[*(const uint32_t *)((const uint8_t *)f + 0x24)] & fortBits) == 0)
            continue;                                   // 0046d7c4..cb
        uint32_t flag;
        if (f == self->sourceFort) {                    // 0046d7d4 CMP EDI,[EBP+0x114]
            if ((self->collisionFlags & 0x200u) == 0)   // 0046d7e2 TEST AH,0x2 -> cond 0
                continue;
            flag = (self->collisionFlags >> 10) & 1u;   // 0046d7ec..f1
        } else {
            flag = (self->collisionFlags >> 13) & 1u;   // 0046d7f9..07
        }
        uint32_t r = Fortress_RaycastHexGridAndShields(f, self, hit, flag); // 0046d816 RET 0xc
        if (r == 0)                                     // 0046d81d/1f
            continue;
        if (r == 3 || r == 4) {                         // 0046d824..2a (DEC/SUB 2/DEC)
            g_pLastHitFortress_574ca8 = f;              // 0046d83e
            return r;                                   // 0046d844 MOV EAX,EBX
        }
        if (r != 1)                                     // 0046d821 DEC EAX / JZ 0046d850
            continue;                                   // r == 2 or > 4: keep walking
        g_EffectResult_574cb8 = 3;                      // 0046d852
        g_pLastHitFortress_574ca8 = f;                  // 0046d85c
        uint32_t archFlags = self->arch->flags;         // 0046d862 MOV EDX,[EBP+0x144]
        uint32_t *dmg = (uint32_t *)&self->damage;      // [EBP+0x1bc]
        if ((archFlags & 0xf0000u) == 0) {              // 0046d868 TEST / 0046d875 JZ 0046d924
            if (f->flags1d7c & 2u)                      // 0046d924 TEST AL,2
                *dmg = 0;                               // 0046d928
            ApplyDirectDamageAtHex(f, hit, F32_FromBits(*dmg), self); // 0046d941 RET 0xc
            return r;                                   // 0046d946 MOV EAX,EBX (=1)
        }
        if (f->flags1d7c & 2u) {                        // 0046d87b
            *dmg = 0;                                   // 0046d87f
            // 0046d889 reloads ECX from [0x00574ca8] - just stored as f at 0046d85c, same.
        }
        const float f29c = *(const float *)((const uint8_t *)f + 0x29c);      // 0046d895 FCOMP
        const float s1b8 = *(const float *)((const uint8_t *)self + 0x1b8);   // 0046d88f FLD
        // FCOMP + TEST AH,1 here means ST0 < mem (NaN included) - the same reading as the
        // self-tested FastMath_Atan2 quadrant tests (explore.cpp:3470..3485, 004ad924/93b/9c4/
        // 9db FCOMP 0.0) and Ghidra's C. C0 clear -> JZ 0046d904 (damage).
        if (!X87_C0((double)s1b8, (double)f29c)) {
            ApplyDirectDamageAtHex(f, hit, F32_FromBits(*dmg), self); // 0046d913 RET 0xc
            return r;                                   // 0046d918 (EBX = 1)
        }
        // C0 set (0046d8a2): the projectile value is below the fort threshold.
        if (g_pGameModeState_5b78d0 != NULL && g_pGameModeState_5b78d0[0x16] == 0)
            return 2;                                   // 0046d8b0..b4 JZ 0046d946, EBX = 2
        uint32_t value = *(const uint32_t *)((const uint8_t *)self + 0x1b4);  // 0046d8c5
        if (f->isActive != 0)                           // 0046d8ba TEST / 0046d8c9 JZ 0046d8e6
            CFortress_AddHarvestedResource(f, archFlags & 0xf0000u, value);    // 0046d8d5 RET 8
        else
            Net_SendPeerAction29(f->netProxy, archFlags & 0xf0000u, value);   // 0046d8f3 RET 8
        return 2;                                       // 0046d8f8 (EBX = 2)
    }
    return 0;                                           // 0046d832 / 0046d952
}
RE_REPLACE_SIG(0x0046d7a0, Proj_CheckFortress3DHexGrid, "src/game/projectile.cpp", "83ec085355");

// Not-yet-rebuilt hull callees of 0x0046d960, RET n proven at the call sites (pushes + no
// ADD ESP): 0x0049a6d0 RET 0x10 (4 floats pushed 0046dca9..b0, no ADD ESP at 0046dcb8),
// 0x0049ab70 RET 0x18 (4 floats + 2 pointers pushed 0046dcce..df, result test 0046dce7).
// Names from the P069f prep; both walk the fortress hull polygon data.
// 0x0049a6d0 was REBUILT as Fortress_ClipHullEdgesToAABB (I93 chunk, world.cpp
// RE_REPLACE_SIG 81ecd0070); 0x0049ab70 was REBUILT as Fortress_IntersectSegment-
// WithHull (I93 chunk 2, world.cpp RE_REPLACE_SIG 83ec708b81) - both prototypes
// live in component.h and the calls below bind direct to the definitions now.

// 0x0046d960: thiscall(CProjectile *self, uint32_t fortBits), RET 4 (c20400 at every exit).
// Body read IN FULL vs asm 0046d960..0046de8d THIS session; the Ghidra C of the same range
// pins which x87 results land in which float slot. Sweeps the projectile segment from its
// PREVIOUS position (+0x1ec X / +0x1f4 Z) to its CURRENT one (+0x16c X / +0x174 Z) against
// every fortress hull polygon, in fortress-LOCAL space. Per fortress (0046d9a8..d9):
// flags(+0x14) & 0x20000000, the kind bit kFortKindBit_558ef8[fort+0x24] inside fortBits,
// and not the projectile's owner (+0x110) unless collisionFlags(+0x148) bit 0x200 is set
// (the asm repeats the CMP at 0046d9d7/d9 - same outcome).
// World->local rotation, done twice (0046d9df..0046da7b for A, 0046dad9..0046db61 for B):
// c = Cos(heading +0x20c), s = Cos(float(heading - kF_Pi*kF_Half)) (0x0053c410 * 0x0053c420,
// the sin-by-cos form used throughout this file), and with dx = x - posX(+0x1fc),
// dz = z - posZ(+0x200):  U = c*dx - s*dz (X axis), V = s*dx + c*dz (Z axis).
// The B pair uses the fortress pose RECORDED when the previous position was taken
// (0046da60..0046dad5): age = g_TickCounter(0x005bd94c) - (proj+0x204) + g_TickInFrame
// (0x00574cd0); age == 0 -> current pose; else clamp age to <=8 (0046da81..86 JLE) and index
// the ring of 8: idx = (fort+0x494) - age, +8 when signed-negative (0046da93 JNS), heading-h
// at +0x474 + idx*4 and posX-h/posZ-h at +0x434/+0x438 + idx*8 (0046da98..aa).
// Both axis pairs are then ordered lo/hi with FCOMP + TEST AH,1 (C0 = below OR NaN, so a NaN
// puts the A-side value in the lo slot): [0x20]/[0x28] for U, [0x24]/[0x2c] for V. The
// segment is rejected when max < lo or hi < min on either axis, all four rejecting NaN
// (0046dbb5..0046dc03 against the fortress local AABB +0x3dd0 xmin, +0x3dd4 zmin,
// +0x3dd8 xmax, +0x3ddc zmax). The clip to that AABB (0046dc09..0046dc9d) selects with
// TEST AH,0x41 on the min side (NaN -> keep the segment value) and TEST AH,1 on the max side
// (NaN -> keep the fortress value), then calls 0x0049a6d0. Next fort unless fort+0x45b0 != 0
// (0046dcb8..c0) and unless 0x0049ab70 returns non-zero (0046dce2/e7).
// On a hit (0046dd01): g_EffectResult_574cb8 = 3 and g_pLastHitFortress_574ca8 = f; the
// local hit point is rotated back to world with the CURRENT pose (0046dd11..0046dd9d:
// x = s*outz + c*outx + posX, z = (c*outz - s*outx) + posZ) and stored into +0x16c/+0x174.
// Then arch->flags(+0x144 -> +0x04) & 0xf0000 (EDX, computed 0046dda3/a6): == 0 ->
// fort+0x1d7c bit 2 zeroes proj+0x1bc, ApplySplashDamageAtHex(0x0049ca70) and return 1
// (EBP = 1 from 0046dd17). Otherwise FCOMP proj+0x1b8 vs fort+0x29c: C0 clear (damage at or
// above the threshold, NaN takes the C0 branch) -> same zero/splash and return 1; C0 set ->
// return 2 directly when g_pGameModeState_5b78d0 != NULL with byte +0x16 == 0 (0046ddd3..d8),
// else the pick fortress (re-read from 0x00574ca8 at 0046ddde) hands (kind, proj+0x1b4) to
// CFortress_AddHarvestedResource (0x0043c9a0, fort+0x4700 != 0) or to its +0x4728 proxy
// (0x00402d60) and returns 2 (EBP = 2 from 0046ddca). Self-tested (session 525) up to the
// hull gate: 0x0049a6d0 with f+0x3d98 = 0 (edge count, Ghidra 525) only stores f+0x45b0 = 0,
// so 0046dcb8 always continues and 0x0049ab70 / splash / harvest (the hit arm) stay
// unreached; the front half (both FastMath_Cos pairs, the age 0/1..8/>8 history ring with
// the f+0x494 wrap, the U/V vs W1/W2 ordering and the AABB + clip selects with their
// NaN asymmetry 0046dc15 vs 0046dc5f) runs on every fort that passes the filters.
uint32_t __attribute__((thiscall)) Proj_CheckFortressHullPolygonCollision(CProjectile *self, uint32_t fortBits)
{
    const float ax = self->pos.x;                                   // 0046d971 [EDI+0x16c]
    const float az = self->pos.z;                                   // 0046d977 [EDI+0x174]
    const float bx = self->fortCheckPos.x;                    // 0046d97d [EDI+0x1ec] last fort-chk X
    const float bz = self->fortCheckPos.z;                    // 0046d987 [EDI+0x1f4] ... Z
    float out[2];                     // hit point, local x/z (0046dcc6 LEA [ESP+0x60])
    int32_t hex[2];                   // hit hex (0046dcca LEA [ESP+0x70])

    for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next) {  // 0046d966/dceb
        if ((f->flags & 0x20000000u) == 0)                          // 0046d9a8/af
            continue;
        if ((kFortKindBit_558ef8[*(const uint32_t *)((const uint8_t *)f + 0x24)] & fortBits) == 0)
            continue;                                               // 0046d9b5..bf
        if (f == self->ownerFort                                    // 0046d9c5 CMP EDI+0x110
            && (self->collisionFlags & 0x200u) == 0)                // 0046d9cf TEST +0x148,0x200
            continue;

        const float c1 = FastMath_Cos(f->heading);                  // 0046d9df..e6
        const float s1 = FastMath_Cos((float)((long double)f->heading
                              - (long double)kF_Pi * (long double)kF_Half));  // 0046d9eb..0b
        // M140i-8: dxA/dzA get their own FSTP slots (0046da3a/0046da46) and U/V re-read the
        // ROUNDED differences (x87expr 0046da77/7b: "(slot * slot) - (ret * slot)").
        const float dxA = (float)((long double)ax - (long double)f->posX);  // FSUB +0x1fc 0046da20, FSTP 0046da3a
        const float dzA = (float)((long double)az - (long double)f->posZ);  // FSUB +0x200 0046da18, FSTP 0046da46
        const float U = (float)((long double)c1 * (long double)dxA - (long double)s1 * (long double)dzA); // FSUBP 0046da5c
        const float V = (float)((long double)s1 * (long double)dxA + (long double)c1 * (long double)dzA); // FADDP 0046da73

        float hx, hz, h2;                          // historic pose [0x40]/[0x44]/[0x7c]
        int32_t age = g_TickCounter                          // 0046da60 MOV EAX,[0x005bd94c]
                    - self->spawnTick                        // 0046da65 [EDI+0x204] spawn stamp
                    + g_TickInFrame;                         // 0046da6b [0x00574cd0]
        if (age == 0) {                                        // 0046da7f JZ 0046dabb
            hx = f->posX; hz = f->posZ; h2 = f->heading;      // 0046dabb..ad (+0x1fc/200/20c)
        } else {
            if (age > 8) age = 8;                              // 0046da81..86 (CMP 8, JLE)
            int32_t idx = *(const int32_t *)((const uint8_t *)f + 0x494) - age;  // 0046da8b/91
            if (idx < 0) idx += 8;                             // 0046da93 JNS / ADD ECX,8
            h2 = *(const float *)((const uint8_t *)f + 0x474 + (uint32_t)idx * 4u);   // 0046da98
            hx = *(const float *)((const uint8_t *)f + 0x434 + (uint32_t)idx * 8u);   // 0046da9f
            hz = *(const float *)((const uint8_t *)f + 0x438 + (uint32_t)idx * 8u);   // 0046daa6
        }

        const float c2 = FastMath_Cos(h2);                     // 0046dad9..e2
        const float s2 = FastMath_Cos((float)((long double)h2
                             - (long double)kF_Pi * (long double)kF_Half));  // 0046dae3..00
        // M140i-8: dxB/dzB are rounded slots too (0046db23/0046db2f FSTP; both operands
        // FLD'd from dword-MOV slots), and W1/W2 re-read them (0046db55/0046db61 "(slot *
        // slot) - (ret * slot)").
        const float dxB = (float)((long double)bx - (long double)hx);  // FSUB [0x44] 0046db13, FSTP 0046db23
        const float dzB = (float)((long double)bz - (long double)hz);  // FSUB [0x40] 0046db0d, FSTP 0046db2f
        const float W1 = (float)((long double)c2 * (long double)dxB - (long double)s2 * (long double)dzB); // FSUBP 0046db41
        const float W2 = (float)((long double)s2 * (long double)dxB + (long double)c2 * (long double)dzB); // FADDP 0046db5f

        // Order both pairs: C0 (below OR NaN) puts the A-side value in the lo slot
        // (0046db59..0046dbb1, FCOMP + TEST AH,1).
        float loX, hiX, loZ, hiZ;
        if (!(U >= W1)) { loX = U; hiX = W1; }
        else            { loX = W1; hiX = U; }
        if (!(V >= W2)) { loZ = V; hiZ = W2; }
        else            { loZ = W2; hiZ = V; }

        const float xmin = *(const float *)((const uint8_t *)f + 0x3dd0);  // 0046dc09 FLD
        const float zmin = *(const float *)((const uint8_t *)f + 0x3dd4);  // 0046dc2e FLD
        const float xmax = *(const float *)((const uint8_t *)f + 0x3dd8);  // 0046dbb5 FLD
        const float zmax = *(const float *)((const uint8_t *)f + 0x3ddc);  // 0046dbdf FLD
        if (!(xmax >= loX)) continue;                          // 0046dbbb..c4 (NaN rejects)
        if (!(hiX >= xmin)) continue;                          // 0046dbce..d9
        if (!(zmax >= loZ)) continue;                          // 0046dbe5..ee
        if (!(hiZ >= zmin)) continue;                          // 0046dbf8..03

        // Clip to the AABB: min side TEST AH,0x41 -> NaN keeps the segment value
        // (0046dc09..0046dc53); max side TEST AH,1 -> NaN keeps the fortress value
        // (0046dc53..0046dc9d).
        const float cxmin = !(xmin > loX) ? loX : xmin;
        const float czmin = !(zmin > loZ) ? loZ : zmin;
        const float cxmax = !(xmax >= hiX) ? xmax : hiX;
        const float czmax = !(zmax >= hiZ) ? zmax : hiZ;
        Fortress_ClipHullEdgesToAABB(f, cxmin, czmin, cxmax, czmax);   // 0046dcb3 RET 0x10

        if (*(const uint32_t *)((const uint8_t *)f + 0x45b0) == 0)     // 0046dcb8..c0
            continue;
        if (Fortress_IntersectSegmentWithHull(f, U, V, W1, W2, hex, out) == 0)  // 0046dce2 RET 0x18
            continue;

        // ------------------------------ 0046dd01: hit ------------------------------
        g_EffectResult_574cb8 = 3;                             // 0046dd01..08
        g_pLastHitFortress_574ca8 = f;                         // 0046dd0b (EBP = 1 at 0046dd17)
        const float c3 = FastMath_Cos(f->heading);             // 0046dd11..1d
        const float s3 = FastMath_Cos((float)((long double)f->heading
                             - (long double)kF_Pi * (long double)kF_Half));  // 0046dd22..42
        self->pos.x = (float)((long double)s3 * (long double)out[1]
                            + (long double)c3 * (long double)out[0]
                            + (long double)f->posX);           // FSTP [EDI+0x16c] 0046dd97
        self->pos.z = (float)(((long double)c3 * (long double)out[1]
                             - (long double)s3 * (long double)out[0])
                            + (long double)f->posZ);           // FSTP [EDI+0x174] 0046dd9d
        const uint32_t kind = self->arch->flags & 0xf0000u;    // 0046dd8f..a6 (MOV EDX,[+0x144];
                                                               //  MOV EDX,[EDX+4]; AND 0xf0000)
        uint32_t *dmg = (uint32_t *)&self->damage;   // +0x1bc is a float; 0x0049ca70 takes raw
                                                     // bits (0046de64 MOV ECX,[EDI+0x1bc])
        if (kind == 0) {                                       // 0046ddac JZ 0046de51
            if (f->flags1d7c & 2u)                             // 0046de51..5a
                *dmg = 0;                                      // 0046de5a [EDI+0x1bc]
            ApplySplashDamageAtHex(f, hex, *dmg, self);          // 0046de73 RET 0xc
            return 1;                                          // 0046de78 MOV EAX,EBP (=1)
        }
        const float v1b8 = *(const float *)((const uint8_t *)self + 0x1b8);  // 0046ddb2 FLD
        const float f29c = *(const float *)((const uint8_t *)f + 0x29c);     // 0046ddb8 FCOMP
        if (v1b8 >= f29c) {                       // C0 clear (NaN -> the other arm) 0046ddc0
            if (f->flags1d7c & 2u)                             // 0046de1e..27
                *dmg = 0;                                      // 0046de27
            ApplySplashDamageAtHex(f, hex, *dmg, self);          // 0046de40 RET 0xc
            return 1;                                          // 0046de45 (EBP = 1)
        }
        // C0 set: the projectile value is below the fortress threshold (0046ddc5..).
        if (g_pGameModeState_5b78d0 != NULL && g_pGameModeState_5b78d0[0x16] == 0)
            return 2;                                          // 0046ddd8 JZ 0046de78 (EBP = 2)
        CFortress *pick = g_pLastHitFortress_574ca8;           // 0046ddde (just stored = f)
        const uint32_t value = *(const uint32_t *)((const uint8_t *)self + 0x1b4);  // 0046ddf4
        if (pick->isActive != 0)                               // 0046dde4..ec (+0x4700)
            CFortress_AddHarvestedResource(pick, kind, value);  // 0046ddf6 RET 8
        else
            Net_SendPeerAction29(pick->netProxy, kind, value); // 0046de0d RET 8 (+0x4728)
        return 2;                                              // 0046de04 / 0046de1b
    }
    return 0;                                                  // 0046dcf5 / 0046de84
}
RE_REPLACE_SIG(0x0046d960, Proj_CheckFortressHullPolygonCollision, "src/game/projectile.cpp", "83ec685355");

// 0x0049e130: thiscall(fortress, projectile), RET 4 (PUSH EDI at 0046df7a, no ADD ESP at
// 0046df8e). Clamps the projectile's hit position onto the fortress dome shield. Name from
// the P069a prep.
#define Fortress_ClampProjectileHitToDomeShield \
    RE_FUNC(void(__attribute__((thiscall)) *)(CFortress *fort, CProjectile *proj), 0x0049e130)
// 0x0049de60: thiscall(fortress, uint32 damage bits from proj+0x1bc, projectile, uint32 *out),
// RET 0xc (PUSH EAX/EDI/ECX at 0046dfcb..cd, no ADD ESP at 0046dfd5). The dome shields
// absorb the hit; the number absorbed is written through the projectile's stack slot
// ([ESP+0x10]) and becomes this function's return value. Name from the P069a prep.
#define Fortress_AbsorbDamageWithDomeShields \
    RE_FUNC(void(__attribute__((thiscall)) *)(CFortress *fort, uint32_t damage, \
                                              CProjectile *proj, uint32_t *absorbedOut), 0x0049de60)

// 0x0046de90: thiscall(CProjectile *self, uint32_t fortBits), RET 4 (c20400 at 0046deb6 and
// every other exit). Body read IN FULL vs asm 0046de90..0046dfe0 THIS session. Returns 0
// immediately when arch->physicsType == 3 (0046dea7), else walks the fortress list looking
// for a dome-shield hit: flags(+0x14) & 0x20000000, kind bit inside fortBits, NOT the
// projectile's owner fortress (+0x110 - when it is the owner every arm of the 0x148
// bit-0x200 test at 0046deff jumps to "next fort", so the test itself is dead code), and
// flags2e0(+0x2e0) & 4. The sphere test keeps the original x87 chain (0046df1d..6b): dx/dz
// are stored to float slots and squared as (80-bit)*(stored float), dy is squared from the
// raw register, sum = (dx2+dz2)+dy2, then *kF_4, and the hit fires while C0 is set, i.e.
// sum*4 < fort+0x1c24 or NaN (0046df6b FCOMP / 0046df76 JZ-skip). A hit stores pick kind 5
// (0x00574cb8) and pick fortress (0x00574ca8), runs the dome clamp (0x0049e130), and only
// when collisionFlags & 0x40 continues: fort+0x1d7c bit 2 zeroes the damage dword, then
// 0x0049de60 absorbs it into the local counter, which is returned (0046dfd5). Self-tested
// (session 525) with the dome walk pinned off: f+0x4700 = 0 makes 0x0049de60 a store of
// absorbed = 4 (Ghidra 525) and f+0x1c18 = 0 keeps 0x0049e130's sphere test inert; x87expr
// THIS session (0046df45/4b/6b) confirms the rounded-slot FMUL shape and the C0
// (below-or-NaN) hit test. The component/dome-split walk of 0x0049de60 needs a nonzero
// isActive fortress and stays a later lane.
uint32_t __attribute__((thiscall)) Proj_CheckFortressDomeSphere(CProjectile *self, uint32_t fortBits)
{
    uint32_t absorbed = 0;                              // [ESP+0x10], zeroed 0046de99
    if ((uint8_t)self->arch->physicsType == 3)          // 0046dea1..ab CMP byte [arch+2],3
        return absorbed;
    for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next) {  // 0046deb9/df96
        if ((f->flags & 0x20000000u) == 0)              // 0046dece
            continue;
        if ((kFortKindBit_558ef8[*(const uint32_t *)((const uint8_t *)f + 0x24)] & fortBits) == 0)
            continue;                                   // 0046dedb..e9
        if (f == self->ownerFort)                       // 0046deef..df0e (the 0x148 test is dead)
            continue;
        if ((f->flags2e0 & 4u) == 0)                    // 0046df14 TEST byte [ESI+0x2e0],4
            continue;
        const long double dx = (long double)self->pos.x - (long double)f->posX;     // 0046df29
        const long double dz = (long double)self->pos.z - (long double)f->posZ;     // 0046df31
        const long double dy = (long double)self->pos.y
                             - (long double)g_DefaultWeatherCamY_589a84;            // 0046df3d
        volatile float dx_f = (float)dx;                         // FST [ESP+0x14] 0046df45
        volatile float dz_f = (float)dz;                         // FST [ESP+0x18] 0046df4b
        const long double dx2 = dx * (long double)dx_f;          // FMUL 0046df51
        const long double dz2 = dz * (long double)dz_f;          // FMUL 0046df57
        const long double sum4 = ((dx2 + dz2) + dy * dy) * (long double)kF_4;  // 0046df61/63/65
        const long double r1c24 = *(const float *)((const uint8_t *)f + 0x1c24); // 0046df6b FCOMP
        if (!(sum4 >= r1c24)) {                         // C0 set (NaN counts) -> hit; JZ-skip
            g_pLastHitFortress_574ca8 = f;              // 0046df7d
            g_EffectResult_574cb8 = 5;                  // 0046df83 (EBP = 5 from 0046dec7)
            Fortress_ClampProjectileHitToDomeShield(f, self);   // 0046df89 RET 4
            if ((self->collisionFlags & 0x40u) == 0)    // 0046df8e TEST byte [EDI+0x148],0x40
                continue;
            uint32_t *dmg = (uint32_t *)&self->damage;  // [EDI+0x1bc]
            if (f->flags1d7c & 2u)                      // 0046dfae TEST byte [ESI+0x1d7c],2
                *dmg = 0;                               // 0046dfb7
            Fortress_AbsorbDamageWithDomeShields(f, *dmg, self, &absorbed);  // 0046dfd0 RET 0xc
            return absorbed;                            // 0046dfd5 MOV EAX,[ESP+0x10]
        }
    }
    return absorbed;                                    // 0046dfa0 / 0046dfd5
}
RE_REPLACE_SIG(0x0046de90, Proj_CheckFortressDomeSphere, "src/game/projectile.cpp", "83ec0c5355");

// 0x0046dff0: thiscall(CFortress *self, int32_t archIdx, const int32_t *hex), RET 8 (c20800
// at 0046e0d6). Body read IN FULL vs asm 0046dff0..0046e0d6 THIS session. Spawns an effect
// from the fortress' own effect pool object (fort+0xe4; NULL -> do nothing, 0046dff9/ffb):
// it copies the hex pair into that object's +0x14c/+0x150 slots (0046e00b..16) and builds the
// fortress-LOCAL position of the hex centre in x87, exactly in the original operand order:
//   x = (odd*g_HexHalfW + h0*kF_2_51) - g_HexHalfW*kF_32   (FADDP ST2/FSUBP 0046e055/57;
//       odd = hex[1]&1 through the scratch slot [ESP+0x1c] = the arg-2 stack slot, 0046e025)
//   z = g_HexZ0*kF_32 - h1*g_HexRowZ                       (FSUBP 0046e08c, ST1 = Z0*32)
// with h0/h1 re-loaded from the pool object via FILD (0046e01f/65) and all five constants
// LOADED from their VAs (0x0053c418 kF_2_51, 0x0053c490 kF_32, 0x005acbfc g_HexHalfW,
// 0x005acbc4 g_HexZ0, 0x005acc6c g_HexRowZ) so the products run at 80-bit. Height (the pos.y
// slot, pre-zeroed at 0046e029): PROJ_ARCHETYPES[archIdx].flags & 0x40000000 (the *0x9c index
// chain LEA/SUBL/SHL at 0046e07b..83) -> float at fort+0x6784 + (hex[0]*0x20+hex[1])*4
// (0046e0a6), else 0.15f = bits 0x3e19999a (0046e0b3). Then Proj_SpawnEffect(fort+0xe4,
// PROJ_ARCHETYPES + archIdx, &pos, self, 0) (0046e0bb..cc). The three floats are one
// contiguous stack block (x at R-12, y at R-8, z at R-4). Self-tested (session 525) with the
// session-522 0x00466e50 spawner fixture on the fort+0xE4 effect-manager object (relink,
// net/sound gates, PROJ_ARCHETYPES row pinned via st_setup_arch + st_pin_model_desc); the
// grid branch (arch flags 0x40000000, cell = hex[0]*0x20+hex[1]) is kept inside the fort
// buffer. x87expr THIS session: 0046e061 x, 0046e094 z, 0046e0ad height - body matches.
void __attribute__((thiscall)) Fortress_SpawnAttachedHexEffect(CFortress *self, int32_t archIdx,
                                                               const int32_t *hex)
{
    CProjectileOrEffect *mgr = *(CProjectileOrEffect **)((uint8_t *)self + 0xe4);  // 0046dff0
    if (mgr == NULL)                                          // 0046dffb
        return;
    *(int32_t *)((uint8_t *)mgr + 0x14c) = hex[0];            // 0046e00b/0d
    *(int32_t *)((uint8_t *)mgr + 0x150) = hex[1];            // 0046e013/16
    const long double h0  = *(const int32_t *)((const uint8_t *)mgr + 0x14c);  // FILD 0046e01f
    const long double h1  = *(const int32_t *)((const uint8_t *)mgr + 0x150);  // FILD 0046e065
    const long double odd = (long double)(hex[1] & 1);        // 0046e01c AND / FILD [ESP+0x1c]
    const long double x = (odd * (long double)g_HexHalfW + h0 * (long double)kF_2_51)
                        - (long double)g_HexHalfW * (long double)kF_32;        // 0046e055/57
    const long double z = (long double)g_HexZ0 * (long double)kF_32
                        - h1 * (long double)g_HexRowZ;        // 0046e08c FSUBP
    ProjArchetype *arch = PROJ_ARCHETYPES + archIdx;          // 0046e07b..83 + 0046e0c2
    float height;
    if (arch->flags & 0x40000000u) {                          // 0046e08e TEST / 0046e098 JZ
        const int32_t cell = (uint32_t)hex[0] * 0x20u + (uint32_t)hex[1];   // 0046e0a0..a3
        height = *(const float *)((const uint8_t *)self + 0x6784 + (uint32_t)cell * 4u);  // 0046e0a6
    } else {
        height = 0.15f;                                       // 0046e0b3 bits 0x3e19999a
    }
    Vec3f pos;                                                // contiguous [x,y,z] block
    pos.x = (float)x;                                         // FSTP [ESP+0x8] 0046e061
    pos.y = height;                                           // FSTP/MOV [ESP+0xc]
    pos.z = (float)z;                                         // FSTP [ESP+0x10] 0046e094
    Proj_SpawnEffect(mgr, arch, &pos, self, 0);               // 0046e0cc CALL 0x00466e50
}
RE_REPLACE_SIG(0x0046dff0, Fortress_SpawnAttachedHexEffect, "src/game/projectile.cpp", "8b81e40000");

// 0x0046e0e0: thiscall(CFortress *self, uint32_t archFlagMask), RET 4 (c20400 at 0046e1a9).
// Body read IN FULL vs asm 0046e0e0..0046e1a9 THIS session. When the fortress is active
// (+0x4700) it walks its attached projectile/effect chain (+0xd4) and destroys every entry
// whose archetype flags(+0x04) fall in the mask: clear the reference in every fortress
// (0x00435f80, RET 4, walked from 0x00574c80), in the mission script VM (0x004bad50, RET 4),
// and in both attack targets (+0x130 source THEN +0x11c target - the asm order) of every
// object in the active combat list 0x005acc40, then unregister it on the network
// (0x00419f80, no args). Only AFTER that call are prev/next re-read (0046e165/68; EDX keeps
// `next` across the relink), the node is unlinked, and it is pushed onto the pool whose head
// pointer sits IN the node itself (+0xc = freeHead, 0046e17e..95) - the same link shape as
// Proj_DeactivateAndReturnToPool at the top of this file, with a different head field.
// Non-matching entries just step to +0x00. Self-tested (session 525) with the destroy-chain
// gates pinned: g_NetSession_574644 = 0 (0x00419f80 whole body is inside that gate, Ghidra
// 525), a zeroed script-VM buffer (0x004bad50 = compares +0x110/+0x114, array VM+0xe4[0..+0xe8)),
// fortress f+0x3d8c/+0x1b34/+0x1d4 = 0 (0x00435f80) and the 0x00444300 type==4/obj arms.
void __attribute__((thiscall)) Fortress_DestroyAttachedEffectsByMask(CFortress *self, uint32_t mask)
{
    if (self->isActive == 0)                                  // 0046e0e0/0e7/0e9
        return;
    CProjectileOrEffect *node = self->projList0d4;            // 0046e0ef
    if (node == NULL)                                         // 0046e0f7
        return;
    for (; node != NULL; ) {
        if ((node->arch->flags & mask) == 0) {                // 0046e103..0c
            node = node->next;                                // 0046e19c
            continue;
        }
        for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next)
            Fort_OnProjDestroyed(f, node);                    // 0046e11c..28 RET 4
        CScriptVM_ClearProjectileReferences(g_MissionScriptVM_5bdeac, node);  // 0046e12a/31
        for (CProjectileOrEffect *e = g_pObjListA_5acc40; e != NULL; e = e->next) {
            Target_OnEntityGone(&e->source, node);            // 0046e141 LEA [EDI+0x130]
            Target_OnEntityGone(&e->target, node);            // 0046e14d LEA [EDI+0x11c]
        }
        Proj_NetUnregister(node);                             // 0046e160 (RET, no args)
        CProjectileOrEffect *prev = node->prev;               // 0046e165 (AFTER the unregister)
        CProjectileOrEffect *next = node->next;               // 0046e168 (EDX kept through 98)
        if (prev != NULL)
            prev->next = next;                                // 0046e170 MOV [ECX],EAX
        if (next != NULL)
            next->prev = prev;                                // 0046e17b MOV [EAX+4],ECX
        CProjectileOrEffect **head = node->freeHead;          // 0046e17e (+0xc)
        node->next = *head;                                   // 0046e183
        *head = node;                                         // 0046e185
        node->prev = (CProjectileOrEffect *)node->freeHead;   // 0046e187/8a head var as node
        if (node->next != NULL)
            node->next->prev = node;                          // 0046e18d..95
        node = next;                                          // 0046e198 MOV ESI,EDX
    }
}
RE_REPLACE_SIG(0x0046e0e0, Fortress_DestroyAttachedEffectsByMask, "src/game/projectile.cpp", "8b81004700");

// 0x0046e500: thiscall(CFortress *self, float *pt), RET 4. In-place local->world transform of a
// 3-float point by the fortress heading (+0x20c) and position (+0x1fc/+0x294/+0x200) - the same
// operand structure as the Fort_LocalToWorld inline above (0x00466670 precedent, st_projectile.cpp:9).
// self-tested (300 random iterations, target 0x0046e500).
// 127i-24 (session 413): the original keeps TWO copies of each cos result and uses them at
// different terms (asm body read IN FULL via Ghidra disassembly this session). cos1: FSTP float
// [ESP+4] at 0046e52a, and EVERY use reloads that float slot (FMUL/FLD float [ESP+4] 0046e547/552)
// - the raw ST0 copy is never used. cos2: 0046e541 FST float [ESP+0x18] (reloaded rounded by
// 0046e55b FMUL float [ESP+0x18] for the pt[2] term) while the raw 80-bit ST0 is FMULed directly
// into the pt[0] term at 0046e54d. The second cos ARGUMENT is 80-bit until the single FSTP float
// at 0046e52f ([0x53c410]*[0x53c420] via FLD/FMUL 0046e512-18, FSUBP vs [ESI+0x20c] 0046e51e-26).
// x87expr.py quotes (THIS session):
//   0046e57a slot = (((ret_0046e532 * [EAX + 0x8]) + ([EAX] * slot[E-0x10])) + [ESI + 0x1fc])
//   0046e58c slot = ([EAX + 0x4] + [ESI + 0x294])
//   0046e596 slot = (((slot[E-0x10] * [EAX + 0x8]) - ([EAX] * slot[E+0x4])) + [ESI + 0x200])
// The distinction only bites under the diff_emulate harness: the stub for a float-returning
// callee writes ST0 = a DOUBLE ((h>>20 % 2000)/10.0 - 100.0) through FSLOT (diff_emulate.py:
// 1202-1204, TRAMP+0x400), so register-vs-slot copies differ; a plain `float c = FastMath_Cos(..)`
// does NOT round (GCC trusts the declared float ABI) and pt[2] came out 1 ULP off in the repro
// (0046e500.json: 1003ab98 orig 9252291f new 9252291e). In the real game FastMath_Cos returns an
// exact 32-bit table float, all copies coincide, behaviour is unchanged.
void __attribute__((thiscall)) Fortress_TransformLocalPointToWorld(CFortress *self, float *pt)
{
    // volatile slots: GCC fast-mode excess precision folds a (long double -> float -> long
    // double) round-trip into the identity (no -frounding-math), which left the harness's
    // unrounded ST0 double in the products; a volatile store+reload is the FSTP/FST +
    // FMUL/FLD float mem of the 1998 code (session 408/412 volatile-reload pattern).
    long double c80 = FastMath_Cos(self->heading);              // 0046e50d raw ST0 (never used raw)
    volatile float cslot = (float)c80;                          // 0046e52a FSTP float [ESP+4]
    float c = cslot;                                            // FLD/FMUL float [ESP+4] 0046e547/552
    long double s80 = FastMath_Cos(self->heading - kF_Pi * kF_Half); // 0046e532 raw ST0: pt[0] term 0046e54d
    volatile float sslot = (float)s80;                          // 0046e541 FST float [ESP+0x18]
    float s = sslot;                                            // FMUL float [ESP+0x18] 0046e55b: pt[2] term
    float x = pt[0], y = pt[1], z = pt[2];                      // 0046e53d/550/563 reads BEFORE the stores
    pt[0] = (float)((long double)z * s80 + (long double)x * (long double)c
                    + (long double)self->posX);                 // 0046e57a expression above
    pt[1] = y + self->posY;                                     // 0046e563/66/8c: one FADD, one FSTP float
    pt[2] = (float)((long double)c * (long double)z
                    - (long double)x * (long double)s
                    + (long double)self->posZ);                 // 0046e596 expression above
}
RE_REPLACE_SIG(0x0046e500, Fortress_TransformLocalPointToWorld, "src/game/projectile.cpp", "83ec10568b");

// 0x0053c4b4: bytes cd cc 4c 3f read with Ghidra read_memory THIS session = 0.8f. No repo name
// yet (globals.h stops at kF_1_512). NOTE a mislabel for the D-task list: globals.h:99 says
// kF_1_512 (0x0053c4ac) is "1/512", but its bytes 00 00 80 3b = 0x3b800000 = 1/256. The macro
// address is right, only the comment value is wrong; the jitter math below uses the macro.

// 0x0046e8f0: thiscall(CProjectile *self, int32_t count, int32_t archIdx, float radius,
// float dy, float d17c), RET 0x14 (c21400 at 0046ea6b; the thiscall ECX is saved with PUSH ECX
// at 0046e8f0 and POP ECX at 0046ea6a). Body read IN FULL vs asm 0046e8f0..0046ea6b THIS
// session. Spawns `count` sub-munitions of table index `archIdx` evenly around a circle in the
// XZ plane. Prologue (0046e8f1..14): step = (2*Pi)/count with FLD kF_Pi / FADD ST0,ST0 /
// FILD count / FDIVP / FSTP, and the loop angle (initial kF_Zero, 0x0053c42c) lives IN the
// count argument slot [E+0x04] - that slot is scratch for the original (also 0046e9bf below),
// and the division happens before the `count <= 0` test (TEST 0046e908 / JLE 0046e918).
// EBX = archIdx (0046e921), EBP = count. Per iteration (0046e927) g_ProjFree [0x005acc50] is
// re-read; when the pool is empty the whole spawn is skipped but angle and the counter still
// advance (JZ -> 0046ea53). The archetype address is PROJ_ARCHETYPES (0x005acc70) +
// archIdx*0x9C built by LEA 5x/SHL 3/SUB/SHL 2 (0046e935..47), then
// Proj_SpawnSubMunition(np, arch, self, &self->pos) (0046e94f, thiscall RET 0xc).
// Order of the velocity/gravity writes: np->vel.y(+0x158) = self->vel.y + dy (0046e954..5f),
// np->gravity(+0x17c) = self->gravity + d17c (0046e965..6f), np->vel.x =
// Cos(float(angle - Pi*Half)) * radius + self->vel.x (0046e975..9c, the sin-by-cos form),
// np->vel.z = Cos(angle) * radius + self->vel.z (0046e9a2..b1). Then THREE identical random
// jitter steps in the order +0x154, +0x158, +0x15c (0046e9b7..0046ea4d): r = Crt_Rand()
// (0x005283a0) SAR 7 (arithmetic), and v = v + (r * kF_1_512) * (v * kF_0_8) with the
// FADD re-reading v from memory and a single rounding at the store.
// Finally angle = float(angle + step) (0046ea53..5c, stored back to the slot) and DEC EBP/JNZ.
// Self-tested (session 525): Crt_Rand is DETERMINISTIC since f44a2659 (RE_NOTES "Q51 CRT
// nondeterminism caps are stale") - the old "hangs the self-test process" claim at
// st_projectile.cpp:322 predates that. np fixture = the session-522 0x00467380 spawn test
// with g_ProjFree pinned (0046e92f JZ arm both ways); x87expr THIS session quotes
// 0046e910/914/95f/96f/99c/9b1/9e5/ea19/ea4d/ea5c for step/angle/vel/gravity/jitter.
void __attribute__((thiscall)) Proj_SpawnRadialSubMunitions(CProjectile *self, int32_t count,
                                                            int32_t archIdx, float radius,
                                                            float dy, float d17c)
{
    volatile float angle = kF_Zero;                          // 0046e8f9 FLD [0x0053c42c]
    volatile float step = (float)(((long double)kF_Pi + (long double)kF_Pi)
                                  / (long double)count);     // 0046e8f1..10 (before the test)
    if (count <= 0)                                          // 0046e908 TEST / 0046e918 JLE
        return;
    for (int32_t n = count; n != 0; n--) {                   // 0046e925 MOV EBP,EAX / 0046ea5b
        CProjectile *np = g_ProjFree;                        // 0046e927 MOV ESI,[0x005acc50]
        if (np != NULL) {
            Proj_SpawnSubMunition(np, PROJ_ARCHETYPES + archIdx, self, &self->pos);  // 0046e94f
            np->vel.y = (float)((long double)self->vel.y + (long double)dy);       // 0046e954..5f
            np->gravity = (float)((long double)self->gravity + (long double)d17c); // 0046e965..6f
            np->vel.x = (float)((long double)FastMath_Cos((float)((long double)angle
                                 - (long double)kF_Pi * (long double)kF_Half))
                              * (long double)radius
                              + (long double)self->vel.x);   // 0046e975..9c (+0x154)
            np->vel.z = (float)((long double)FastMath_Cos(angle) * (long double)radius
                              + (long double)self->vel.z);   // 0046e9a2..b1 (+0x15c)
            static const uint32_t jitterOff[3] = { 0x154, 0x158, 0x15c };  // 0046e9b7/eb/1f
            for (int i = 0; i < 3; i++) {
                float *v = (float *)((uint8_t *)np + jitterOff[i]);
                const int32_t r = Crt_Rand() >> 7;           // 0046e9bc SAR EAX,0x7
                *v = (float)((long double)*v
                           + ((long double)r * (long double)kF_1_512)
                           * ((long double)*v * (long double)kF_0_8));
            }
        }
        angle = (float)((long double)angle + (long double)step);  // 0046ea53..5c
    }
}
RE_REPLACE_SIG(0x0046e8f0, Proj_SpawnRadialSubMunitions, "src/game/projectile.cpp", "51d90510c4");

// 0x0046ea70: thiscall(CProjectile *self, CFortress *fortress), RET 4. '<' warning registration:
// only for the guided weapon archetype (arch->modelId == 0x3c, byte [EAX+1] 0046ea70..); then the
// same append as the Fort_AddGuided inline (guided[8] +0x1b4, count +0x1d4, max 8, duplicate
// check), 0x467126/0x00467146 precedent from this file. fortress == NULL returns unchanged.
// self-tested (400 random iterations, target 0x0046ea70).
void __attribute__((thiscall)) Proj_RegisterIncomingWarning(CProjectile *self, CFortress *fortress)
{
    if (self->arch->modelId != 0x3c)                            // MOV EAX,[ECX+0x144]; CMP byte [EAX+1],0x3c
        return;
    if (fortress == NULL)
        return;
    Fort_AddGuided(fortress, self);
}
RE_REPLACE_SIG(0x0046ea70, Proj_RegisterIncomingWarning, "src/game/projectile.cpp", "8b81440100");

// 0x0046e1b0: thiscall(CFortress *self, uint32_t archFlagMask, const int32_t *hex), RET 8
// (c20800 at 0046e2a0). Body read IN FULL vs asm 0046e1b0..0046e2a0 THIS session. Identical to
// Fortress_DestroyAttachedEffectsByMask (above) except the extra match on the node's attached-hex
// pair: arch flags(+0x144->+0x04) & mask (0046e1de), THEN node+0x14c == hex[0] (0046e1e7..f1)
// and node+0x150 == hex[1] (0046e1f7..0202); any mismatch steps to +0x00 (0046e292).
// Fortresses 0046e212..21e (Fort_OnProjDestroyed RET 4), script VM 0046e220..27 (RET 4),
// effect list 0046e236..52 (+0x130 source THEN +0x11c target, 00444300 RET 4), Proj_NetUnregister
// 0046e254, prev/next read at 0046e25b/5e only AFTER that call, EDX = next kept across the relink
// (0046e262, re-read 0046e268), push onto the pool head stored IN the node at +0xc (0046e274..95,
// freeHead re-read at 0046e27d and node->next at 0046e283). Self-tested (session 525): the
// same pinned destroy-chain gates as the 0x0046e0e0 test, plus hex match/mismatch both ways.
void __attribute__((thiscall)) Fortress_DestroyAttachedHexEffectsByMask(
    CFortress *self, uint32_t mask, const int32_t *hex)
{
    if (self->isActive == 0)                                  // 0046e1b0..b9
        return;
    CProjectileOrEffect *node = self->projList0d4;            // 0046e1bf
    if (node == NULL)                                         // 0046e1c7
        return;
    for (; node != NULL; ) {
        if ((node->arch->flags & mask) == 0                   // 0046e1d8..e1
            || node->hexRow14c != hex[0]                      // 0046e1e7..f1
            || node->hexCol150 != hex[1])                     // 0046e1f7..0202
        {
            node = node->next;                                // 0046e292
            continue;
        }
        for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next)
            Fort_OnProjDestroyed(f, node);                    // 0046e212..28 RET 4
        CScriptVM_ClearProjectileReferences(g_MissionScriptVM_5bdeac, node);  // 0046e220..27
        for (CProjectileOrEffect *e = g_pObjListA_5acc40; e != NULL; e = e->next) {
            Target_OnEntityGone(&e->source, node);            // 0046e237 LEA [EDI+0x130]
            Target_OnEntityGone(&e->target, node);            // 0046e243 LEA [EDI+0x11c]
        }
        Proj_NetUnregister(node);                             // 0046e256 (plain RET)
        CProjectileOrEffect *prev = node->prev;               // 0046e25b (AFTER the unregister)
        CProjectileOrEffect *next = node->next;               // 0046e25e; EDX = next 0046e262
        if (prev != NULL)
            prev->next = next;                                // 0046e266
        if (next != NULL)
            next->prev = prev;                                // 0046e268..271 (re-reads node->next)
        CProjectileOrEffect **head = node->freeHead;          // 0046e274 (+0xc)
        node->next = *head;                                   // 0046e277/79
        *head = node;                                         // 0046e27b
        node->prev = (CProjectileOrEffect *)node->freeHead;   // 0046e27d/80 head var as node
        if (node->next != NULL)
            node->next->prev = node;                          // 0046e283..28b
        node = next;                                          // 0046e28e MOV ESI,EDX
    }
}
RE_REPLACE_SIG(0x0046e1b0, Fortress_DestroyAttachedHexEffectsByMask, "src/game/projectile.cpp", "8b81004700");

// 0x0046e2b0: thiscall(CFortress *self, uint32_t mask), RET 4 (c20400 at 0046e4fb). Body read
// IN FULL vs asm 0046e2b0..0046e4fb THIS session (the Ghidra C of the same range names the
// offsets). The detached twin of Fortress_DestroyAttachedEffectsByMask (0x0046e0e0): entries of
// the fortress chain (+0xd4) whose arch->flags(+0x144 -> +0x04) fall in `mask` AND that are not
// the fortress' own chain pointers proj1b0(+0x1b0)/proj1ac(+0x1ac) (0046e2e8/2f4) are turned
// into independent WORLD projectiles first, and only then is the attached original destroyed.
// Per entry (0046e2d5..): skip test, then take the head of the projectile pool [0x005acc50]
// (g_ProjFree, re-read every iteration at 0046e300/0046e4e7) and, when the pool is not empty
// (0046e308 -> 0046e460 otherwise): relink that free slot into its active list (0046e30e..3a =
// the Proj_RelinkToActive inline, activeHead +0x08), Proj_CopyStateFrom(np, node) (0046e340,
// rebuilt at 0x0046e5b0 below), clear np->ownerFort(+0x110)/np->sourceFort(+0x114) when they
// point at this fortress (0046e345..5b), hand the fortress to np->source(+0x130) FIRST and then
// np->target(+0x11c) through 0x00444230 (Target_OnFortGone, 0046e361..74).
// If np->parentMatrix(+0x50) == &self->matrix (fortress +0x2c, 0046e379..81) the copied point
// data is still fortress-local and must be brought to world: the +0x16c triple is converted
// inline here (0046e387..0046e42d: x = c*px + s*pz + posX(+0x1fc), y = py + posY(+0x294),
// z = (c*pz - s*px) + posZ(+0x200) with c = Cos(+0x20c), s = Cos(float(+0x20c - Pi*Half)),
// px/pz read before any store - the original keeps them in FPU registers), and the other three
// triples go through Fortress_TransformLocalPointToWorld (0x0046e500, rebuilt below): +0x160
// (prevPos), +0x1d4 (terrCheckPos), +0x1ec (fortCheckPos) at 0046e430/43c/44c; then
// parentMatrix = 0 (0046e451). In both paths np->attachedFort(+0x118) = 0 (0046e45a, reached
// around the matrix block but NOT when the pool was empty).
// The destroy tail is the same shape as 0x0046e0e0/0x0046e1b0: Fort_OnProjDestroyed over the
// fortress list (0046e46a..76), CScriptVM_ClearProjectileReferences (0046e478/7f),
// Target_OnEntityGone over the combat list 0x005acc40 (+0x130 then +0x11c, 0046e48e..a1),
// Proj_NetUnregister 0x00419f80 (0046e4ae), only then prev/next (0046e4b3/6) with EDX = next
// kept across the relink (0046e4ba), unlink, and push onto the pool head stored IN the node at
// +0xc (freeHead, re-read at 0046e4d5), step to EDX (0046e4e6). Self-tested (session 525): same
// pinned gates as 0x0046e0e0, the free-projectile np fixture (inline relink 0046e30e-33a = the
// st_setup_relink pattern) and node+0x100/+0x108 pinned 0 so the nested Proj_CopyStateFrom
// cannot malloc; the rotate/transform block (x87expr 0046e3fb/40f/421) runs on parentMatrix hits.
void __attribute__((thiscall)) Fortress_ConvertAttachedEffectsToWorldProjectiles(CFortress *self, uint32_t mask)
{
    if (self->isActive == 0)                                  // 0046e2ba..c0
        return;
    CProjectileOrEffect *node = self->projList0d4;            // 0046e2c6
    if (node == NULL)                                         // 0046e2cc..ce
        return;
    for (; node != NULL; ) {
        if ((node->arch->flags & mask) == 0                   // 0046e2d5..e2
            || node == self->proj1b0                          // 0046e2e8..ee (+0x1b0)
            || node == self->proj1ac)                         // 0046e2f4..fa (+0x1ac)
        {
            node = node->next;                                // 0046e4ea
            continue;
        }
        CProjectile *np = g_ProjFree;                         // 0046e300 MOV ESI,[0x005acc50]
        if (np != NULL) {
            Proj_RelinkToActive(np);                          // 0046e30e..0046e33a
            Proj_CopyStateFrom(np, node);                     // 0046e33d..40
            if (np->ownerFort == self)                        // 0046e345..4d
                np->ownerFort = NULL;
            if (np->sourceFort == self)                       // 0046e353..5b
                np->sourceFort = NULL;
            Target_OnFortGone(&np->source, self);             // 0046e361..68 (+0x130 first)
            Target_OnFortGone(&np->target, self);             // 0046e36d..74 (+0x11c)
            if (np->parentMatrix == self->matrix) {           // 0046e379..81 (+0x50 vs +0x2c)
                const float c = FastMath_Cos(self->heading);  // 0046e387..94
                const float s = FastMath_Cos((float)((long double)self->heading
                                   - (long double)kF_Pi * (long double)kF_Half));  // 0046e399..b9
                const float px = np->pos.x;                   // FMUL [EBX] 0046e3ca (read first)
                const float pz = np->pos.z;                   // FMUL [EBX+8] 0046e3d9
                const float py = np->pos.y;                   // FLD [EBX+4] 0046e3e4
                np->pos.x = (float)((long double)c * (long double)px
                                  + (long double)s * (long double)pz
                                  + (long double)self->posX); // 0046e3e2/ef, MOV [EAX] 0046e417
                np->pos.y = py + self->posY;                  // 0046e3e7 (+0x294), 0046e42a
                np->pos.z = (float)(((long double)c * (long double)pz
                                   - (long double)s * (long double)px)
                                  + (long double)self->posZ); // 0046e3f7/07, 0046e42d
                Fortress_TransformLocalPointToWorld(self, &np->prevPos.x);      // 0046e430 (+0x160)
                Fortress_TransformLocalPointToWorld(self, &np->terrCheckPos.x); // 0046e43c (+0x1d4)
                Fortress_TransformLocalPointToWorld(self, &np->fortCheckPos.x); // 0046e44c (+0x1ec)
                np->parentMatrix = NULL;                      // 0046e451
            }
            np->attachedFort = NULL;                          // 0046e45a (+0x118, both paths)
        }
        for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next)
            Fort_OnProjDestroyed(f, node);                    // 0046e46a..76 RET 4
        CScriptVM_ClearProjectileReferences(g_MissionScriptVM_5bdeac, node);  // 0046e478/7f
        for (CProjectileOrEffect *e = g_pObjListA_5acc40; e != NULL; e = e->next) {
            Target_OnEntityGone(&e->source, node);            // 0046e48f LEA [ESI+0x130]
            Target_OnEntityGone(&e->target, node);            // 0046e49b LEA [ESI+0x11c]
        }
        Proj_NetUnregister(node);                             // 0046e4ae (0x00419f80)
        CProjectileOrEffect *prev = node->prev;               // 0046e4b3
        CProjectileOrEffect *next = node->next;               // 0046e4b6; EDX = next 0046e4ba
        if (prev != NULL)
            prev->next = next;                                // 0046e4bc..be
        if (next != NULL)
            next->prev = prev;                                // 0046e4c0..c9 (re-reads +0x00)
        CProjectileOrEffect **head = node->freeHead;          // 0046e4cc (+0xc)
        node->next = *head;                                   // 0046e4cf..d1
        *head = node;                                         // 0046e4d3
        node->prev = (CProjectileOrEffect *)node->freeHead;   // 0046e4d5/d8 head var as node
        if (node->next != NULL)
            node->next->prev = node;                          // 0046e4db..e3
        node = next;                                          // 0046e4e6 MOV EDI,EDX
    }
}
RE_REPLACE_SIG(0x0046e2b0, Fortress_ConvertAttachedEffectsToWorldProjectiles, "src/game/projectile.cpp", "83ec145355");

#ifndef CRT_malloc // (msound.h defines the same token for 0x005230f0)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // PUSH n / CALL / ADD ESP,4 (0046e5e5..eb)
#endif

// 0x0046e5b0: thiscall(CProjectileOrEffect *dst, CProjectileOrEffect *src), RET 4 (c20400 at
// 0046e8ec). Body read IN FULL vs asm 0046e5b0..0046e8ec THIS session. Deep copy of the state:
// 0x3f dwords +0x10..+0x10C (REP MOVSD 0046e5c7), +0xE8 zeroed (0046e5c9, [EAX+0xd8] with
// EAX = dst+0x10), then the +0xfc buffer: BYTE count = 12 * [dst+0x100] (LEA 3n/SHL 2 0046e5d9,
// the 0-test is on the BYTE count -> a wrapping n gives NULL like the original), CRT_malloc
// 0x005230f0, copied from src+0xfc (MOVSD+MOVSB pair = bytes exactly). Same for the +0x104
// buffer with 4 * [dst+0x108] (0046e610..48). Then the field list below IN ASM ORDER (dword
// MOVs / LEA-based dword triples at +0x160, +0x1d4, +0x1ec, +0x16c, +0x154). Self-tested
// (session 525, body read vs pack asm): both heap counts pinned 0 -> the 0x005230f0 malloc
// arms take the NULL path (0046e5df/0e619), so no per-run pointer values are compared.
void __attribute__((thiscall)) Proj_CopyStateFrom(CProjectileOrEffect *self, CProjectileOrEffect *src)
{
    uint8_t *d = (uint8_t *)self;
    const uint8_t *s = (const uint8_t *)src;

    memcpy(d + 0x10, s + 0x10, 0x3f * 4);                 // 0046e5b9..c7 REP MOVSD ECX=0x3f
    *(int32_t *)(d + 0xe8) = 0;                           // 0046e5c9

    uint32_t n = *(uint32_t *)(d + 0x100);                // 0046e5d3 (dst copy == src copy)
    uint32_t bytes = n * 12u;                             // LEA [EAX+EAX*2]; SHL 2 0046e5d9/dc
    void *buf = (bytes == 0) ? NULL : CRT_malloc((size_t)bytes);  // 0046e5df..eb
    *(void **)(d + 0xfc) = buf;                           // 0046e5f0 (stores even NULL)
    if (buf != NULL)
        memcpy(buf, *(void **)(s + 0xfc), bytes);         // 0046e5f8..0e MOVSD+MOVSB = bytes

    uint32_t n2 = *(uint32_t *)(d + 0x108);               // 0046e610
    uint32_t bytes2 = n2 << 2;                            // SHL 2 0046e616, 0-test on bytes
    void *buf2 = (bytes2 == 0) ? NULL : CRT_malloc((size_t)bytes2);  // 0046e619..25
    *(void **)(d + 0x104) = buf2;                         // 0046e62a
    if (buf2 != NULL)
        memcpy(buf2, *(void **)(s + 0x104), bytes2);      // 0046e632..48

    // the single-dword / dword-run copies, exactly in asm order (0046e64a..0e8e4):
    *(uint32_t *)(d + 0x110) = *(const uint32_t *)(s + 0x110);   // 0046e64a
    *(uint32_t *)(d + 0x114) = *(const uint32_t *)(s + 0x114);   // 0046e65c
    memcpy(d + 0x130, s + 0x130, 5 * 4);                  // 0046e650..73 REP MOVSD ECX=5
    memcpy(d + 0x11c, s + 0x11c, 5 * 4);                  // 0046e675..86
    *(uint32_t *)(d + 0x144) = *(const uint32_t *)(s + 0x144);   // 0046e688
    *(uint32_t *)(d + 0x148) = *(const uint32_t *)(s + 0x148);   // 0046e694
    *(uint32_t *)(d + 0x14c) = *(const uint32_t *)(s + 0x14c);   // 0046e6a0
    *(uint32_t *)(d + 0x150) = *(const uint32_t *)(s + 0x150);   // 0046e6ac
    memcpy(d + 0x160, s + 0x160, 3 * 4);                  // 0046e6b2..d7 inline triple
    memcpy(d + 0x1d4, s + 0x1d4, 3 * 4);                  // 0046e6ce..f7
    memcpy(d + 0x1ec, s + 0x1ec, 3 * 4);                  // 0046e6fa..711
    *(uint32_t *)(d + 0x204) = *(const uint32_t *)(s + 0x204);   // 0046e714
    *(uint32_t *)(d + 0x1e0) = *(const uint32_t *)(s + 0x1e0);   // 0046e720
    *(uint32_t *)(d + 0x1e4) = *(const uint32_t *)(s + 0x1e4);   // 0046e72c
    *(uint32_t *)(d + 0x1e8) = *(const uint32_t *)(s + 0x1e8);   // 0046e738
    *(uint32_t *)(d + 0x1f8) = *(const uint32_t *)(s + 0x1f8);   // 0046e744
    *(uint32_t *)(d + 0x1fc) = *(const uint32_t *)(s + 0x1fc);   // 0046e750
    *(uint32_t *)(d + 0x200) = *(const uint32_t *)(s + 0x200);   // 0046e75c
    *(uint32_t *)(d + 0x208) = *(const uint32_t *)(s + 0x208);   // 0046e768
    *(uint32_t *)(d + 0x20c) = *(const uint32_t *)(s + 0x20c);   // 0046e774
    *(uint32_t *)(d + 0x210) = *(const uint32_t *)(s + 0x210);   // 0046e780
    memcpy(d + 0x16c, s + 0x16c, 3 * 4);                  // 0046e786..ab inline triple
    memcpy(d + 0x154, s + 0x154, 3 * 4);                  // 0046e7a2..c5
    *(uint32_t *)(d + 0x178) = *(const uint32_t *)(s + 0x178);   // 0046e7c8
    *(uint32_t *)(d + 0x184) = *(const uint32_t *)(s + 0x184);   // 0046e7d4
    *(uint32_t *)(d + 0x188) = *(const uint32_t *)(s + 0x188);   // 0046e7e0
    *(uint32_t *)(d + 0x18c) = *(const uint32_t *)(s + 0x18c);   // 0046e7ec
    *(uint32_t *)(d + 0x190) = *(const uint32_t *)(s + 0x190);   // 0046e7f8
    *(uint32_t *)(d + 0x194) = *(const uint32_t *)(s + 0x194);   // 0046e804
    *(uint32_t *)(d + 0x198) = *(const uint32_t *)(s + 0x198);   // 0046e810
    *(uint32_t *)(d + 0x19c) = *(const uint32_t *)(s + 0x19c);   // 0046e81c
    *(uint32_t *)(d + 0x1a0) = *(const uint32_t *)(s + 0x1a0);   // 0046e828
    *(uint32_t *)(d + 0x1ac) = *(const uint32_t *)(s + 0x1ac);   // 0046e834
    *(uint32_t *)(d + 0x1b0) = *(const uint32_t *)(s + 0x1b0);   // 0046e840
    *(uint32_t *)(d + 0x1b4) = *(const uint32_t *)(s + 0x1b4);   // 0046e84c
    *(uint32_t *)(d + 0x1b8) = *(const uint32_t *)(s + 0x1b8);   // 0046e858
    *(uint32_t *)(d + 0x1bc) = *(const uint32_t *)(s + 0x1bc);   // 0046e864
    *(uint32_t *)(d + 0x1c0) = *(const uint32_t *)(s + 0x1c0);   // 0046e870
    *(uint32_t *)(d + 0x1a4) = *(const uint32_t *)(s + 0x1a4);   // 0046e87c
    *(uint8_t *)(d + 0x10c) = *(const uint8_t *)(s + 0x10c);     // 0046e888/8e byte MOV CL
    *(uint32_t *)(d + 0x214) = *(const uint32_t *)(s + 0x214);   // 0046e894
    *(uint32_t *)(d + 0x218) = *(const uint32_t *)(s + 0x218);   // 0046e8a0
    *(uint32_t *)(d + 0x21c) = *(const uint32_t *)(s + 0x21c);   // 0046e8ac
    *(uint32_t *)(d + 0x220) = *(const uint32_t *)(s + 0x220);   // 0046e8b8
    *(uint32_t *)(d + 0x224) = *(const uint32_t *)(s + 0x224);   // 0046e8c4
    *(uint32_t *)(d + 0x228) = *(const uint32_t *)(s + 0x228);   // 0046e8d0
    *(uint32_t *)(d + 0x118) = *(const uint32_t *)(s + 0x118);   // 0046e8dc..e4 (after the pops)
}
RE_REPLACE_SIG(0x0046e5b0, Proj_CopyStateFrom, "src/game/projectile.cpp", "538bd9558b");

// ---- cursor parts of M069 (replies P069b/P069c): the hardware/software cursor state ----
// Table of 8 0x20-byte cursor definitions at 0x0054ac08 (read_memory THIS session: entry =
// hwFlag +0x00, filename ptr +0x04 (0x005455f4..), colorKey +0x08, hotspotX +0x0c,
// hotspotY +0x10, numFrames +0x14, frameDelayMs +0x18 (0x96=150), loaded sprite ptr +0x1c),
// entry count at 0x0054ad08 (= 8), animation marker string at 0x0054ad10 (".X" runs - see
// Cursor_RenderSoftwareCursor). g_pSoftwareCursorManager (0x00574be0) is named in input.h;
// the cursor manager trio is rebuilt in cursor.cpp (0x004e2270 / 0x004e24f0 / 0x004e2530),
// called here via RE_FUNC like menu.cpp:399 (A/B stays faithful if the cursor group is off).
#ifndef g_pSoftwareCursorManager
#endif
#ifndef CSoftwareCursorManager_DestroyCursorSprite
#define CSoftwareCursorManager_DestroyCursorSprite \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *), 0x004e24f0) // RET 4 (cursor.cpp:578)
#endif

// 0x0046ec70: cdecl, no args, plain RET (0046ecb3). Body read IN FULL vs asm 0046ec70..0046ecb3
// THIS session. Destroys the cached HARDWARE cursor sprites: skip when [0x0054ad08] <= 0
// (TEST/JLE 0046ec78); the manager pointer is loaded ONCE at 0046ec7c and refreshed only after
// a destroy call (0046ec98) - a skipped entry keeps the previous value. Walks the sprite-slot
// dword (entry+0x1c = 0x0054ac24, stride 0x20) for i < [0x0054ad08] (count re-read each
// iteration 0046eca4); slot != 0 && mgr != 0 -> CSoftwareCursorManager_DestroyCursorSprite
// (PUSH EAX / CALL 0x004e24f0 RET 4, ECX=mgr), then slot = 0 (0046ec9e). SELF-TESTED
// (M136q chunk 6, session 526) with g_pSoftwareCursorManager = 0 (the destroy callee frees
// heap + a DDraw surface); the table walk, the count gate/re-read and the slot zeroing are
// in the compared .data.
void __cdecl Cursor_DestroyHardwareCursors(void)
{
    if (g_CursorTableCount_54ad08 <= 0)                       // 0046ec70..7a
        return;
    void *mgr = g_pSoftwareCursorManager;                     // 0046ec7c
    for (int32_t i = 0; i < g_CursorTableCount_54ad08; ++i) { // 0046eca4..af (count re-read)
        int32_t *slot = (int32_t *)((char *)g_p_54ac24 + (uintptr_t)i * 0x20); // g_p_54ac24 = 0x0054ac24, stride 0x20 (D11)
        if (*slot != 0 && mgr != NULL) {                      // 0046ec8a..90
            CSoftwareCursorManager_DestroyCursorSprite(mgr, (void *)(uintptr_t)*slot); // 0046ec92/93
            mgr = g_pSoftwareCursorManager;                   // 0046ec98
            *slot = 0;                                        // 0046ec9e
        }
    }
}
RE_REPLACE_SIG(0x0046ec70, Cursor_DestroyHardwareCursors, "src/game/projectile.cpp", "a108ad5400");

// Entry of the 8-cursor hardware table at 0x0054ac08; field roles confirmed by the 0046ecc0
// CALL 0x004e2270 push order (0046ed49..60) against the CSoftwareCursorManager_LoadAnimatedCursor
// prototype (cursor.h:265: filename, colorKey, numFrames, frameDelayMs, hotspotX, hotspotY) and
// by the table constants read via Ghidra read_memory THIS session (delay 0x96 = 150 ms etc.).
struct SCursorTableEntry {
    int32_t hwFlag;                    // +0x00 !=0 -> use the hardware sprite path
    const char *filename;              // +0x04 .cur name (0x005455xx strings)
    uint32_t colorKey;                 // +0x08
    int32_t hotspotX;                  // +0x0c
    int32_t hotspotY;                  // +0x10
    int32_t numFrames;                 // +0x14
    int32_t frameDelayMs;              // +0x18
    void *sprite;                      // +0x1c CCursorSprite * from 0x004e2270, 0 = unloaded
};
static_assert(sizeof(SCursorTableEntry) == 0x20, "SCursorTableEntry size");
#ifndef g_bManagerSpriteSet_5b1230
#endif
#ifndef g_SpriteBase
#endif
// roles settled when 0x0046f0d0 was rebuilt (I52 chunk 3): its body pairs ECX with
// desc->hotX (+0x0c) and EDX with desc->hotY (+0x0e), and 0046ed90 passes
// ECX = [0x5b7874], EDX = [0x5b7878] -> 5b7874 = destination X, 5b7878 = destination Y.

// Sprite descriptor read by Sprite_BlitHardwareSurface 0x0046f0d0 (stride in table B is 0x1c,
// desc itself 0x18; word fields per the 0x0046f0b0 asm below).
struct SpriteBlitDesc {
    int16_t x;                         // +0x00 (used as blit arg1 by 0x0046f0b0)
    int16_t y;                         // +0x02
    int16_t srcX;                      // +0x04
    int16_t srcY;                      // +0x06
    int16_t w;                         // +0x08
    int16_t h;                         // +0x0a
    int16_t hotX;                      // +0x0c
    int16_t hotY;                      // +0x0e
    void *pixA;                        // +0x10
    void *pixB;                        // +0x14
};
static_assert(sizeof(SpriteBlitDesc) == 0x18, "SpriteBlitDesc size");
// 0x0046f0d0: fastcall(ECX/EDX = two dwords, then 4 stack args), no caller cleanup at the
// sites in THIS file (0046ee0e, 0046f0cb) -> callee pops 0x10; args after the registers are
// (desc, clip rect, flag, dirty), pushed 2,1,clip,desc at 0046ede3..07.
// I52 chunk 3: 0x0046f0d0 itself is RE_REPLACE'd at the bottom of this file; declaration
// so the two callers above (0046ee0e, 0046f0cb) reach the rebuilt version.
void __attribute__((fastcall)) Sprite_BlitHardwareSurface(int32_t x, int32_t y, SpriteBlitDesc *desc,
                                                          int32_t *clip, int32_t bltFlag, int32_t dirty);
#ifndef CSoftwareCursorManager_SetActiveCursorSprite
#define CSoftwareCursorManager_SetActiveCursorSprite \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *), 0x004e2530) // RET 4 (cursor.cpp:593)
#endif
#ifndef CSoftwareCursorManager_LoadAnimatedCursor
#define CSoftwareCursorManager_LoadAnimatedCursor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, uint32_t, int32_t, int32_t, int32_t, int32_t), 0x004e2270) // RET 0x18 (cursor.cpp:487)
#endif

// 0x0046ecc0: thiscall-style (ECX = cursor index), plain RET (0046ed80). Body read IN FULL vs asm
// 0046ecc0..0046ed80 THIS session. (Canonical name: the RE_FUNC macros at explore.cpp:638 /
// world_editor.cpp:135 already call it Cursor_SetActiveCursor; 42 call sites.)
// Same index and dirty flag 0x5b1230 clear -> 0046ed78. Else: mgr = [0x574be0] (0046ecd9),
// active = idx (0046ecdf); hw = mgr != 0 && idx < [0x54ad08] (signed JGE 0046ecef) &&
// entry.hwFlag(+0x00) != 0 (0046ecf6) -> [0x5b1aa0] (0046ed0b).
// SOFTWARE path (hw==0): SetActiveCursorSprite(mgr, 0) when mgr (PUSH EAX=0 0046ed16); then
// EDX re-reads [0x5b1a84] (0046ed1c) BEFORE [0x5b1230]=0 (0046ed24); anim = byte
// [0x5b1a68+active] zero-extended (XOR ECX / MOV CL 0046ed2b/31); RET.
// HARDWARE path: e = table+idx*0x20 (0046ed39/3c, mgr != 0 and idx in range are guaranteed by
// the hw test); when e->sprite(+0x1c) == 0 create it: pushes [E+0x10],[E+0xc],[E+0x18],
// [E+0x14],[E+0x8],[E+0x4] (0046ed49..60 = hotspotY,hotspotX,delay,frames,colorKey,filename ->
// LoadAnimatedCursor 6 args, RET 0x18), store EAX into e->sprite (0046ed66) and RE-READ
// mgr from [0x00574be0] (0046ed69). SetActiveCursorSprite(mgr, e->sprite) (0046ed6f..73);
// [0x5b1230] = 0. SELF-TESTED (M136q chunk 6, session 526) with g_pSoftwareCursorManager = 0:
// the same-index early return, the idx/count gate and the software tail (active/hw/anim/flag
// stores, anim byte from [0x005b1a68+active]) all get compared; the hardware block stays
// pinned because 0x004e2270 loads LBM/bitmap surfaces on the device and 0x004e2530 reallocates
// the manager's save-under surfaces.
void __attribute__((thiscall)) Cursor_SetActiveCursor(int32_t idx)
{
    if (g_nCursorActive_5b1a84 == idx && g_bManagerSpriteSet_5b1230 == 0)  // 0046ecc0..d3
    {
        g_bManagerSpriteSet_5b1230 = 0;                                    // 0046ed78
        return;
    }
    void *mgr = g_pSoftwareCursorManager;                                  // 0046ecd9
    g_nCursorActive_5b1a84 = idx;                                          // 0046ecdf

    int32_t hw = 0;                                                        // 0046ece5..07
    if (mgr != NULL && idx < g_CursorTableCount_54ad08
        && g_pCursorTable_54ac08[idx].hwFlag != 0)
        hw = 1;
    g_nCursorHW_5b1aa0 = hw;                                               // 0046ed0b

    if (hw == 0) {
        if (mgr != NULL)
            CSoftwareCursorManager_SetActiveCursorSprite(mgr, NULL);       // 0046ed16 PUSH EAX(=0)
        int32_t act = g_nCursorActive_5b1a84;                              // 0046ed1c re-read
        g_bManagerSpriteSet_5b1230 = 0;                                    // 0046ed24
        g_nCursorAnim_5b1a7c = g_abCursorAnimStart_5b1a68[act];            // 0046ed2b/31 byte
        return;                                                            // 0046ed37/38
    }

    SCursorTableEntry *e = &g_pCursorTable_54ac08[idx];                    // 0046ed39/3c
    if (e->sprite == 0) {                                                  // 0046ed42/45
        e->sprite = CSoftwareCursorManager_LoadAnimatedCursor(
            mgr, e->filename, e->colorKey, e->numFrames,
            e->frameDelayMs, e->hotspotX, e->hotspotY);                    // 0046ed49..66
        mgr = g_pSoftwareCursorManager;                                    // 0046ed69
    }
    CSoftwareCursorManager_SetActiveCursorSprite(mgr, e->sprite);          // 0046ed6f..73
    g_bManagerSpriteSet_5b1230 = 0;                                        // 0046ed78
}
RE_REPLACE_SIG(0x0046ecc0, Cursor_SetActiveCursor, "src/game/projectile.cpp", "a1841a5b00");

// 0x0046ed90: cdecl, no args, plain RET (0046ee13). Body read IN FULL vs asm 0046ed90..0046ee13
// THIS session. Advances the software cursor animation and blits the current frame; does nothing
// when the hardware path is active ([0x5b1aa0] != 0, 0046ed90..97). ticks = [0x5b1a4c]-1 is
// STORED before the sign test (0046ed9f..a6) and the frame advances when it reaches <= 0:
// anim = [0x5b1a7c]+1 (INC after load), ticks reset to [0x5b1a80] (store BEFORE the marker test,
// 0046edb4), anim stored (0046edba), and when marks[anim] == 'X' (CMP byte 0x58 0046edbf) anim
// restarts at byte [0x5b1a68+active] (0046edc8..d5). The blit (0046eddb..0e) always runs after:
// frame = byte marks[[0x5b1a7c]] (zero-extended, re-read after any advance), desc =
// [0x5b1a8c] (g_SpriteBase) + frame*7*4 = frame*0x1c (SHL 3 / SUB / LEA *4 0046edf4..fe),
// ECX = [0x5b7874], EDX = [0x5b7878] loaded around the desc PUSH (0046ee01..08), stack args
// clip 0x005b3f98, 1, 2 (pushed 2,1,clip,desc 0046ede3..07) -> Sprite_BlitHardwareSurface
// (fastcall, callee pops 0x10, no ADD ESP here). SELF-TESTED (M136q chunk 6, session 526):
// st_projectile.cpp arms it with g_SpriteBase = a fake sheet and the 0x0046f0d0 fixture
// (fake back buffer + mock Blt), so the tick/anim/'X'-wrap globals and the blit args are
// all compared. Table extents matter: g_abCursorAnimStart_5b1a68 is ONE BYTE PER CURSOR
// ([0x0054ad08] = 8) and the cursor state globals sit right behind it (0x5b1a7c/0x5b1a80/
// 0x5b1a84/0x5b1a8c/0x5b1aa0); marks[] holds bytes through 0x0054ad3a and a word table
// (0x18,0x11,0x10,0x0f,0x07,0x07) begins at 0x0054ad43 (Ghidra read_memory 0x0054ad08).
void __cdecl Cursor_RenderSoftwareCursor(void)
{
    if (g_nCursorHW_5b1aa0 != 0)                                        // 0046ed90..97
        return;

    int32_t t = g_nCursorTicks_5b1a4c - 1;                              // 0046ed99..9e
    g_nCursorTicks_5b1a4c = t;                                          // 0046eda1 (before test)
    if (t <= 0) {                                                       // JG 0046eda6 skips
        int32_t anim = g_nCursorAnim_5b1a7c + 1;                        // 0046eda8..b3
        g_nCursorTicks_5b1a4c = g_nCursorPeriod_5b1a80;                 // 0046edb4
        g_nCursorAnim_5b1a7c = anim;                                    // 0046edba
        if (g_abCursorAnimMarks_54ad10[anim] == 'X')                    // 0046edbf/edc6
            g_nCursorAnim_5b1a7c =                                      // 0046edc8..d5
                g_abCursorAnimStart_5b1a68[g_nCursorActive_5b1a84];
    }

    int32_t frame = g_abCursorAnimMarks_54ad10[g_nCursorAnim_5b1a7c];   // 0046eddb..edf2 MOV AL
    SpriteBlitDesc *desc =
        (SpriteBlitDesc *)((uint8_t *)g_SpriteBase + (uint32_t)frame * 0x1c); // 0046edf4..fe
    Sprite_BlitHardwareSurface(g_CursorX_5b7874, g_CursorY_5b7878, desc,
                               (int32_t *)g_ScreenClipRect_5b3f98, 1, 2); // 0046ee01..0e (view, D11)
}
RE_REPLACE_SIG(0x0046ed90, Cursor_RenderSoftwareCursor, "src/game/projectile.cpp", "a1a01a5b00");

// 0x0046f0b0: fastcall(SpriteBlitDesc *sprite in ECX, int32_t *clip in EDX, a, b on stack),
// RET 8 (c20800 at 0046f0c8). Body read IN FULL vs asm 0046f0b0..0046f0cf THIS session (27 B).
// Pure forwarder to Sprite_BlitHardwareSurface: pushes the two stack args ([ESP+8] then the
// shifted [ESP+8] = the original [ESP+4]), pushes EDX (clip) and ECX (desc), and moves the
// desc's word fields sign-extended into the register args: MOVSX EDX,[ECX+0x02] (y, 0046f0bb,
// BEFORE ECX is overwritten) and MOVSX ECX,[ECX] (x, 0046f0c0). SELF-TESTED (M136q chunk 6,
// session 526): the mock Blt of the 0x0046f0d0 fixture records the forwarded x/y/clip/desc/a,b.
void __attribute__((fastcall)) Sprite_BlitHardwareWrapper(SpriteBlitDesc *sprite, int32_t *clip,
                                                          int32_t a, int32_t b)
{
    Sprite_BlitHardwareSurface(sprite->x, sprite->y, sprite, clip, a, b);
}
RE_REPLACE_SIG(0x0046f0b0, Sprite_BlitHardwareWrapper, "src/game/projectile.cpp", "8b44240850");

// ===========================================================================
// I52 chunk 3 (P069d/P069e_prep, session 274): the hardware sprite blit body
// 0x0046f0d0, the beam records 0x00470a70 / 0x00470a90 / 0x00470ad0 and the
// bitmap-font init 0x004715f0 / 0x00471650.
// ===========================================================================

// 0x00574afc: gate of the odd-x pixel-buffer swap in Sprite_BlitHardwareSurface.

// 0x0047df70: dirty-rect add on the HUD state block [0x005b6dfc] (g_HudState_5b6dfc,
// globals.h:799): thiscall + 6 stack dwords, RET 0x18. Arg order per the call site in
// the 0x0046f0d0 body below.
#ifndef HudState_AddDirtyRect
#define HudState_AddDirtyRect \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t), 0x0047df70)
#endif

// 0x0046f0d0: fastcall(ECX = dest x, EDX = dest y; stack desc, clip[4], bltFlag, dirty),
// RET 0x10 (no caller cleanup at the sites 0046ee0e / 0046f0cb). It blits the back-buffer
// surface [0x005fe230] (g_pBackBuffer_5fe230, globals.h:1424) through its vtable -
// SELF-TESTED since M136q chunk 6 (session 526): a fake surface whose slot +0x14 is a mock
// Blt (stdcall, pops 0x18) that records its args and both RECT contents into its own
// st.buf, plus a fake HUD block for the 0x0047df70 dirty-rect call (which runs as ORIGINAL
// code in the self-test, list/counts at +0x13d4..+0x13e0 kept merge-neutral). Clips the desc rectangle to the clip rect, swaps to the second
// pixel buffer when x is odd under the [0x574afc] gate (TEST BL,0x1 + AND ~1,
// 0046f10d..115), marks the destination rect dirty on the HUD state block (pushes
// xLeft,yTop,w,h,dirty,1 with ECX=[0x5b6dfc] at 0046f19d..a4), then SetRect twice
// through the import pointer [0x00600730] and surface->Blt (CALL [EDX+0x14] = vtable
// slot 5, callee pops 24, DDBLTFX = 0). Flags built by NEG/SBB: (bltFlag ? 0x8000:0)
// + 0x1000000 (0046f1e4..ef). Body checked IN FULL vs asm 0046f0d0..0046f212
// (session 274).
void __attribute__((fastcall)) Sprite_BlitHardwareSurface(int32_t x, int32_t y, SpriteBlitDesc *desc,
                                                          int32_t *clip, int32_t bltFlag, int32_t dirty)
{
    int32_t xLeft = x - (int32_t)desc->hotX;                    // dest - hotspot
    int32_t yTop  = y - (int32_t)desc->hotY;
    int32_t srcX  = (int32_t)desc->srcX;
    int32_t srcY  = (int32_t)desc->srcY;
    int32_t w = (int32_t)desc->w;
    int32_t h = (int32_t)desc->h;

    void *pix = desc->pixA;                                     // +0x10
    if (g_ClipEnabled_574afc != 0 && (xLeft & 1)) {             // [0x574afc] gate, odd test
        pix = desc->pixB;                                       // +0x14
        xLeft &= ~1;                                            // snap down to even
    }

    if (yTop < clip[1]) {                                       // clip top
        srcY += clip[1] - yTop;
        h    += yTop - clip[1];
        yTop  = clip[1];
    }
    if (xLeft < clip[0]) {                                      // clip left
        srcX += clip[0] - xLeft;
        w    += xLeft - clip[0];
        xLeft = clip[0];
    }
    if (yTop + h > clip[3])                                     // clip bottom
        h = clip[3] - yTop;
    if (xLeft + w > clip[2])                                    // clip right
        w = clip[2] - xLeft;

    if (h > 0 && w > 0) {
        if (dirty != 0)
            HudState_AddDirtyRect(g_HudState_5b6dfc, xLeft, yTop, w, h, dirty, 1);
        RECT dst, src;
        SetRect(&dst, xLeft, yTop, xLeft + w, yTop + h);
        SetRect(&src, srcX, srcY, srcX + w, srcY + h);
        void *srcSurf = *(void **)((uint8_t *)pix + 0x1c);      // surface inside the pixel buffer
        uint32_t flags = 0x1000000u + (bltFlag != 0 ? 0x8000u : 0u);
        void *surf = g_pBackBuffer_5fe230;
        typedef long (__stdcall *BltFn)(void *, RECT *, void *, RECT *, uint32_t, void *);
        ((BltFn)(*(void ***)surf)[5])(surf, &dst, srcSurf, &src, flags, NULL);
    }
}
RE_REPLACE_SIG(0x0046f0d0, Sprite_BlitHardwareSurface, "src/game/projectile.cpp", "83ec288b44");

// ===========================================================================
// I52 chunk 5 (M069_reply_s2): the 16-bit software blitters and the sprite-sheet
// binder - 0x0046f8e0, 0x004704c0, 0x00470750.
// ===========================================================================

// Clip rectangle passed to every software blitter. The game-wide default lives at
// 0x005b3f98 (scriptvm.cpp kConsoleClipRect_5b3f98 / world_editor.cpp k_ClipRect_5b3f98
// are TU-local views of that slot); GraphicsEngine_Init 0x00470d20 fills it.
struct BlitClipRect {
    int32_t left;      // +0x00
    int32_t top;       // +0x04
    int32_t right;     // +0x08
    int32_t bottom;    // +0x0c
};
static_assert(sizeof(BlitClipRect) == 0x10, "BlitClipRect size");
static_assert(offsetof(BlitClipRect, top) == 0x04, "BlitClipRect::top");
static_assert(offsetof(BlitClipRect, right) == 0x08, "BlitClipRect::right");
static_assert(offsetof(BlitClipRect, bottom) == 0x0c, "BlitClipRect::bottom");

// A loaded .LBM artwork sheet, 0x24 bytes: the 8-bit atlas and its palette, the per-row
// pointer tables of both pixel forms, and the surface. sprite_restore.cpp:9 records the
// same object from the image loader 0x00476b10 ("surface at obj+0x1c when word obj+0x20
// == 1"), which is the +0x1c/+0x20 pair here.
struct BlitSheet {
    int16_t  width;      // +0x00 atlas width in pixels (row stride of `atlas`)
    uint8_t  unk_02[2];
    uint8_t *atlas;      // +0x04 8-bit pixels, row-major (GraphicsEngine_Init reads palette
                         //      index strips out of this)
    uint8_t  unk_08[4];
    uint8_t *palette;    // +0x0c 256 entries, 3 bytes each (GraphicsEngine_Init packs it
                         //      into the 256-word 16-bit palette table at 0x005b3fb8)
    uint8_t  unk_10[4];
    uint8_t **rows8;     // +0x14 row pointers into `atlas` (8-bit blitters)
    uint16_t **rows16;   // +0x18 row pointers of the 16-bit copy (16-bit blitters)
    void    *surface;    // +0x1c IDirectDrawSurface* filled by 0x00476b10
    uint8_t  unk_20[4];
};
static_assert(sizeof(BlitSheet) == 0x24, "BlitSheet size");
static_assert(offsetof(BlitSheet, atlas) == 0x04, "BlitSheet::atlas");
static_assert(offsetof(BlitSheet, palette) == 0x0c, "BlitSheet::palette");
static_assert(offsetof(BlitSheet, rows8) == 0x14, "BlitSheet::rows8");
static_assert(offsetof(BlitSheet, rows16) == 0x18, "BlitSheet::rows16");
static_assert(offsetof(BlitSheet, surface) == 0x1c, "BlitSheet::surface");

// One entry of the three sprite layout tables (stride 0x1c, see the tables below): the
// 0x18 SpriteBlitDesc of 0x0046f0d0 plus two sheet-selector bytes at +0x18/+0x19.
// SpriteManager_BindSpriteSheetPointers 0x00470750 (asm checked IN FULL THIS session,
// 004707a5..004709c7) reads those bytes MOVSX-ed and stores the resolved sheet pointers
// at +0x10/+0x14, i.e. into SpriteBlitDesc::pixA/pixB.
struct SpriteLayoutEntry {
    SpriteBlitDesc desc;   // +0x00 x, y, srcX, srcY, w, h, hotX, hotY, pixA, pixB
    int8_t  selA;          // +0x18 0..6 = a loaded sheet; any other value leaves +0x10
    int8_t  selB;          // +0x19                          ... leaves +0x14 alone
    int16_t unk_1a;        // +0x1a
};
static_assert(sizeof(SpriteLayoutEntry) == 0x1c, "SpriteLayoutEntry size");
static_assert(offsetof(SpriteLayoutEntry, selA) == 0x18, "SpriteLayoutEntry::selA");
static_assert(offsetof(SpriteLayoutEntry, selB) == 0x19, "SpriteLayoutEntry::selB");

// The software blitters' destination frame (row table + row length in pixels + bits).
// 0x005b8a08 is globals.h:956 g_BackBufferBits (the back-buffer lock lpSurface).
#ifndef g_BackBufferBits
#endif
#define g_FrameBits_5b8a08      ((uint8_t *)(uintptr_t)g_BackBufferBits)
#ifndef g_pUiLayoutData_5b1a5c
#endif
#ifndef g_pHudAnchors_5b1a50
#endif

// 0x0046f8e0: fastcall(ECX = destination x, EDX = destination y) then nine stack args
// (w, h, ox, oy, maskX, maskY, tile, clip, colorKey), RET 0x24. Fills the destination
// rectangle, clipped to `clip`, with a wrapping tile pattern taken from the 16-bit rows
// of the sheet bound into `tile`; the pattern index is taken from the ORIGINAL x/y with
// the ox/oy phase, so the pattern stays aligned to the screen, not to the clipped rect.
// colorKey != 0 skips source pixels that are 0 (transparent); colorKey == 0 also writes
// them. The tile repeats with period (maskX+1, maskY+1) pixels.
void __attribute__((fastcall)) Sprite_TileBlit16Bit(int32_t x, int32_t y, int32_t w, int32_t h,
                                                    int32_t ox, int32_t oy, int32_t maskX,
                                                    int32_t maskY, const SpriteLayoutEntry *tile,
                                                    const BlitClipRect *clip, int32_t colorKey)
{
    int32_t srcY = (int32_t)tile->desc.srcY;   // source offset inside the sheet
    int32_t srcX = (int32_t)tile->desc.srcX;
    int32_t dy = y;
    int32_t dx = x;

    if (y < clip->top) {                       // move the top edge in, advance the phase
        dy = clip->top;
        oy += clip->top - y;
        h += y - clip->top;
    }
    if (x < clip->left) {
        dx = clip->left;
        ox += clip->left - x;
        w += x - clip->left;
    }
    if (dy + h > clip->bottom)
        h = clip->bottom - dy;
    if (dx + w > clip->right)
        w = clip->right - dx;

    int32_t tx = (x - ox) & maskX;             // pattern phase of the ORIGINAL origin
    int32_t ty = (y - oy) & maskY;

    if (h <= 0)
        return;
    if (w <= 0)
        return;

    const BlitSheet *sheet = (const BlitSheet *)tile->desc.pixA;
    int32_t skip = g_FrameWidth_5b3f90 - w;    // end-of-row advance in the frame
    uint16_t *d =
        (uint16_t *)(g_FrameBits_5b8a08 + (uint32_t)((g_RowStartTable_5b9a38[dy] + dx) * 2));
    int32_t rows = h;

    if (colorKey != 0) {
        do {
            const uint16_t *s = sheet->rows16[srcY + ty];
            int32_t t = tx;
            int32_t cnt = w;
            do {
                uint16_t p = s[srcX + t];
                if (p != 0)
                    *d = p;
                d++;
                t++;
                t &= maskX;
                cnt--;
            } while (cnt != 0);
            d += skip;
            ty = (ty + 1) & maskY;
            rows--;
        } while (rows != 0);
    } else {
        do {
            const uint16_t *s = sheet->rows16[srcY + ty];
            int32_t t = tx;
            int32_t cnt = w;
            do {
                uint16_t p = s[srcX + t];
                *d = p;
                d++;
                t++;
                t &= maskX;
                cnt--;
            } while (cnt != 0);
            d += skip;
            ty = (ty + 1) & maskY;
            rows--;
        } while (rows != 0);
    }
}
RE_REPLACE_SIG(0x0046f8e0, Sprite_TileBlit16Bit, "src/game/projectile.cpp", "83ec105355");

// 0x004704c0: fastcall(ECX = destination x, EDX = destination y) then four stack args
// (sprite, mask sprite, clip, colorKey), RET 0x10. Blits the sprite's hotX/hotY-anchored
// rectangle from the 16-bit rows of its sheet into the frame, but only where the 8-bit
// mask sprite covers the destination pixel. colorKey != 0 skips zero source pixels.
// The mask is placed in DESTINATION coordinates (mask->desc.x/y) and read from its own
// sheet's 8-bit rows at srcX/srcY.
void __attribute__((fastcall)) Sprite_MaskedBlit16Bit(int32_t x, int32_t y,
                                                      const SpriteLayoutEntry *spr,
                                                      const SpriteLayoutEntry *mask,
                                                      const BlitClipRect *clip, int32_t colorKey)
{
    int32_t dy = y - (int32_t)spr->desc.hotY;
    int32_t dx = x - (int32_t)spr->desc.hotX;
    int32_t sy = (int32_t)spr->desc.srcY;
    int32_t sx = (int32_t)spr->desc.srcX;
    int32_t w = (int32_t)spr->desc.w;
    int32_t h = (int32_t)spr->desc.h;

    if (dy < clip->top) {
        sy += clip->top - dy;
        h += dy - clip->top;
        dy = clip->top;
    }
    if (dx < clip->left) {
        sx += clip->left - dx;
        w += dx - clip->left;
        dx = clip->left;
    }
    if (h + dy > clip->bottom)
        h = clip->bottom - dy;
    if (w + dx > clip->right)
        w = clip->right - dx;

    if (h <= 0)
        return;
    if (w <= 0)
        return;

    const BlitSheet *sh = (const BlitSheet *)spr->desc.pixA;
    const BlitSheet *ms = (const BlitSheet *)mask->desc.pixA;
    int32_t srcSkip = (int32_t)sh->width - w;
    int32_t dstSkip = g_FrameWidth_5b3f90 - w;
    const uint16_t *s = sh->rows16[sy] + sx;
    uint16_t *d =
        (uint16_t *)(g_FrameBits_5b8a08 + (uint32_t)((g_RowStartTable_5b9a38[dy] + dx) * 2));
    int32_t cy = dy;
    int32_t rows = h;

    const int32_t maskX0 = (int32_t)mask->desc.x;
    const int32_t maskY0 = (int32_t)mask->desc.y;
    const int32_t maskW = (int32_t)mask->desc.w;
    const int32_t maskH = (int32_t)mask->desc.h;
    const int32_t maskSrcX = (int32_t)mask->desc.srcX;
    const int32_t maskSrcY = (int32_t)mask->desc.srcY;

    do {
        int32_t cx = dx;
        int32_t cnt = w;
        do {
            if (colorKey == 0 || *s != 0) {
                if (cx >= maskX0 && cx < maskX0 + maskW) {
                    if (cy >= maskY0 && cy < maskY0 + maskH) {
                        const uint8_t *mrow = ms->rows8[maskSrcY + cy - maskY0];
                        if (mrow[maskSrcX + cx - maskX0] != 0)
                            *d = *s;
                    }
                }
            }
            s++;
            d++;
            cx++;
            cnt--;
        } while (cnt != 0);
        d += dstSkip;
        cy++;
        s += srcSkip;
        rows--;
    } while (rows != 0);
}
RE_REPLACE_SIG(0x004704c0, Sprite_MaskedBlit16Bit, "src/game/projectile.cpp", "83ec148b44");

// ---- 0x00470750: the three sprite layout tables and the sheet slots they bind to ----
// The tables are the same three pointers resolution.cpp Res_LayoutSelect (0x00477b80)
// picks per resolution and stores in globals.h:779-781:
//   g_SpriteBase          0x005b1a8c  table "B", 0x9a0  bytes (88 entries)
//   g_pUiLayoutData_5b1a5c 0x005b1a5c table "A", 0x1b90 bytes (252 entries)
//   g_pHudAnchors_5b1a50   0x005b1a50 table "C", 0x888  bytes (123 entries)
// Selector -> sheet slot, from the 004707af/00470800 jump tables (read IN FULL THIS
// session); the .lbm each slot holds is loaded by GraphicsEngine_Init 0x00470d20.
#ifndef g_pFontAtlasHdr_5b3930
#endif                                                          // (its +0x04 atlas is the font atlas)

namespace {

// The sheet a selector byte resolves to (004707af jump table 0x004709c8).
inline uint8_t *SpriteManager_SheetBySelector(int32_t sel)
{
    switch (sel) {
    case 0:   return g_pFontAtlasHdr_5b3930;
    case 1:   return g_pSheetGui2_5b3ecc;
    case 2:   return g_pSheetBlit_5b1aa8;
    case 3:   return g_pSheetBlit2_5b387c;
    case 4:   return g_pSheetBuild_5b3fac;
    case 5:   return g_pSheetEdit_5b3ee0;
    case 6:   return g_pSheetEdit2_5b3a54;
    default:  return NULL;
    }
}

// One layout table: for every 0x1c entry, bind +0x10 from byte +0x18 and +0x14 from
// byte +0x19 when the selector (MOVSX-ed, then the unsigned CMP <= 6 of 004707aa) is 0..6;
// anything else leaves that field alone (004707f6/00470900 skip).
inline void SpriteManager_BindTable(uint8_t *tab, int32_t size)
{
    for (int32_t off = 0; off < size; off += 0x1c) {
        int32_t selA = (int32_t)*(const int8_t *)(tab + off + 0x18);
        if ((uint32_t)selA <= 6)
            *(uint8_t **)(tab + off + 0x10) = SpriteManager_SheetBySelector(selA);
        int32_t selB = (int32_t)*(const int8_t *)(tab + off + 0x19);
        if ((uint32_t)selB <= 6)
            *(uint8_t **)(tab + off + 0x14) = SpriteManager_SheetBySelector(selB);
    }
}

} // namespace

// 0x00470750: cdecl, no args, plain RET (004709c7). Body read IN FULL vs asm
// 00470750..004709c7 THIS session.
// 1) Builds the per-cursor animation start table: byte [0x005b1a68] = 0, then for i = 1
//    .. 0x12 scan the ".X" marker string at 0x0054ad10 (BL = 0x58) forward from where the
//    last scan stopped, step past the 'X', and store that position as a byte (00470764..80).
// 2) Resets the cursor globals: [0x5b1a84] = [0x5b1a7c] = 0, [0x005b1230] = 0 (the manager
//    sprite-set/dirty byte), [0x5b1a80] = [0x5b1a4c] = 1 (00470788..9d).
// 3) Binds the sheet pointers into the three layout tables named above (004707a5..004709c3).
//    The table base is re-read from its global inside every loop iteration (004707f0,
//    00470841, 004708a9, 004708fa, 004709b1).
void __cdecl SpriteManager_BindSpriteSheetPointers(void)
{
    uint8_t *animStart = (uint8_t *)g_abCursorAnimStart_5b1a68; // writable slot (MOV [0x5b1a68] 00470759), view D11
    const uint8_t *marks = g_abCursorAnimMarks_54ad10;      // 00470764 CMP byte,BL (0x58)
    animStart[0] = 0;                                       // 00470759 MOV [0x5b1a68],AL
    int32_t pos = 0;
    for (int32_t i = 1; i < 0x13; ++i) {                    // 0047077d CMP EDX,0x13 JL
        while (marks[pos] != 'X')                           // 00470764..73
            pos++;
        pos++;                                              // 00470775 INC ECX
        animStart[i] = (uint8_t)pos;                        // 00470776 MOV byte [EDX+0x5b1a68],CL
    }

    g_nCursorActive_5b1a84 = 0;                             // 00470788
    g_bManagerSpriteSet_5b1230 = 0;                         // 0047078d
    g_nCursorAnim_5b1a7c = 0;                               // 00470792
    g_nCursorPeriod_5b1a80 = 1;                             // 00470797
    g_nCursorTicks_5b1a4c = 1;                              // 0047079d

    SpriteManager_BindTable(g_SpriteBase, 0x9a0);           // 00470782 / 004707a5..00470850
    SpriteManager_BindTable(g_pUiLayoutData_5b1a5c, 0x1b90); // 00470856 / 0047085e..00470909
    SpriteManager_BindTable(g_pHudAnchors_5b1a50, 0x888);   // 0047090f / 00470915..004709bf
}
RE_REPLACE_SIG(0x00470750, SpriteManager_BindSpriteSheetPointers, "src/game/projectile.cpp", "535633c0be");

// ---- beam records: 64 x 0x20 at 0x005b1248 (the array ends at 0x005b1a48, just
// before the cursor globals at 0x005b1a4c) ----
// SBeamSlot: ONE definition in src/game/shared_structs.h (H2, session 186).
#define g_BeamSlots_5b1248  ((SBeamSlot *)(uintptr_t)0x005b1248u)
#define kBeamSlotCount      64

// 0x00470a70: cdecl, plain RET. Clears the duration (+0x04) of all 64 slots: the loop
// walks EAX = 0x5b124c .. 0x5b1a4c step 0x20 writing MOV dword [EAX],0 (00470a70..0a8f).
void __cdecl Beam_ClearAll(void)
{
    for (uint32_t i = 0; i < kBeamSlotCount; ++i)
        g_BeamSlots_5b1248[i].duration = 0;
}
RE_REPLACE_SIG(0x00470a70, Beam_ClearAll, "src/game/projectile.cpp", "b84c125b00");

// 0x00470a90: cdecl, plain RET. dt = [0x5bd948] (g_TicksThisFrame, globals.h:1070):
// every slot with duration != 0 gets elapsed += dt STORED FIRST (00470aa6), then its
// duration zeroed when elapsed >= duration (JL skips the zero, 00470aad).
void __cdecl Beam_UpdateTimers(void)
{
    int32_t dt = g_TicksThisFrame;                              // 00470a90 MOV EDX,[0x5bd948]
    for (uint32_t i = 0; i < kBeamSlotCount; ++i) {
        SBeamSlot *b = &g_BeamSlots_5b1248[i];
        if (b->duration != 0) {                                 // 00470a9c CMP dword [EAX],0
            int32_t el = b->elapsed + dt;                       // 00470aa1/0a4 MOV ECX,[EAX-4]; ADD
            b->elapsed = el;                                    // 00470aa6
            if (el >= b->duration)                              // 00470aab CMP ECX,ESI / 00470aad JL
                b->duration = 0;                                // 00470aaf
        }
    }
}
RE_REPLACE_SIG(0x00470a90, Beam_UpdateTimers, "src/game/projectile.cpp", "8b1548d95b");

// 0x00470ad0: fastcall(ECX = pos[3], EDX = target[3], [ESP+4] = float duration), RET 4
// (00470b50; projectile.h comment: asm 00470ad0..00470b50 read in session 268).
// Picks the FIRST free slot (duration == 0, scan stops there, 00470b01) else the slot
// with the strictly largest elapsed (JLE keeps the earlier on a tie; EDI=ESI start 0,
// so all-negative or all-zero elapsed keeps slot 0). duration is truncated through the
// CRT __ftol (00470b03 FLD, CALL, 00470b0f store), elapsed = 0 (00470b15), then the 6
// position dwords are copied in pos-then-target order (00470b1f..0b4d).
void __attribute__((fastcall)) Beam_AddBeam(const int32_t *pos, const int32_t *target, float duration)
{
    int32_t chosen = 0;                              // 00470ad8 XOR ESI,ESI
    int32_t maxv = 0;                                // 00470ad6 XOR EDI,EDI
    for (int32_t i = 0; i < kBeamSlotCount; ++i) {   // EDX counter, 00470adc XOR EDX,EDX
        SBeamSlot *b = &g_BeamSlots_5b1248[i];
        if (b->duration == 0) {                      // 00470ae3 MOV ECX,[EAX+4]; TEST
            chosen = i;                              // 00470b01 MOV ESI,EDX
            break;
        }
        if (b->elapsed > maxv) {                     // 00470aea MOV ECX,[EAX]; CMP; 00470aee JLE
            maxv = b->elapsed;                       // 00470af0 MOV EDI,ECX
            chosen = i;                              // 00470af2 MOV ESI,EDX
        }
    }
    SBeamSlot *s = &g_BeamSlots_5b1248[chosen];      // SHL ESI,5 + LEA
    s->duration = x87_ftol((long double)duration);   // FLD 00470b03 / CALL __ftol / store 00470b0f
    s->elapsed = 0;                                  // 00470b15 MOV dword [base],0
    s->pos[0] = pos[0];                              // 00470b1f / 00470b29
    s->pos[1] = pos[1];                              // 00470b2b / 00470b2e
    s->pos[2] = pos[2];                              // 00470b31 / 00470b3b
    s->target[0] = target[0];                        // 00470b3e / 00470b40
    s->target[1] = target[1];                        // 00470b42 / 00470b46
    s->target[2] = target[2];                        // 00470b49 / 00470b4d
}
RE_REPLACE_SIG(0x00470ad0, Beam_AddBeam, "src/game/projectile.cpp", "535556578b");

// ===========================================================================
// I52 chunk 5 (P069j): 0x00470d20 GraphicsEngine_Init - the 2D blitter setup.
// Body read IN FULL vs asm 00470d20..004715ef (2256 B) THIS session. NOT self-testable:
// it allocates on the game heap, calls DirectDraw/Direct3D COM methods and loads .lbm
// artwork through the image loader 0x00476b10.
// ===========================================================================
// UI metrics the HUD/menu code reads (all written here from the layout table +0x182c..):
// The DDSURFACEDESC that 0x00420920 fills (ECX = &desc, EDX = the surface), lPitch at +0x10:
// Out pointer of the device call through vtable slot +0x3c (00470d7c):
// UI colour index bytes (scriptvm.cpp g_uColorDefault_576958 / world_editor.cpp
// g_uColorModalBg_576958 and the g_uColor4_576959/g_uColor6_57695d reads are these strips):
// 12 blocks of 24 bytes: six 2-byte colour pairs from atlas rows pal_y+6.. and pal_y+12..

// Part of the layout struct L that g_pHudLayout_5b6e10 points at (globals.h:800, 280 B);
// only the fields the blitter setup reads are named.
struct HudLayoutL {
    int32_t width;       // +0x00 0x140 = the small (320x240) mode
    uint8_t unk_04[0x64];
    int16_t val_68;      // +0x68
    uint8_t unk_6a[0x4e];
    int32_t pal_x;       // +0xb8 palette origin inside the gui sheet atlas
    int32_t pal_y;       // +0xbc
};
static_assert(sizeof(HudLayoutL) == 0xc0, "HudLayoutL size");
static_assert(offsetof(HudLayoutL, width) == 0x00, "HudLayoutL::width");
static_assert(offsetof(HudLayoutL, val_68) == 0x68, "HudLayoutL::val_68");
static_assert(offsetof(HudLayoutL, pal_x) == 0xb8, "HudLayoutL::pal_x");
static_assert(offsetof(HudLayoutL, pal_y) == 0xbc, "HudLayoutL::pal_y");

// ---- callees of 0x00470d20 (RET n from the call sites: no ADD ESP unless shown) ----
#define D3DApp_GetSurfaceDesc RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, void *), 0x00420920)   // ECX=&desc, EDX=surface (00470d5d/67) (H1: was GetSurfaceDesc2)
#define BuildHexBuffer  RE_FUNC(void *(__attribute__((fastcall)) *)(int32_t, int32_t, const void *, const void *, const char *, int32_t), 0x004763e0) // ECX=6, EDX=4 + 4 stack args, callee pops 0x10 (00470d81..9a)
#define LoadSheetFromLbm RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, int32_t, int32_t), 0x00476b10) // ECX = the fresh 0x24 sheet, RET 8 (00470fc4..ce)
#define LineBatcherCtor RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x00477400)             // ECX = 0x883a4 bytes (00471572/74)
#define LineBatcherInitMaterials RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint8_t *), 0x00477410) // ECX = batcher (may be NULL), RET 4 (0047158b..8e)

namespace {

// One entry of the software-blitter dispatch slots (globals.h:783-788 "Software draw
// function slots"): the init writes 21 fixed function pointers, 8- or 16-bit set.
struct BlitFnSlot {
    uint32_t slot;
    uint32_t value;
};
static_assert(sizeof(BlitFnSlot) == 0x08, "BlitFnSlot size");

void CopyColorStrip(const BlitSheet *sh, const HudLayoutL *mode, int32_t row,
                    int32_t count, uint8_t *dst)
{
    int32_t base = (int32_t)sh->width * row + mode->pal_x;      // 004711bd..c7 (MOVSX width)
    for (int32_t i = 0; i < count; ++i)                         // dest = strip + i (004711da)
        dst[i] = sh->atlas[base + i];
}

void StoreBlitFnSlots(const BlitFnSlot *tab, int32_t n)
{
    for (int32_t i = 0; i < n; ++i)
        *(uint32_t *)(uintptr_t)tab[i].slot = tab[i].value;
}

inline int32_t LayoutWord16(const uint8_t *lay, uint32_t off)   // MOVSX word (00470e47..)
{
    return (int32_t)*(const int16_t *)(lay + off);
}

// signed divide by 2, exactly as CDQ / SUB EAX,EDX / SAR EAX,1 (00471376..99, 00471599..a7)
inline int32_t Div2RoundDown(int32_t v)
{
    return (v - (v >> 31)) >> 1;
}

// Mem_Alloc(0x24) then LoadSheetFromLbm; the original stores NULL when the allocation
// fails (00470fc0 JZ 00470fda) and stores the LOADER's return value otherwise.
void *NewSheetFromLbm(uint32_t nameAddr, int32_t a, int32_t b)
{
    void *mem = Mem_Alloc(0x24);
    if (mem == NULL)
        return NULL;
    return LoadSheetFromLbm(mem, (const char *)(uintptr_t)nameAddr, a, b);
}

// The 21 slots as written at 00471376..0047144b (16-bit) and 00471460..0047152e (8-bit),
// in the order the original stores them.
const BlitFnSlot kBlitFnSlots16[21] = {
    { 0x005b3a4c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046ef60) }, { 0x005b38a0, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046f610) }, { 0x005b3ebc, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046f380) },
    { 0x005b3ec0, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046f8e0) }, { 0x005b3f80, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046fe70) }, { 0x005b3f6c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004704c0) },
    { 0x005b3fb0, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00471880) }, { 0x005b3a3c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00471c00) }, { 0x005b3a40, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00473f50) },
    { 0x005b3898, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474040) }, { 0x005b38a4, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474290) }, { 0x005b36b4, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474370) },
    { 0x005b3fa8, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004747a0) }, { 0x005b3ec4, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474e00) }, { 0x005b3918, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475140) },
    { 0x005b3894, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475280) }, { 0x005b389c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004753c0) }, { 0x005b3f70, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475500) },
    { 0x005b6d60, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004755f0) }, { 0x005b3890, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004756a0) }, { 0x005b3eb8, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475850) },
};
const BlitFnSlot kBlitFnSlots8[21] = {
    { 0x005b3a4c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046ee20) }, { 0x005b38a0, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046f4f0) }, { 0x005b3ebc, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046f220) },
    { 0x005b3ec0, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046f750) }, { 0x005b3f80, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x0046fab0) }, { 0x005b3f6c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00470240) },
    { 0x005b3fb0, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00471700) }, { 0x005b3a3c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00471a20) }, { 0x005b3a40, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00473ee0) },
    { 0x005b3898, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00473fd0) }, { 0x005b38a4, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474230) }, { 0x005b36b4, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474300) },
    { 0x005b3fa8, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004743e0) }, { 0x005b3ec4, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00474b50) }, { 0x005b3918, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004750c0) },
    { 0x005b3894, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004751e0) }, { 0x005b389c, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475330) }, { 0x005b3f70, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475460) },
    { 0x005b6d60, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x004755b0) }, { 0x005b3890, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475640) }, { 0x005b3eb8, (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00475710) },
};

} // namespace

// 0x00470d20: cdecl, no args, plain RET (004715ef). Allocates the two row-start tables,
// asks the D3D device for its +0x3c vtable data, builds the four coloured hex execute
// buffers, sets the default clip and the UI rectangles/metrics, loads the .lbm artwork
// sheets, takes the palette index strips out of the gui sheet, installs the 16- or 8-bit
// blitter set plus the 256-entry RGB->16-bit palette table, optionally creates the 3D
// line batcher, and finally fills the two row tables.
// M128-fix-7 (session 316): the two polar-draw slot targets (g_pfnDrawHook_5b3934).
// LAB_ blocks inside the function at 0x004736f0 - check_hooks rule (a) forbids a hook at their VAs,
// so the proxy build keeps passing the original VAs (A/B) and only the standalone exe
// compiles these rebuilt bodies. Both were read from asm.py dumps THIS session.
// Common shape (asm 0x00473c80/0x00473d80, identical prologues): __attribute__((fastcall))
// (ECX = 4x4 matrix -> EDI, EDX = float center[3] -> ESI, RET 0x18 at 0x00473d72 /
// 0x00473e4e; stack args angleA, radiusA, angleB, radiusB, color, clip = the canonical
// DrawTransformPolarLineFn order, world.cpp:3119). Frame (E = ESP at the LAB entry):
// E-0x30 SUB ESP,0x30 locals; E-0x34/E-0x38 push ESI/EDI; the 3rd push (E-0x3c) is
// consumed as the FastMath_Cos (0x004ada30, stdcall RET 4) argument slot. t =
// kF_Pi_53c4f4 * kF_Half_53c500 in x87 (FLD/FMUL, exact). Four cosines with double
// intermediates (x87 precision) rounded only at the FSTP float stores:
//   c1=FastMath_Cos((float)(angleA-t))  dx1=(float)(center[0]-c1*radiusA)  @E-0x30
//   c2=FastMath_Cos(angleA)             center[1] dword                    @E-0x2c
//                                       dz1=(float)(center[2]-c2*radiusA)  @E-0x28
//   c3=FastMath_Cos((float)(angleB-t))  dx2=(float)(center[0]-c3*radiusB)
//   c4=FastMath_Cos(angleB)             dz2=(float)(center[2]-c4*radiusB)
#ifdef STRAT_STANDALONE
#ifndef CMatrix4x4_TransformPoint3D
#define CMatrix4x4_TransformPoint3D RE_FUNC(void (__attribute__((fastcall)) *)(const void *mat, \
        const void *pIn, void *pOut), 0x004a6e30) // RET 4 (explore.cpp:1938, rebuilt)
#endif
#ifndef CMatrix4x4_ProjectPointToScreen
#define CMatrix4x4_ProjectPointToScreen RE_FUNC(void (__attribute__((fastcall)) *)(const void *mat, \
        const void *pPt, int32_t *pOut, const void *pViewport), 0x004a6cd0) // RET 8 (explore.cpp:2062)
#endif
#ifndef CD3DLineBatcher_AddLine3D
#define CD3DLineBatcher_AddLine3D RE_FUNC(void (__attribute__((thiscall)) *)(void *batcher, \
        const void *p1, const void *p2, uint32_t color), 0x00477620) // RET 0xc (world.cpp:5376)
#endif
// The software line slot type at [0x005b3fa8] (same shape as the file-local
// DrawZLineFn in wireframe3d.cpp:55 - not in any header, so declared here):
// fastcall x1,y1 in ECX/EDX, stack z1,x2,y2,z2,color,clip, callee pops (RET 0x18).
typedef void(__attribute__((fastcall)) *PolarDrawZLineFn)(
    int32_t x1, int32_t y1, int32_t z1, int32_t x2, int32_t y2, int32_t z2,
    uint8_t color, const void *clipRect);
// 0x00473c80..0x00473d72 (g_DebugDraw != 0 path, batcher NULL): projects the two points
// through CMatrix4x4_ProjectPointToScreen (out int32[3]; [2] = the clip/z flag, -1 from
// the 0x004a6e00 fail tail) and draws through the [0x005b3fa8] software line slot.
// QUIRK (faithful, asm 0x00473d57-67): the slot call loads x1 from out1[1] and y1 AND
// z1 from out1[2] (EAX/ECX/EDX reuse); out1[0] is never read, while point 2 uses
// out2[0..2] normally.
void __attribute__((fastcall)) DrawTransformPolarLine_Software(
        const void *mat, const float *center, float angleA, float radiusA,
        float angleB, float radiusB, uint32_t color, const void *clip)
{
    const double t = (double)kF_Pi_53c4f4 * (double)kF_Half_53c500; // 00473c83-89
    float c1 = FastMath_Cos((float)((double)angleA - t));           // 00473c94..9d
    float dx1 = (float)((double)center[0] - (double)c1 * (double)radiusA); // 00473ca5..b4
    float c2 = FastMath_Cos(angleA);                                // 00473cb8
    float dz1 = (float)((double)center[2] - (double)c2 * (double)radiusA); // 00473ccb..e0
    float c3 = FastMath_Cos((float)((double)angleB - t));           // 00473ce4
    float dx2 = (float)((double)center[0] - (double)c3 * (double)radiusB); // 00473cec..fb
    float c4 = FastMath_Cos(angleB);                                // 00473cff
    float dz2 = (float)((double)center[2] - (double)c4 * (double)radiusB); // 00473d0c..1b
    float pt1[3] = { dx1, center[1], dz1 };                         // E-0x30
    float pt2[3] = { dx2, center[1], dz2 };                         // E-0x24
    int32_t out1[3], out2[3];
    CMatrix4x4_ProjectPointToScreen(mat, pt1, out1, g_ViewportParams); // 00473d04..1f
    CMatrix4x4_ProjectPointToScreen(mat, pt2, out2, g_ViewportParams); // 00473d24..34
    if ((int32_t)out1[2] > 0 && (int32_t)out2[2] > 0)               // 00473d39-47 JLE skips
        ((PolarDrawZLineFn)(uintptr_t)0x005b3fa8)(out1[1], out1[2], out1[2],
            out2[0], out2[1], out2[2], (uint8_t)color, clip);       // 00473d49-67 CALL [0x005b3fa8]
}

// 0x00473d80..0x00473e4e (g_DebugDraw == 0 path, g_pLineBatcher_5b6d6c != NULL): same
// cos chain; the two points are NOT overlapped (E-0x30 pt1 = {dx1,center[1],dz1};
// E-0x24 pt2 = {dx2,center[1],dz2}), transformed by CMatrix4x4_TransformPoint3D (ECX=mat,
// EDX=in, stack out RET 4, 00473e1a/00473e2a) and handed to the D3D line batcher
// CD3DLineBatcher_AddLine3D (thiscall, PUSH color,pt2,pt1 @00473e37-44, RET 0xc).
void __attribute__((fastcall)) DrawTransformPolarLine_Batched(
        const void *mat, const float *center, float angleA, float radiusA,
        float angleB, float radiusB, uint32_t color, const void *clip)
{
    const double t = (double)kF_Pi_53c4f4 * (double)kF_Half_53c500; // 00473d83-89
    float c1 = FastMath_Cos((float)((double)angleA - t));           // 00473d94..9d
    float dx1 = (float)((double)center[0] - (double)c1 * (double)radiusA); // 00473da5..b4
    float c2 = FastMath_Cos(angleA);                                // 00473db8
    float dz1 = (float)((double)center[2] - (double)c2 * (double)radiusA); // 00473dcb..e0
    float c3 = FastMath_Cos((float)((double)angleB - t));           // 00473de4
    float dx2 = (float)((double)center[0] - (double)c3 * (double)radiusB); // 00473dec..fb
    float c4 = FastMath_Cos(angleB);                                // 00473dff
    float dz2 = (float)((double)center[2] - (double)c4 * (double)radiusB); // 00473e0c..16
    float pt1[3] = { dx1, center[1], dz1 };                         // E-0x30
    float pt2[3] = { dx2, center[1], dz2 };                         // E-0x24
    float out1[3], out2[3];
    CMatrix4x4_TransformPoint3D(mat, pt1, out1);                    // 00473e04..1a
    CMatrix4x4_TransformPoint3D(mat, pt2, out2);                    // 00473e1f..2a
    CD3DLineBatcher_AddLine3D(g_pLineBatcher_5b6d6c, out1, out2, color); // 00473e2f-44
}
#endif // STRAT_STANDALONE

// 0x00470d20: cdecl, no args, plain RET. Graphics start-up: the row-offset tables, the
// device/surface calls, the LBM sheet loads, the palette -> 16-bit conversion, the 21 blit
// function slots and the line batcher. Addresses below from the pack asm listing of
// 0x00470d20 read THIS session (M136q chunk 6); body read IN FULL vs the same asm in
// session 274 and re-checked against this listing - no discrepancy found.
// RE_SELFTEST_SKIP(0x00470d20): needs the whole live graphics state, so no fixture can be
//   built in the self-test: it heap-allocates (CALL 0x00523420 at 00470d34/00470d4f with
//   size [0x00574a90]*4, ten more 0x24 sheet headers at 00470fb8/0fe2/100b/103d/1073/109b/
//   10c5/10f7/1135/1167, and 0x883a4 for the line batcher at 00471566), calls the D3D device
//   vtable (MOV ECX,[EAX] + CALL [ECX+0x3c] on [0x005fd48c], 00470d6c..79), the primary
//   surface vtable +0x74 SetColorKey (00471195..ac) and D3DApp_GetSurfaceDesc 0x00420920
//   (00470d67), builds four hex execute buffers through 0x004763e0 (00470d9a..0e12) with the
//   vertex data at 0x00556670..0x005568b0, loads the sheets through CSpriteSheet_LoadFromLbm
//   0x00476b10 with the .lbm names at 0x005569a8..0x00556a58 (file I/O + palette), reads the
//   sheet atlas for the colour strips/blocks (004711bd..0e, 00471238..b4), converts the
//   palette to RGB565/RGB555 into 0x005b3fb8 (004712c3..1f / 00471321..68) and stores 21 blit
//   entry points that are real code addresses of this image (0x0046ef60..0x00475850,
//   00471376..0047144b).
void __cdecl GraphicsEngine_Init(void)
{
    g_RowStartTable_5b9a38 = (int32_t *)Mem_Alloc((size_t)((uint32_t)g_ScreenHeight_574a90 * 4u)); // 00470d20/34
    g_pBuf_5bc4e8      = (int32_t *)Mem_Alloc((size_t)((uint32_t)g_ScreenHeight_574a90 * 4u)); // 00470d39/4f (size re-read)
    D3DApp_GetSurfaceDesc(g_surfDesc_5b5fe0, (void *)(uintptr_t)g_ZBuffer);                              // 00470d5d..67

    {                                                   // 00470d6c..79: stdcall(this, out)
        void *dev = (void *)g_pD3DDevice_5fd48c;        // PUSH 0x5b3f78, PUSH this, ECX = this
        typedef long (__stdcall *DevVtbl3c)(void *, void *);
        ((DevVtbl3c)(*(void ***)dev)[0x3c / 4])(dev, g_devOut_5b3f78);
    }

    // 00470d7c..0e23: ECX = 6, EDX = 4, args (vertex data, shared block, name, 0x8c).
    // The result of each call is stored while the next one is set up.
    g_pHexBufRed_5bc4d8    = BuildHexBuffer(6, 4, g_p_556670, g_p_556970, kStr_556a90, 0x8c);
    g_pHexBufGreen_5bc4dc  = BuildHexBuffer(6, 4, g_p_556730, g_p_556970, kStr_556a84, 0x8c);
    g_pHexBufBlue_5bc4e0   = BuildHexBuffer(6, 4, g_p_5567f0, g_p_556970, kStr_556a78, 0x8c);
    g_pHexBufYellow_5bc4e4 = BuildHexBuffer(6, 4, g_p_5568b0, g_p_556970, kStr_556a6c, 0x8c);

    int32_t screen_h = g_ScreenHeight_574a90;           // 00470e1d (ESI, reused at 00470f82)
    // BlitClipRect view of the block (globals.h canonical is the void* address form;
    // old local #define g_clipDefault_5b3f98 typed it; 00470e2f..41)
    ((BlitClipRect *)g_ScreenClipRect_5b3f98)->right  = g_ScreenWidth_574a94; // 00470e2f
    ((BlitClipRect *)g_ScreenClipRect_5b3f98)->left   = 0;                    // 00470e35
    ((BlitClipRect *)g_ScreenClipRect_5b3f98)->top    = 0;                    // 00470e3b
    ((BlitClipRect *)g_ScreenClipRect_5b3f98)->bottom = screen_h;             // 00470e41

    const uint8_t *lay = g_pUiLayoutData_5b1a5c;        // 00470e28 (layout table A)
    g_rectUiA_5b3a90->left   = LayoutWord16(lay, 0x1a78);                    // 00470e47
    g_rectUiA_5b3a90->top    = LayoutWord16(lay, 0x1a7a);                    // 00470e54
    g_rectUiA_5b3a90->right  = LayoutWord16(lay, 0x1a80) + LayoutWord16(lay, 0x1a78); // 00470e61
    g_rectUiA_5b3a90->bottom = LayoutWord16(lay, 0x1a82) + LayoutWord16(lay, 0x1a7a); // 00470e77
    g_rectUiB_5b3a58->left   = LayoutWord16(lay, 0x1a94);                    // 00470e8d
    g_rectUiB_5b3a58->top    = LayoutWord16(lay, 0x1a96);                    // 00470e9a
    g_rectUiB_5b3a58->right  = LayoutWord16(lay, 0x1a9c) + LayoutWord16(lay, 0x1a94); // 00470ea7
    g_rectUiB_5b3a58->bottom = LayoutWord16(lay, 0x1a9e) + LayoutWord16(lay, 0x1a96); // 00470ebd
    g_rectUiC_5b3880->left   = LayoutWord16(lay, 0x1928);                    // 00470ed3
    g_rectUiC_5b3880->top    = LayoutWord16(lay, 0x192a);                    // 00470ee0
    g_rectUiC_5b3880->right  = LayoutWord16(lay, 0x1930) + LayoutWord16(lay, 0x1928); // 00470eed
    g_rectUiC_5b3880->bottom = LayoutWord16(lay, 0x1932) + LayoutWord16(lay, 0x192a); // 00470f03

    HudLayoutL *mode = (HudLayoutL *)g_pHudLayout_5b6e10;                    // 00470f13 (EDX)
    g_uiMetric_5b3ee8 = LayoutWord16(lay, 0x182c);                           // 00470f1f
    g_uiMetric_5b3ef0 = (int32_t)mode->val_68;                               // 00470f2c
    int32_t m3ef4 = LayoutWord16(lay, 0x1836) + LayoutWord16(lay, 0x182e);   // 00470f36
    g_uiMetric_5b3ef4 = m3ef4;                                               // 00470f46
    if (mode->width != 0x140) {                                             // 00470f4c JZ
        m3ef4 -= 3;
        g_uiMetric_5b3ef4 = m3ef4;                                          // 00470f59
    }
    if (mode->width > 0x280)                                                // 00470f5f JLE
        g_uiMetric_5b3eec = LayoutWord16(lay, 0x184a);                       // 00470f67
    else
        g_uiMetric_5b3eec = LayoutWord16(lay, 0x182e);                       // 00470f75
    g_uiMetric_5b3ed0 = 4;                                                  // 00470f85
    g_uiMetric_5b3ed4 = 0x90;                                               // 00470f8f
    g_uiMetric_5b3ed8 = 0x70;                                               // 00470f99
    g_uiMetric_5b3edc = screen_h - 9;                                       // 00470fa3

    if (mode->width > 0x140) {                             // 00470fa9 CMP / JLE 0047109b
        g_pFontAtlasHdr_5b3930 = (uint8_t *)NewSheetFromLbm(0x00556a58, 0, 1); // gui.lbm    00470fb8..fd3
        g_pSheetGui2_5b3ecc    = (uint8_t *)NewSheetFromLbm(0x00556a44, 0, 0); // gui2.lbm   00470fe0..001
        g_pSheetBlit_5b1aa8    = (uint8_t *)NewSheetFromLbm(0x00556a30, 1, 0); // blit.lbm   00471009..026
        if (g_ClipEnabled_574afc != 0)                     // 00471033 (also the odd-x blit gate)
            g_pSheetBlit2_5b387c = (uint8_t *)NewSheetFromLbm(0x00556a1c, 1, 0); // blit2.lbm 0047103b..058
        else
            g_pSheetBlit2_5b387c = NULL;
        if (g_bMultiplayerMode_5b8868 != 0) {              // 00471065 CMP byte / JZ 00471125
            void *m = Mem_Alloc(0x24);                     // 00471071..73
            if (m != NULL)
                g_pSheetBuild_5b3fac = (uint8_t *)LoadSheetFromLbm(m, kStr_556a08, 0, 0); // build.lbm 00471083..091
            else
                g_pSheetBuild_5b3fac = NULL;               // 0047107d JZ 00471125
        } else {
            g_pSheetBuild_5b3fac = NULL;
        }
    } else {
        g_pFontAtlasHdr_5b3930 = (uint8_t *)NewSheetFromLbm(0x005569f0, 0, 1); // guilow.lbm  0047109b..0b6
        g_pSheetBlit_5b1aa8    = (uint8_t *)NewSheetFromLbm(0x005569d8, 1, 0); // blitlow.lbm 004710c3..0e0
        if (g_ClipEnabled_574afc != 0)                     // 004710ed
            g_pSheetBlit2_5b387c = (uint8_t *)NewSheetFromLbm(0x005569c0, 1, 0); // blitlow2  004710f5..112
        else
            g_pSheetBlit2_5b387c = NULL;
        g_pSheetGui2_5b3ecc    = NULL;                     // 0047111f
        g_pSheetBuild_5b3fac   = NULL;                     // 00471125
    }

    if (g_574b48 != 0) {                                  // 0047112b CMP / JZ 00471189
        g_pSheetEdit_5b3ee0 = (uint8_t *)NewSheetFromLbm(0x005569a8, 1, 0); // blitedit.lbm 00471133..150
        if (g_ClipEnabled_574afc != 0)                     // 0047115d
            g_pSheetEdit2_5b3a54 = (uint8_t *)NewSheetFromLbm(0x00556990, 1, 0); // blited2  00471165..182
        else
            g_pSheetEdit2_5b3a54 = NULL;                   // 0047118f
    } else {
        g_pSheetEdit_5b3ee0  = NULL;                       // 00471189
        g_pSheetEdit2_5b3a54 = NULL;                       // 0047118f
    }

    {                                                      // 00471195..ac: SetColorKey(DDCKEY_SRCBLT = 8, {0,0})
        uint32_t keyPair[2];                               // 0047119e/a2 two zero dwords
        keyPair[0] = 0;
        keyPair[1] = 0;
        void *surf = g_pSurface_5fe238;
        typedef long (__stdcall *SetColorKeyFn)(void *, uint32_t, uint32_t *);
        ((SetColorKeyFn)(*(void ***)surf)[0x74 / 4])(surf, 8, keyPair);
    }

    BlitSheet *sh = (BlitSheet *)g_pFontAtlasHdr_5b3930;   // 004711af (ESI)
    mode = (HudLayoutL *)g_pHudLayout_5b6e10;              // 004711b5 (EBP, re-read)
    CopyColorStrip(sh, mode, mode->pal_y,     14, (uint8_t *)&g_uAlertColorLo_576958); // 004711cd..e2 (strip base, D11)
    CopyColorStrip(sh, mode, mode->pal_y + 1, 16, kColorStripB_576966); // 004711e2..0a
    CopyColorStrip(sh, mode, mode->pal_y + 2,  8, kColorStripC_576976); // 0047120c..36

    {                                                       // 00471238..b4: 12 blocks of 24 bytes
        uint8_t *dst = kColorBlocks_5b6f68 + 6;             // EDI = 0x005b6f6e
        int32_t ex = 0;                                     // EDX, +2 per block
        do {
            for (int32_t i = 0; i < 6; ++i) {               // INC EAX between the two pairs
                int32_t r1 = (i + mode->pal_y + 6)  * (int32_t)sh->width + ex + mode->pal_x;
                dst[i - 6] = sh->atlas[r1];                 // 00471265 [EDI+EAX-6]
                dst[i]     = sh->atlas[r1 + 1];             // 00471270
                int32_t r2 = (i + mode->pal_y + 12) * (int32_t)sh->width + ex + mode->pal_x;
                dst[i + 6]  = sh->atlas[r2];                // 00471297 [EDI+EAX+5] after INC
                dst[i + 12] = sh->atlas[r2 + 1];            // 004712a2 [EDI+EAX+0xb]
            }
            dst += 0x18;
            ex  += 2;
        } while ((uint32_t)(uintptr_t)dst < 0x005b708eu);   // 004712ae
    }

    if (g_IsPalettizedMode == 0) {                          // 004712b6 TEST / JNZ 0047145a
        uint16_t *out = g_Pal16Table_5b3fb8;                // 256 words, 004712d1..0a
        if (g_GreenBitMask_574ae4 == 0x7e0) {               // 004712c3: RGB565
            for (int32_t i = 0, p = 0; i < 256; ++i, p += 3) {
                const uint8_t *rgb = sh->palette + p;       // [ESI+0xc]
                uint32_t r = (uint32_t)(rgb[0] & 0xf8u);    // 004712e2
                uint32_t g = (uint32_t)(rgb[1] & 0xfcu);    // 004712ee
                uint32_t b = (uint32_t)(rgb[2] >> 3);       // 004712fc
                out[i] = (uint16_t)(((g | (r << 5)) << 3) | b);
            }
            g_Pal16Mask_5b3a38 = 0xf7de;                    // 00471316
        } else {                                            // 00471321: RGB555
            for (int32_t i = 0, p = 0; i < 256; ++i, p += 3) {
                const uint8_t *rgb = sh->palette + p;
                uint32_t r = (uint32_t)(rgb[0] & 0xf8u);    // 00471340
                uint32_t g = (uint32_t)(rgb[1] & 0xf8u);    // 00471335
                uint32_t b = (uint32_t)(rgb[2] >> 3);       // 0047134e
                out[i] = (uint16_t)((((r << 5) | g) << 2) | b);
            }
            g_Pal16Mask_5b3a38 = 0x7bde;                    // 00471368
        }
        // The original writes g_FrameWidth_5b3f90 in the middle of the 21 slot stores
        // (0047139b, between slot 3 and slot 4); the stores do not interact.
        StoreBlitFnSlots(kBlitFnSlots16, 21);
        g_FrameWidth_5b3f90 = Div2RoundDown(g_SurfPitchBytes_574a98);   // 00471371..9b
    } else {
        StoreBlitFnSlots(kBlitFnSlots8, 21);
        g_FrameWidth_5b3f90 = g_SurfPitchBytes_574a98;                  // 0047145a..6a
    }

    if (g_DebugDraw != 0) {                                 // 00471538 TEST / JZ 00471557
#ifdef STRAT_STANDALONE
        g_pfnDrawHook_5b3934 = (uint32_t)(uintptr_t)&DrawTransformPolarLine_Software;
#else
        g_pfnDrawHook_5b3934 = (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00473c80);  // 00471541
#endif
        g_pLineBatcher_5b6d6c = NULL;                       // 0047154b
    } else {
#ifdef STRAT_STANDALONE
        g_pfnDrawHook_5b3934 = (uint32_t)(uintptr_t)&DrawTransformPolarLine_Batched;
#else
        g_pfnDrawHook_5b3934 = (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00473d80);  // 0047155c
#endif
        void *mem = Mem_Alloc(0x883a4);                     // 00471557/66
        void *obj = (mem != NULL) ? LineBatcherCtor(mem) : NULL;   // 0047156e..7b
        g_pLineBatcher_5b6d6c = obj;                        // 00471583
        // 0047157d..8e: thiscall on the batcher (ECX may be NULL - the original calls it
        // anyway) with the gui sheet palette at sheet+0x0c.
        LineBatcherInitMaterials(obj, sh->palette);
    }

    g_FramePitch2_5b3f88 = Div2RoundDown(g_surfDescPitch_5b5ff0);       // 00471599..a9
    for (int32_t i = 0; i < g_ScreenHeight_574a90; ++i) {   // 004715b0 skip when <= 0; bound
        g_RowStartTable_5b9a38[i] = i * g_FrameWidth_5b3f90;            // re-read 004715de
        ((int32_t *)g_pBuf_5bc4e8)[i] = i * g_FramePitch2_5b3f88;  // 004715b6..da (int32 row table, view D11)
    }
}
RE_REPLACE_SIG(0x00470d20, GraphicsEngine_Init, "src/game/projectile.cpp", "a1904a5700");

// ---- bitmap-font init (0x004715f0 / 0x00471650): five font records at 0x005b41b8
// (stride 0x608); rec+0x00 = vertical marker count, rec+0x04 = atlas pixel base,
// glyph entries at rec+0x10 (12 bytes each: {xOffset, y, unk}); the per-range
// {col,row} dword pairs at 0x005565c0; atlas header pointer at [0x005b3930]. ----
#define g_FontRecords_5b41b8        ((uint8_t *)(uintptr_t)0x005b41b8u)
#define kFontRecordSize             0x608
#define g_adwFontRangeStarts_5565c0 ((const int32_t *)(uintptr_t)0x005565c0u)

void __attribute__((fastcall)) Font_ParseGlyphRange(int32_t font, int32_t *ptr, int32_t slot, int32_t rows);

// 0x004715f0: cdecl, plain RET. Self-tested (T18, session 279): the only live
// state is [0x005b3930] and a test can seed a fake header + fake atlas behind
// it. For each of the five records (004715ff..00471646): rec+0x04 =
// the dword at [0x005b3930]+4 (00471604..10), then Font_ParseGlyphRange(font, ptr,
// 0x20/0x40/0x60, 0x20) with the {col,row} pair pointer advancing 8 bytes AFTER each
// call (ADD ESI,8 0047160d/21/31) - the pair index does NOT restart per font.
void __cdecl Font_InitAllFonts(void)
{
    const int32_t *ptr = g_adwFontRangeStarts_5565c0;            // 004715f5 MOV ESI,0x5565c0
    for (int32_t font = 0; font < 5; ++font) {
        uint8_t *rec = g_FontRecords_5b41b8 + (uint32_t)font * kFontRecordSize; // 004715ff LEA
        *(int32_t *)(rec + 0x04) = *(const int32_t *)(g_pFontAtlasHdr_5b3930 + 4); // 00471604..10
        Font_ParseGlyphRange(font, (int32_t *)ptr, 0x20, 0x20);  // 00471614 CALL
        ptr += 2;
        Font_ParseGlyphRange(font, (int32_t *)ptr, 0x40, 0x20);  // 00471624 CALL
        ptr += 2;
        Font_ParseGlyphRange(font, (int32_t *)ptr, 0x60, 0x20);  // 00471634 CALL
        ptr += 2;
    }
}
RE_REPLACE_SIG(0x004715f0, Font_InitAllFonts, "src/game/projectile.cpp", "53565733ff");

// 0x00471650: fastcall(ECX = font index, EDX = int32 ptr[2] = {col,row} of the range
// start, [ESP+4] slot, [ESP+8] rows), RET 8. Scans the font atlas (bytes, row stride
// 0x280) from base = atlas + row*0x280 + col: rec+0x00 counts the marker bytes
// straight DOWN from base+0x500 (column scan), then for each of `rows` rows the byte
// gap to the next marker and the marker run length go into glyph entry
// rec+0x10+slot*12 (+0x00 = run length, +0x04?/+0x08? = x/y per the stores below).
void __attribute__((fastcall)) Font_ParseGlyphRange(int32_t font, int32_t *ptr, int32_t slot, int32_t rows)
{
    uint8_t *rec = g_FontRecords_5b41b8 + (uint32_t)font * kFontRecordSize; // 00471656..63 (IMUL 0x608)
    int32_t atlas = *(int32_t *)(rec + 0x04);        // 00471669 MOV ESI,[EDI+0x5b41bc]
    int32_t col = ptr[0];                            // 00471659 MOV EBX,[EDX]
    int32_t row = ptr[1];                            // 00471650 MOV EAX,[EDX+4]
    uint8_t *base = (uint8_t *)(uintptr_t)atlas + (uint32_t)row * 0x280 + col; // 00471660..7b

    *(int32_t *)(rec + 0x00) = 0;                    // 0047166f MOV dword [EDI+0x5b41b8],0
    uint8_t *pc = base + 0x500;                      // 00471683 LEA EAX,[ESI+0x500]
    while (*pc != 0) {                               // 00471689 TEST CL,CL / 0047168b JZ
        pc += 0x280;                                 // 00471693 ADD EAX,0x280
        *(int32_t *)(rec + 0x00) += 1;               // 00471698 INC EBX / 00471699 MOV [EDI+0x5b41b8]
    }

    int32_t *e = (int32_t *)(rec + 0x10 + (uint32_t)slot * 12u); // 004716a5..b1
    int32_t i = 1;                                   // 004716a9 MOV EAX,1
    int32_t n = rows;                                // 004716b8 MOV EDI,[ESP+0x14]
    do {                                             // LAB_004716bc: first pass unconditional
        while (base[i] == 0)                         // 004716bc CMP byte [ESI+EAX],0 / 004716c2..c9
            i++;
        e[-1] = row + 2;                             // 004716d1 MOV [ECX-4] (y = row + 2)
        e[-2] = col + i;                             // 004716d8 MOV [ECX-8] (x = col + i)
        e[0] = 0;                                    // 004716db MOV dword [ECX],0
        while (base[i] != 0) {                       // 004716e1 CMP / 004716e7..f2
            i++;
            e[0] += 1;
        }
        e += 3;                                      // 004716f4 ADD ECX,0xc
    } while (--n != 0);                              // 004716f7 DEC EDI / 004716f8 JNZ
}
RE_REPLACE_SIG(0x00471650, Font_ParseGlyphRange, "src/game/projectile.cpp", "8b42045356");

// ===========================================================================
// M142l-5: the six blitter-variant pairs that GraphicsEngine_Init installs into the
// .bss fn-ptr slots (kBlitFnSlots16 at :5331 / kBlitFnSlots8 at :5340; the rows under
// "projectile.cpp" in docs/lifted_code_audit.md section 5, lifted.tsv roots 9-18).
// Each slot has a 16-bit and an 8-bit variant; Sprite_TileBlit16Bit (0x0046f8e0) and
// Sprite_MaskedBlit16Bit (0x004704c0) were rebuilt earlier, the ten below are new.
// ===========================================================================

// 0x0046f4f0 (277 B): kBlitFnSlots8[1] -> the 8-bit variant installed in the
// g_pfnDrawGlyphRun slot 0x005b38a0 (16-bit twin 0x0046f610; the DrawGlyphRunFn
// typedef is world.cpp:11952). fastcall(ECX = screen x, EDX = screen y) + 3 stack args
// (colors, desc, clip), RET 0xc (0046f602 C20c00; the ADD ESP,8 at 0046f5ff unwinds the
// SUB ESP,8 frame). Body read IN FULL vs asm 0046f4f0..0046f602 THIS session.
// args: clip = {left, top, right, bottom} dwords (the four clamps read arg3+4/+0/+0xc/+8
// at 0046f530/557/575/587); desc = SpriteBlitDesc (struct above): srcX(+0x04) source byte
// offset in the row, srcY(+0x06) row index into the [pixA+0x14] row table, w(+0x08)/
// h(+0x0a) size, hotX/hotY(+0x0c/+0x0e) subtracted from the register args,
// pixA(+0x10) = row-record header: MOVSX word[+0] = source row pitch in bytes,
// dword[+0x14] = row pointer table. colors = the 255-entry remap: the original DEC's the
// arg1 pointer (0046f50d) and the inner loop indexes [colors-1 + pixel], so the C form is
// colors[pixel-1]; pixel 0 is transparent (0046f5d0-5d2 skips the store).
// Destination: g_RowStartTable_5b9a38[y] holds BYTE indices in the 8-bit mode
// (0047145a-6a sets g_FrameWidth_5b3f90 = pitch in bytes, 004715de fills the table), so
// dst = g_BackBufferBits + rowStart[y] + x (0046f5af-5c8); row advance
// = g_FrameWidth_5b3f90 - w (0046f5e7-5ee), source row advance = sheetPitch - w
// (0046f5f0-5f6, the sheet pitch parked in the arg3 slot at 0046f5ab).
void __attribute__((fastcall)) GlyphRun_Blit8Bit(int32_t xCall, int32_t yCall,
                                                 const uint8_t *colors,
                                                 const SpriteBlitDesc *desc,
                                                 const int32_t *clip)
{
    int32_t y = yCall - desc->hotY;             // 0046f4fa-4fe (ESI)
    int32_t x = xCall - desc->hotX;             // 0046f507-0b (ECX, MOV EDI,ECX 0046f512)
    int32_t w = desc->w;                        // 0046f524 (EBP)
    int32_t h = desc->h;                        // 0046f528 (EBX)
    int32_t srcX = desc->srcX;                  // 0046f50e, the E-0x8 frame cell (0046f514)
    int32_t srcRow = desc->srcY;                // 0046f518, parked in the arg2 slot (0046f52c)
    const uint8_t *pal = colors - 1;            // 0046f50d DEC + 0046f520 slot store

    if (y < clip[1]) {                          // 0046f530-39 CMP ESI,[arg3+4] / JGE skip
        int32_t d = clip[1] - y;
        srcRow += d;                            // 0046f545 ADD (arg2 slot cell)
        h += y - clip[1];                       // 0046f553 ADD EBX,ESI (ESI = y - clip[1])
        y = clip[1];                            // 0046f555 MOV ESI,ECX
    }
    if (x < clip[0]) {                          // 0046f557-5b CMP EDI,[arg3] / JGE skip
        int32_t d = clip[0] - x;
        srcX += d;                              // 0046f561-67 (E-0x8 cell)
        w -= d;                                 // 0046f571-73 (ECX = old x, SUB clip[0])
        x = clip[0];                            // 0046f565 MOV ECX,EDI / 0046f56f
    }
    if (y + h > clip[3]) h = clip[3] - y;       // 0046f575-81
    if (x + w > clip[2]) w = clip[2] - x;       // 0046f583-94
    if (h <= 0 || w <= 0) return;               // 0046f596-9c TEST/JLE x2 -> 0046f5fb

    const uint8_t *hdr = (const uint8_t *)desc->pixA;           // 0046f59e [desc+0x10]
    int32_t sheetPitch = (int32_t)*(const int16_t *)hdr;        // 0046f5a1 MOVSX word[+0]
    const int32_t *rowTab = *(const int32_t *const *)(hdr + 0x14); // 0046f5a4 MOV EDX,[EAX+0x14] (BlitSheet::rows8)
    const uint8_t *src = (const uint8_t *)(uintptr_t)(rowTab[srcRow] + srcX); // 0046f5b5 + 0046f5bf
    uint8_t *dst = g_FrameBits_5b8a08
                 + (uint32_t)(g_RowStartTable_5b9a38[y] + x);   // 0046f5af/5bc + 5c6(x) + 5c8(bits)
    for (int32_t iy = h; iy != 0; --iy) {       // 0046f5ca MOV EDI,EBX; 0046f5f8-5f9 DEC/JNZ
        for (int32_t ix = w; ix != 0; --ix) {   // 0046f5cc MOV ESI,EBP; 0046f5e4-45 DEC/JNZ
            uint8_t p = *src;                   // 0046f5ce MOV AL,[EDX]
            if (p != 0)                         // 0046f5d0-5d2 TEST AL,AL / JZ skip store
                *dst = pal[p];                  // 0046f5d4-5e0 = colors[p-1]
            ++src;                              // 0046f5e2
            ++dst;                              // 0046f5e3
        }
        dst += g_FrameWidth_5b3f90 - w;         // 0046f5e7-5ee (re-read global per row)
        src += sheetPitch - w;                  // 0046f5f0-5f6 (sheet pitch from the slot)
    }
}
RE_REPLACE_SIG(0x0046f4f0, GlyphRun_Blit8Bit, "src/game/projectile.cpp", "83ec088b44");

// 0x0046f610 (311 B): kBlitFnSlots16[1] -> the 16-bit variant installed in the same
// g_pfnDrawGlyphRun slot 0x005b38a0. fastcall(x, y) + (colors, desc, clip), RET 0xc
// (0046f744). Body read IN FULL vs asm 0046f610..0046f744 THIS session; the slot reads
// and the four clamps match the 8-bit twin above (top 0046f64f-55, left 0046f673-77,
// bottom 0046f691-99, right 0046f6a3-ab, both emptiness tests 0046f6b2-6bc). Differences:
// the pixel is remapped through TWO tables - colors[pixel-1] gives a byte index
// (0046f6f9-706: AND 0xff, XOR EDX / MOV DL,[EDI+EAX]), and that index selects a WORD
// from the 16-bit palette at dword[pixA+0x10] (0046f6c4, 0046f709 MOV AX,[EBX+EDX*2]);
// dest = g_BackBufferBits + (rowStart[y]+x)*2 (0046f6e3-6f2), row advance
// = 2*(g_FrameWidth_5b3f90 - w) (0046f723-34) while the source row advance is still
// sheetPitch - w BYTES (0046f71f-2d, source stays an 8-bit-indexed sheet).
void __attribute__((fastcall)) GlyphRun_Blit16Bit(int32_t xCall, int32_t yCall,
                                                  const uint8_t *colors,
                                                  const SpriteBlitDesc *desc,
                                                  const int32_t *clip)
{
    int32_t y = yCall - desc->hotY;             // 0046f61a-1e (EDX)
    int32_t x = xCall - desc->hotX;             // 0046f624-28 (ECX)
    int32_t w = desc->w;                        // 0046f643 (EBP)
    int32_t h = desc->h;                        // 0046f64b (EDI)
    int32_t srcX = desc->srcX;                  // 0046f637, E-0x8 cell (0046f63f)
    int32_t srcRow = desc->srcY;                // 0046f62e, parked in the arg2 slot (0046f632)
    const uint8_t *pal = colors - 1;            // 0046f636 DEC + 0046f63b slot store

    if (y < clip[1]) {                          // 0046f64f-55 CMP EDX,[arg3+4] / JGE skip
        int32_t d = clip[1] - y;
        srcRow += d;                            // 0046f661/667 (arg2 slot cell)
        h += y - clip[1];                       // 0046f66f ADD EDI,EDX (EDX = y - clip[1])
        y = clip[1];                            // 0046f671 MOV EDX,ESI
    }
    if (x < clip[0]) {                          // 0046f673-77 CMP ECX,[arg3] / JGE skip
        int32_t d = clip[0] - x;
        srcX += d;                              // 0046f67d-83 (E-0x8 cell)
        w -= d;                                 // 0046f68d-8f (ECX = old x)
        x = clip[0];                            // 0046f681 MOV ESI,ECX / 0046f68b
    }
    if (y + h > clip[3]) h = clip[3] - y;       // 0046f691-9d
    if (x + w > clip[2]) w = clip[2] - x;       // 0046f69f-b0
    if (h <= 0 || w <= 0) return;               // 0046f6b2-6bc JLE -> 0046f73d

    const uint8_t *hdr = (const uint8_t *)desc->pixA;           // 0046f6be
    int32_t sheetPitch = (int32_t)*(const int16_t *)hdr;        // 0046f6c1 MOVSX word[+0]
    const uint16_t *pal16 = (const uint16_t *)(uintptr_t)       // 0046f6c4 [hdr+0x10]
        *(const uint32_t *)(hdr + 0x10);
    const int32_t *rowTab = *(const int32_t *const *)(hdr + 0x14); // 0046f6c7 MOV EAX,[EAX+0x14] (rows8)
    const uint8_t *src = (const uint8_t *)(uintptr_t)(rowTab[srcRow] + srcX); // 0046f6da + 6e1
    uint16_t *dst = (uint16_t *)(g_FrameBits_5b8a08
                 + (uint32_t)((g_RowStartTable_5b9a38[y] + x) * 2));  // 0046f6e3-6f2
    for (int32_t iy = h; iy != 0; --iy) {       // arg2 slot counter (0046f6d2, 0046f72f-3b)
        for (int32_t ix = w; ix != 0; --ix) {   // arg3 slot counter (0046f6f5, 0046f710-1d)
            uint8_t p = *src;                   // 0046f6f9 MOV AL,[ESI]
            if (p != 0) {                       // 0046f6fb-6fd TEST/JZ skip
                uint8_t ci = pal[p];            // 0046f6ff-706 = colors[p-1]
                *dst = pal16[ci];               // 0046f709 MOV AX,[EBX+EDX*2]
            }
            ++src;                              // 0046f714
            ++dst;                              // 0046f715 ADD ECX,2
        }
        src += sheetPitch - w;                  // 0046f71f-72d
        dst += g_FrameWidth_5b3f90 - w;         // 0046f723/2b + 734 LEA [ECX+EDX*2]
    }
}
RE_REPLACE_SIG(0x0046f610, GlyphRun_Blit16Bit, "src/game/projectile.cpp", "83ec088b44");

// 0x0046ee20 (310 B): kBlitFnSlots8[0] -> the 8-bit variant installed in the g_DrawSprite
// slot 0x005b3a4c (16-bit twin 0x0046ef60 below; call sites documented at
// st_world_editor.cpp:720 / st_world.cpp:2732: fastcall(x, y, desc, clip, flag) RET 0xc,
// flag pushed as 0 or 1). Body read IN FULL vs asm 0046ee20..0046ef53 THIS session.
// Same desc (SpriteBlitDesc) and same 4-dword clip {left, top, right, bottom}; clamps:
// top 0046ee5d-62 (adjusts srcRow(+0x06) and h(+0x0a)), left 0046ee84-88 (srcX(+0x04) and
// w(+0x08)), bottom 0046ee9e-a9, right 0046eeb1-be, emptiness 0046eec8-d2. NO colors arg:
// pixels copy at face value. flag (arg3) selects the two inner loops: flag != 0 =
// transparent (0046ef16-1c: TEST DL / JZ skips the store, pixel 0 stays), flag == 0 =
// plain overwrite INCLUDING pixel 0 (0046ef3c-40: no TEST). Row advances src +=
// sheetPitch - w (0046eedb/e41), dst += g_FrameWidth_5b3f90 - w (0046eee3-e9).
void __attribute__((fastcall)) Sprite_Draw8Bit(int32_t xCall, int32_t yCall,
                                               const SpriteBlitDesc *desc,
                                               const int32_t *clip, int32_t flag)
{
    int32_t y = yCall - desc->hotY;             // 0046ee2a-2e (EDX)
    int32_t x = xCall - desc->hotX;             // 0046ee31-35, MOV ESI,ECX 0046ee3b
    int32_t srcRow = desc->srcY;                // 0046ee3d, E-0x8 cell (0046ee41)
    int32_t h = desc->h;                        // 0046ee45, E-0xc cell (0046ee4d)
    int32_t srcX = desc->srcX;                  // 0046ee49, E-0x4 cell (0046ee51)
    int32_t w = desc->w;                        // 0046ee55, parked in the arg1 slot (0046ee59)

    if (y < clip[1]) {                          // 0046ee5d-62 CMP EDX,[arg2+4] / JGE skip
        srcRow += clip[1] - y;                  // 0046ee68-6e (E-0x8 cell)
        h += y - clip[1];                       // 0046ee70-74 (E-0xc cell)
        y = clip[1];                            // 0046ee82 MOV EDX,ECX
        srcX = desc->srcX;                      // 0046ee7e reloads the E-0x4 cell
    }
    if (x < clip[0]) {                          // 0046ee84-88 CMP ESI,[arg2] / JGE skip
        int32_t d = clip[0] - x;
        srcX += d;                              // 0046ee8a-90
        w -= d;                                 // 0046ee92-96 (arg1 slot, ESI = -d)
        x = clip[0];                            // 0046ee98 MOV ESI,ECX
    }
    if (y + h > clip[3]) h = clip[3] - y;       // 0046ee9e-a9
    if (x + w > clip[2]) w = clip[2] - x;       // 0046eeb1-be
    if (h <= 0 || w <= 0) return;               // 0046eec8-d2 JLE -> 0046ef4c

    const uint8_t *hdr = (const uint8_t *)desc->pixA;           // 0046eed4
    int32_t srcSkip = (int32_t)*(const int16_t *)hdr - w;       // 0046eedb-41 (MOVSX word[+0] - w)
    int32_t dstSkip = g_FrameWidth_5b3f90 - w;  // 0046eee3-e9
    const int32_t *rowTab = *(const int32_t *const *)(hdr + 0x14); // 0046eede MOV EAX,[EAX+0x14] (rows8)
    const uint8_t *src = (const uint8_t *)(uintptr_t)(rowTab[srcRow] + srcX); // 0046eeeb-46ef02
    uint8_t *dst = (uint8_t *)(uintptr_t)g_BackBufferBits
                 + (uint32_t)(g_RowStartTable_5b9a38[y] + x);   // 0046eef9-46ef08
    if (flag != 0) {                            // 0046ef0a-0c TEST arg3 / JZ -> opaque path
        for (int32_t iy = h; iy != 0; --iy) {   // EBX counter (0046ef0e, 0046ef27-28)
            for (int32_t ix = w; ix != 0; --ix) { // arg1 slot (0046ef12, 0046ef20-21)
                uint8_t p = *src;               // 0046ef16 MOV DL,[ECX]
                if (p != 0) *dst = p;           // 0046ef18-1c
                ++dst;                          // 0046ef1e
                ++src;                          // 0046ef1f
            }
            dst += dstSkip;                     // 0046ef23
            src += srcSkip;                     // 0046ef25
        }
    } else {
        for (int32_t iy = h; iy != 0; --iy) {   // EDX counter (0046ef34, 0046ef49-4a)
            for (int32_t ix = w; ix != 0; --ix) { // arg1 slot (0046ef38, 0046ef42-43)
                *dst = *src;                    // 0046ef3c-40 (NO transparency test)
                ++dst;                          // 0046ef40
                ++src;                          // 0046ef41
            }
            dst += dstSkip;                     // 0046ef45
            src += srcSkip;                     // 0046ef47
        }
    }
}
RE_REPLACE_SIG(0x0046ee20, Sprite_Draw8Bit, "src/game/projectile.cpp", "83ec0c8b44");

// 0x0046ef60 (336 B): kBlitFnSlots16[0] -> the 16-bit variant of the g_DrawSprite slot
// 0x005b3a4c, the same fastcall(x, y, desc, clip, flag) RET 0xc shape (0046f0ad).
// Body read IN FULL vs asm 0046ef60..0046f0ad THIS session. Slot-cell differences from
// the 8-bit twin: h(+0x0a) parked in the arg1 slot (0046ef8b), w(+0x08) in the E-0xc
// cell (0046ef97). Clamps match (top 0046ef9b-a0, left 0046efc2-c6, bottom 0046efdc-e5,
// right 0046efef-fc, guards 0046f006-14). The SOURCE is a 16-bit image here: pixels are
// WORDS copied word-for-word, transparency = the whole word 0 (0046f05f-67 with flag
// != 0; flag == 0 -> raw copy loop 0046f08e-97, BX written unconditionally); the row
// pointer table sits at dword[pixA+0x18] (0046f024 - NOT +0x14 like the GlyphRun pair),
// src = rowTab[srcRow] + srcX*2 (0046f035-41), sheet pitch word[pixA+0] counts PIXELS
// (SUB w at 0046f027, advance *(2 at 0046f077/0046f0a1); dst = bits + (rowStart[y]+x)*2
// (0046f038-4c), row advance (g_FrameWidth_5b3f90 - w)*2 (0046f029-2f, 0046f074/0046f09e).
void __attribute__((fastcall)) Sprite_Draw16Bit(int32_t xCall, int32_t yCall,
                                                const SpriteBlitDesc *desc,
                                                const int32_t *clip, int32_t flag)
{
    int32_t y = yCall - desc->hotY;             // 0046ef6a-6e (EDX)
    int32_t x = xCall - desc->hotX;             // 0046ef71-75 (ECX)
    int32_t srcRow = desc->srcY;                // 0046ef7b, E-0x8 cell (0046ef7f)
    int32_t h = desc->h;                        // 0046ef83, parked in the arg1 slot (0046ef8b)
    int32_t srcX = desc->srcX;                  // 0046ef87, E-0x4 cell (0046ef8f)
    int32_t w = desc->w;                        // 0046ef93, E-0xc cell (0046ef97)

    if (y < clip[1]) {                          // 0046ef9b-a0 CMP EDX,[arg2+4] / JGE skip
        srcRow += clip[1] - y;                  // 0046efa2-ac (E-0x8 cell)
        h += y - clip[1];                       // 0046efae-b2 (arg1 slot)
        y = clip[1];                            // 0046efc0 MOV EDX,ESI
        srcX = desc->srcX;                      // 0046efbc reloads the E-0x4 cell
    }
    if (x < clip[0]) {                          // 0046efc2-c6 CMP ECX,[arg2] / JGE skip
        int32_t d = clip[0] - x;
        srcX += d;                              // 0046efc8-ce
        w -= d;                                 // 0046efd0-d4 (E-0xc cell)
        x = clip[0];                            // 0046efd6 MOV ECX,ESI
    }
    if (y + h > clip[3]) h = clip[3] - y;       // 0046efdc-e5
    if (x + w > clip[2]) w = clip[2] - x;       // 0046efef-0046f002
    if (h <= 0 || w <= 0) return;               // 0046f006-14 JLE -> 0046f0a6

    const uint8_t *hdr = (const uint8_t *)desc->pixA;           // 0046f01a
    int32_t srcSkip = (int32_t)*(const int16_t *)hdr - w;       // 0046f021-27 (pitch in pixels - w)
    int32_t dstSkip = g_FrameWidth_5b3f90 - w;  // 0046f029-2f
    const int32_t *rowTab = *(const int32_t *const *)(hdr + 0x18); // 0046f024 MOV EAX,[EAX+0x18] (rows16)
    const uint16_t *src = (const uint16_t *)(uintptr_t)(rowTab[srcRow]
                                                       + (uint32_t)srcX * 2u); // 0046f035 + 0046f041
    uint16_t *dst = (uint16_t *)(g_FrameBits_5b8a08
                 + (uint32_t)((g_RowStartTable_5b9a38[y] + x) * 2));           // 0046f038-4c
    if (flag != 0) {                            // 0046f04f-55 TEST arg3 / JZ -> raw path
        for (int32_t iy = h; iy != 0; --iy) {   // arg1 slot counter (0046f057, 0046f073)
            for (int32_t ix = w; ix != 0; --ix) { // E-0xc counter (0046f05b, 0046f070-71)
                uint16_t p = *src;              // 0046f05f MOV DX,[EAX]
                if (p != 0) *dst = p;           // 0046f062-67 TEST DX / JZ skip store
                ++dst;                          // 0046f06a
                ++src;                          // 0046f06d
            }
            dst += dstSkip;                     // 0046f074 LEA [ECX+EBP*2]
            src += srcSkip;                     // 0046f077 LEA [EAX+EDI*2]
        }
    } else {
        for (int32_t iy = h; iy != 0; --iy) {   // arg1 slot counter (0046f086, 0046f09d)
            for (int32_t ix = w; ix != 0; --ix) { // E-0xc counter (0046f08a, 0046f09a-9b)
                *dst = *src;                    // 0046f08e-97 (NO transparency test)
                ++src;                          // 0046f091
                ++dst;                          // 0046f094
            }
            dst += dstSkip;                     // 0046f09e
            src += srcSkip;                     // 0046f0a1
        }
    }
}
RE_REPLACE_SIG(0x0046ef60, Sprite_Draw16Bit, "src/game/projectile.cpp", "83ec0c8b44");

// 0x0046f220 (339 B): kBlitFnSlots8[2] -> the 8-bit variant installed in the
// g_pfnBlitSpriteZ slot 0x005b3ebc (16-bit twin 0x0046f380 below; call-site shape at
// st_world_editor.cpp:720 / world_editor.cpp:3394: fastcall(x, y, z, desc, clip)
// RET 0xc). Body read IN FULL vs asm 0046f220..0046f370 THIS session.
// Same desc/clip clamps as the DrawSprite pair (top 0046f25d-66 adjusts srcRow(+0x06)
// and h(+0x0a); left 0046f284-88 srcX(+0x04)/w(+0x08); bottom 0046f2a2-a8; right
// 0046f2b0-bb; guards 0046f2c3-6bc). The E-0x8 frame cell starts 0 (0046f22b) and
// becomes 1 when any pixel passes the depth test; the RET 0xc value is that flag
// (0046f365). Per pixel (0046f31f-33d): source BYTE 0 skips without any z read; else
// the WORD z-buffer cell is compared - store happens when NOT (zbuf < z16), i.e.
// zbuf >= z (0046f325-2a: CMP word[ECX],DI / JC skip; DI = low word of the int arg z),
// then dest byte = pixel, zbuf cell = z16 and the flag is set.
// z-buffer addressing: row table g_pBuf_5bc4e8[y] (SHL EDX,2 at 0046f2da then
// [ECX+EDX] 0046f2f2-46f2fa - entries are PIXEL indices, 004715b6-46f5da fills
// i * g_FramePitch2_5b5ff0), base pointer [0x005b7fe8] (g_pZBufferWords), cell =
// base[(zRow[y]+x)*2]. Frame byte addressing exactly as Sprite_Draw8Bit (rowStart
// 5b9a38 + x + bits). Row advances: dst += g_FrameWidth_5b3f90 - w (0046f33f-46),
// z += (g_FramePitch2_5b3f88 - w)*2 (0046f348-4f), src += sheetPitch - w
// (0046f352-58, sheetPitch = MOVSX word[pixA+0] parked in the dead h cell at 0046f2dd/e3).
int32_t __attribute__((fastcall)) Sprite_BlitZ8Bit(int32_t xCall, int32_t yCall,
                                                   int32_t z, const SpriteBlitDesc *desc,
                                                   const int32_t *clip)
{
    int32_t drew = 0;                           // 0046f22b [E-0x8] = 0 / 0046f32f = 1
    int32_t y = yCall - desc->hotY;             // 0046f233-37 (EDX)
    int32_t x = xCall - desc->hotX;             // 0046f239-3d, MOV EDI,ECX 0046f247
    int32_t srcX = desc->srcX;                  // 0046f23f, E-0xc cell (0046f249)
    int32_t h = desc->h;                        // 0046f243, E-0x4 cell (0046f260)
    int32_t srcRow = desc->srcY;                // 0046f24d, arg2 slot (0046f255)
    int32_t w = desc->w;                        // 0046f259 (EBP)
    const int32_t *c2 = clip;                   // 0046f251 EAX = arg3

    if (y < c2[1]) {                            // 0046f25d-66 CMP EDX,[arg3+4] / JGE skip
        srcRow += c2[1] - y;                    // 0046f268-72 (arg2 slot)
        h += y - c2[1];                         // 0046f27c-80 (E-0x4 cell)
        y = c2[1];                              // 0046f282 MOV EDX,ECX
    }
    if (x < c2[0]) {                            // 0046f284-88 CMP EDI,[arg3] / JGE skip
        int32_t d = c2[0] - x;
        srcX += d;                              // 0046f28a-94 (E-0xc cell)
        w -= d;                                 // 0046f29c-a0 (ECX = old x)
        x = c2[0];                              // 0046f292 MOV ECX,EDI / 0046f29c
    }
    if (y + h > c2[3]) h = c2[3] - y;           // 0046f2a2-ac
    if (x + w > c2[2]) w = c2[2] - x;           // 0046f2b0-bf
    if (h <= 0 || w <= 0) return drew;          // 0046f2c3-6bc JLE -> 0046f365

    const uint8_t *hdr = (const uint8_t *)desc->pixA;           // 0046f2d3 [desc+0x10]
    int32_t sheetPitch = (int32_t)*(const int16_t *)hdr;        // 0046f2dd MOVSX word[+0]
    const int32_t *rowTab = *(const int32_t *const *)(hdr + 0x14); // 0046f2e0 MOV ECX,[ESI+0x14] (rows8)
    const uint8_t *src = (const uint8_t *)(uintptr_t)(rowTab[srcRow] + srcX); // 0046f2eb-46f2f8
    // z-buffer cell for (x,y): (g_pBuf_5bc4e8[y] + x) pixels into g_pZBuffer [0x5b7fe8]
    uint16_t *zbuf = (uint16_t *)(g_ZBufferBits
        + (uint32_t)(((int32_t *)g_pBuf_5bc4e8)[y] + x) * 2u);  // 0046f2f2-46f305
    uint8_t *dst = (uint8_t *)(uintptr_t)g_BackBufferBits
                 + (uint32_t)(g_RowStartTable_5b9a38[y] + x);   // 0046f308-46f31b
    const uint16_t z16 = (uint16_t)(uint32_t)z;                 // DI = low word (0046f325)
    for (int32_t iy = h; iy != 0; --iy) {       // arg3-slot counter (0046f2d6, 0046f35a-63)
        for (int32_t ix = w; ix != 0; --ix) {   // EAX = EBP copy (0046f31d, 0046f33c-3d)
            uint8_t p = *src;                   // 0046f31f MOV BL,[ESI]
            if (p != 0) {                       // 0046f321-23 TEST/JZ (no z read/write)
                if (!(*zbuf < z16)) {           // 0046f325-28 CMP word[ECX],DI / JC skip
                    *dst = p;                   // 0046f32a
                    *zbuf = z16;                // 0046f32c
                    drew = 1;                   // 0046f32f
                }
            }
            ++src;                              // 0046f337
            ++zbuf;                             // 0046f338 ADD ECX,2
            ++dst;                              // 0046f33b
        }
        dst += g_FrameWidth_5b3f90 - w;         // 0046f33f-46
        zbuf += g_FramePitch2_5b3f88 - w;       // 0046f348-4f (LEA ECX,[ECX+EAX*2])
        src += sheetPitch - w;                  // 0046f352-58
    }
    return drew;                                // 0046f365 MOV EAX,[E-0x8]
}
RE_REPLACE_SIG(0x0046f220, Sprite_BlitZ8Bit, "src/game/projectile.cpp", "83ec0c5355");

// 0x0046f380 (358 B): kBlitFnSlots16[2] -> the 16-bit variant of the g_pfnBlitSpriteZ
// slot 0x005b3ebc, fastcall(x, y, z, desc, clip) RET 0xc (0046f4e3). Body read IN FULL
// vs asm 0046f380..0046f4e3 THIS session. Same desc/clip clamps (top 0046f3c3-c8,
// left 0046f3e6-ea, bottom 0046f404-0c, right 0046f412-1d, guards 0046f425-2f) and the
// same E-0x8 drawn-flag returned at 0046f4d8. Differences from the 8-bit twin: the
// source is a WORD image (rowTab at dword[pixA+0x18], 0046f443 - like Sprite_Draw16Bit,
// NOT +0x14), transparency = whole source word 0 (0046f48c-8f), the frame destination
// is word-addressed (bits + (rowStart[y]+x)*2, 0046f46f-84) and the z test uses the
// low word of the int z arg (BX loaded 0046f478, 0046f491-94 CMP word[ECX],BX / JC).
// Row advances (0046f4b0-4cc): dst += (g_FrameWidth_5b3f90 - w)*2,
// src += (sheetPitch - w)*2, zbuf += (g_FramePitch2_5b3f88 - w)*2.
int32_t __attribute__((fastcall)) Sprite_BlitZ16Bit(int32_t xCall, int32_t yCall,
                                                    int32_t z, const SpriteBlitDesc *desc,
                                                    const int32_t *clip)
{
    int32_t drew = 0;                           // 0046f395 [E-0x8] = 0 / 0046f49c = 1
    int32_t y = yCall - desc->hotY;             // 0046f38f-93 (EDX), MOV EBX,EDX 0046f3a1
    int32_t srcRow = desc->srcY;                // 0046f39d, arg2 slot (0046f3a3)
    int32_t x = xCall - desc->hotX;             // 0046f3a7-ab (EDX = ECX - hotX)
    int32_t h = desc->h;                        // 0046f3ab, E-0x4 cell (0046f3b1)
    int32_t srcX = desc->srcX;                  // 0046f3b7, E-0xc cell (0046f3bf)
    int32_t w = desc->w;                        // 0046f3bb (EBP)

    if (y < clip[1]) {                          // 0046f3c3-c8 CMP EBX,[arg3+4] / JGE skip
        srcRow += clip[1] - y;                  // 0046f3ca-d4 (arg2 slot)
        h += y - clip[1];                       // 0046f3d6-e2 (E-0x4 cell)
        y = clip[1];                            // 0046f3e4 MOV EBX,ECX
    }
    if (x < clip[0]) {                          // 0046f3e6-ea CMP EDX,[arg3] / JGE skip
        int32_t d = clip[0] - x;
        srcX += d;                              // 0046f3ec-f6 (E-0xc cell)
        w -= d;                                 // 0046f3fe-402 (ECX = old x)
        x = clip[0];                            // 0046f3f4 MOV ECX,EDX / 0046f3fe
    }
    if (y + h > clip[3]) h = clip[3] - y;       // 0046f404-10
    if (x + w > clip[2]) w = clip[2] - x;       // 0046f412-23
    if (h <= 0 || w <= 0) return drew;          // 0046f425-2f JLE -> 0046f4d8

    const uint8_t *hdr = (const uint8_t *)desc->pixA;           // 0046f435
    int32_t sheetPitch = (int32_t)*(const int16_t *)hdr;        // 0046f43c MOVSX word[+0]
    const int32_t *rowTab = *(const int32_t *const *)(hdr + 0x18); // 0046f443 MOV ECX,[ESI+0x18] (rows16)
    const uint16_t *src = (const uint16_t *)(uintptr_t)(rowTab[srcRow]
                                                       + (uint32_t)srcX * 2u); // 0046f44a-51
    uint16_t *zbuf = (uint16_t *)(g_ZBufferBits
        + (uint32_t)(((int32_t *)g_pBuf_5bc4e8)[y] + x) * 2u);  // 0046f454-6c (LEA ESI,EBX*4)
    uint16_t *dst = (uint16_t *)(g_FrameBits_5b8a08
        + (uint32_t)((g_RowStartTable_5b9a38[y] + x) * 2));     // 0046f46f-84
    const uint16_t z16 = (uint16_t)(uint32_t)z;                 // BX (0046f478)
    for (int32_t iy = h; iy != 0; --iy) {       // arg3-slot counter (0046f438, 0046f4cd-d6)
        for (int32_t ix = w; ix != 0; --ix) {   // EAX = EBP copy (0046f487, 0046f4ad-ae)
            uint16_t p = *src;                  // 0046f489 MOV SI,[EDI]
            if (p != 0) {                       // 0046f48c-8f TEST/JZ (no z read/write)
                if (!(*zbuf < z16)) {           // 0046f491-94 CMP word[ECX],BX / JC skip
                    *dst = p;                   // 0046f496
                    *zbuf = z16;                // 0046f499
                    drew = 1;                   // 0046f49c
                }
            }
            ++src;                              // 0046f4a4
            ++zbuf;                             // 0046f4a7
            ++dst;                              // 0046f4aa
        }
        dst += g_FrameWidth_5b3f90 - w;         // 0046f4b0-b7 (LEA EDX,[EDX+EAX*2])
        src += sheetPitch - w;                  // 0046f4ba-4c0 (LEA EDI,[EDI+EAX*2])
        zbuf += g_FramePitch2_5b3f88 - w;       // 0046f4c3-4ca
    }
    return drew;                                // 0046f4d8 MOV EAX,[E-0x8]
}
RE_REPLACE_SIG(0x0046f380, Sprite_BlitZ16Bit, "src/game/projectile.cpp", "83ec0c5355");

// 0x0046f750 (400 B): kBlitFnSlots8[3] -> the 8-bit variant of g_pfnTileSprite slot
// 0x005b3ec0, the sibling of the rebuilt Sprite_TileBlit16Bit 0x0046f8e0 right after it.
// fastcall(ECX = dest x, EDX = dest y) + nine stack args (w, h, ox, oy, maskX, maskY,
// tile, clip, colorKey), RET 0x24 (0046f891 C22400; LAB block 0046f750..0046f8df, the
// opaque path at 0046f894.. read from decomp/strat_all.asm lines 144031-53 THIS
// session). Clamps (top 0046f76f-76 shifts oy/h, left 0046f79a-9e shifts ox/w, bottom
// 0046f7c2-c8, right 0046f7d0-dd) and the ORIGINAL-origin phase tx = (x-ox)&maskX,
// ty = (y-oy)&maskY (0046f7ed-807) match the 16-bit twin exactly; here the pixels are
// BYTES and the row table is BlitSheet::rows8 (+0x14, 0046f852-58: [[tile+0x10]+0x14]
// indexed (srcY+ty)*4), dst = g_BackBufferBits + rowStart5b9a38[y] + x (0046f81b-40,
// byte indices in 8-bit mode), row advance = g_FrameWidth_5b3f90 - w parked in the
// clip slot (0046f81b-2d). Column wrap by maskX every pixel (0046f86f-74 / 0046f8b9-c0
// INC EAX + AND), row phase ty++ AND maskY (0046f882-85 / tail). colorKey != 0 skips
// source 0 bytes (0046f869-6b JZ); colorKey == 0 writes them (0046f8b6-46f8ba, the
// store sits AFTER the index INC/AND there - same value, kept in the loop shape).
void __attribute__((fastcall)) Sprite_TileBlit8Bit(int32_t x, int32_t y, int32_t w, int32_t h,
                                                   int32_t ox, int32_t oy, int32_t maskX,
                                                   int32_t maskY, const SpriteLayoutEntry *tile,
                                                   const BlitClipRect *clip, int32_t colorKey)
{
    int32_t srcY = (int32_t)tile->desc.srcY;   // 0046f75a MOVSX [tile+0x06] (E-0x8 cell)
    int32_t srcX = (int32_t)tile->desc.srcX;   // 0046f75e MOVSX [tile+0x04] (E-0x4 cell)
    int32_t dy = y;
    int32_t dx = x;

    if (y < clip->top) {                       // 0046f76f-96: oy/h shift, dy = top
        dy = clip->top;
        oy += clip->top - y;
        h += y - clip->top;
    }
    if (x < clip->left) {                      // 0046f79a-7c0: ox/w shift, dx = left
        dx = clip->left;
        ox += clip->left - x;
        w += x - clip->left;
    }
    if (dy + h > clip->bottom)                 // 0046f7c2-7ce
        h = clip->bottom - dy;
    if (dx + w > clip->right)                  // 0046f7d0-7e9
        w = clip->right - dx;

    int32_t tx = (x - ox) & maskX;             // 0046f7ed-7fd (original x, adjusted ox)
    int32_t ty = (y - oy) & maskY;             // 0046f801-80b

    if (h <= 0)                                // 0046f809-0d
        return;
    if (w <= 0)                                // 0046f813-15
        return;

    const BlitSheet *sheet = (const BlitSheet *)tile->desc.pixA;  // 0046f852
    int32_t skip = g_FrameWidth_5b3f90 - w;    // 0046f81b-2d
    uint8_t *d = g_FrameBits_5b8a08
               + (uint32_t)(g_RowStartTable_5b9a38[dy] + dx);     // 0046f831-3e
    int32_t rows = h;

    if (colorKey != 0) {                       // 0046f840-42 TEST arg9 / JZ -> opaque
        do {
            const uint8_t *s = sheet->rows8[srcY + ty] + srcX;    // 0046f844-85f
            int32_t t = tx;
            int32_t cnt = w;
            do {
                uint8_t p = s[t];              // 0046f866 MOV DL,[EAX+EBP]
                if (p != 0)                    // 0046f869-6b
                    *d = p;
                d++;                           // 0046f876
                t++;                           // 0046f873
                t &= maskX;                    // 0046f874
                cnt--;                         // 0046f877
            } while (cnt != 0);                // 0046f878
            d += skip;                         // 0046f87e-83
            ty = (ty + 1) & maskY;             // 0046f882/85
            rows--;                            // 0046f887
        } while (rows != 0);                   // 0046f888
    } else {
        do {
            const uint8_t *s = sheet->rows8[srcY + ty] + srcX;    // 0046f894-8af
            int32_t t = tx;
            int32_t cnt = w;
            do {
                uint8_t p = s[t];              // 0046f8b6
                t++;                           // 0046f8b9 (INC sits BEFORE the store here)
                t &= maskX;                    // 0046f8bc
                *d = p;                        // 0046f8ba (no transparency test)
                d++;                           // 0046f8c2
                cnt--;                         // 0046f8c3
            } while (cnt != 0);                // 0046f8c4
            d += skip;                         // 0046f8ca-46fcf
            ty = (ty + 1) & maskY;             // 0046f8ce INC / 0046f8d1 AND
            rows--;                            // 0046f8d3
        } while (rows != 0);                   // 0046f8d4
    }
}
RE_REPLACE_SIG(0x0046f750, Sprite_TileBlit8Bit, "src/game/projectile.cpp", "83ec088b44");

// 0x00470240 (640 B): kBlitFnSlots8[5] -> the 8-bit variant of g_pfnRadarBlitSprite slot
// 0x005b3f6c, the sibling of the rebuilt Sprite_MaskedBlit16Bit 0x004704c0 right after
// it. fastcall(ECX = dest x, EDX = dest y) + (spr, mask, clip, colorKey), RET 0x10
// (00470401 C21000). Body read IN FULL vs asm 00470240..00470401 THIS session; the
// opaque path (colorKey == 0) is LAB 00470404..004704b5 read from decomp/strat_all.asm
// lines 145077-45126 THIS session (block ends exactly at 0x004704c0).
// Same desc/clip reads and clamps as the 16-bit twin (top 0047027d-82 sy/h, left
// 00470298-a0 sx/w, bottom 004702ce-d6, right 004702dc-e8, guards 004702f2-fc). Sprite
// sheet here is the 8-bit copy: rows8 = [[pixA]+0x14] (0047030e/325), sh->width = MOVSX
// word[pixA+0] for srcSkip (00470309-0c), dst = g_BackBufferBits + rowStart5b9a38[dy] +
// dx BYTE-addressed (00470328-3d), dstSkip = g_FrameWidth_5b3f90 - w (00470315-1d).
// The per-pixel mask test is inline (00470370-3ae / 0047041c-45a): the mask desc's
// x(+0x00)/w(+0x08) bounds test the DEST column (signed <,>=), y(+0x02)/h(+0x0a) the
// row, then the mask byte = ms->rows8[maskSrcY(+0x06) + cy - maskY0][maskSrcX(+0x04)
// + cx - maskX0] (004703a5-45a: [[mask+0x10]+0x14] row entry +srcX +cx -x0) must be !=
// 0 for the store. With colorKey != 0 a source byte 0 is skipped BEFORE the mask test
// (0047036b-6e); the opaque path has no source-0 test at all (0047041c straight to the
// mask bounds).
void __attribute__((fastcall)) Sprite_MaskedBlit8Bit(int32_t x, int32_t y,
                                                     const SpriteLayoutEntry *spr,
                                                     const SpriteLayoutEntry *mask,
                                                     const BlitClipRect *clip, int32_t colorKey)
{
    int32_t dy = y - (int32_t)spr->desc.hotY;  // 0047024a-4e (EDI)
    int32_t dx = x - (int32_t)spr->desc.hotX;  // 00470257-5d (E-0x14 cell)
    int32_t sy = (int32_t)spr->desc.srcY;      // 00470261, arg1 slot (00470269)
    int32_t sx = (int32_t)spr->desc.srcX;      // 00470265, E-0xc cell (0047026d)
    int32_t w = (int32_t)spr->desc.w;          // 00470271, E-0x10 cell (00470279)
    int32_t h = (int32_t)spr->desc.h;          // 00470275 (EDX)

    if (dy < clip->top) {                      // 0047027d-82
        sy += clip->top - dy;
        h += dy - clip->top;
        dy = clip->top;
    }
    if (dx < clip->left) {                     // 00470298-a0
        sx += clip->left - dx;
        w += dx - clip->left;
        dx = clip->left;
    }
    if (h + dy > clip->bottom)                 // 004702ce-d6
        h = clip->bottom - dy;
    if (w + dx > clip->right)                  // 004702dc-e8
        w = clip->right - dx;
    if (h <= 0 || w <= 0) return;              // 004702f2-fc JLE -> 004704b6

    const BlitSheet *sh = (const BlitSheet *)spr->desc.pixA;  // 00470302
    int32_t srcSkip = (int32_t)sh->width - w;  // 00470309-0c (E-0x4 cell)
    int32_t dstSkip = g_FrameWidth_5b3f90 - w; // 00470315-1d (E-0x8 cell)
    const uint8_t *s = sh->rows8[sy] + sx;     // 0047030e/321-325/32d (rows8 = [pixA+0x14])
    uint8_t *d = g_FrameBits_5b8a08
               + (uint32_t)(g_RowStartTable_5b9a38[dy] + dx);  // 00470328-33d
    const BlitSheet *ms = (const BlitSheet *)mask->desc.pixA;  // 0047039f/44d [mask+0x10]
    int32_t cy = dy;

    const int32_t maskX0 = (int32_t)mask->desc.x;        // 00470370 MOVSX [mask+0x00]
    const int32_t maskY0 = (int32_t)mask->desc.y;        // 00470381 [mask+0x02]
    const int32_t maskW = (int32_t)mask->desc.w;         // 00470373 [mask+0x08]
    const int32_t maskH = (int32_t)mask->desc.h;         // 00470385 [mask+0x0a]
    const int32_t maskSrcX = (int32_t)mask->desc.srcX;   // 00470399 [mask+0x04]
    const int32_t maskSrcY = (int32_t)mask->desc.srcY;   // 00470393 [mask+0x06]

    for (int32_t rows = h; rows != 0; --rows) { // [E+0x10] counter (00470357, 004703e7)
        int32_t cx = dx;                        // (00470365/416: EDX = ESI)
        for (int32_t cnt = w; cnt != 0; --cnt) {// [E+0x8] counter (00470367, 004703cb)
            if (colorKey == 0 || *s != 0) {     // 0047036b-6e (transparent path only)
                if (cx < maskX0 + maskW && cx >= maskX0) {      // 00470379-7f
                    if (cy < maskY0 + maskH && cy >= maskY0) {  // 0047038b-91
                        if (ms->rows8[maskSrcY + cy - maskY0][maskSrcX + cx - maskX0] != 0)
                            *d = *s;            // 004703b3-3b9 / 00470461-46b
                    }
                }
            }
            ++d;                                // 004703c8
            ++s;                                // 004703c9 (arg1 slot INC)
            ++cx;                               // 004703ca
        }
        d += dstSkip;                           // 004703de
        s += srcSkip;                           // 004703e4
        cy++;                                   // 004703e6
    }
}
RE_REPLACE_SIG(0x00470240, Sprite_MaskedBlit8Bit, "src/game/projectile.cpp", "83ec148b44");

// The span-mask row arrays of [0x005b38a8] (CSpriteSpanMask at world.cpp:5595, built by
// Radar_InitAndGenerateTerrainMap world.cpp:16506): per radar row i, leftMargin[i] = the
// bytes/px the blit skips BEFORE painting (and advances the 16.16 source position by
// len*(stepX,stepY)), activeSpan[i] = pixels painted, rightMargin[i] = the extra DEST
// advance after the row (added to g_FrameWidth_5b3f90 - w).
struct RadarSpanMask {
    const int16_t *leftMargin;   // +0x00
    const int16_t *activeSpan;   // +0x04
    const int16_t *rightMargin;  // +0x08
};

// 0x0046fab0 (954 B): kBlitFnSlots8[4] -> the 8-bit variant installed in the
// g_pfnRadarBlitTerrain slot 0x005b3f80 (16-bit twin 0x0046fe70). Call shape from
// world.cpp:16741 (CALL [0x005b3f80] at 0048bb17): fastcall(ECX = radar-patch desc
// (SpriteBlitDesc: x(+0x00)/y(+0x02) = DEST frame position, w(+0x08)/h(+0x0a) = patch
// size), EDX = g_pSpriteSpanMask_5b38a8) + four stack FLOATS yaw, scale, cx, cy,
// RET 0x10 (0046fd85). Body read IN FULL vs asm 0046fab0..0046fe60 THIS session.
// Source: the radar terrain sheet g_pRadarSpriteSheet_5b7124 (BlitSheet layout:
// dimW = MOVSX word[+0x00] 0046fb07, dimH = MOVSX word[+0x02] 0046fb0e, row table =
// rows8(+0x14) 0046fb00; terrain pixel = rowTab[y][x], BYTE source read 0046fd1f).
// Rotation (x87 chain 0046fab3..0046fba4, x87expr + the FISTP-popping __ftol twin at
// 0x005283d0 verified in asm THIS session): fA = FastMath_Cos(yaw - [0x53c4d4]*
// [0x53c4e0]), fB = FastMath_Cos(yaw); a = ftol(fB*scale*65536.0f) (0046faf2
// FMUL scale / 0046fafa FMUL [0x53c4e8] / ftol 0046fb22 - the session-539 self-test
// caught the missing 65536 factor; 16-bit twin: 0046feb2/feba/fee2),
// b = ftol(fA*scale*65536.0f) (0046fb27-39, [0x0053c4e8] = 65536.0f read by
// Ghidra), c = ftol(fA*scale*(-65536.0f)) (0046fb3e-48, [0x0053c4ec] = -65536.0f),
// d = ftol(cx*(-65536.0f)) (0046fb57-70), e = ftol(cy*(-65536.0f)) (0046fb7a-46fba4).
// 16.16 start (0046fb61-46fbb6): P = h*c + w*a, Q = h*a + w*b;
// x0 = -Div2RoundDown(P) - d, y0 = -Div2RoundDown(Q) - e (CDQ/SUB/SAR halves at
// 0046fb88-8b/46fbaf-b2). Four corner probes gate a fast flag (byte cell E-0x39,
// init 1 at 0046fad5): (x0,y0), (w*a+x0, w*b+y0), (P+x0, Q+y0), (h*c+x0, h*a+y0), each
// >>16 into [0,dimW) x [0,dimH) (JL/JGE at 0046fbc2-46fc70). Flag set = UNCLIPPED
// pixel loop (0046fd12.., no per-pixel range test); flag clear = CLIPPED loop
// (0046fddc.., range test per pixel before the sheet read; source bytes out of bounds
// are skipped). Per row i (0..h-1, 0046fccc-46fd78): if leftMargin[i] != 0 (len zero-
// extended 0046fce1) the row starts at (x0+a*len, y0+b*len) 16.16 and DEST advances
// len BYTES (8-bit); paint activeSpan[i] pixels (source byte 0 stays); dest advances
// rightMargin[i] + (g_FrameWidth_5b3f90 - w) (0046fd4a-46fd5f); x0 += c, y0 += a
// (0046fd61/46fd68).
void __attribute__((fastcall)) Radar_TerrainBlit8Bit(const SpriteBlitDesc *patch,
                                                     const RadarSpanMask *span,
                                                     float yaw, float scale,
                                                     float cx, float cy)
{
    float fA = FastMath_Cos(yaw - RE_GLOBAL(const float, 0x0053c4d4)
                                * RE_GLOBAL(const float, 0x0053c4e0)); // 0046fab3-46fad5
    float fB = FastMath_Cos(yaw);                                      // 0046fae7-46fae8
    int32_t a = x87_ftol((long double)fB * (long double)scale          // 0046faf2-46fb2f
                         * (long double)RE_GLOBAL(const float, 0x0053c4e8));
    long double fAs = (long double)fA * (long double)scale;            // 0046fb27-2b (80-bit)
    int32_t b = x87_ftol(fAs * RE_GLOBAL(const float, 0x0053c4e8));    // 0046fb31-39 -> [E-0xc]
    int32_t c = x87_ftol(fAs * RE_GLOBAL(const float, 0x0053c4ec));    // 0046fb3e-48 -> [E-0x8]
    int32_t d = x87_ftol((long double)cx * RE_GLOBAL(const float, 0x0053c4ec)); // 0046fb57-70
    int32_t e = x87_ftol((long double)cy * RE_GLOBAL(const float, 0x0053c4ec)); // 0046fb7a-46fba4
    const BlitSheet *src = (const BlitSheet *)(uintptr_t)g_pRadarSpriteSheet_5b7124;
    int32_t dimW = (int32_t)src->width;                                // 0046fb07 [E-0x18]
    int32_t dimH = (int32_t)*(const int16_t *)((const uint8_t *)src + 0x02); // 0046fb0e [E-0x14]
    uint8_t *const *srcRows = src->rows8;                              // 0046fb00 [E-0x30]
    int32_t w = (int32_t)patch->w;                                     // 0046f6f6-46f703
    int32_t h = (int32_t)patch->h;                                     // 0046fafa-46fb12
    int32_t P = h * c + w * a;                                         // 0046fb4d-46fb6c
    int32_t Q = h * a + w * b;                                         // 0046fb93-46fba0
    int32_t x0 = -Div2RoundDown(P) - d;                                // 0046fb86-46fb9e
    int32_t y0 = -Div2RoundDown(Q) - e;                                // 0046fba9-46fbb6

    int32_t allIn = 1;                                                 // byte cell E-0x39
    if ((x0 >> 16) < 0 || (x0 >> 16) >= dimW ||
        (y0 >> 16) < 0 || (y0 >> 16) >= dimH) allIn = 0;               // probe 1 0046fbbc-46fbe8
    else if ((w * a + x0) >> 16 < 0 || (w * a + x0) >> 16 >= dimW ||
             (w * b + y0) >> 16 < 0 || (w * b + y0) >> 16 >= dimH) allIn = 0; // probe 2 0046fbee-46fc17
    if (allIn &&
        ((P + x0) >> 16 < 0 || (P + x0) >> 16 >= dimW ||
         (Q + y0) >> 16 < 0 || (Q + y0) >> 16 >= dimH)) allIn = 0;     // probe 3 0046fc19-46fc4a
    if (allIn &&
        ((h * c + x0) >> 16 < 0 || (h * c + x0) >> 16 >= dimW ||
         (h * a + y0) >> 16 < 0 || (h * a + y0) >> 16 >= dimH)) allIn = 0; // probe 4 0046fc4c-46fc7b

    uint8_t *dst = g_FrameBits_5b8a08
                 + (uint32_t)(g_RowStartTable_5b9a38[(int32_t)patch->y] + (int32_t)patch->x); // 0046fc96-46fcb0
    int32_t rowSkip = g_FrameWidth_5b3f90 - w;                         // 0046fc81-92
    if (h <= 0) return;                                                // 0046fcc0-cc6/46fd8e-94
    for (int32_t i = 0; i < h; ++i) {                                  // EBX, JL 0046fd78/46fe5c
        int32_t curX = x0, curY = y0;                                  // EAX/ECX of the row
        int16_t left = span->leftMargin[i];                            // 0046fcd0-46fd2/46fda0-a2
        if (left != 0) {                                               // 0046fcd8-46fcdb JZ
            uint32_t len = (uint16_t)left;                             // 0046fce1 AND 0xffff
            curX = x0 + a * (int32_t)len;                              // 0046fce7-46fcef
            curY = y0 + b * (int32_t)len;                              // 0046fcd5-46fceb/46fcf5
            dst += len;                                                // 0046fcf7/46fdc5 (bytes)
        }
        int32_t cnt = (uint16_t)span->activeSpan[i];                   // 0046fcfd-46fd08/46fdcb-46fdd6
        for (; cnt != 0; --cnt) {                                      // 0046fd35-3a/46fe17-1c
            int32_t sx = curX >> 16, sy = curY >> 16;                  // SAR 0x10 pairs
            if (allIn || (sx >= 0 && sx < dimW && sy >= 0 && sy < dimH)) { // clip test 0046fde6-46fdf8
                uint8_t p = srcRows[sy][sx];                           // 0046fd1c-46fd1f/46fdfe-46fe01
                if (p != 0) *dst = p;                                  // 0046fd22-26/46fe04-46fe08
            }
            ++dst;                                                     // 0046fd30/46fe12
            curX += a;                                                 // 0046fd31/46fe13 ADD EAX,EBP
            curY += b;                                                 // 0046fd33/46fe15 ADD ECX,ESI(b)
        }
        dst += (uint16_t)span->rightMargin[i] + rowSkip;               // 0046fd48-46fd5f/46fe2a-46fe41
        x0 += c;                                                       // 0046fd61/46fe43 ADD ESI,[E-0x8]
        y0 += a;                                                       // 0046fd68/46fe... ADD ECX,EBP
    }
}
RE_REPLACE_SIG(0x0046fab0, Radar_TerrainBlit8Bit, "src/game/projectile.cpp", "83ec3cd905");

// 0x0046fe70 (971 B): kBlitFnSlots16[4] -> the 16-bit variant of the
// g_pfnRadarBlitTerrain slot 0x005b3f80. Body read IN FULL vs asm 0046fe70..0047023b
// THIS session (asm.py dump 0046fe70..0047019b + decomp/strat_all.asm lines
// 144851-890 for the clipped-row tail and the loop epilogue; the two RET 0x10 exits
// are at 0047014f and after 0047022b). IDENTICAL control flow to
// Radar_TerrainBlit8Bit above - same x87 chain (0046fe73-46ff64: fA = FastMath_Cos(yaw
// - [0x53c4d4]*[0x53c4e0]), fB = FastMath_Cos(yaw), a/b/c/d/e via the popping FISTP
// __ftol twin), same P/Q/x0/y0 (0046ff0d-46ff76), four corner probes (0046ff7c-470035)
// and same span-mask row loop - the ONLY differences: the source row table is
// [terrain+0x18] = rows16 (0046fec0), source pixels are WORDS read word[x*2] with
// word-0 transparency (004700e3-4700ec / 004701cc-01d5), and the dest addressing is
// word-scaled: bits + (rowStart[y]+x)*2 (00470064-6e), left skip len*2 (004700ba/47018f),
// dest step +2 per pixel (004700f7/01e0), row advance (rightMargin + rowSkip)*2
// (0047012b, rowSkip = g_FrameWidth_5b3f90 - w at 00470040-51 - pixels, not bytes).
void __attribute__((fastcall)) Radar_TerrainBlit16Bit(const SpriteBlitDesc *patch,
                                                      const RadarSpanMask *span,
                                                      float yaw, float scale,
                                                      float cx, float cy)
{
    float fA = FastMath_Cos(yaw - RE_GLOBAL(const float, 0x0053c4d4)
                                * RE_GLOBAL(const float, 0x0053c4e0)); // 0046fe73-46fe97
    float fB = FastMath_Cos(yaw);                                      // 0046fea7-46fea8
    int32_t a = x87_ftol((long double)fB * (long double)scale          // 0046feb2/feba/fee2
                         * (long double)RE_GLOBAL(const float, 0x0053c4e8));
    long double fAs = (long double)fA * (long double)scale;            // 0046fee7-46feeb
    int32_t b = x87_ftol(fAs * RE_GLOBAL(const float, 0x0053c4e8));    // 0046fef1-46fef9
    int32_t c = x87_ftol(fAs * RE_GLOBAL(const float, 0x0053c4ec));    // 0046fefe-46ff08
    int32_t d = x87_ftol((long double)cx * RE_GLOBAL(const float, 0x0053c4ec)); // 0046ff17-30
    int32_t e = x87_ftol((long double)cy * RE_GLOBAL(const float, 0x0053c4ec)); // 0046ff3a-46ff64
    const BlitSheet *src = (const BlitSheet *)(uintptr_t)g_pRadarSpriteSheet_5b7124;
    int32_t dimW = (int32_t)src->width;                                // 0046fec7 [E-0x18]
    int32_t dimH = (int32_t)*(const int16_t *)((const uint8_t *)src + 0x02); // 0046fece [E-0x14]
    uint16_t *const *srcRows = src->rows16;                            // 0046fec0 [E-0x30]
    int32_t w = (int32_t)patch->w;                                     // 0046feb6-46fec3
    int32_t h = (int32_t)patch->h;                                     // 0046feca-46fed2
    int32_t P = h * c + w * a;                                         // 0046ff0d-46ff2c
    int32_t Q = h * a + w * b;                                         // 0046ff4f-46ff60
    int32_t x0 = -Div2RoundDown(P) - d;                                // 0046ff46-46ff5c
    int32_t y0 = -Div2RoundDown(Q) - e;                                // 0046ff69-46ff76

    int32_t allIn = 1;                                                 // byte cell E-0x39
    if ((x0 >> 16) < 0 || (x0 >> 16) >= dimW ||
        (y0 >> 16) < 0 || (y0 >> 16) >= dimH) allIn = 0;               // probe 1 0046ff7c-46ffaf
    else if ((w * a + x0) >> 16 < 0 || (w * a + x0) >> 16 >= dimW ||
             (w * b + y0) >> 16 < 0 || (w * b + y0) >> 16 >= dimH) allIn = 0; // probe 2 0046ffb7-46ffde
    if (allIn &&
        ((P + x0) >> 16 < 0 || (P + x0) >> 16 >= dimW ||
         (Q + y0) >> 16 < 0 || (Q + y0) >> 16 >= dimH)) allIn = 0;     // probe 3 0046ffe0-47000d
    if (allIn &&
        ((h * c + x0) >> 16 < 0 || (h * c + x0) >> 16 >= dimW ||
         (h * a + y0) >> 16 < 0 || (h * a + y0) >> 16 >= dimH)) allIn = 0; // probe 4 00470011-35

    uint16_t *dst = (uint16_t *)(g_FrameBits_5b8a08
                 + (uint32_t)((g_RowStartTable_5b9a38[(int32_t)patch->y]
                               + (int32_t)patch->x) * 2));             // 00470055-6e
    int32_t rowSkip = g_FrameWidth_5b3f90 - w;                         // 00470040-51
    if (h <= 0) return;                                                // 00470083-89/470158-15e
    for (int32_t i = 0; i < h; ++i) {                                  // EBX, JL 00470142
        int32_t curX = x0, curY = y0;
        int16_t left = span->leftMargin[i];                            // 00470095-9b/47016a-170
        if (left != 0) {
            uint32_t len = (uint16_t)left;                             // 004700a4 AND 0xffff
            curX = x0 + a * (int32_t)len;                              // 004700aa-4700b2
            curY = y0 + b * (int32_t)len;                              // 004700a0-4700b8
            dst += len;                                                // 004700ba/47018f (words)
        }
        int32_t cnt = (uint16_t)span->activeSpan[i];                   // 004700c1-4700cc/470196-19f
        for (; cnt != 0; --cnt) {
            int32_t sx = curX >> 16, sy = curY >> 16;
            if (allIn || (sx >= 0 && sx < dimW && sy >= 0 && sy < dimH)) { // 004701b1-4701c3
                uint16_t p = srcRows[sy][sx];                          // 004700e3/4701cc word read
                if (p != 0) *dst = p;                                  // 004700e7-4700ec/01d0-1d5
            }
            ++dst;                                                     // 004700f7/01e0 ADD EDX,2
            curX += a;                                                 // 004700fa/01e3
            curY += b;                                                 // 004700fc/01e5
        }
        dst += (uint16_t)span->rightMargin[i] + rowSkip;               // 00470115-47012b/01fe-020b
        x0 += c;                                                       // 00470124 ADD EDI,[E-0x8]
        y0 += a;                                                       // 00470132 ADD ECX,EBP
    }
}
RE_REPLACE_SIG(0x0046fe70, Radar_TerrainBlit16Bit, "src/game/projectile.cpp", "83ec3cd905");
