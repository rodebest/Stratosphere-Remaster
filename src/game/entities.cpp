// Stratosphere remaster - src/game/entities.cpp
//
// World static entities, the "CWorld*Entity" family that docs/subsystems/terrain_map.md
// 4.5 maps to 0x00463920..0x00466540: a turret (vtbl 0x0053c2f8, terrain_map.md:55),
// a popup turret (0x0053c330) and a lava vent (0x0053c350), each built on the
// static-entity base ctor 0x00465af0 and driven by the placed object (component.h
// CEditorPlacedObject) stored at entity+0x04.
//
// This chunk: the three ctors (0x00463920 / 0x00463d20 / 0x00464030), the stat init
// (0x004639c0) and the target scan / validation pair (0x00463b70 / 0x00463c30).
// The remaining 19 functions of M066 land in the next chunks.

// x87.h protocol: build.ps1 compiles -std=gnu++17, whose x87 default is
// excess-precision=fast - a `float` local may then keep an unrounded 80-bit value in
// a register. Triangle3D_UnitNormal failed the differential with exactly that (len2
// off by 16x: the FLOAT FST/FSTP temps must really round). Force standard rounding.
#pragma GCC optimize("excess-precision=standard")

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../core/re.h"
#include "../data/globals.h"
#include "component.h"
#include "containers.h" // CDynArray (the +0x70 point list of the ledge mesh builder)
#include "mpsetup.h"   // CNetSession / CNetWorldSyncManager behind [0x00574644]
#include "x87.h"       // x87_fsqrt (FSQRT opcode) for 0x004652f0

// ----------------------------------------------------------------------------- types

// The record a placed object reaches through CEditorPlacedObject.dw0e0 (0x0e0).
// The tag search below walks the 114 0x9c-byte records starting at 0x005acc71 - the
// same array projectile.h calls PROJ_ARCHETYPES (0x005acc70, sizeof 0x9c) - but the
// float at +0x0a used by PopupTurret_Ctor is NOT the ProjArchetype layout (there
// +0x0a is int16 unk_0a and +0x0c the float baseDamage). Pinned only to the offsets
// this batch actually touches.
#pragma pack(push, 1)
struct PlacedObjArchetype {
    uint8_t unk_00[0x0a];
    float   value_0a;                        // 0x0a
};
#pragma pack(pop)
static_assert(sizeof(PlacedObjArchetype) == 0x0e, "PlacedObjArchetype size");
static_assert(offsetof(PlacedObjArchetype, value_0a) == 0x0a, "PlacedObjArchetype::value_0a");

// Base of the CWorld*Entity family (base ctor 0x00465af0; the turret ctor overwrites
// [self] with 0x0053c2f8 right after it, 00463933, and stores arg2 into +0x04 at 00463970).
struct CStaticEntity {
    void                *vtbl;               // 0x00
    CEditorPlacedObject *obj;                // 0x04
    uint32_t             slot08;             // 0x08 / 0x0c: written from arg1 by the
    uint32_t             slot0c;             //       base ctor; the turret code below
                                             //       reads them as floats
    uint32_t             seq10;              // 0x10
    uint32_t             dmgA14;             // 0x14
    uint32_t             dmgB18;             // 0x18
    int32_t              isAuthority1c;      // 0x1c
    uint32_t             counter20;          // 0x20
};
static_assert(sizeof(CStaticEntity) == 0x24, "CStaticEntity size");
static_assert(offsetof(CStaticEntity, obj) == 0x04, "CStaticEntity::obj");
static_assert(offsetof(CStaticEntity, counter20) == 0x20, "CStaticEntity::counter20");

// CWorldTurretEntity view; the popup and lava ctors re-store their own vtable into
// +0x00 of this same shape, so all three share the layout below.
struct CWorldTurretEntity {
    void                *vtbl;               // 0x00: 0x0053c2f8 turret / 0x0053c330 popup
                                             //       / 0x0053c350 lava vent
    CEditorPlacedObject *obj;                // 0x04
    float                posX;               // 0x08
    float                posZ;               // 0x0c
    uint8_t              unk_010[0x24 - 0x10];
    int32_t              burstLeft;          // 0x24: -1 = unlimited
    uint32_t             nextFireTime;       // 0x28
    uint32_t             fireInterval;       // 0x2c: turret obj 0x19c else 5000; popup 3000
    int32_t              archIdx;            // 0x30: archetype tag index (see ArchSearch)
    CFortress           *target;             // 0x34
    uint32_t             nextScanTime;       // 0x38
    uint32_t             scanInterval;       // 0x3c: 1000 (Turret_InitStats)
    float                rangeSq;            // 0x40: (obj 0x1a4)^2 else 90000.0f
};
static_assert(sizeof(CWorldTurretEntity) == 0x44, "CWorldTurretEntity size");
static_assert(offsetof(CWorldTurretEntity, burstLeft) == 0x24, "turret burstLeft");
static_assert(offsetof(CWorldTurretEntity, archIdx) == 0x30, "turret archIdx");
static_assert(offsetof(CWorldTurretEntity, target) == 0x34, "turret target");
static_assert(offsetof(CWorldTurretEntity, rangeSq) == 0x40, "turret rangeSq");

// --------------------------------------------------------------------------- globals

// Archetype-tag index cursors (.data): negative until the first search, then the found
// index. 0x0054a84c (tag 0x1a) is shared by all three ctors (00463939/00463966,
// 00463d39, 00464049); the popup ends on tag 0x1b through 0x0054a850 (00463dfb/00463e26)
// and the lava vent on tag 0x09 through 0x0054a854 (00464095/004640c2).

// .rdata floats (Ghidra read_memory 0x0053c2dc: 00000000 / 3f2aaaab / 47afc880 /
// 41200000 / 3f800000):

// ------------------------------------------------------------------------- callees

#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // component.cpp:70 canonical

// StaticEntity_Ctor (0x00465af0), StaticEntity_ClearDamage (0x00465c80) and
// StaticEntity_InitNetAuthority (0x00465fa0) are rebuilt further down in this TU
// (sessions 263/264); prototypes for the ctors above.
__attribute__((thiscall)) CStaticEntity *StaticEntity_Ctor(CStaticEntity *self, void *a1,
                                                           CEditorPlacedObject *a2);
__attribute__((thiscall)) uint32_t StaticEntity_ClearDamage(CStaticEntity *self);
__attribute__((thiscall)) void StaticEntity_InitNetAuthority(CStaticEntity *self);

// Archetype tag search, inlined at 00463944..00463966 (and again in the popup and lava
// ctors): walk the 114 0x9c-stride records from 0x005acc71 while the cursor is below
// 0x005b11e9, comparing the record byte (tag byte at +1 of the PROJ_ARCHETYPES layout);
// a cursor that walks off the end gives index 114, and the SETGE/DEC/AND at 0046395d..64
// maps any idx >= 0x72 to 0. The result is cached; a cache value >= 0 skips the search.
static int32_t ArchSearch(int32_t *cache, uint8_t tag)
{
    if (*cache >= 0) {
        return *cache;
    }
    uintptr_t cursor = 0x005acc71;
    uint32_t idx = 0;
    while (*(const uint8_t *)cursor != tag) {
        cursor += 0x9c;
        idx++;
        if (cursor >= 0x005b11e9) {          // 00463954 CMP EAX,0x5b11e9 / 00463959 JL
            break;
        }
    }
    int32_t result = (idx >= 0x72) ? 0 : (int32_t)idx;
    *cache = result;
    return result;
}

// -------------------------------------------------------------------- 0x004639c0

// Turret stat init from the placed object's template block (CEditorPlacedObject
// dw19c[0..3] at 0x19c..0x1a8, component.h: "= template->dw0c[0..3]").
// 0x0053c2dc (0.0f) in a field means "use the default".
// Rebuild quirk kept: burstLeft (0x24) is loaded from the FIRE-RATE field (0x19c), not
// from the burst field (0x1a0) it is compared against.
__attribute__((thiscall)) void Turret_InitStats(CWorldTurretEntity *self)
{
    CEditorPlacedObject *o = self->obj;
    const float *tpl = (const float *)&o->dw19c[0];   // 0x19c rate, 0x1a0 burst,
                                                      // 0x1a4 range, 0x1a8 damage
    // M142b (exact-fp sweep): the gates are FCOMP [0x0053c2dc] + TEST AH,0x40 (C3 =
    // equal OR UNORDERED, 004639d5/004639ff/00463a29) - NaN takes the constant branch,
    // where C `== 0.0f` does not; and the conversions CALL __ftol (004639e0/00463a0a:
    // FISTP QWORD, return low dword - out of int32 range gives 0), not the C (int32_t)
    // cast, whose 32-bit FISTP stores the indefinite value 0x80000000 (orig 00000000 vs
    // new 80000000 at [ESI+0x2c]/[ESI+0x24] under --exact-fp). x87_c3/x87_ftol mirror
    // both (src/game/x87.h).
    self->fireInterval = x87_c3(tpl[0], k_fZero_53c2dc)
                             ? 5000u : (uint32_t)x87_ftol(tpl[0]);  // 004639c7-004639ea
    self->burstLeft = x87_c3(tpl[1], k_fZero_53c2dc)
                          ? -1 : x87_ftol(tpl[0]);                  // 004639f1-00463a14
    if (x87_c3(tpl[2], k_fZero_53c2dc)) {                           // 00463a1b-00463a3f
        self->rangeSq = 90000.0f;
    } else {
        float r = tpl[2];
        self->rangeSq = r * r;
    }

    StaticEntity_ClearDamage((CStaticEntity *)self);
    self->scanInterval = 1000;
    self->nextFireTime = 0;
    self->nextScanTime = 0;
}
RE_REPLACE_SIG(0x004639c0, Turret_InitStats, "src/game/entities.cpp", "568bf1578b");

// -------------------------------------------------------------------- 0x00463b70

// Nearest hostile fortress scan. Gate (docs/rebuild_replies_digest.md:905, quoting asm
// 0x463b8c..0x463ba6): team +0x2a0 != obj->i174, and flags2e0 must have bit0 clear or
// bit1 set; both are checked before the distance.
__attribute__((thiscall)) void Turret_ScanNearest(CWorldTurretEntity *self)
{
    CFortress *best = 0;
    float bestD = k_f90001_53c2e4;                    // 90001.0f
    CFortress *f = g_pEntityListHead_574c80;

    if (f != 0) {
        int32_t ownerTeam = self->obj->i174;
        do {
            if (f->team != ownerTeam) {
                uint32_t flags = f->flags2e0;
                if ((flags & 1u) == 0 || (flags & 2u) != 0) {
                    // M144-26 review fix, verified against asm THIS session:
                    // 00463ba8-bbb9 FLD posZ/posX + FSUB dword -> 80-bit dx, dz;
                    // 00463bc0 FST dword [ESP+0xc] spills ONLY dx rounded (ST0 keeps
                    // the unrounded value); 00463bc8 FMUL dword [ESP+0xc] = dx_80 *
                    // (float)dx, 00463bce FMUL ST2 = dz_80 * dz_80, 00463bd0 FADDP:
                    // d2 stays 80-bit. 00463bd4 JZ (TEST ESI,ESI at 00463bbe) skips the
                    // compare when best == 0; 00463bd6 FCOM compares the UNROUNDED d2
                    // against the float bestD and 00463bdc TEST AH,0x1 / JZ 00463be9
                    // updates on C0 = "less OR unordered" (NaN counts as nearer).
                    // 00463be1 FSTP dword rounds d2 only when storing bestD.
                    ld dx = (ld)f->posX - self->posX;
                    ld dz = (ld)f->posZ - self->posZ;
                    float dxs = (float)dx;                    // 00463bc0 FST dword
                    ld d2 = dx * (ld)dxs + dz * dz;
                    if (best == 0 || x87_c0(d2, (ld)bestD)) {
                        bestD = (float)d2;                    // 00463be1 FSTP dword
                        best = f;
                    }
                }
            }
            f = f->next;
        } while (f != 0);
    }

    // 00463bf1-bfd: FLD bestD, FCOMP [ECX+0x40], TEST AH,0x1: C0 = "bestD < rangeSq OR
    // unordered"; JZ 00463c15 (target = 0) only for ordered bestD >= rangeSq, so a NaN
    // bestD or rangeSq keeps target = best (M144-26 fix).
    self->target = x87_c0((ld)bestD, self->rangeSq) ? best : 0;
    self->nextScanTime = self->scanInterval + (uint32_t)g_GameMs;
}
RE_REPLACE_SIG(0x00463b70, Turret_ScanNearest, "src/game/entities.cpp", "83ec088b15");

// -------------------------------------------------------------------- 0x00463c30

// Drop the current target when it left the fortress list or moved out of range.
__attribute__((thiscall)) void Turret_ValidateTarget(CWorldTurretEntity *self)
{
    CFortress *target = self->target;
    if (target == 0) {
        return;
    }

    CFortress *cur = g_pEntityListHead_574c80;
    while (cur != 0 && cur != target) {
        cur = cur->next;
    }

    if (cur != 0) {
        // M144-26 review fix, verified against asm THIS session: 00463c4f-c63 builds
        // 80-bit dx, dz; 00463c65 FST dword [ESP] spills only dx rounded; 00463c6d
        // FMUL dword [ESP] = dx_80 * (float)dx, 00463c73 FMUL ST2 = dz_80^2, FADDP:
        // the 80-bit sum is compared at 00463c77 FCOMP [ECX+0x40] with 00463c7c
        // TEST AH,0x41 (C0|C3 = "d2 <= rangeSq OR unordered") and 00463c81 JNZ returns
        // keeping the target: a NaN distance stays IN range, only a strictly-greater
        // d2 drops it.
        ld dx = (ld)cur->posX - self->posX;
        ld dz = (ld)cur->posZ - self->posZ;
        float dxs = (float)dx;                    // 00463c65 FST dword [ESP]
        ld d2 = dx * (ld)dxs + dz * dz;
        if (x87_c0c3(d2, self->rangeSq)) {
            return;
        }
    }
    self->target = 0;
}
RE_REPLACE_SIG(0x00463c30, Turret_ValidateTarget, "src/game/entities.cpp", "518b513485");

// -------------------------------------------------------------------- 0x00463920

// CWorldTurretEntity ctor, thiscall(self, arg1, arg2), RET 8 (00463983).
// Body asm-checked against decomp/strat_all.asm this session (size 102): base ctor
// 0x00465af0 with ECX = self and both args pushed (00463926..2e), vtable 0x0053c2f8
// (00463933), the tag-0x1a search cached at 0x0054a84c (00463939..66) stored to +0x30,
// obj = arg2 (00463970), InitNetAuthority (00463973), InitStats (0046397a), self in EAX.
__attribute__((thiscall)) CWorldTurretEntity *Turret_Ctor(CWorldTurretEntity *self,
                                                          void *arg1,
                                                          CEditorPlacedObject *arg2)
{
    StaticEntity_Ctor((CStaticEntity *)self, arg1, arg2);
    self->vtbl = kVtbl_WorldTurret_53c2f8;
    self->archIdx = ArchSearch(&g_archTagIdx_54a84c, 0x1a);
    self->obj = arg2;
    StaticEntity_InitNetAuthority((CStaticEntity *)self);
    Turret_InitStats(self);
    return self;
}
RE_REPLACE_SIG(0x00463920, Turret_Ctor, "src/game/entities.cpp", "8b44240456");

// MSVC CRT _ftol bridge (0x005283d0): FLD the float, call the naked crt_ftol clone
// (crt_compat.cpp:1549), keep only EAX — the low dword of the 64-bit chop conversion,
// exactly as the 1998 helper returns (MOV EAX,[EBP-0xc] at 005283ef). Shape copied from
// src/game/d3dapp.cpp:15009 (M124i). Used by PopupTurret_Ctor's spread divisor below.
static inline int32_t ftol_5283d0(float v)
{
    int32_t r;
    uintptr_t addr = (uintptr_t)(void *)&crt_ftol;  // M124i: crt_compat bridge (was 0x005283d0)
    __asm__ volatile(
        "flds %[v]\n\t"
        "call *%[addr]"
        : "=a"(r)
        : [v] "m"(v), [addr] "r"(addr)
        : "ecx", "edx", "cc", "memory");
    return r;
}

// -------------------------------------------------------------------- 0x00463d20

// CWorldPopupTurretEntity ctor, same base and tag-0x1a search, then the popup vtable
// and its own defaults; ends by re-indexing with tag 0x1b (digest line 906, 0x00463e09).
__attribute__((thiscall)) CWorldTurretEntity *PopupTurret_Ctor(CWorldTurretEntity *self,
                                                               void *arg1,
                                                               CEditorPlacedObject *arg2)
{
    StaticEntity_Ctor((CStaticEntity *)self, arg1, arg2);
    self->vtbl = kVtbl_WorldTurret_53c2f8;
    self->archIdx = ArchSearch(&g_archTagIdx_54a84c, 0x1a);
    self->obj = arg2;
    StaticEntity_InitNetAuthority((CStaticEntity *)self);
    Turret_InitStats(self);                 // the hook at 0x004639c0 takes this call
    self->vtbl = kVtbl_PopupTurret_53c330;
    self->fireInterval = 3000;
    self->burstLeft = -1;
    self->rangeSq = 360000.0f;
    self->nextFireTime = (uint32_t)(Crt_Rand() % 3000) + (uint32_t)g_GameMs;

    // Spread the first shot over one archetype period (asm 00463db8..00463df5, checked
    // against decomp/strat_all.asm this session): the count is 1.0f([0x0053c2ec]) divided
    // by the float at [obj+0xe0]'s record +0x0a, truncated through __ftol (0x005283d0) as
    // the IDIV divisor; the remainder of the second rand() is scaled back by that same
    // +0x0a float and stored at placed-object 0xe8. obj is re-read from [ESI+4].
    CEditorPlacedObject *o = self->obj;                    // 00463db8 MOV EDX,[ESI+4]
    PlacedObjArchetype *arch = (PlacedObjArchetype *)o->dw0e0;   // 00463dbb MOV EAX,[EDX+0xe0]
    float count = k_fOne_53c2ec / arch->value_0a;          // 00463d98 FLD; 00463dc1 FDIV [+EAX+0xa]
    // 00463dcd FLD slot; 00463dd3 CALL 0x005283d0; 00463dd8 MOV ECX,EAX.
    // __ftol converts ST(0) with FISTP QWORD in chop mode (005283e2 FLDCW chop,
    // 005283e9 FISTP qword ptr [EBP-0xc]) and returns only the LOW dword
    // (005283ef MOV EAX,[EBP-0xc]): a count outside int32 wraps mod 2^32. A plain
    // C (int32_t) cast uses a 32-bit FISTP and yields INT_MIN there instead, which
    // changes the IDIV remainder (diff_emulate 0x00463d20 repro: count ~1e14,
    // orig divisor 0xF351C000 vs new 0x80000000). Same bridge + shape as
    // src/game/d3dapp.cpp ftol_5283d0 (124i).
    int32_t divisor = ftol_5283d0(count);
    *(float *)&o->clear0e4[(0xe8 - 0xe4) / 4] =            // 00463df5 FSTP [EAX+0xe8]
        (float)(Crt_Rand() % divisor) * arch->value_0a;

    self->archIdx = ArchSearch(&g_archTagIdx_54a850, 0x1b);
    return self;
}
RE_REPLACE_SIG(0x00463d20, PopupTurret_Ctor, "src/game/entities.cpp", "8b44240456");

// -------------------------------------------------------------------- 0x00464030

// CWorldLavaVentEntity ctor: base, tag 0x1a, InitStats, then the vent vtable and a
// final tag-0x09 re-index (digest line 906, 0x004640a5).
__attribute__((thiscall)) CWorldTurretEntity *LavaVent_Ctor(CWorldTurretEntity *self,
                                                            void *arg1,
                                                            CEditorPlacedObject *arg2)
{
    StaticEntity_Ctor((CStaticEntity *)self, arg1, arg2);
    self->vtbl = kVtbl_WorldTurret_53c2f8;
    self->archIdx = ArchSearch(&g_archTagIdx_54a84c, 0x1a);
    self->obj = arg2;
    StaticEntity_InitNetAuthority((CStaticEntity *)self);
    Turret_InitStats(self);
    self->vtbl = kVtbl_LavaVent_53c350;
    self->archIdx = ArchSearch(&g_archTagIdx_54a854, 0x09);
    return self;
}
RE_REPLACE_SIG(0x00464030, LavaVent_Ctor, "src/game/entities.cpp", "8b44240456");

// =============================================================== floatstone deposits
//
// Chunk 2 (P066c/P066d): the CWorldFloatstoneDeposit family of terrain_map.md:212 -
// ctor 0x00464280, timer reset 0x00464420, host update 0x00464480, projectile hit
// 0x00464680, damage 0x004646c0, net-id registration 0x00464960, matrix helper 0x00464a00.

// Deposit object. NO vtable: +0x00 is the placed-object pointer
// (MOV dword ptr [ESI],EAX at 00464298, ctor asm session 262).
struct CWorldFloatstoneDeposit {
    CEditorPlacedObject *obj;        // 0x00
    float                matrix[16]; // 0x04: world matrix (Matrix_CopyOrtho dst = self+4,
                                     //       LEA EDX,[ESI + 0x4] at 004642e5)
    float                archVal;    // 0x44: dword copy of archetype +0x0a (004642bf/42c2)
    uint32_t             flag48;     // 0x48: 1 = next Update schedules the check
    uint32_t             period;     // 0x4c: 0x400
    uint32_t             nextCheck;  // 0x50
    uint32_t             shift;      // 0x54: 10 (log2 period)
    uint32_t             nearby;     // 0x58: fortress within 12 units XZ
    uint32_t             cooldown;   // 0x5c
    uint32_t             isHost;     // 0x60: local player slot == 0
    uint32_t             netId;      // 0x64
    uint32_t             seq;        // 0x68
};
static_assert(sizeof(CWorldFloatstoneDeposit) == 0x6c, "deposit size");
static_assert(offsetof(CWorldFloatstoneDeposit, matrix) == 0x04, "deposit matrix");
static_assert(offsetof(CWorldFloatstoneDeposit, seq) == 0x68, "deposit seq");

// .rdata float constants 0x0053c378..0x0053c3a0 (Ghidra read_memory this session,
// 0x0053c378: 0.5 / 0.25 / 0.0 / 14400.0 / 0.1 / 3.0 / 2.0 / 0.75 / 1.0 / -1.0 /
// -15.0 / 0.0):

// Player-slot mask words (AND'ed with g_PeerSlotClearMask_5423b8[slot] when the ctor resolves
// the local slot; 00464336..464361, session 262):

// ------------------------------------------------------------------------- callees

// Same canonical names/conventions as mpsetup.cpp:530 / :1199 (mpsetup.h:55-57: the
// player-table methods take ECX = session + 4).
#define CNetPlayerTable_FindSlotByDPID \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const void *), 0x00406310)
#define NetPeerMask_MaskOutPlayerSlot \
    RE_FUNC(void (__attribute__((fastcall)) *)(int32_t), 0x00404510)
// announce net id: ECX = session, EDX = 12-byte packet, plain RET (no ADD ESP at the
// 004643ff call site, session 262). The reply batch names these send ops by opcode.
#define NetSendOp0D \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *, const void *), 0x0040bbc0)

// -------------------------------------------------------------------- 0x00464a00

// Matrix_CopyOrtho: fastcall(src = ECX, dst = EDX), plain RET. Copy the 16 floats, then
// normalise the three basis columns (0/4/8, 1/5/9, 2/6/10) in double precision.
// (docs/rebuild_replies_digest.md:918: brief correct, asm checked.)
__attribute__((fastcall)) void Matrix_CopyOrtho(const float *src, float *dst)
{
    // Bitwise copy: self-test case 43 (session 262) caught this - the ORIGINAL keeps an
    // sNaN payload raw (src 0xff86fdf8 stored unchanged at m[11]), while a plain float
    // dst[i] = src[i] loop compiles to x87 FLD/FSTP and QUIETS the payload (0xffc6fdf8).
    // Same trap as the ReverseVerts swaps fixed in I49; memcpy keeps the bits.
    for (int i = 0; i < 16; i++) {
        memcpy(&dst[i], &src[i], sizeof(float));
    }

    // M142f: the whole chain is 80-bit x87 in 1998 (FLD dword / FMUL dword / FADDP /
    // FSQRT / FDIVR [0x0053c398]=1.0 / FMUL dword / FSTP dword), so the locals are `ld`
    // and the sqrt is the FSQRT opcode (x87.h). A double + __builtin_sqrt chain became a
    // CALL _sqrt in this build (see build/strat_re.exe disasm), which ignores CW=0x007f:
    // under the 24-bit control word 1998's FSQRT result is 24-bit rounded and differs.
    const ld one = (ld)k_fOne_53c398;                 // FDIVR dword [0x0053c398] at 00464a42

    ld s0 = src[0], s4 = src[4], s8 = src[8];
    ld inv0 = one / x87_fsqrt((s4 * s4 + s8 * s8) + s0 * s0); // inner pair (s4sq+s8sq): FADDP ST2,ST0 00464a3a
    dst[0] = (float)(inv0 * s0);                      // FLD ST0; FMUL [EAX] 00464a48/4a
    dst[4] = (float)(inv0 * s4);                      // FMUL [EAX+0x10]; FSTP 00464a52/55
    dst[8] = (float)(inv0 * s8);                      // FMUL [EAX+0x20]; FSTP 00464a58/5b

    ld s1 = src[1], s5 = src[5], s9 = src[9];
    ld inv1 = one / x87_fsqrt((s1 * s1 + s5 * s5) + s9 * s9); // inner pair (s1sq+s5sq): FADDP ST2,ST0 00464a87
    dst[1] = (float)(inv1 * s1);
    dst[5] = (float)(inv1 * s5);
    dst[9] = (float)(inv1 * s9);

    ld s2 = src[2], s6 = src[6], ld_s10 = src[10];
    ld inv2 = one / x87_fsqrt((s2 * s2 + s6 * s6) + ld_s10 * ld_s10); // inner pair (s2sq+s6sq): FADDP ST2,ST0 00464ad6; +s10sq
    dst[2] = (float)(inv2 * s2);
    dst[6] = (float)(inv2 * s6);
    dst[10] = (float)(inv2 * ld_s10);
}
RE_REPLACE_SIG(0x00464a00, Matrix_CopyOrtho, "src/game/entities.cpp", "83ec08568b");

// -------------------------------------------------------------------- 0x00464280

// CWorldFloatstoneDeposit ctor, thiscall(self, obj, mtx), RET 8 (0046430e/4387/4410).
// Body read against decomp/strat_all.asm in full this session (size 403) - the
// self-test only covers the [0x00574644] == NULL offline path, so the network half is
// asm-checked:
//  - self +0x4c/+0x50/+0x54/+0x44 = 0, obj stored at +0x00, obj 0xe4/0xe8/0xec = 0
//    (0046428f..42b2); archVal = [archetype+0x0a] when obj+0xe0 != 0 (004642b5..c2)
//  - period 0x400 and shift = 10 from the SHR/INC/CMP-JA loop (004642c5..de);
//    flag48 = 1, +0x58/+0x5c = 0 (004642e8..ee)
//  - Matrix_CopyOrtho(mtx, self+4) with ECX=[ESP+0x24]=mtx, EDX=ESI+4 (004642e1..f1)
//  - [0x00574644] == 0: isHost = 1, seq = 0, EAX = self (004642f6..0e)
//  - session = [sync]; when session+0x30 < 0 and session+0x2c != 0: resolve through
//    0x00406310 (ECX = session+4, arg = &session+0x2c), store result at session+0x30
//    BEFORE the >= 0 test (00464331), and for s >= 0 AND g_5745b4/b8/bc
//    with g_PeerSlotClearMask_5423b8[s] (00464336..61)
//  - isHost = (slot == 0) (SETZ 0046436e); if 0: netId = 0, seq = 0, return (00464378..87)
//  - host: second slot resolution (0046438a reloads [0x574644]) then
//    NetPeerMask_MaskOutPlayerSlot with ECX = slot (CALL 0x00404510 004643b5..b7)
//  - netId = session->counters[slot] (MOV EDX,[EBX+0x4c] 004643bf/004643cf), increment
//    the counter, 12-byte packet {4, obj+0x160, netId} through 0x0040bbc0 with
//    ECX = session, EDX = &pkt (004643de..ff), seq = 0, EAX = self.
__attribute__((thiscall)) CWorldFloatstoneDeposit *Floatstone_Ctor(
    CWorldFloatstoneDeposit *self, CEditorPlacedObject *obj, const float *mtx)
{
    self->period = 0;
    self->nextCheck = 0;
    self->shift = 0;
    self->obj = obj;
    obj->clear0e4[0] = 0;                    // 0046429a MOV [EAX+0xe4]
    obj->clear0e4[1] = 0;                    // 004642a2 MOV [EAX+0xe8] (EBP = 0 each time)
    obj->clear0e4[2] = 0;                    // 004642aa MOV [ECX+0xec]
    self->archVal = 0.0f;                    // 004642b2 MOV [ESI+0x44],EBP

    PlacedObjArchetype *arch = (PlacedObjArchetype *)obj->dw0e0;   // 004642b5
    if (arch != 0) {
        self->archVal = arch->value_0a;      // 004642bf/42c2 dword copy
    }

    // 004642c5..42de: period = 0x400, shift = log2 via the SHR/INC loop (gives 10)
    uint32_t u = 0x400, k = 0;
    self->shift = 0;
    self->period = u;
    do {
        u >>= 1;
        k++;
    } while (u > 1u);
    self->shift = k;

    self->flag48 = 1;                        // 004642e8 MOV [ESI+0x48],EDI (EDI = 1)
    self->nearby = 0;
    self->cooldown = 0;
    Matrix_CopyOrtho(mtx, self->matrix);     // 004642f1 (our hook takes the original call)

    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync == 0) {                         // 004642f6..430e offline: host, seq 0
        self->isHost = 1;
        self->seq = 0;
        return self;
    }

    CNetSession *p = sync->pSession;         // 00464311 MOV EDI,[EAX]
    if (p->nLocalPlayerSlot < 0 && p->dpidLocalPlayer != 0) {   // 00464319 / 00464325
        int32_t s = CNetPlayerTable_FindSlotByDPID((void *)((uint8_t *)p + 4),
                                                   &p->dpidLocalPlayer);
        p->nLocalPlayerSlot = s;             // 00464331 stores before the JL
        if (s >= 0) {
            uint32_t keep = g_PeerSlotClearMask_5423b8[s];   // 00464336
            g_5745b4 &= keep;               // 00464355
            g_5745b8 &= keep;               // 0046435b
            g_5745bc &= keep;               // 00464361
        }
    }

    uint32_t host = (p->nLocalPlayerSlot == 0);        // SETZ 0046436e
    self->isHost = host;
    if (host == 0) {                                   // 00464378..87
        self->netId = 0;
        self->seq = 0;
        return self;
    }

    // 0046438a: the host path re-reads [0x00574644] and the session (same objects) and
    // resolves the slot once more; on success it masks the slot in the net layer.
    if (p->nLocalPlayerSlot < 0 && p->dpidLocalPlayer != 0) {
        int32_t s = CNetPlayerTable_FindSlotByDPID((void *)((uint8_t *)p + 4),
                                                   &p->dpidLocalPlayer);
        p->nLocalPlayerSlot = s;
        if (s >= 0) {
            NetPeerMask_MaskOutPlayerSlot(s);          // 004643b5..b7 ECX = slot
        }
    }

    int32_t slot = p->nLocalPlayerSlot;                // 004643bc
    self->netId = p->pNetIdCounters[slot];             // 004643c2
    p->pNetIdCounters[slot]++;                         // 004643d2..d7
    uint32_t pkt[3];
    pkt[0] = 4;                    // lead dword 4 (004643de; the static-entity base
                                   // 0x00465af0 uses 3, docs/rebuild_replies_digest.md:916)
    pkt[1] = (uint32_t)obj->fileIndex160;              // 004643e6 MOV [EAX+0x160]
    pkt[2] = self->netId;
    NetSendOp0D(p, pkt);                               // 004643ff
    self->seq = 0;                                     // 00464404
    return self;
}
RE_REPLACE_SIG(0x00464280, Floatstone_Ctor, "src/game/entities.cpp", "83ec0c8b44");

// -------------------------------------------------------------------- 0x00464420

// Floatstone_ResetTimers, thiscall(self), plain RET. Same field clears as the ctor
// head (obj 0xe4/0xe8/0xec, archVal) and the period/shift/flag48/nearby/cooldown
// re-init, but NOT the next-check time at +0x50 (docs/rebuild_replies_digest.md:904,
// quoting asm 0x00464455-0x0046446c; self-tested this session).
__attribute__((thiscall)) void Floatstone_ResetTimers(CWorldFloatstoneDeposit *self)
{
    CEditorPlacedObject *o = self->obj;
    o->clear0e4[0] = 0;
    o->clear0e4[1] = 0;
    o->clear0e4[2] = 0;
    self->archVal = 0.0f;

    PlacedObjArchetype *arch = (PlacedObjArchetype *)o->dw0e0;
    if (arch != 0) {
        self->archVal = arch->value_0a;
    }

    uint32_t u = 0x400, k = 0;
    self->shift = 0;
    self->period = u;
    do {
        u >>= 1;
        k++;
    } while (u > 1u);
    self->shift = k;

    self->flag48 = 1;
    self->nearby = 0;
    self->cooldown = 0;
}
RE_REPLACE_SIG(0x00464420, Floatstone_ResetTimers, "src/game/entities.cpp", "8b0133d256");

// x87 FCOM flag semantics used by the guards below (same convention as src/game/x87.h):
// C3 = equal-or-UNORDERED (TEST AH,0x40; JNZ) and "below" = C0 (TEST AH,0x01; JZ else-
// branch means the taken path is below-or-unordered). The long-double operands keep the
// x87 extended-precision comparison; a float NaN always takes the unordered side.
static inline int x87_C3(long double a, long double b) { return !(a < b) && !(a > b); }

// ------------------------------------------------------------------------- callees
// (all four names are from the M066 reply; layouts seen in the asm read this session)
#define NetSendOp40 RE_FUNC(void (__attribute__((fastcall)) *)(void *, const void *), 0x0040cea0)   // ECX = session, EDX = 21-byte packet (0046484b..51)
#define NetSendOp41 RE_FUNC(void (__attribute__((fastcall)) *)(void *, void *, void *, void *), 0x0040cee0) // ECX = session, EDX = &netId, PUSH pos, proj, RET 8 (0046469f..b4)
#define CFreeListPool_GrowByChunk RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x0041ed20)      // ECX = &idPool, PUSH chunkCount (0046499d..a0); canonical name (d3dapp.cpp rebuilds it, I100 ch3)
#define FloatstoneBurst RE_FUNC(void (__attribute__((fastcall)) *)(uint32_t, uint32_t, float, float, float, float, void *), 0x0046b120) // ECX = chunk type, EDX = variant, 5 stack args, RET 0x14 (digest:176; call site 0046492b..4d)

// -------------------------------------------------------------------- 0x004646c0

// Floatstone_ApplyDamage, thiscall(self, pos, damage), RET 8. Body read IN FULL against
// decomp/strat_all.asm this session (size 666); NOT self-testable (spawns chunks through
// the original 0x0046b120 and syncs over the net singleton).
//  - guards exit at 0x00464953: obj f170 / f16c / dw19c[1] each equal-or-UNORDERED with
//    0.0f (FCOMP 0x0053c380 + C3 at 004646c8/46df/46f6), or [0x005acc28] == 0 (0046470d)
//  - f170 -= damage in x87 extended (0046471a); ratio = f170 / f16c (0046472d..33)
//  - ratio < 0.1 OR unordered (FCOM [0x0053c388], C0 branch 00464739..44):
//    dmgSlot = damage + f170 (00464746), f170 = 0, value168 |= 1, and
//    cooldown = g_GameMs + 0x493e0 (300000) when [0x00574644] != 0 else 0 (0046476f..8e)
//  - else chain on the same extended ratio: < 0.25 -> e8 = archVal * 3.0 (x87 0046479d);
//    < 0.5 -> e8 = archVal + archVal (FADD ST0,ST0 004647bb); < 0.75 -> e8 = archVal as a
//    RAW DWORD (MOV 004647d5 - sNaN payload survives); >= 0.75 ordered -> no e8 store
//  - obj+0xec = 0.25 - (1.0 - ratio) * (-1.0) once, in x87 extended (004647de..f4)
//  - net sync only when [0x00574644] != 0 (004647fa): seq++ and a 21-byte packet
//    {netId, seq, depleted byte, f170, e8, ec} as raw dwords through 0x0040cea0 with
//    ECX = session (00464805..51)
//  - chunk spawn ALWAYS runs after that (00464856): camt = burst * dmgSlot / f16c;
//    local pos = proj pos - matrix columns 1/5/9 * -15.0 ([0x0053c3a0]) via FSUBR
//    (pos - m*-15); idx = __ftol(dw19c[0]) clamped [0,7] (004648cb..dd); sel = int8
//    table [0x0054a868 + (rand&3) + idx*4] (MOVSX 004648ed): 0 -> (0x10000, 6),
//    1 -> (0x20000, 7), 2 -> (0x40000, 8), else type = variant = RAW BITS of camt
//    (00464923); 0x0046b120 takes ECX=type, EDX=variant, stack x,y,z, amount=camt,
//    owner = self+4 (RET 0x14).
__attribute__((thiscall)) void Floatstone_ApplyDamage(CWorldFloatstoneDeposit *self,
                                                      const float *pos, float damage)
{
    CEditorPlacedObject *o = self->obj;                       // 004646c6
    if (x87_C3((long double)o->f170, 0.0L)) return;           // 004646c8
    if (x87_C3((long double)o->f16c, 0.0L)) return;           // 004646df
    const float *tpl = (const float *)&o->dw19c[0];           // 0x19c rate, 0x1a0 burst,
                                                              // 0x1a4 range, 0x1a8 damage
    if (x87_C3((long double)tpl[1], 0.0L)) return;            // 004646f6
    if (g_pProjectileList_5acc28 == 0) return;                // 0046470d

    o->f170 = (float)((long double)o->f170 - (long double)damage);   // 0046471a..25
    long double ratio = (long double)o->f170 / (long double)o->f16c; // FDIV 00464733

    float dmgSlot = damage;                                  // damage slot [ESP+0x28]
    if (!(ratio >= (long double)k_f01_53c388)) {             // below-or-unordered 00464739
        dmgSlot = (float)((long double)damage + (long double)o->f170);   // 00464746
        o->f170 = 0.0f;                                    // 00464750
        o->value168 |= 1u;                                 // 00464766
        if (g_NetSession_574644 != 0) {                    // 0046476f
            self->cooldown = (uint32_t)g_GameMs + 0x493e0u;    // 300000 (0046477d)
        } else {
            self->cooldown = 0;                            // 00464787
        }
    } else if (!(ratio >= (long double)k_f025_53c37c)) {     // 00464790
        float v = (float)((long double)self->archVal * (long double)k_f3_53c38c);
        memcpy(&o->clear0e4[1], &v, 4);                     // FSTP [obj+0xe8] 004647a6
    } else if (!(ratio >= (long double)k_fHalf_53c378)) {    // 004647ae
        float v = (float)((long double)self->archVal + (long double)self->archVal);
        memcpy(&o->clear0e4[1], &v, 4);                     // 004647c0
    } else if (!(ratio >= (long double)k_f075_53c394)) {     // 004647c8
        o->clear0e4[1] = *(const uint32_t *)&self->archVal;  // MOV 004647d5: raw dword,
                                                             // an sNaN payload survives
    }

    // 004647de: FLD [0x0053c398]=1.0, FSUB ST0,ST1(ratio), FMUL dword [0x0053c39c],
    // FSUBR dword [0x0053c37c]=0.25 -> all extended. M144-26 note: the operand bytes at
    // 0x0053c39c are 00 00 00 bf = -0.5f (Ghidra read_memory THIS session), NOT -1.0f;
    // the legacy name k_fNeg1_53c39c comes from tools/scripts/data_symbols.tsv
    // (owner-owned) but RE_GLOBAL/rdata.c both use the real value, so behaviour matches
    // the asm. (Old comment said "FMUL -1.0".)
    float ec = (float)((long double)k_f025_53c37c
                       - ((long double)k_fOne_53c398 - ratio) * (long double)k_fNeg1_53c39c);
    memcpy(&o->clear0e4[2], &ec, 4);                         // FSTP [obj+0xec]

    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync != 0) {                                         // 004647fa
        self->seq++;                                         // 0046480b
        uint8_t pkt[21];
        memcpy(&pkt[0],  &self->netId, 4);                   // 0046480c
        memcpy(&pkt[4],  &self->seq, 4);                     // 00464815 (post-INC value)
        uint8_t dep = (uint8_t)(o->value168 & 1u);           // 0046481b MOV CL/AND 1
        pkt[8] = dep;
        memcpy(&pkt[9],  &o->f170, 4);                       // raw dwords 0046482e/38/42
        memcpy(&pkt[13], &o->clear0e4[1], 4);
        memcpy(&pkt[17], &o->clear0e4[2], 4);
        NetSendOp40(sync->pSession, pkt);                    // 00464851
    }

    // 00464856: chunk spawn; camt computed FIRST with FXCH/FDIV (burst * dmgSlot / f16c)
    float camt = (float)(((long double)tpl[1] * (long double)dmgSlot)
                         / (long double)o->f16c);
    const float *m = self->matrix;
    // FSUBR at 004648a5/48b1/48ba: pos[i] - (column * -15.0f), all extended
    float lx = (float)((long double)pos[0] - ((long double)m[1] * (long double)k_fNeg15_53c3a0));
    float ly = (float)((long double)pos[1] - ((long double)m[5] * (long double)k_fNeg15_53c3a0));
    float lz = (float)((long double)pos[2] - ((long double)m[9] * (long double)k_fNeg15_53c3a0));

    int32_t idx = x87_ftol((long double)tpl[0]);                           // __ftol 0x005283d0 004648cb
    if (idx < 0) idx = 0;                                    // 004648d2..d6
    if (idx > 7) idx = 7;                                    // 004648d8..dd
    int32_t sel = (int32_t)*(const int8_t *)
        (uintptr_t)(0x0054a868u + (uint32_t)((Crt_Rand() & 3) + idx * 4));  // 004648e2..ed

    uint32_t ctype, cvar;
    if (sel == 0) {                                          // 00464917
        ctype = 0x10000u;
        cvar = 6u;
    } else if (sel == 1) {                                   // 0046490b
        ctype = 0x20000u;
        cvar = 7u;
    } else if (sel == 2) {                                   // 004648ff
        ctype = 0x40000u;
        cvar = 8u;
    } else {                                                 // 00464923: both = camt bits
        memcpy(&ctype, &camt, 4);
        cvar = ctype;
    }
    FloatstoneBurst(ctype, cvar, lx, ly, lz, camt, self->matrix);   // 0046494d, RET 0x14
}
RE_REPLACE_SIG(0x004646c0, Floatstone_ApplyDamage, "src/game/entities.cpp", "83ec18568b");

// -------------------------------------------------------------------- 0x00464680

// Floatstone_OnHit, thiscall(self, proj, pos), RET 8; 60 bytes, read IN FULL this
// session. Host: damage dword from projectile +0x1bc, ApplyDamage inline (00464687..97).
// Non-host: 0x0040cee0 with ECX = session (from [0x00574644], NO null guard in the
// original), EDX = &self->netId (+0x64), stack (pos, proj) (0046469f..b4).
__attribute__((thiscall)) void Floatstone_OnHit(CWorldFloatstoneDeposit *self,
                                                void *proj, const float *pos)
{
    if (self->isHost != 0) {                                // 00464680 TEST [ESI+0x60]
        float dmg = *(const float *)((uint8_t *)proj + 0x1bc);   // 0046468b raw dword
        Floatstone_ApplyDamage(self, pos, dmg);             // 00464697
        return;
    }
    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    NetSendOp41(sync->pSession, &self->netId, proj, (void *)pos);   // 004646ab..b4
}
RE_REPLACE_SIG(0x00464680, Floatstone_OnHit, "src/game/entities.cpp", "8b416085c0");

// -------------------------------------------------------------------- 0x00464480

// Floatstone_Update, thiscall(self), plain RET (no stack args; terrain_map.md:214).
// NOT self-testable (reaches ApplyDamage -> chunk spawn, and the net send). Body read
// IN FULL this session (size 512):
//  - [self+0x60] == 0 -> return (0046448b); now = [0x005bd938]; when flag48:
//    nextCheck = (rand & (period-1)) + now, flag48 = 0 (004644a3..b3)
//  - active path while obj f170 is NOT equal-or-unordered with 0.0 (FCOMP + C3,
//    004644b8..c9; NaN coords therefore take the DEPLETED path here):
//    when now >= nextCheck advance it: now+period < nextCheck ->
//    nextCheck = ((now-nextCheck)/period + 1)*period + nextCheck (unsigned DIV),
//    else nextCheck += period (004644d6..f5).
//    fortress scan (004644f8): dx = posX - matrix[12], dz = posZ - matrix[14],
//    d2 = dz*dz + dx*(float)dx in x87 (the FST/FMUL/FLD ST1 chain at 00464518..28
//    rounds dx into a float for one factor); found when !(d2 > 14400.0) - the
//    TEST AH,0x41 / JNZ at 00464532..37 makes UNORDERED count as found too.
//    Then nearby != 0 and now >= cooldown gate the shedding step: ft = ftol(range *
//    0.5) (0046455a..68), ApplyDamage(self, {m12,m13,m14}, dw19c[3]) (00464584..92),
//    return when f170 became equal-or-unordered 0 (0046459f), else
//    cooldown = (rand % (ft+1)) + ft + now (signed CDQ/IDIV 004645b0..bf) and EAX
//    (harmless, callers ignore it - digest:175) = rand / (ft+1).
//  - depleted path requires [0x00574644] != 0 (004645ca) and now >= cooldown; restores
//    f170 = f16c (raw MOV 00464614), clears value168 bit0 and obj e4/e8/ec,
//    cooldown = now + 0x1388 (5000, 004645e7/4625 - NOT the 300000 of ApplyDamage,
//    digest:902), seq++ and the 21-byte {netId, seq, 0, f170, e8, ec} packet via
//    0x0040cea0 with ECX = session (0046461a..69).
__attribute__((thiscall)) uint32_t Floatstone_Update(CWorldFloatstoneDeposit *self)
{
    if (self->isHost == 0) {                                // 0046448b
        return 0;
    }
    uint32_t now = (uint32_t)g_GameMs;                      // 00464497
    if (self->flag48 != 0) {
        self->nextCheck = (uint32_t)Crt_Rand() & (self->period - 1u);
        self->nextCheck += now;                             // 004644ac..b0
        self->flag48 = 0;
    }

    CEditorPlacedObject *o = self->obj;                     // 004644b6
    if (!x87_C3((long double)o->f170, 0.0L)) {              // active path (004644c9)
        if (now >= self->nextCheck) {                       // 004644d2
            uint32_t per = self->period;                    // 004644d6
            if (now + per < self->nextCheck) {              // 004644dc JC slow path
                self->nextCheck =
                    ((now - self->nextCheck) / per + 1u) * per + self->nextCheck;
            } else {
                self->nextCheck += per;                     // 004644e0
            }

            int32_t found = 0;                              // 004644f8..00464545
            CFortress *f = g_pEntityListHead_574c80;
            while (f != 0) {
                long double dx = (long double)f->posX - (long double)self->matrix[12];
                long double dz = (long double)f->posZ - (long double)self->matrix[14];
                long double d2 = dz * dz + dx * (long double)(float)dx;
                if (!(d2 > (long double)k_f14400_53c384)) { // C3|C0 JNZ (NaN found too)
                    found = 1;
                    break;
                }
                f = f->next;
            }
            self->nearby = (uint32_t)found;                 // 00464545
        }

        if (self->nearby == 0 || now < self->cooldown) {    // 00464548 / 00464551
            return 0;
        }

        const float *tpl = (const float *)&o->dw19c[0];
        // 0046455c..68: FLD range, FMUL 0.5, __ftol (0x005283d0) - truncation;
        // a float too large for int32 diverges from __ftol (unreachable for sane data)
        int32_t ft = x87_ftol((long double)(float)((long double)tpl[2] * (long double)k_fHalf_53c378));

        uint32_t posv[3];                                   // MOV dwords 00464575..80
        memcpy(&posv[0], &self->matrix[12], 4);
        memcpy(&posv[1], &self->matrix[13], 4);
        memcpy(&posv[2], &self->matrix[14], 4);
        uint32_t dmgdw = o->dw19c[3];                       // 00464584 PUSH EAX raw
        float dmgt;
        memcpy(&dmgt, &dmgdw, 4);
        Floatstone_ApplyDamage(self, (const float *)posv, dmgt);   // 00464592

        if (x87_C3((long double)o->f170, 0.0L)) {           // 00464597..aa
            return 0;
        }

        int32_t r = Crt_Rand();                             // 004645b0
        int32_t div = ft + 1;                               // LEA ECX,[EBP+1]
        self->cooldown = (uint32_t)((r % div) + ft) + now;  // signed IDIV rem + ft + now
        return (uint32_t)(r / div);                         // EAX at RET 004645c9
    }

    // depleted (004645ca): respawn only in MP and only after the cooldown elapsed
    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync == 0 || now < self->cooldown) {
        return 0;
    }
    o->clear0e4[0] = 0;                                     // 004645df
    o->clear0e4[1] = 0;                                     // 004645ed
    o->clear0e4[2] = 0;                                     // 004645f5
    o->value168 &= ~1u;                                     // 00464603
    o->f170 = o->f16c;                                      // raw dword MOV 00464614
    self->cooldown = now + 0x1388u;                         // 5000 (004645e7 / 00464625)
    self->seq++;                                            // 00464624..28

    uint8_t pkt[21];
    memcpy(&pkt[0], &self->netId, 4);                       // 0046461a
    memcpy(&pkt[4], &self->seq, 4);                         // 0046462f
    pkt[8] = (uint8_t)(o->value168 & 1u);                   // 0 (bit0 just cleared) 00464633
    memcpy(&pkt[9],  &o->f170, 4);                          // = f16c 0046463f
    memcpy(&pkt[13], &o->clear0e4[1], 4);                   // 0 00464649
    memcpy(&pkt[17], &o->clear0e4[2], 4);                   // 0 00464659
    NetSendOp40(sync->pSession, pkt);                       // 00464669
    return 0;
}
RE_REPLACE_SIG(0x00464480, Floatstone_Update, "src/game/entities.cpp", "83ec1c5355");

// -------------------------------------------------------------------- 0x00464960

// Floatstone_RegisterNetId, thiscall(self, objId, netId), RET 8 (145 bytes, read IN
// FULL this session). NOT self-testable: the pool-grow path uses the original heap
// allocator 0x0041ed20 and the sync singleton.
//  - obj->fileIndex160 != objId -> EAX = 0, return (00464963..76)
//  - self->netId = netId (0046497e); when [0x00574644]->pSession == 0 return 1
//    (00464981..8a - the manager pointer itself is NOT null-checked, faithful)
//  - ESI = manager+0x38 (0046498c): pop idPool.freeHead; when empty and chunkCount != 0
//    call GrowChunk(ECX = pool, PUSH chunkCount) and re-read the head on success
//    (00464996..ad); node == 0 -> return 1 (004649b3)
//  - freeHead = node->freeNext (004649af..b1); node->key = netId, node->value = self
//    (004649b7..b9); bucket = netId & mask when mask != 0 (004649c3) else unsigned
//    netId % count (XOR EDX / DIV 004649c9..cd); chain-insert (004649d0..e3); return 1.
__attribute__((thiscall)) uint32_t Floatstone_RegisterNetId(CWorldFloatstoneDeposit *self,
                                                            uint32_t objId, uint32_t netId)
{
    if ((uint32_t)self->obj->fileIndex160 != objId) {       // 00464965 CMP [EAX+0x160]
        return 0;
    }
    self->netId = netId;                                    // 0046497e

    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync->pSession == 0) {                              // 00464987 (no mgr check)
        return 1;
    }

    CNetIdPool *pool = &sync->idPool;                       // LEA ESI,[EAX+0x38] 0046498c
    CNetIdHashNode *node = pool->freeHead;                  // 0046498f
    if (node == 0) {
        if (pool->chunkCount != 0) {                        // 00464999
            if (CFreeListPool_GrowByChunk(pool, pool->chunkCount) != 0) {   // 004649a0
                node = pool->freeHead;                      // 004649ad
            }
        }
    } else {
        // head non-empty jumps straight to the pop (00464994 JNZ 0x004649ad)
    }
    if (node == 0) {                                        // 004649b3
        return 1;
    }
    pool->freeHead = node->freeNext;                        // 004649af..b1

    node->key = netId;                                      // 004649b7
    node->value = (void *)self;                             // 004649b9

    uint32_t i;
    if (sync->idHash.mask != 0) {                           // 004649bf
        i = netId & sync->idHash.mask;
    } else {
        i = netId % sync->idHash.count;                     // unsigned DIV 004649cd
    }
    node->chain = sync->idHash.buckets[i];                  // 004649da
    sync->idHash.buckets[i] = node;                         // 004649e3
    return 1;
}
RE_REPLACE_SIG(0x00464960, Floatstone_RegisterNetId, "src/game/entities.cpp", "538bd98b03");

// -------------------------------------------------------------------- 0x00464cb0
// CWorldLedge mesh builder family (vtable 0x0053c3d0, docs/subsystems/terrain_map.md:59).
// The CMeshColliderBuilder base is rebuilt in terrain.cpp (ctor 0x00461780 at
// terrain.cpp:1942, dtor 0x00461a10); with both hooks installed the RE_FUNC calls below
// reach that rebuild, so the base stays called by address exactly as the original did.

#define MeshColliderBuilder_Ctor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint32_t, uint32_t), 0x00461780) // RET 8 @0x004618af c20800 (terrain.cpp:2615)
#define MeshColliderBuilder_Dtor \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00461a10)                     // plain RET (digest:891)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)  // // 00464ce5..eb PUSH/CALL/ADD ESP,4

// LedgeBuilder_Ctor, thiscall(self, a1, a2), RET 8 (00464ccd). Body read against
// decomp/strat_all.asm IN FULL this session (32 bytes): base ctor 0x00461780 with both
// args pushed (00464cb7..bf, RET 8 pops them - Windows thiscall), vtable 0x0053c3d0
// (00464cc4), EAX = self (00464cca). NOT self-testable: the base ctor mallocs three
// CDynArray headers + buffers (terrain.cpp:1924 CRT_malloc).
__attribute__((thiscall)) void *LedgeBuilder_Ctor(void *self, uint32_t a1, uint32_t a2)
{
    MeshColliderBuilder_Ctor(self, a1, a2);
    *(void **)self = (void *)0x0053c3d0;    // 00464cc4
    return self;                            // 00464cca
}
RE_REPLACE_SIG(0x00464cb0, LedgeBuilder_Ctor, "src/game/entities.cpp", "8b44240856");

// LedgeBuilder_Dtor, scalar deleting dtor, thiscall(self, flags), RET 4 (00464cf1).
// Body read IN FULL this session (36 bytes): restore vtable 0x0053c3d0 first (00464cd3),
// base dtor 0x00461a10 with ECX = self (00464cd9), Mem_Free(self) only when the flag
// byte & 1 (00464cde TEST byte [ESP+8],1 / 00464ce5..eb), EAX = self (00464cee).
// NOT self-testable: heap deallocation of a live builder object.
__attribute__((thiscall)) void *LedgeBuilder_Dtor(void *self, uint32_t flags)
{
    *(void **)self = (void *)0x0053c3d0;    // 00464cd3
    MeshColliderBuilder_Dtor(self);         // 00464cd9
    if (flags & 1u) {                       // 00464cde
        Mem_Free(self);                     // 00464ce6
    }
    return self;                            // 00464cee
}
RE_REPLACE_SIG(0x00464cd0, LedgeBuilder_Dtor, "src/game/entities.cpp", "568bf1c706");

// -------------------------------------------------------------------- 0x004652f0

// Triangle3D_UnitNormal, fastcall(c, b; stack a, out), RET 8 (252 bytes;
// terrain_map.md:221). out = normalized cross(a - b, c - b), EXACT x87 stack order.
// The first two rebuilds failed the differential run (double model: 1-2 ulp; naive
// ext model: slot order); the body below is the verbatim translation of a symbolic
// x87-stack simulation of 004652f0..004653e9 run this session (scratch/probe.py) -
// it reproduces the original byte-for-byte on the failing random-bit cases:
//  - E = a-b stays EXTENDED; F = c-b is stored FLOAT via the FSTP [ESP]/+4/+8 temps
//    (00465313/32f/34b); e1,e2 get FLOAT copies (+0x10/+0x14, 0046533b/341).
//  - three cross components in ext:
//      X = e2*F0f - e0*F2f      (FMUL dword = ext * float)
//      Y = e1f*F2f - e2f*F1f    (BOTH factors float, 00465355..65)
//      Z = e0*F1f - e1*F0f      and its FLOAT copy T = (float)Z - the FST
//                               [ESP+0x1c] at 0046537d (which clobbers the arg-a slot)
//  - len2 = (X*X + Z*T) + Y*Y   (FADDP chain 00465387..a1: the Z term uses one factor
//    through the FLOAT temp T, the others are ext*ext);
//    L = FSQRT(len2) ext; the divisor is L rounded to FLOAT (FST [ESP+0x20] 004653ac,
//    which clobbers the out-pointer slot - the stores keep using ECX).
//  - gate FCOMP qword [0x0053c3c8] (= 0.0, Ghidra read_memory) + TEST AH,0x40 (= C3,
//    004653bf): JNZ when L EQUAL or UNORDERED -> raw path iff len2 was 0/NaN (the
//    a == b == c degenerate case yields out = +0,+0,+0 - self-test case 7 proved the
//    C3 reading; the TEST AH,0x1 form belongs to Mesh_DoEdgesShareXZ, not here).
//  - RAW stores (004653a3/a7/b8): out = {fl(Y), fl(X), T}; the normalized path stores
//    the SAME slot order (004653bb FXCH before FNSTSW puts Y back on top):
//    out = {fl(Y/Lf), fl(X/Lf), fl(T/Lf)}, T re-loaded from its FLOAT slot
//    (FLD dword [ESP+0x1c] 004653d1).
__attribute__((fastcall)) void Triangle3D_UnitNormal(const float *c, const float *b,
                                                     const float *a, float *out)
{
    long double e0 = (long double)a[0] - (long double)b[0];
    long double e1 = (long double)a[1] - (long double)b[1];
    long double e2 = (long double)a[2] - (long double)b[2];
    float f0 = (float)((long double)c[0] - (long double)b[0]);   // FSTP [ESP]+0/4/8
    float f1 = (float)((long double)c[1] - (long double)b[1]);
    float f2 = (float)((long double)c[2] - (long double)b[2]);
    float e1f = (float)e1;                        // FST [ESP+0x10] 0046533b
    float e2f = (float)e2;                        // FST [ESP+0x14] 00465341

    long double x = e2 * (long double)f0 - e0 * (long double)f2;
    long double y = (long double)e1f * (long double)f2
                  - (long double)e2f * (long double)f1;
    long double z = e0 * (long double)f1 - e1 * (long double)f0;
    float t = (float)z;                           // FST [ESP+0x1c] 0046537d

    long double len2 = (x * x + z * (long double)t) + y * y;
    long double l = x87_fsqrt(len2);              // FSQRT opcode 004653aa (x87.h)
    float lf = (float)l;                          // FST [ESP+0x20] 004653ac

    if (l == 0.0L || l != l) {                    // C3 set (equal-or-NaN) -> JNZ 004653e2
        out[0] = (float)y;                        // 004653a3 FSTP [ECX]
        out[1] = (float)x;                        // 004653a5 FXCH ST3 / FSTP [ECX+4]
        out[2] = t;                               // 004653b6 FXCH / FSTP [ECX+8]
    } else {
        out[0] = (float)(y / (long double)lf);    // 004653bb FXCH, 004653c4 FDIV [ESP+0x20]
        out[1] = (float)(x / (long double)lf);
        out[2] = (float)((long double)t / (long double)lf);   // FLD dword [ESP+0x1c]
    }
}
RE_REPLACE_SIG(0x004652f0, Triangle3D_UnitNormal, "src/game/entities.cpp", "83ec188b44");

// -------------------------------------------------------------------- 0x00465520

// CWorldLedge view for this helper: the +0x70 slot holds the CDynArray of Vec3f *
// that MeshColliderBuilder_FindOrAddUniqueVertex appends (terrain.cpp:1886 leaves
// +0x00..+0x7b opaque); the two edge arguments are the arr8c MeshSliceEdge records,
// whose vertex indices sit at +0x04/+0x08 (head +0x00 is the vtable slot that
// MeshSliceEdge_Ctor 0x00462e90 writes - never read here).
struct LedgeBuilderView {
    uint8_t   unk_000[0x70];
    CDynArray *points70;    // +0x70: CDynArray of Vec3f * (elemSize 4)
};
static_assert(offsetof(LedgeBuilderView, points70) == 0x70, "ledge points70");

struct SliceEdgeRecord {
    uint32_t head00;        // +0x00
    int32_t  idxA;          // +0x04
    int32_t  idxB;          // +0x08
    uint32_t flag0c;        // +0x0c: set to 1 by 0x004653f0 (004654ba / 004654d4);
                            //       0x004656e0 skips elements with flag0c != 0 (0046571b)
    uint32_t dw10;          // +0x10: written by 0x004653f0 (004654c4/004654db) from
    uint32_t dw14;          // +0x14: three frame slots it never initialises -> always 0
    uint32_t dw18;          // +0x18
};
static_assert(offsetof(SliceEdgeRecord, idxA) == 0x04, "edge idxA");
static_assert(offsetof(SliceEdgeRecord, idxB) == 0x08, "edge idxB");
static_assert(offsetof(SliceEdgeRecord, flag0c) == 0x0c, "edge flag0c");
static_assert(offsetof(SliceEdgeRecord, dw10) == 0x10, "edge dw10");


// GetAt is FASTCALL here: the call sites keep both operands in registers (0046552e
// MOV ECX,[ESI+0x70]; 0046552b MOV EDX,[EDI+4]; CALL 00465531 / second site
// 00465548..52) and neither has an ADD ESP after the CALL -> plain RET. EAX = the
// element slot (NULL when index >= nCount per containers.h:23).
#define CDynArray_GetElementPtr \
    RE_FUNC(void *(__attribute__((fastcall)) *)(CDynArray *, int32_t), 0x004352b0)

// The GetAt the original inlines at 0x00465573..0x00465591 / 0x004656d0..0x004656db:
// negative index wraps to count - 1, index >= count yields NULL (terrain_map.md:222
// "out-of-range edge deref = null, as original" - the NULL slot is still dereferenced).
static inline void *DynArr_GetElementPtrInline(CDynArray *arr, int32_t idx)
{
    if (arr == 0) {
        return 0;
    }
    if (idx < 0) {
        idx = arr->nCount - 1;
    } else if (idx >= arr->nCount) {
        return 0;
    }
    return (uint8_t *)arr->pData + (uint32_t)idx * (uint32_t)arr->nElemSize;
}

// One endpoint pair, in the exact x87 chain of the four compare blocks (004655cf..618
// and the three clones): d2 = dz*dz (FMUL ST2, both factors extended) PLUS
// dx * (float)dx (the FXCH'd FST at [ESP+0x3c] rounds one dx factor to float, the
// FMUL dword consumes it; digest:913). The gate is FCOMP dword K / FNSTSW /
// TEST AH,0x1 (= C0) - near when d2 < K OR unordered (NaN reads as near, the same
// TEST-AH pattern as the Floatstone_Update scan at 00464532).
static inline bool Mesh_NearXZ(const float *a, const float *b)
{
    long double dx = (long double)a[0] - (long double)b[0];
    long double dz = (long double)a[2] - (long double)b[2];
    long double d2 = dz * dz + dx * (long double)(float)dx;
    return !(d2 >= (long double)g_fXZToleranceSq_53c3b8);   // C0 clear = NOT near
}

// Mesh_DoEdgesShareXZ, thiscall(self; e1, e2), RET 8 (448 bytes, terrain_map.md:222).
// 1 when the two slice edges share their endpoints in XZ within the squared
// tolerance: (Pa~Q && Pb~D) || (Pa~D && Pb~Q). e1's endpoints go through the real
// GetAt function 0x004352b0, e2's through the inlined variant. Self-tested (400 cases,
// incl. shared/reversed/single-endpoint and negative-index wrap modes).
__attribute__((thiscall)) uint32_t Mesh_DoEdgesShareXZ(
    LedgeBuilderView *self, const SliceEdgeRecord *e1, const SliceEdgeRecord *e2)
{
    // M144-26 review fix (eager dereference): the asm dereferences all FOUR element
    // slots unconditionally before its first FCOMP at 0046560b - 00465536 MOV EAX,[EAX]
    // (slot of e1->idxA), 00465557 MOV ECX,[EAX] (slot of e1->idxB), 00465593 MOV
    // EDX,[ECX] (slot of e2->idxA) and 004655e3 MOV EAX,[ECX] (slot of e2->idxB) -
    // reading each point's three dwords. A NULL slot (positive index >= count) faults
    // there no matter what the comparisons would conclude; the previous short-circuiting
    // C skipped the pb/d loads when both pairs' first checks were false (or the first
    // pair matched), a fault-vs-return divergence. The NaN-as-near and dx-spill arms
    // (claims 2/3 of this row) were already faithful in Mesh_NearXZ above.
    const float **pa = (const float **)CDynArray_GetElementPtr(self->points70, e1->idxA);
    const float *pA = *pa;                    // 00465536
    const float **pb = (const float **)CDynArray_GetElementPtr(self->points70, e1->idxB);
    const float *pB = *pb;                    // 00465557
    const float **q  = (const float **)DynArr_GetElementPtrInline(self->points70, e2->idxA);
    const float *pQ = *q;                     // 00465593
    const float **d  = (const float **)DynArr_GetElementPtrInline(self->points70, e2->idxB);
    const float *pD = *d;                     // 004655e3 (before the first FCOMP)

    if (Mesh_NearXZ(pA, pQ) && Mesh_NearXZ(pB, pD)) {   // 004655cf..0046564d
        return 1;
    }
    if (!Mesh_NearXZ(pA, pD)) {                          // 0046564f..00465682
        return 0;
    }
    return Mesh_NearXZ(pB, pQ) ? 1u : 0u;                // 00465684..004656cd
}
RE_REPLACE_SIG(0x00465520, Mesh_DoEdgesShareXZ, "src/game/entities.cpp", "83ec305657");

// -------------------------------------------------------------------- 0x00465af0

#define CFreeListPool_Alloc_0x0C_HashNode \
    RE_FUNC(CNetIdHashNode *(__attribute__((thiscall)) *)(CNetIdPool *), 0x004158f0) // 00465c0f..19: ECX = mgr+0x38, result EAX (node or NULL), no stack arg (containers.h:73 "0x0c nodes" variant)
#define CHashTable_GetBucketIndex \
    RE_FUNC(uint32_t (__attribute__((thiscall)) *)(CNetIdHash *, uint32_t), 0x00403c00) // 00465c22..2f: ECX = mgr+0x44, PUSH key; the PUSH at 00465c22 has no ADD ESP at the site -> RET 4 (digest:915 "hash insert 0x403c00")

// CWorldStaticEntity base ctor (vtbl 0x0053c318, terrain_map.md:56), thiscall(self,
// a1, a2), RET 8 (393 bytes). Body read against decomp/strat_all.asm IN FULL this
// session; the self-test covers only the [0x00574644] == 0 offline branch, the network
// half below is asm-checked:
//  - vtable 0x0053c318 (00465aff); slot08/slot0c = raw dwords [a1+0x30]/[a1+0x38]
//    (00465b05/0b); seq10/dmgA14/dmgB18 = 0; obj = a2 (00465b18)
//  - [0x00574644] == 0: isAuthority1c = 1, EAX = self (00465b2a..3a)
//  - session = [mgr]: slot < 0 and dpid != 0 -> FindSlotByDPID(ECX = session + 4,
//    &session->dpidLocalPlayer) 00465b3d..56; the result goes into session+0x30
//    BEFORE the JL (00465b5d); for s >= 0 AND the three slot-mask globals with
//    g_PeerSlotClearMask_5423b8[s] (00465b62..8d)
//  - isAuthority1c = (slot == 0) (SETZ 00465b9a); non-host: counter20 = 0, return
//    (00465ba4..b0)
//  - host path re-reads [0x00574644]/session and re-resolves the slot (00465bb3..d2),
//    NetPeerMask_MaskOutPlayerSlot with ECX = slot for s >= 0 (00465be0);
//    counter20 = session->pNetIdCounters[slot], then the counter increments
//    (00465be5..00)
//  - when [mgr]->pSession != 0 (00465c02..0c): node = 0x004158f0 with ECX = mgr+0x38
//    (00465c14); node != 0: key = counter20, value = self (00465c25/27), bucket index
//    via 0x00403c00 (ECX = mgr+0x44 after ADD EBX,0xc 00465c1f), chain-insert at
//    buckets[i] (00465c2f..3e)
//  - 12-byte packet {3, obj->fileIndex160, counter20} on the stack (00465c47..59) via
//    0x0040bbc0 with ECX = session, EDX = &pkt (00465c68; lead 3, digest:916),
//    EAX = self (00465c6d).
__attribute__((thiscall)) CStaticEntity *StaticEntity_Ctor(CStaticEntity *self, void *a1,
                                                           CEditorPlacedObject *a2)
{
    self->vtbl = kVtbl_StaticEntity_53c318;                                 // 00465aff
    self->slot08 = *(const uint32_t *)((const uint8_t *)a1 + 0x30);  // 00465b05
    self->slot0c = *(const uint32_t *)((const uint8_t *)a1 + 0x38);  // 00465b0b
    self->seq10 = 0;
    self->obj = a2;                                                  // 00465b18
    self->dmgA14 = 0;
    self->dmgB18 = 0;

    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync == 0) {                                                 // 00465b26
        self->isAuthority1c = 1;                                     // 00465b2a
        return self;
    }

    CNetSession *p = sync->pSession;                                 // 00465b3d
    if (p->nLocalPlayerSlot < 0 && p->dpidLocalPlayer != 0) {        // 00465b45/4f
        int32_t s = CNetPlayerTable_FindSlotByDPID((void *)((uint8_t *)p + 4),
                                                   &p->dpidLocalPlayer);
        p->nLocalPlayerSlot = s;             // 00465b5d stores BEFORE the JL
        if (s >= 0) {
            uint32_t keep = g_PeerSlotClearMask_5423b8[s];                 // 00465b62
            g_5745b4 &= keep;                             // 00465b81
            g_5745b8 &= keep;                             // 00465b87
            g_5745bc &= keep;                             // 00465b8d
        }
    }

    uint32_t auth = (p->nLocalPlayerSlot == 0);                      // SETZ 00465b9a
    self->isAuthority1c = auth;                                      // 00465b9f
    if (auth == 0) {                                                 // 00465ba2
        self->counter20 = 0;                                         // 00465ba4
        return self;
    }

    if (p->nLocalPlayerSlot < 0 && p->dpidLocalPlayer != 0) {        // 00465bb3..d2
        int32_t s = CNetPlayerTable_FindSlotByDPID((void *)((uint8_t *)p + 4),
                                                   &p->dpidLocalPlayer);
        p->nLocalPlayerSlot = s;                                     // 00465bd9
        if (s >= 0) {
            NetPeerMask_MaskOutPlayerSlot(s);                        // 00465be0 ECX = slot
        }
    }

    int32_t slot = p->nLocalPlayerSlot;                              // 00465be5
    self->counter20 = p->pNetIdCounters[slot];                       // 00465bf5
    p->pNetIdCounters[slot]++;                                       // 00465bff..00

    if (sync->pSession != 0) {                                       // 00465c02..0c
        CNetIdHashNode *node = CFreeListPool_Alloc_0x0C_HashNode(&sync->idPool);   // 00465c14
        if (node != 0) {
            uint32_t netId = self->counter20;                        // EBP 00465c0c
            node->key = netId;                                       // 00465c25
            node->value = (void *)self;                              // 00465c27
            uint32_t i = CHashTable_GetBucketIndex(&sync->idHash, netId);   // 00465c2a
            node->chain = sync->idHash.buckets[i];                   // 00465c38
            sync->idHash.buckets[i] = node;                          // 00465c3e
        }
    }

    uint32_t pkt[3];                                                 // [ESP+0x10..0x1c]
    pkt[0] = 3;                            // lead dword 3 (00465c47; the deposit uses 4)
    pkt[1] = (uint32_t)self->obj->fileIndex160;                      // 00465c4f/59
    pkt[2] = self->counter20;                                        // 00465c55
    NetSendOp0D(sync->pSession, pkt);                                // 00465c68
    return self;                                                     // 00465c6d
}
RE_REPLACE_SIG(0x00465af0, StaticEntity_Ctor, "src/game/entities.cpp", "8b44240483");

// -------------------------------------------------------------------- 0x00465c80

// StaticEntity_ClearDamage, thiscall(self), plain RET, 9 bytes: XOR EAX,EAX /
// MOV [ECX+0x14],EAX / MOV [ECX+0x18],EAX / RET (00465c80..88); it also leaves EAX = 0
// (terrain_map.md:224), reproduced by the return. Self-tested.
__attribute__((thiscall)) uint32_t StaticEntity_ClearDamage(CStaticEntity *self)
{
    self->dmgA14 = 0;                    // 00465c82
    self->dmgB18 = 0;                    // 00465c85
    return 0;                            // asm leaves EAX = 0 (XOR EAX 00465c80)
}
RE_REPLACE_SIG(0x00465c80, StaticEntity_ClearDamage, "src/game/entities.cpp", "33c0894114");

// -------------------------------------------------------------------- 0x00465e60

// The net-state record ApplyNetState reads: seq +0x04 (unsigned gate), hp bits +0x08
// (raw dword into obj f170) and the team byte +0x0c (obj byte +0xd4). terrain_map.md:225.
struct StaticEntityNetState {
    uint32_t unk_00;
    uint32_t seq04;
    uint32_t hpBits08;
    uint8_t  team0c;
};
static_assert(offsetof(StaticEntityNetState, seq04) == 0x04, "ns seq");
static_assert(offsetof(StaticEntityNetState, hpBits08) == 0x08, "ns hp");
static_assert(offsetof(StaticEntityNetState, team0c) == 0x0c, "ns team");

// StaticEntity_ApplyNetState, thiscall(self, pkt), RET 4 (46 bytes). Newest-seq-wins:
// pkt->seq04 <= seq10 (unsigned) returns (00465e60..6d, terrain_map.md:225); else
// seq10 = seq04, obj->flag0d4 = team byte, f170 = raw hp bits. Self-tested.
__attribute__((thiscall)) void StaticEntity_ApplyNetState(CStaticEntity *self,
                                                          const StaticEntityNetState *pkt)
{
    if (pkt->seq04 <= self->seq10) {              // 00465e63 unsigned CMP/JBE
        return;
    }
    self->seq10 = pkt->seq04;                     // 00465e6f
    CEditorPlacedObject *o = self->obj;
    o->flag0d4 = pkt->team0c;                     // byte store at obj+0xd4
    memcpy(&o->f170, &pkt->hpBits08, 4);          // raw dword (no float re-rounding)
}
RE_REPLACE_SIG(0x00465e60, StaticEntity_ApplyNetState, "src/game/entities.cpp", "8b44240453");

// -------------------------------------------------------------------- 0x00465f00

// StaticEntity_RegisterNetId, thiscall(self, objId, netId), RET 8 (146 bytes,
// terrain_map.md:226). Same shape as Floatstone_RegisterNetId (0x00464960) above:
// obj->fileIndex160 != objId -> 0 (00465f00..17); counter20 = netId (00465f1a); when
// [0x00574644]->pSession != 0 pop idPool.freeHead with the GrowChunk 0x0041ed20
// fallback, node {key, value, chain} and the inline bucket index (mask AND else
// unsigned mod). Self-tested (300 cases incl. the pool/hash path; pool growth is
// avoided by seeding a free node).
__attribute__((thiscall)) uint32_t StaticEntity_RegisterNetId(CStaticEntity *self,
                                                              uint32_t objId,
                                                              uint32_t netId)
{
    if ((uint32_t)self->obj->fileIndex160 != objId) {   // 00465f05..17
        return 0;
    }
    self->counter20 = netId;                            // 00465f1a

    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync->pSession != 0) {                          // 00465f1f..2b
        CNetIdPool *pool = &sync->idPool;               // LEA / ADD +0x38
        CNetIdHashNode *node = pool->freeHead;
        if (node == 0) {
            if (pool->chunkCount != 0 && CFreeListPool_GrowByChunk(pool, pool->chunkCount) != 0) {
                node = pool->freeHead;
            }
        }
        if (node != 0) {
            pool->freeHead = node->freeNext;
            node->key = netId;
            node->value = (void *)self;
            uint32_t i;
            if (sync->idHash.mask != 0) {
                i = netId & sync->idHash.mask;
            } else {
                i = netId % sync->idHash.count;         // unsigned DIV
            }
            node->chain = sync->idHash.buckets[i];
            sync->idHash.buckets[i] = node;
        }
    }
    return 1;
}
RE_REPLACE_SIG(0x00465f00, StaticEntity_RegisterNetId, "src/game/entities.cpp", "538bd98b43");

// -------------------------------------------------------------------- 0x00465fa0

// IAT slots 0x0060058c / 0x00600618 = Enter/LeaveCriticalSection (stdcall, 1 arg; the
// asm calls them through CALL dword ptr [slot] 00465fd8/0x00465ffe/0x00466129 with one
// pushed arg and no ADD ESP; slot targets verified in mpsetup.cpp:750-751). Derefs the
// slot like mpsetup.cpp:754 (RE_GLOBAL cannot carry a function-pointer type).
// M128-fix-1 (standalone): the slots are .idata in the 1998 image but .text in
// build/strat_re.exe, so the exe build calls the real kernel32 APIs through cast
// wrappers (parameter lists match the typedef below; #else is byte-identical to the
// proxy code before this fix).
#ifdef STRAT_STANDALONE
static inline void EnterCriticalSection_iat(void *cs) { EnterCriticalSection((LPCRITICAL_SECTION)cs); }
static inline void LeaveCriticalSection_iat(void *cs) { LeaveCriticalSection((LPCRITICAL_SECTION)cs); }
#define IAT_EnterCriticalSection EnterCriticalSection_iat
#define IAT_LeaveCriticalSection LeaveCriticalSection_iat
#else
typedef void (__stdcall *ReCriticalSectionFn)(CRITICAL_SECTION *);
#define IAT_EnterCriticalSection (*(ReCriticalSectionFn *)(uintptr_t)0x0060058c)
#define IAT_LeaveCriticalSection (*(ReCriticalSectionFn *)(uintptr_t)0x00600618)
#endif

// StaticEntity_InitNetAuthority, thiscall(self), plain RET, 406 bytes. Called right
// after the base ctor by Turret_Ctor (00463973), PopupTurret_Ctor (00463d73) and
// LavaVent_Ctor (00464083). Body read IN FULL against decomp/strat_all.asm this
// session (P066i_prep hypothesis, every branch verified):
//  - [0x00574644] == 0 (offline): isAuthority1c = 1, RET (00465fa0..c0)
//  - session = mgr->pSession (00465fc1); slot < 0 && dpid != 0 (00465fc9..d2):
//    EnterCriticalSection(&session->csLock) (LEA EBX,[EDI+0x30], EDI = session + 4 ->
//    slot +0x34, 00465fd4..d8); INLINE scan of the 0x20-byte pPlayers table
//    (ECX = nMaxPlayers 00465fde, compare entry->dpid vs dpidLocalPlayer 00465fed,
//    ADD EAX,0x20 00465ff6, JL loop 00465ffb): a hit leaves the cs at 00466128 and
//    jumps to the store with ECX = index; no hit/cnt <= 0 leaves at 00465ffd with
//    OR ECX,-1 (00466004). session->nLocalPlayerSlot = result (00466009, before the
//    JL), then for idx >= 0 NetPeerMask_MaskOutPlayerSlot with ECX = idx (0046600e).
//    (This scan is NOT FindSlotByDPID - the ctor's first block calls that instead,
//    00465b3d; here it is open-coded.)
//  - isAuthority1c = (slot == 0) (SETZ 0046601a); non-host: counter20 = 0, RET
//    (00466022..2e)
//  - host: re-read [0x00574644]/session (0046602f/34); if slot still < 0 && dpid:
//    FindSlotByDPID(ECX = session + 4, PUSH &session->dpidLocalPlayer) (0046604a..4d),
//    store slot BEFORE the JL (00466054), and for s >= 0 AND g_5745b4/b8/bc
//    with g_PeerSlotClearMask_5423b8[s] (00466059..84)
//  - counter20 = session->pNetIdCounters[slot], then counters[slot]++ (0046608a..a5)
//  - if mgr->pSession != 0 (004660a7..b0): node = CFreeListPool_Alloc_0x0C_HashNode(ECX =
//    mgr + 0x38, 004660ba); node != NULL: key = counter20, value = self (004660c5/27);
//    bucket index INLINED here (NOT the 0x00403c00 call the ctor used): mask = mgr +
//    0x4c; mask != 0 -> idx = counter & mask (004660d1), else unsigned EDX = 0 / DIV
//    dword [mgr + 0x44] = count -> idx = remainder (004660d7..db); chain-insert at
//    mgr + 0x48 buckets[idx] (004660eb..f1).
//  - 12-byte packet {3, obj->fileIndex160, counter20} on the stack (004660fa..111)
//    via NetSendOp0D(ECX = mgr->pSession, EDX = &pkt) (00466115..1b; lead dword 3,
//    digest:916, same as the base ctor).
// NOT TESTABLE beyond the offline branch: the rest needs a live CNetWorldSyncManager
// (DirectPlay session) and the 0x004158f0 node pool; the offline branch is
// self-tested (g_NetSession_574644 forced NULL, as for StaticEntity_Ctor s263).
__attribute__((thiscall)) void StaticEntity_InitNetAuthority(CStaticEntity *self)
{
    CNetWorldSyncManager *sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;
    if (sync == 0) {                                                // 00465fa8..b0
        self->isAuthority1c = 1;                                    // 00465fb2
        return;
    }

    CNetSession *p = sync->pSession;                                // 00465fc1
    if (p->nLocalPlayerSlot < 0 && p->dpidLocalPlayer != 0) {       // 00465fc3..d2
        IAT_EnterCriticalSection(&p->csLock);                       // 00465fd8
        int32_t idx = -1;
        if (p->nMaxPlayers > 0) {                                   // 00465fe5 JLE
            SNetPlayerTableEntry *e = p->pPlayers;                  // 00465fea
            for (int32_t i = 0; i < p->nMaxPlayers; i++, e++) {     // 00465ff5..fb
                if (e->dpid == p->dpidLocalPlayer) {                // 00465fed/ef
                    idx = i;
                    break;                                          // -> 00466128
                }
            }
        }
        IAT_LeaveCriticalSection(&p->csLock);                       // 00466129 / 00465ffe
        p->nLocalPlayerSlot = idx;                                  // 00466009
        if (idx >= 0) {
            NetPeerMask_MaskOutPlayerSlot(idx);                     // 0046600e ECX = idx
        }
    }

    uint32_t auth = (p->nLocalPlayerSlot == 0);                     // SETZ 0046601a
    self->isAuthority1c = auth;                                     // 0046601f
    if (auth == 0) {                                                // 00466022
        self->counter20 = 0;                                        // 00466024
        return;
    }

    sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;  // 0046602f
    p = sync->pSession;                                             // 00466034
    if (p->nLocalPlayerSlot < 0 && p->dpidLocalPlayer != 0) {       // 00466036..48
        int32_t s = CNetPlayerTable_FindSlotByDPID((void *)((uint8_t *)p + 4),
                                                   &p->dpidLocalPlayer);
        p->nLocalPlayerSlot = s;              // 00466054 stores BEFORE the JL
        if (s >= 0) {
            uint32_t keep = g_PeerSlotClearMask_5423b8[s];                // 00466059
            g_5745b4 &= keep;                            // 00466078
            g_5745b8 &= keep;                            // 0046607e
            g_5745bc &= keep;                            // 00466084
        }
    }

    int32_t slot = p->nLocalPlayerSlot;                             // 0046608a
    self->counter20 = p->pNetIdCounters[slot];                      // 00466090/9a
    p->pNetIdCounters[slot]++;                                      // 004660a2..a5

    sync = (CNetWorldSyncManager *)(uintptr_t)g_NetSession_574644;  // 004660a7
    if (sync->pSession != 0) {                                      // 004660ad
        CNetIdHashNode *node = CFreeListPool_Alloc_0x0C_HashNode(&sync->idPool);   // 004660ba
        if (node != 0) {
            uint32_t id = self->counter20;                          // 004660b2
            node->key = id;                                         // 004660c5
            node->value = (void *)self;                             // 004660c7
            uint32_t i;
            if (sync->idHash.mask != 0) {                           // 004660ca..cf
                i = id & sync->idHash.mask;                         // 004660d1
            } else {
                i = id % sync->idHash.count;                        // 004660db unsigned DIV
            }
            node->chain = sync->idHash.buckets[i];                  // 004660e8..eb
            sync->idHash.buckets[i] = node;                         // 004660ee..f1
        }
    }

    uint32_t pkt[3];                                 // 004660fa..111 ([ESP+0x10..0x18])
    pkt[0] = 3;                                      // lead dword 3 (digest:916)
    pkt[1] = (uint32_t)self->obj->fileIndex160;      // 00466102/0d
    pkt[2] = self->counter20;                        // 00466111
    NetSendOp0D(sync->pSession, pkt);                // 00466115..1b ECX = session, EDX = &pkt
}
RE_REPLACE_SIG(0x00465fa0, StaticEntity_InitNetAuthority, "src/game/entities.cpp", "a144465700");

// -------------------------------------------------------------------- 0x00466430

// ECX = sub-object, bare RET (camera.cpp:17: no ADD ESP at 0x004addc3). Canonical name
// component.cpp:74 / camera.cpp:25; used on CProjectileOrEffect+0x21c (component.cpp:644).
#define SWeaponImpactParams_ClearOffset8 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405950)

// Proj_Ctor, thiscall(self, a1, a2), RET 0x8 (00466509), 220 bytes. The ctor of the
// CProjectileOrEffect family (component.h:808, 0x22c): a1 goes to activeHead (+0x08),
// a2 is the list-head slot this object is inserted into at spawn/prep time (projectile
// free list or effect free list); body read IN FULL against decomp/strat_all.asm this
// session (P066i_prep hypothesis verified, no changes beyond the repo struct):
//  - +0x08 = a1 (00466438); +0x0c = a2 (0046643f); head insert at a2:
//    next = *a2, *a2 = self (00466448..4c); prev = a2 itself (the head doubles as a
//    pseudo-node, 0046644e..56; component.h:803).
//  - zero the fields: +0x50 parentMatrix (0046645d), bytes +0x94/+0x95 (00466460/66),
//    dwords +0x98/+0x9c (0046646c/72; all inside component.h unk_054 - no names),
//    STOSD 17 dwords from +0xa4 = anim[17] (00466442/51/78), +0xa0 model (0046647a),
//    +0xe8 subObj (00466480), +0xec/+0xf0/+0xf4 (00466492/86/8c, inside unk_0ec),
//    +0xf8 = 0xffffffff (00466498, inside unk_0ec), +0xfc buf0fc (004664a2),
//    +0x100 (004664a8, unk_100), +0x104 buf104 (004664ae), +0x108 (004664b4, unk_108),
//    +0x1e0/1e4/1e8 terrCheck*, +0x1f8/1fc/200 fortCheck*, +0x208/20c/210 mineCheck*
//    (004664ba..d8, 004664e4..f0).
//  - LEA ECX,[ESI+0x21c] (004664de) then CALL 0x00405950 SWeaponImpactParams_Clear-
//    Offset8 (canonical, component.cpp:74) on the 0x10-byte sub-object at +0x21c.
//  - +0x1c0 = 1 (004664fb; component.h pendingDestroy slot), EAX = self (00466505).
// Callers: 0x0042cccd, 0x004abd34/abf14/ac0e2 (the latter three in the same FUN -
// the save/scene load paths).
__attribute__((thiscall)) CProjectileOrEffect *Proj_Ctor(CProjectileOrEffect *self,
                                                         CProjectileOrEffect **a1,
                                                         CProjectileOrEffect **a2)
{
    self->activeHead = a1;                                   // 00466438
    self->freeHead = a2;                                     // 0046643f
    self->next = *a2;                                        // 00466448/4a
    *a2 = self;                                              // 0046644c
    self->prev = (CProjectileOrEffect *)a2;                  // 0046644e..56 (slot as pseudo-node)

    uint8_t *b = (uint8_t *)self;
    self->parentMatrix = 0;                                  // 0046645d
    *(uint8_t *)(b + 0x94) = 0;                              // 00466460
    *(uint8_t *)(b + 0x95) = 0;                              // 00466466
    *(uint32_t *)(b + 0x98) = 0;                             // 0046646c
    *(uint32_t *)(b + 0x9c) = 0;                             // 00466472
    memset(self->anim, 0, sizeof(self->anim));               // STOSD 17 dwords 00466478
    self->model = 0;                                         // 0046647a
    self->subObj = 0;                                        // 00466480
    *(uint32_t *)(b + 0xf0) = 0;                             // 00466486
    *(uint32_t *)(b + 0xf4) = 0;                             // 0046648c
    *(uint32_t *)(b + 0xec) = 0;                             // 00466492
    *(uint32_t *)(b + 0xf8) = 0xffffffff;                    // 00466498
    self->buf0fc = 0;                                        // 004664a2
    *(uint32_t *)(b + 0x100) = 0;                            // 004664a8
    self->buf104 = 0;                                        // 004664ae
    *(uint32_t *)(b + 0x108) = 0;                            // 004664b4
    self->terrCheckMs = 0;                                   // 004664ba
    self->terrCheckNext = 0;                                 // 004664c0
    self->terrCheckShift = 0;                                // 004664c6
    self->fortCheckMs = 0;                                   // 004664cc
    self->fortCheckNext = 0;                                 // 004664d2
    self->fortCheckShift = 0;                                // 004664d8
    self->mineCheckMs = 0;                                   // 004664e4
    self->mineCheckNext = 0;                                 // 004664ea
    self->mineCheckShift = 0;                                // 004664f0
    SWeaponImpactParams_ClearOffset8(b + 0x21c);             // 004664de/4f6
    self->pendingDestroy = 1;                                // 004664fb
    return self;                                             // 00466505
}
RE_REPLACE_SIG(0x00466430, Proj_Ctor, "src/game/entities.cpp", "8b44240456");

// -------------------------------------------------------------------- 0x00466510

// Proj_MoveToActive, thiscall(self), bare RET, 48 bytes; the only caller is 0x0041a93a
// in CNetMessageQueueEntry_SpawnRemoteEffect (0x0041a830). Unlinks self from its current
// list and head-inserts it into the
// list slot activeHead (+0x08) — the free->active move of a shot. Read IN FULL vs
// decomp/strat_all.asm this session (P066i_prep confirmed). The list stores prev as a
// pointer to the slot that POINTS at self: the head variable itself for the first
// node, or the previous node's +0x00 for later nodes (component.h:803 — the head
// works as a pseudo-node because next is at +0x00), so "*prev = next" is one
// instruction either way:
//  - prev != 0: *prev = next (00466517/19); next != 0: next->prev = prev (00466521/24)
//  - head = activeHead: next = *head (0046652a/2c); *head = self (0046652e);
//    prev = activeHead again (reload 00466530, store 00466533)
//  - next != 0: next->prev = self (0046653c) — the second node's prev points at the
//    node, not the slot.
__attribute__((thiscall)) void Proj_MoveToActive(CProjectileOrEffect *self)
{
    if (self->prev != 0) {                                   // 00466513
        *(CProjectileOrEffect **)self->prev = self->next;    // 00466517/19
    }
    if (self->next != 0) {                                   // 0046651d
        self->next->prev = self->prev;                       // 00466521/24
    }
    CProjectileOrEffect **head = self->activeHead;           // 00466527
    self->next = *head;                                      // 0046652a/2c
    *head = self;                                            // 0046652e
    self->prev = (CProjectileOrEffect *)self->activeHead;    // 00466530/33
    if (self->next != 0) {                                   // 00466538
        self->next->prev = self;                             // 0046653c
    }
}
RE_REPLACE_SIG(0x00466510, Proj_MoveToActive, "src/game/entities.cpp", "8b410485c0");

// -------------------------------------------------------------------- 0x00466540

// savegame.cpp calls this by address (RE_FUNC sites 0x004c49d5/a94/b4f/c16); the
// deserializer is already rebuilt there, so this TU only needs the RE_FUNC view.
#define CProjectileOrEffect_DeserializeFromSaveRecord \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *), 0x004c3530) // RET 0x4 (c20400 at 0x004c3a13)

// CProjectileOrEffect_ActivateAndInitModel (canonical name per savegame.cpp:3488;
// the M066 reply calls it Proj_ActivateInitModel), thiscall(self, rec), RET 0x4
// (00466589), 76 bytes. Save/load activation: head-insert into the active list at
// +0x08 (same unlink/insert as 0x00466510; read IN FULL vs decomp/strat_all.asm this
// session), then hand rec to the save-record deserializer and mark +0x214:
//  - unlink: prev != 0 -> *prev = next (0046654a/4c); next != 0 -> next->prev = prev
//    (00466554/57)
//  - insert: next = *activeHead (0046655d/5f); *activeHead = self (00466561);
//    prev = activeHead UNCONDITIONALLY at 0046656a (its operand loaded 00466565, the
//    TEST/JZ at 00466568/6d only gates the next->prev = self store 0046656f)
//  - PUSH rec; ECX = self; CALL 0x004c3530 (00466572..79; arg read [ESP+0x8] = entry
//    arg1)
//  - isLocal (+0x214) = 1 (0046657e).
__attribute__((thiscall)) void CProjectileOrEffect_ActivateAndInitModel(
    CProjectileOrEffect *self, const uint8_t *rec)
{
    if (self->prev != 0) {                                   // 00466546
        *(CProjectileOrEffect **)self->prev = self->next;    // 0046654a/4c
    }
    if (self->next != 0) {                                   // 00466550
        self->next->prev = self->prev;                       // 00466554/57
    }
    self->next = *self->activeHead;                          // 0046655d/5f
    *self->activeHead = self;                                // 00466561
    self->prev = (CProjectileOrEffect *)self->activeHead;    // 00466565/6a (uncond)
    if (self->next != 0) {                                   // 00466568/6d
        self->next->prev = self;                             // 0046656f
    }
    CProjectileOrEffect_DeserializeFromSaveRecord(self, rec);    // 00466572..79
    self->isLocal = 1;                                       // 0046657e
}
RE_REPLACE_SIG(0x00466540, CProjectileOrEffect_ActivateAndInitModel, "src/game/entities.cpp", "568bf18b46");

// ============================================================================
// 128-fix-13b (session 328): standalone-only rebuilds of the unhooked LAB_
// targets of the CStaticEntity / CWorld*Entity vtables (fptr_0053c2f8 / 53c318 /
// 53c330 / 53c350) and the LedgeBuilder table (fptr_0053c3d0). check_hooks rule
// (a) forbids RE_REPLACE at these VAs (none is a function entry in
// functions.tsv), so rdata.c keeps the raw 1998 values and
// src/core/standalone_init.cpp (Strat_ApplyExtraVtableFixups) writes &Fn into
// the slot VAs at exe start-up. The proxy build never compiles this block.
// Each body: asm read IN FULL via tools/scripts/asm.py THIS session; address
// ranges in the comments. strat_re.exe is never run -> label asm-read.
// ============================================================================
// ---- batch E helper macros (moved ABOVE the guard by M142l-3 session 567,
// because the now-hooked 0x00461f10 body below the split guard uses them;
// slot-2 helper callees, NOT rebuilt (LAB ranges 0x00462f00/0x004631b0/
// 0x00463470; RET n read from the call sites' no-ADD-ESP pattern at
// 00464dac / 00464eb3 / 00464ef1):
// terrain.cpp:2143 declares it C++-local; call it through the generated name.
#define Extractor_ExtractTransformedVertices \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *), 0x00492a20) // plain RET, no stack args (terrain.cpp:2140)
#define ColliderPointsPrep_00462f00 \
    RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *, void *, void *), 0x00462f00) // RET 8 (00464dac PUSH 0,0; 00462065 PUSH idx, scratch)
#define ColliderPointsBuild_00462120 \
    RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *self, void *pOutPair, uint32_t count, \
              void *idx, uint32_t scratch0, uint32_t arg3), 0x00462120) // RET 0x14 (0046215d); caller pushes 0046208f..93 arg3,scratch0,idx,count,pOutPair; own body: E+0x4 = pair ([EBP+4] buffer store 0046217b), E+0x8 = count (malloc 12*n 00462136), E+0xc = idx (CMP [EDX],ESI 004621e9), E+0x10 = scratch0 number (+1 loop bound 0046212a)
#define ColliderPointsDedupe_004631b0 \
    RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *self, const void *buf, uint32_t n), 0x004631b0) // RET 8
#define ColliderPointsFinalize_00463470 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, const void *buf, uint32_t n), 0x00463470) // RET 8
#ifdef STRAT_STANDALONE

// fptr_0053c318 entry 2. 00463990..92 (3 bytes): MOV EAX,[ECX]; JMP [EAX+0x10] -
// a tail jump to the DYNAMIC vtable slot 4 with ECX = self and the caller's
// stack/return address intact (the dtor 0x004639a0 installs this table while the
// object dies; slot 4 of the live classes is 0x00465e90). Naked clone, ABI-identical.
extern "C" __attribute__((naked)) void StaticEntity_ForwardToDerivedSlot4_00463990(void)
{
    __asm__ volatile(
        ".intel_syntax noprefix\n\t"
        "mov eax, dword ptr [ecx]\n\t"    // 00463990 MOV EAX,[ECX]
        "jmp dword ptr [eax + 0x10]\n\t"  // 00463992 JMP [EAX+0x10]: tail jump, caller's
        ".att_syntax prefix\n\t");        //        args/return address and ECX intact
}

// fptr_0053c2f8/53c318/53c330/53c350 entry 0. 004639a0..bd: AL = flags, ESI = ECX,
// store the static-entity vtable FIRST (004639a9, before the flag test),
// Mem_Free (CRT 0x00523220) only when AL & 1, EAX = self, RET 4. Same shape as
// NetPacketHandler_ScalarDeletingDtor_Base_0040b120 (128-fix-13a).
extern "C" void *__attribute__((thiscall)) StaticEntity_ScalarDeletingDtor_004639a0(
    void *self, uint32_t flags)
{
    *(void **)self = kVtbl_StaticEntity_53c318;     // 004639a9 MOV dword [ESI],0x53c318
    if ((uint8_t)flags & 1u)                        // 004639a0 MOV AL,[E+4] / 004639a7 TEST AL,1 / JZ
        Mem_Free(self);                             // 004639b1..b7 PUSH ESI; CALL 0x00523220; ADD ESP,4
    return self;                                    // 004639ba MOV EAX,ESI; POP ESI; RET 4
}

// fptr_0053c330 entry 4 (popup turret only). 00463e40..af, plain RET (no stack
// args): if the object is within rangeSq of the camera (float triple at
// controller+0x70/74/78; the used pair is +0x70 = x and +0x78 = z, the middle skipped,
// docs/standalone + globals.h "THE 0x5bde80 TWO-LEVEL GLOBAL"), advance the placed
// object's phase float at +0xe8 by the archetype record's +0x0a value and clear it
// when it passes 1.0. x87 stack note: the FST [ESP] at 00463e58 clobbers the
// PUSH ECX save slot with the rounded dx; the POP ECX at 00463eae feeds RET only
// (ECX not preserved). CW 0x027f = PC 53-bit: the register chain is modelled in
// double (exact for float operands), the FST memory temp as float.
extern "C" void __attribute__((thiscall)) PopupTurret_FirePhaseAccumulate_00463e40(
    CWorldTurretEntity *self)
{
    const float *cam = (const float *)((const uint8_t *)g_pCameraController_5bde80 + 0x70);
    // M142a fix (2026-11-25): the z coordinate sits at +0x78 = cam[2], NOT cam[1].
    // 00463e49 `FLD dword ptr [EAX + 0x8]` after ADD EAX,0x70 - the +0x74 float (the
    // middle of the x/y/z camera triple at +0x70/+0x74/+0x78) is never read. Using
    // cam[1] here changed dz -> the FCOMP sum gate at 00463e6a flipped -> the rebuild
    // entered the accumulate block and deref'd [obj+0xe0] where the 1998 code returned
    // (diff_emulate 0x00463e40: mem + ret-vs-UC_ERR_READ_UNMAPPED rows).
    double dx = (double)cam[0] - (double)self->posX;      // 00463e4c FLD [EAX]; 00463e4e FSUB [ECX+8]
    double dz = (double)cam[2] - (double)self->posZ;      // 00463e49 FLD [EAX+8]; 00463e53 FSUB [ECX+0xc]
    double prodX = dx * (double)(float)dx;                // 00463e58 FST [ESP] (rounded); 00463e60 FMUL [ESP]
    double sum = prodX + dz * dz;                         // 00463e66 FMUL ST2; 00463e68 FADDP
    if (!(sum > (double)self->rangeSq)) {                 // 00463e6a FCOMP [ECX+0x40]; 00463e6f TEST AH,0x41; JZ
        CEditorPlacedObject *o = self->obj;               // 00463e76 MOV EAX,[ECX+4]
        float *acc = (float *)&o->clear0e4[(0xe8 - 0xe4) / 4];   // +0xe8, same view as PopupTurret_Ctor (line 275)
        const PlacedObjArchetype *arch =
            (const PlacedObjArchetype *)(uintptr_t)o->dw0e0;     // 00463e79 MOV EDX,[EAX+0xe0]
        *acc = (float)((double)*acc + (double)arch->value_0a);   // 00463e7f..88 FLD [+0xa]; FADD; FSTP [EAX+0xe8]
        if (*acc > k_fOne_53c2ec)                         // 00463e97 FCOMP [0x0053c2ec]; TEST AH,0x41; JNZ skip
            *acc = 0.0f;                                  // 00463ea4 MOV dword [ECX+0xe8],0 (= +0.0f, same bits)
    }
}

// fptr_0053c330 entry 5. 00463eb0..1b, thiscall(self, float *pPos3), RET 4, EAX = 1.
// Two rand() draws (0x005283a0 = Crt_Rand bridge) each mapped n = 4 - (rand % 9)
// (IDIV by 9 is signed; rand() >= 0). The first n is rounded to float and added to
// posX; the SECOND n is FILD'd at 00463ef2 and stays on the x87 stack until it is
// ADDED to posZ at 00463f0b (FADD ST0,ST1, x87expr: "[EAX + 0x8] = ([ESI + 0xc] +
// int(slot[E-0x8]))"), the leftover copy being popped by the FSTP ST0 at 00463f16.
// The y component is the weather water-Y global.
extern "C" uint32_t __attribute__((thiscall)) PopupTurret_SpawnPosition_00463eb0(
    CWorldTurretEntity *self, float *pPos3)
{
    int32_t n1 = 4 - Crt_Rand() % 9;                    // 00463eb6..c8
    float f1 = (float)n1;                               // 00463ece FILD slot E-0x8 (n1); 00463ed2 FSTP slot E-0x4
    int32_t n2 = 4 - Crt_Rand() % 9;                    // 00463ed6..ee; FILD'd at 00463ef2, used for pPos3[2]
    pPos3[0] = (float)((double)self->posX + (double)f1);// 00463ef2 FILD n2 slot E-0x8; 00463ef6 FLD [ESI+8];
                                                        // 00463ef9 FADD slot E-0x4 (f1); 00463efd FSTP [EAX]
    pPos3[1] = g_DefaultWeatherCamY_589a84;             // 00463eff..05 MOV ECX,[0x00589a84]; MOV [EAX+4],ECX
    pPos3[2] = (float)((double)self->posZ + (double)n2);// 00463f08..0e FLD [ESI+0xc]; FADD ST0,ST1 (n2 in ST1,
                                                        // d8c1); FSTP [EAX+8] (A982k; x87expr 00463f0e)
    return 1;                                           // 00463f11 MOV EAX,1; FSTP ST0; POP ESI; RET 4
}

// fptr_0053c3d0 entry 1 (LedgeBuilder_Build, the FactoryVtSlot1 that
// world.cpp:25746 calls as vt[1](obj, cellSize, yScale)). 00464d00..2e:
// FCOMP [0x0053c3bc] = 0.0f (Ghidra read_memory 0x0053c3b8 this session): negate
// yScale when yScale > 0 (NaN / <= 0 keep their value), then the extractor's
// heightfield build with ECX = this (the CMeshGeometryExtractor subobject sits at
// offset 0 of the builder, terrain_map.md 4.5). RET 8 = own 2 float args.
#define LedgeBuilder_BuildHeightfield \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, float, uint32_t, int32_t, int32_t), 0x004921c0) // RET 0x10 (no ADD ESP after 00464d29); p2 = the raw float bits (terrain.cpp names it void *p2)
extern "C" void *__attribute__((thiscall)) LedgeBuilder_Build_00464d00(
    void *self, float cellSize, float yScale)
{
    if (yScale > 0.0f)                                  // 00464d04 FCOMP [0x0053c3bc]=0.0f; JNZ when <=0/NaN
        yScale = -yScale;                               // 00464d11..17 FLD; FCHS; FSTP [E+8]
    uint32_t yBits;                                     // PUSH EAX passes the dword, not a value
    memcpy(&yBits, &yScale, 4);                         // conversion (float arg, void *p2 callee)
    return LedgeBuilder_BuildHeightfield(self, cellSize, yBits, 0, 1);
                                                        // 00464d1b..29 PUSH 1, 0, EAX=[E+8], EDX=[E+4]; CALL 0x004921c0
}

// ---- batch B: the three methods shared by the world-turret and lava-vent tables
// (fptr_0053c2f8 entries 2/5/6 = fptr_0053c350 entries 2/5/6; 0x00463a60 is also
// fptr_0053c330 entry 2). Asm read IN FULL via asm.py THIS session.

// Virtual slots used by StaticEntity_Update_00463a60 (slot4 RET 0, slot5/6 RET 4,
// matching PopupTurret_FirePhaseAccumulate_00463e40 / PopupTurret_SpawnPosition_00463eb0
// and Turret_ComputeSpawnPos_00463ac0 / Turret_FireProjectile_00463c90).
typedef void     (__attribute__((thiscall)) *TurretVtSlot4)(void *self);
typedef uint32_t (__attribute__((thiscall)) *TurretVtSlot5)(void *self, float *pOut3);
typedef void     (__attribute__((thiscall)) *TurretVtSlot6)(void *self, const float *pOut3);

// fptr_0053c2f8/53c330/53c350 entry 2 = the entity "Update" tick.
// 00463a60..b1 (82 B): virtual slot 4 unconditionally; then fire gating
// (isAuthority1c != 0, burstLeft != 0, !(obj->value168 & 2) byte test at +0x168,
// g_GameMs >= nextFireTime unsigned), slot 5 into a 3-float frame, and slot 6 with
// that same frame when slot 5 returned non-zero. Plain RET.
extern "C" void __attribute__((thiscall)) StaticEntity_Update_00463a60(
    CWorldTurretEntity *self)
{
    // M144-25 (session 570): the vtable pointer is LOADED THREE TIMES by the 1998 asm, once
    // right before each virtual dispatch - 00463a66 `8b06 MOV EAX,[ESI]` -> 00463a68
    // `ff5010 CALL [EAX+0x10]`; 00463a91 `8b16 MOV EDX,[ESI]` -> 00463a9a `ff5214
    // CALL [EDX+0x14]`; 00463aa1 `8b16 MOV EDX,[ESI]` -> 00463aaa `ff5218 CALL [EDX+0x18]`.
    // The body used to cache self->vtbl once, so a slot-4 or slot-5 callee that changes the
    // entity's class (its vtable word) would keep dispatching through the stale table; the
    // original picks up the new one at the next dispatch. Cache deleted: each site re-reads
    // self->vtbl exactly where the asm does. (asm read IN FULL this session,
    // decomp/strat_all.asm 00463a60..00463aae.)
    ((TurretVtSlot4)((void **)self->vtbl)[4])(self);    // 00463a66-68 CALL [EAX+0x10]
    if (((CStaticEntity *)self)->isAuthority1c == 0)    // 00463a6b..70 (+0x1c, base field)
        return;
    if (self->burstLeft == 0)                           // 00463a72..77
        return;
    if (self->obj->value168 & 2u)                       // 00463a7c TEST byte [ECX+0x168],2 (byte at +0x168 = value168's LSB)
        return;
    if ((uint32_t)g_GameMs < self->nextFireTime)        // 00463a85..8f (unsigned JC)
        return;
    float frame[3] = { 0.0f, 0.0f, 0.0f };              // E-0xc..E-4 (fully written by slot 5 below)
    if (((TurretVtSlot5)((void **)self->vtbl)[5])(self, frame) != 0)  // 00463a91..9f (reload at 00463a91)
        ((TurretVtSlot6)((void **)self->vtbl)[6])(self, frame);       // 00463aa1..aa (reload at 00463aa1)
}

// fptr_0053c2f8/53c350 entry 5. 00463ac0..6d (238 B): scan or validate the target
// (gate: g_GameMs >= nextScanTime, unsigned), then compute a jittered aim point
// around the fortress target. EBX = (long)(fort->radius * 0.666666687f
// [0x0053c2e0]) via __ftol (0x005283d0, truncation); base = EBX >> 1 (ARITHMETIC);
// each draw n = base - rand() % EBX (signed IDIV - EBX == 0 faults, as in the
// original). Out = (fort->posX + f(n1) rounded float, fort->posY raw dword,
// fort->posZ + (float)n2). x87 chain exact in double (PC 53-bit).
#define k_f2over3_53c2e0 RE_GLOBAL(const float, 0x0053c2e0)   // rdata.c flt_0053c2e0 = 0.666666687
extern "C" uint32_t __attribute__((thiscall)) Turret_ComputeSpawnPos_00463ac0(
    CWorldTurretEntity *self, float *pOut3)
{
    if ((uint32_t)g_GameMs >= self->nextScanTime)       // 00463acd..d4 JC
        Turret_ScanNearest(self);                       // 00463ad6 direct CALL 0x00463b70
    else
        Turret_ValidateTarget(self);                    // 00463add direct CALL 0x00463c30
    CFortress *fort = self->target;                     // 00463ae2
    if (fort == 0)
        return 0;                                       // 00463ae9..ef RET 4
    int32_t ebx = (int32_t)((double)fort->radius * (double)k_f2over3_53c2e0); // 00463af2..03 (ftol trunc)
    int32_t base = ebx >> 1;                            // 00463b07 SAR ESI,1 (arith)
    int32_t n1 = base - Crt_Rand() % ebx;               // 00463b09..13; ebx == 0 -> SIGFPE (original faults too)
    float f1 = (float)n1;                               // 00463b19 FILD slot E-0x8 (n1); 00463b1d FSTP slot E-0x4
    int32_t n2 = base - Crt_Rand() % ebx;               // 00463b21..30
    pOut3[0] = (float)((double)fort->posX + (double)f1);// 00463b36..44 FILD n2; FLD [ECX+0x1fc]; FADD f1; FSTP [EAX]
    pOut3[1] = fort->posY;                              // 00463b46..4f MOV [EAX+4], fort+0x294 (dword copy)
    pOut3[2] = (float)((double)fort->posZ + (double)n2);// 00463b57..60 FLD [EDX+0x200]; FADD ST0,ST1(n2); FSTP
    return 1;                                           // 00463b63..6d MOV EAX,1; FSTP ST0; RET 4
}

// fptr_0053c2f8/53c350 entry 6. 00463c90..19 (137 B), RET 4 (aim frame arg popped):
// g_bAIDisabled_574b50 != 0 -> return WITHOUT retiming (00463c9d JNZ 0x00463d15).
// Projectile pool g_ProjFree_5acc50 == 0 -> skip both spawn calls but still
// re-time. Muzzle frame {posX, 10.0f (0x41200000 at 00463cc9), posZ} on the stack;
// FireWorldTurretAtPos(archIdx, muzzle, aim = arg1, obj) then the type-0x49
// world-space spawn with the same frame and two zero dwords as p4/p5 (fastcall,
// ECX = 0x49, EDX unused). Then burstLeft-- when > 0 and
// nextFireTime = g_GameMs + fireInterval.
#define Turret_FireWorldTurretAtPos \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, int32_t archIdx, \
              const float *muzzle3, const float *aim3, void *ent), 0x0046a1b0) // RET 0x10 (no ADD ESP at 00463cd1; def projectile.cpp:2287)
// component.cpp:2670's macro is not visible here; identical RE_FUNC form
// (00440a74 ECX archetype, RET 0x14 seen at 00463cd6..f8 no-ADD-ESP + c21400).
#define SpawnWorldSpaceWithVel \
    RE_FUNC(void (__attribute__((fastcall)) *)(int32_t idx, uint32_t unusedEdx, \
              float x, float y, float z, float p4, float p5), 0x0046b7c0)
extern "C" void __attribute__((thiscall)) Turret_FireProjectile_00463c90(
    CWorldTurretEntity *self, const float *pAim3)
{
    if (g_bAIDisabled_574b50 != 0)
        return;                                         // 00463c90..9d
    if (g_ProjFree != 0) {                              // 00463c9f..a7
        float frame[3];                                 // E-0xc/E-8/E-4, all three written 00463caf/ccb6/3cc9
        frame[0] = self->posX;
        frame[1] = 10.0f;                               // 00463cc9 MOV [ESP+0x18],0x41200000
        frame[2] = self->posZ;
        Turret_FireWorldTurretAtPos(g_ProjFree, self->archIdx, frame, pAim3, self->obj);
                                                        // 00463cbe..d1 PUSH [ESI+4], pAim, &frame,
                                                        // [ESI+0x30]; ECX = g_ProjFree loaded at
                                                        // 00463c9f, unchanged to the CALL (A982k)
        SpawnWorldSpaceWithVel(0x49, 0u,                // 00463cd6..f8 ECX = 0x49, RET 0x14
                               frame[0], frame[1], frame[2], 0.0f, 0.0f);
    }
    if (self->burstLeft > 0)                            // 00463cfd..02 JLE
        self->burstLeft--;
    self->nextFireTime = g_GameMs + self->fireInterval; // 00463d08..12
}

// fptr_0053c330 entry 6 (popup fire). 00463f20..25 (261 B), RET 4 (aim frame arg).
// ECX is reloaded to g_ProjFree (00463f26) and becomes the new projectile's self
// for Proj_SpawnWithVelocity (0x00467550, thiscall + 3 stack args, RET 0xc).
// Frames (ESP=E-0x20 at the FSTPs): pos3 = E-0x18/-0x14/-0x10, vel3 = E-0xc/-8/-4.
//  - pos3 = (turret posX [00463f53 FSTP], 1.0f [00463f8f MOV 0x3f800000],
//    turret posZ [00463f5f FSTP]); the posX/posZ are also the FSUB memory operands.
//  - ext chain (PC 53-bit, modelled in double): dx = aim.x - pos3.x,
//    dy = aim.y - 1.0f ([0x0053c2ec]), dz = aim.z - pos3.z (00463f65 FSUB
//    [E-0x10] = the posZ FSTPed at 00463f5f; the old "az = aim.z" missed it);
//    p1 = dy*dy (x87expr 00463f74: FLD ST1 at 00463f72 pushes dy, so FMUL ST2
//    SQUARES dy - the old "dy*dx" was wrong), p2 = dx*dx (00463f76..78),
//    p3 = dz*dz (00463f7a..7c), sum = (p1+p2)+p3
//    (FADDP 00463f80/8b), FSQRT (00463f97), q = double[0x0053c2f0] / sum_sqrt
//    (FDIVR 00463fa1). That qword is 2.0, NOT 1.0: Ghidra read_memory of
//    0x0053c2e8 (this session) shows 00 00 00 00 00 00 00 40 at 0x0053c2f0
//    (= 0x4000000000000000); the 1.0 at 0x0053c2ec is the FLOAT before it,
//    and that one is the FSUB operand at 00463f45 (review 1126 #7).
//    vel3 = fl32(q*dx), fl32(q*dy), fl32(q*dz) (00463fb9..c3; x87expr: each
//    store = q * the same m32 difference its square used).
//  - PROJ_ARCHETYPES[archIdx] record = 0x005acc70 + 156*archIdx (00463f84..8d).
//  - then SpawnWorldSpaceWithVel(0x49, 0u, pos3[0], pos3[1], pos3[2], 0.0f,
//    0.0f): 0x00467550 is RET 0xc, so after CALL 00463fcf ESP = E-0x24 (the
//    three arg pushes + retaddr are gone): the reloads 00463fd4 [ESP+0xc] =
//    E-0x18, 00463fdc [ESP+0x18] = E-0x14 (2 pushes in), 00463fe3 [ESP+0x28]
//    = E-0x10 (SUB 0xc) -> pos3[0], pos3[1], pos3[2] stored into the
//    SUB ESP,0xc float frame at 00463fee..f3 (A982k fixed the old
//    (pos3[0], pos3[2], vel3[0]) reading).
//  - g_ProjFree == 0 skips ONLY the two spawns (00463f2f JZ 0x00463ffc); the
//    re-timing always runs: nextFireTime = g_GameMs + fireInterval +
//    (0x177 - rand() % 0x2ee) (00463ffc..1f, signed IDIV, rand >= 0). No burst
//    decrement (popup burstLeft stays -1). PUSH EBX/POP EBX at 00463f6c/00463ffb
//    is frame-slot shifting only (EBX never used by the callee).
#define Popup_ProjSpawnWithVelocity \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *selfProj, const void *archRec, \
              const float *pos3, const float *vel3), 0x00467550) // RET 0xc (def projectile.cpp:456; RET seen at the 00463fcf site: 3 args, no ADD ESP)
extern "C" void __attribute__((thiscall)) PopupTurret_FireProjectile_00463f20(
    CWorldTurretEntity *self, const float *pAim3)
{
    if (g_ProjFree != 0) {                              // 00463f26..2f
        // M142f: 1998 keeps every value here in 80-bit x87 registers and does the sqrt
        // with the FSQRT opcode (00463f97), which honours the control word (the game runs
        // 24-bit precision: CW 0x007f). A `double` chain + __builtin_sqrt became a CALL
        // _sqrt in this build (build/strat_re.exe disasm), which always computes 64-bit
        // correctly-rounded and would differ under 0x007f. Same model as x87.h.
        ld tx = self->posX;
        ld dx = (ld)pAim3[0] - tx;                      // 00463f40..59 (tX stored, reloaded at FSUB)
        ld dy = (ld)pAim3[1] - (ld)k_fOne_53c2ec;       // 00463f45 FSUB [0x0053c2ec]
        ld tz = self->posZ;                             // 00463f5f FSTP [E-0x10]
        ld dz = (ld)pAim3[2] - tz;                      // 00463f4e; 00463f65 FSUB reloads [E-0x10]
        ld p1 = dy * dy, p2 = dx * dx, p3 = dz * dz;    // 00463f72..7c (FLD ST1 = dy, FMUL ST2 squares it)
        ld q = (ld)RE_GLOBAL(const double, 0x0053c2f0)  // 00463fa1 FDIVR qword ptr [0x0053c2f0] = 2.0
             / x87_fsqrt((p1 + p2) + p3);               // FSQRT 00463f97; FDIVR = const / ST0
        float pos3[3], vel3[3];
        pos3[0] = self->posX;                           // 00463f53 FSTP [E-0x18]
        pos3[2] = self->posZ;                           // 00463f5f FSTP [E-0x10]
        vel3[0] = (float)(q * dx);                      // 00463fb9 FSTP [E-0xc]
        vel3[1] = (float)(q * dy);                      // 00463fbf FSTP [E-8]
        vel3[2] = (float)(q * dz);                      // 00463fc3 FSTP [E-4] (x87expr: q * dz)
        pos3[1] = 1.0f;                                 // 00463f8f MOV dword [E-0x14],0x3f800000
        const void *arch = (const void *)(uintptr_t)(0x005acc70u + 156u * (uint32_t)self->archIdx);
        Popup_ProjSpawnWithVelocity(g_ProjFree, arch, pos3, vel3); // 00463fcf (ECX = g_ProjFree)
        SpawnWorldSpaceWithVel(0x49, 0u, pos3[0], pos3[1], pos3[2], 0.0f, 0.0f);
                                                        // 00463fd4..f6 (after RET 0xc, ESP=E-0x24):
                                                        // EDX=[E-0x18], EDI=[E-0x14], EBX=[E-0x10]
    }
    uint32_t extra = 0x177u - (uint32_t)(Crt_Rand() % 0x2ee);  // 00463ffc..14
    self->nextFireTime = self->fireInterval + extra + (uint32_t)g_GameMs; // 00463f16..1f ADD/ADD
}

// ---- batch D: the two slots shared by ALL four tables (entry 3 = 0x00465c90
// x4, entry 4 of the world/lava + base tables = 0x00465e90 x3).
#define StatNetSend_PeerOpcode_44 \
    RE_FUNC(int (__attribute__((fastcall)) *)(void *pTransport, const uint32_t *pNetId, \
              const uint32_t *pData12, uint32_t uExtra), 0x0040aae0) // RET 8; EAX = 0x00414650 result passes through 0040ab4f..53 (def NetSend_PeerOpcode_44)
#define StatNetSend_BroadcastOpcode_43 \
    RE_FUNC(int (__attribute__((fastcall)) *)(void *pTransport, const uint32_t *pPacket), 0x0040aaa0) // plain RET; EAX passthrough 0040aada..dd (def NetSend_BroadcastOpcode_43)
// Constants (Ghidra read_memory 0x0053c3f0/0x0053c400 THIS session):
#define k_fSqrt3_53c3fc RE_GLOBAL(const float, 0x0053c3fc)  // 0x3FDB3D7 = 1.7321777f
#define k_fZero_53c400 RE_GLOBAL(const float, 0x0053c400)   // 0.0f
#define k_f005_53c404  RE_GLOBAL(const float, 0x0053c404)   // 0.05f

// fptr_0053c2f8/318/330/350 entry 3: TakeDamage(self, const float *pPos3, float
// damage), RET 8. 00465c90..4e (447 B), read IN FULL this session:
//  - NOT authority (00465c97): relay NetSend_PeerOpcode_44(transport=[0x574644]'s
//    first member, &self->counter20, pPos3 as 12-byte payload, damage raw bits)
//    and RET (the uExtra float arrives as its own dword, as in 00465e90's arg).
//  - authority, obj->f16c "zero or NaN" (FCOMP [0x0053c400]=0.0f, C3 gate):
//    n = (int)(damage * 0.05f [0x0053c404]) via ftol; n > 0 spawns n type-0x49
//    projectiles AT the hit position pPos3, then RET (n <= 0 just RETs).
//  - else: obj->f170 -= damage (one float rounding, x87 exact-operand chain).
//    f170 <= 0.0f OR NaN (00465d3b FCOMP 0.0f, 00465d43 TEST AH,0x41, JZ
//    00465e15 only when C3=0&&C0=0 = strictly greater; A982l fixed the old
//    inverted gate): 00465d4c first zeroes obj->f170, then skip when
//    obj->value168 bit 2 set; else spawn one type-0x45 effect at (turret posX,
//    0.0f, posZ); obj->flag0d4 = 3; when online send
//    NetSend_BroadcastOpcode_43(transport, pkt{counter20, ++seq10, MOVSX
//    flag0d4, f170 dword = 0.0f after the 00465d4c zero store}); obj->value168
//    |= 2; and call UI node (obj->uiNode010) virtual slot 21 (offset 0x54).
//    f170 > 0.0f (00465e15): when f16c * 1.7321777f >= f170 (ordered;
//    C0 gate) and dmgA14 == 0: dmgB18 = 0, dmgA14 = g_GameMs + 0xea60 (60 s;
//    that is the window StaticEntity_AmbientSpawn_00465e90 runs in).
extern "C" void __attribute__((thiscall)) StaticEntity_TakeDamage_00465c90(
    CStaticEntity *self, const float *pPos3, float damage)
{
    if (self->isAuthority1c == 0) {                        // 00465c97..9c JNZ -> authority
        void *transport = *(void *const *)(uintptr_t)g_NetSession_574644; // 00465ca7..b0
        uint32_t dmgBits; memcpy(&dmgBits, &damage, 4);
        StatNetSend_PeerOpcode_44(transport, &self->counter20,
                                  (const uint32_t *)pPos3, dmgBits);      // 00465ca6..b2
        return;                                            // 00465cb7..bc RET 8
    }
    CEditorPlacedObject *o = self->obj;                    // (authority)
    if (o->f16c == k_fZero_53c400 || o->f16c != o->f16c) { // 00465cc8 FCOMP 0.0f; TEST AH,0x40 (C3: equal or NaN)
        int32_t n = x87_ftol((long double)((double)damage * (double)k_f005_53c404)); // 00465cd5..df ftol 0x005283d0
        if (n > 0) {                                       // 00465ce6 JLE -> end
            for (int32_t i = 0; i < n; i++)                // 00465cf2..d18 (ECX = 0x49 each round)
                SpawnWorldSpaceWithVel(0x49, 0u, pPos3[0], pPos3[1], pPos3[2], 0.0f, 0.0f);
        }
        return;                                            // 00465d1a..1f (n <= 0: 00465e49)
    }
    o->f170 = (float)((double)o->f170 - (double)damage);   // 00465d22..2c FLD; FSUB [E+8]; FSTP
    if (o->f170 <= k_fZero_53c400 || o->f170 != o->f170) { // 00465d35..46: FCOMP 0.0f, TEST AH,0x41;
                                                           // JZ 00465e15 ONLY when C3=0&&C0=0 (> 0),
                                                           // so this block = f170 <= 0.0f OR NaN
                                                           // (A982l: the old "> 0.0f" was inverted)
        o->f170 = 0.0f;                                    // 00465d4c MOV dword [ECX+0x170],0x0
        if (o->value168 & 2u)                              // 00465d56..60 TEST byte [+0x168],2
            return;
        CWorldTurretEntity *tw = (CWorldTurretEntity *)self;
        SpawnWorldSpaceWithVel(0x45, 0u, tw->posX, 0.0f, tw->posZ, 0.0f, 0.0f);
                                        // 00465d66..9a frame {+0x8, 0.0f (00465d73), +0xc}, ECX = 0x45
        o->flag0d4 = 3;                                    // 00465da2
        if (g_NetSession_574644 != 0) {                    // 00465da9..b0
            uint32_t pkt[4];
            pkt[0] = self->counter20;                      // 00465db5 [ESI+0x20]
            self->seq10 = self->seq10 + 1;                 // 00465db8..bd INC [ESI+0x10]
            pkt[1] = (uint32_t)self->seq10;
            // Review 1126 #8: the offsets decide, not the instruction order. The packet
            // starts at [ESP+0x8] (00465de1 LEA EDX,[ESP + 0x8]), so [ESP+0x10] = pkt[2]
            // and [ESP+0x14] = pkt[3]: 00465dd2 MOV EDX,[EAX + 0x170] + 00465ddd MOV
            // [ESP + 0x10],EDX put the raw f170 dword in pkt[2], while 00465dc7 MOVSX
            // ECX,byte [EAX + 0xd4] + 00465dce MOV [ESP + 0x14],ECX put flag0d4 in pkt[3]
            // (MSVC scheduled that store first).
            memcpy(&pkt[2], &o->f170, 4);                  // 00465dd2/00465ddd -> [ESP+0x10]
            pkt[3] = (uint32_t)(int32_t)o->flag0d4;        // 00465dc7/00465dce -> [ESP+0x14]
            void *transport = *(void *const *)(uintptr_t)g_NetSession_574644;
            StatNetSend_BroadcastOpcode_43(transport, pkt);// 00465de1..e7
        }
        o->value168 = o->value168 | 2u;                    // 00465dec..f8 dword OR
        void *ui = o->uiNode010;                           // 00465dfe..01
        if (ui != 0) {
            void **vt = *(void ***)ui;
            ((void (__attribute__((thiscall)) *)(void *))vt[21])(ui);
                                        // 00465e08..0a CALL [vt+0x54], ECX = ui, no stack args
        }
        return;                                            // 00465e0d..12
    }
    double lhs = (double)o->f16c * (double)k_fSqrt3_53c3fc; // 00465e15..1b FLD; FMUL [0x0053c3fc]
    if (lhs >= (double)o->f170) {                          // 00465e21..2c FCOMP; TEST AH,0x1 (C0: < or NaN skips)
        if (self->dmgA14 == 0) {                           // 00465e2e..33 JNZ -> end
            self->dmgB18 = 0;                              // 00465e35 [+0x18]
            self->dmgA14 = (int32_t)(g_GameMs + 0xea60u);  // 00465e3c..46 [+0x14] = now + 60000
        }
    }
}

// fptr_0053c2f8/53c350/53c318 entry 4. 00465e90..fe (111 B), plain RET:
// ambient puff while damaged: runs while g_GameMs < dmgA14 (the 60 s window set
// by TakeDamage, JNC gate at 00465e9f), obj != 0, obj->onScreen4c != 0
// (+0x4c pointer-ish field, TEST at 00465eab) and g_GameMs >= dmgB18
// (00465eb2 JC skip = 1500 ms cooldown). Spawn (posX, 5.0f [0x40a00000], posZ)
// type 0x49; dmgB18 = g_GameMs + 1500.
extern "C" void __attribute__((thiscall)) StaticEntity_AmbientSpawn_00465e90(
    CStaticEntity *self)
{
    if ((uint32_t)g_GameMs >= (uint32_t)self->dmgA14)      // 00465e9c..9f JNC -> RET
        return;
    CEditorPlacedObject *o = self->obj;                   // 00465ea1..a6
    if (o == 0 || o->onScreen4c == 0)                     // 00465ea8..ad
        return;
    if ((uint32_t)g_GameMs < (uint32_t)self->dmgB18)       // 00465eaf..b2 JC -> RET
        return;
    CWorldTurretEntity *tw = (CWorldTurretEntity *)self;
    SpawnWorldSpaceWithVel(0x49, 0u, tw->posX, 5.0f, tw->posZ, 0.0f, 0.0f);
                                                        // 00465eb4..e8 (y = 0x40a00000 = 5.0f)
    self->dmgB18 = (int32_t)(g_GameMs + 1500u);           // 00465eed..f7 (0x5dc)
}

// ---- batch E: the LedgeBuilder table fptr_0053c3d0 entries 2..6.
// (the batch-E helper macros moved above the #ifdef STRAT_STANDALONE guard
// by M142l-3 session 567 - the hooked 0x00461f10 body uses them unguarded.)

// fptr_0053c3d0 entry 2. 00464d40..ff (480 B), thiscall(self, arg1, **ppOutBuf,
// *pOutCount, arg4flag), RET 0x10. Asm read IN FULL THIS session (asm.py + the
// strat_all.asm slice 130648..130725). Steps and slots numbered in comments:
// 1 *ppOutBuf = *pOutCount = 0; 2 ExtractTransformedVertices == 0 -> RET 0;
// 3-5 DYNAMIC virtual slots 4/5/6 (this table: 0x00464f20, 0x004653f0(self,arg1),
//   0x004656e0) each must return != 0; 6 ColliderPointsPrep(self,0,0);
// 7 count = min(nCount of CDynArray* [self+0x84], nCount of [self+0x8c]) (00464de0;
//   ties take the +0x8c side; NULL array counts as 0; count == 0 -> RET 1);
// 8 crt_malloc(count*12) into *ppOutBuf (NULL -> RET 0);
// 9 loop count times: element i of the +0x8c array (stride nElemSize; the
//   negative-offset reverse walk 00464e39..42 is DEAD - the byte cursor starts 0
//   and only grows) holds a pointer to a 12-byte point record whose dword +4 is
//   an index into the +0x84 array: index < 0 -> LAST element (n84-1),
//   index >= n84 -> the original zeroes the pointer and faults reading it
//   (Strat_Fault keeps that), else element[index]; that element holds a pointer
//   to the source record; {d0,d4,d8} copied to buf + 12*i. count <= both nCounts
//   also guarantees both arrays are non-NULL here.
// 10 arg4 != 0: n2 = Dedupe(self, buf, count); when n2 != count: *pOutCount = n2;
//    n2 == 0 -> crt_free(*ppOutBuf) (original leaves the freed pointer stored);
//    n2 != 0 -> *ppOutBuf = crt_realloc(buf, n2*12).
// 11 ALWAYS Finalize(self, *ppOutBuf, *pOutCount) (00464ee9 runs on both paths);
// RET 1.
extern "C" uint32_t __attribute__((thiscall)) LedgeBuilder_ExtractMergedPoints_00464d40(
    void *self, void *arg1, const uint8_t **ppOutBuf, uint32_t *pOutCount, uint32_t arg4)
{
    const uint8_t *selfb = (const uint8_t *)self;
    *ppOutBuf = 0;                                       // 00464d4e MOV [EBP],0 (arg2)
    *pOutCount = 0;                                      // 00464d55 MOV [EDI],0 (arg3)
    if (Extractor_ExtractTransformedVertices(self) == 0) // 00464d5b
        return 0;
    void **vt = *(void ***)self;
    if (((uint32_t (__attribute__((thiscall)) *)(void *))vt[4])(self) == 0)          // 00464d6f CALL [EAX+0x10]
        return 0;
    if (((uint32_t (__attribute__((thiscall)) *)(void *, void *))vt[5])(self, arg1) == 0) // 00464d86 [EDX+0x14]
        return 0;
    if (((uint32_t (__attribute__((thiscall)) *)(void *))vt[6])(self) == 0)          // 00464d98 [EDX+0x18]
        return 0;
    if (ColliderPointsPrep_00462f00(self, 0, 0) == 0)   // 00464dac PUSH 0,0
        return 0;
    CDynArray *a84 = *(CDynArray *const *)(selfb + 0x84);      // 00464dbc
    CDynArray *a8c = *(CDynArray *const *)(selfb + 0x8c);      // 00464dcd
    int32_t n84 = (a84 != 0) ? a84->nCount : 0;         // 00464dc2..d9
    int32_t n8c = (a8c != 0) ? a8c->nCount : 0;         // 00464dde..ddc
    uint32_t count;                                     // 00464de0 JGE: min, tie -> +0x8c
    if (n84 >= n8c) count = (uint32_t)n8c;
    else            count = (uint32_t)n84;
    *pOutCount = count;                                 // 00464df6..f8 (JZ -> RET 1)
    if (count == 0)
        return 1;
    uint8_t *buf = (uint8_t *)crt_malloc(count * 12u);  // 00464e00..0f LEA EAX,[EAX+EAX*2]; SHL 2
    *ppOutBuf = buf;
    if (buf == 0)
        return 0;                                       // 00464e12..1a
    for (uint32_t i = 0; i < count; i++) {              // 00464e1d..99 (EBP = count; 00464e89 INC/CMP ESI,EBP JL)
        // count > 0 implies a84 and a8c both non-NULL (the min came from a
        // non-NULL array and n84 >= count, n8c >= count).
        const uint8_t *pe = (const uint8_t *)a8c->pData
                          + (size_t)a8c->nElemSize * i; // 00464e37..43/00464f02 (cursor >= 0: forward, DEC path dead)
        const uint8_t *rec = *(const uint8_t *const *)pe;           // 00464e4b MOV ECX,[EAX]
        int32_t ri = *(const int32_t *)(rec + 4);       // 00464e55 MOV EDX,[ECX+4]
        const uint8_t *sel;
        if (ri < 0)                                     // 00464e5e..66: last element
            sel = (const uint8_t *)a84->pData
                 + (size_t)a84->nElemSize * (uint32_t)(a84->nCount - 1);
        else if (ri >= a84->nCount)                     // 00464e68..6d: XOR ECX -> 00464e7d faults
            Strat_Fault(0x00464e7d);
        else                                            // 00464e71..77
            sel = (const uint8_t *)a84->pData + (size_t)a84->nElemSize * (uint32_t)ri;
        const uint8_t *src = *(const uint8_t *const *)sel;          // 00464e7d MOV ECX,[ECX]
        uint8_t *dst = buf + (size_t)i * 12u;           // 00464e7f/83 [arg2 slot] + cursor
        *(uint32_t *)(dst + 0) = *(const uint32_t *)(src + 0);      // 00464e8b/8d/93/96
        *(uint32_t *)(dst + 4) = *(const uint32_t *)(src + 4);
        *(uint32_t *)(dst + 8) = *(const uint32_t *)(src + 8);
    }
    if (arg4 != 0) {                                    // 00464e9f..a5
        uint32_t n2 = ColliderPointsDedupe_004631b0(self, *ppOutBuf, *pOutCount); // 00464eab..b3
        if (n2 != *pOutCount) {                         // 00464eb8..ba
            *pOutCount = n2;                            // 00464ebe
            if (n2 == 0)
                crt_free((void *)*ppOutBuf);            // 00464ec2..ca (slot keeps the old pointer)
            else
                *ppOutBuf = (uint8_t *)crt_realloc((void *)*ppOutBuf, n2 * 12u); // 00464ecf..e1
        }
    }
    ColliderPointsFinalize_00463470(self, *ppOutBuf, *pOutCount); // 00464ee9..f1 (both paths)
    return 1;                                           // 00464ef6..ff
}

// M142l-3 (session 567): the 0x00461f10 body below is taken OUT of the
// standalone-only guard and hooked (RE_REPLACE_SIG after it), so the proxy
// build patches it and lift_asm drops its block (0x00461b50..0x004620c2).
// The guard is re-opened right after the body for the entries below.
#endif // STRAT_STANDALONE

// fptr_0053c3d0 entry 3. 00461f10..bd (428 B), thiscall(self, float minRecY,
// uint32_t outPair[2], uint32_t arg3), RET 0xc. Asm read IN FULL THIS SESSION
// (asm.py 120 lines + strat_all.asm 126570..126607; the frame is SUB 0x10 +
// 4 pushes, ESP = E-0x20 from the FSTPs on - the entry MOV reads [E+8] BEFORE
// the SUB). Steps:
// 1 outPair[0] = outPair[1] = 0 (arg2, NOT arg1: the entry load is [E+8]).
// 2 ExtractTransformedVertices == 0 -> RET 0.
// 3 Pre-filter (00461f37..98): walk the CDynArray* at self+0x70; for every
//   element (forward, stride nElemSize; element = pointer to a 12-byte record)
//   TEST record[+4 float] >= minRecY (FCOMP [E+4]; C0 gate: skip when < or NaN)
//   -> EDI flag = 1 on any hit, and the top-of-loop test 00461f49 EXITS right
//   there (the FIRST matching record is the one left in the scratch slots).
//   Flag stays 0 (incl. nCount <= 0) -> RET 1.
// 4-6 dynamic virtual slots 4/5(self, minRecY)/6 must return != 0 (this table:
//   0x00464f20 / 0x004653f0 / 0x004656e0).
// 7 count = min(nCount[+0x84], nCount[+0x8c]) again (00461ff4..38, tie -> +0x8c
//   side, NULL array = 0); count == 0 -> RET 1.
// 8 idx = crt_malloc(count * 4) (0046204b).
// 9 Prep_00462f00(self, idx, scratch) where scratch = 4 local dwords at
//   E-0x10..E-4 (the record fields of the FIRST matching element land in
//   E-0xc/-8/-4 at 00461f6f..85); returns 0 -> free(idx), RET 0.
//   (The scratch words E-0xc/-8/-4 are NOT re-zeroed: the original feeds the
//   stale triple from step 3 - kept via named local init + carry, see below.)
// 10 result = Build_00462120(self, outPair, count, idx, scratch[0], arg3)
//    (5 stack args + this, RET 0x14; push order at 0046208f..93).
// 11 free(idx); RET result (EDI save/restore 0046209c/004620a6).
extern "C" uint32_t __attribute__((thiscall)) LedgeBuilder_ExtractFilteredPoints_00461f10(
    void *self, float minRecY, uint32_t *pOutPair, uint32_t arg3)
{
    const uint8_t *selfb = (const uint8_t *)self;
    pOutPair[0] = 0; pOutPair[1] = 0;                   // 00461f1f/21 (arg2 pair)
    if (Extractor_ExtractTransformedVertices(self) == 0) // 00461f24
        return 0;
    CDynArray *a70 = *(CDynArray *const *)(selfb + 0x70);          // 00461f37
    int32_t n70 = (a70 != 0) ? a70->nCount : 0;          // 00461f3e..42
    uint32_t flag = 0;                                   // EDI
    uint32_t scratch[4] = { 0u, 0u, 0u, 0u };            // E-0x10..E-4 (E-0x10 filled by Prep)
    for (int32_t i = 0; i < n70 && flag == 0; i++) {     // 00461f45..98: JLE skip, TOP-OF-LOOP test
                                                        // 00461f49 TEST EDI,EDI / JNZ 00461fad = break
                                                        // on first hit, INC/CMP JL loop tail (A982i)
        // i < n70 always: forward element (004620b2 JL 0x00461f63; reverse
        // path 00461f5f..62 DEAD: i starts 0 and grows, same as 0x00464d40).
        const uint8_t *pe = (const uint8_t *)a70->pData + (size_t)a70->nElemSize * (uint32_t)i;
        const uint8_t *rec = *(const uint8_t *const *)pe;// 00461f6b
        scratch[1] = *(const uint32_t *)(rec + 0);       // 00461f6f [E-0xc]
        scratch[2] = *(const uint32_t *)(rec + 4);       // 00461f76 [E-8]
        scratch[3] = *(const uint32_t *)(rec + 8);       // 00461f85 [E-4]
        if ((double)*(const float *)(rec + 4) >= (double)minRecY)   // 00461f7a..8b FLD rec[+4]; FCOMP [E+4]; TEST AH,1 (skip when < or NaN)
            flag = 1;
    }
    if (flag == 0)
        return 1;                                        // 00461f9a..aa
    void **vt = *(void ***)self;
    if (((uint32_t (__attribute__((thiscall)) *)(void *))vt[4])(self) == 0)         // 00461fb2
        return 0;
    if (((uint32_t (__attribute__((thiscall)) *)(void *, float))vt[5])(self, minRecY) == 0) // 00461fcd PUSH [E+4]
        return 0;
    if (((uint32_t (__attribute__((thiscall)) *)(void *))vt[6])(self) == 0)         // 00461fe3
        return 0;
    CDynArray *a84 = *(CDynArray *const *)(selfb + 0x84);          // 00461ff4
    CDynArray *a8c = *(CDynArray *const *)(selfb + 0x8c);          // 00462005
    int32_t n84 = (a84 != 0) ? a84->nCount : 0;
    int32_t n8c = (a8c != 0) ? a8c->nCount : 0;
    uint32_t count = (n84 >= n8c) ? (uint32_t)n8c : (uint32_t)n84; // 00462016..36 (min, tie -> +0x8c)
    if (count == 0)
        return 1;                                        // 00462038..48
    void *idx = crt_malloc(count * 4u);                  // 0046204b..5b
    if (ColliderPointsPrep_00462f00(self, idx, scratch) == 0) {
        crt_free(idx);                                   // 0046206e..74
        return 0;                                        // 00462077..80
    }
    uint32_t result = ColliderPointsBuild_00462120(self, pOutPair, count, idx,
                                                   scratch[0], arg3);
                                                        // 0046208f..93 PUSH arg3, scratch[0], idx,
                                                        // count, pOutPair -> leftmost = pOutPair (A982i)
    crt_free(idx);                                       // 0046209b..a3
    return result;                                       // 004620a6..af
}
RE_REPLACE_SIG(0x00461f10, LedgeBuilder_ExtractFilteredPoints_00461f10, "src/game/entities.cpp", "8b44240883");

#ifdef STRAT_STANDALONE
// fptr_0053c3d0 entry 4 (the dynamic virtual slot 4 used by the slot-2/3
// methods 0x00464d40 / 0x00461f10 on this table). thiscall(self), returns
// EAX = 0/1, plain RET at both exits. 00464f20..e8 (976 B) read IN FULL THIS
// session (asm.py 300-line dump). Builds the ledge cell grid:
//  A. n60 = [self+0x60]; heap block crt_operator_new(3*n60*28 + 4) (00464f34..43);
//     header dword = 3*n60; entry k at block+4+k*28, ctor 0x00462e90
//     (MeshSliceEdge, globals.h VT_MESHSLICEEDGE_CTOR) for all 3*n60 entries
//     (the trip-1 JL test skips the loop for trip <= 0, entry 0 INCLUDED when
//     trip >= 1); [self+0x94] = block+4; 0 -> RET 0. n60 <= 0 -> RET 1.
//  B. row loop row = 0..n60-1, cell cursor = 0x38 + row*0x54 (E-0x60):
//     row vertex-pair lookup (00464fb8..037): walk the CDynArray* [self+0x64]
//     (blocks {+0 n, +4 pair array, 8 B pair}); the block containing index
//     `row` (consuming counts) -> after sub-object [self+0x5c] virtual slot 4
//     (thiscall (sub, sub), RET 4, desc block at E-0x38 with dwSize 0x14 and
//     E-0x30 NEVER written -> fixed 0) returns 0, read pair[row-local] via
//     desc[+0x10]=0 offset -> packedX/packedY; then sub virtual slot 5
//     (RET 4). Every path falls to the emit block.
//     emit (00465044..): u = lo16(packedX), v = hi16(packedX >> 16),
//     w = lo16(packedY) (written to E-0x5c); v0/v1/v2 = 12-byte float records
//     from CDynArray* [self+0x70] GetElementPtr(u/v/w) (NULL array -> the
//     original faults reading the NULL element, mirrored by the same read);
//     Triangle3D_UnitNormal(v0, v1; a = v2, out = E-0x44 normal) RET 8;
//     ny >= 0.97f ([0x0053c3c0], C0 gate NaN/less skip) -> write cell records:
//       cell(cursor-0x38){+4=u,+8=v}, cell(cursor-0x1c){+4=v,+8=row},
//       cell(w){+4=row,+8=u}   (w is a RAW byte offset into the block)
//     then THREE appends of 28-byte elements to CDynArray* [self+0x7c]:
//       1. CDynArray_InsertAt(arr, &E-0x5c, -1) - the 28-byte window
//          {cells+eA, row, n60, appPtr(stale), packedX, packedY, normal.x};
//       2. grow-append of the window at &E-0x50
//          {cells+eB, packedX, packedY, n.x, n.y, n.z, desc0};
//       3. grow-append of the CELL RECORD at cells + cursor
//          (the third cell, {+0,+4,+8} ctor-initialized).
//     grow-append = 00465155..fe/0x5216..b9 verbatim (realloc +25%-style by
//     nGrowBy, zero tail when bZeroInit, memmove the in-buffer tail right by
//     elemsize, copy elemsize bytes, INC count); realloc/NULL-array failures
//     skip ONLY that append (0x5190 JZ -> 0x5201, 0x524b JZ -> row end).
// RET 1 (004652dc..e8).
// element access reuses the TU's existing CDynArray_GetElementPtr (0x004352b0,
// entities.cpp:975) and DynArr_GetElementPtrInline (entities.cpp:981).
#define Cells_InsertAt \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *arr, const void *elem, int32_t at), 0x00409c40) // RET 4 (mpsetup.cpp:1205)
#define MeshSliceEdge_Ctor \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *cell), 0x00462e90) // plain RET (globals.h VT_MESHSLICEEDGE_CTOR; call site 00464f62 no pops)
#define k_f0p97_53c3c0 RE_GLOBAL(const float, 0x0053c3c0)  // 0.97f (Ghidra read_memory this session)

// grow-append helper for the two manual blocks 00465161..fe and 0046521c..b9
// (identical except the fail labels); src is the RAW dword from E-0x50.
static void CellGridGrowAppend_00464f20(void *selfp, uint32_t srcBits)
{
    CDynArray *arr = *(CDynArray **)((uint8_t *)selfp + 0x7c);   // 00465155/0x5210
    if (arr == 0)
        return;                                     // 0046515b JZ -> next block
    uint32_t idx = (uint32_t)arr->nCount;           // 00465161 [EBP+4]
    if (idx == (uint32_t)arr->nCapacity) {          // 00465167 CMP +0xc
        int32_t oldCap = arr->nCapacity;
        uint32_t newCap = (uint32_t)(oldCap + arr->nGrowBy);      // 0046516f..75
        size_t newBytes = (size_t)newCap * (size_t)arr->nElemSize;// 00465179 IMUL
        uint8_t *nd = (uint8_t *)crt_realloc(arr->pData, newBytes);// 00465184 0x005231c0
        if (nd == 0)
            return;                                 // 00465190 JZ -> next block
        arr->pData = nd;                            // 0046519f
        arr->nCapacity = (int32_t)newCap;           // 004651a2
        if (arr->bZeroInit != 0)                    // 004651a5 JZ skip; STOS tail
            memset(nd + (size_t)oldCap * (size_t)arr->nElemSize, 0,
                   newBytes - (size_t)oldCap * (size_t)arr->nElemSize);
    }
    uint8_t *dst = (uint8_t *)arr->pData + (size_t)idx * (size_t)arr->nElemSize; // 004651c2..cd
    int32_t tail = (int32_t)arr->nCount - (int32_t)idx;           // 004651cf..d2 ([EBP+4] = nCount)
    if (tail > 0)                                   // 004651d6 JLE skip
        memmove(dst + (size_t)arr->nElemSize, dst,
                (size_t)tail * (size_t)arr->nElemSize);           // 004651e1 0x00527ee0
    memcpy(dst, &srcBits, (size_t)arr->nElemSize);  // 004651ec LEA ESI,[ESP+0x20] (&srcBits, NOT srcBits!)
                                                        // 004651f5..fc / 0x52b0..b7
                                                        // MOVSD/MOVSB count = elemsize BYTES
    arr->nCount = (int32_t)(idx + 1u);              // 004651fe / 0x52b9 INC [EBP+4]
}

extern "C" uint32_t __attribute__((thiscall)) LedgeBuilder_BuildCellGrid_00464f20(
    void *selfp)
{
    uint8_t *self = (uint8_t *)selfp;
    struct Frame {                       // entry-relative addresses in comments
        uint32_t cursor;                 // E-0x60: cell cursor, 0x38 + row*0x54
        uint32_t wLo;                    // E-0x5c: nblk while walking; then w; = cells+eA
                                         //        before InsertAt (element-1 window base)
        uint32_t rowI;                   // E-0x58: row counter (INTACT through the row)
        int32_t  n60;                    // E-0x54: saved [self+0x60]
        uint32_t appPtr;                 // E-0x50: append source bits (element-2/3 window base)
        uint32_t packedX;                // E-0x4c: vertex pair dword 0
        uint32_t packedY;                // E-0x48: vertex pair dword 1
        float nx, ny, nz;                // E-0x44/-0x40/-0x3c: Triangle3D out
        uint32_t desc0;                  // E-0x38: VERTEXDESC dwSize (0x14 on the found path)
        uint32_t desc4;                  // E-0x34
        uint32_t descC;                  // E-0x30: NEVER written by the original (slot-4
                                         //        reads it) - fixed 0 per project rule
        uint32_t desc10;                 // E-0x2c
        uint32_t desc14;                 // E-0x28: pair element offset (0 always)
        float v0x, v0y, v0z;             // E-0x24/-0x20/-0x1c
        float v1x, v1y, v1z;             // E-0x18/-0x14/-0x10
        float v2x, v2y, v2z;             // E-0xc/-8/-4
    };
    Frame fr;
    fr.cursor = 0; fr.wLo = 0; fr.rowI = 0; fr.appPtr = 0;
    fr.packedX = 0; fr.packedY = 0; fr.desc0 = 0; fr.desc4 = 0;
    fr.descC = 0; fr.desc10 = 0; fr.desc14 = 0;
    // packedX/Y/desc0 above: the original reads stale/uninitialised frame dwords
    // when the lookup path is skipped or fails - fixed 0 per the rule; first-row
    // only (later rows carry the previous values, mirrored by keeping the fields).

    int32_t n60 = *(const int32_t *)(self + 0x60);  // 00464f28
    fr.n60 = n60;
    uint32_t trip = (uint32_t)n60 * 3u;             // 00464f30 LEA + 00464f34..39 *7*4+4 = trip*28+4
    void *p = crt_operator_new(trip * 28u + 4u);    // 00464f43 (0x00523420 game heap)
    uint8_t *cells = 0;
    if (p != 0) {                                   // 00464f4b..
        *(uint32_t *)p = trip;                      // 00464f4f
        cells = (uint8_t *)p + 4;                   // 00464f51
        if ((int32_t)(trip - 1u) >= 0)              // 00464f59..5b JL skips the ctor loop
            for (uint32_t i = 0; i < trip; i++)     // 00464f60..6b (trip iterations)
                MeshSliceEdge_Ctor(cells + i * 28u);
    }
    *(uint8_t **)(self + 0x94) = cells;             // 00464f77..79
    if (cells == 0)
        return 0;                                   // 00464f7f..88
    if (n60 <= 0)
        return 1;                                   // 00464f91 JLE -> 004652dc

    fr.cursor = 0x38u;                              // 00464f97
    fr.rowI = 0;                                    // 00464f8d
    for (;;) {
        // 00464fa5 (row < 0, dead) / 00464fb2 (row >= n60, dead): both would jump
        // straight to the emit - unreachable; the in-range body follows.
        CDynArray *arr64 = (CDynArray *)*(void *const *)(self + 0x64);  // 00464fb8
        uint32_t nblk = (arr64 != 0) ? (uint32_t)arr64->nCount : 0u;    // [arr+4]
        fr.wLo = nblk;                              // 00464fc2/4c8 [E-0x5c]
        if ((int32_t)nblk > 0) {                    // 00464fcc JLE -> emit
            int32_t vi = (int32_t)fr.rowI;          // ESI
            uint8_t *blk = 0;                       // EBP
            for (uint32_t b = 0; b < nblk; b++) {   // 00464fd2..fee
                uint8_t *e = (uint8_t *)CDynArray_GetElementPtr(arr64, (int32_t)b);
                uint32_t cnt = *(const uint32_t *)(e + 0);
                if (vi < (int32_t)cnt) { blk = e; break; }
                vi -= (int32_t)cnt;                 // 00464fe5
            }
            if (blk != 0) {                         // 00464ff2
                fr.desc0 = 0x14u;                   // 00464ff8..011 (D3DEXECUTEBUFFERDESC; 00465008 PUSH EDX shifts ESP by -4)
                fr.desc4 = 0u; fr.descC = 0u; fr.desc10 = 0u; fr.desc14 = 0u;
                void *sub = *(void *const *)(self + 0x5c);       // 00465015
                void **vtSub = *(void ***)sub;
                if (((uint32_t (__attribute__((stdcall)) *)(void *, void *))vtSub[4])(sub, &fr.desc0)
                        == 0) {                     // 0046501b CALL [ECX+0x10] (COM __stdcall Lock(sub, &desc), RET 8)
                    uint8_t *vp = (uint8_t *)*(uint32_t *)(blk + 4)
                                + (size_t)(uint32_t)vi * 8u + fr.desc14;   // 00465022..2c (desc14 = lpData)
                    fr.packedX = *(const uint32_t *)(vp + 0);    // 0046502f/33 (E-0x4c)
                    fr.packedY = *(const uint32_t *)(vp + 4);    // 00465037 (E-0x48)
                    void **vt2 = *(void ***)sub;    // 0046503b/3f
                    ((uint32_t (__attribute__((stdcall)) *)(void *))vt2[5])(sub);
                                                    // 00465041 CALL [ECX+0x14] (COM __stdcall Unlock(sub), RET 4)
                }
            }
        }
        // ---- emit 00465044..
        uint32_t u = fr.packedX & 0xffffu;          // 00465044/4b (EBP; stale values on
        uint32_t v = (fr.packedX >> 16) & 0xffffu;  // 0046505a/5e unaligned [E-0x4a])   skip paths
        // The three record loads DOUBLE-deref the element slot (00465058
        // MOV EDX,[EAX] / 0x5082 MOV EAX,[EAX] / 0x50ae MOV ECX,[EAX]): the
        // CDynArray at self+0x70 holds POINTERS to 12-byte float records.
        CDynArray *arr70 = (CDynArray *)*(void *const *)(self + 0x70);  // 00465048/0x5071/0x508a
        void *e0 = CDynArray_GetElementPtr(arr70, (int32_t)u);
        const float *pv0 = (const float *)*(void **)(uintptr_t)e0;  // 00465058 faults on
                                                    // NULL like the original
        fr.v0x = pv0[0]; fr.v0y = pv0[1]; fr.v0z = pv0[2];          // 00465064..77
        void *e1 = CDynArray_GetElementPtr(arr70, (int32_t)v);
        const float *pv1 = (const float *)*(void **)(uintptr_t)e1;  // 00465082
        fr.v1x = pv1[0]; fr.v1y = pv1[1]; fr.v1z = pv1[2];          // 00465084..a1
        uint32_t w = fr.packedY & 0xffffu;          // 0046509b/0xa5 -> [E-0x5c]
        fr.wLo = w;
        void *e2 = CDynArray_GetElementPtr(arr70, (int32_t)w);
        const float *pv2 = (const float *)*(void **)(uintptr_t)e2;  // 004650ae
        fr.v2x = pv2[0]; fr.v2y = pv2[1]; fr.v2z = pv2[2];          // 004650b0..ca
        Triangle3D_UnitNormal(&fr.v0x, &fr.v1x, &fr.v2x, &fr.nx);
                                                    // 004650ce..d6: ECX = &E-0x24 (c),
                                                    // EDX = &E-0x18 (b), stack a = &E-0xc,
                                                    // out = &E-0x44; RET 8 (this TU, 0x004652f0)
        if (fr.ny >= k_f0p97_53c3c0) {              // 004650db..ea FLD ny; FCOMP [0x0053c3c0]
                                                    // = 0.97f; TEST AH,1 (C0: < or NaN skip)
            uint32_t eA = fr.cursor - 0x38u;        // 004650fc
            uint32_t eB = fr.cursor - 0x1cu;        // 004650ff
            *(uint32_t *)(cells + eA + 4) = u;      // 00465106/09
            *(uint32_t *)(cells + eA + 8) = v;
            *(uint32_t *)(cells + eB + 4) = v;      // 0046511a/1d
            *(uint32_t *)(cells + eB + 8) = w;      // 00465116 [ESP+0x18] after PUSH -1 = fr.wLo (w)
            *(uint32_t *)(cells + fr.cursor + 4) = w; // 00465120 [ESP+0x14] after PUSH -1 = fr.cursor
            *(uint32_t *)(cells + fr.cursor + 8) = u; // 0046512f
            fr.wLo = (uint32_t)(uintptr_t)(cells + eA);    // 0046513b..41
            Cells_InsertAt(*(void *const *)(self + 0x7c), &fr.wLo, -1);
                                                    // 0046513d..45: elem = 28-byte window
                                                    // E-0x5c..E-0x41 = wLo,rowI,n60,appPtr,
                                                    // packedX,packedY,nx
            fr.appPtr = (uint32_t)(uintptr_t)(cells + eB);       // 0046514a..57 (E-0x50)
            CellGridGrowAppend_00464f20(selfp, fr.appPtr);
            fr.appPtr = (uint32_t)(uintptr_t)(cells + fr.cursor);// 00465201..12 (element 3 =
            CellGridGrowAppend_00464f20(selfp, fr.appPtr);       // cell record at +cursor)
        }
        // 004652bc..d6
        fr.rowI++;
        fr.cursor += 0x54u;
        if ((int32_t)fr.rowI >= fr.n60)
            break;
    }
    return 1;
}
// fptr_0053c3d0 entry 5. thiscall(self, arg1) RET 4: the caller pushes one dword
// (0x00464d40 passes the sub-object [self+0x5c], 0x00461f10 passes the float
// threshold), and 0x004653f0 NEVER reads [E+4] (004653f0..0x0046551b read IN FULL
// THIS session: only [ESP+0x10..0x20], i.e. its own frame, is touched). Always
// returns 1 (00465501..0x0046550d). Marks every pair of slice-edge records in the
// CDynArray at self+0x7c whose endpoint indices match exactly OR whose endpoints
// coincide in XZ (Mesh_DoEdgesShareXZ 0x00465520, same TU, thiscall(self; e1, e2)
// RET 8), setting flag0c = 1 and clearing the three +0x10..0x18 dwords of BOTH
// records of the pair. Frame (SUB 0x14 + 4 pushes, ESP = E-0x24): [E-0x14] = the
// element count read once, [E-0x10] = outer index, [E-0xc/-0x8/-0x4] zero-filled
// at entry and never written again -> the +0x10..0x18 stores are constant 0.
// both bodies read the record through the element slot (00465456 / 00465719
// MOV EDI,[EAX]): the CDynArray at self+0x7c holds POINTERS to the records.
static inline SliceEdgeRecord *LedgeElemRecord(void *slot)
{
    return (SliceEdgeRecord *)*(void **)(uintptr_t)slot;
}

extern "C" uint32_t __attribute__((thiscall)) LedgeBuilder_MarkSharedEdges_004653f0(
    void *selfp, uint32_t arg1)
{
    (void)arg1;                                     // not read by the original
    uint8_t *self = (uint8_t *)selfp;
    CDynArray *arr = *(CDynArray **)(self + 0x7c);  // 004653fb
    int32_t n = (arr != 0) ? arr->nCount : 0;       // 0046541c..427 [E-0x14]
    const uint32_t kZero = 0;                       // 004653fe/08/10: E-0xc, E-0x8,
                                                    // E-0x4 stay 0 for the whole body
    if (n <= 0)
        return 1;                                   // 0046542f JLE -> 00465501
    for (int32_t outer = 0; outer < n; outer++) {   // ESI at 00465435 (reloaded from
                                                    // E-0x10 at 004654e3 after the inner
                                                    // loop clobbered it)
        SliceEdgeRecord *recO = LedgeElemRecord(
            DynArr_GetElementPtrInline(arr, outer));// 0046543e..456 (inlined accessor,
                                                    // then MOV EDI,[EAX] = record ptr)
        for (int32_t inner = 0; inner < n; inner++) {   // EBX; 00465458/0x4654e7..4ee
            if (inner == outer)
                continue;                           // 0046545a JZ -> inner tail
            SliceEdgeRecord *recI = LedgeElemRecord(
                DynArr_GetElementPtrInline(arr, inner));    // 00465462..48a
            if (recI->idxA != recO->idxA || recI->idxB != recO->idxB) {  // 0046548c..49e
                if (Mesh_DoEdgesShareXZ((LedgeBuilderView *)selfp, recI, recO) == 0)
                    continue;                       // 004654a0..4ab TEST EAX; JZ -> tail
            }
            recO->dw10 = kZero;                     // 004654ad..4cd (EAX = EDI+0x10)
            recO->dw14 = kZero;
            recO->dw18 = kZero;
            recO->flag0c = 1u;                      // 004654ba
            uint32_t *recI2 = (uint32_t *)((uint8_t *)recI + 0x10);   // 004654c1 ADD
            recI2[0] = kZero;                       // ESI,0x10 then 004654c4/4ca/4cd
            recI2[1] = kZero;                       // (a FIXED 0x10 byte delta, not a
            recI2[2] = kZero;                       // struct-pointer +1: the record
                                                    // block here is 0x1c bytes)
            recI->flag0c = 1u;                      // 004654d4 MOV [ESI + -0x4],1
        }
    }
    return 1;                                       // 00465504
}

// fptr_0053c3d0 entry 6. thiscall(self), plain RET (004656e0..0x00465853 read IN
// FULL THIS session), always returns 1 (0046584a). For every UNMARKED edge record
// (flag0c == 0, i.e. not shared by 0x004653f0) of the CDynArray at self+0x7c:
//   * two 12-byte copies (Mem_Alloc 0x00523420, PUSH 0xc / ADD ESP,4) of the point
//     records self+0x70[[rec->idxA]] and [[rec->idxB]] (inlined accessor: NULL array
//     or index >= count -> NULL slot -> the original faults reading it, mirrored);
//   * each copy goes through the rebuilt MeshColliderBuilder_FindOrAddUniqueVertex
//     0x004632d0 (thiscall(self, Vec3f *) RET 4, terrain.cpp:3273) -> an index;
//   * equal indices -> free BOTH copies (crt_free 0x00523220) and continue;
//   * otherwise allocate a third 12-byte block as {vtable VT_MESHSLICEEDGE_BASE
//     (0x0053c2b0, globals.h:278), idA, idB} and append its pointer to the
//     CDynArray at self+0x8c with CDynArray_InsertAt 0x00409c40(arr, &slot, -1)
//     (the two copies are NOT freed: ownership passed to 0x004632d0).
#define MeshColliderBuilder_FindOrAddUniqueVertex \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, void *v), 0x004632d0) // RET 4 (PUSH arg, no ADD ESP at 0046576e..776)

extern "C" uint32_t __attribute__((thiscall)) LedgeBuilder_PairSharedEdges_004656e0(
    void *selfp)
{
    uint8_t *self = (uint8_t *)selfp;               // kept in E-0x10 by the original
                                                    // (EBX is reused for the index)
    CDynArray *arr = *(CDynArray **)(self + 0x7c);  // 004656e9
    int32_t n = (arr != 0) ? arr->nCount : 0;       // 004656f8..0x465703 [E-0xc]
    if (n <= 0)
        return 1;                                   // 0046570b JLE -> 00465847
    for (int32_t i = 0; i < n; i++) {               // EDX = index (0 first, then the
                                                    // INC at 0046583a feeds the next call)
        SliceEdgeRecord *rec = LedgeElemRecord(
            CDynArray_GetElementPtr(arr, i));       // 00465711..719
        if (rec->flag0c != 0)
            continue;                               // 0046571b..720 JNZ -> next element
        CDynArray *pts = *(CDynArray **)(self + 0x70);      // 00465734 / 0x46578d
        uint32_t *pa = (uint32_t *)crt_operator_new(12u);   // 00465726..72d
        if (pa != 0) {
            const uint32_t *src = (const uint32_t *)*(void **)(uintptr_t)
                DynArr_GetElementPtrInline(pts, rec->idxA);// 00465737..756
            memcpy(pa, src, 12u);                   // 0046575a..767 (three dword copies;
                                                    // memcpy keeps the bits exact)
        }                                           // else pa = 0 (0046576c)
        int32_t idA = MeshColliderBuilder_FindOrAddUniqueVertex(selfp, pa);
                                                    // 0046576e..771 (PUSH pa; ECX = self)
        uint32_t *pb = (uint32_t *)crt_operator_new(12u);   // 00465776..77f
        if (pb != 0) {
            const uint32_t *src = (const uint32_t *)*(void **)(uintptr_t)
                DynArr_GetElementPtrInline(pts, rec->idxB);// 0046578a..7b3
            memcpy(pb, src, 12u);                   // 004657b7..7c4
        }                                           // else pb = 0 (004657c9)
        int32_t idB = MeshColliderBuilder_FindOrAddUniqueVertex(selfp, pb);
                                                    // 004657cb..0x4657d5
        if (idA == idB) {                           // 004657d7..7d9 JZ -> 00465814
            if (pa != 0)
                crt_free(pa);                       // 00465814..81e
            if (pb != 0)
                crt_free(pb);                       // 00465821..82b
            continue;                               // 0046582e
        }
        uint32_t *node = (uint32_t *)crt_operator_new(12u); // 004657db..7e2
        if (node != 0) {                            // 004657e5..7e7
            *(void **)node = VT_MESHSLICEEDGE_BASE; // 004657e9 MOV [EAX],0x53c2b0
            node[1] = (uint32_t)idA;                // 004657ef
            node[2] = (uint32_t)idB;                // 004657f2
        } else {
            node = 0;                               // 004657f7 XOR EAX
        }
        Cells_InsertAt(*(CDynArray **)(self + 0x8c), &node, -1);
                                                    // 004657fd..0x46580d: PUSH -0x1,
                                                    // EDX = &E-0x4 (the node slot),
                                                    // ECX = [self+0x8c]
    }
    return 1;                                       // 0046584a
}
#endif // STRAT_STANDALONE (128-fix-13b batches A-F)
