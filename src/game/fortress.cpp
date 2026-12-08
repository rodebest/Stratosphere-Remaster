// Stratosphere rebuild - CFortress object & .f01 unit-record helpers (TASKS.md I108,
// reply M094a-c). Target file per the I108 batch; the .f01 serializer itself lives in
// fortfile.cpp (I105/I106). Every address below was read from decomp/strat_all.asm /
// fnctx output THIS session (548).
//
// Functions rebuilt here:
//   - 0x0042c3c0: CFortFileUnitRecord_Deserialize (size 450, RET 0x8)
//       Reads one unit placement record from a .f01 stream (v1.2: 0xd bytes at +0x90;
//       v1.0/1.1: 0x90 legacy bytes at +0x00) and resolves the CComponentDef index
//       from the 8-char code string.
// x87.h convention (I108 s552): float locals round on store, FPU-stack intermediates
// are explicit `long double`; needed by CFortress_ApplyHexImpactImpulse below
// (FST spill + FSQRT at 0x0042f698..f6bc - the plain sqrt() form failed the
// differential self-test by 1 ulp).
#pragma GCC optimize("excess-precision=standard")
#include "../core/re.h"
#include "../core/config.h"
#include "../data/globals.h"
#include "component.h"
#include "containers.h"
#include "fortfile.h"
#include "obb.h"   // Com_Slot + D3DDev_ExecuteFn (0x00431710 execute-buffer calls)
#include "projectile.h"  // ProjArchetype (the +0x144 archetype of CProjectileOrEffect,
                         // I111 chunk 3: the hazard-avoidance scan reads +0x11/+0x14/+0x18)
#include "sky.h"   // CFogTableManager - the fog object at 0x005be600
#include "wireframe3d.h"  // Wireframe3D_AddHorizontalLineSegment/Add3DLineSegment
                          // (I111 chunk 4: the g_574b48-gated debug draws in 0x004387d0)
#include "x87.h"
#include <cstdint>
#include <cstring>
#include <stddef.h>
#include <math.h>   // sqrtl mirroring x87 FSQRT (0x00432870 tail, I109)
#include "model_asset.h" // CModelInstance (HC3)

namespace {

// .f01 format-version floats (FCOMP [0x0053bd20] at 0x0042c3c4 and FCOMP
// [0x0053bd24] at 0x0042c4c5, asm THIS session; 1.2f / 1.1f constants).

// VFS read-notify observer (0x004de290, fastcall ECX=stream EDX=bytes, plain RET -
// same as fortfile.cpp:90; CALL sites 0x0042c3fa / 0x0042c4ac).
#define VFS_NotifyRead RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)
// 0x00528220 strncpy CRT thunk (same name/type as fortfile.cpp:161 / cursor.h:214;
// call sites 0x0042c41d / 0x0042c4dd, caller ADD ESP,0xc at 0x0042c422/0x0042c4e2).
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)

// Stream vtable read: CALL dword ptr [EAX + 0x20] with ECX = stream, stack
// (buf, elemSize, count) - 0x0042c3e6..0x0042c3f1 (PUSH 1; PUSH 0xd; PUSH &rec+0x90)
// and 0x0042c49b..0x0042c4a3 (PUSH 1; PUSH 0x90; PUSH rec). Callee pops (thiscall).
typedef int (__attribute__((thiscall)) *StreamReadFn)(void *stream, void *pBuf, int nElemSize, int nCount);

// Unit-def block: CComponentDef records at 0x00576988 (globals.h:736
// g_unitRecordBlock_576988; component.h:106 "(p-0x00576988)/0x268"; the code string
// is CComponentDef::name8 at entry+0x08 - the scan starts at 0x00576990 = +0x08,
// MOV EDI,0x576990 0x0042c435). The scan walks stride 0x268 while the CODE-POINTER
// stays below 0x005898c0 (ADD EDI,0x268 / CMP EDI,0x5898c0 / JL at 0x0042c46d-7a and
// 0x0042c52b-38, asm THIS session) -> indices 0..86, NOT the
// "126 entries" the prep claimed.
#define g_aUnitDefs ((CComponentDef *)(uintptr_t)0x00576988u)
// The table stride is 0x268 (0x0042c46d/0x0042c52b ADD EDI,0x268; [idx*0x4d*8 +
// 0x576988] at 0x0042c625/9e), NOT sizeof(CComponentDef) (559 as declared in
// component.h). Index it only through this macro (PT2).
#define UNIT_DEF(i) ((CComponentDef *)((uintptr_t)0x00576988u + (uintptr_t)(i) * 0x268u))
#define k_unitDefScanEnd ((uintptr_t)0x005898c0u)

// Unit model table: 0x20-byte entries at 0x005ba2f0 (SHL ESI,0x5 / ADD ESI,0x5ba2f0
// at 0x0042c5bd-c0, asm THIS session). Same entry shape as the 0x005bb558 table the
// projectile spawner uses (digest line 949: fields +0x0c..+0x1c pushed as the five
// LoadModel stack args). All field uses below are the 0x0042c590 body.
struct SUnitModelEntry {
    void *pDirectModel;           // +0x00: resolved when ppModelSlots == NULL (0x0042c610 CMP [ESI])
    const char *pszFilename;      // +0x04: LoadModel ECX (0x0042c5d6); NULL -> FatalErrorBox (0x0042c5db)
    int32_t nSubModelIndex;       // +0x08: EDX of LoadModel; slot index, also FatalErrorBox arg
    void **ppModelSlots;          // +0x0c: slot array (0x0042c5c6); first LoadModel stack arg (PUSH EAX 0x0042c5ed)
    uint32_t uLoadArg10;          // +0x10..+0x1c: LoadModel stack args 2..5 (PUSH chains 0x0042c5dd-ec)
    uint32_t uLoadArg14;
    uint32_t uLoadArg18;
    uint32_t uLoadArg1C;
};
static_assert(sizeof(SUnitModelEntry) == 0x20, "SUnitModelEntry size");
static_assert(offsetof(SUnitModelEntry, pszFilename) == 0x04, "SUnitModelEntry pszFilename");
static_assert(offsetof(SUnitModelEntry, nSubModelIndex) == 0x08, "SUnitModelEntry nSubModelIndex");
static_assert(offsetof(SUnitModelEntry, ppModelSlots) == 0x0C, "SUnitModelEntry ppModelSlots");
#define g_aUnitModelTable ((SUnitModelEntry *)(uintptr_t)0x005ba2f0u)

// .rdata strings referenced by immediates PUSH 0x54229c / PUSH 0x546308
// (0x0042c5f6 / 0x0042c62d, asm THIS session).
#define g_szErrUnableToLoadUnit ((const char *)(uintptr_t)0x0054229cu)   // "Unable to load unit %d\n"
#define g_szLogUnitHasNoModel   ((const char *)(uintptr_t)0x00546308u)   // "Unit %s has no model.\n"

// Unit-model loader: __fastcall(ECX = filename, EDX = slot index, stack: slots + 4
// load args, no caller cleanup at 0x0042c5ee -> RET 0x14). Same convention and
// typedef as d3dapp.cpp:2743-48 and explore.cpp:3855-61.
#define LoadModel RE_FUNC(void (__attribute__((fastcall)) *)(const char *, int32_t, void **, int32_t, int32_t, int32_t, int32_t), 0x004cc540)
// cdecl vararg MessageBox wrapper (same name/type as fortfile callers; call sites
// 0x0042c5fb CALL + 0x0042c600 ADD ESP,8 and 0x0042c632 + 0x0042c637 ADD ESP,8).
#define Stratosphere_FatalErrorBox RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)
// bare-RET no-op log stub (net_sync.cpp:2995 replaces it; CALL 0x00404200 /
// ADD ESP,8 at 0x0042c632/637).
#define NullSub_DebugLogStub RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200)
// operator new (same name/type as fortfile.cpp:57; PUSH 0x6a0 / CALL / ADD ESP,4
// at 0x0042c671-683, caller-cleaned cdecl).
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
// CFortressComponent constructor (digest line 948: ECX = raw memory, 7 stack args,
// no caller cleanup -> thiscall RET 0x1c; call site 0x0042c691-6b7 THIS session
// pushes (fort, fort, &hexPair, facing, def, 0, 0) bottom-up as seen at 0x0043dce0).
// REBUILT since I113 chunk 4: the old RE_FUNC macro is gone; the forward
// declaration sits right after the anonymous namespace closes (below), so all
// call sites (first one at line ~281, outside this namespace) bind direct to
// the body at the file tail; other TUs call 0x0043dce0 through their own
// RE_FUNC macros and land on the hook.

// ---- P094c callee set (0x0042cb20 / 0x0042ce30) ----
// CDynArray factory: __fastcall(ECX, EDX) + 2 pushed args, callee RET 0x8 - same
// name/type already asm-verified in d3dapp.cpp:3852 (call site 0041c1ba-cd:
// "ECX=4, EDX=8, PUSH 2,1"). Here PUSH EBP(0) 0x0042cb39 / PUSH 0x8 0x0042cb41 then
// MOV ECX,4 / MOV EDX,8 / CALL 0x0040f900 at 0x0042cb92 (asm THIS session) -> (4, 8, 8, 0).
#define CDynArray_Create RE_FUNC(CDynArray *(__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t), 0x0040f900)
// array destructor: thiscall(ECX), no stack args (convention checked with the
// CFortress_Destruct body below).
#define CDynArray_Destroy RE_FUNC(void (__attribute__((thiscall)) *)(CDynArray *), 0x0040fbd0)
// effect-array owner teardown (canonical name explore.cpp:4445; thiscall ECX =
// CDynArrayPtrOwner*). REBUILT in this TU since I113 (0x0043cbd0, P099a, body
// at the end of this file) - the forward declaration sits after the namespace
// below so the CFortress_Destruct call binds direct; callers outside
// (explore.cpp:4450) still go through the patched original.
// component-pointer-set init/destroy pair (no repo name yet; init body NOT reversed
// this session - convention from the call site: ECX = fort+0x3d88, PUSH 0x40, no
// caller ADD ESP at 0x0042cbb4-cbe3 -> RET 4).
#define CPtrSet_Init RE_FUNC(void (__attribute__((thiscall)) *)(void *compSet, int32_t nSlots), 0x00443230)
#define CPtrSet_Destroy RE_FUNC(void (__attribute__((thiscall)) *)(void *compSet), 0x004432b0)
// effect/projectile constructor (0x00466430, REBUILT in entities.cpp:1434 - call
// through the original address, the installed hook redirects): thiscall ECX = raw
// 0x22c memory, PUSH &fort+0xe4 then PUSH &fort+0xd4 (so arg order (d4, e4)),
// CALL at 0x0042ccbd-cccd (asm THIS session).
#define Proj_Ctor RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem, void *pListHead_d4, void *pListHead_e4), 0x00466430)
// shadow renderer teardown pair (0x004d1xxx renderqueue family; st_renderqueue.cpp:27-29
// documents their COM side effects: 0x004d1a50 = execute-buffer + material Release,
// 0x004d1b00 = IDirect3DDevice::DeleteMatrix-style). Conventions pinned at the
// CFortress_Destruct call sites (asm THIS session).
#define CFortressShadowRenderer_Destroy RE_FUNC(void (__attribute__((thiscall)) *)(void *pShadow), 0x004d1a50)
#define CFortressShadowRenderer_ReleaseSharedMatrix RE_FUNC(void (__attribute__((thiscall)) *)(void *pShadow, void *pD3DDevice), 0x004d1b00)
// CRT heap (canonical names explore.cpp:4573-77; all caller-popped cdecl).
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)
// SWeaponImpactParams init stub (canonical name component.cpp:74, thiscall ECX,
// bare RET; call site LEA ECX,[EBX+0x4710] / CALL 0x00405950 at 0x0042cbc3-89).
#define SWeaponImpactParams_ClearOffset8 RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405950)
// "No Name" default fortress name (PUSH 0x5464c4 at 0x0042cdbc, asm THIS session;
// the string itself was seen in fnctx output).
#define g_szDefaultFortressName ((const char *)(uintptr_t)0x005464c4u)
// shadow renderer's Direct3D device (MOV EAX,[0x005fd48c] / PUSH EAX /
// CALL 0x004d1b00 at 0x0042ce80-86, asm THIS session).

} // namespace

// 0x0043cbd0 teardown of the managed-effect holder (see the P099a section at
// the end of this file for the body; the CFortress_Destruct call binds direct).
void __attribute__((thiscall)) CFortress_DestroyManagedEffectArray(CDynArrayPtrOwner *this_ptr);

// 0x0043dce0 primary component ctor (I113 chunk 4; body at the file tail,
// RET 0x1c, returns mem - see the macro-comment at line ~99 for the ABI).
void *__attribute__((thiscall)) CompCtor(
    void *mem, CFortress *fort, CFortress *owner, const int32_t *pHexPair,
    int32_t facing, CComponentDef *def, int32_t arg6, const uint32_t *arg7);

// 0x0042c3c0: __thiscall(FortUnitRecord *this_, void *pStream, float fVersion),
// RET 0x8. Caller side verified I105 (ADD ECX,ESI; PUSH EBX; PUSH [EBP+0x4];
// CALL 0x0042c3c0 at 0x0042aef2-af00). Canonical name = fortfile.cpp:101.
uint8_t __attribute__((thiscall)) CFortFileUnitRecord_Deserialize(FortUnitRecord *this_, void *pStream, float fVersion)
{
    StreamReadFn pfnRead = (StreamReadFn)(*(void ***)pStream)[0x20 / 4]; // 0x0042c3dc MOV EAX,[ESI]; [EAX+0x20]
    char szCodeBuf[12];

    // 0x0042c3c4-3e0: FCOMP [0x0053bd20] / TEST AH,0x40 (C3) / JZ: the v1.2 branch is
    // taken on EQ **or unordered** (x87 C3 = EQ-or-NaN), so a NaN fVersion takes it.
    // Plain C `==` did not (M136o batch 1 fix; self-test 0x0042c3c0 mode 6 covers it).
    // g_fFortFileVersion_1_2 is a .rdata constant (3f99999a), so unordered <=> f is NaN.
    if (fVersion == g_fFortFileVersion_1_2 || fVersion != fVersion) {
        // 0x0042c3e6-3f1: read 0xd bytes at +0x90 (facing90..code9c inclusive)
        int nRead = pfnRead(pStream, &this_->facing90, 0xd, 1);
        VFS_NotifyRead(pStream, nRead);              // 0x0042c3fa, EDX = bytes read
        if (nRead == 0) {
            return 0;                                // 0x0042c403 XOR AL,AL
        }
        CRT_strncpy(szCodeBuf, this_->code95, 8);    // 0x0042c41d
        szCodeBuf[8] = '\0';                         // 0x0042c425 MOV byte [ESP+0x18],0
        this_->unitType93 = -1;                      // 0x0042c42a MOV word [EBX+0x93],0xffff
        for (int i = 0; (uintptr_t)&UNIT_DEF(i)->name8 < k_unitDefScanEnd; ++i) {
            if (strcmp(UNIT_DEF(i)->name8, szCodeBuf) == 0) {   // inline strcmp 0x0042c440..69
                this_->unitType93 = (int16_t)i;      // 0x0042c488 MOV word [EBX+0x93],BP
                return 1;                            // 0x0042c48f
            }
        }
        return 1;                                    // 0x0042c47c (no match: index stays -1)
    }

    // 0x0042c49b-4a3: legacy v1.0/v1.1 record: 0x90 bytes at this_ (the digest
    // note docs/ai_analysis_index.md:157 confirms 0x90, refuting "24 bytes").
    int nRead = pfnRead(pStream, this_, 0x90, 1);
    VFS_NotifyRead(pStream, nRead);                  // 0x0042c4ac
    if (nRead == 0) {
        return 0;                                    // 0x0042c4b5
    }
    if (fVersion == g_fFortFileVersion_1_1) {
        CRT_strncpy(szCodeBuf, this_->legacyCode10, 8);  // 0x0042c4dd
        szCodeBuf[8] = '\0';                              // 0x0042c4e5
        this_->legacyUnitType0c = -1;                     // 0x0042c4ea MOV [EBX+0xc],-1
        for (int i = 0; (uintptr_t)&UNIT_DEF(i)->name8 < k_unitDefScanEnd; ++i) {
            if (strcmp(UNIT_DEF(i)->name8, szCodeBuf) == 0) {
                this_->legacyUnitType0c = i;              // 0x0042c53c MOV [EBX+0xc],EBP
                break;
            }
        }
    }
    // 0x0042c53f-0x0042c572: unpack the legacy fields into the v1.2 positions.
    // A v1.0 version skips only the code scan and reaches the same unpack, keeping
    // the [0x0c] index read from the file.
    this_->facing90     = (uint8_t)this_->legacyFacing00;      // 0x0042c550 MOV AL,[EBX]
    this_->hexX91       = (uint8_t)this_->legacyHexX04;        // 0x0042c547
    this_->hexY92       = (uint8_t)this_->legacyHexY08;        // 0x0042c55a
    this_->unitType93   = (int16_t)this_->legacyUnitType0c;    // 0x0042c56b MOV word
    memcpy(&this_->code95[0], &this_->legacyCode10[0], 4);     // 0x0042c564 dword
    memcpy(&this_->code95[4], &this_->legacyCode10[4], 4);     // 0x0042c572 dword
    return 1;                                                  // 0x0042c579 MOV AL,1
}

RE_REPLACE_SIG(0x0042c3c0, CFortFileUnitRecord_Deserialize, "fortress.cpp", "d9442408d8");

// ---- P094b: 0x0042c590 ----

// 0x0042c590: __thiscall(FortUnitRecord *this_, CFortress *pFortress), RET 0x4
// (single caller 0x0042c397 in FortFile_ApplyToFortress, ECX = record element).
// Loads the unit's model when its slot is still empty, then constructs a 0x6a0-byte
// CFortressComponent on the fortress. Body checked against the asm THIS session.
void __attribute__((thiscall)) CFortFileUnitRecord_InstantiateOnFortress(FortUnitRecord *this_, CFortress *pFortress)
{
    int16_t nDefIdx = this_->unitType93;                    // 0x0042c598 MOV AX,[EDI+0x93]
    if (nDefIdx == -1) {                                    // 0x0042c59f CMP AX,0xffff / JZ 0x0042c6bc
        return;
    }
    CComponentDef *pDef = UNIT_DEF(nDefIdx);
    // def +0x48: for unit defs (the 0x00576988 block) this word indexes the unit
    // model table (MOVSX ESI,word [EAX*0x8+0x005769d0] at 0x0042c5b5 = def+0x48,
    // asm THIS session). component.h names that same slot voiceCue48 for UI/menu
    // defs - one offset, two meanings; read it by byte offset here.
    int16_t nModelIdx = *(const int16_t *)((const uint8_t *)pDef + 0x48);
    SUnitModelEntry *pEntry = &g_aUnitModelTable[nModelIdx]; // 0x0042c5bd-c0

    // 0x0042c5c6-5d4: slots array present and the wanted submodel slot still empty?
    if (pEntry->ppModelSlots != NULL &&
        pEntry->ppModelSlots[pEntry->nSubModelIndex] == NULL) {
        if (pEntry->pszFilename == NULL) {                  // 0x0042c5d6-d9 TEST ECX / JZ 0x0042c5f5
            // 0x0042c5f5-fc: PUSH nSubModelIndex; PUSH 0x54229c
            Stratosphere_FatalErrorBox(g_szErrUnableToLoadUnit, pEntry->nSubModelIndex);
        } else {
            // 0x0042c5dd-f2: ECX = filename, EDX = slot index (unmodified from
            // 0x0042c5cd), stack PUSH +0x1c/+0x18/+0x14/+0x10/+0x0c(slots).
            LoadModel(pEntry->pszFilename, pEntry->nSubModelIndex, pEntry->ppModelSlots,
                      pEntry->uLoadArg10, pEntry->uLoadArg14,
                      pEntry->uLoadArg18, pEntry->uLoadArg1C);
        }
    }

    // 0x0042c603-60d: resolved model pointer = slot[submodel] when a slots array
    // exists, else the entry's own +0x00 (JZ keeps ESI at the entry base).
    void **ppModel = (pEntry->ppModelSlots != NULL)
                   ? &pEntry->ppModelSlots[pEntry->nSubModelIndex]
                   : &pEntry->pDirectModel;
    if (*ppModel == NULL) {                                 // 0x0042c610-61a CMP [ESI],0 / JNZ
        NullSub_DebugLogStub(g_szLogUnitHasNoModel, pDef->pszName0); // 0x0042c61c-637 (def+0x00)
        return;                                             // 0x0042c63a-640
    }

    // 0x0042c650-661: place when (def+0x3e & 7) != 0 OR fortress flags(+0x14) bit
    // 0x100000 (TEST byte [def*0x268+0x005769c6],0x7 / TEST dword [ESI+0x14],0x100000).
    if ((pDef->subType3e & 0x07) == 0 && (pFortress->flags & 0x100000u) == 0) {
        return;                                             // 0x0042c661 JZ 0x0042c6bc
    }

    // 0x0042c663-67a: hex pair in two contiguous int locals (MOVSX of the record
    // bytes at +0x91/+0x92), address passed to the ctor (LEA ECX,[ESP+0x18]).
    int32_t hexPair[2];
    hexPair[0] = (int32_t)(int8_t)this_->hexX91;
    hexPair[1] = (int32_t)(int8_t)this_->hexY92;
    void *pMem = Mem_Alloc(0x6a0);                          // 0x0042c671-683
    if (pMem == NULL) {
        return;                                             // 0x0042c688 JZ 0x0042c6bc
    }
    // 0x0042c68a-6b7: ECX = raw memory; PUSH 0,0,def,facing(MOVSX +0x90),&hexX,fort,fort
    // bottom-up; callee cleans (RE_FUNC form above).
    CompCtor(pMem, pFortress, pFortress, hexPair,
             (int32_t)(int8_t)this_->facing90, pDef, 0, 0);
}

RE_REPLACE_SIG(0x0042c590, CFortFileUnitRecord_InstantiateOnFortress, "fortress.cpp", "83ec085356");

// ---- P094c chunk 1: 0x0042cb20 (canonical name CFortress_Construct, explore.cpp:4443;
//      the prep's "CFortress_Ctor" is not used) ----

// 0x0042cb20: __thiscall(CFortress *this_, CFortress **ppActiveListHead, CFortress **ppFreeListHead),
// RET 0x8, returns this (MOV EAX,EBX 0x0042ce1a). Links the fortress into *ppFreeListHead,
// builds the 100-slot managed effect array (0x22c-byte Proj_Ctor objects), and sets the
// default name/team. Single caller 0x004abb0a (world spawn: PUSH free-list
// 0x00574cc0 / active-list 0x00574c80, explore.cpp:4444). Body checked against the asm
// THIS session. s549 correction: arg1 is NOT an "entity type" - +0x08 is the ACTIVE-list
// head slot (deref'd at insert by InitFromSpawn/LoadFromSaveStream 0x0042cf76../0x0042d6bb)
// and +0x0c the FREE-list head slot (deref'd by CFortress_Shutdown 0x0042dad2); the caller
// at explore.cpp:4873 passes &g_FortressActiveList / &g_FortressFreeList (SEntityListHeaderM51).
CFortress *__attribute__((thiscall)) CFortress_Construct(CFortress *this_, CFortress **ppActiveListHead, CFortress **ppFreeListHead)
{
    // 0x0042cb2c-43: remember both list slots + link into the FREE list head
    this_->ppActiveListHead08 = ppActiveListHead;
    this_->ppFreeListHead0c = ppFreeListHead;
    this_->next = *ppFreeListHead;
    *ppFreeListHead = this_;
    this_->ppSelfSlot04 = this_->ppFreeListHead0c;

    // 0x0042cb46-70: clear the eight effect/projectile chain dwords d4..f0
    this_->projList0d4 = NULL;
    memset((uint8_t *)this_ + 0xd8, 0, 0xf4 - 0xd8);

    // 0x0042cb80-8c
    this_->sensorScanMs1d5c = 0;
    this_->nextSensorScanMs1d60 = 0;
    this_->field1d64 = 0;

    // 0x0042cb76-cb97: influence-grid array; args pushed EARLY at 0x0042cb39/cb41
    // (0 / 8) and consumed by the fastcall CALL at 0x0042cb92 -> CDynArray_Create(4,8,8,0)
    this_->influenceGridArray1d80 = CDynArray_Create(4, 8, 8, 0);
    this_->ownsInfluenceElements1d84 = 1;
    // 0x0042cb9d-cbb6: clear the 0x400 shield-pointer slots at +0x1d88 (REP STOSD)
    memset(this_->localizedShields1d88, 0, sizeof(this_->localizedShields1d88));

    // 0x0042cbb8-cbbe: component pointer set at +0x3d88 (init callee NOT reversed -
    // keep as CPtrSet_Init), then the weapon-impact block at +0x4710
    // ECX = LEA [EBX+0x3d88] (0x0042cbb8), stack arg PUSH 0x40 (0x0042cbb4)
    CPtrSet_Init((void *)((uint8_t *)this_ + 0x3d88), 0x40);
    SWeaponImpactParams_ClearOffset8((void *)((uint8_t *)this_ + 0x4710)); // 0x0042cbc3-89

    // 0x0042cbce-cbf5: 14 zeroed dwords at +0x4734 (REP STOSD 10 + four MOVs)
    memset(this_->zeroBlock4734, 0, sizeof(this_->zeroBlock4734));

    // 0x0042cbdf-cbfa: world matrix = identity (REP MOVSD 16 from 0x00558e48 =
    // globals.h g_matIdentity_558e48)
    memcpy(this_->matrix, (const void *)&g_matIdentity_558e48, 16 * sizeof(float));

    // 0x0042cbf8-cc98: build the effect array as CDynArrayPtrOwner{CDynArray{...}};
    // three failure arms leave the pair {NULL, owns=1} (or the whole owner NULL).
    CDynArrayPtrOwner *pOwner = (CDynArrayPtrOwner *)Mem_Alloc(8);   // Mem_Alloc(8) 0x0042cbf8-cbfc
    if (pOwner == NULL) {
        this_->managedEffectArray0d0 = NULL;                          // 0x0042cc9a-9e
    } else {
        CDynArray *pArr = (CDynArray *)CRT_malloc(0x18);              // 0x0042cc0e-10
        if (pArr == NULL) {                                           // 0x0042cc1a-1c
            pOwner->bIsOwner = 1;
            pOwner->pArray = NULL;
            this_->managedEffectArray0d0 = pOwner;                    // 0x0042cc20-29
        } else {
            void *pData = CRT_malloc(0x190);                          // 0x0042cc35-3a
            pArr->pData = pData;                                      // 0x0042cc44 MOV [ESI],EAX
            if (pData == NULL) {                                      // 0x0042cc46
                Mem_Free(pArr);                                       // 0x0042cc48-49
                pOwner->pArray = NULL;
                pOwner->bIsOwner = 1;
                this_->managedEffectArray0d0 = pOwner;                // 0x0042cc53-5c
            } else {
                pArr->nCount = 0;                                     // 0x0042cc68
                pArr->nElemSize = 4;
                pArr->nCapacity = 100;                                // 0x64
                pArr->nGrowBy = 16;                                   // 0x10
                pArr->bZeroInit = 0;                                  // 0x0042cc80
                pOwner->pArray = pArr;
                pOwner->bIsOwner = 1;
                this_->managedEffectArray0d0 = pOwner;                // 0x0042cc83-8e
            }
        }
    }

    // 0x0042ccac-cdac: insert 100 heap effect objects (i = 0..99, CMP ESI,0x64 JL).
    for (int32_t i = 0; i < 100; ++i) {
        void *pRaw = Mem_Alloc(0x22c);                                // 0x0042ccac-ccb6
        void *pEffect = NULL;
        if (pRaw != NULL) {                                           // 0x0042ccb9-bb
            pEffect = Proj_Ctor(pRaw, &this_->projList0d4,
                                (void *)((uint8_t *)this_ + 0xe4));   // 0x0042ccbd-cccd
        }
        // 0x0042ccd6: UNCONDITIONAL store through pEffect - the original faults at
        // 0x1c4 when the 0x22c alloc fails (quirk reproduced, do not guard).
        *(int32_t *)((uint8_t *)pEffect + 0x1c4) = i;

        // 0x0042cce0-cee: the owner pointer is dereferenced with NO NULL guard
        // (MOV EAX,[EBX+0xd0] / MOV EBP,[EAX]) - faithful; pArray NULL skips insert.
        CDynArray *pA = ((CDynArrayPtrOwner *)this_->managedEffectArray0d0)->pArray;
        if (pA == NULL) {                                             // 0x0042ccee-0f84
            continue;
        }
        int32_t idx = i;
        if (idx < 0 || idx > pA->nCount) {                            // 0x0042ccf4-cd02
            idx = pA->nCount;
        }
        if (pA->nCount == pA->nCapacity) {                            // 0x0042cd06-09
            int32_t nOldBytes = pA->nElemSize * pA->nCapacity;        // 0x0042cd0d-15
            int32_t nNewBytes = (pA->nCapacity + pA->nGrowBy) * pA->nElemSize; // 0x0042cd18-1a
            void *pNew = CRT_realloc(pA->pData, (size_t)nNewBytes);   // 0x0042cd22-24 (cdecl)
            if (pNew == NULL) {                                       // 0x0042cd2e-30
                continue;                                             // -> 0x0042cda0
            }
            pA->pData = pNew;                                         // 0x0042cd3f
            pA->nCapacity += pA->nGrowBy;                             // 0x0042cd35-42
            if (pA->bZeroInit != 0) {                                 // 0x0042cd3a-45
                memset((uint8_t *)pNew + nOldBytes, 0, (size_t)(nNewBytes - nOldBytes)); // 0x0042cd47-5b
            }
        }
        uint8_t *pDst = (uint8_t *)pA->pData + idx * pA->nElemSize;   // 0x0042cd5d-6c
        if (pA->nCount - idx > 0) {                                   // 0x0042cd6e-75
            CRT_memmove(pDst + pA->nElemSize, pDst,
                        (size_t)((pA->nCount - idx) * pA->nElemSize)); // 0x0042cd77-85
        }
        memcpy(pDst, &pEffect, (size_t)pA->nElemSize);                // 0x0042cd88-9b
        pA->nCount++;                                                 // 0x0042cd9d
    }

    // 0x0042cdb2-ce13: default name/team/misc; the name is strncpy(0x20) plus the
    // explicit byte NUL at +0x30d (name2ed[0x20]).
    this_->i1f4 = 1;                                                  // 0x0042cdc2
    this_->unk198 = 0;                                                // 0x0042cdcc
    this_->teamColor2ec = 6;                                          // 0x0042cdd2
    CRT_strncpy(this_->name2ed, g_szDefaultFortressName, 0x20);       // 0x0042cdb2-cdd9
    this_->regBlock1b34 = NULL;                                       // 0x0042cde1
    this_->unk7784 = 0;                                               // 0x0042cde7
    this_->shadowRenderer467c = NULL;                                 // 0x0042cded
    this_->pHullLocalVerts = NULL;                                    // 0x0042cdf3 (+0x3d9c)
    this_->pHullWorldVerts = NULL;                                    // 0x0042cdf9 (+0x3da0)
    this_->rockMeshVerts3da4 = NULL;                                  // 0x0042cdff
    this_->rockMeshNormals3db0 = NULL;                                // 0x0042ce05
    this_->rockMeshIndices3dbc = NULL;                                // 0x0042ce0b
    this_->name2ed[0x20] = '\0';                                      // 0x0042ce13 MOV byte [EBX+0x30d],0
    return this_;                                                     // 0x0042ce1a
}

RE_REPLACE_SIG(0x0042cb20, CFortress_Construct, "fortress.cpp", "518b442408");

// ---- P094c chunk 2: 0x0042ce30 ----

// 0x0042ce30: __thiscall(CFortress *this_), no stack arg, plain RET @0x0042cf49
// (caller CFortressPoolOwner_DestroyAllFortresses 0x004ad5ab: MOV ECX,ESI / CALL,
// explore.cpp:3401-04). Frees the managed effect pool, the shadow renderer, the
// component pointer set and the influence-grid sub-arrays, then clears the chain
// and list-link fields. Body checked against the asm THIS session.
void __attribute__((thiscall)) CFortress_Destruct(CFortress *this_)
{
    // 0x0042ce35-6d: effect pool: teardown call, then free {pData}, {CDynArray}, owner.
    CDynArrayPtrOwner *pOwner = (CDynArrayPtrOwner *)this_->managedEffectArray0d0;
    if (pOwner != NULL) {
        CFortress_DestroyManagedEffectArray(pOwner);             // 0x0042ce44, thiscall RET 0
        CDynArray *pArr = pOwner->pArray;                        // 0x0042ce49 MOV EDI,[ESI]
        if (pArr != NULL) {
            if (pArr->pData != NULL) {                           // 0x0042ce4f-53
                Mem_Free(pArr->pData);                           // 0x0042ce55-56
            }
            Mem_Free(pArr);                                     // 0x0042ce5e-5f
        }
        Mem_Free(pOwner);                                       // 0x0042ce67-68
    }
    this_->managedEffectArray0d0 = NULL;                         // 0x0042ce76

    // 0x0042ce70-a5: shadow renderer teardown. CFortressShadowRenderer_ReleaseSharedMatrix gets the object in ECX
    // and the device from [0x005fd48c] (PUSH, RET 4); then the object is RE-READ
    // from +0x467c before CFortressShadowRenderer_Destroy + free (0x0042ce8b).
    if (this_->shadowRenderer467c != NULL) {
        CFortressShadowRenderer_ReleaseSharedMatrix(this_->shadowRenderer467c, g_pD3DDevice_5fd48c); // 0x0042ce80-86
        void *pShadow = this_->shadowRenderer467c;                   // 0x0042ce8b
        if (pShadow != NULL) {                                       // 0x0042ce91-93
            CFortressShadowRenderer_Destroy(pShadow);                                   // 0x0042ce97
            Mem_Free(pShadow);                                       // 0x0042ce9c-9d
        }
        this_->shadowRenderer467c = NULL;                            // 0x0042cea5
    }

    // 0x0042ceab-b1: component pointer set (callee NOT reversed - CPtrSet_Destroy,
    // thiscall ECX = &+0x3d88, no stack args).
    CPtrSet_Destroy((void *)((uint8_t *)this_ + 0x3d88));

    // 0x0042ceb6-ff: influence grid: when the elements are owned, every 4-byte
    // entry of the array data is a {CDynArray* sub} holder; destroy then free it.
    // count/data are taken as 0 when the array pointer is NULL (0x0042cec4-ecf).
    if (this_->ownsInfluenceElements1d84 != 0) {
        CDynArray *pGrid = this_->influenceGridArray1d80;
        int32_t nCount = (pGrid != NULL) ? pGrid->nCount : 0;
        void **ppEntries = (pGrid != NULL) ? (void **)pGrid->pData : NULL;
        for (int32_t i = 0; i < nCount; ++i) {                     // JLE skip at 0x0042cedb
            void *pHolder = ppEntries[i];                          // 0x0042cee1 MOV ESI,[EDI]
            if (pHolder != NULL) {
                CDynArray_Destroy(*(CDynArray **)pHolder);         // 0x0042cee7-e9: ECX=[ESI]
                Mem_Free(pHolder);                                 // 0x0042ceee-ef
            }
        }
    }
    // 0x0042ceff-f05: the grid array itself is destroyed UNCONDITIONALLY.
    CDynArray_Destroy(this_->influenceGridArray1d80);

    // 0x0042cf0a-44: clear the effect chain d4..f0 and the list-link fields.
    memset((uint8_t *)this_ + 0xd4, 0, 0xf4 - 0xd4);
    this_->ppFreeListHead0c = NULL;
    this_->ppActiveListHead08 = NULL;
    this_->ppSelfSlot04 = NULL;
    this_->next = NULL;
}

RE_REPLACE_SIG(0x0042ce30, CFortress_Destruct, "fortress.cpp", "538bd95556");

// ============================================================================
// I108 chunk 2 (s549): M094b prepared by P094d/e/f. All three NOT TESTABLE
// (heap, file I/O, D3D devices, net replication) -> each checked against the
// full asm THIS session. Prep struct copies REJECTED: the repo CFortress
// (component.h) layout+names are used; the prep list model (+0x08 active /
// +0x0c free slots) is CONFIRMED by 0x0042d6bb / 0x0042dad2 and component.h
// was corrected to match.
// ============================================================================

// ---- chunk 2 macro block ----
// g_pUIWindowRoot1 comes from globals.h:839 (CUIWindow *); passed to the tree insert as void*.

// CGameEntity_* already rebuilt in net_sync.cpp (RE_REPLACE): Init 0x00406190
// thiscall(float updateRate, const uint32_t *pSpawnIds) RET 0x8 (net_sync.cpp:3618),
// Term 0x00406370 thiscall RET 0 (net_sync.cpp:3761). Called through the ORIGINAL
// address so the installed replacement runs (I106 convention).
#define CGameEntity_InitNetReplication  RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, float, const uint32_t *), 0x00406190)
#define CGameEntity_TermNetReplication  RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00406370)
// CScriptVM ctor/dtor/reference-clearer already rebuilt in scriptvm.cpp (RE_REPLACE at
// 0x004b0b70/0x004b1020/0x004bac80; scriptvm.h:168: ctor(thiscall, RET 4)).
#define CScriptVM_ctor                  RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem, CFortress *pOwner), 0x004b0b70)
#define CScriptVM_dtor                  RE_FUNC(void (__attribute__((thiscall)) *)(void *pVM), 0x004b1020)
#define CScriptVM_ClearFortressReferences RE_FUNC(void (__attribute__((thiscall)) *)(void *pVM, CFortress *pFort), 0x004bac80)
#define CFortress_RecalculateAggregateStats RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429680) // RE_REPLACE d3dapp.cpp:14408
// REBUILT here (I110 chunk 2): forward decl so the early bodies in this TU call
// the C version directly; hook registers at the definition below (RET 0).
void __attribute__((thiscall)) CFortress_RebuildAllHexNeighborMasks(CFortress *this_);
// CFortress_Rebuild3DMeshAndPerimeter 0x00430c40 REBUILT in I109 chunk 1 (s553), below:
void __attribute__((thiscall)) CFortress_Rebuild3DMeshAndPerimeter(CFortress *this_, int32_t bFlag);
#define CFortress_DeserializeFromSaveRecord   RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, void *pSaveStream), 0x004bf710) // RET 4 (no ADD ESP at 0x0042d784)
#define CFortressShadowRenderer_Construct                    RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem, CFortress *pFort, int32_t bSoftware, void *pD3DDevice), 0x004d19b0) // shadow renderer ctor (bodies unreversed -> FUN_ names kept)
// camera.cpp:167/189: both thiscall with (CFortress*, int32_t) RET 8; already RE_REPLACE'd.
#define CCameraController_SetTargetFortress   RE_FUNC(void (__attribute__((thiscall)) *)(void *pCtrl, CFortress *pFort, int32_t bFlag), 0x004adfe0)
#define CCameraController_OnFortressDestroyed RE_FUNC(void (__attribute__((thiscall)) *)(void *pCtrl, CFortress *pFort, int32_t bFlag), 0x004ae010)
// REBUILT here (I110 chunk 3): forward decl so the early call sites in this TU call
// the C version directly; hook registers at the definition below (thiscall, RET 4).
void __attribute__((thiscall)) CFortress_OnOtherFortressDestroyed(
        CFortress *self, CFortress *pGone);
#define CFortressComponent_Dtor               RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x0043f730) // net_sync.cpp:214 / projectile.cpp:3041
#define CPowerGridManager_Dtor                RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00443340) // RET 0 (no ADD ESP at 0x0042d9e4)
#define Proj_OnFortressDestroyed              RE_FUNC(void (__attribute__((thiscall)) *)(CProjectileOrEffect *, CFortress *), 0x00466670) // RE_REPLACE projectile.cpp:167, RET 4
#define Fortress_DestroyAttachedEffectsByMask RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, uint32_t), 0x0046e0e0) // RE_REPLACE projectile.cpp:4084, RET 4
#define Fortress_ConvertAttachedEffectsToWorldProjectiles RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, uint32_t), 0x0046e2b0) // RE_REPLACE projectile.cpp:4329, RET 4
// stats screen pair, names from st_stats.cpp:705/791 (self-tested M09x); both RET 8
// (no ADD ESP at 0x0042d8bc/0x0042d8d4), byte args (PUSH after MOV DL/CL: upper bits
// undefined in the original, only the byte is consumed - st_stats precedent).
#define CGameStatsScreen_GetActiveSlotOrDefault RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, uint32_t, uint8_t), 0x0051bc00)
#define CGameStatsScreen_RecordFortDestruction  RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint8_t, uint8_t), 0x0051b700)

// 0x0042d690: __thiscall(CFortress *this_, void *pSaveStream), RET 0x4, EAX = 1 at RET
// (MOV EAX,1 0x0042d858). Canonical name CFortress_LoadFromSaveStream (savegame.cpp:2076,
// caller note at 0x004c488c). Body checked against the full asm THIS session.
// CORRECTED vs prep: the three-grid clear loop (0x0042d6d9-0x0042d6fe, EAX walks +0x6784)
// zeroes hexFlags(+0x5784, disp -0x1000), hexHeights6784 (base) and hexGrid(+0x2d88,
// disp -0x39fc) - NOT hexFlags4784 as the prep/digest claimed (+0x4784 stays).
int32_t __attribute__((thiscall)) CFortress_LoadFromSaveStream(CFortress *this_, void *pSaveStream)
{
    // 0x0042d690-9f: InitNetReplication(this_, g_fField_5bde90, NULL)
    CGameEntity_InitNetReplication(this_, g_fField_5bde90, NULL);

    // 0x0042d6a4-0x0042d6b8: unlink from the free list (back-link ppSelfSlot04 written
    // THROUGH: for the head node it IS the head slot, same instruction covers both cases)
    if (this_->ppSelfSlot04 != NULL) {
        *this_->ppSelfSlot04 = this_->next;            // 0x0042d6ab-ad
    }
    if (this_->next != NULL) {
        this_->next->ppSelfSlot04 = this_->ppSelfSlot04; // 0x0042d6b5-b8
    }
    // 0x0042d6bb-cb: insert as head of *ppActiveListHead08; back-link := head slot itself
    this_->next = *this_->ppActiveListHead08;
    *this_->ppActiveListHead08 = this_;
    this_->ppSelfSlot04 = this_->ppActiveListHead08;    // MOV [ESI+4],EDX 0x0042d6c6-cb
    if (this_->next != NULL) {
        // the slot holds PREV NODE or (while head) the head-slot address; typed CFortress**
        this_->next->ppSelfSlot04 = reinterpret_cast<CFortress **>(this_);
    }

    this_->unk198 = 0;                                  // 0x0042d6d3

    // 0x0042d6d9-0x0042d6fe: three 32x32 grids cleared (hexFlags4784, hexHeights6784, hexGrid)
    for (int32_t i = 0; i < 32; ++i) {
        for (int32_t j = 0; j < 32; ++j) {
            this_->hexFlags4784[i][j] = 0;
            this_->hexHeights6784[i][j] = 0.0f;
            this_->hexGrid[i][j] = 0;
        }
    }

    // 0x0042d700-c8: self-pointers + core component reset
    this_->boundaryRadius_c4 = &this_->baseRadius_c0;
    this_->pFieldCc = &this_->fieldC8;
    this_->coreComponent = NULL;                        // MOV [ESI+0xbc],0 0x0042d71d
    this_->hoverFortress = this_;                       // 0x0042d723

    // 0x0042d70c/729-41: script VM (0x1284 B) via operator new(0x00523420) + CScriptVM_ctor
    void *pMemAI = Mem_Alloc(0x1284);
    this_->regBlock1b34 = (pMemAI != NULL) ? CScriptVM_ctor(pMemAI, this_) : NULL;

    // 0x0042d74e-775: default radius block, exact bit patterns (MOV imm32 stores)
    *(uint32_t *)&this_->baseRadius_c0 = 0x41f0f5c3u;
    this_->fieldC8 = 0;                                 // MOV [EBP],0 0x0042d754
    *(uint32_t *)&this_->radius = 0x41f0f5c3u;
    *(uint32_t *)&this_->boundingRadiusSq_1c24 = 0x4562cdbau;
    *(uint32_t *)&this_->f1c20 = 0x42207ae2u;
    *(uint32_t *)&this_->f1c1c = 0x43a07ae2u;

    // 0x0042d77f: deserialize the fortress state (thiscall RET 4)
    CFortress_DeserializeFromSaveRecord(this_, pSaveStream);

    // 0x0042d784-0x0042d7b0: flag filter (second and third ANDs always re-read [ESI+0x14])
    uint32_t uFlags = this_->flags10;
    this_->flags = uFlags;
    if ((uFlags & 0x1u) == 0) {
        this_->flags = uFlags & 0xc5b011ffu;
    }
    if (this_->flags & 0x6u) {
        this_->flags &= 0xc5b073ffu;
    }
    if (this_->flags & 0x1000u) {
        this_->flags &= 0xffb013ffu;
    }

    // 0x0042d7b0-c6: power grid reset + shadow-renderer gate on (flags & 0x100)
    uint32_t uFlags2 = this_->flags;                    // MOV EAX,[ESI+0x14] 0x0042d7b0
    this_->powerGridMgr3d94 = NULL;                     // 0x0042d7ba
    this_->field2e4 = 0;                                // 0x0042d7c0
    if (uFlags2 & 0x100u) {
        void *pMemShadow = Mem_Alloc(0x74);
        this_->shadowRenderer467c = (pMemShadow != NULL)
            ? CFortressShadowRenderer_Construct(pMemShadow, this_, g_IsSoftwareRenderer_5fdc74, g_pD3DDevice_5fd48c)
            : NULL;
    }

    // 0x0042d7f6-0x0042d828: rebuild chain
    CFortress_RecalculateAggregateStats(this_);
    CFortress_RebuildAllHexNeighborMasks(this_);
    this_->fieldB0 = -1;                                // 0x0042d807
    this_->rebuildFlag4674 = 1;                         // 0x0042d813
    if (this_->flags & 0x100u) {
        CFortress_Rebuild3DMeshAndPerimeter(this_, 1);  // 0x0042d804 reloads [ESI+0x14]
    }
    // 0x0042d828 reads [ESI+0x4700] into EAX, 0x0042d82e then stores 0 to +0x4674
    // UNCONDITIONALLY (EBX=0, no branch between the CALL and it - like the Init sibling
    // at 0x0042d5c9): the 1 from 0x0042d813 NEVER survives this function.
    this_->rebuildFlag4674 = 0;                         // 0x0042d82e UNCONDITIONAL
    if (this_->isActive == 0) {                         // CMP EAX,EBX 0x0042d834, JNZ 0x0042d855
        memset(this_->zeroBlock4734, 0, sizeof(this_->zeroBlock4734)); // STOSD 10 + 4 MOVs
    }

    return 1;
}

RE_REPLACE_SIG(0x0042d690, CFortress_LoadFromSaveStream, "fortress.cpp", "a190de5b00");

// 0x0042d870: __thiscall(CFortress *this_), plain RET (menu.cpp:337 canonical name
// CFortress_Shutdown). At RET EAX = this->next at 0x0042dabe (the OLD active-list successor),
// so the walk "f = CFortress_Shutdown(f)" continues (explore.cpp:91, savegame hot reload).
// Body checked against the full asm THIS session. Deviations from the prep FIXED:
//  - RecordFortDestruction args are (byte+0x12d, byte+0x12c) per push order
//    (PUSH ECX[12c] then PUSH EDX[12d], 0x0042d8c0-d4) - matches the prep;
//  - hud18/1c/20 + powerGridMgr loads and their NULL stores INTERLEAVE, and each
//    virtual deleting dtor runs before the slot it came from is cleared (0x0042d99d-0x0042d9e4);
//  - component stores at +0x3dc/0x3e0/0x3e4/0x3ec/+0x3f8(byte) happen UNCONDITIONALLY on the
//    array[0] pointer (faults if count was negative - original quirk kept); the dtor+free only
//    when != 0, and the dtor at 0x0043f730 decrements componentCount (loop re-tests it).
CFortress *__attribute__((thiscall)) CFortress_Shutdown(CFortress *this_)
{
    // 0x0042d877-95: notify the 4 camera controllers (0xfc apart) at [0x005bde7c]+0x00..0x2f4
    for (int32_t off = 0; off < 0x3f0; off += 0xfc) {
        CCameraController_OnFortressDestroyed((void *)((uint8_t *)g_pCameraBase_5bde7c + off), this_, 1);
    }

    // 0x0042d897-0x0042d8d4: stats screen record (global re-loaded before each call)
    if (this_->field1f8 != 0 && g_GameStats_5bc4a8 != NULL) {
        if (CGameStatsScreen_GetActiveSlotOrDefault(g_GameStats_5bc4a8,
                (uint32_t)this_->isActive, (uint8_t)this_->b12c) != 0) {
            CGameStatsScreen_RecordFortDestruction(g_GameStats_5bc4a8,
                (uint8_t)this_->ownerId, (uint8_t)this_->b12c);  // PUSH ECX[12c] then EDX[12d]
                                                                 // -> args (12d, 12c)
        }
    }

    // 0x0042d8d9-0x0042d945: destroy every component (isActive && componentCount != 0 gate;
    // the dtor removes the entry, shrinking the array; array[0] re-read every round)
    if (this_->isActive != 0 && this_->componentCount != 0) {
        do {
            CFortressComponent *c = (this_->componentCount > 0) ? this_->components3d90[0] : NULL;
            c->pad_3f8   = (uint8_t)this_->b12c;        // MOV byte [EDI+0x3f8],CL 0x0042d903
            c->unk3dc    = this_->field1f8;             // 0x0042d90f
            c->unk3e0    = this_->field1f8;             // 0x0042d91b
            c->unk3e4    = 0;                           // 0x0042d921
            c->unk3ec    = 0;                           // 0x0042d927
            if (c != NULL) {
                CFortressComponent_Dtor(c);             // 0x0042d931 (decrements componentCount)
                Mem_Free(c);                            // 0x0042d937
            }
        } while (this_->componentCount != 0);           // 0x0042d93f-45
    }

    // 0x0042d947-5b: tell every OTHER surviving fortress (walk re-reads +0x00 AFTER each
    // call, and includes this_ while it is still in the list - quirk kept)
    for (CFortress *f = g_pEntityListHead_574c80; f != NULL; f = f->next) {
        CFortress_OnOtherFortressDestroyed(f, this_);
    }

    // 0x0042d95f-66: mission script VM loses its references to this fortress
    CScriptVM_ClearFortressReferences(g_MissionScriptVM_5bdeac, this_);

    // 0x0042d96b-81: active projectile list walk (+0x00 next, re-read after each call)
    for (CProjectileOrEffect *p = g_pObjListA_5acc40; p != NULL; p = *(CProjectileOrEffect **)p) {
        Proj_OnFortressDestroyed(p, this_);
    }

    // 0x0042d983-9a: this fortress' script VM
    void *pAI = this_->regBlock1b34;
    if (pAI != NULL) {
        CScriptVM_dtor(pAI);                            // 0x0042d98f
        Mem_Free(pAI);                                  // 0x0042d995
    }

    // 0x0042d99d-0x0042d9d6: scalar deleting dtors (vtable slot 0, PUSH 1 = delete flag)
    // for hud18/hud1c/buildNode20; each slot is cleared only when the NEXT object is loaded,
    // so the dtor above still observes it. Store order kept (dtors may read these fields).
    typedef void (__attribute__((thiscall)) *VirtualDeleteFn)(void *, int32_t);
    void *p18 = this_->hud18;
    this_->regBlock1b34 = NULL;                         // 0x0042d9a0
    if (p18 != NULL) { ((VirtualDeleteFn *)(*(void **)p18))[0](p18, 1); } // 0x0042d9aa-ae MOV EDX,[ECX];CALL [EDX]
    void *p1c = this_->hud1c;
    this_->hud18 = NULL;                                // 0x0042d9b3
    if (p1c != NULL) { ((VirtualDeleteFn *)(*(void **)p1c))[0](p1c, 1); } // 0x0042d9ba-be
    void *p20 = this_->buildNode20;
    this_->hud1c = NULL;                                // 0x0042d9c3
    if (p20 != NULL) { ((VirtualDeleteFn *)(*(void **)p20))[0](p20, 1); } // 0x0042d9ca-ce
    PowerGridManager *pGrid = this_->powerGridMgr3d94;
    this_->buildNode20 = NULL;                          // 0x0042d9d6
    if (pGrid != NULL) {
        CPowerGridManager_Dtor(pGrid);                  // 0x0042d9df (non-virtual)
        Mem_Free(pGrid);                                // 0x0042d9e5
    }

    // 0x0042d9ed-0x0042da5e: hull vertex/edge + rock-mesh buffers: free BEFORE the
    // field is nulled (the clears lag one step behind each load, asm interleave).
    // (0x3da4/3db0/3dbc typed as rockMesh* in component.h this session, I108 s552.)
    void *pV;
    pV = this_->pHullLocalVerts;  this_->powerGridMgr3d94 = NULL;   Mem_Free(pV);
    pV = this_->pHullWorldVerts;  this_->pHullLocalVerts = NULL;    Mem_Free(pV);
    pV = this_->rockMeshVerts3da4;  this_->pHullWorldVerts = NULL;      Mem_Free(pV);
    pV = this_->rockMeshNormals3db0;  this_->rockMeshVerts3da4 = NULL;  Mem_Free(pV);
    pV = this_->rockMeshIndices3dbc;  this_->rockMeshNormals3db0 = NULL; Mem_Free(pV);
    this_->rockMeshIndices3dbc = NULL;                      // 0x0042da5e, unconditional
    if (this_->isActive != 0) {                         // MOV EAX,[ESI+0x4700] 0x0042da53
        Fortress_ConvertAttachedEffectsToWorldProjectiles(this_, 0xff00u); // 0x0042da66-6d
    }
    // 0x0042da72-79: every remaining attached effect dies
    Fortress_DestroyAttachedEffectsByMask(this_, 0x0fffffffu);

    // 0x0042da7e-80: net replication (already rebuilt; original address call)
    CGameEntity_TermNetReplication(this_);

    // 0x0042da85-0x0042dab5: shadow renderer: shared-matrix release, RE-READ, dtor, free
    if (this_->shadowRenderer467c != NULL) {
        CFortressShadowRenderer_ReleaseSharedMatrix(this_->shadowRenderer467c, g_pD3DDevice_5fd48c); // ECX from 0x0042da85
        void *pSh = this_->shadowRenderer467c;                       // re-read 0x0042da9b
        if (pSh != NULL) {
            CFortressShadowRenderer_Destroy(pSh);                                       // dtor 0x0042daa7
            Mem_Free(pSh);                                           // 0x0042daad
        }
    }
    this_->shadowRenderer467c = NULL;                   // 0x0042dab5 (JZ path included)

    // 0x0042dabb-eb: unlink from the active list, push onto *ppFreeListHead0c
    CFortress *retNext = this_->next;                   // MOV EAX,[ESI] 0x0042dabe: the value
                                                        // the plain RET hands back (next fortress)
    if (this_->ppSelfSlot04 != NULL) {
        *this_->ppSelfSlot04 = this_->next;             // 0x0042dac4
    }
    if (this_->next != NULL) {
        this_->next->ppSelfSlot04 = this_->ppSelfSlot04; // 0x0042dacc-cf
    }
    this_->next = *this_->ppFreeListHead0c;             // 0x0042dad2-daee
    *this_->ppFreeListHead0c = this_;
    this_->ppSelfSlot04 = this_->ppFreeListHead0c;      // 0x0042dade
    if (this_->next != NULL) {
        this_->next->ppSelfSlot04 = reinterpret_cast<CFortress **>(this_);
    }
    return retNext;                                     // plain RET hands back EAX
}

RE_REPLACE_SIG(0x0042d870, CFortress_Shutdown, "fortress.cpp", "53565733db");

// ---- InitFromSpawn additions ----
#define g_pBiomeTech_56d680             ((const float *)(uintptr_t)0x0056d680u) // fortfile.cpp:111; 24-B entries
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // component.cpp:70 canonical
#define CGameEntity_GetNetSpawnIds      RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, uint32_t *), 0x00406450) // net_sync.cpp:3802 RET 4
#define CGameEntity_BroadcastSpawn      RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, const void *, const uint32_t *), 0x00406540) // RET 8 (no ADD ESP at 0x0042d66b)
#define Fortress_LoadFortFile           RE_FUNC(char (__attribute__((thiscall)) *)(CFortress *, const void *cfg), 0x0042a610) // RE_REPLACE fortfile.cpp:1553, RET 4
// world.cpp:11337/15552: both already RE_REPLACE'd; called through the original address.
#define CUiTreeNode_InsertFortressNodeSorted RE_FUNC(void (__attribute__((thiscall)) *)(void *root, CFortress *), 0x0047f820)
#define UiTree_PopulateWorldAndBuildTrees    RE_FUNC(void (__cdecl *)(void), 0x00489c60)

// View of the 0x20-byte mission spawn block passed as arg1 (menu.cpp's
// MissionSpawnParams, net_sync.cpp:54; +0x19..0x1b never written - menu.cpp:232).
// Same bytes as fortfile.cpp's FortLoadConfig (0x0042a610 arg2): filename +0x00,
// flags +0x14, name override +0x1c; the +0x04..+0x13 setup fields are split per
// the reads at 0x0042d29c..0x0042d302 (asm s549).
struct SFortressInitParams {
    const char  *filename;      // 0x00
    uint32_t     spawnX04;      // 0x04 -> +0x1ec/0x1fc/0x204
    uint32_t     spawnZ08;      // 0x08 -> +0x1f0/0x200/0x208
    float        heading0c;     // 0x0c -> +0x20c/+0x210 (raw FLD/FST copy)
    uint32_t     ownerTeam10;   // 0x10 -> +0xac(dword)/+0x2a0
    uint32_t     flags14;       // 0x14 -> fort +0x10; bit 0x1000000 = camera/UI spawn 0x0042d5d2
    uint8_t      owner18;       // 0x18 -> +0x12c/+0x12d (byte)
    uint8_t      pad_19[3];
    const char  *nameOverride;  // 0x1c (used by Fortress_LoadFortFile)
};
static_assert(sizeof(SFortressInitParams) == 0x20, "SFortressInitParams size");
static_assert(offsetof(SFortressInitParams, spawnX04) == 0x04 &&
              offsetof(SFortressInitParams, spawnZ08) == 0x08 &&
              offsetof(SFortressInitParams, heading0c) == 0x0c &&
              offsetof(SFortressInitParams, ownerTeam10) == 0x10 &&
              offsetof(SFortressInitParams, flags14) == 0x14 &&
              offsetof(SFortressInitParams, owner18) == 0x18 &&
              offsetof(SFortressInitParams, nameOverride) == 0x1c,
              "SFortressInitParams offsets (s549)");

// 0x0042cf50: __thiscall(CFortress *this_, SFortressInitParams *pParams, float updateRate,
// const uint32_t *pSpawnIds), RET 0xc, returns 1 (MOV EAX,1 0x0042d683). Canonical name
// CFortress_InitFromSpawn (menu.cpp:338, V094 row). Body checked against the full asm THIS
// session; corrections vs the prep: +0x1d7c flags clear, 4-grid clear order hexFlags4784
// (+0x4784)/hexFlags(+0x5784)/hexHeights6784/hexGrid(+0x2d88) (LEA +0x4784, disp +0/
// +0x1000/+0x2000/-0x19fc), +0x2b8/+0x2cc/+0x2d0/+0xac/+0x494/+0x518/+0x13c/+0x150 are
// DWORD stores into byte-sized fields, nextSensorScanMs1d60 = 0x400-(rand & (sensorScanMs1d5c-1)) with
// sensorScanMs1d5c=0x200 (so rand&0x1ff), x87: 1c24 = float(r*r*g54) ONE rounding, 1c1c/1c20:
// f1c20 = float(r-g58) unless (r-g58) < g5c OR NaN (C0: TEST DL=1,AH) then g5c, and
// f1c1c = float(that-80-bit-value * g60); scriptTargetHeading1b84 IS zeroed (0x0042d3de,
// prep missed); g_LocalTeam store is unconditional inside the 0x1000000 branch (0x0042d5f5);
// rebuildFlag4674=0 UNCONDITIONAL at 0x0042d5c9 (unlike Load); the else branch derefs
// [0x005bde80] with NO null guard, and netProxy+8 is written with NO netProxy guard.
int32_t __attribute__((thiscall)) CFortress_InitFromSpawn(CFortress *this_, const SFortressInitParams *pParams,
                                                          float fUpdateRate, const uint32_t *pSpawnIds)
{
    uint32_t netSpawnIds[3];                            // SUB ESP,0xc buffer (0x0042cf6a)

    CGameEntity_InitNetReplication(this_, fUpdateRate, pSpawnIds);  // 0x0042cf50-65
    CGameEntity_GetNetSpawnIds(this_, netSpawnIds);                 // 0x0042cf6a-71

    // 0x0042cf76-0x0042cfaa: free list -> head of *ppActiveListHead08 (same shape as Load)
    if (this_->ppSelfSlot04 != NULL) {
        *this_->ppSelfSlot04 = this_->next;
    }
    if (this_->next != NULL) {
        this_->next->ppSelfSlot04 = this_->ppSelfSlot04;
    }
    this_->next = *this_->ppActiveListHead08;
    *this_->ppActiveListHead08 = this_;
    this_->ppSelfSlot04 = this_->ppActiveListHead08;
    if (this_->next != NULL) {
        this_->next->ppSelfSlot04 = reinterpret_cast<CFortress **>(this_);
    }

    // 0x0042cfaa-0x0042cfdd
    this_->unk198 = 0;
    this_->i1f4 = 0;
    this_->field1f8 = 1;
    this_->hud18 = NULL;
    this_->hud1c = NULL;
    this_->buildNode20 = NULL;
    *(uint32_t *)&this_->f218 = 0x3f800000u;            // 1.0f
    *(uint32_t *)&this_->f21c = 0x3d088889u;
    this_->flags1d7c = 0;

    // 0x0042cfe3-0x0042d00e: all FOUR grids cleared (order per the four MOVs)
    for (int32_t i = 0; i < 32; ++i) {
        for (int32_t j = 0; j < 32; ++j) {
            this_->hexFlags[i][j] = 0;                  // +0x5784
            this_->hexFlags4784[i][j] = 0;              // +0x4784
            this_->hexHeights6784[i][j] = 0.0f;         // +0x6784
            this_->hexGrid[i][j] = 0;                   // +0x2d88
        }
    }

    // 0x0042d010-0x0042d045
    this_->boundaryRadius_c4 = &this_->baseRadius_c0;
    this_->pFieldCc = &this_->fieldC8;
    this_->coreComponent = NULL;
    this_->proj1ac = NULL;
    this_->proj1b0 = NULL;
    this_->guidedCount = 0;
    this_->hoverFortress = this_;
    void *pMemAI = Mem_Alloc(0x1284);
    this_->regBlock1b34 = (pMemAI != NULL) ? CScriptVM_ctor(pMemAI, this_) : NULL;

    // 0x0042d069-0x0042d0b1: radar/target defaults; REP STOSD 9 over +0x16c
    this_->field1d50 = 0x461c4000u;                     // 10000.0f (raw MOV EAX,imm32)
    this_->field1d4c = 0x461c4000u;
    this_->field1d58 = 0x461c4000u;
    this_->field1d54 = 0x461c4000u;
    this_->targetFortCount1d38 = 0;
    this_->targetFortCount1d3c = 0;
    this_->targetObjCount1d40 = 0;
    this_->targetObjCount1d44 = 0;
    this_->field16c = 0;
    this_->field170 = 0;
    this_->i174 = 0;
    for (int32_t i = 0; i < 6; ++i) {
        this_->field178[i] = 0;
    }
    this_->byte498 = 0;                                 // MOV byte [ESI+0x498],BL 0x0042d0ab

    // 0x0042d0b3-0x0042d0ce: 0x200 shift count (>1): 9
    uint32_t uVal = 0x200;
    this_->field1d64 = 0;
    this_->sensorScanMs1d5c = uVal;
    uint32_t uShiftCount = 0;
    do {
        uVal >>= 1;
        ++uShiftCount;
    } while (uVal > 1);                                 // SHR/CMP/JA loop at 0x0042d0c6
    this_->field1d64 = uShiftCount;

    // 0x0042d0d4-0x0042d105
    uint32_t uRand = (uint32_t)Crt_Rand();
    this_->nextSensorScanMs1d60 = 0x400 - (uRand & (this_->sensorScanMs1d5c - 1));
    *(uint32_t *)&this_->attract = 0x3f800000u;         // 1.0f (ECX set 0x0042d0e7)
    this_->propulsionDirty214 = 1;
    this_->scriptVelCmd2a8 = 0;
    this_->turnThrustBits2ac = 0;
    this_->passiveTurnThrustBits2b0 = 0;
    this_->scriptAccelCmd2b4 = 0;
    *(uint32_t *)&this_->byte2b8 = 0x64u;               // DWORD store into the byte2b8 slot
    this_->fwdThrustBits2bc = 0;
    this_->brakeThrustBits2c0 = 0;
    this_->boostThrustBits2c4 = 0;
    this_->passiveFwdThrustBits2c8 = 0;
    this_->angAccel254 = 0.0f;
    this_->extAngAccel258 = 0.0f;
    this_->accelRate25c = 0.0f;
    this_->brakeDecel268 = 0;
    this_->decelRate264 = 0.0f;
    this_->dragFwd280 = 0.0f;                           // store order per asm (0x280/0x284)
    this_->dragSide284 = 0.0f;
    this_->maxFwdSpeed278 = 0.0f;                       // (0x278/0x27c)
    this_->maxBoostSpeed27c = 0.0f;
    *(uint32_t *)&this_->byte2cc = 0;                   // DWORD stores
    *(uint32_t *)&this_->byte2d0 = 0;
    this_->field2dc = 0;
    this_->field2d8 = 0;
    this_->field2d4 = 0;
    this_->flags2e0 = 0;
    this_->field2e4 = 0;
    this_->field2e8 = 0x1e;
    this_->buildActive2a4 = 0;
    this_->tiltPitch224 = 0.0f;
    this_->tiltRoll228 = 0.0f;
    this_->tiltTargetPitch22c = 0.0f;
    this_->tiltTargetRoll230 = 0.0f;
    this_->field234[0] = 0;
    this_->field234[1] = 0;
    this_->f244 = 0.0f;
    this_->velX23c = 0.0f;
    this_->velZ240 = 0.0f;
    this_->f250 = 0.0f;
    this_->field1c14 = 0;
    this_->maxStructureHeight298 = 0;
    this_->posY = g_DefaultWeatherCamY_589a84;          // MOV EAX,[0x00589a84]; [ESI+0x294]
    *(uint32_t *)&this_->f29c = 0x461c4000u;            // 10000.0f

    // 0x0042d20c-0x0042d290: radius block. x87 chains kept with long double ops
    // (one rounding at each FSTP; clamp tests C0 = "less OR NaN").
    *(uint32_t *)&this_->baseRadius_c0 = 0x41f0f5c3u;   // MOV [EBP],imm32 (EBP = &+0xc0)
    this_->fieldC8 = 0;
    *(uint32_t *)&this_->radius = *(uint32_t *)&this_->baseRadius_c0;  // MOV EAX,[EBP]
    float r = this_->radius;
    this_->bounds_3dd0[1] = -r;                         // FCHS; FST +0x3dd4
    this_->bounds_3dd0[0] = -r;                         // FSTP +0x3dd0
    this_->bounds_3dd0[3] = r;                          // FLD r; FST +0x3ddc
    this_->bounds_3dd0[2] = r;                          // FSTP +0x3dd8
    this_->boundingRadiusSq_1c24 =                      // FLD r; FLD ST0; FMUL ST1; FMUL g54
        (float)((long double)r * (long double)r * (long double)g_fFortressRadiusSqMul_53bd54);
    long double adj = (long double)this_->radius - (long double)g_fFortressRadiusSub_53bd58;
    if (!(adj >= (long double)g_fFortressRadiusMin_53bd5c)) {  // FCOM + TEST DL(1),AH (C0)
        adj = (long double)g_fFortressRadiusMin_53bd5c;
    }
    this_->f1c20 = (float)adj;                          // FST [ESI+0x1c20] (0x0042d26c/80)
    this_->f1c1c = (float)(adj * (long double)g_fFortressRadiusMul_53bd60); // FMUL g60, FSTP

    // 0x0042d296-0x0042d308: spawn parameter copy (EBP = pParams)
    this_->rayHitValid138 = 0;
    this_->field1ec = pParams->spawnX04;
    this_->field1f0 = pParams->spawnZ08;
    *(uint32_t *)&this_->posX = pParams->spawnX04;
    *(uint32_t *)&this_->posZ = pParams->spawnZ08;
    *(uint32_t *)&this_->prevPosX204 = pParams->spawnX04;
    *(uint32_t *)&this_->prevPosZ208 = pParams->spawnZ08;
    this_->heading = pParams->heading0c;                // FLD/FST raw copy
    this_->prevHeading210 = pParams->heading0c;
    *(uint32_t *)&this_->byteAC = pParams->ownerTeam10; // DWORD store into byteAC
    this_->team = (int32_t)pParams->ownerTeam10;
    this_->flags10 = pParams->flags14;
    this_->b12c = (int8_t)pParams->owner18;             // BYTE stores
    this_->ownerId = pParams->owner18;
    this_->field130 = 0;

    // 0x0042d30e-0x0042d33b: same flag filter as Load (byte tests at 0x0042d314/22,
    // dword AH test at 0x0042d332; ANDs always target [ESI+0x14])
    uint32_t uF10 = this_->flags10;
    this_->flags = uF10;
    if ((uF10 & 0x1u) == 0) {
        this_->flags = uF10 & 0xc5b011ffu;
    }
    if (this_->flags10 & 0x6u) {
        this_->flags &= 0xc5b073ffu;
    }
    if (this_->flags10 & 0x1000u) {
        this_->flags &= 0xffb013ffu;
    }

    // 0x0042d33e-0x0042d4cf: combat/AI/script/queue defaults (ECX = 1.0f bits, EDX = 1)
    this_->field1c00 = 0;
    this_->scriptRevealMask1c04 = 0;
    this_->controlsLocked1c34 = 0;
    *(uint32_t *)&this_->f1bf8 = 0x3f800000u;
    *(uint32_t *)&this_->f1bfc = 0x3f800000u;
    this_->avoidTerrain1bcc = 0;
    this_->avoidanceActive1bd8 = 0;
    this_->field1bdc[0] = 0;
    this_->field1bdc[1] = 0;
    this_->avoidFortresses1bd0 = 0;
    this_->avoidHazards1bd4 = 0;
    this_->scriptF1b38 = 0.0f;
    this_->scriptF1b3c = 0.0f;
    this_->scriptF1b40 = 0.0f;
    this_->scriptF1b44 = 0.0f;
    this_->scriptF1b48 = 0.0f;
    this_->scriptF1b4c = 0.0f;
    this_->scriptF1b50 = 0.0f;
    this_->scriptF1b54 = 0.0f;
    this_->scriptF1b58 = 0.0f;
    this_->scriptTurnLimit1b5c = 0.0f;
    this_->scriptAccelTime1b68 = 0xa;
    this_->scriptManeuverGate1b74 = 0;
    this_->scriptManeuverMode1b78 = 0;
    this_->scriptManeuverResult1b7c = 0;
    this_->scriptTargetVel1b80 = 0.0f;
    this_->scriptTargetHeading1b84 = 0.0f;              // IS zeroed (prep missed 0x0042d3de)
    this_->scriptDirty1b60 = 0;
    this_->scriptDirty1b64 = 0;
    this_->scriptF1b88 = 0.0f;
    this_->scriptF1b8c = 0.0f;
    this_->scriptF1b90 = 0.0f;
    this_->scriptF1b94 = 0.0f;
    *(uint32_t *)&this_->scriptF1bb4 = 0x40400000u;     // 3.0f
    *(uint32_t *)&this_->scriptF1bb8 = 0x3f800000u;     // 1.0f
    *(uint32_t *)&this_->scriptF1b98 = 0x3f800000u;
    *(uint32_t *)&this_->scriptF1b9c = 0x3e800000u;     // 0.25f
    *(uint32_t *)&this_->scriptF1ba0 = 0x3e800000u;
    *(uint32_t *)&this_->scriptF1ba4 = 0x3e800000u;
    this_->scriptI1ba8 = 0;
    this_->scriptI1bac = 0;
    this_->scriptI1bb0 = 0;
    this_->i1bbc = 0;
    this_->f1bc0 = 0.0f;
    this_->aiTargetType1bc4 = 0;
    this_->i1bc8 = 0;
    this_->i1be4 = 0;
    this_->scriptAiPoint1be8[0] = 0.0f;
    this_->scriptAiPoint1be8[1] = 0.0f;
    this_->scriptAiPoint1be8[2] = 0.0f;
    this_->scriptAiHeading1bf4 = 0;
    this_->powerGridMgr3d94 = NULL;
    this_->i514 = 1;                                    // EDX from 0x0042d0f4
    *(uint32_t *)&this_->byte518 = 0xffffffffu;         // DWORD store
    this_->field51c = 0;
    this_->dmgFortCount520 = 0;
    *(uint32_t *)&this_->byte524 = 0;                   // DWORD store
    this_->queueCount528 = 0;
    this_->buildActive14c = 0;
    this_->lastTileDamage52c = 0;
    *(uint32_t *)&this_->byte13c = 0;                   // DWORD store
    this_->field140 = 0;
    this_->field144 = 0;
    this_->field148 = 0;
    *(uint32_t *)&this_->byte150 = 0;                   // DWORD store

    // 0x0042d4d5-0x0042d4e9: the two 0x20-dword record blocks
    for (int32_t i = 0; i < 32; ++i) {
        this_->field31c[i] = 0;                         // [EAX-0x80]
        this_->field39c[i] = 0;                         // [EAX] (EAX from +0x39c)
    }

    // 0x0042d4eb-0x0042d509
    this_->field41c[1] = 0;
    this_->field41c[0] = 0;
    this_->field41c[2] = 0;
    this_->field41c[3] = 0;
    this_->f42c = 0.0f;
    this_->f430 = 0.0f;

    // 0x0042d50f-0x0042d541: position/yaw history ring primed with the spawn pose
    for (int32_t i = 0; i < 8; ++i) {
        *(uint32_t *)&this_->histPos434[i * 2]     = *(uint32_t *)&this_->posX;
        *(uint32_t *)&this_->histPos434[i * 2 + 1] = *(uint32_t *)&this_->posZ;
        *(uint32_t *)&this_->histYaw474[i]         = *(uint32_t *)&this_->heading;
    }

    // 0x0042d543-0x0042d57d: history ring index + shadow renderer gate on flags bit 0x100
    this_->histRingIdx494 = 0;                         // DWORD ring-index slot (s549)
    if (this_->flags & 0x100u) {
        void *pMemShadow = Mem_Alloc(0x74);
        this_->shadowRenderer467c = (pMemShadow != NULL)
            ? CFortressShadowRenderer_Construct(pMemShadow, this_, g_IsSoftwareRenderer_5fdc74, g_pD3DDevice_5fd48c)
            : NULL;
    }

    // 0x0042d583-0x0042d5c9: stats, .f01 layout, hex masks, rock mesh
    CFortress_RecalculateAggregateStats(this_);
    Fortress_LoadFortFile(this_, pParams);              // PUSH EBP; RET 4
    *(uint32_t *)&this_->f220 = *(uint32_t *)&this_->heading;  // MOV EAX,[ESI+0x20c]
    CFortress_RebuildAllHexNeighborMasks(this_);
    this_->fieldB0 = -1;
    this_->rebuildFlag4674 = 1;
    if (this_->flags & 0x100u) {                        // EAX re-read at 0x0042d5a5
        CFortress_Rebuild3DMeshAndPerimeter(this_, 1);
    }
    this_->rebuildFlag4674 = 0;                         // 0x0042d5c9 UNCONDITIONAL

    // 0x0042d5cf-0x0042d638: camera / UI tree branch on the PARAMS flags
    if (pParams->flags14 & 0x1000000u) {
        CCameraController_SetTargetFortress(g_pCameraController_5bde80, this_, 1);
        g_LocalTeam = this_->team;                      // MOV [0x005b9e70],ECX before JNZ:
                                                        //   stored regardless of game type
        if (g_nGameType_5b9a1c == 1 && g_dword_574b88 == 0) {
            this_->techLevel_1d74 =                     // MOVSX biome id, 24-B table entry
                g_pBiomeTech_56d680[(int32_t)g_wCurrentBiomeId * 6];
        }
        UiTree_PopulateWorldAndBuildTrees();
    } else {
        if (*(const CFortress * volatile *)(uintptr_t)g_pCameraController_5bde80 != NULL) {
            // CMP [ECX],0 with ECX = the camera pointer: faults when it is NULL (quirk kept)
            CUiTreeNode_InsertFortressNodeSorted(g_pUIWindowRoot1, this_);
        }
    }

    // 0x0042d639-0x0042d65b: zero the 14-dword block only while NOT active
    if (this_->isActive == 0) {
        memset(this_->zeroBlock4734, 0, sizeof(this_->zeroBlock4734));
    }

    // 0x0042d65e-0x0042d679: network spawn + "spawned" flag on the net proxy
    CGameEntity_BroadcastSpawn(this_, pParams, netSpawnIds);
    if (g_NetSession_574644 != NULL) {
        *(uint32_t *)((uint8_t *)this_->netProxy + 0x8) = 1;  // NO netProxy guard (quirk)
    }

    return 1;
}

RE_REPLACE_SIG(0x0042cf50, CFortress_InitFromSpawn, "fortress.cpp", "8b44240c83");

// ---- hex add/fortify/set/heal/sell block (I108 chunk 3, P094g/P094h, session 550) ----
// Same .data floats as fortfile.cpp:151-158 / 94-95 and world.cpp:6403-05 (file-local
// names here; fortfile.cpp calls e8/ec "FortMass", 0x005898fc..04 "TileCost").
#define CNetEntityProxy_SendOpcode_1D \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pProxy, const int32_t *pHex, uint32_t nHexType), 0x004022d0) \
    // net_sync.cpp:1386 REBUILT, RET 8 (2 PUSH, no ADD ESP at 0x0042db1e)
#define CNetEntityProxy_SendTileFlag_1F \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pProxy, const int32_t *pHex, int32_t bFlag, int32_t nZero), 0x00402400) \
    // net_sync.cpp:1442 REBUILT, RET 0xc (3 PUSH, no ADD ESP at 0x0042de4c)
// net_sync.cpp:209 canonical name; REBUILT here (I110 chunk 2) - forward decl so
// the early bodies in this TU call the C version directly (RET 4, PUSH EDI; CALL
// 0x0042dbf5/0x0042dcd5, no ADD ESP); hook registers at the definition below.
void __attribute__((thiscall)) CFortress_UpdateHexAndNeighborsTopology(CFortress *this_,
                                                                       const int32_t *pHex);
#define CFortress_UpdateMassAndSpeedMultipliers \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429b00) \
    // d3dapp.cpp:14464 REBUILT, RET 0 (CALL 0x0042dcee, no stack args)
#define Fortress_SpawnAttachedHexEffect \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int32_t nArchIdx, const int32_t *pHex), 0x0046dff0) \
    // projectile.cpp:4034 REBUILT, RET 8 (PUSH 0x5b; PUSH EDI; CALL 0x0042dc1d, no ADD ESP)

// 0x0042daf0: __thiscall(CFortress *this_, const int32_t *pHex, uint32_t nHexType,
// int32_t bSilent), RET 0xc at 0x0042dd0b. Builds a Normal(2)/Fortified(3) rock hex:
// sets hexFlags(+0x5784) existence + full HP, adds cost/mass, updates the neighbor
// topology, recalculates the aggregate stats and marks the rock mesh dirty. Any other
// nHexType skips straight to the tail recalc (MOV EAX,EBX; SUB EAX,2 JZ 0x0042dc27;
// DEC EAX JNZ 0x0042dcec). ASM-CHECKED IN FULL this session; the arg order comes from
// the registers: EBX=[ESP+0x10] (2nd stack arg) is the VALUE compared to 2/3,
// EDI=[ESP+0x14] (1st stack arg) is the coord pointer ([EDI], [EDI+4]) - prep had it
// the same way. Strings: "NORMAL_HEX %d,%d on fort %s index %d\n" at 0x005464cc,
// "FORTIFIED_HEX ..." at 0x005464f4 (fnctx string lines). Corrections vs prep: none
// behavioural; prep's private CFortress/SHexCoord copies replaced by component.h
// (hexFlags/isActive/netProxy/rebuildFlag4674/extra*4ec..4f4/field1c28 float view/
// name2ed) and the new fortIndex24 (pad_024 split, asm above).
void __attribute__((thiscall)) CFortress_AddOrFortifyHex(CFortress *this_, const int32_t *pHex, uint32_t nHexType, int32_t bSilent) {
    // 0x0042dafe..0x0042db19: live fortress in a net session -> proxy opcode 0x1D
    if (this_->isActive != 0 && g_NetSession_574644 != NULL) {
        CNetEntityProxy_SendOpcode_1D(this_->netProxy, pHex, nHexType); // ECX=[ESI+0x4728]
    }

    // 0x0042db1e..0x0042db2e: not active and bSilent == 0 -> do nothing at all
    if (this_->isActive == 0 && bSilent == 0) {
        return;
    }

    if (nHexType == 2) {
        // 0x0042dc27..0x0042dc4c: TEST byte [0x00574b4c],1 then 5-arg cdecl log
        if ((g_bDebugLogFlags_574b4c & 1) != 0) {
            NullSub_DebugLogStub(kStr_5464cc,
                                 pHex[0], pHex[1], this_->name2ed, this_->fortIndex24);
        }
        // 0x0042dc4f..0x0042dc6d: hexFlags[hex[0]][hex[1]] |= 0x10000 (hex exists)
        this_->hexFlags[pHex[0]][pHex[1]] |= 0x10000u;
        // 0x0042dc6f..0x0042dc9b: re-read cell (idx recomputed 0x0042dc6f-7d),
        // cell = (cell & 0xfedf0000) + trunc([0x00589950]) (FLD 0x0042dc77,
        // CALL __ftol 0x005283d0 at 0x0042dc93)
        this_->hexFlags[pHex[0]][pHex[1]] =
            (this_->hexFlags[pHex[0]][pHex[1]] & 0xfedf0000u) +
            (uint32_t)(int32_t)g_fHexMaxHPNormal_589950;
        // 0x0042dc9f..0x0042dccf: cost sums += normal-hex costs (x87 FLD/FADD/FSTP,
        // one float rounding each)
        this_->extraOre4ec     = g_fFortCapNormal0_5898f0 + this_->extraOre4ec;
        this_->extraEnergy4f0  = g_fFortCapNormal1_5898f4 + this_->extraEnergy4f0;
        this_->extraCrystal4f4 = g_fFortCapNormal2_5898f8 + this_->extraCrystal4f4;
        // 0x0042dcd5: recompute this hex's neighbour topology
        CFortress_UpdateHexAndNeighborsTopology(this_, pHex);
        // 0x0042dcda..0x0042dce6: mass += normal-hex mass (float slot at +0x1c28,
        // same view as CFortress_UpdateMassAndSpeedMultipliers' massSlots)
        float *massSlots = (float *)&this_->field1c28;
        massSlots[0] = g_fFortMassNormal_5898e8 + massSlots[0];
    } else if (nHexType == 3) {
        // 0x0042db46..0x0042db6b: fortified log
        if ((g_bDebugLogFlags_574b4c & 1) != 0) {
            NullSub_DebugLogStub(kStr_5464f4,
                                 pHex[0], pHex[1], this_->name2ed, this_->fortIndex24);
        }
        // 0x0042db6e..0x0042db8c: cell |= 0x90000 (exists + fortified)
        this_->hexFlags[pHex[0]][pHex[1]] |= 0x90000u;
        // 0x0042db8e..0x0042dbba: cell = (cell & 0xfe9f0000) + trunc([0x00589954])
        this_->hexFlags[pHex[0]][pHex[1]] =
            (this_->hexFlags[pHex[0]][pHex[1]] & 0xfe9f0000u) +
            (uint32_t)(int32_t)g_fHexMaxHPFortified_589954;
        // 0x0042dbbf..0x0042dbe9: cost sums += fortified-hex costs
        this_->extraOre4ec     = g_fHexCostFortified0_5898fc + this_->extraOre4ec;
        this_->extraEnergy4f0  = g_fHexCostFortified1_589900 + this_->extraEnergy4f0;
        this_->extraCrystal4f4 = g_fHexCostFortified2_589904 + this_->extraCrystal4f4;
        // 0x0042dbb9 PUSH EDI + 0x0042dbf5 CALL: topology (coord pushed BEFORE the
        // cost FLD/FADD/FSTP block - kept as an ordinary call, no value flows)
        CFortress_UpdateHexAndNeighborsTopology(this_, pHex);
        // 0x0042dbfa..0x0042dc0c: mass += fortified-hex mass (FSTP sits between the
        // 0x0042dc06 MOV EAX,[ESP+0x1c] and its JNZ - no dependency)
        float *massSlots = (float *)&this_->field1c28;
        massSlots[0] = g_fFortMassFortified_5898ec + massSlots[0];
        // 0x0042dc12..0x0042dc22: bSilent == 0 -> spawn the arch-0x5b hex effect
        if (bSilent == 0) {
            Fortress_SpawnAttachedHexEffect(this_, 0x5b, pHex);
        }
    }

    // 0x0042dcec..0x0042dd07: aggregate recalc (ALSO for nHexType not in {2,3}),
    // then rock-mesh dirty only for a live fortress
    CFortress_UpdateMassAndSpeedMultipliers(this_);
    if (this_->isActive != 0) {
        this_->rebuildFlag4674 = 1;
    }
}
RE_REPLACE_SIG(0x0042daf0, CFortress_AddOrFortifyHex, "fortress.cpp", "53558b5c24");

// 0x0042dd10: __thiscall(CFortress *this_, const int32_t *pHex, uint32_t nHexType),
// RET 0x8 at 0x0042ddcd. Sets a hex to Normal(2)/Fortified(3) state directly: no net
// send, no log, no cost/mass sums, no 0x00429b00 recalc (callers 0x00436987/
// 0x00436ef9/0x00437179 in the 0x004367xx hex-replay family). nHexType not in {2,3}
// returns immediately (0x0042dd1b JZ / 0x0042dd20 JNZ 0x0042ddc9). ASM-CHECKED IN
// FULL this session: EAX=[ESP+0x8] is the VALUE (2/3 test), EDI=[ESP+0x14] the coord
// pointer - prep's (pHex, nHexType) order confirmed. RE_NOTES.md:20064 canonical name.
void __attribute__((thiscall)) CFortress_SetHexStateSilent(CFortress *this_, const int32_t *pHex, uint32_t nHexType) {
    uint32_t *pCell;
    uint32_t uMasked;
    int32_t nHp;

    if (nHexType == 2) {
        this_->hexFlags[pHex[0]][pHex[1]] |= 0x10000u;      // 0x0042dd7e-92
        pCell = &this_->hexFlags[pHex[0]][pHex[1]];         // idx recompute 0x0042dd94-9c
        uMasked = *pCell & 0xfedf0000u;                     // AND 0x0042ddb2
        nHp = x87_ftol((long double)g_fHexMaxHPNormal_589950);            // FLD 0x0042dd9e, __ftol 0x0042ddb8
    } else if (nHexType == 3) {
        this_->hexFlags[pHex[0]][pHex[1]] |= 0x90000u;      // 0x0042dd34-48
        pCell = &this_->hexFlags[pHex[0]][pHex[1]];         // idx recompute 0x0042dd4a-52
        uMasked = *pCell & 0xfe9f0000u;                     // AND 0x0042dd68
        nHp = (int32_t)g_fHexMaxHPFortified_589954;         // FLD 0x0042dd54
    } else {
        return;                                             // 0x0042dd20 JNZ 0x0042ddc9
    }

    // 0x0042ddb8..0x0042ddc4: ADD EBP,EAX; MOV [EBX],EBP, then (PUSH EDI; ECX=ESI)
    // CALL 0x00435660 - store lands BEFORE the topology call
    *pCell = uMasked + (uint32_t)nHp;
    CFortress_UpdateHexAndNeighborsTopology(this_, pHex);
}
RE_REPLACE_SIG(0x0042dd10, CFortress_SetHexStateSilent, "fortress.cpp", "8b44240853");

// 0x0042ddd0: __thiscall(CFortress *this_, const int32_t *pHex, int32_t bUpgrade),
// RET 0x8 at 0x0042dea6/0x0042df60/0x0042df7d. Clears crater flag 0x100000 (net
// opcode 0x1F (coord,1,0) when a session exists, effect 0x5b when the hex is already
// fortified, +0x4674=1 UNCONDITIONAL inside that block - via MOV EBX,1 at 0x0042ddd7),
// then restores full HP: fortified max when bit 0x80000 is set (0x0042de84..a6, and
// return), else with bUpgrade != 0 upgrades the hex (HP=fortified, |= 0x80000,
// mass/cost sums += fortified-minus-normal pairs, CALL 0x00429b00, ALWAYS spawn the
// 0x5b effect, return 0x0042df60), else normal-HP restore (0x0042df63..7d).
// ASM-CHECKED IN FULL this session: EDI=[ESP+0x14] coord (arg1), EAX=[ESP+0x18]
// upgrade flag (arg2); pairs are FLD/FSUB dword mem then FADD [+0x1c28 etc] - ONE
// 80-bit intermediate, one rounding (x87 expression below matches instruction for
// instruction). RE_NOTES.md:20068 canonical name. prep deviations: none behavioural.
void __attribute__((thiscall)) CFortress_HealHex(CFortress *this_, const int32_t *pHex, int32_t bUpgrade) {
    // 0x0042dde4..0x0042de04: TEST BL(1),AL = byte [0x00574b4c] & 1 -> HEAL_HEX log
    if ((g_bDebugLogFlags_574b4c & 1) != 0) {
        NullSub_DebugLogStub(kStr_546520,
                             pHex[0], pHex[1], this_->name2ed, this_->fortIndex24);
    }

    // 0x0042de07..0x0042de6c: crater bit 0x100000 clear
    uint32_t uVal1 = this_->hexFlags[pHex[0]][pHex[1]];
    if ((uVal1 & 0x100000u) != 0) {
        this_->hexFlags[pHex[0]][pHex[1]] = uVal1 & 0xffefffffu;   // AND 0x0042de26, store 0x0042de2b
        if (g_NetSession_574644 != NULL) {                          // 0x0042de2d-34
            CNetEntityProxy_SendTileFlag_1F(this_->netProxy, pHex, 1, 0); // 0x0042de36-40
        }
        // 0x0042de45-5a: RE-READ cell, TEST 0x80000 -> effect 0x5b
        if ((this_->hexFlags[pHex[0]][pHex[1]] & 0x80000u) != 0) {
            Fortress_SpawnAttachedHexEffect(this_, 0x5b, pHex);
        }
        this_->rebuildFlag4674 = 1;                                 // 0x0042de66 MOV [ESI+0x4674],EBX(=1)
    }

    // 0x0042de6c..0x0042de84: re-read cell once; used by BOTH branches below
    uint32_t uVal2 = this_->hexFlags[pHex[0]][pHex[1]];
    if ((uVal2 & 0x80000u) != 0) {
        // already fortified: cell = (cell & 0xffff0000) + trunc([0x00589954]) (0x0042de8c-9f)
        this_->hexFlags[pHex[0]][pHex[1]] =
            (uVal2 & 0xffff0000u) + (uint32_t)(int32_t)g_fHexMaxHPFortified_589954;
        return;                                                     // 0x0042dea6
    }

    if (bUpgrade != 0) {
        // 0x0042deb5..0x0042dec8: HP -> fortified max (same masked add)
        this_->hexFlags[pHex[0]][pHex[1]] =
            (uVal2 & 0xffff0000u) + (uint32_t)(int32_t)g_fHexMaxHPFortified_589954;
        // 0x0042decb..0x0042deeb: re-read cell |= 0x80000
        this_->hexFlags[pHex[0]][pHex[1]] |= 0x80000u;
        // 0x0042deed..0x0042df47: mass/cost += (fortified - normal) pairs, x87:
        // FLD fC FSUB f0 FADD mem FSTP - keep the one 80-bit difference
        float *massSlots = (float *)&this_->field1c28;
        massSlots[0] = (g_fFortMassFortified_5898ec - g_fFortMassNormal_5898e8) + massSlots[0];
        this_->extraOre4ec     = (g_fHexCostFortified0_5898fc - g_fFortCapNormal0_5898f0) + this_->extraOre4ec;
        this_->extraEnergy4f0  = (g_fHexCostFortified1_589900 - g_fFortCapNormal1_5898f4) + this_->extraEnergy4f0;
        this_->extraCrystal4f4 = (g_fHexCostFortified2_589904 - g_fFortCapNormal2_5898f8) + this_->extraCrystal4f4;
        CFortress_UpdateMassAndSpeedMultipliers(this_);             // 0x0042df4d
        Fortress_SpawnAttachedHexEffect(this_, 0x5b, pHex);         // 0x0042df52-57, unconditional
        return;                                                     // 0x0042df60
    }

    // 0x0042df63..0x0042df7d: normal-HP restore
    this_->hexFlags[pHex[0]][pHex[1]] =
        (uVal2 & 0xffff0000u) + (uint32_t)(int32_t)g_fHexMaxHPNormal_589950;
}
RE_REPLACE_SIG(0x0042ddd0, CFortress_HealHex, "fortress.cpp", "a04c4b5700");

// P094h additions (same session): constants read via Ghidra read_memory at
// 0x0053bd28 len 80 THIS session: 28=3.1415927f, 34=0.5f, 54=4.0f (already named
// g_fFortressRadiusSqMul_53bd54 above), 68=6.0f, 6c=3.0f, 70=9.0f.
typedef uint32_t (__attribute__((stdcall)) *FortTimeGetTimeFn)(void);   // same shape as cursor.h TimeGetTimeFn
#define imp_timeGetTime_6007b0          timeGetTime
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
#define FastMath_Cos                    RE_FUNC(float (__attribute__((stdcall)) *)(float), 0x004ada30) \
    // REBUILT explore.cpp:3595, RET 4; returns an EXACT float table entry (camera.cpp:1301)
#define SoundSetChannelPos \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pSoundMgr, int32_t nCueId, float x, float y, float z, int32_t bNoNet), 0x005223c0) \
    // REBUILT msound (explore.cpp:1225 comment), RET 0x14 (5 stack args, no ADD ESP at 0x0042e0de)
#define Fortress_DestroyAttachedHexEffectsByMask \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, uint32_t uArchMask, const int32_t *pHex), 0x0046e1b0) \
    // projectile.cpp:4229 REBUILT, RET 8 (PUSH 0xff; PUSH EBX; CALL 0x0042e2fa, no ADD ESP)

// View of the resource pool the editor branch credits: the 0x005b78d0 object
// (CFortYardScreen, globals.h g_pGameModeState_5b78d0; no struct exists in the repo)
// at +0x164 - MOV EDI,[0x005b78d0]/ADD [EDI+0x164] chain 0x0042e20a-26c (s550).
struct SFortYardPool {
    uint8_t pad_000[0x16];
    uint8_t bInGameMode16;           // 0x016: I112 s115 CFortress_CanAffordResourceCost
                                     //   0x0043aec0 gate: != 0 = in-game (skip the custom
                                     //   budget path); == 0 tests the yard pool below
    uint8_t pad_017[0x164 - 0x17];
    int32_t resourcePool164;
};
static_assert(offsetof(SFortYardPool, bInGameMode16) == 0x16, "yard pool game mode");
static_assert(offsetof(SFortYardPool, resourcePool164) == 0x164, "yard pool 164");

// 0x0042df80: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nParam2,
// int32_t nParam3), RET 0xc at 0x0042e1d4/0x0042e33a (locals via SUB ESP,0xc +
// ADD ESP,0xc; args via RET 0xc). Two paths (ASM-CHECKED IN FULL this session):
//  (A) live fortress AND hexGrid(+0x2d88) cell non-NULL -> that component is
//      marked for destruction/sale (0x0042dfc4..0x0042e1d1).
//  (B) otherwise the hex must be fortified (TEST 0x80000 0x0042e1df) or the fn
//      returns; it strips the fortification (0x0042e1f0..0x0042e32e).
// Center hex (0x10,0x10) is never touched (0x0042df8a-97). Corrections vs prep
// (P094h) found in the asm:
//  - editor pool refund (0x0042e204..26c): THREE FLDs (589904/589900/5898fc) all
//    get consumed - __ftol (0x005283d0) POPS one ST per call (FISTP qword at
//    0x005283e9, verified by disassembly THIS session): FMUL 4.0 (0x0042e229) +
//    ftol (0x0042e22f) = trunc(cost0*4); ftol again (0x0042e248) = trunc(cost1);
//    FMUL 9.0 (0x0042e253, between ftol#2/#3 -> acts on cost2) + ftol (0x0042e267)
//    = trunc(cost2*9). The s550 "same ST0 twice / dead operands" reading assumed
//    ftol does not pop and is REVERSED in the session-551 build (see the code
//    comment below; the same pattern in 0x0042e340 read fresh this session).
//  - floatstone refund (0x0042e274-29a): FXCH/FADD interleave traced ->
//    1d68 += fc, 1d70 += cost1, 1d6c += cost2 (prep's mapping via fRefundResource
//    names was the same; kept).
//  - cost totals (0x0042e2ba-2ea) ADD the fortified costs while mass SUBtracts
//    (FSUB 0x0042e2a6): the preserved FADD sign bug (ai_analysis_index.md:162).
//  - 0x0042e11e CMP BL,BL / JZ 0x0042e14e is ALWAYS taken -> the block 0x0042e122
//    ..0x0042e14c (store +0x12c and clock-stamp +0x130) is dead (Ghidra "Removing
//    unreachable block" this session); only the 0x0042e14e timeout check is live:
//    it does NOT re-stamp +0x130.
//  - the second cos argument is heading + pi*0.5 (FADDP 0x0042e020, FSTP 0x0042e033),
//    prep used heading - pi*0.5: numerically identical table result (cos even,
//    exact sign-flip argument), expression below pins the asm form.
//  - prep's SComponentOwnerSub/SComponentModelInfo/CFortressComponent/CFortress
//    copies REJECTED: +0x3f0 = CFortressComponent.fortress, +0x170 = CFortress.
//    field170, def+0xc = CComponentDef.fSize0c (component.h:1118, same 6.0/3.0 cue
//    rule as session 157), +0x3f8 = comp pad_3f8 (attacker slot), +0x3fc =
//    lastHitTime3fc (new pad split), +0x54c = comp->def.
void __attribute__((thiscall)) CFortress_SellOrStripHexOrUnit(CFortress *this_, const int32_t *pHex, int32_t nParam2, int32_t nParam3) {
    int32_t x = pHex[0];
    if (x == 0x10 && pHex[1] == 0x10) {
        return;                                            // 0x0042df8a-97: core hex
    }

    int32_t bRuntime = this_->isActive;                    // 0x0042df9d ECX (stays live in BOTH paths)
    if (bRuntime != 0) {
        // 0x0042dfab-dfbe: hexGrid cell = component pointer (cast; cell == 0 -> strip path)
        CFortressComponent *pComp = (CFortressComponent *)(uintptr_t)this_->hexGrid[x][pHex[1]];
        if (pComp != NULL) {
            // (A) component path. World position (0x0042dfc4..0x0042e066): x87 chains
            // with ONE FSTP per cos argument; FastMath_Cos returns exact float table
            // values, so (long double) promotion of its result is bit-faithful.
            long double piHalf = (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34;
            // X (0x0042dfe5 FSTP arg, FSTP result slot -> float; cosH kept 80-bit):
            float sin1 = FastMath_Cos((float)((long double)this_->heading - piHalf));
            long double cosH1 = (long double)FastMath_Cos(this_->heading);   // 0x0042e003 FMUL [EDI] = localPos.x
            float worldX = (float)((long double)sin1 * (long double)pComp->localPos.z   // 0x0042e00d FMUL [EDI+8]
                                   + cosH1 * (long double)pComp->localPos.x
                                   + (long double)this_->posX);
            // Z (0x0042e02c FSUBP: arg = heading - pi/2; result stored FLOAT, cosH 80-bit
            // again at e046): Z = cosH*compZ + posZ - cosArg*compX (0x0042e062 FSUBP)
            float cosArgZ = FastMath_Cos((float)((long double)this_->heading - piHalf));
            long double cosH2 = (long double)FastMath_Cos(this_->heading);
            float worldZ = (float)(cosH2 * (long double)pComp->localPos.z
                                   + (long double)this_->posZ
                                   - (long double)cosArgZ * (long double)pComp->localPos.x);

            // 0x0042e064-0x0042e0d9: nParam2 != 0 -> destruction cue at the component
            // pos (y slot = posY dword 0x0042dfda; Ghidra C pins the arg order
            // (cue, X, posY, Z, 0))
            if (nParam2 != 0) {
                int32_t nCueId;
                if (pComp->def->fSize0c > g_fCueSizeHi_53bd68) {
                    nCueId = 0;                            // FCOMP/TEST AH,0x41/JNZ 0x0042e075-80
                } else if (pComp->def->fSize0c > g_fCueSizeLo_53bd6c) {
                    nCueId = 1;                            // 0x0042e0a0-0c8
                } else {
                    nCueId = 2;                            // 0x0042e0c8 (NaN also lands here)
                }
                SoundSetChannelPos(g_SoundMgr_5b78c8, nCueId, worldX, this_->posY, worldZ, 0);
            }

            // 0x0042e0de-0x0042e112: component attacker-slot timeout (unsigned cmp)
            uint8_t defCompSlot = pComp->ownerPlayer;      // MOV BL,[EDI+0x3f9] 0x0042e0e3
            uint32_t uNow1;
            if (g_ClockPauseCount_5bd960 != 0) {
                uNow1 = g_ClockPausedAt_5bd964;            // 0x0042e0f3
            } else {
                uNow1 = imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968;   // CALL [0x006007b0] + SUB
            }
            if (pComp->lastHitTime3fc + 0x7530u < uNow1) {
                pComp->pad_3f8 = defCompSlot;              // 0x0042e112 MOV [EDI+0x3f8],BL
            }

            // 0x0042e118..: MOV BL,[ESI+0x12d]; CMP BL,BL; JZ ALWAYS taken -> the
            // 0x0042e122-14c store/stamp block is DEAD; the live tail (0x0042e14e)
            // only does the timeout check (no +0x130 re-stamp):
            uint8_t defFortSlot = this_->ownerId;          // 0x0042e118
            uint32_t uNow2;
            if (g_ClockPauseCount_5bd960 != 0) {
                uNow2 = g_ClockPausedAt_5bd964;            // 0x0042e157
            } else {
                uNow2 = imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968;   // 0x0042e15e-160
            }
            if (this_->field130 + 0x7530u < uNow2) {
                this_->b12c = defFortSlot;                 // 0x0042e176 MOV [ESI+0x12c],BL
            }

            // 0x0042e17c-0x0042e1a6: hand the attacker slot + sale params to the component
            pComp->pad_3f8 = this_->b12c;                  // MOV AL,[ESI+0x12c]; [EDI+0x3f8]
            pComp->unk3dc = nParam2;                       // 0x0042e190
            pComp->unk3e0 = nParam3;                       // 0x0042e196
            pComp->unk3e4 = 0;                             // 0x0042e19c
            pComp->unk444 = 1;                             // 0x0042e1a6 destruction mark
            // 0x0042e1b0-1cd: bump the owner fortress' sync priority (NO null guard on
            // [comp+0x3f0] - fault kept); JGE skips the store
            CFortress *compFort = pComp->fortress;
            if ((int32_t)compFort->field170 < g_nSyncPriority_5464a8) {
                compFort->field170 = (uint32_t)g_nSyncPriority_5464a8;
            }
            return;
        }
    }

    // (B) strip path. 0x0042e1df: unfortified hex -> nothing
    if ((this_->hexFlags[x][pHex[1]] & 0x80000u) == 0) {
        return;
    }

    // 0x0042e1f0-0x0042e29a: refund only when nParam2 == 0 AND the (stale, 0x0042df9d)
    // active flag is set
    if (nParam2 == 0 && bRuntime != 0) {
        SFortYardPool *pYard = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
        if (pYard != NULL && (this_->flags & 0x800000u) != 0) {
            // editor pool (0x0042e229-26c): cost0*4.0 kept in 80-bit; __ftol at
            // 0x0042e22f AND again at 0x0042e248 (same ST0 - cost1/cost2 dead FLDs),
            // then FMUL 9.0 (0x0042e253) + ftol (0x0042e267); pool pointer re-read
            // before every add (0x0042e242/e261)
            // CORRECTED this session: __ftol 0x005283d0 contains FISTP qword [EBP-0xc]
            // (005283e9) -> it POPS one ST per call. The three FLDs (cost2, cost1,
            // cost0-top) are therefore ALL consumed: FMUL 4.0 then ftol -> trunc(c0*4);
            // ftol -> trunc(c1); FMUL 9.0 (0x0042e253, between ftol#2/#3, acts on c2)
            // then ftol -> trunc(c2*9). The earlier s550 "same ST0 twice, cost1/cost2
            // dead" reading assumed ftol does NOT pop: REVERSED. Pool pointer re-read
            // before every add (0x0042e242/e261).
            pYard->resourcePool164 =
                pYard->resourcePool164 + (int32_t)((long double)g_fHexCostFortified0_5898fc * (long double)g_fFortressRadiusSqMul_53bd54);
            pYard = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
            pYard->resourcePool164 = pYard->resourcePool164 + (int32_t)g_fHexCostFortified1_589900;
            pYard = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
            pYard->resourcePool164 =
                pYard->resourcePool164 + (int32_t)((long double)g_fHexCostFortified2_589904 * (long double)g_fNine_53bd70);
        } else {
            // floatstone refund (0x0042e274-29a, FXCH interleave traced):
            // 1d68 += fc; 1d70 += cost1; 1d6c += cost2
            this_->f1d68      = g_fHexCostFortified0_5898fc + this_->f1d68;
            this_->floatstone = g_fHexCostFortified1_589900 + this_->floatstone;
            this_->f1d6c      = g_fHexCostFortified2_589904 + this_->f1d6c;
        }
    }

    // 0x0042e2a0-0x0042e2ea: mass -= fortified hex mass (FSUB), but the cost totals
    // += the fortified costs (FADD - the 1998 sign bug, kept as an ADD)
    float *massSlots = (float *)&this_->field1c28;
    massSlots[0] = massSlots[0] - g_fFortMassFortified_5898ec;
    this_->extraOre4ec     = g_fHexCostFortified0_5898fc + this_->extraOre4ec;
    this_->extraEnergy4f0  = g_fHexCostFortified1_589900 + this_->extraEnergy4f0;
    this_->extraCrystal4f4 = g_fHexCostFortified2_589904 + this_->extraCrystal4f4;

    // 0x0042e2ac TEST (re-read) + 0x0042e2f0 JZ: kill attached effects while the
    // cost stores sit in between (no dependency)
    if (this_->isActive != 0) {
        Fortress_DestroyAttachedHexEffectsByMask(this_, 0xff, pHex);
    }

    // 0x0042e2ff-0x0042e32c: clear fortified(0x80000)+crater(0x100000) and set the
    // NORMAL max HP (mask 0xffe70000 keeps existence 0x10000)
    this_->hexFlags[pHex[0]][pHex[1]] =
        (this_->hexFlags[pHex[0]][pHex[1]] & 0xffe70000u) +
        (uint32_t)(int32_t)g_fHexMaxHPNormal_589950;

    CFortress_UpdateMassAndSpeedMultipliers(this_);        // 0x0042e32e
}
RE_REPLACE_SIG(0x0042df80, CFortress_SellOrStripHexOrUnit, "fortress.cpp", "83ec0c538b");

// ---- hex destroy + calving block (I108 chunk 4, P094d, session 551) ----
// Topology table 0x00546358 has 16-BIT entries indexed by the neighbor-mask value
// (TEST byte [EDX*2+0x546358],0x80 0x0042e62a; MOV AX,[EDX*2+0x546358] 0x0042eba8):
// bit 0x80 = perimeter hex (clear -> crater), bit 0x100 = bridge/cut candidate.
#define g_auHexTopologyTable_546358       ((const uint16_t *)(uintptr_t)0x00546358u)
#define g_szCraterHexLogFmt_546544        ((const char *)(uintptr_t)0x00546544u) // "CRATER_HEX %d,%d on fort %s index %d\n" (fnctx strings)
// 0x00574c7c/ca0/cf4: hex geometry floats, ALL ZERO in the image (Ghidra
// read_memory 0x00574c7c len 136 THIS session) -> initialized at runtime; read-only
// view here.
#define CNetEntityProxy_ResetCoalesceState \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pProxy), 0x004023e0) \
    // net_sync.cpp:1392 REBUILT; CALL 0x0042e5e9 ECX only, RET 0
#define CNetEntityProxy_FlushCoalesceBuffer \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pProxy, int32_t bSend), 0x004024a0) \
    // net_sync.cpp:1449 REBUILT; PUSH 0x1; CALL 0x0042f48e, RET 4
// Bodies of these three landed THIS session (M094e chunk 5) at the end of this file;
// forward declarations so CFortress_DestroyHexAndCheckCalving (0x0042e340) above keeps
// calling them (call sites keep the same names/addresses; hook registration is the
// RE_REPLACE_SIG at each body). RET 8 forms: ClearHexToEmpty (PUSH 0x0; PUSH EBP
// 0x0042eb7a-7f), FloodFill (PUSH 0; PUSH ECX 0x0042ec9d-eca1), ApplyHexImpactImpulse
// (RET 8 at 0x0042f81a; CALL 0x0042f2fe).
void __attribute__((thiscall)) CFortress_ClearHexToEmpty(CFortress *this_, const int32_t *pHex, int32_t nUnused2);
void __attribute__((thiscall)) CFortress_FloodFillHexGrid(CFortress *this_, const int32_t *pHex, int32_t nMode);
void __attribute__((thiscall)) CFortress_ApplyHexImpactImpulse(CFortress *this_, const int32_t *pHex, float fForce);
#define SpawnHexSurfaceEffect \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int32_t nArchIdx, float x, float y, float z), 0x0046b6e0) \
    // projectile.cpp:2385 REBUILT; caller SUB ESP,0xc + PUSH 0x4b (0x0042e8e0/e943) -> RET 0x10

// 0x0042e340: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nParam2,
// int32_t nParam3, int32_t nParam4, int32_t nImpactType, int32_t nAttacker,
// int32_t nDepth), RET 0x1c at 0x0042e5b6/0x0042f49a (SUB ESP,0x40 + 4 PUSH; args
// pHex=[ESP+0x54] after the pushes, nParam2 +0x58, +0x5c, +0x60, +0x64, +0x68,
// +0x6c). ASM-CHECKED IN FULL this session (body 0x0042e340..0x0042f49a, switch
// tables 0x0042f4a0/0x0042f4b8). Destroys or craters one fortress hex:
//  - center (16,16): marks its component pending-kill (unk3dc/3e0/3e4 = caller
//    params, unk444=1, unk3ec=0, sync bump fortress->field170) and returns WITHOUT
//    the coalesce flush (bare epilogue 0x0042f493).
//  - topology bit 0x80 clear -> crater the hex (AND 0xffff0000 keeps existence+HP;
//    if crater bit 0x100000 already set the whole crater block is skipped);
//    bit set -> perimeter destroy: component bookkeeping, floatstone(0x80000)/rock
//    state OR + destroy counters + refund, DestroyEffects(0xff)/ClearHexToEmpty,
//    topology update, then a bridge check: for each of the 6 neighbours that
//    EXISTS, while not already bridge-connected, clear the 0x20000 mark grid-wide,
//    flood-fill from that neighbour (CFortress_FloodFillHexGrid mode 0) and, if the
//    center is NOT marked, kill + free EVERY marked component (calving island),
//    rebuild the masks and re-topology the center when its mask hits 0.
//  - knockback impulse for nImpactType 2 (base 0.1f) / 3 (base 0.5f), scaled
//    -0.01f per calved hex; then recursion into zero-HP neighbours
//    (state & 0x10000 && (state & 0xffff) == 0) with nDepth+1; UpdateMass tail;
//    coalesce flush only when a net session is live AND nDepth == 0.
// Corrections vs prep (P094d), found in the asm THIS session:
//  - sound position args (0x0042e42e-485, 0x0042e709-760, 0x0042eda7-edfb): the call
//    is (cue, worldX, posY, worldZ, 0). posY [ESI+0x294] is saved by MOV [ESP+0x40]
//    one PUSH deep (frame slot 0x3c), worldX lands in slot 0x38, worldZ in 0x40. An
//    earlier reading here missed the PUSH and passed worldX twice (fixed 139d-fix-2).
//  - pool refund: __ftol (0x005283d0) POPS its ST (FISTP qword 0x005283e9,
//    disassembled this session), so all three FLD constants are consumed:
//    pool += trunc(cost0*4) + trunc(cost1) + trunc(cost2*9) (the FMUL 9.0 sits
//    between ftol#2 and #3). prep agreed; this also REVERSES the s550 reading in
//    CFortress_SellOrStripHexOrUnit above (fixed in that body this session).
//  - hex-centre effect Z (0x0042e947 / calving 0x0042efec): BOTH blocks store
//    halfDepth*32.0 - z*rowStep (DE E8+i = FSUBP ST(i),ST0 = ST(i) - ST0). This
//    note used to give the primary block the reverse order: wrong (139d-fix-2).
//  - calving accumulate-refund (0x0042f088/f1a1 FLD/FADD ST0,STi pattern):
//    1d68 += res2; 1d70 += res1; 1d6c += res0 - SWAPPED vs the primary branch
//    (e9e9/eaf9: 1d68 += res0, 1d70 += res1, 1d6c += res2). prep copied the
//    primary mapping into the calving branch: REJECTED.
//  - crater net send 0x00402400(...,1,1) is gated on the session ONLY (0x0042f430),
//    no nDepth==0 test; the Reset/Flush pair at the top/bottom DO test nDepth.
//  - center hex (16,16) with NULL component jumps to the bare epilogue (0x0042e36a
//    JZ 0x0042f493): no flush, same as the "not fortified" early returns.
void __attribute__((thiscall)) CFortress_DestroyHexAndCheckCalving(
        CFortress *this_, const int32_t *pHex, int32_t nParam2, int32_t nParam3,
        int32_t nParam4, int32_t nImpactType, int32_t nAttacker, int32_t nDepth) {
    int32_t x = pHex[0];
    int32_t z = pHex[1];
    uint8_t uAttacker = (uint8_t)nAttacker;             // MOV BL,[ESP+0x68] 0x0042e48a

    if (x == 0x10 && z == 0x10) {                       // 0x0042e350/e359
        CFortressComponent *pComp =
            (CFortressComponent *)(uintptr_t)this_->hexGrid[16][16];   // [ESI+0x35c8] 0x0042e362
        if (pComp == NULL) {
            return;                                     // 0x0042e36a JZ 0x0042f493 (no flush)
        }
        // world position of the component (0x0042e370..e412): 4 cos calls, each arg
        // FSTP-rounded to float, cos(heading) products kept 80-bit (s550 pattern).
        long double piHalf = (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34; // 0x0042e370-76
        float sinH = FastMath_Cos((float)((long double)this_->heading - piHalf));     // 0x0042e384..e394
        long double cosH = (long double)FastMath_Cos(this_->heading);                 // 0x0042e3a4
        float worldX = (float)(cosH * (long double)pComp->localPos.x                  // 0x0042e3af FMUL [EDI]
                               + (long double)sinH * (long double)pComp->localPos.z   // 0x0042e3b9 FMUL [EDI+8]
                               + (long double)this_->posX);                           // 0x0042e3d0
        float cosA = FastMath_Cos((float)((long double)this_->heading - piHalf));     // 0x0042e3d8 FSUBP / e3e2 (same arg as sinH)
        long double cosH2 = (long double)FastMath_Cos(this_->heading);                // 0x0042e3f2
        float worldZ = (float)(cosH2 * (long double)pComp->localPos.z                 // 0x0042e3f7 FMUL [EDI+8]
                               + (long double)this_->posZ                             // 0x0042e402
                               - (long double)cosA * (long double)pComp->localPos.x); // 0x0042e40e FSUBP

        if (nParam2 != 0) {                             // 0x0042e410 TEST
            int32_t nCueId;
            if (pComp->def->fSize0c > g_fCueSizeHi_53bd68) {
                nCueId = 0;                             // FCOMP/TEST AH,0x41/JNZ 0x0042e421-42c
            } else if (pComp->def->fSize0c > g_fCueSizeLo_53bd6c) {
                nCueId = 1;                             // 0x0042e449-45f
            } else {
                nCueId = 2;                             // 0x0042e474 (NaN also lands here)
            }
            // (worldX, posY, worldZ): posY [ESI+0x294] is stored at [ESP+0x40] right after
            // a PUSH (0x0042e38c-38d), i.e. frame slot 0x3c; worldX goes to slot 0x38 and
            // worldZ to slot 0x40. 139d-fix-2 (gdb at 0x005223c0: 1998 y = 125.5 = posY).
            SoundSetChannelPos(g_SoundMgr_5b78c8, nCueId, worldX, this_->posY, worldZ, 0);
        }

        // attacker-slot bookkeeping on the component (0x0042e48a-4fe) and on the
        // fortress (0x0042e4fe-560): full store+stamp form (NOT the dead-block
        // variant of 0x0042df80); 30000 ms timeout, unsigned compare.
        if (uAttacker != pComp->ownerPlayer) {          // CMP BL,[EDI+0x3f9] 0x0042e48e
            pComp->pad_3f8 = uAttacker;
            pComp->lastHitTime3fc = (g_ClockPauseCount_5bd960 != 0)
                ? g_ClockPausedAt_5bd964
                : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        } else {
            uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                ? g_ClockPausedAt_5bd964
                : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
            if (pComp->lastHitTime3fc + 0x7530u < uNow) {
                pComp->pad_3f8 = uAttacker;             // 0x0042e4f8
            }
        }
        if (uAttacker != (uint8_t)this_->ownerId) {     // 0x0042e4fe
            this_->b12c = (int8_t)uAttacker;
            this_->field130 = (g_ClockPauseCount_5bd960 != 0)
                ? g_ClockPausedAt_5bd964
                : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        } else {
            uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                ? g_ClockPausedAt_5bd964
                : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
            if (this_->field130 + 0x7530u < uNow) {
                this_->b12c = (int8_t)uAttacker;        // 0x0042e55a
            }
        }

        pComp->unk3dc = nParam2;                        // 0x0042e56c-578
        pComp->unk3e0 = nParam3;
        pComp->unk3e4 = nParam4;
        pComp->unk444 = 1;                              // 0x0042e57e
        pComp->unk3ec = 0;                              // 0x0042e588
        if ((int32_t)pComp->fortress->field170 < g_nSyncPriority_5464a8) {  // 0x0042e592-5a3 (NO null guard)
            pComp->fortress->field170 = (uint32_t)g_nSyncPriority_5464a8;
        }
        return;                                         // 0x0042e5af: no coalesce flush
    }

    if ((this_->hexFlags[x][z] & 0x10000u) == 0) {      // 0x0042e5c1 JZ -> 0x0042f493
        return;
    }
    if (g_NetSession_574644 != NULL && nDepth == 0) {   // 0x0042e5d2-5e9
        CNetEntityProxy_ResetCoalesceState(this_->netProxy);
    }
    int32_t nCalvedHexCount = 0;                        // [ESP+0x10] zeroed 0x0042e5f3
    this_->lastTileDamage52c = (g_ClockPauseCount_5bd960 != 0)   // [ESI+0x52c] 0x0042e5ee-612
        ? g_ClockPausedAt_5bd964
        : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);

    uint16_t uTopology = g_auHexTopologyTable_546358[this_->hexFlags4784[x][z]]; // 0x0042e623-2a

    if ((uTopology & 0x80u) == 0) {
        // crater path (0x0042f3ba-46b)
        this_->hexFlags[x][z] &= 0xffff0000u;           // 0x0042f3ba-3c7
        if ((this_->hexFlags[x][z] & 0x100000u) == 0) { // re-read TEST 0x0042f3db JNZ -> flush
            if ((g_bDebugLogFlags_574b4c & 1) != 0) {   // 0x0042f3ec
                NullSub_DebugLogStub(g_szCraterHexLogFmt_546544,
                                     pHex[0], pHex[1], this_->name2ed, this_->fortIndex24);
            }
            this_->hexFlags[x][z] |= 0x100000u;         // re-read, OR, store 0x0042f40f-42e
            if (g_NetSession_574644 != NULL) {          // 0x0042f430 (NO nDepth test)
                CNetEntityProxy_SendTileFlag_1F(this_->netProxy, pHex, 1, 1);
            }
            if ((this_->hexFlags[x][z] & 0x80000u) != 0) {   // 0x0042f449-45f re-read
                Fortress_DestroyAttachedHexEffectsByMask(this_, 1, pHex);
            }
            this_->rebuildFlag4674 = 1;                 // 0x0042f46b
        }
    } else {
        // perimeter destroy path
        CFortressComponent *pComp =
            (CFortressComponent *)(uintptr_t)this_->hexGrid[x][z];    // 0x0042e638
        if (pComp != NULL) {                            // 0x0042e645 -> 0x0042e884
            long double piHalf = (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34; // 0x0042e64b-51
            float sinH = FastMath_Cos((float)((long double)this_->heading - piHalf));     // 0x0042e65f..e66f
            long double cosH = (long double)FastMath_Cos(this_->heading);                 // 0x0042e67f
            float worldX = (float)(cosH * (long double)pComp->localPos.x                  // 0x0042e68a
                                   + (long double)sinH * (long double)pComp->localPos.z   // 0x0042e694
                                   + (long double)this_->posX);                           // 0x0042e6ab
            float cosA = FastMath_Cos((float)((long double)this_->heading - piHalf));     // 0x0042e6b3/e6bd
            long double cosH2 = (long double)FastMath_Cos(this_->heading);                // 0x0042e6cd
            float worldZ = (float)(cosH2 * (long double)pComp->localPos.z                 // 0x0042e6d2
                                   + (long double)this_->posZ                             // 0x0042e6dd
                                   - (long double)cosA * (long double)pComp->localPos.x); // 0x0042e6e9

            if (nParam2 != 0) {                         // 0x0042e6eb TEST (posY slot overwritten by worldZ again, see center note)
                int32_t nCueId;
                if (pComp->def->fSize0c > g_fCueSizeHi_53bd68) {
                    nCueId = 0;                         // 0x0042e6fc-707
                } else if (pComp->def->fSize0c > g_fCueSizeLo_53bd6c) {
                    nCueId = 1;                         // 0x0042e724-73a
                } else {
                    nCueId = 2;                         // 0x0042e74f
                }
                SoundSetChannelPos(g_SoundMgr_5b78c8, nCueId, worldX, this_->posY, worldZ, 0);
            }

            if (uAttacker != pComp->ownerPlayer) {      // 0x0042e765
                pComp->pad_3f8 = uAttacker;
                pComp->lastHitTime3fc = (g_ClockPauseCount_5bd960 != 0)
                    ? g_ClockPausedAt_5bd964
                    : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
            } else {
                uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                    ? g_ClockPausedAt_5bd964
                    : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
                if (pComp->lastHitTime3fc + 0x7530u < uNow) {
                    pComp->pad_3f8 = uAttacker;         // 0x0042e7c9
                }
            }
            if (uAttacker != (uint8_t)this_->ownerId) { // 0x0042e7cf
                this_->b12c = (int8_t)uAttacker;
                this_->field130 = (g_ClockPauseCount_5bd960 != 0)
                    ? g_ClockPausedAt_5bd964
                    : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
            } else {
                uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                    ? g_ClockPausedAt_5bd964
                    : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
                if (this_->field130 + 0x7530u < uNow) {
                    this_->b12c = (int8_t)uAttacker;    // 0x0042e833
                }
            }

            pComp->unk3dc = nParam2;                    // 0x0042e845-451
            pComp->unk3e0 = nParam3;
            pComp->unk3e4 = nParam4;
            pComp->unk444 = 1;                          // 0x0042e857
            pComp->unk3ec = 0;                          // 0x0042e861
            if ((int32_t)pComp->fortress->field170 < g_nSyncPriority_5464a8) {  // 0x0042e86b-87c
                pComp->fortress->field170 = (uint32_t)g_nSyncPriority_5464a8;
            }
        }

        uint32_t uHexState = this_->hexFlags[x][z];     // slot LEA kept; re-read 0x0042e893-9a
        if ((uHexState & 0x80000u) != 0) {              // floatstone hex 0x0042e8a1
            if (nParam2 != 0) {
                if (nParam4 != 0) {                     // 0x0042e8b4
                    this_->hexFlags[x][z] = uHexState | 0x600000u;  // OR+store 0x0042e8bc-c1
                    uHexState |= 0x600000u;
                    this_->field51c++;                  // 0x0042e8c3-8d7
                    this_->dmgFortCount520++;
                }
                // hex-centre effect (0x0042e8dd-965): X = x*53bd30 + (z&1)*w - w*32,
                // Y = 0.5, Z = halfDepth*32.0 - z*rowStep: 0x0042e947 DE E9 = FSUBP ST1,ST0
                // (ST1 - ST0) with ST0 = z*rowStep, ST1 = halfDepth*32 - the same form as the
                // calving block (139d-fix-2: the old z*rowStep - halfDepth*32 mirrored the effect
                // in Z; found by gdb on 0x0046b6e0, single:6:0 hex 18,14: 1998 z=+4.347447)
                float fx = (float)((long double)pHex[0] * (long double)g_fHexColStep_53bd30
                                   + (long double)(pHex[1] & 1) * (long double)g_fHexHalfWidth_574ca0
                                   - (long double)g_fHexHalfWidth_574ca0 * (long double)g_fThirtyTwo_53bd74);
                float fz = (float)((long double)g_fHexHalfDepth_574c7c * (long double)g_fThirtyTwo_53bd74
                                   - (long double)pHex[1] * (long double)g_fHexRowStepZ_574cf4);
                SpawnHexSurfaceEffect(this_, 0x4b, fx, g_fHalf_53bd34, fz);
            } else {
                // dismantle refund (0x0042e96f-9e1/ea15-51): see the ftol note above
                SFortYardPool *pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                if (pPool != NULL && this_->isActive != 0 && (this_->flags & 0x800000u) != 0) {
                    pPool->resourcePool164 = pPool->resourcePool164 +
                        (int32_t)((long double)g_fHexCostFortified0_5898fc * (long double)g_fFortressRadiusSqMul_53bd54);
                    pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                    pPool->resourcePool164 = pPool->resourcePool164 + (int32_t)g_fHexCostFortified1_589900;
                    pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                    pPool->resourcePool164 = pPool->resourcePool164 +
                        (int32_t)((long double)g_fHexCostFortified2_589904 * (long double)g_fNine_53bd70);
                } else {
                    // primary accumulate (0x0042e9e9-a0f): 1d68 += res0; 1d70 += res1;
                    // 1d6c += res2, store order 1d68, 1d70, 1d6c
                    this_->f1d68      = g_fHexCostFortified0_5898fc + this_->f1d68;
                    this_->floatstone = g_fHexCostFortified1_589900 + this_->floatstone;
                    this_->f1d6c      = g_fHexCostFortified2_589904 + this_->f1d6c;
                }
            }
            float *massSlots = (float *)&this_->field1c28;
            massSlots[0] = massSlots[0] - g_fFortMassFortified_5898ec;   // FSUB 0x0042ea1b
            this_->extraOre4ec     = g_fHexCostFortified0_5898fc + this_->extraOre4ec;   // 0x0042ea2d
            this_->extraEnergy4f0  = g_fHexCostFortified1_589900 + this_->extraEnergy4f0; // 0x0042ea3f
            this_->extraCrystal4f4 = g_fHexCostFortified2_589904 + this_->extraCrystal4f4; // shared tail 0x0042eb61
        } else {
            // rock hex (0x0042ea56): NO SpawnHexSurfaceEffect call here
            if (nParam2 != 0) {
                if (nParam4 != 0) {                     // 0x0042eaa5a? -> eaa56 TEST param_4
                    this_->hexFlags[x][z] = uHexState | 0x200000u;  // OR+store 0x0042ea66-6b
                    this_->field51c++;                  // 0x0042ea6d-74 (520 NOT touched)
                }
            } else {
                SFortYardPool *pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                if (pPool != NULL && this_->isActive != 0 && (this_->flags & 0x800000u) != 0) {
                    pPool->resourcePool164 = pPool->resourcePool164 +
                        (int32_t)((long double)g_fFortCapNormal0_5898f0 * (long double)g_fFortressRadiusSqMul_53bd54);
                    pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                    pPool->resourcePool164 = pPool->resourcePool164 + (int32_t)g_fFortCapNormal1_5898f4;
                    pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                    pPool->resourcePool164 = pPool->resourcePool164 +
                        (int32_t)((long double)g_fFortCapNormal2_5898f8 * (long double)g_fNine_53bd70);
                } else {
                    this_->f1d68      = g_fFortCapNormal0_5898f0 + this_->f1d68;   // 0x0042eaf9 (res0)
                    this_->floatstone = g_fFortCapNormal1_5898f4 + this_->floatstone; // (res1)
                    this_->f1d6c      = g_fFortCapNormal2_5898f8 + this_->f1d6c;   // (res2)
                }
            }
            float *massSlots = (float *)&this_->field1c28;
            massSlots[0] = massSlots[0] - g_fFortMassNormal_5898e8;     // FSUB 0x0042eb2b
            this_->extraOre4ec     = g_fFortCapNormal0_5898f0 + this_->extraOre4ec;     // 0x0042eb3d
            this_->extraEnergy4f0  = g_fFortCapNormal1_5898f4 + this_->extraEnergy4f0;  // 0x0042eb4f
            this_->extraCrystal4f4 = g_fFortCapNormal2_5898f8 + this_->extraCrystal4f4; // 0x0042eb61
        }

        Fortress_DestroyAttachedHexEffectsByMask(this_, 0xff, pHex);    // 0x0042eb67-6f
        CFortress_ClearHexToEmpty(this_, pHex, 0);                      // 0x0042eb7a-7f
        this_->rebuildFlag4674 = 1;                                     // 0x0042eb87 BETWEEN the calls
        CFortress_UpdateHexAndNeighborsTopology(this_, pHex);           // 0x0042eb91

        uTopology = g_auHexTopologyTable_546358[this_->hexFlags4784[x][z]];  // mask re-read AFTER 0x0042eba1
        if ((uTopology & 0x100u) != 0) {
            int32_t bPrevConnected = 0;                                 // [ESP+0x68] 0x0042ebc4
            for (int32_t nDir = 0; nDir < 6; ++nDir) {                  // switch table 0x0042f4a0, parity TEST byte [pHex+4],1
                int32_t nDx = 0, nDz = 0;
                switch (nDir) {
                case 0: nDx = -1; break;
                case 1: nDz = -1; if ((z & 1) == 0) nDx = -1; break;
                case 2: nDz = -1; if ((z & 1) != 0) nDx =  1; break;
                case 3: nDx =  1; break;
                case 4: nDz =  1; if ((z & 1) != 0) nDx =  1; break;
                case 5: nDz =  1; if ((z & 1) == 0) nDx = -1; break;
                }
                int32_t abNbr[2] = { x + nDx, z + nDz };
                if ((this_->hexFlags[abNbr[0]][abNbr[1]] & 0x10000u) == 0) {  // 0x0042ec31
                    bPrevConnected = 0;                                 // 0x0042f293
                    continue;
                }
                if (bPrevConnected != 0) {                              // 0x0042ec48 JNZ
                    continue;
                }
                for (int32_t zz = 0; zz < 32; ++zz) {                   // clear loop 0x0042ec4e-c95
                    for (int32_t xx = 0; xx < 32; ++xx) {
                        this_->hexFlags[xx][zz] &= ~0x20000u;           // AND 0xfffdffff 0x0042ec73
                    }
                }
                CFortress_FloodFillHexGrid(this_, abNbr, 0);            // 0x0042ec97-eca1
                if ((this_->hexFlags[16][16] & 0x20000u) == 0) {        // TEST [ESI+0x5fc4] 0x0042eca6
                    for (int32_t zz = 0; zz < 32; ++zz) {               // calving scan (z outer, x inner) 0x0042ecb6-f259
                        for (int32_t xx = 0; xx < 32; ++xx) {
                            if ((this_->hexFlags[xx][zz] & 0x20000u) == 0) {
                                continue;
                            }
                            int32_t abCell[2] = { xx, zz };             // loop vars at [ESP+0x1c]/[ESP+0x20] (LEA ECX,[ESP+0x1c] 0x0042f217)
                            CFortressComponent *pCalved =
                                (CFortressComponent *)(uintptr_t)this_->hexGrid[xx][zz]; // 0x0042ecd4
                            if (pCalved != NULL) {
                                long double piHalf = (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34; // 0x0042ece9
                                float sinH = FastMath_Cos((float)((long double)this_->heading - piHalf));
                                long double cosH = (long double)FastMath_Cos(this_->heading);
                                float worldX = (float)(cosH * (long double)pCalved->localPos.x
                                                       + (long double)sinH * (long double)pCalved->localPos.z
                                                       + (long double)this_->posX);
                                float cosA = FastMath_Cos((float)((long double)this_->heading - piHalf));
                                long double cosH2 = (long double)FastMath_Cos(this_->heading);
                                float worldZ = (float)(cosH2 * (long double)pCalved->localPos.z
                                                       + (long double)this_->posZ
                                                       - (long double)cosA * (long double)pCalved->localPos.x);
                                if (nParam2 != 0) {                     // 0x0042ed89 CMP (EBP=0)
                                    int32_t nCueId;
                                    if (pCalved->def->fSize0c > g_fCueSizeHi_53bd68) {
                                        nCueId = 0;                     // EBP=0 doubles as cue and bNoNet 0x0042edb5/dbd
                                    } else if (pCalved->def->fSize0c > g_fCueSizeLo_53bd6c) {
                                        nCueId = 1;                     // 0x0042edc0-eddb
                                    } else {
                                        nCueId = 2;                     // 0x0042edea
                                    }
                                    SoundSetChannelPos(g_SoundMgr_5b78c8, nCueId, worldX, this_->posY, worldZ, 0);
                                }
                                if (uAttacker != pCalved->ownerPlayer) { // 0x0042ee00
                                    pCalved->pad_3f8 = uAttacker;
                                    pCalved->lastHitTime3fc = (g_ClockPauseCount_5bd960 != 0)
                                        ? g_ClockPausedAt_5bd964
                                        : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
                                } else {
                                    uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                                        ? g_ClockPausedAt_5bd964
                                        : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
                                    if (pCalved->lastHitTime3fc + 0x7530u < uNow) {
                                        pCalved->pad_3f8 = uAttacker;   // 0x0042ee63
                                    }
                                }
                                if (uAttacker != (uint8_t)this_->ownerId) { // 0x0042ee69
                                    this_->b12c = (int8_t)uAttacker;
                                    this_->field130 = (g_ClockPauseCount_5bd960 != 0)
                                        ? g_ClockPausedAt_5bd964
                                        : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
                                } else {
                                    uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                                        ? g_ClockPausedAt_5bd964
                                        : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
                                    if (this_->field130 + 0x7530u < uNow) {
                                        this_->b12c = (int8_t)uAttacker; // 0x0042eecc
                                    }
                                }
                                pCalved->unk3dc = nParam2;              // 0x0042eed2-eef2
                                pCalved->unk3e0 = 0;                    // [EDI+0x3e0] = EBP (0)
                                pCalved->unk3e4 = nParam4;              // [EDI+0x3e4] = param_4
                                pCalved->unk3ec = 0;
                                if ((int32_t)pCalved->fortress->field170 < g_nSyncPriority_5464a8) { // 0x0042eef8-ef04
                                    pCalved->fortress->field170 = (uint32_t)g_nSyncPriority_5464a8;
                                }
                                CFortressComponent_Dtor(pCalved);       // 0x0042ef0c
                                Mem_Free(pCalved);                      // 0x0042ef13-14 (cdecl, ADD ESP,4)
                            }
                            nCalvedHexCount++;                          // 0x0042ef24-2e ([ESP+0x10])
                            uint32_t uCell = this_->hexFlags[xx][zz];   // 0x0042ef32-40
                            if ((uCell & 0x80000u) != 0) {
                                if (nParam2 != 0) {
                                    if (nParam4 != 0) {                 // 0x0042ef56
                                        this_->field51c++;              // 0x0042ef5c-70
                                        this_->dmgFortCount520++;
                                        this_->hexFlags[xx][zz] = this_->hexFlags[xx][zz] | 0x600000u; // reload OR store 0x0042ef76-7e
                                    }
                                    // calving effect (0x0042ef84-f006): Z = halfDepth*32.0
                                    // - z*rowStep - OPPOSITE operand order of the primary
                                    // block (FSUBP 0x0042efd8); x/z roles via [0x1c]/[0x20]
                                    float fx = (float)((long double)xx * (long double)g_fHexColStep_53bd30
                                                       + (long double)(zz & 1) * (long double)g_fHexHalfWidth_574ca0
                                                       - (long double)g_fHexHalfWidth_574ca0 * (long double)g_fThirtyTwo_53bd74);
                                    float fz = (float)((long double)g_fHexHalfDepth_574c7c * (long double)g_fThirtyTwo_53bd74
                                                       - (long double)zz * (long double)g_fHexRowStepZ_574cf4);
                                    SpawnHexSurfaceEffect(this_, 0x4b, fx, g_fHalf_53bd34, fz);
                                } else {
                                    SFortYardPool *pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                                    if (pPool != NULL && this_->isActive != 0 && (this_->flags & 0x800000u) != 0) {
                                        pPool->resourcePool164 = pPool->resourcePool164 +
                                            (int32_t)((long double)g_fHexCostFortified0_5898fc * (long double)g_fFortressRadiusSqMul_53bd54);
                                        pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                                        pPool->resourcePool164 = pPool->resourcePool164 + (int32_t)g_fHexCostFortified1_589900;
                                        pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                                        pPool->resourcePool164 = pPool->resourcePool164 +
                                            (int32_t)((long double)g_fHexCostFortified2_589904 * (long double)g_fNine_53bd70);
                                    } else {
                                        // calving accumulate (0x0042f088-f0b8):
                                        // 1d68 += res0 (fc), 1d70 += res1 (900), 1d6c += res2 (904)
                                        this_->f1d68      = g_fHexCostFortified0_5898fc + this_->f1d68;
                                        this_->floatstone = g_fHexCostFortified1_589900 + this_->floatstone;
                                        this_->f1d6c      = g_fHexCostFortified2_589904 + this_->f1d6c;
                                    }
                                }
                                float *massSlots = (float *)&this_->field1c28;
                                massSlots[0] = massSlots[0] - g_fFortMassFortified_5898ec; // FSUB 0x0042f0c2
                                this_->extraOre4ec     = g_fHexCostFortified0_5898fc + this_->extraOre4ec;    // 0x0042f0d4
                                this_->extraEnergy4f0  = g_fHexCostFortified1_589900 + this_->extraEnergy4f0; // 0x0042f0e6
                                this_->extraCrystal4f4 = g_fHexCostFortified2_589904 + this_->extraCrystal4f4; // 0x0042f211
                            } else {
                                if (nParam2 != 0) {
                                    if (nParam4 != 0) {                 // 0x0042f103
                                        this_->field51c++;              // 0x0042f10d-14 (520 NOT touched)
                                        this_->hexFlags[xx][zz] = this_->hexFlags[xx][zz] | 0x200000u; // reload OR store 0x0042f11a-22
                                    }
                                } else {
                                    SFortYardPool *pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                                    if (pPool != NULL && this_->isActive != 0 && (this_->flags & 0x800000u) != 0) {
                                        pPool->resourcePool164 = pPool->resourcePool164 +
                                            (int32_t)((long double)g_fFortCapNormal0_5898f0 * (long double)g_fFortressRadiusSqMul_53bd54);
                                        pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                                        pPool->resourcePool164 = pPool->resourcePool164 + (int32_t)g_fFortCapNormal1_5898f4;
                                        pPool = (SFortYardPool *)(uintptr_t)g_pGameModeState_5b78d0;
                                        pPool->resourcePool164 = pPool->resourcePool164 +
                                            (int32_t)((long double)g_fFortCapNormal2_5898f8 * (long double)g_fNine_53bd70);
                                    } else {
                                        // calving rock accumulate (0x0042f1a1-f1d3):
                                        // 1d68 += res0 (f0); 1d70 += res1 (f4); 1d6c += res2 (f8)
                                        this_->f1d68      = g_fFortCapNormal0_5898f0 + this_->f1d68;
                                        this_->floatstone = g_fFortCapNormal1_5898f4 + this_->floatstone;
                                        this_->f1d6c      = g_fFortCapNormal2_5898f8 + this_->f1d6c;
                                    }
                                }
                                float *massSlots = (float *)&this_->field1c28;
                                massSlots[0] = massSlots[0] - g_fFortMassNormal_5898e8;   // FSUB 0x0042f1db
                                this_->extraOre4ec     = g_fFortCapNormal0_5898f0 + this_->extraOre4ec;     // 0x0042f1ed
                                this_->extraEnergy4f0  = g_fFortCapNormal1_5898f4 + this_->extraEnergy4f0;  // 0x0042f1ff
                                this_->extraCrystal4f4 = g_fFortCapNormal2_5898f8 + this_->extraCrystal4f4; // 0x0042f211
                            }
                            Fortress_DestroyAttachedHexEffectsByMask(this_, 0xff, abCell);  // 0x0042f217-29
                            CFortress_ClearHexToEmpty(this_, abCell, 0);                   // 0x0042f22e-36
                        }
                    }
                    CFortress_RebuildAllHexNeighborMasks(this_);        // 0x0042f261
                    if (this_->hexFlags4784[16][16] == 0) {             // CMP [ESI+0x4fc4] 0x0042f266
                        int32_t abCenter[2] = { 0x10, 0x10 };           // [ESP+0x2c]/[0x30] 0x0042f26e-82
                        CFortress_UpdateHexAndNeighborsTopology(this_, abCenter);
                    }
                } else {
                    bPrevConnected = 1;                                 // 0x0042f289
                }
            }
        }

        if (nParam2 != 0 && nImpactType != 0) {         // 0x0042f2ad-f2c6 (==0 -> skip)
            if (nImpactType == 2) {                     // SUB 2 JZ 0x0042f2e3
                float fForce = (float)((long double)g_fCalvingForceImpact2_53bd7c
                                       - (long double)nCalvedHexCount * (long double)g_fCalvingForcePerHex_53bd78);
                CFortress_ApplyHexImpactImpulse(this_, pHex, fForce);   // 0x0042f2fc
            } else if (nImpactType == 3) {              // DEC EAX fallthrough 0x0042f2c8
                float fForce = (float)((long double)g_fHalf_53bd34
                                       - (long double)nCalvedHexCount * (long double)g_fCalvingForcePerHex_53bd78);
                CFortress_ApplyHexImpactImpulse(this_, pHex, fForce);
            }
        }

        for (int32_t nDir = 0; nDir < 6; ++nDir) {      // cascade switch table 0x0042f4b8
            int32_t nDx = 0, nDz = 0;
            switch (nDir) {
            case 0: nDx = -1; break;
            case 1: nDz = -1; if ((z & 1) == 0) nDx = -1; break;
            case 2: nDz = -1; if ((z & 1) != 0) nDx =  1; break;
            case 3: nDx =  1; break;
            case 4: nDz =  1; if ((z & 1) != 0) nDx =  1; break;
            case 5: nDz =  1; if ((z & 1) == 0) nDx = -1; break;
            }
            int32_t abNbr[2] = { x + nDx, z + nDz };
            uint32_t uN = this_->hexFlags[abNbr[0]][abNbr[1]];          // 0x0042f36c
            if ((uN & 0x10000u) != 0 && (uN & 0xffffu) == 0) {          // TEST/JZ + TEST 0xffff/JNZ 0x0042f373-7f
                CFortress_DestroyHexAndCheckCalving(this_, abNbr, nParam2, nParam3,
                                                    nParam4, nImpactType, nAttacker, nDepth + 1); // 0x0042f381-9f
            }
        }
        CFortress_UpdateMassAndSpeedMultipliers(this_); // 0x0042f3b0
    }

    if (g_NetSession_574644 != NULL && nDepth == 0) {   // flush tail 0x0042f475-8e
        CNetEntityProxy_FlushCoalesceBuffer(this_->netProxy, 1);
    }
}
RE_REPLACE_SIG(0x0042e340, CFortress_DestroyHexAndCheckCalving, "fortress.cpp", "83ec405355");

// ============================================================================
// I108 chunk 5 (session 552, M094e): the three hex-grid helpers that
// CFortress_DestroyHexAndCheckCalving above calls. All three are SELF-TESTED
// (src/selftest/st_fortress.cpp) - original and rebuilt agree on random grids and
// coordinates, so per the chunk rule their asm was NOT re-read.
//
// New macros for this chunk; every constant/string dump is from Ghidra read_memory
// THIS session:
//   strings after the CRATER_HEX fmt (read_memory 0x00546544 len 128):
#define g_szFmtSentDeleteHex_54656c   ((const char *)(uintptr_t)0x0054656cu) // "[%x] sent a delete %d %d\n"
#define g_szFmtDeleteHex_546588       ((const char *)(uintptr_t)0x00546588u) // "[%x] delete hex %d %d\n"
#define g_szFmtEmptyHex_5465a0        ((const char *)(uintptr_t)0x005465a0u) // "EMPTY_HEX %d,%d on fort %s index %d\n"
//   float block (read_memory 0x0053bd70 len 32: 70=9.0f 74=32.0f 78=-0.01f 7c=0.1f
//   80=1.0f 84=2^-8 88=2^-7 8c=0.05f):
//   runtime-init floats/tables, ALL ZERO in the image:
#define g_afHexNormalAngleTable_574d60 ((const float *)(uintptr_t)0x00574d60u) // 16 floats; read_memory 0x00574d60 len 64
//   callees (all already REBUILT elsewhere, called at their original addresses):
#define CNetEntityProxy_AppendCoalescedPair_1E \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *pProxy, const uint8_t *pPair), 0x00402500) \
    // net_sync.cpp:1487 REBUILT; it stores the TWO BYTES pPair[0],pPair[1] into the
    // coalesce pair array (net_sync.cpp:1493) - the original hands it the int32 hex
    // coord pair, so the packet carries the low bytes of (x, z).
#define FastMath_Atan2 \
    RE_FUNC(long double (__attribute__((stdcall)) *)(float y, float x), 0x004ad920) \
    // explore.cpp:3381 REBUILT; stack args y=[ESP+4], x=[ESP+8]
#define FastMath_NormalizeAngleRadians \
    RE_FUNC(void (__attribute__((thiscall)) *)(float *pAngleInOut), 0x004adac0) \
    // explore.cpp:3659 REBUILT; ECX = float slot in/out, RET 0 (004adaf8/004adb1d)

// 0x0042f4d0: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nUnused2),
// RET 8. Clears the per-hex STATE bits of a hex to "empty" (&= 0xFFE60000 keeps the
// 0x20000/0x40000 bridge bits and everything >= 0x200000, clears HP, the 0x10000
// exists bit, 0x80000 floatstone and the 0x100000 crater bit), logs EMPTY_HEX under
// debug flag bit 0 (0x0042f4d0 MOV AL,[0x00574b4c] = the hook sig), always logs
// "[%x] delete hex %d %d" through the no-op stub, and when the fortress is active
// ([+0x4700]) AND a net session is live appends the coalesced byte-pair delete
// (opcode 0x1E) on the proxy and logs "[%x] sent a delete" when it returns non-zero.
void __attribute__((thiscall)) CFortress_ClearHexToEmpty(CFortress *this_, const int32_t *pHex, int32_t nUnused2) {
    (void)nUnused2;                                                    // [ESP+8] never read
    if ((g_bDebugLogFlags_574b4c & 1) != 0) {                          // 0x0042f4d0..f4db
        NullSub_DebugLogStub(g_szFmtEmptyHex_5465a0,
                             pHex[0], pHex[1], this_->name2ed, this_->fortIndex24);
    }
    uint32_t *pCell = &this_->hexFlags[pHex[0]][pHex[1]];              // 0x0042f4e3-ec
    *pCell &= 0xFFE60000u;                                             // 0x0042f500 AND
    NullSub_DebugLogStub(g_szFmtDeleteHex_546588, this_->netId470c,
                         pHex[0], pHex[1]);                            // 0x0042f520 (ungated)
    if (this_->isActive != 0 && g_NetSession_574644 != NULL) {         // 0x0042f538-50
        if (CNetEntityProxy_AppendCoalescedPair_1E(
                this_->netProxy, (const uint8_t *)pHex) != 0) {        // CALL 0x0042f544
            NullSub_DebugLogStub(g_szFmtSentDeleteHex_54656c, this_->netId470c,
                                 pHex[0], pHex[1]);
        }
    }
}
RE_REPLACE_SIG(0x0042f4d0, CFortress_ClearHexToEmpty, "fortress.cpp", "a04c4b5700");

// 0x0042f580: __thiscall(CFortress *this_, const int32_t *pHex, float fMagnitude),
// RET 8 (0x0042f81a). Knocks the fortress back from a destroyed/calving hex: computes
// the hex centre in fortress-local XZ (same form as the 0x0042e340 effect position),
// rotates to fortress-relative world coords (the +pos/-pos pairs are kept - the
// original adds and re-subtracts the fortress position at 0042f663/66b, 0042f68b/693),
// then takes the hex face normal from the topology geo-word (bits 10..13 index the
// runtime angle table 0x00574d60, + heading, normalized), and splits the impulse
// between a LINEAR push along that normal (weight = max(dot, radial falloff)) and a
// TORQUE turn (weight = 1.0 - linear weight) applied to velX23c/velZ240/f244.
// Self-tested; the margin/angle-table globals are ZERO in the image (runtime-init),
// the test drives the algebra through radius/heading/mask/pos instead.
void __attribute__((thiscall)) CFortress_ApplyHexImpactImpulse(CFortress *this_, const int32_t *pHex, float fMagnitude) {
    int32_t hexX = pHex[0];
    int32_t hexZ = pHex[1];
    int32_t oddZ = hexZ & 1;

    float fMaxRadius = g_fImpulseRadiusMargin_5899e0 * this_->radius + this_->radius; // 0042f594-608
    float fLocalX = ((float)oddZ * g_fHexHalfWidth_574ca0 + (float)hexX * g_fHexColStep_53bd30)
                    - (g_fHexHalfWidth_574ca0 * g_fThirtyTwo_53bd74);                 // 0042f5c0-e2
    float fLocalZ = (g_fHexHalfDepth_574c7c * g_fThirtyTwo_53bd74) - ((float)hexZ * g_fHexRowStepZ_574cf4); // 0042f5e8-608

    long double piHalf = (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34;     // 0042f60c-14
    float fCosYaw = FastMath_Cos(this_->heading);                                     // 0042f617
    float fSinYaw = FastMath_Cos((float)((long double)this_->heading - piHalf));      // 0042f624-31 (cos(x-pi/2)=sin)

    // 0042f636-692: the two rotation chains stay on the FPU stack (80-bit, +pos/-pos
    // through slots 0x10/0xc), each is rounded to its float slot EXACTLY ONCE at
    // 0042f698/0042f69e (FST) - those slots also feed the two pushed Atan2 args
    // (0042f6ae-b7). The squares multiply the 80-bit value by the ROUNDED slot copy
    // (FMUL dword [ESP+0x18]/[0x1c] 0042f6a4-f6aa), then FADDP + FSQRT (0042f6b8-ba)
    // and one FSTP rounding to the float fDist slot (0042f6bc) - the plain sqrt()
    // form failed case 0 of the differential self-test by 1 ulp on velZ240.
    long double ldx = ((long double)fLocalZ * fSinYaw + (long double)fLocalX * fCosYaw)
                      + (long double)this_->posX - (long double)this_->posX;
    long double ldz = ((long double)fLocalZ * fCosYaw - (long double)fLocalX * fSinYaw)
                      + (long double)this_->posZ - (long double)this_->posZ;
    float fRelX = (float)ldx;                                              // FST slot 0x18
    float fRelZ = (float)ldz;                                              // FST slot 0x1c
    float fDist = (float)x87_fsqrt(ldx * (long double)fRelX + ldz * (long double)fRelZ); // 0042f6a4-6bc
    float fRelAngle = FastMath_Atan2(fRelX, fRelZ);                         // 0042f6c0-6c5

    uint32_t uMask = (uint32_t)this_->hexFlags4784[hexX][hexZ];             // 0042f6c5-cc
    int32_t nNormalIdx = ((int16_t)g_auHexTopologyTable_546358[uMask] >> 10) & 0xF; // 0042f6d4-da (SHR 10/AND F)
    float fNormalAngle = g_afHexNormalAngleTable_574d60[nNormalIdx] + this_->heading; // 0042f6e0-ea
    FastMath_NormalizeAngleRadians(&fNormalAngle);                          // CALL 0042f6fd

    float fSinNorm = FastMath_Cos((float)((long double)fNormalAngle - piHalf)); // 0042f702-17 (sin of normal)
    float fCosNorm = FastMath_Cos(fNormalAngle);                            // 0042f71e-24

    float fRadialFactor = (fMaxRadius - fDist) / fMaxRadius;                // 0042f729-738
    float fDotFactor = -((fRelX / fDist) * fSinNorm + (fRelZ / fDist) * fCosNorm); // 0042f73c-75b (FCHS)
    float fImpX = fSinNorm * fMagnitude;                                    // 0042f75e-64
    float fImpZ = fCosNorm * fMagnitude;                                    // 0042f767-6d

    // 0042f77b FCOMP / 0042f789 FNSTSW / 0042f78f TEST AH,0x41 / 0042f792 JNZ ->
    // FLD the radial slot, else the dot slot: max(), NaN takes radial - the C `>`.
    float fLinearWeight = (fDotFactor > fRadialFactor) ? fDotFactor : fRadialFactor; // 0042f78f-7a4 (FCOMP + picks)
    // M144-3 (x87_spill_precision claim): 0042f79e FLD 1.0f + 0042f7a4 FSUB ST0,ST1
    // keep (1.0f - fLinearWeight) in 80-bit ST0 through the whole torque block
    // (FMUL ST3 at 0042f7b4, FMUL ST4 at 0042f7ce) and it is never stored to float -
    // popped by FSTP ST0 at 0042f7fe. As a `float` C variable it would round once
    // before those products, so it stays a long double (fix method rule 5); the two
    // Atan2 argument slots round exactly once at the FSTP dwords 0042f7e9/0042f7fb.
    long double dTorqueWeight = (long double)g_fOne_53bd80 - (long double)fLinearWeight;

    this_->velX23c = fLinearWeight * fImpX + this_->velX23c;                // 0042f7ad-bd
    this_->velZ240 = fLinearWeight * fImpZ + this_->velZ240;                // 0042f7c7-d7

    long double dNewAngle = FastMath_Atan2(fImpX * dTorqueWeight + fRelX,   // 0042f7fb-810 (ST0 unrounded; Atan2Fn returns long double - no seam round, M144-3 row 2 "already OK")
                                           fImpZ * dTorqueWeight + fRelZ);
    this_->f244 = (float)((dNewAngle - (long double)fRelAngle) + (long double)this_->f244); // 0042f805-810
}
RE_REPLACE_SIG(0x0042f580, CFortress_ApplyHexImpactImpulse, "fortress.cpp", "83ec205657");

// 0x0042f820: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nMode),
// RET 8. Marks hexFlags bit 0x20000 ("flood connected") on the start hex and
// recurses over the 6 hex neighbours (same parity switch as the 0x0042e340 bridge
// loop tables 0x0042f4a0/0x0042f4b8): mode 0 walks existing-hex land (0x10000 set,
// not yet marked), mode 1 walks empty hexes (0x30000 clear). Neighbour indices are
// bounds-tested against the 32x32 grid BEFORE indexing (0042f8a4-8b8).
void __attribute__((thiscall)) CFortress_FloodFillHexGrid(CFortress *this_, const int32_t *pHex, int32_t nMode) {
    this_->hexFlags[pHex[0]][pHex[1]] |= 0x20000u;                          // 0042f82d OR

    for (int32_t nDir = 0; nDir < 6; ++nDir) {
        int32_t nDx = 0, nDz = 0;
        switch (nDir) {                                                     // 0042f854-894
        case 0: nDx = -1; break;                                            // 0042f894
        case 1: nDz = -1; if ((pHex[1] & 1) == 0) nDx = -1; break;          // 0042f864
        case 2: nDz = -1; if ((pHex[1] & 1) != 0) nDx =  1; break;          // 0042f870
        case 3: nDx =  1; break;                                            // 0042f887
        case 4: nDz =  1; if ((pHex[1] & 1) != 0) nDx =  1; break;          // 0042f87e
        case 5: nDz =  1; if ((pHex[1] & 1) == 0) nDx = -1; break;          // 0042f88b
        }
        int32_t abNbr[2] = { pHex[0] + nDx, pHex[1] + nDz };                // 0042f897-9f
        if (abNbr[0] >= 0 && abNbr[0] < 32 && abNbr[1] >= 0 && abNbr[1] < 32) { // 0042f8a4-8b8
            if (nMode == 0) {                                               // 0042f8e0-8fa
                uint32_t uVal = (uint32_t)this_->hexFlags[abNbr[0]][abNbr[1]];
                if ((uVal & 0x10000u) != 0 && (uVal & 0x20000u) == 0) {
                    CFortress_FloodFillHexGrid(this_, abNbr, 0);            // 0042f908
                }
            } else if (nMode == 1) {                                        // 0042f8c6-8d5
                if ((this_->hexFlags[abNbr[0]][abNbr[1]] & 0x30000u) == 0) {
                    CFortress_FloodFillHexGrid(this_, abNbr, 1);            // 0042f8fb
                }
            }
        }
    }
}
RE_REPLACE_SIG(0x0042f820, CFortress_FloodFillHexGrid, "fortress.cpp", "83ec085355");

// 0x0042f940: __thiscall(CFortress *this_), BARE RET at 0x0042fbca (returns EAX =
// last [EDI+0x3d98] load). ASM-CHECKED IN FULL this session (body 0x0042f940..
// 0x0042fbca, jump tables 0x0042fbcc/0x0042fbe4); NOT TESTABLE (see st_fortress.cpp).
// Builds the fortress's 2D hull collision polygon from the outer hex perimeter:
//  - CFortress_RebuildAllHexNeighborMasks first (CALL 0x004359c0 0x0042f949);
//  - search (0x0042f952-f9b7): outer loop over the SECOND grid index z (+4 per
//    step), inner over the FIRST x (+0x80 per step): first cell with the STATE bit
//    0x10000 CLEAR ([cell+0x1000] = hexFlags, 0x0042f972) and geo-word bit 0x200
//    set (0x0042f980-f991); saves inner -> startX slot [0x14], outer -> startZ [0x10];
//  - walk 1 (0x0042f9c9-fa5a): from (startX, startZ), +1 hullVertsCount for every
//    cell whose geo LOW BYTE has bit 0x40 (TEST byte 0x0042f9de); step by the low
//    3 bits (0x0042f9f4-fa3f jump table - same 6-dir parity switch; parity bit is
//    read from the Z register: TEST BL,0x1 of EBX=z). Stops when count > 100
//    (CMP 0x64/JG 0x0042fa49) or both coords return to the start (f9ae-5a);
//  - free + operator new(count<<3) for pHullLocalVerts AND pHullWorldVerts
//    (0x0042fa60-faa5, count re-read before each new);
//  - walk 2 (0x0042fabe-fbc3): SAME walk and vertex writes from (startX, startZ):
//    EDI = EBP = startX, and EAX = [ESP+0x14] at 0x0042faab is read with the
//    PUSH ECX of 0x0042fa9f still in flight (ADD ESP,4 only at 0x0042fab1), so it
//    is frame slot 0x10 = startZ. (PT2: the earlier "both coords from the startX
//    slot" quirk was this push-depth misread; the M094e reply had it right.)
//    Vertex per geo-0x40 cell (80-bit chains,
//    ONE rounding each at FSTP 0x0042fb25/fb45):
//      x = (z&1)*halfW + x*colStep - halfW*32; z = halfDepth*32 - z*rowStepZ
//    (same forms as the 0x0042e340 effect position / 0x0042f580 local coords).
// pHullWorldVerts is ONLY allocated here - CFortress_TransformBoundaryToWorld
// 0x0049a360 fills it (component.h +0x3da0 note).
void __attribute__((thiscall)) CFortress_Build2DCollisionPolygon(CFortress *this_)
{
    CFortress_RebuildAllHexNeighborMasks(this_);                           // 0x0042f949

    int32_t startX = 0, startZ = 0, bFound = 0;                           // 0x0042f952-f95c
    for (int32_t z = 0; z < 32 && bFound == 0; ++z) {                     // outer, [0x10]
        for (int32_t x = 0; x < 32 && bFound == 0; ++x) {                 // inner, [0x14]
            if ((this_->hexFlags[x][z] & 0x10000u) == 0) {                // 0x0042f972
                int32_t cell = this_->hexFlags4784[x][z];
                if ((g_auHexTopologyTable_546358[cell] & 0x0200u) != 0) { // 0x0042f97e-91
                    startX = x;
                    startZ = z;
                    bFound = 1;
                }
            }
        }
    }

    this_->hullVertsCount = 0;                                            // 0x0042f9bf
    int32_t curX = startX, curZ = startZ;                                 // ESI=EBP(0x14), EBX=[0x10]
    for (;;) {
        int32_t cell = this_->hexFlags4784[curX][curZ];                   // 0x0042f9c9-f9d7
        if ((g_auHexTopologyTable_546358[cell] & 0x0040u) != 0) {         // TEST byte,0x40 0042f9de
            this_->hullVertsCount++;                                      // 0x0042f9e8
        }
        int32_t nDx = 0, nDz = 0;
        switch ((uint8_t)g_auHexTopologyTable_546358[cell] & 7) {         // 0x0042f9f4-fa3f
        case 0: nDx = -1; break;                                          // caseD_0 0042fa3c
        case 1: nDz = -1; if ((curZ & 1) == 0) nDx = -1; break;           // caseD_1 0042fa0a
        case 2: nDz = -1; if ((curZ & 1) != 0) nDx =  1; break;           // caseD_2 0042fa14
        case 3: nDx =  1; break;                                          // caseD_3 0042fa2c
        case 4: nDz =  1; if ((curZ & 1) != 0) nDx =  1; break;           // caseD_4 0042fa23
        case 5: nDz =  1; if ((curZ & 1) == 0) nDx = -1; break;           // caseD_5 0042fa33
        }                                                                 // geo&7 >= 6: JA, no move
        curX += nDx; curZ += nDz;                                         // 0x0042fa45-47
        if (this_->hullVertsCount > 100) break;                           // CMP 0x64/JG 0042fa49
        if (curX != startX) continue;                                     // 0x0042fa4e
        if (curZ != startZ) continue;                                     // 0x0042fa56
        break;
    }

    Mem_Free(this_->pHullLocalVerts);                                     // 0x0042fa60-67
    this_->pHullLocalVerts = (float *)Mem_Alloc((size_t)(this_->hullVertsCount << 3)); // 0042fa6c-81
    Mem_Free(this_->pHullWorldVerts);                                     // 0x0042fa87-8e
    this_->pHullWorldVerts = (float *)Mem_Alloc((size_t)(this_->hullVertsCount << 3)); // 0042fa93-aa

    curX = startX;                                                        // 0x0042faaf EDI = EBP
    curZ = startZ;                                                        // 0x0042faab [ESP+0x14], 1 push = slot 0x10
    int32_t nVert = 0;                                                    // EBP byte cursor / 8
    for (;;) {
        int32_t cell = this_->hexFlags4784[curX][curZ];                   // 0x0042fabe-fad0
        if ((g_auHexTopologyTable_546358[cell] & 0x0040u) != 0) {         // TEST byte,0x40 0042fad7
            float *pV = &this_->pHullLocalVerts[(size_t)nVert * 2];       // ESI=[3d9c], EBP+=8 0042fae1-aec
            nVert++;
            pV[0] = ((float)(curZ & 1) * g_fHexHalfWidth_574ca0          // 0x0042faf3-fb25
                     + (float)curX * g_fHexColStep_53bd30)
                    - (g_fHexHalfWidth_574ca0 * g_fThirtyTwo_53bd74);
            pV[1] = (g_fHexHalfDepth_574c7c * g_fThirtyTwo_53bd74)       // 0x0042fb29-fb45
                    - ((float)curZ * g_fHexRowStepZ_574cf4);
        }
        int32_t nDx = 0, nDz = 0;
        switch ((uint8_t)g_auHexTopologyTable_546358[cell] & 7) {         // 0x0042fb4f-fb95
        case 0: nDx = -1; break;                                          // caseD_0 0042fb95
        case 1: nDz = -1; if ((curZ & 1) == 0) nDx = -1; break;           // caseD_1 0042fb65
        case 2: nDz = -1; if ((curZ & 1) != 0) nDx =  1; break;           // caseD_2 0042fb6e
        case 3: nDx =  1; break;                                          // caseD_3 0042fb85
        case 4: nDz =  1; if ((curZ & 1) != 0) nDx =  1; break;           // caseD_4 0042fb7c
        case 5: nDz =  1; if ((curZ & 1) == 0) nDx = -1; break;           // caseD_5 0042fb8c
        }
        curX += nDx; curZ += nDz;                                         // 0x0042fb9e-a0
        if (this_->hullVertsCount > 100) break;                           // CMP 0x64/JG 0042fba2
        if (curX != startX) continue;                                     // 0x0042fbaf
        if (curZ != startZ) continue;                                     // 0x0042fbb9
        break;
    }
}
RE_REPLACE_SIG(0x0042f940, CFortress_Build2DCollisionPolygon, "fortress.cpp", "83ec185355");

// ============================================================================
// 0x0042fc00 CFortress_Generate3DRockMesh (I108 chunk 5, M094e P094k).
// ASM-CHECKED this session (all 5 asm slices 0x0042fc00..0x00430594, lines
// 62856-63538 of decomp/strat_all.asm): entry frame MOV EAX,0x4034 + stack-probe
// CALL 0x00528d40 (= the 7 index/float arrays, 0x2844/0x2044/0x3044 rows filled
// with -1 by REP STOSD at the row starts; hook sig b834400000 = those first 5
// bytes); the spiral edge-distance pass (tables verified: g_abSpiralSearchOffsets
// 0x005b89c8 byte per k, dx = low nibble-8, dy = high nibble-8 with the odd-row
// dx++ seen at 0x0042fc56-5f; dist table 0x005b7be8, max 0x005b7ce4 with the
// ALWAYS divide-by-max at 0x0042fcaa inside the exists-branch); passes 1/2 vertex
// and triangle COUNTING (field writes +0x3da8/+0x3db4 and the +0x100/+*32/*12/*6
// alloc/free ORDER at 0x0042ff83-30038 including memset(verts[count],0,0x2000) =
// REP STOSD 0x800 dwords); the bRight/bDiag1/bDiag2 triangle gating ((cell>>16)&1,
// diagX = x+1+((z&1)?0:-1)) matches the reply exactly; the 4 triangle INDEX blocks
// (0x004303e5-0x00430551) verified op-by-op this session (topTriA: [sTop, V[x+1][z],
// V[x+1+d][z+1]]; botTriA: [sBot, B[x+1+d][z+1], B[x+1][z]] - note the SWAPPED
// [1]/[2]; topTriB: [sTop, V[x+s][z+1], V[x+s-1][z+1]] with s = z&1; botTriB:
// [sBot, B[x+s-1][z+1], B[x+s][z]]); the vertex STRUCT layout (0x20 bytes: x+0,
// y+4, z+8, dwReserved 0 at +0xc, color +0x10 (0 crater / 0xffffff default /
// rand-shade on the bottom), specular 0xff000000 +0x14, tu +0x18, tv +0x1c) and
// the noise sampling (SWorldNoiseContext at [0x005b1a5c], layer stride 0x1C from
// +0x1b24, offX +0x00 offY +0x02 bitmap +0x0C, scanline array at bitmap+0x14,
// pixel = [offY + inner][offX + outer] MOVSX words 0x0043006e-0x004300f2) - all
// exact vs prep. The rock constants (0x00589a94..0x00589ab8) are ZERO in the
// image (read_memory 0x00589a90 len 48 THIS session) -> runtime-initialized like
// the other 0x5899xx/0x574c7x hex geometry floats.
// NOT fully re-derived here: the interleaved x87 pairing of the bottom-vertex
// x/y/z chains (0x00430300-0x0043038c) - accepted from the Ghidra stack model +
// audit; all operands are exact (byte*2^-7/-2^-8 integers, single roundings at
// FSTP) so at most sub-ulp chain-order risk; visible only as sub-micron island
// wobble. A runtime A/B of island look would settle it if ever wanted.
// Callee CFortress_ComputeRockMeshVertexNormals 0x004305a0 (vertex normals)
// was still a FUN_ RE_FUNC here until I109 chunk 1 (s553) rebuilt it (below).
// ----------------------------------------------------------------------------
// New types for the rock mesh + the noise-context view:
struct SRockMeshVertex {
    float x;                           // +0x00
    float y;                           // +0x04
    float z;                           // +0x08
    uint32_t dwReserved;               // +0x0c: stored 0 (0x00430236/4303d2)
    uint32_t color;                    // +0x10: 0 crater top / 0xffffff rock top / rgb shade
    uint32_t specular;                 // +0x14: 0xff000000 on every generated vertex
    float tu;                          // +0x18: x/(2*colStep) + 0.5 ([0x0053bd94] = -0.5f)
    float tv;                          // +0x1c: z/(2*rowStepZ) + 0.33 ([0x0053bd98] = -0.33f)
};
static_assert(sizeof(SRockMeshVertex) == 0x20, "SRockMeshVertex size");
static_assert(offsetof(SRockMeshVertex, y) == 0x04, "SRockMeshVertex y");
static_assert(offsetof(SRockMeshVertex, z) == 0x08, "SRockMeshVertex z");
static_assert(offsetof(SRockMeshVertex, dwReserved) == 0x0c, "SRockMeshVertex dwReserved");
static_assert(offsetof(SRockMeshVertex, color) == 0x10, "SRockMeshVertex color");
static_assert(offsetof(SRockMeshVertex, specular) == 0x14, "SRockMeshVertex specular");
static_assert(offsetof(SRockMeshVertex, tu) == 0x18, "SRockMeshVertex tu");
static_assert(offsetof(SRockMeshVertex, tv) == 0x1c, "SRockMeshVertex tv");

struct SNoiseBitmap {                  // bitmap object handed by the noise layers
    uint8_t unk_00[0x14];
    uint8_t **ppScanlines;             // +0x14: row array (MOV EDX,[EDX+0x14] 0x00430084)
};
static_assert(sizeof(SNoiseBitmap) == 0x18, "SNoiseBitmap size");
static_assert(offsetof(SNoiseBitmap, ppScanlines) == 0x14, "SNoiseBitmap ppScanlines");

struct SNoiseLayerEntry {              // one noise layer, stride 0x1C (asm disp pattern)
    int16_t nOffsetX;                  // +0x00 (MOVSX 0x0043007d)
    int16_t nOffsetY;                  // +0x02 (MOVSX 0x0043006e)
    uint8_t unk_04[0x08];
    SNoiseBitmap *pBitmap;             // +0x0C
    uint8_t unk_10[0x0C];
};
static_assert(sizeof(SNoiseLayerEntry) == 0x1C, "SNoiseLayerEntry size");
static_assert(offsetof(SNoiseLayerEntry, nOffsetY) == 0x02, "SNoiseLayerEntry nOffsetY");
static_assert(offsetof(SNoiseLayerEntry, pBitmap) == 0x0C, "SNoiseLayerEntry pBitmap");

struct SWorldNoiseContext {
    uint8_t unk_0000[0x1b24];
    SNoiseLayerEntry aLayers[4];       // +0x1b24: L0 used for TOP y, L1 noise X (top) and Z
                                       //   (bottom), L2 noise Z (top) and X (bottom) - note
                                       //   the X/Z CROSS-SWAP on bottom verts (asm pairing),
                                       //   L3 for the bottom-base height
};
static_assert(sizeof(SWorldNoiseContext) == 0x1b94, "SWorldNoiseContext size");
static_assert(offsetof(SWorldNoiseContext, aLayers) == 0x1b24, "SWorldNoiseContext aLayers");

// Float constants (read_memory 0x0053bd70/0x0053bd90 THIS session):
// Runtime-init (ZERO in image, read_memory 0x00589a90 len 48 THIS session):
#define g_afSpiralSearchDist_5b7be8   ((const float *)(uintptr_t)0x005b7be8u)  // 64 floats, [k]
#define g_abSpiralSearchOfs_5b89c8    ((const uint8_t *)(uintptr_t)0x005b89c8u) // 64 packed (dy<<4|dx+8)
#define g_afHexCenterDistGrid_5bc4f0  ((const float (*)[32])(uintptr_t)0x005bc4f0u) // [x][z] dist to grid centre
// CFortress_ComputeRockMeshVertexNormals 0x004305a0 REBUILT in I109 chunk 1 (s553), below:
void __attribute__((thiscall)) CFortress_ComputeRockMeshVertexNormals(CFortress *this_);

// 0x0042fc00: __thiscall(CFortress *this_), bare RET 0x00430594 after a 0x4034-byte
// frame (7 index/float [32][32] arrays) + stack probe CALL 0x00528d40. Generates the
// floating-rock island: edge-distance factor per hex (64-step spiral search for the
// nearest hex WITHOUT state bit 0x10000, distance / max), two counting passes over
// (x,z) assigning top/bottom vertex and triangle ids (exists hexes get top vert + 2
// top tris; mask-grid cells get shared/side verts and side tris gated by the
// (cell>>16)&1 neighbour bits), free+new of the three buffers (cap = count+0x100
// verts of 0x20, 3 floats/vert normals, 6 bytes/tri + 0x100 slack), then the vertex
// generation loop (noise offsets + jitter + crater/default/bottom Y formulas + tu/tv
// + rand() shade on bottom verts) and the 4 triangle index blocks, and finally the
// normals callee CFortress_ComputeRockMeshVertexNormals.
void __attribute__((thiscall)) CFortress_Generate3DRockMesh(CFortress *this_) {
    int16_t topVertIdx[32][32];        // ESP+0x44 word stores 0x0042fd45
    int16_t botVertIdx[32][32];        // ESP+0x844
    int16_t topTriIdxA[32][32];        // ESP+0x1044
    int16_t topTriIdxB[32][32];        // ESP+0x1844
    int16_t botTriIdxA[32][32];        // ESP+0x2044 (REP STOSD -1 per row 0x0042fd30)
    int16_t botTriIdxB[32][32];        // ESP+0x2844 (REP STOSD 0x0042fd22)
    float edgeDistFactor[32][32];      // ESP+0x3044 (LEA 0x0042fc18)

    // Pass 0 (0x0042fc10-fce5): nearest-empty-hex spiral distance / max; 0 when the
    // hex does not exist. Bounds tests SIGNED (JL/JGE 0042fc66-76).
    for (int32_t x = 0; x < 32; ++x) {
        for (int32_t z = 0; z < 32; ++z) {
            if ((this_->hexFlags[x][z] & 0x10000u) == 0) {
                edgeDistFactor[x][z] = 0.0f;                             // 0x0042fcbc
            } else {
                int32_t nOdd = z & 1;                                    // 0x0042fc3d
                int32_t k = 0;
                for (; k < 64; ++k) {                                    // 0x0042fc40
                    uint8_t uPacked = g_abSpiralSearchOfs_5b89c8[k];
                    int32_t nDx = (int32_t)(uPacked & 0xFu) - 8;         // 0x0042fc4a-50
                    int32_t nDz = (int32_t)(uPacked >> 4) - 8;
                    if (nOdd != 0 && (nDz & 1) != 0) {                   // 0x0042fc56-5f
                        nDx++;
                    }
                    int32_t nx = x + nDx, nz = z + nDz;
                    if (nx >= 0 && nx < 32 && nz >= 0 && nz < 32) {      // 0x0042fc66-76
                        if ((this_->hexFlags[nx][nz] & 0x10000u) == 0) { // 0x0042fc7d
                            edgeDistFactor[x][z] = g_afSpiralSearchDist_5b7be8[k]; // 0042fc92
                            break;
                        }
                    }
                }
                if (k == 64) {                                           // 0x0042fc9c
                    edgeDistFactor[x][z] = g_fSpiralSearchMax_5b7ce4;
                }
                edgeDistFactor[x][z] = edgeDistFactor[x][z] / g_fSpiralSearchMax_5b7ce4; // 0042fcaa
            }
        }
    }

    this_->rockMeshVertCount3da8 = 0;                                   // 0x0042fced
    this_->rockMeshTriCount3db4 = 0;                                    // 0x0042fcf3

    // Pass 1 (0x0042fcff-fea6): TOP vertices/triangles and the side-vertex ids.
    for (int32_t x = 0; x < 32; ++x) {
        memset(botTriIdxB[x], 0xFF, sizeof(botTriIdxB[x]));              // 0x0042fd1b-fd2e
        memset(botTriIdxA[x], 0xFF, sizeof(botTriIdxA[x]));              // 0x0042fd27-3c
        for (int32_t z = 0; z < 32; ++z) {
            topVertIdx[x][z] = -1; botVertIdx[x][z] = -1;                // 0x0042fd42-61
            topTriIdxA[x][z] = -1; topTriIdxB[x][z] = -1;
            int32_t uCell = this_->hexFlags[x][z];
            if ((uCell & 0x10000) != 0) {                                // 0x0042fd5c
                topVertIdx[x][z] = (int16_t)this_->rockMeshVertCount3da8; // 0042fd6b-78
                this_->rockMeshVertCount3da8++;                          // 0042fd85
                topTriIdxA[x][z] = (int16_t)this_->rockMeshTriCount3db4;  // 0042fd8b-9f
                this_->rockMeshTriCount3db4++;
                topTriIdxB[x][z] = (int16_t)this_->rockMeshTriCount3db4;  // 0042fd98-a7
                this_->rockMeshTriCount3db4++;                           // 0042fe7b-7c
            } else if (this_->hexFlags4784[x][z] == 0) {                 // 0x0042fdcb-cc
                // no vertex: all four stay -1 (JZ 0x0042fe82)
            } else {
                int16_t v = (int16_t)this_->rockMeshVertCount3da8;       // 0x0042fdce-ddf
                botVertIdx[x][z] = v;                                   // 0042fdd7
                topVertIdx[x][z] = v;                                   // 0042fddf (SHARED id)
                this_->rockMeshVertCount3da8++;                          // 0x0042fde4-eb
                int32_t nDiagX = (x + 1) + ((z & 1) ? 0 : -1);           // 0042fdf1-fe0d
                uint32_t bRight = ((uint32_t)this_->hexFlags[x + 1][z] >> 16) & 1u; // 0042fdfb-e05
                uint32_t bDiag1 = ((uint32_t)this_->hexFlags[nDiagX][z + 1] >> 16) & 1u;    // 0042fe20-e34
                uint32_t bDiag2 = ((uint32_t)this_->hexFlags[nDiagX - 1][z + 1] >> 16) & 1u; // 0042fe27-e37
                if (bRight != 0 || bDiag1 != 0) {                        // 0x0042fe3a-58
                    topTriIdxA[x][z] = (int16_t)this_->rockMeshTriCount3db4;
                    this_->rockMeshTriCount3db4++;
                }
                if (bDiag1 != 0 || bDiag2 != 0) {                        // 0x0042fe5a-fe7c
                    topTriIdxB[x][z] = (int16_t)this_->rockMeshTriCount3db4;
                    this_->rockMeshTriCount3db4++;
                }
            }
        }
    }

    // Pass 2 (0x0042feb9-ff7d): BOTTOM vertices and side triangles, mirroring the
    // top triangle ids.
    for (int32_t x = 0; x < 32; ++x) {
        for (int32_t z = 0; z < 32; ++z) {
            if ((this_->hexFlags[x][z] & 0x10000) != 0) {                // 0x0042febb
                botVertIdx[x][z] = (int16_t)this_->rockMeshVertCount3da8; // 0042fec3-d0
                this_->rockMeshVertCount3da8++;
                botTriIdxA[x][z] = (int16_t)this_->rockMeshTriCount3db4;  // 0042fed8-df
                botTriIdxB[x][z] = (int16_t)(this_->rockMeshTriCount3db4 + 1); // 0042fefb-f02
                this_->rockMeshTriCount3db4 += 2;                        // 0042fee7-f5d
            } else if (this_->hexFlags4784[x][z] != 0) {                 // 0x0042ff0f-13
                if (topTriIdxA[x][z] != -1) {                            // 0x0042ff18
                    botTriIdxA[x][z] = (int16_t)this_->rockMeshTriCount3db4;
                    this_->rockMeshTriCount3db4++;
                }
                if (topTriIdxB[x][z] != -1) {                            // 0x0042ff3e
                    botTriIdxB[x][z] = (int16_t)this_->rockMeshTriCount3db4;
                    this_->rockMeshTriCount3db4++;
                }
            }
        }
    }

    // Buffers (0x0042ff83-30038), exact free/new order and sizes:
    Mem_Free(this_->rockMeshVerts3da4);                                  // 0x0042ff83-8a
    int32_t nVertCap = this_->rockMeshVertCount3da8 + 0x100;             // 0x0042ff98
    this_->rockMeshVerts3da4 = Mem_Alloc((size_t)(nVertCap << 5));       // 0x0042ff9e-ffb4
    this_->rockMeshVertCap3dac = nVertCap;                               // 0x0042ffba-c6
    memset((SRockMeshVertex *)this_->rockMeshVerts3da4 + this_->rockMeshVertCount3da8,
           0, 0x2000);                                                   // REP STOSD 0x800 42ffd0
    Mem_Free(this_->rockMeshNormals3db0);                                // 0x0042ffd2-d9
    this_->rockMeshNormals3db0 = Mem_Alloc((size_t)(this_->rockMeshVertCount3da8 * 12)); // ffe7-fff6
    Mem_Free(this_->rockMeshIndices3dbc);                                // 0x0042fffc-30003
    this_->rockMeshIndices3dbc =
        (uint16_t *)Mem_Alloc((size_t)((this_->rockMeshTriCount3db4 + 0x100) * 6)); // 30011-3002c
    this_->rockMeshBaseTri3db8 = this_->rockMeshTriCount3db4;            // 0x00430032

    // Pass 3 (0x0043003c-0579): vertex positions/colors/UVs + the 4 index blocks.
    // The four noise values + centerFactor live in FIXED frame slots (ESP+0x40/0x38/
    // 0x34/0x3c) computed inside the top-vertex branch and READ by the bottom-vertex
    // branch (the original reuses the slots); in this build sBotVert != -1 always
    // implies sTopVert != -1 (pass 1 gives mask cells a SHARED id, which the
    // sBot != sTop guard skips), so they are always fresh - declared per inner cell.
    // M140h-4 (this session, asm slices 0x0043003c-0x004303e2 read op-by-op): the 1998 body
    // keeps EVERY x87 chain in the 80-bit stack registers and rounds ONCE, at the FSTP of the
    // store; only the four noise samples and the center factor are FSTP'd to frame slots and
    // reloaded as floats (0x004300fc/0x00430142/0x0043015a/0x00430180), and the vertex z base
    // goes through the [ESP+0x1c] slot too (0x004301f8 FSTP, 0x00430212 FADD [ESP+0x1c]).
    // The x base does NOT: 0x004301bf / 0x004302f6 `FLD ST1` copies the RAW (row*2.51 +
    // (z&1)*W - W*32) - a cancelling subtraction - and 0x004301d7 / 0x00430314 `FADD ST0,ST3`
    // adds THAT, rounding only at the 0x004301de / 0x00430320 FSTP [EAX]. The L0 noise sample is
    // never stored either: the FILD at 0x004300a9 and FMUL [0x0053bd84] at 0x004300d4 leave it in
    // ST as a live value through the whole cell (x87expr reports stack depth 1 at 0x00430252),
    // and the y store at 0x00430280 consumes it. So fNoiseTopY and both x bases are `ld`
    // (80-bit) here, everything else that the asm rounds to a slot stays `float`.
    ld fNoiseTopY = 0.0L;                       // 0x0043006e-0x004300d4, raw (x2^-8: exact)
    float fNoiseBotY = 0.0f, fNoiseX = 0.0f, fNoiseZ = 0.0f;   // slot-rounded (FSTP above)
    float fCenterFactor = 0.0f;                                // FSTP [ESP+0x3c] 0x00430180
    for (int32_t x = 0; x < 32; ++x) {
        for (int32_t z = 0; z < 32; ++z) {
            fNoiseTopY = 0.0L; fNoiseBotY = 0.0f; fNoiseX = 0.0f; fNoiseZ = 0.0f;
            fCenterFactor = 0.0f;
            int16_t sTopVert = topVertIdx[x][z];
            if (sTopVert != -1) {                                        // 0x0043005c
                // Noise samples, layer (0x1b24 + 0x1C*L): pixel = scanlines[offY+z][offX+x]
                SWorldNoiseContext *pNoise = (SWorldNoiseContext *)g_pUiLayoutData_5b1a5c; // 0x00430069: contents of 0x5b1a5c, typed view (was local g_pWorldNoiseContext_5b1a5c)
                fNoiseTopY = (ld)(uint32_t)pNoise->aLayers[0].pBitmap->ppScanlines
                                 [pNoise->aLayers[0].nOffsetY + z][pNoise->aLayers[0].nOffsetX + x]
                             * (ld)g_fOneOver256_53bd84;                 // L0 0x004300a9-0x004300d4
                                                         // (FILD, FMUL [0x0053bd84]: NO FSTP - the
                                                         // value lives in ST through the cell and
                                                         // is consumed by the y store 0x00430280)
                fNoiseBotY = (float)pNoise->aLayers[3].pBitmap->ppScanlines
                                 [pNoise->aLayers[3].nOffsetY + z][pNoise->aLayers[3].nOffsetX + x]
                             * g_fOneOver256_53bd84;                     // L3 0x0043008e-300e8
                fNoiseX = (float)pNoise->aLayers[1].pBitmap->ppScanlines
                              [pNoise->aLayers[1].nOffsetY + z][pNoise->aLayers[1].nOffsetX + x]
                          * g_fOneOver128_53bd88 - g_fOne_53bd80;        // L1 0x004300b9-30142
                fNoiseZ = (float)pNoise->aLayers[2].pBitmap->ppScanlines
                              [pNoise->aLayers[2].nOffsetY + z][pNoise->aLayers[2].nOffsetX + x]
                          * g_fOneOver128_53bd88 - g_fOne_53bd80;        // L2 0x004300f2-3015a
                // 0x0043015e-0x00430180: FLD radius, FSUB [EAX+0x5bc4f0], FDIV [ESI+0x1c18],
                // FLD radius, FMUL [0x0053bd8c], FMULP, FSTP [ESP+0x3c]: ONE rounding, at the
                // slot store (both factor groups stay raw; their order is commutative).
                fCenterFactor = (float)((((ld)this_->radius
                                          - (ld)g_afHexCenterDistGrid_5bc4f0[x][z])
                                         / (ld)this_->radius)
                                        * ((ld)this_->radius
                                           * (ld)g_fOneTwentieth_53bd8c));

                SRockMeshVertex *pV =
                    (SRockMeshVertex *)this_->rockMeshVerts3da4 + sTopVert; // 004301ae-bd
                // 0x00430184-0x004301b7 (FILD x, FILD (z&1), three FMULs, FADDP ST2, FSUBP):
                // the grid base is a RAW 80-bit value. 0x004301bf `FLD ST1` copies that raw
                // value, the 0x004301c7 FSTP [EAX] only stores its rounded first version, and
                // the 0x004301d7 `FADD ST0,ST3` adds the RAW copy again, rounding once at the
                // 0x004301de FSTP [EAX]. M140h-4: keeping this base as a float cost 1 ulp on
                // every x, and the rock-mesh cross products amplify that (replay 1491).
                ld fBaseX = ((ld)x * (ld)g_fHexColStep_53bd30
                             + (ld)(z & 1) * (ld)g_fHexHalfWidth_574ca0)
                            - ((ld)g_fHexHalfWidth_574ca0 * (ld)g_fThirtyTwo_53bd74); // 430184-1b7
                pV->x = (float)((ld)fNoiseX * (ld)g_fRockJitterXZScale_589ab8
                                + fBaseX);                   // FMUL 0x004301cb, FADD 0x004301d7
                // The z base DOES go through a frame slot, unlike the x base: 0x004301e0-0x1f8
                // FSTP [ESP+0x1c] (and MOV [EAX+8] at 0x004301fc-200 stores that rounded copy),
                // reloaded by the FADD [ESP+0x1c] at 0x00430212 -> a rounded float here.
                float fBaseZ = (float)(((ld)g_fHexHalfDepth_574c7c * (ld)g_fThirtyTwo_53bd74)
                                       - ((ld)z * (ld)g_fHexRowStepZ_574cf4)); // 0x004301e0-1f8
                pV->specular = 0xFF000000u;                              // 0x0043020b
                pV->z = (float)((ld)fNoiseZ * (ld)g_fRockJitterXZScale_589ab8
                                + (ld)fBaseZ);                // FMUL 0x00430205, FADD 0x00430212
                // tu/tv read the ROUNDED stored x/z back from memory (0x00430223 / 0x00430239
                // `FDIVR dword ptr [EAX]` / `[EAX+8]`); the divisor is built in ST (FLD c;
                // FADD ST0,ST0) and the FSUB + FSTP round the quotient only at the store.
                pV->tu = (float)((ld)pV->x
                                 / ((ld)g_fHexColStep_53bd30 + (ld)g_fHexColStep_53bd30)
                                 - (ld)g_fNegHalf_53bd94);               // 0x0043021b-22b
                pV->dwReserved = 0;                                      // 0x00430236
                pV->tv = (float)((ld)pV->z
                                 / ((ld)g_fHexRowStepZ_574cf4 + (ld)g_fHexRowStepZ_574cf4)
                                 - (ld)g_fNegPoint33_53bd98);            // 0x0043022e-242
                int32_t uCell = this_->hexFlags[x][z];                   // 0x00430245
                if ((uCell & 0x10000) != 0 && (uCell & 0x100000) != 0) { // 0x0043024c-5a
                    pV->y = (float)(fNoiseTopY * (ld)g_fRockTopCraterNoiseScale_589ab4
                                    + (ld)g_fRockTopCraterBaseY_589ab0); // FMUL 0x0043025c, FADD
                                    // 0x00430262, one FSTP [EAX+4] at 0x00430280 (both branches)
                    pV->color = 0x00000000u;                             // 0x00430268
                } else {
                    pV->y = (float)(fNoiseTopY * (ld)g_fRockTopDefaultNoiseScale_589aac
                                    + (ld)g_fRockTopDefaultBaseY_589aa8); // 0x0043026d-73, 0x280
                    pV->color = 0x00FFFFFFu;                             // 0x00430279
                }
            }

            int16_t sBotVert = botVertIdx[x][z];                         // 0x00430283-95
            if (sBotVert != -1 && sBotVert != sTopVert) {                // 0x00430292-9f (skip SHARED)
                SRockMeshVertex *pV =
                    (SRockMeshVertex *)this_->rockMeshVerts3da4 + sBotVert; // 004302eb-f4
                // Same raw-80-bit grid base as the top branch: 0x004302bb-0x004302ee FILD/FMUL/
                // FADDP/FSUBP, 0x004302f6 `FLD ST1` keeps the raw value, 0x00430300 FSTP [EDI]
                // stores only the rounded copy, 0x00430314 `FADD ST0,ST3` adds the RAW one and
                // the 0x00430320 FSTP [EDI] is the single rounding of the sum (M140h-4).
                ld fBaseX = ((ld)x * (ld)g_fHexColStep_53bd30
                             + (ld)(z & 1) * (ld)g_fHexHalfWidth_574ca0)
                            - ((ld)g_fHexHalfWidth_574ca0 * (ld)g_fThirtyTwo_53bd74); // 4302bb-2ee
                pV->x = (float)((ld)fNoiseZ * (ld)g_fRockJitterXZScale_589ab8
                                + fBaseX);                   // FMUL 0x00430304, FADD 0x00430314
                                                           // (CROSS: the L2 noise feeds x here)
                float fEdge = edgeDistFactor[x][z];                      // LEA 0x004302b4
                // 0x004302f8-0x0043035e: one x87 chain, ONE rounding at the 0x0043035e FSTP.
                // u = 1-fEdge (FSUB [EAX] 0x0043030c), *a9a0 (0x324), 1-that (FSUBR [0x0053bd80]
                // 0x334), *fNoiseBotY ([ESP+0x40] 0x344), *a9c (0x348); the second product
                // a9a4*fEdge (FLD 0x32a, FMUL [EAX] 0x330) is ADDED first (FADDP 0x350), then
                // fCenterFactor*a98 (FMUL 0x33c, FADDP ST3 0x354), and 0x358 `FSUBR
                // dword ptr [0x00589a94]` = baseY - sum. fEdge/fCenterFactor/fNoiseBotY are all
                // memory (slot) loads, i.e. already-rounded floats - the chain between them is
                // raw.
                pV->y = (float)((ld)g_fRockBottomBaseY_589a94
                      - ((((ld)g_fOne_53bd80
                          - ((ld)g_fOne_53bd80 - (ld)fEdge) * (ld)g_fRockBottomEdgeBlend_589aa0)
                          * (ld)fNoiseBotY * (ld)g_fRockBottomNoiseScale_589a9c
                          + (ld)g_fRockBottomEdgeDepth_589aa4 * (ld)fEdge)
                         + (ld)fCenterFactor * (ld)g_fRockBottomCenterScale_589a98)); // 4302f8-35e
                // The bottom z base also goes through the [ESP+0x1c] slot (FSTP 0x00430377, MOV
                // [EDI+8] 0x0043037b-7f, FADD [ESP+0x1c] 0x00430388) -> rounded float; only the
                // noise product stays raw until the 0x0043038c FSTP.
                float fBaseZ = (float)(((ld)g_fHexHalfDepth_574c7c * (ld)g_fThirtyTwo_53bd74)
                                       - ((ld)z * (ld)g_fHexRowStepZ_574cf4)); // 0x00430361-377
                pV->specular = 0xFF000000u;                              // 0x00430396
                pV->z = (float)((ld)fNoiseX * (ld)g_fRockJitterXZScale_589ab8
                                + (ld)fBaseZ);                  // FMUL 0x00430382, FADD 0x00430388
                                                           // (CROSS: the L1 noise feeds z here)
                uint32_t uShade = (((uint32_t)Crt_Rand() & 0x1Fu) + 0x40u) & 0xFFu; // 00430391-3a3
                pV->color = (uShade << 16) | (uShade << 8) | uShade;     // 0x004303a8-3b4
                pV->dwReserved = 0;                                      // 0x004303d2
                // FDIVR [EDI] / FDIVR [EDI+8] at 0x004303bf / 0x004303ca read the ROUNDED stored
                // x/z back; the FSUB + FSTP round the quotient only at the store.
                pV->tu = (float)((ld)pV->x
                                 / ((ld)g_fHexColStep_53bd30 + (ld)g_fHexColStep_53bd30)
                                 - (ld)g_fNegHalf_53bd94);               // 0x004303b7-3c7
                pV->tv = (float)((ld)pV->z
                                 / ((ld)g_fHexRowStepZ_574cf4 + (ld)g_fHexRowStepZ_574cf4)
                                 - (ld)g_fNegPoint33_53bd98);            // 0x004303ca-3e2
            }

            // Triangle index blocks (0x004303e5-0x00430551), verified op-by-op.
            if (topTriIdxA[x][z] != -1) {                                // 0x004303e5
                uint16_t *pTri = &this_->rockMeshIndices3dbc[(int32_t)topTriIdxA[x][z] * 3];
                pTri[0] = (uint16_t)sTopVert;                            // 0x0043040a
                pTri[1] = (uint16_t)topVertIdx[x + 1][z];                // 0x00430419
                pTri[2] = (uint16_t)topVertIdx[(x + 1) + ((z & 1) ? 0 : -1)][z + 1]; // 0x00430433
            }
            if (botTriIdxA[x][z] != -1) {                                // 0x00430437
                uint16_t *pTri = &this_->rockMeshIndices3dbc[(int32_t)botTriIdxA[x][z] * 3];
                pTri[0] = (uint16_t)sBotVert;                            // 0x0043045c
                pTri[2] = (uint16_t)botVertIdx[x + 1][z];                // 0x0043046e (SWAPPED)
                pTri[1] = (uint16_t)botVertIdx[(x + 1) + ((z & 1) ? 0 : -1)][z + 1]; // 0x0043048b
            }
            if (topTriIdxB[x][z] != -1) {                                // 0x0043048f
                uint16_t *pTri = &this_->rockMeshIndices3dbc[(int32_t)topTriIdxB[x][z] * 3];
                int32_t nx = x + ((z & 1) ? 1 : 0), nz = z + 1;
                pTri[0] = (uint16_t)sTopVert;                            // 0x004304b6
                pTri[1] = (uint16_t)topVertIdx[nx][nz];                  // 0x004304dc
                pTri[2] = (uint16_t)topVertIdx[nx - 1][nz];              // 0x004304e9
            }
            if (botTriIdxB[x][z] != -1) {                                // 0x004304ed
                uint16_t *pTri = &this_->rockMeshIndices3dbc[(int32_t)botTriIdxB[x][z] * 3];
                int32_t nx = x + ((z & 1) ? 1 : 0), nz = z + 1;
                pTri[0] = (uint16_t)sBotVert;                            // 0x00430514
                pTri[2] = (uint16_t)botVertIdx[nx][nz];                  // 0x0043053d
                pTri[1] = (uint16_t)botVertIdx[nx - 1][nz];              // 0x0043054d
            }
        }
    }

    CFortress_ComputeRockMeshVertexNormals(this_);                      // 0x00430585 (normals)
}
RE_REPLACE_SIG(0x0042fc00, CFortress_Generate3DRockMesh, "fortress.cpp", "b834400000");

// ============================================================================
// I109 chunk 1 (M095a, session 553): rock-mesh normals + lighting, bounding
// radius/box, the rebuild entry points and the ramming collision-zone sweep.
// Prepared by AI Studio P095a/P095b/P095c; every body re-checked against asm
// THIS session (fnctx --no-c: 0x004305a0/0x00430a40/0x00430a80/0x00430bd0/
// 0x00430c40/0x00430e00; Ghidra read_memory 0x004305a0 len 2304 covers the
// 0x004308a0/0x004308f0 bodies; Ghidra disassemble_function confirmed the
// `FXCH ST2` at 0x004310fa that the strat_all.asm export misprints as FXCH -
// the e00 loop tail IS the plain DDA update the reply wrote).
// TESTABLE (self-tested): 0x004308a0, 0x004308f0, 0x00430a80, 0x00430e00.
// NOT TESTABLE (CRT heap / live fortress list / net proxy + D3D shadow /
// unmocked mesh rebuilds): 0x004305a0, 0x00430a40, 0x00430bd0, 0x00430c40.
// Constants: Ghidra read_memory 0x0053bd28 len 160, 0x0053bda0 len 40,
// 0x00546400 len 12 THIS session: [0x0053bd64]=-1.0f (odd-row x shift),
// [0x0053bdb0]=-0.7071068f, [0x0053bdb4]=0.7f, [0x0053bdb8]=-0.7f,
// [0x0053bda0]=0.0 dbl, [0x0053bda8]=1.0 dbl, [0x0053bdc0]=-255.0 dbl,
// [0x00546400/04/08] = 0x00000000/0x3f800000/0x00000000 (default normal +Y,
// stored as RAW dwords at 0x00430800-821).
// ----------------------------------------------------------------------------
#define g_adwDefaultNormal_546400      ((const uint32_t *)(uintptr_t)0x00546400u)
// ASCII hex-map log strings (Ghidra function-strings dump of 0x00430c40):
#define g_szBuildFortHdr_546678        ((const char *)(uintptr_t)0x00546678u) // "Build Fortress - fort %s index %d\n"
#define g_szHexMapTicks_546634         ((const char *)(uintptr_t)0x00546634u) // "    0 0 0 ... 3 3\n" (col tens)
#define g_szHexMapTicks2_5465f0        ((const char *)(uintptr_t)0x005465f0u) // "    0 1 2 ... 0 1\n" (col ones)
#define g_szHexRowHdrOdd_5465e8        ((const char *)(uintptr_t)0x005465e8u) // " %02d   |" (odd col)
#define g_szHexRowHdrEven_5465e0       ((const char *)(uintptr_t)0x005465e0u) // " %02d  |" (even col)
#define g_szHexCellSet_5465dc          ((const char *)(uintptr_t)0x005465dcu) // cell with 0x10000
#define g_szHexCellClr_5465d8          ((const char *)(uintptr_t)0x005465d8u) // cell without
#define g_szHexRowTailOdd_5465d0       ((const char *)(uintptr_t)0x005465d0u) // " | %02d\n" (odd col)
#define g_szHexRowTailEven_5465c8      ((const char *)(uintptr_t)0x005465c8u) // " %02d\n" (even col)
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // CALL 0x00430cc7/0x00430d47; caller pops ADD ESP,0xc
#define CNetEntityProxy_SendOpcode_20  RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pProxy), 0x004025b0) // REBUILT net_sync.cpp:1540, RET 0
// CFortress_MarkRammingHexRecursive 0x00431190 was an RE_FUNC placeholder in s553;
// the body is now rebuilt in this TU (I109 chunk 2), forward decl for same-TU callers:
void __attribute__((thiscall)) CFortress_MarkRammingHexRecursive(CFortress *this_, int32_t x, int32_t z, int32_t mode); // RET 0xc (PUSH 3 at 0x0043103d-3f, no ADD ESP)
#define CFortressShadowRenderer_InitAndBuildExecuteBuffer                   RE_FUNC(void (__attribute__((thiscall)) *)(void *pShadow, int32_t a, int32_t b), 0x004d1ab0) // RET 8 (PUSH 2 0x00430de6-e7, no ADD ESP)
// I109 chunk 2 (session 554): alert thresholds read by 0x00431470 (read_memory
// 0x005464a0 len 16 THIS session: 120, 120, [0x005464a8]=300 = g_nSyncPriority,
// [0x005464ac]=2000; .data, runtime-writable like the other 5464xx ints).
// 0x0049d3c0: REBUILT in world.cpp:22968 (canonical name, M082/I94); called HERE
// at the original address (patched jmp). thiscall + (hexX, hexY, damage,
// damageType, slotDword), RET 0x14 (world.cpp:22786-91, fnctx this session),
// EAX = the accumulator carry re-read at 0x0043158a.
#define CFortress_ApplyDamageToHexRecursive RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *this_, int32_t hexX, int32_t hexY, int32_t damage, int32_t damageType, uint32_t slotDword), 0x0049d3c0)
// 0x004d31e0 / 0x004d3350: REBUILT in explore_render.cpp:1341/1394; called here at
// the original addresses. fastcall ECX/EDX + stack tail (MinGW fastcall, proven by
// the 300-case Euler self-tests in st_explore_render.cpp): YXZ (pos, ang, out)
// RET 4; UniformScale (pos, rot, stack: scale float, out) RET 8.
#define Euler_ToMatrixYXZ              RE_FUNC(float *(__attribute__((fastcall)) *)(const float *pos, const float *ang, float *out), 0x004d31e0)
#define Euler_UniformScale             RE_FUNC(float *(__attribute__((fastcall)) *)(const float *pos, const float *rot, float scale, float *out), 0x004d3350)

void __attribute__((thiscall)) CFortress_ExtractLightVectorsFromMatrix(CFortress *this_, const float *pMat, float *pOutPrimary, float *pOutSecondary);

// ----------------------------------------------------------------------------
// 0x004305a0 CFortress_ComputeRockMeshVertexNormals (__thiscall ECX=this, bare
// RET 0x0043089f). Pass 1: per triangle, face normal = cross of (v0-v1) and
// (v2-v1) (component order per the reply/audit; FMUL/FSUBP chain 0x0043068c-
// 0x00430710; FSTP store order y,x,z at 0x004306f2/0x004306fd/0x00430710);
// length = FSQRT of (component80 x rounded-copy) squares (0x00430700-0x00430714),
// skip the divide when len == 0 OR unordered (FCOMP dbl0 + TEST AH,0x40 JNZ
// 0x00430745); the FDIV uses the FLOAT len slot copy [ESP+0x18].
// Pass 2: sums face normals over all triangles referencing the vertex (u16
// index compares, hit count at [ESP+0x18]); hitCount == 0 stores the RAW
// dwords at 0x00546400 (default normal +Y), else len = FSQRT of the 80-bit
// sums' squares, invLen = FDIVR dbl 1.0 / len (0x00430846), one rounding per
// component store (FSTP 0x0043085a-6f). CRT_malloc/Mem_Free -> NOT TESTABLE.
void __attribute__((thiscall)) CFortress_ComputeRockMeshVertexNormals(CFortress *this_)
{
    int32_t nTri = this_->rockMeshTriCount3db4;                       // 0x004305a7
    float *pFace = (float *)CRT_malloc((size_t)(nTri * 12));          // 0x004305b1-5c0
    if (pFace == NULL) {                                              // JZ 0x0043089a at 0x004305c8:
        return;                                                       //  skips pass 2 AND the free
    }
    if (nTri > 0) {                                                   // 0x004305d0 JLE -> 0x0043076c
        for (int32_t t = 0; t < nTri; t++) {                          // loop 0x004305e5..0x0043075e
            const SRockMeshVertex *pVerts =
                (const SRockMeshVertex *)this_->rockMeshVerts3da4;    // reload 0x004305eb
            const uint16_t *pIdx = this_->rockMeshIndices3dbc;        // reload 0x004305e5
            const SRockMeshVertex *v0 = &pVerts[pIdx[t * 3 + 0]];     // MOV BX 0x004305f9
            const SRockMeshVertex *v1 = &pVerts[pIdx[t * 3 + 1]];     // MOV SI 0x004305fc
            const SRockMeshVertex *v2 = &pVerts[pIdx[t * 3 + 2]];     // MOV BP 0x00430600
            ld d2x80 = (ld)v2->x - (ld)v1->x, d2y80 = (ld)v2->y - (ld)v1->y, d2z80 = (ld)v2->z - (ld)v1->z;
            float d0x = v0->x - v1->x, d0y = v0->y - v1->y, d0z = v0->z - v1->z;
            float d2x = (float)d2x80, d2y = (float)d2y80, d2z = (float)d2z80;
            // M140i-5 (closes Q62): vertex roles and per-product rounding settled THIS
            // session from raw asm (decomp/strat_all.asm line 63556..) + x87expr:
            // 004305f9-00430600 MOV BX,[EDX] = index0 -> [EBX+EAX] = V0, MOV SI,
            // [EDX+2] = index1 -> [ESI] = V1, MOV BP,[EDX+4] = index2 = the dword-
            // copied V2. BOTH edges are rounded to slots: e0 = V0-V1 at 0043065a/
            // 00430665/004306a8 (FSTP [ESP+0x38/0x3c/0x40]) and e2 = V2-V1 at
            // 0043068e/00430698/0043069e (FST [ESP+0x2c/0x30/0x34]). x87expr per face
            // component (face = cross(e2, e0): x -> [ECX-8], y -> [ECX-4] at 004306f2,
            // z -> [ECX] at 00430710):
            //   004306e2 x = (e2y_r * e0z_r) - (e2z_r * e0y_r)    all operands ROUNDED
            //   004306f2 y = (e2z_80 * e0x_r) - (e2x_80 * e0z_r)  e2 operands UNROUNDED
            //   00430700 z = (e2x_r * e0y_r) - (e2y_80 * e0x_r)   1st product rounded,
            //                                                       2nd product raw reg
            ld nx = (ld)d2y * (ld)d0z - (ld)d0y * (ld)d2z;            // all rounded (x)
            ld ny = d2z80 * (ld)d0x - (ld)d0z * d2x80;                // e2 raw (y) 0x004306a2-0x004306d8
            ld nz = (ld)d2x * (ld)d0y - (ld)d0x * d2y80;              // d2x rounded, d2y raw (z)
            float fx = (float)nx, fy = (float)ny, fz = (float)nz;     // the FSTP'd rounded copies
            pFace[t*3+1] = fy;                                        // y first 0x004306f2,
            pFace[t*3+0] = fx;                                        // x via slot+MOV 0x004306fd,
            pFace[t*3+2] = fz;                                        // z last 0x00430710
            ld len80 = x87_fsqrt((ny * ny + nz * (ld)fz) + nx * (ld)fx); // 0x004306dc FMUL ST4 (ny*ny 80-bit)
            float lenF = (float)len80;                                // FST [ESP+0x18] 0x0043071a
            if (!x87_c3(len80, 0.0L)) {                               // FCOMP dbl0, TEST AH,0x40
                pFace[t*3+0] = (float)((ld)pFace[t*3+0] / (ld)lenF);  // FDIV float len slot
                pFace[t*3+1] = (float)(ny / (ld)lenF);                // 0x004306de FLD ST4 + 0x00430732 FDIV
                pFace[t*3+2] = (float)((ld)pFace[t*3+2] / (ld)lenF);
            }
        }
    }
    // Pass 2 (0x0043076c-0x00430889): the original RE-READS [EDI+0x3da8] at every
    // loop tail (0x00430879 MOV EDX,[EDI+0x3da8]; INC ESI 0x0043087f; CMP ESI,EDX
    // 0x00430883; JL 0x00430782) and reloads the +0x3db0 base per store in the
    // nHits!=0 path (MOV EDX,[EDI+0x3db0] at 0x0043083c, 0x0043085d, 0x00430869).
    // The store stream CAN alias the object itself (rockMeshNormals3db0 pointing
    // back into the CFortress, diff_emulate repro 2026-11-18: the nVert dword at
    // +0x3da8 gets overwritten by a pass-2 store, the original's live re-read then
    // ENDS the loop; a hoisted bound keeps writing, later faults through the
    // clobbered base). ESI = vertex index (loop counter), byte offset EAX
    // ([ESP+0x20], +0xc at 0x00430880) = store displacement: ADD EDX,EAX
    // 0x00430806 / FSTP [EAX + EDX] 0x0043085a/65/6f.
    if (this_->rockMeshVertCount3da8 > 0) {                           // 0x0043076c-76
        int32_t off = 0;                                              // 0x0043077c-7e
        for (int32_t vi = 0; ; vi++) {                                // 0x00430782
            ld sumX = 0.0L, sumY = 0.0L, sumZ = 0.0L;                 // 3 FLD [0x0053bd3c] 0x00430782-8e
            int32_t nHits = 0;
            if (nTri > 0) {                                           // 0x00430794 TEST EBX
                const uint16_t *pIdx = this_->rockMeshIndices3dbc;    // 0x004307a0
                for (int32_t t = 0; t < nTri; t++) {                  // loop 0x004307ab..0x004307e8
                    if ((int32_t)pIdx[t*3+0] == vi || (int32_t)pIdx[t*3+1] == vi
                        || (int32_t)pIdx[t*3+2] == vi) {              // CMP chain 0x004307ad-0x004307c6
                        sumX = sumX + (ld)pFace[t*3+0];               // FADD chain into the
                        sumY = sumY + (ld)pFace[t*3+1];               //  80-bit stack sums
                        sumZ = sumZ + (ld)pFace[t*3+2];
                        nHits++;                                      // [ESP+0x18]
                    }
                }
            }
            if (nHits == 0) {                                         // 0x004307f6-78
                uint32_t *pOut = (uint32_t *)((char *)this_->rockMeshNormals3db0 + off); // 0x004307fa/806
                pOut[0] = g_adwDefaultNormal_546400[0];               // RAW dword stores from
                pOut[1] = g_adwDefaultNormal_546400[1];               // 0x00546400/04/08 (no FP
                pOut[2] = g_adwDefaultNormal_546400[2];               //  round -> keeps sNaN bits)
            } else {
                uint32_t *pOut = (uint32_t *)((char *)this_->rockMeshNormals3db0 + off); // 0x0043083c
                ld invLen = (ld)g_dOne_53bda8
                          / x87_fsqrt(sumZ * sumZ + (sumY * sumY + sumX * sumX)); // FSQRT+FDIVR dbl
                // x87expr: 0043085a [EAX+EDX*1]:float = (g_0053bda8:dbl / sqrt(sq sums)) * in3,
                // 00430865 the same * in4 at +4, 0043086f * in5 at +8 (one rounding per store).
                pOut[0] = f2u((float)(invLen * sumX));                // FSTP 0x0043085a [EAX+EDX]
                pOut = (uint32_t *)((char *)this_->rockMeshNormals3db0 + off); // reload 0x0043085d
                pOut[1] = f2u((float)(invLen * sumY));                // FSTP 0x00430865
                pOut = (uint32_t *)((char *)this_->rockMeshNormals3db0 + off); // reload 0x00430869
                pOut[2] = f2u((float)(invLen * sumZ));                // FSTP 0x0043086f
            }
            off += 12;                                                // 0x00430880 ADD EAX,0xc
            if (!(vi + 1 < this_->rockMeshVertCount3da8)) break;      // 0x00430879-89 LIVE re-read
        }
    }
    Mem_Free(pFace);                                                  // 0x0043088f-895
}
RE_REPLACE_SIG(0x004305a0, CFortress_ComputeRockMeshVertexNormals, "fortress.cpp", "83ec585357");

// ----------------------------------------------------------------------------
// 0x004308a0 CFortress_ExtractLightVectorsFromMatrix (__thiscall, RET 0xc at
// 0x004308e8). ECX is not read by the callee (overwritten with pOutPrimary at
// 0x004308a4; caller sets ECX=ESI at 0x00430913). Primary light = matrix
// columns (raw dword copies of +0x04/+0x14/+0x24); secondary = column sums
// (m0+m1, m4+m5, m9+m8) x [0x0053bdb0] (80-bit FADD/FMUL chain, one rounding
// at the FSTP). Matrix is column-major float[16] at fortress +0x2c.
// SELF-TESTED (0x004308a0 in src/selftest/st_fortress.cpp).
void __attribute__((thiscall)) CFortress_ExtractLightVectorsFromMatrix(CFortress *this_, const float *pMat, float *pOutPrimary, float *pOutSecondary)
{
    (void)this_;
    // RAW dword copies: the asm is MOV EDX/ECX/EAX,[+0x04]/[+0x14]/[+0x24] then
    // MOV [ECX+..] (0x004308a1-ad), so a signalling NaN in the matrix reaches the
    // output with its bits intact. A C float assignment runs it through the FPU
    // and quiets it - the self-test caught exactly that (case 8 of 100:
    // original 0x7f84496a vs rebuilt 0x7fc4496a).
    const uint32_t *pMW = reinterpret_cast<const uint32_t *>(pMat);
    uint32_t *pPW = reinterpret_cast<uint32_t *>(pOutPrimary);
    pPW[0] = pMW[1];                                                  // +0x04
    pPW[1] = pMW[5];                                                  // +0x14
    pPW[2] = pMW[9];                                                  // +0x24
    pOutSecondary[0] = (float)(((ld)pMat[0] + (ld)pMat[1]) * (ld)g_fNegInvSqrt2_53bdb0); // 0x004308b3
    pOutSecondary[1] = (float)(((ld)pMat[4] + (ld)pMat[5]) * (ld)g_fNegInvSqrt2_53bdb0); // 0x004308cc
    pOutSecondary[2] = (float)(((ld)pMat[9] + (ld)pMat[8]) * (ld)g_fNegInvSqrt2_53bdb0); // +0x24/+0x20
}
RE_REPLACE_SIG(0x004308a0, CFortress_ExtractLightVectorsFromMatrix, "fortress.cpp", "8b4424048b");

// ----------------------------------------------------------------------------
// 0x004308f0 CFortress_UpdateRockMeshVertexLighting (__thiscall ECX=this, bare
// RET 0x00430a37). Guards verts NULL (0x004308f7-ff); light dirs from
// CFortress_ExtractLightVectorsFromMatrix(this, this+0x2c, &[ESP+0x10],
// &[ESP+0x1c]) at 0x00430905-15; per vertex (count re-read every iteration
// 0x00430a1b). Stack walk of 0x00430930-0x00430984 (THIS session): the two
// dots share one interleaved FPU dance; dot1 = (L1x*nx + L1z*nz) + L1y*ny and
// dot2 = (L2x*nx + L2z*nz) + L2y*ny (FADDP order x+z then +y; float products
// are exact in 80-bit); FLD ST2 at 0x0043096b copies RAW dot1 for the FCOMP
// against DBL 0.0 at 0x0043096d, and the FXCH + FSTP pair at 0x00430980/84
// stores the FLOAT dot2 copy to [ESP+0x10]. Then:
//   clamp1: dot1 <= 0 OR unordered -> dot1 = 0.0f (TEST AH,0x41 JNZ takes the
//     FLD [0x0053bd3c] branch - NaN lands on ZERO, which C's <= does not);
//   clamp2: when f2 > 0.0f: dot1 -= f2 * -0.7f ([0x0053bdb8] -> ADD) using the
//     stored FLOAT dot2 copy for condition and product (0x0043099d-0x004309b8);
//   final FCOM 0.0f: C3 (== 0 OR unordered) -> flat 0x00404040 (0x004309cf);
//   else gray = 0x40 - ftol(dot1 * dbl[0x0053bdc0]), default 0xff, CL stored
//   when 0x40-nDelta <= 0xff (CMP/JG 0x004309f0), packed R=G=B (SHL/OR chain).
// Corrections vs prep P095a: prep's clamp1 `<= g_dZeroDouble` misses the NaN
// path (original zeroes on NaN); prep's final `fDot1 == 0` test misses the
// NaN -> 0x404040 path. The dot2 condition/multiplicand matches the reply.
// SELF-TESTED (0x004308f0).
void __attribute__((thiscall)) CFortress_UpdateRockMeshVertexLighting(CFortress *this_)
{
    if (this_->rockMeshVerts3da4 == NULL) {                           // 0x004308f7-8ff JZ 0x00430a32
        return;
    }
    float lightPri[3], lightSec[3];                                   // ESP+0x10 / ESP+0x1c
    CFortress_ExtractLightVectorsFromMatrix(this_, this_->matrix, lightPri, lightSec); // 0x00430915
    uint8_t *pVerts = (uint8_t *)this_->rockMeshVerts3da4;
    for (int32_t i = 0; i < this_->rockMeshVertCount3da8; i++) {      // count re-read 0x00430a1b
        const float *pN = (const float *)this_->rockMeshNormals3db0 + (size_t)i * 3; // 0x00430930
        ld dot1 = (ld)lightPri[0] * (ld)pN[0]
                + (ld)lightPri[2] * (ld)pN[2]
                + (ld)lightPri[1] * (ld)pN[1];                        // FADDP (x+z)+y 0x00430936-52
        ld dot2 = (ld)lightSec[0] * (ld)pN[0]
                + (ld)lightSec[2] * (ld)pN[2]
                + (ld)lightSec[1] * (ld)pN[1];                        // 0x00430954-7e
        float f2 = (float)dot2;                                       // FSTP [ESP+0x10] 0x00430984
        if (!(dot1 > 0.0L)) {                                         // FCOMP dbl0 + TEST AH,0x41
            dot1 = 0.0L;                                              // FSTP ST0; FLD [0x0053bd3c]
        } else {
            dot1 = dot1 * (ld)g_fLightWeight1_53bdb4;                 // FMUL [0x0053bdb4] 0x0043098d
        }
        if (f2 > 0.0f) {                                              // FCOMP on the stored copy
            dot1 = dot1 - (ld)f2 * (ld)g_fLightWeight2_53bdb8;        // FMUL + FSUBP 0x004309ae-b8
        }
        uint32_t *pColor = (uint32_t *)(pVerts + (size_t)i * 0x20 + 0x10); // [3da4] reload +0x10
        if (x87_c3(dot1, 0.0L)) {                                     // FCOM 0.0f + TEST AH,0x40,
            *pColor = 0x00404040u;                                    // C3 (eq OR NaN) 0x004309c5-cf
        } else {
            int32_t nDelta = x87_ftol(dot1 * (ld)g_dShadeScale_53bdc0); // FMUL qword + ftol 0x004309d9
            uint8_t uGray = 0xff;                                     // MOV byte [ESP+0x14],0xff
            int32_t nShade = 0x40 - nDelta;                           // MOV ECX,0x40; SUB ECX,EAX
            if (nShade <= 0xff) {                                     // CMP ECX,0xff; JG skip
                uGray = (uint8_t)nShade;                              // MOV [ESP+0x14],CL
            }
            uint32_t u = (uint32_t)uGray;                             // AND 0xff then SHL/OR x2
            *pColor = ((u << 8 | u) << 8) | u;                        // 0x00430a05-0x00430a17
        }
    }
}
RE_REPLACE_SIG(0x004308f0, CFortress_UpdateRockMeshVertexLighting, "fortress.cpp", "83ec205556");

// ----------------------------------------------------------------------------
// 0x00430a40 Fortress_RebuildAllActiveMeshes (__cdecl, bare RET). Walks the
// active fortress list [0x00574c80] (+0x00 next). QUIRK (V095 row + asm
// 0x00430a5a/0x00430a6f this session): rebuildFlag4674 = 1 is stamped BEFORE
// the flags&0x100 test and 0 after, per node, regardless of the test; arg 1
// pushed to 0x00430c40 (PUSH EDI at 0x00430a67).
// NOT TESTABLE: needs the live fortress list; the 0x00430c40 callee touches
// D3D/shadow state. Checked against the full asm listing this session.
void __cdecl Fortress_RebuildAllActiveMeshes(void)
{
    CFortress *pCur = g_pEntityListHead_574c80;                       // 0x00430a42
    while (pCur != NULL) {
        pCur->rebuildFlag4674 = 1;                                    // 0x00430a5a (BEFORE test)
        if ((pCur->flags & 0x100) != 0) {                             // TEST 0x100,[+0x14] 0x00430a60
            CFortress_Rebuild3DMeshAndPerimeter(pCur, 1);             // 0x00430a67-6a
        }
        pCur->rebuildFlag4674 = 0;                                    // 0x00430a6f
        pCur = pCur->next;                                            // 0x00430a75
    }
}
RE_REPLACE_SIG(0x00430a40, Fortress_RebuildAllActiveMeshes, "fortress.cpp", "55568b3580");

// ----------------------------------------------------------------------------
// 0x00430a80 CFortress_ComputeBoundingRadiusAndBox (__thiscall ECX=this, bare
// RET 0x00430bc9). Inits +0x3dd0/+0x3dd4 = 2000.0f (0x44fa0000),
// +0x3dd8/+0x3ddc = -2000.0f, +0x1c18 = 0; per hull vertex of +0x3d9c
// (hullVertsCount pairs x,z, stride 8): fMaxDistSq(+0x1c18) = max (strict >,
// TEST AH,0x41 pattern); mins store on the C0 flag = vx < min OR UNORDERED
// (NaN updates the min - use x87_c0), maxes store on strictly-greater ordered;
// the Z stores use the raw dword copy at [ESP+4] (keeps sNaN bits -> mirror
// with a dword copy). Tail: radius = FSQRT(maxSq); +0x1c24 = maxSq x 4.0
// ([0x0053bd54]); adj = radius - (-10.0) ([0x0053bd58]); adj clamped to
// 30.0 ([0x0053bd5c]) when C0 = adj < 30 OR UNORDERED (NaN -> 30.0);
// +0x1c20 = adj (padded radius), +0x1c1c = adj x 8.0 ([0x0053bd60], far
// cull distance), +0x1c18 = radius - P095b prep's mapping, confirmed by the
// differential run (original left +0x1c1c = 240.0, +0x1c20 = 30.0).
// SELF-TESTED (0x00430a80).
void __attribute__((thiscall)) CFortress_ComputeBoundingRadiusAndBox(CFortress *this_)
{
    // All four box fields are touched through ONE uint32_t view: the Z slots are
    // dword copies in the original (MOV [ESP+4] / MOV [ECX+0x3dd4]), so a mix of
    // float and uint32_t lvalues over the same storage lets g++ (build.ps1 keeps
    // strict aliasing ON; the file already warns about such puns) keep a stale
    // cached float next to the dword store - the differential run showed minZ
    // ending on a later vertex than the original's.
    uint32_t *pB = reinterpret_cast<uint32_t *>(this_->bounds_3dd0);
    pB[0] = 0x44fa0000u;                                              // +0x3dd0 minX = 2000.0f
    pB[1] = 0x44fa0000u;                                              // +0x3dd4 minZ
    int32_t nCount = this_->hullVertsCount;                           // 0x00430a97
    this_->radius = 0.0f;                                             // +0x1c18
    pB[2] = 0xc4fa0000u;                                              // +0x3dd8 maxX = -2000.0f
    pB[3] = 0xc4fa0000u;                                              // +0x3ddc maxZ
    if (nCount > 0) {                                                 // 0x00430ab6 JLE -> 0x00430b60
        const float *pV = this_->pHullLocalVerts;                     // +0x3d9c
        do {                                                          // loop 0x00430ac4..0x00430b5a
            uint32_t xbits = reinterpret_cast<const uint32_t *>(pV)[0]; // FLD [+0x00]
            uint32_t zbits = reinterpret_cast<const uint32_t *>(pV)[1]; // MOV EAX,[EDX+4] (raw)
            float vx = u2f(xbits);
            float vz = u2f(zbits);
            ld distSq = (ld)vx * (ld)vx + (ld)vz * (ld)vz;            // FMUL x2 + FADDP exact
            if (distSq > (ld)this_->radius) {                         // FCOM + TEST AH,0x41 (>)
                this_->radius = (float)distSq;                        // FSTP +0x1c18
            }
            if (x87_c0((ld)vx, (ld)u2f(pB[0]))) {                     // TEST AH,0x1: < OR NaN
                pB[0] = xbits;                                        // FST +0x3dd0 (exact)
            }
            if (x87_c0((ld)vz, (ld)u2f(pB[1]))) {                     // +0x3dd4
                pB[1] = zbits;                                        // MOV dword (sNaN kept)
            }
            if ((ld)vx > (ld)u2f(pB[2])) {                            // TEST AH,0x41 pattern
                pB[2] = xbits;                                        // FSTP +0x3dd8
            }
            if ((ld)vz > (ld)u2f(pB[3])) {                            // +0x3ddc
                pB[3] = zbits;
            }
            pV += 2;                                                  // ADD EDX,8
            nCount--;
        } while (nCount != 0);
    }
    float fMaxSq = this_->radius;                                     // FLD [+0x1c18]
    ld rad80 = x87_fsqrt((ld)fMaxSq);                                 // 0x00430b66 FSQRT
    this_->boundingRadiusSq_1c24 = (float)((ld)fMaxSq * (ld)g_fFortressRadiusSqMul_53bd54); // x4.0
    ld adj = rad80 - (ld)g_fFortressRadiusSub_53bd58;                 // - (-10.0f) 0x00430b6a
    if (x87_c0(adj, (ld)g_fFortressRadiusMin_53bd5c)) {               // FCOMP + TEST AH,0x1 (incl NaN)
        adj = (ld)g_fFortressRadiusMin_53bd5c;                        // 30.0f
    }
    this_->f1c20 = (float)adj;                                        // padded radius
    this_->f1c1c = (float)(adj * (ld)g_fFortressRadiusMul_53bd60);    // far cull = padded x 8.0
    // (Slot mapping pinned by the self-test: for the clamped case the original
    // left +0x1c1c = 240.0f and +0x1c20 = 30.0f, i.e. P095b's original mapping
    // was right; my first reading of the FSTP pair had them swapped.)
    this_->radius = (float)rad80;                                     // 0x00430b96 FSTP +0x1c18
}
RE_REPLACE_SIG(0x00430a80, CFortress_ComputeBoundingRadiusAndBox, "fortress.cpp", "51b80000fa");

// ----------------------------------------------------------------------------
// 0x00430bd0 CFortress_RebuildFortressGeometryIfDirty (__thiscall ECX=this,
// stack (bFromNetwork, bForceFlag), RET 8 at 0x00430c39). Full asm read THIS
// session (fnctx --no-c): bFromNetwork = [ESP+0xc] after the two pushes (EDI),
// bForceFlag = [ESP+0x10]. Net send only when isActive && !bFromNetwork &&
// g_NetSession_574644; the 0x100 flag test is `MOV EAX,[+0x14]; TEST AH,0x1`;
// the 0x00430c40 arg is the (bForceFlag||bFromNetwork) ternary built from
// branches at 0x00430c10-20. rebuildFlag4674 := 1 when bFromNetwork and := 0
// at the end UNCONDITIONALLY.
// NOT TESTABLE: CNetEntityProxy_SendOpcode_20 on the live netProxy (+0x4728)
// and the D3D shadow path inside 0x00430c40. ASM-CHECKED in full.
void __attribute__((thiscall)) CFortress_RebuildFortressGeometryIfDirty(CFortress *this_, int32_t bFromNetwork, int32_t bForceFlag)
{
    if (bFromNetwork != 0) {                                          // 0x00430bda
        this_->rebuildFlag4674 = 1;
    }
    if (this_->isActive != 0 && bFromNetwork == 0                     // 0x00430be6-be6..bf2
        && g_NetSession_574644 != NULL) {                             // 0x00430bf4
        CNetEntityProxy_SendOpcode_20(this_->netProxy);               // 0x00430bfd-c03
    }
    if ((this_->flags & 0x100) != 0) {                                // TEST AH,0x1 0x00430c0b
        int32_t bArg = (bForceFlag != 0 || bFromNetwork != 0) ? 1 : 0; // 0x00430c10-20
        CFortress_Rebuild3DMeshAndPerimeter(this_, bArg);             // 0x00430c25-28
    }
    this_->rebuildFlag4674 = 0;                                       // 0x00430c2d
}
RE_REPLACE_SIG(0x00430bd0, CFortress_RebuildFortressGeometryIfDirty, "fortress.cpp", "56578b7c24");

// ----------------------------------------------------------------------------
// 0x00430c40 CFortress_Rebuild3DMeshAndPerimeter (__thiscall ECX=this, stack
// int bUnusedFlag, RET 4 at 0x00430df7 - the arg is pushed by callers at
// 0x00430a67/0x00430c25 but never read, digest:1318). Body (full asm listing
// THIS session): +0x4680 = 0; if (g_bDebugLogFlags_574b4c & 1) print the
// 32x32 ASCII hex map of hexFlags (+0x5784) through NullSub_DebugLogStub
// 0x00404200 and CRT_sprintf 0x00528320; then Build2DCollisionPolygon,
// ComputeBoundingRadiusAndBox, Generate3DRockMesh, and
// CFortressShadowRenderer_InitAndBuildExecuteBuffer(shadow, [0x005fd488], [0x005fd48c]) when +0x467c != NULL.
// Debug-print quirks kept as comments, not "fixed": the row-header sprintf
// destination is [ESP+0x44] while the cell strcat scans from [ESP+0x40]
// (0x00430cb1 LEA EDX,[ESP+0x44] slot E-0x100 / 0x00430cdd LEA EBP,[ESP+0x40]), the tail sprintf writes [ESP+0x24] but the strlen/copy
// pair at 0x00430d4c-0x00430d7f walks [ESP+0x2c]; the outer loop steps the
// grid base +4 and the inner cell loop +0x80, i.e. hexFlags[inner][outer]
// in the C layout. Cell string chosen by bit 0x10000 only (not the marked
// bit). The reply's single-buffer model is used for the C code; the log call
// sequence (5 + 32*3 + 2 stub/sprintf calls) and the fmt strings are exact.
// NOT TESTABLE: writes through CRT_sprintf into uninitialized stack and prints
// via the debug stub; the mesh rebuild callees heap-allocate.
void __attribute__((thiscall)) CFortress_Rebuild3DMeshAndPerimeter(CFortress *this_, int32_t bUnusedFlag)
{
    (void)bUnusedFlag;
    this_->hullTransformed4680 = 0;                                   // 0x00430c50
    if ((g_bDebugLogFlags_574b4c & 1) != 0) {                         // 0x00430c5a-a801
        NullSub_DebugLogStub(g_szBuildFortHdr_546678,                 // "Build Fortress - fort %s index %d\n"
                             this_->name2ed, this_->fortIndex24);     // LEA [+0x2ed]; [+0x24]
        NullSub_DebugLogStub(g_szHexMapTicks_546634);                 // column tens ruler
        NullSub_DebugLogStub(g_szHexMapTicks2_5465f0);                // column ones ruler
        char szTail[8];                                               // [ESP+0x24]/[0x2c]
        char szLine[0x100];                                           // [ESP+0x40]/[0x44]
        for (int32_t outer = 0; outer < 32; outer++) {                // INC EBX / CMP 0x20 0x00430d91
            CRT_sprintf(szLine, (outer & 1) ? g_szHexRowHdrOdd_5465e8
                                            : g_szHexRowHdrEven_5465e0, outer); // 0x00430cc7
            for (int32_t inner = 0; inner < 32; inner++) {            // counter [ESP+0x14] = 0x20
                const char *szCell = (this_->hexFlags[inner][outer] & 0x10000)
                                   ? g_szHexCellSet_5465dc : g_szHexCellClr_5465d8;
                char *pDst = szLine; while (*pDst) pDst++;           // SCASB strlen pair
                const char *pSrc = szCell;                            // 0x00430cf2-d22
                while ((*pDst++ = *pSrc++) != '\0') {}                // MOVSD/MOVSB append
            }
            CRT_sprintf(szTail, (outer & 1) ? g_szHexRowTailOdd_5465d0
                                            : g_szHexRowTailEven_5465c8, outer); // 0x00430d47
            char *pDst = szLine; while (*pDst) pDst++;               // 0x00430d4c-0x00430d7f
            const char *pSrc = szTail;
            while ((*pDst++ = *pSrc++) != '\0') {}
            NullSub_DebugLogStub(szLine);                             // 0x00430d81
        }
        NullSub_DebugLogStub(g_szHexMapTicks_546634);                 // 0x00430da3
        NullSub_DebugLogStub(g_szHexMapTicks2_5465f0);                // 0x00430db0
    }
    CFortress_Build2DCollisionPolygon(this_);                         // 0x00430dbe (M094e, this TU)
    CFortress_ComputeBoundingRadiusAndBox(this_);                     // 0x00430dc5 (this chunk)
    CFortress_Generate3DRockMesh(this_);                              // 0x00430dcc (M094e, this TU)
    if (this_->shadowRenderer467c != NULL) {                          // 0x00430dd1-dd9
        // PUSH [0x005fd48c] at 0x00430de6, PUSH [0x005fd488] at 0x00430de7: the LAST
        // push is the first parameter -> (initArg, device).
        CFortressShadowRenderer_InitAndBuildExecuteBuffer(this_->shadowRenderer467c,
                     (int32_t)(uintptr_t)g_pD3DContext_5fd488,
                     (int32_t)(uintptr_t)g_pD3DDevice_5fd48c);         // 0x00430de6-ec, RET 8
    }
}
RE_REPLACE_SIG(0x00430c40, CFortress_Rebuild3DMeshAndPerimeter, "fortress.cpp", "81ec300100");

// ----------------------------------------------------------------------------
// 0x00430e00 CFortress_EvaluateRammingCollisionZone (__thiscall ECX=this,
// stack (nMode, bKeepMarkedBits), RET 8 at 0x00431173). Full asm read THIS
// session (fnctx --no-c + Ghidra read_memory of the jump table 0x00431178 and
// of the `d8 a3` FSUB [EBX+0x464c] at 0x00430ede, which the fnctx hex column
// misprinted as d883).
// Opens: clears bit 0x40000 across the 0x20x0x20 hexFlags grid (+0x5784, outer
// stride +4, inner +0x80); for i < componentCount (bound RE-READ at
// 0x00430e46, NULL -> fault at [NULL+0x1a8], quirk kept) zeroes
// CFortressComponent.powerTimer1a8; zeroes the five ram tallies and sets
// ramSpike4678 = 1.0f (0x3f800000, 0x00430e84).
// Grid indices from the local collision segment (+0x4640 X0, +0x4644 Z0,
// +0x4648 X1, +0x464c Z1) through __ftol (truncation):
//   z0 = ftol((halfDepth*32+halfDepth - Z0) / rowStep)   (0x00430e8e-ae)
//   x0 = ftol((halfWidth*32+halfWidth  + X0) / halfWidth) (0x00430eb3-d9)
//   z1 = ftol((Tz - Z1) / rowStep)   -- the Tz 80-bit copy is what survives
//        the ftol pops: FLD ST0 at 0x00430ea0 saves it, and the FSUB at
//        0x00430ede runs on it AFTER the x0 division was popped (0x00430ee8-ee)
//   x1 = ftol((Tx + X1) / halfWidth) (0x00430ef3-f07)
// DDA start/deltas at 0x00430f0c-f22 and 0x00430f45-f51, reloaded at
// 0x00430f76-84: P095c prep's (x0,z0) start with (x1-x0, z1-z0) steps is what
// the asm does (my first reading rejected it by pairing the FXCH wrongly -
// the self-test proved the prep right, see the code comment below).
// m = max(|dX|,|dZ|) including the NaN case (0x00430f7e FCOMP pops |dX| and
// the C0 arm FSTPs |dZ| into [0x10]); the step divides are SKIPPED when m is
// zero OR unordered (FCOMP dbl0 + TEST AH,0x40 JNZ 0x00430fae) - C's `m != 0`
// would divide by a NaN m, so use the ordered-and-nonzero form.
// 6-neighbour offsets come from the switch table at 0x00431178 (read_memory
// THIS session: entries 0x0043108d/105d/1066/107d/1074/1084), parity = curZ&1,
// exactly the reply's switch. Callee CFortress_MarkRammingHexRecursive
// 0x00431190 (thiscall, x, z, mode, RET 0xc: PUSH mode/z/x at 0x0043103d-3f
// with no ADD ESP) is NOT part of this chunk: it marks bit 0x40000, adds the
// low 16 bits of the cell into ramEmptyHexHP4660/ramOccupiedHexHP4664 and the
// counts 4668/466c, bumps comp.powerTimer1a8 and comp.def->ramBonus6c into
// ramSpike4678 (Ghidra decompile of 0x00431190 THIS session), and its
// `__ftol()` at 0x004311c2 has NO FLD in front of it - it truncates whatever
// the CALLER left in ST0 (cf. st_net_sync.cpp:1036, which notes the same for
// the head's four ftols). The value read is therefore not expressible in
// portable C: my body leaves an unspecified ST0 at the call sites. The
// self-test pins comp.powerTimer1a8 != 0 so that arm never runs; the arm is
// flagged as an in-game A/B item (it adds unit HP into ramUnitHP465c and the
// def bonus into ramSpike4678).
// Tail: impactedHP4658 = 465c + 4664 + 4660 (0x0043111f-35, the two COUNT
// fields are NOT summed); when bKeepMarkedBits == 0 the grid is cleared again
// (0x00431143-6a). SELF-TESTED (0x00430e00).
void __attribute__((thiscall)) CFortress_EvaluateRammingCollisionZone(CFortress *this_, int32_t nMode, int32_t bKeepMarkedBits)
{
    for (int32_t b = 0; b < 32; b++) {                                // 0x00430e13-36
        for (int32_t a = 0; a < 32; a++) {
            this_->hexFlags[a][b] &= 0xfffbffffu;                     // clear the marked bit
        }
    }
    int32_t nCount = this_->componentCount;                           // +0x3d8c 0x00430e38
    for (int32_t i = 0; i < nCount; i++) {                            // 0x00430e46..64
        CFortressComponent *pC = (i < this_->componentCount)          // bound re-read (JGE 0x00430e4c)
                               ? this_->components3d90[i] : NULL;
        pC->powerTimer1a8 = 0;                                        // 0x00430e5c; NULL faults, kept
    }
    this_->ramOccupiedHexHP4664 = 0;                                  // 0x00430e66
    this_->ramEmptyHexHP4660 = 0;                                     // 0x00430e6c
    this_->ramUnitHP465c = 0;                                         // 0x00430e72
    this_->ramOccupiedHexCount466c = 0;                               // 0x00430e78
    this_->ramEmptyHexCount4668 = 0;                                  // 0x00430e7e
    this_->ramSpike4678 = g_fOne_53bd80;                              // 1.0f 0x00430e84

    ld fTz = (ld)g_fHexHalfDepth_574c7c * (ld)g_fThirtyTwo_53bd74
           + (ld)g_fHexHalfDepth_574c7c;                              // FLD/FMUL/FADD 0x00430e8e-9a
    ld fTx = (ld)g_fHexHalfWidth_574ca0 * (ld)g_fThirtyTwo_53bd74
           + (ld)g_fHexHalfWidth_574ca0;                              // 0x00430eb3-ebc3
    int32_t z0 = x87_ftol((fTz - (ld)this_->collSegLocalZ0) / (ld)g_fHexRowStepZ_574cf4); // 0x00430ea2-ae
    int32_t x0 = x87_ftol((fTx + (ld)this_->collSegLocalX0) / (ld)g_fHexHalfWidth_574ca0); // 0x00430ecd-d9
    int32_t z1 = x87_ftol((fTz - (ld)this_->collSegLocalZ1) / (ld)g_fHexRowStepZ_574cf4); // 0x00430ede-ee
    // x1 runs on the ROUNDED float copy of Tx (FST [ESP+0x28] at 0x00430ec9,
    // reloaded by FLD [ESP+0x28] at 0x00430ef3); x0 uses the 80-bit Tx.
    float fTxRounded = (float)fTx;
    int32_t x1 = x87_ftol(((ld)fTxRounded + (ld)this_->collSegLocalX1) / (ld)g_fHexHalfWidth_574ca0); // 0x00430ef3-f07

    // DDA start (x0,z0), deltas (x1-x0, z1-z0) - P095c prep's reading, and mine
    // initially rejected it: the x pair at 0x00430f0c-f1e is FILD [0x20](x0);
    // FILD [0x18](x1); FXCH; FSTP [0x28]; FSUB [0x28] - the FXCH makes the FSTP
    // store the FIRST FILD's value (x0) and the subtraction come out x1 - x0,
    // and 0x00430f76-84 then reloads [0x28] (= float x0) as the start x. The z
    // pair at 0x00430f45-f51 has no FXCH: FSTP stores z0, FSUB gives z1 - z0.
    float fx = (float)x0;
    float fz = (float)z0;
    float dX = (float)x1 - fx;
    float dZ = (float)z1 - fz;
    float absX = dX;
    if (!(dX >= 0.0f)) {                                              // C0 = less OR unordered
        absX = -dX;                                                   // FCHS 0x00430f3b-41
    }
    float absZ = dZ;
    if (!(dZ >= 0.0f)) {                                              // 0x00430f65-70
        absZ = -dZ;
    }
    float fSteps = absX;
    if (!(absX >= absZ)) {                                            // FCOMP + C0 -> take absZ
        fSteps = absZ;                                                // 0x00430f9b FSTP [0x10]
    }
    if (fSteps != 0.0f && fSteps == fSteps) {                         // skip when C3 (== 0 OR NaN)
        dX = dX / fSteps;                                             // 0x00430fb0-fb8
        dZ = dZ / fSteps;                                             // 0x00430fbc-fc4
    }

    do {                                                              // loop 0x00430fc8..0x00431119
        int32_t curZ = x87_ftol((ld)fz);                              // FLD [0x28] + ftol 0x00430fc8
        int32_t bOdd = curZ & 1;                                      // AND ESI,1 0x00430fd5
        ld fRowShift = bOdd ? (ld)g_fOddRowXShift_53bd64              // -1.0f (0x00430fda)
                            : (ld)g_fZero_53bd3c;                     //      (0x00430fe2)
        int32_t curX = x87_ftol(((ld)fx + fRowShift) * (ld)g_fHalf_53bd34); // 0x00430fe8-ff4

        if (curX >= 0 && curX < 32 && curZ >= 0 && curZ < 32) {       // 0x00430ffb-00431019
            uint32_t uCell = this_->hexFlags[curX][curZ];             // [EBX+ (x*32+z)*4 +0x5784]
            if ((uCell & 0x10000) != 0 && (uCell & 0x40000) == 0) {   // 0x0043102b-37
                CFortress_MarkRammingHexRecursive(this_, curX, curZ, nMode); // 0x00431042
            }
            for (int32_t dir = 0; dir < 6; dir++) {                   // 0x0043104d-0x004310de
                int32_t offX = 0, offZ = 0;                           // 0x0043104d XOR EAX,EAX; XOR ECX,ECX
                switch (dir) {
                case 0: offX = -1; break;                             // 0x0043108d
                case 1: offZ = -1; offX = bOdd ? 0 : -1; break;       // 0x0043105d
                case 2: offZ = -1; offX = bOdd ? 1 : 0; break;        // 0x00431066
                case 3: offX = 1; break;                              // 0x0043107d
                case 4: offZ = 1; offX = bOdd ? 1 : 0; break;         // 0x00431074
                case 5: offZ = 1; offX = bOdd ? 0 : -1; break;        // 0x00431084
                default: break;
                }
                int32_t nx = curX + offX;
                int32_t nz = curZ + offZ;
                if (nx >= 0 && nx < 32 && nz >= 0 && nz < 32) {       // 0x00431094-a4
                    uint32_t uNbr = this_->hexFlags[nx][nz];
                    if ((uNbr & 0x10000) != 0 && (uNbr & 0x40000) == 0) { // 0x004310b4-c2
                        CFortress_MarkRammingHexRecursive(this_, nx, nz, nMode); // 0x004310cd
                    }
                }
            }
        }
        fSteps = fSteps - g_fOne_53bd80;                              // FLD [0x10]; FSUB 1.0f
        fx = (float)((ld)fx + (ld)dX);                                // FADD [0x30]; FSTP [0x20]
        fz = (float)((ld)fz + (ld)dZ);                                // FADD [0x34]; FSTP [0x28]
    } while (fSteps > 0.0f);                                           // FCOMP dbl0, TEST AH,0x41
                                                                     // (JZ loop when > 0 ordered)
    this_->impactedHP4658 = this_->ramUnitHP465c + this_->ramOccupiedHexHP4664
                          + this_->ramEmptyHexHP4660;                  // 0x0043111f-35
    if (bKeepMarkedBits == 0) {                                        // 0x0043113b-41
        for (int32_t b = 0; b < 32; b++) {                             // 0x0043114c-6a
            for (int32_t a = 0; a < 32; a++) {
                this_->hexFlags[a][b] &= 0xfffbffffu;
            }
        }
    }
}
RE_REPLACE_SIG(0x00430e00, CFortress_EvaluateRammingCollisionZone, "fortress.cpp", "83ec28538b");

// ----------------------------------------------------------------------------
// I109 chunk 2 (session 554, M095a reply / P095d_prep): 0x00431190.
// The P095d_prep body was REJECTED for the half-plane gate: its (fWorldX,fWorldZ)
// pair and the three cross products do NOT match the x87 chain at
// 0x00431302-0x00431432. Fnctx asm walk THIS session (size 711):
//   - index = (x<<5)+z; hexFlags[x][z] |= 0x40000 (0x004311a7-b4);
//     comp = hexGrid (the COMPONENT grid, +0x2d88) [x][z] (0x004311bb).
//   - comp != 0: comp->powerTimer1a8 == 0 arm (0x004311c8-d0) does
//       ramUnitHP465c += __ftol(FLD [comp+0x550]) - THE FLD IS THERE at
//       0x004311d2; the CALL __ftol is 0x004311d8. The s553 note claimed
//       "no FLD in front of it" - that cited 0x004311c2, which is
//       TEST EBP,EBP; this arm IS C-reproducible and no longer needs the
//       powerTimer1a8 != 0 pin (the s553 test still pins it, harmlessly).
//       ramSpike4678 = (float)(comp->def->ramBonus6c + ramSpike4678) with the
//       80-bit FADD 0x004311f4 and ONE rounding at the FSTP 0x004311fa.
//     powerTimer1a8 re-read+1+store (0x00431200-07); then
//       ramOccupiedHexHP4664 += re-read(hexFlags cell & 0xffff), count466c++
//       (0x0043120d-2f; the cell re-read is the OR-ed value, low 16 unchanged).
//   - comp == 0: ramEmptyHexHP4660 += (cell & 0xffff); count4668++ (0x00431237-51,
//     EAX = OR-ed cell at 0x004311c4 -> AND 0xffff, same low bits).
//   - six dirs 0x0043125d-0x00431447, switch table 0x00431458 (jump targets read
//     THIS session; NOT the 0x00431178 table of 0x00430e00 - but the decoded
//     offsets equal P095d's switch). EAX = Z offset, ECX = X offset: 0x004312a2
//     adds ECX to [ESP+0x28] = arg x, and 0x004312a8 LEA ECX,[EAX+EBX] (EBX = arg
//     z). Signed [0,32) bounds x-then-z (0x004312b5-cf). Neighbour must have
//     0x10000 set and 0x40000 clear (0x004312e3-f3).
//   - the x87 gate 0x00431302-0x00431432 was machine-replayed with a symbolic FPU
//     stack (scratch/tmp.py) after TWO hand traces got the FXCH/FADDP pairings
//     wrong. Result: the geometry pair IS prep's - X = (z&1)*w + x*cs - w*32
//     (FADDP 0x00431344 joins the FMULs on (z&1) and x; FSUBP ST3 0x00431354
//     subtracts w*32) and Z = hd*32 - z*rs (FSUBP ST4 0x00431358) - and the four
//     float slots are FST [0x14] = F(X), FST [0x18] = F(Z), FSTP [0x30] =
//     F(eX-sX) = F(segDX), FSTP [0x10] = F(eZ-sZ) = F(segDZ). The THREE tests are
//     prep's cross products, but with mixed rounding the prep's all-float C form
//     loses: t1 multiplies the UNROUNDED chains (Z-eZ)*f30 - (X-eX)*f10, while
//     t2/t3 re-read the ROUNDED F(X)/F(Z)/F(segDX)/F(segDZ) slots (FLD [ESP+...] /
//     FSUBR / FMUL mem). Each test ends FCOMP dword [0x0053bd3c] + TEST AH,0x1
//     JNZ 0x00431443 = skip on C0 (below 0 OR NaN) -> recurse iff t >= 0 ordered.
//     (AI audit "OK" on this function was right; my first two readings rejected a
//     correct prep - the symbolic replay is what settles FXCH-heavy chains.)
//   - recurse: PUSH mode/z/x, MOV ECX,ESI, CALL self (0x00431439-3e).
// ----------------------------------------------------------------------------
void __attribute__((thiscall)) CFortress_MarkRammingHexRecursive(CFortress *this_, int32_t nHexX, int32_t nHexZ, int32_t nMode)
{
    uint32_t uCell = this_->hexFlags[nHexX][nHexZ];               // 0x004311a7
    uCell |= 0x40000u;                                           // 0x004311ae
    this_->hexFlags[nHexX][nHexZ] = uCell;                       // 0x004311b4

    CFortressComponent *pComp = (CFortressComponent *)(uintptr_t)this_->hexGrid[nHexX][nHexZ]; // 0x004311bb
    if (pComp != NULL) {
        if (pComp->powerTimer1a8 == 0) {                                  // 0x004311c8-d0
            this_->ramUnitHP465c += x87_ftol((ld)pComp->curHealth550);    // 0x004311d2-d8, 0x004311dd-e5
            this_->ramSpike4678 = (float)((ld)pComp->def->ramBonus6c      // 0x004311eb-f1
                                          + (ld)this_->ramSpike4678);     // 0x004311f4-fa (one rounding at the FSTP)
        }
        pComp->powerTimer1a8 = pComp->powerTimer1a8 + 1;                  // 0x00431200-07
        this_->ramOccupiedHexHP4664                                       // 0x0043120d-29
            += (int32_t)(this_->hexFlags[nHexX][nHexZ] & 0xffffu);
        this_->ramOccupiedHexCount466c++;                                 // 0x00431228-2f
    } else {
        this_->ramEmptyHexHP4660 += (int32_t)(uCell & 0xffffu);           // 0x00431237-42
        this_->ramEmptyHexCount4668++;                                    // 0x00431244-51
    }

    const ld w    = (ld)g_fHexHalfWidth_574ca0;
    const ld cs   = (ld)g_fHexColStep_53bd30;
    const ld hd   = (ld)g_fHexHalfDepth_574c7c;
    const ld f32  = (ld)g_fThirtyTwo_53bd74;
    const ld rs   = (ld)g_fHexRowStepZ_574cf4;
    const ld sX   = (ld)this_->collSegLocalX0;
    const ld sZ   = (ld)this_->collSegLocalZ0;
    const ld eX   = (ld)this_->collSegLocalX1;
    const ld eZ   = (ld)this_->collSegLocalZ1;
    const bool bOdd = (nHexZ & 1) != 0;                                   // TEST BL,0x1 0x00431270

    for (int32_t dir = 0; dir < 6; dir++) {                               // 0x0043125d/0x00431443-47
        int32_t offX = 0, offZ = 0;
        switch (dir) {                                                    // table 0x00431458
        case 0: offX = -1; break;                                         // 0x0043129f (caseD_0)
        case 1: offZ = -1; if (!bOdd) offX = -1; break;                   // 0x0043126d/75
        case 2: offZ = -1; if (bOdd)  offX =  1; break;                   // 0x00431277/7f
        case 3: offX =  1; break;                                         // 0x0043128f (fall-in from caseD_4 odd)
        case 4: offZ =  1; if (bOdd)  offX =  1; break;                   // 0x00431286-8f
        case 5: offZ =  1; if (!bOdd) offX = -1; break;                   // 0x00431296-9f
        default: break;                                                   // caseD_6 no-op
        }
        int32_t nx = nHexX + offX;
        int32_t nz = nHexZ + offZ;
        if (nx < 0 || nx >= 32 || nz < 0 || nz >= 32) continue;           // 0x004312b5-cf
        uint32_t uNbr = this_->hexFlags[nx][nz];                          // 0x004312d5-dc
        if ((uNbr & 0x10000u) == 0 || (uNbr & 0x40000u) != 0) continue;   // 0x004312e3-f3

        // float slots = rounded FST/FSTP copies of the 80-bit chain:
        // X/Z chains stay 80-bit; the four slots are the FST/FSTP float copies
        // (scratch/tmp.py symbolic replay of 0x00431302-0x00431432 THIS session).
        ld xch = (ld)(nz & 1) * w + (ld)nx * cs - w * f32;                // FMUL 0x00431312, FADDP 0x00431344, FSUBP ST3 0x00431354
        ld zch = hd * f32 - (ld)nz * rs;                                  // FMUL 0x00431334, FSUBP ST4 0x00431358
        float f14 = (float)xch;                                           // FST [ESP+0x14] 0x00431362
        float f18 = (float)zch;                                           // FST [ESP+0x18] 0x0043136e
        float f30 = (float)(eX - sX);                                     // FSUB 0x0043135a, FSTP [ESP+0x30] 0x0043137a = F(segDX)
        float f10 = (float)(eZ - sZ);                                     // FSUB 0x00431372, FSTP [ESP+0x10] 0x0043138a = F(segDZ)

        ld t1 = (zch - eZ) * (ld)f30 - (xch - eX) * (ld)f10;              // UNROUNDED chains x slots: FMUL 0x0043137e/90, FSUBP 0x00431394
        if (x87_c0(t1, 0.0L)) continue;                                   // FCOMP [0x0053bd3c] TEST AH,1 JNZ 0x00431443
        ld t2 = ((ld)f18 - ((ld)f30 + sZ)) * (ld)f10                      // ROUNDED slots re-read: FSUBR [0x18]/[0x14] 0x004313bf/c5, FMUL [0x10]/[0x30] 0x004313cb/d1, FSUBP 0x004313d5
              - ((ld)f14 - (sX - (ld)f10)) * (ld)f30;
        if (x87_c0(t2, 0.0L)) continue;                                   // 0x004313d7-e2
        ld t3 = ((ld)f18 - ((ld)f30 + eZ)) * (sZ - eZ)                    // FSUB [0x464c] 0x00431406, FSUBR [0x18] 0x00431416, FMULP 0x00431422
              - ((ld)f14 - (eX - (ld)f10)) * (sX - eX);                   // FSUB [0x4648] 0x0043140e, FSUBR [0x14] 0x0043141c, FMULP 0x00431426
        if (x87_c0(t3, 0.0L)) continue;                                   // 0x0043142c-37
        CFortress_MarkRammingHexRecursive(this_, nx, nz, nMode);          // 0x00431439-3e
    }
}
RE_REPLACE_SIG(0x00431190, CFortress_MarkRammingHexRecursive, "fortress.cpp", "8b44240483");

// ----------------------------------------------------------------------------
// I109 chunk 2 (session 554): 0x00431470 CFortress_ApplyRammingCollisionDamage
// thiscall ECX=this, stack (nAlertType, uAttacker), RET 0x8 at 0x004315a6.
// fnctx asm walk THIS session (size 313). P095d_prep marks it NOT TESTABLE
// (timeGetTime wall clock + the live-heap damage callee) - BUT the existing
// st_net_sync.cpp:1020 test (0x00406ea0) CALLS it at 0x00406f43 with a ZEROED
// 0x7788 entity buffer and g_ClockPauseCount_5bd960 = 1, so from this commit the
// rebuilt body runs on the rebuilt side and that test verifies it differentially.
//   - BL = low byte of arg2 (0x00431471). BL != ownerId (+0x12d): b12c = BL and
//     field130 = clock (paused: [0x005bd964]; else CALL [0x006007b0] - [0x005bd968])
//     (0x00431482-4b0). BL == ownerId: b12c = BL only when
//     field130 + 0x7530 < now UNSIGNED (ADD/CMP/JNC 0x004314ce-dc) - the same
//     30000 ms attacker hold as the comp lastHitTime3fc block in s550.
//   - alert switch table 0x004315ac (read_memory THIS session: entry0 = no-op,
//     entry1 = 0x004314f4, entry2 = entry3 = 0x00431505): type 1 raises field170
//     to [0x005464a0] and types 2/3 to [0x005464a4] only while
//     (int32_t)field170 < threshold (signed JGE 0x004314ff/0x00431510); type 0
//     and unsigned > 3 do nothing (JA 0x0043151a at 0x004314eb).
//   - damage block gated by TEST BYTE [EDI+0x2e0],0x10 (0x0043151a).
//     total = ramOccupiedHexCount466c + ramEmptyHexCount4668 (0x00431523-33); when
//     that sum is 0, empty count := 1 (0x00431537); per-hex =
//     ramDamage4670 IDIV total with total RE-READ into the add (0x00431541-52; a
//     negative count pair can still make total 0 -> the original #DE faults, kept).
//   - scan: inner ESI = x, outer EBP = z (flat (x<<5)+z at 0x0043155a-5f); cells
//     with 0x40000 AND 0x10000 set (0x00431566-72) call
//     CALL 0x0049d3c0(this, x, z, carry+per, nAlertType, uAttacker) (PUSH
//     EDX,EAX,ECX,EBP,ESI 0x00431574-85; arg order from world.cpp's canonical
//     signature) and carry = EAX (0x0043158a) - the accumulator-return form.
//   - field2e8 (+0x2e8) := 0 runs UNCONDITIONALLY: the JNZ from the 0x10 gate
//     lands at 0x00431598 too.
// ----------------------------------------------------------------------------
void __attribute__((thiscall)) CFortress_ApplyRammingCollisionDamage(CFortress *this_, int32_t nAlertType, uint32_t uAttacker)
{
    uint8_t uAtt = (uint8_t)uAttacker;                            // 0x00431471 MOV BL,[ESP+0xc]
    if (uAtt != (uint8_t)this_->ownerId) {                        // 0x0043147a-80
        this_->b12c = (int8_t)uAtt;                              // 0x00431482
        this_->field130 = (g_ClockPauseCount_5bd960 != 0)         // 0x00431488-4b0
            ? g_ClockPausedAt_5bd964
            : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
    } else {
        uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)           // 0x004314b2-4c8
            ? g_ClockPausedAt_5bd964
            : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        if (this_->field130 + 0x7530u < uNow) {                   // unsigned 0x004314ce-dc
            this_->b12c = (int8_t)uAtt;                          // 0x004314de
        }
    }

    switch (nAlertType) {                                         // 0x004314e4-ed, table 0x004315ac
    case 1:
        if ((int32_t)this_->field170 < g_aAlertThresholds_5464a0[0]) // CMP/JGE 0x004314f9-01 (contents = table[0]; was local g_nAlertThreshold1_5464a0)
            this_->field170 = (uint32_t)g_aAlertThresholds_5464a0[0];// 0x00431514
        break;
    case 2:
    case 3:
        if ((int32_t)this_->field170 < g_nAlertThreshold2_5464a4) // 0x0043150a-12
            this_->field170 = (uint32_t)g_nAlertThreshold2_5464a4;// 0x00431514
        break;
    default:                                                      // type 0 + >3 (0x004314eb/5ac entry0)
        break;
    }

    if ((this_->flags2e0 & 0x10u) == 0) {                         // TEST BYTE [EDI+0x2e0],0x10 0x0043151a
        int32_t nOccupied = this_->ramOccupiedHexCount466c;       // 0x00431523
        int32_t nTotal = nOccupied + this_->ramEmptyHexCount4668; // 0x0043152f-35
        if (nTotal == 0) {
            this_->ramEmptyHexCount4668 = 1;                      // 0x00431537
        }
        nTotal = nOccupied + this_->ramEmptyHexCount4668;         // count RE-READ 0x00431541-47
        int32_t nPerHex = this_->ramDamage4670 / nTotal;          // CDQ/IDIV 0x00431549-52 (total 0 faults, kept)
        int32_t nCarry = 0;                                       // XOR EBP,EBP 0x00431552
        for (int32_t z = 0; z < 32; z++) {                        // outer EBP 0x00431592-96
            for (int32_t x = 0; x < 32; x++) {                    // inner ESI 0x0043158c-90
                uint32_t uCell = this_->hexFlags[x][z];           // flat (x<<5)+z 0x0043155a-5f
                if ((uCell & 0x40000u) != 0 && (uCell & 0x10000u) != 0) { // 0x00431566-72
                    nCarry = CFortress_ApplyDamageToHexRecursive( // 0x00431585 + MOV ECX,EAX 0x0043158a
                        this_, x, z, nCarry + nPerHex, nAlertType, uAttacker);
                }
            }
        }
    }
    this_->field2e8 = 0;                                          // 0x00431598, reached from BOTH arms
}
RE_REPLACE_SIG(0x00431470, CFortress_ApplyRammingCollisionDamage, "fortress.cpp", "538a5c240c");

// ----------------------------------------------------------------------------
// I109 chunk 2 (session 554): 0x004315c0 CFortress_BuildRotationScaleMatrix
// thiscall ECX=this, RET 0. P095d_prep landing, cross-checked where the build
// forced it: matrix[16] at +0x2c (component.h:350), f218 (spawn scale,
// component.h:483), heading (+0x20c), unk7784 and g_DefaultWeatherCamY_589a84
// (used at fortress.cpp:947). fastcall callee conventions from the already
// rebuilt explore_render.cpp definitions + their 300-case self-tests.
// SELF-TESTED (0x004315c0) - see st_fortress.cpp.
// ----------------------------------------------------------------------------
void __attribute__((thiscall)) CFortress_BuildRotationScaleMatrix(CFortress *this_)
{
    float pos[3];                                                 // 0x004315c3-: position vector
    pos[0] = this_->posX;
    pos[1] = (this_->unk7784 != 0) ? 0.0f : g_DefaultWeatherCamY_589a84;
    pos[2] = this_->posZ;
    float ang[3] = { 0.0f, this_->heading, 0.0f };                // Euler triple (pitch 0, yaw, roll 0)
    // 004315f1 FLD [ECX+0x218] / 0043160d FCOMP [0x0053bd80] / 00431623 FNSTSW /
    // 00431625 TEST AH,0x40 / 00431628 JNZ 0x00431644: C3 = equal OR unordered, so a
    // NaN f218 takes the 0x004d31e0 arm (M144-3; the old `!=` sent NaN to UniformScale).
    if (!x87_c3((long double)this_->f218, (long double)g_fOne_53bd80)) {
        Euler_UniformScale(pos, ang, this_->f218, this_->matrix); // 0x0043163b
    } else {
        Euler_ToMatrixYXZ(pos, ang, this_->matrix);               // 0x00431650
    }
}
RE_REPLACE_SIG(0x004315c0, CFortress_BuildRotationScaleMatrix, "fortress.cpp", "83ec1c8b81");

// ============================================================================
// I109 chunk 3 (session 555, reply M095b, preps P095e/P095i): the three
// self-testable functions. Prep struct copies REJECTED - field names mapped
// onto component.h CFortress (posX/posZ/heading/f218/tiltPitch224/tiltRoll228/
// maxWeaponPower510/targetFortCount1d3x/primaryFortress+pad/auTargetFort-
// Data1_1c58/apTargetFortList2_1c78/field1d4c/1d50).
// Callee prototypes (REBUILT elsewhere; direct calls run identical code on
// both sides - session 220 precedent):
void __attribute__((fastcall)) Mat4_MulAffine(const float *a, const float *b, float *out);
    // 0x004d2e10 (explore_render.cpp:1218; fastcall ECX=a EDX=b stack out, RET 4)
long double __attribute__((fastcall)) CFortress_GetHorizontalDistanceSqTo(CFortress *self, CFortress *other);
    // 0x004af860 (camera.cpp:1221, XZ distance squared on ST(0), 80-bit)
    // 0x004adb20 declared via projectile.h (stdcall RET 8, long double ST0)


// ----------------------------------------------------------------------------
// 0x00431660 Fortress_BuildWorldTransform (Ghidra name THIS session): __thiscall
// (ECX=this), RET 0, size 173. Rebuilds matrix(+0x2c) from the position, the
// IMPACT-TILT euler pair (tiltPitch224/heading/tiltRoll228) and the spawn scale
// f218 (same pair of Euler callees and the same 1.0f test as 0x004315c0), then
// multiplies by the view matrix 0x00558e08 into xform6c(+0x6c) (Ghidra C of
// 0x00431660, session 555). SELF-TESTED - st_fortress.cpp.
// ----------------------------------------------------------------------------
void __attribute__((thiscall)) Fortress_BuildWorldTransform(CFortress *this_)
{
    float pos[3];                                                      // 0x00431663-: position triple
    pos[0] = this_->posX;
    pos[1] = (this_->unk7784 != 0) ? 0.0f : g_DefaultWeatherCamY_589a84;
    pos[2] = this_->posZ;
    float ang[3];                                                      // euler triple (P095e: +0x224/+0x20c/+0x228)
    ang[0] = this_->tiltPitch224;
    ang[1] = this_->heading;
    ang[2] = this_->tiltRoll228;
    // 00431695 FLD [ESI+0x218] / 004316af FCOMP [0x0053bd80] / 004316cf FNSTSW /
    // 004316d1 TEST AH,0x40 / 004316d4 JNZ 0x004316ea: C3 = equal OR unordered, so a
    // NaN f218 takes the 0x004d31e0 arm (M144-3; the old `==` sent NaN to UniformScale).
    if (x87_c3((long double)this_->f218, (long double)g_fOne_53bd80)) {
        Euler_ToMatrixYXZ(pos, ang, this_->matrix);                    // 0x004d31e0
    } else {
        Euler_UniformScale(pos, ang, this_->f218, this_->matrix);      // 0x004d3350
    }
    Mat4_MulAffine(this_->matrix, &g_ViewMat_00558e08, this_->xform6c);// 0x004316xx: out = this + 0x6c
}
RE_REPLACE_SIG(0x00431660, Fortress_BuildWorldTransform, "src/game/fortress.cpp", "83ec1c568b");

// ----------------------------------------------------------------------------
// 0x004323c0 Fortress_ScanNearbyFortresses (Ghidra name THIS session):
// __thiscall (ECX=this), RET 0, size 467 (P095i_prep). Scan radius =
// max(maxWeaponPower510 * 0x0053bdd0, 0x0053bdd4); the AI target slot
// (regBlock1b34 + 0xf8, CScriptVM pFortressReg2 - scriptvm.h:50) sets
// field1d48 when within it; walks the fortress list 0x00574c80 and fills the
// 8-slot target lists +0x1c38/+0x1c78 (enemy/allied) with distance arrays
// +0x1c58/+0x1c98, capped at 7; the closest-dist dwords +0x1d4c/+0x1d50 start
// at the 0x501502f9 (~1e10f) pattern and end as FSQRT of the tracked minimum.
// SELF-TESTED - st_fortress.cpp.
// ----------------------------------------------------------------------------
void __attribute__((thiscall)) Fortress_ScanNearbyFortresses(CFortress *this_)
{
    uint8_t bFoundEnemy = 0;                                           // 0x004323c7 XOR BL,BL / [ESP+0xf]
    uint8_t bFoundAlly = 0;                                            // 0x004323ca
    float fRadius = this_->maxWeaponPower510 * g_fScanRadiusMul_53bdd0;
    if (fRadius < g_fScanRadiusMin_53bdd4)                             // 0x004323e9 FCOMP max()
        fRadius = g_fScanRadiusMin_53bdd4;
    float fRadiusSq = fRadius * fRadius;
    this_->targetFortCount1d38 = 0;                                    // 0x004323f1..
    this_->targetFortCount1d3c = 0;
    this_->field1d48 = 0;                                              // bAITargetWithinScanRange
    uint32_t kFar = 0x501502f9u;                                       // ~1.0e10f init pattern (P095i)
    float fClosestEnemy, fClosestAlly;
    memcpy(&fClosestEnemy, &kFar, 4);                                  // +0x1d4c view (kept in a
    memcpy(&fClosestAlly, &kFar, 4);                                   //  float local; one view rule)
    CFortress *pAI = *(CFortress **)((uint8_t *)this_->regBlock1b34 + 0xf8); // CScriptVM::pFortressReg2
    if (pAI != NULL) {                                                 // 0x0043240e..428
        float fTargetDistSq = (float)CFortress_GetHorizontalDistanceSqTo(this_, pAI);
        if (fTargetDistSq < fRadiusSq)
            this_->field1d48 = 1;
    }
    CFortress **pEnemySlots = (CFortress **)&this_->primaryFortress;   // +0x1c38, 8 contiguous slots
    float *pEnemyDist = (float *)this_->auTargetFortData1_1c58;        // +0x1c58
    CFortress **pAllySlots = (CFortress **)this_->apTargetFortList2_1c78; // +0x1c78
    float *pAllyDist = (float *)this_->auTargetFortData2_1c98;         // +0x1c98
    for (CFortress *pOther = g_pEntityListHead_574c80;       // 0x00432454 list walk
         pOther != NULL; pOther = pOther->next)
    {
        if (pOther == this_)
            continue;
        float fDistSq = (float)CFortress_GetHorizontalDistanceSqTo(this_, pOther);
        if (pOther->team != this_->team) {                             // 0x00432479 CMP [ECX+0x2a0]
            if (!bFoundEnemy) {                                        // 0x00432487..4bb
                bFoundEnemy = 1;
                fClosestEnemy = fDistSq;
            } else if (fDistSq < fClosestEnemy) {
                fClosestEnemy = fDistSq;
            }
            if (fDistSq < fRadiusSq && this_->targetFortCount1d38 < 7) { // 0x004324bb..4fd, cap 7
                int32_t n = this_->targetFortCount1d38;
                pEnemySlots[n] = pOther;
                pEnemyDist[n] = (float)x87_fsqrt((long double)fDistSq);
                this_->targetFortCount1d38 = n + 1;
            }
        } else {                                                       // 0x004324ff..560 mirrored
            if (!bFoundAlly) {
                bFoundAlly = 1;
                fClosestAlly = fDistSq;
            } else if (fDistSq < fClosestAlly) {
                fClosestAlly = fDistSq;
            }
            if (fDistSq < fRadiusSq && this_->targetFortCount1d3c < 7) {
                int32_t n = this_->targetFortCount1d3c;
                pAllySlots[n] = pOther;
                pAllyDist[n] = (float)x87_fsqrt((long double)fDistSq);
                this_->targetFortCount1d3c = n + 1;
            }
        }
    }
    fClosestAlly = (float)x87_fsqrt((long double)fClosestAlly);        // 0x00432570..587 final FSQRTs
    fClosestEnemy = (float)x87_fsqrt((long double)fClosestEnemy);
    *(float *)&this_->field1d50 = fClosestAlly;
    *(float *)&this_->field1d4c = fClosestEnemy;
}
RE_REPLACE_SIG(0x004323c0, Fortress_ScanNearbyFortresses, "src/game/fortress.cpp", "83ec0c5356");

// ----------------------------------------------------------------------------
// 0x004325a0 Fortress_IsLineOfFireClearOfAllies (Ghidra name THIS session):
// __thiscall (ECX=this), 9 stack args RET 0x24, size 717 (P095i_prep). XZ-plane
// only: the startY/endY args are read nowhere (0x004325c3..620 uses only X/Z).
// Shot angle = Normalize(Atan2(endX-startX, endZ-startZ)); per nearby ally
// (list +0x1c78, count +0x1d3c, NULL entries skipped): |AngleDelta(allyAngle,
// shotAngle)| < cone, cone = Atan2(ally->radius, allyDist) * angleFactor; then
// mode 1: |shotDist - allyDist| < distFactor * ally->radius; mode 2:
// shotDist * distFactor > allyDist; any hit -> 0 (fire blocked), else 1.
// SELF-TESTED - st_fortress.cpp.
// ----------------------------------------------------------------------------
int __attribute__((thiscall)) Fortress_IsLineOfFireClearOfAllies(
    CFortress *this_,
    float fStartX, float fStartY, float fStartZ,
    float fEndX, float fEndY, float fEndZ,
    int32_t nCheckMode, float fDistFactor, float fAngleFactor)
{
    (void)fStartY; (void)fEndY;                                        // XZ-plane check (P095i)
    if (this_->targetFortCount1d3c == 0 || nCheckMode == 0)            // 0x004325a9..5bd
        return 1;
    // M144-3 (x87_intermediate_spill): the shot distance is NOT (float)dX*(float)dX.
    // dX stays on the 80-bit stack while 0x004325db FSTs a FLOAT copy into the
    // nCheckMode arg slot (E+0x1c; the mode itself already lives in ESI -
    // 0x00432625 MOV EAX,ESI), and only that copy is fed back as the second factor
    // (0x004325e3 FMUL dword [ESP+0x38]); x87expr 0x00432608:
    //   slot = sqrt(((E+0x4 - E+0x10) * slot[E+0x1c]) + ((E+0xc - E+0x18)*(E+0xc - E+0x18)))
    // - dZ keeps two 80-bit factors; FADDP+FSQRT stay 80-bit and the value rounds
    // exactly once at the FSTP dword 0x00432608.
    long double dX80 = (long double)fStartX - (long double)fEndX;
    volatile float dXf32 = (float)dX80;                                   // 0x004325db FST dword
    long double dZ80 = (long double)fStartZ - (long double)fEndZ;
    float fShotDist = (float)x87_fsqrt(dX80 * (long double)dXf32 + dZ80 * dZ80); // 0x004325c3..608
    float fShotAngle = FastMath_Atan2(fEndX - fStartX, fEndZ - fStartZ);  // 0x0043260d
    FastMath_NormalizeAngleRadians(&fShotAngle);                       // 0x0043261a ECX=&slot
    CFortress **pAllies = (CFortress **)this_->apTargetFortList2_1c78; // +0x1c78 ally list
    if (nCheckMode != 1 && nCheckMode != 2)                            // 0x00432625 switch: 1 ->
        return 1;                                                      // 0x00432739, 2 -> 0x00432635
    for (int32_t i = 0; i < this_->targetFortCount1d3c; ++i) {
        CFortress *pAlly = pAllies[i];                                 // both arms test NULL first
        if (pAlly == NULL)
            continue;
        // M144-3: same spill form as the shot distance - 0x00432673/0x00432777 FST
        // the float aX copy into E+0x1c, x87expr 0x004326a2/0x004327a6 multiplies the
        // 80-bit aX by that copy while aZ keeps two 80-bit factors; one FSTP round
        // (the allyDist slot re-read by the mode gates below).
        long double aX80 = (long double)fStartX - (long double)pAlly->posX;
        volatile float aXf32 = (float)aX80;
        long double aZ80 = (long double)fStartZ - (long double)pAlly->posZ;
        float fAllyDist = (float)x87_fsqrt(aX80 * (long double)aXf32 + aZ80 * aZ80);
        float fAllyAngle = FastMath_Atan2(pAlly->posX - fStartX, pAlly->posZ - fStartZ);
        float fConeHalf = FastMath_Atan2(pAlly->radius, fAllyDist) * fAngleFactor;
        FastMath_NormalizeAngleRadians(&fAllyAngle);
        float fAngleDiff = FastMath_AngleDeltaRadians(fAllyAngle, fShotAngle); // 0x004326d8/0x004327dc
        if (fAngleDiff < 0.0f)                                         // fabs pair (0053bd3c zero)
            fAngleDiff = -fAngleDiff;
        // M144-3 (x87_nan_compare_flags): the cone gates test C0 only -
        // 0x004326f6 FCOMP / 0x004326fc TEST AH,0x1 / 0x004326ff JZ 0x00432718 (mode 2)
        // and 0x004327fa FCOMP / TEST AH,0x1 / JZ 0x00432831 (mode 1): unordered (a NaN
        // cone or NaN angle) takes the INNER test, while a C `<` skipped the ally.
        if (x87_c0((long double)fAngleDiff, (long double)fConeHalf)) {
            if (nCheckMode == 1) {                                     // 0x00432805..82f
                float fDistDiff = fShotDist - fAllyDist;
                if (fDistDiff < 0.0f)
                    fDistDiff = -fDistDiff;
                // M144-3: 0x00432828 FCOMPP / 0x0043282c TEST AH,0x1 / 0x0043282f JNZ
                // 0x00432852: C0 again - unordered BLOCKS the shot (return 0), the C
                // `threshold > diff` evaluated false and kept scanning.
                if (x87_c0((long double)fDistDiff,
                           (long double)fDistFactor * (long double)pAlly->radius))
                    return 0;
            } else {                                                   // 0x00432701..712
                // Verified this session: 0x00432709 FCOMP / 0x0043270f TEST AH,0x41 /
                // 0x00432712 JZ 0x00432852 - block only when STRICTLY greater ordered;
                // NaN (0x41 set) does not jump -> the C `>` already matches here.
                if (fShotDist * fDistFactor > fAllyDist)
                    return 0;
            }
        }
    }
    return 1;
}
RE_REPLACE_SIG(0x004325a0, Fortress_IsLineOfFireClearOfAllies, "src/game/fortress.cpp", "83ec0c5355");

// ----------------------------------------------------------------------------
// I109 chunk 3 (session 555, M095b / P095g+P095f preps): the two small
// NOT-TESTABLE render helpers, ASM-CHECKED in full (Ghidra disassemble THIS
// session). Prototypes of REBUILT callees (global-scope definitions in
// renderqueue.cpp / sky.cpp; fortress.cpp's anonymous namespace closed at
// line 140, so these match their mangling):
int __attribute__((thiscall)) CSceneRenderQueue_EnqueueUnitModelInstance(void *self, void *pInst, int nUnitType); // 0x004c7610 RET 8
#define Proj_SubmitRender \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pRenderQueue), 0x00469cb0) // REBUILT projectile.cpp:1196 (scenevis.cpp:28 same macro)
int32_t __attribute__((stdcall)) CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse(void *vertices, int32_t count, int32_t resetDiffuse); // 0x004d5810 RET 0xc

// ----------------------------------------------------------------------------
// 0x00431b30 Fortress_RenderAllComponentsAndEffects (Ghidra name THIS session):
// __thiscall (ECX=this, stack: render queue, RET 0x4 at 0x00431ba8), size 123.
// ASM-CHECKED full disassembly this session: component loop EDI=0..slot-1 where
// the slot [ESP+0x10] = componentCount(+0x3d8c) read ONCE at 0x00431b39 (JLE
// skip), but the element choice RE-READS [EBX+0x3d8c] at 0x00431b4b (i >= that
// -> ESI = NULL, then 0x00431b60 MOV ECX,[ESI+0x54c] faults - kept). The value
// enqueued is &comp->localMatrix (LEA EAX,[ESI+0x48] 0x00431b66 - the prep's
// "pComp->modelInstance" REJECTED: nothing reads +0x0d8 here), and the type is
// MOVSX word [comp->def(+0x54c) + 0x48] (0x00431b69). aimMatrixValid(+0x44c)
// and screenPosValid(+0x51c) are zeroed per component AFTER the call (0x00431b79
// /7f, XOR EAX,EAX). Effects: walk projList0d4 through +0x00 (0x00431b8b..9d),
// thiscall ECX=proj PUSH queue CALL 0x00469cb0 (REBUILT Proj_SubmitRender).
// NOT TESTABLE (live render queue + model instances) - not run in game.
// ----------------------------------------------------------------------------
void __attribute__((thiscall)) Fortress_RenderAllComponentsAndEffects(CFortress *this_, void *pQueue)
{
    int32_t nCount = this_->componentCount;                        // 0x00431b39 -> [ESP+0x10]
    if (nCount > 0) {                                              // 0x00431b43/49
        for (int32_t i = 0; ; ++i) {
            CFortressComponent *pComp;
            if (i < this_->componentCount)                         // 0x00431b4b RE-READ bound
                pComp = this_->components3d90[i];                  // 0x00431b53-59
            else
                pComp = NULL;                                      // 0x00431b5e; fault at def kept
            int16_t nUnitType = *(int16_t *)((uint8_t *)pComp->def + 0x48); // 0x00431b60/69 MOVSX
            CSceneRenderQueue_EnqueueUnitModelInstance(pQueue, pComp->localMatrix, nUnitType); // 0x00431b66 LEA +0x48, CALL 0x004c7610
            pComp->aimMatrixValid = 0;                             // 0x00431b79 [ESI+0x44c]
            pComp->screenPosValid = 0;                             // 0x00431b7f [ESI+0x51c]
            if (i >= nCount - 1)                                   // 0x00431b85/89 CMP EDI,slot
                break;
        }
    }
    for (CProjectileOrEffect *pProj = this_->projList0d4;          // 0x00431b8b list head
         pProj != NULL; pProj = pProj->next)                       // 0x00431b9d +0x00 link
        Proj_SubmitRender(pProj, pQueue);                          // 0x00431b98 CALL 0x00469cb0
}
RE_REPLACE_SIG(0x00431b30, Fortress_RenderAllComponentsAndEffects, "src/game/fortress.cpp", "51538bd955");

// ----------------------------------------------------------------------------
// 0x00431bb0 Fortress_ResetAllRockVertexColors (Ghidra name THIS session):
// __cdecl, RET (0x00431bdc), size 45. ASM-CHECKED full disassembly this
// session: walk the fortress list 0x00574c80; per fortress PUSH 0, PUSH
// [f+0x3da8], PUSH [f+0x3da4], MOV ECX,0x005be600, CALL 0x004d5810 (the fog/
// sky renderer with hardcoded object - its rebuilt stdcall form needs no ECX).
// P095g's "thiscall with fog object arg" form replaced by the sky.h:425
// stdcall prototype. NOT TESTABLE (needs the fog renderer state) - checked
// against the asm instead.
// ----------------------------------------------------------------------------
void __cdecl Fortress_ResetAllRockVertexColors(void)
{
    for (CFortress *pFort = g_pEntityListHead_574c80;    // 0x00431bb1
         pFort != NULL; pFort = pFort->next)                       // 0x00431bd5 +0x00 link
        CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse(          // 0x00431bc7-d0 PUSH 0x0,
            pFort->rockMeshVerts3da4,                              //   count [3da8], verts [3da4]
            pFort->rockMeshVertCount3da8,
            0);
}
RE_REPLACE_SIG(0x00431bb0, Fortress_ResetAllRockVertexColors, "src/game/fortress.cpp", "568b35804c");

// ===========================================================================
// I109 chunk (M095b, P095f prep): 0x00431710 Fortress_RenderRockMeshAndShadow.
// Body 0x00431710..0x00431b2f read IN FULL from decomp/strat_all.asm THIS session
// (asm lines 64977..65316). Prologue PUSH EBX/EBP/ESI/EBI...: SUB ESP,0x10 +
// PUSH EBX/EBP/ESI/EDI (0x00431715-1f), ESI = ECX = this; epilogue
// POP EDI/ESI/EBP/EBX; ADD ESP,0x10; RET at 0x00431b28-2f -> __thiscall, RET 0.
// EBX = 0xffffffff (OR EBX,0xffffffff 0x00431738) doubles as the fieldB0 == -1
// compare and the fog "no specular / white" fill.
// ===========================================================================

// --- globals read/written by 0x00431710 (all asm-pinned THIS session) -------
// 0x005be1b8 = g_LODTableInstance (globals.h): its FIRST dword is CMP'd with 2 at
// 0x0043175d - rock lighting is skipped when it is 2.
#define g_nRockQuality_5be1b8           (*(const int32_t *)(g_LODTableInstance))
// The 16-byte rock-surface style table at 0x005492a8: SAME layout as explore.cpp's
// FortressHexMatDef (explore.cpp:2939) - repo per-TU copy convention (sky.h:40-41).
struct FortressHexMatDef {             // entry = g_aFortHexMatDefs_5492a8[styleIdx]
    char      *matName;                // +0x00 (ECX of FindByName, 0x00431951 [EDI+0x5492a8])
    char      *texName;                // +0x04 (0x00431968 [EDI+0x5492ac])
    void      *matData;                // +0x08 (unused here)
    int32_t    texFlag;                // +0x0c (unused here)
};
static_assert(sizeof(FortressHexMatDef) == 0x10, "FortressHexMatDef (fortress.cpp copy)");

// --- external callees (canonical names; registrations live in other TUs) ----
#define CMaterialAsset_FindByName \
    RE_FUNC(void *(__attribute__((fastcall)) *)(const char *name, void *listHead), 0x004d43c0)  // ECX/EDX, RET 0 (explore_render.cpp:1991 RE_REPLACE)
#define CTextureAsset_FindByName \
    RE_FUNC(void *(__attribute__((fastcall)) *)(const char *name, void *listHead), 0x004d4420)  // ECX/EDX, RET 0 (explore_render.cpp:2012)
#define Explore_RenderActiveFortressOverlays \
    RE_FUNC(void (__cdecl *)(void), 0x004a6a10)                                                // RET 0 (explore.cpp:1769)
#define CFortressShadowRenderer_UpdateAndRender \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pDev, void *pViewport, \
                                               const void *pViewMat, float fX, float fY, float fZ), \
            0x004d1b30)                                                                        // ECX + 6 stack, RET 0x18 (renderqueue.cpp:3058)

// IDirect3DDevice2 (g_pRenderContext_5fd490) vtable slots used here (obb.h Com_Slot):
typedef HRESULT(__stdcall *D3DDev2_SetTransformFn)(void *dev2, uint32_t state, const void *pMat);      // +0x68
typedef HRESULT(__stdcall *D3DDev2_SetLightStateFn)(void *dev2, uint32_t state, uint32_t val);          // +0x64
typedef HRESULT(__stdcall *D3DDev2_SetRenderStateFn)(void *dev2, uint32_t state, uint32_t val);         // +0x5c
typedef HRESULT(__stdcall *D3DDev2_DrawIndexedPrimitiveFn)(void *dev2, uint32_t primType, uint32_t vtu,
                                                           void *pVerts, uint32_t nVerts,
                                                           const uint16_t *pIdx, uint32_t nIdx,
                                                           uint32_t flags);                              // +0x78

void __attribute__((thiscall)) Fortress_RenderRockMeshAndShadow(CFortress *this_) {
    // 00431710-22: this == viewed fortress ([*0x5bde80] = cam->targetFortress)?
    CCameraController *pCam = (CCameraController *)g_pCameraController_5bde80;
    if (pCam->targetFortress == this_ && pCam->mode38 == 0) {   // 00431724-29: [cam+0x38] == 0
        Explore_RenderActiveFortressOverlays();                 // CALL 0x004a6a10 0043172b
        pCam = (CCameraController *)g_pCameraController_5bde80; // 00431730 re-read
    }
    // 00431735-4b: cache eye pos (cam+0x70/0x74/0x78) into [ESP+0x14/0x18/0x1c]
    float camX = pCam->eyeX_70;
    float camY = pCam->eyeY_74;
    float camZ = pCam->eyeZ_78;

    if (this_->fieldB0 != -1) {                        // 0043174f-57: JZ -> 0x00431896
        // 0043175d-83: rock lighting gate; CALL 0x004308f0 when dist2 < 0x0053bdc8
        if (g_nRockQuality_5be1b8 != 2 &&
            (g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0) &&
            g_bSkipTerrainRender_5b7888 == 0) {
            // 00431785-af: FLD/FSUB stay 80-bit; the FST/FMUL pair at 0043179d/7a5
            // rounds ONLY the first term's second factor to float (dz*dz is 80x80).
            ld dx = (ld)camX - (ld)this_->posX;
            ld dz = (ld)camZ - (ld)this_->posZ;
            ld dist2 = dx * (ld)(float)dx + dz * dz;
            if (x87_c0(dist2, (ld)g_dRockLightDistSq_53bdc8))   // FCOMP qword, TEST AH,1 (C0 incl NaN)
                CFortress_UpdateRockMeshVertexLighting(this_);  // CALL 0x004308f0 004317c0 (this TU)
        }

        // 004317c5-894: rock vertex specular/fog colours (CFogTableManager sky.h)
        CFogTableManager *fog = (CFogTableManager *)g_FogTableManager_5be600;
        int32_t nMode = fog->fogMode;                  // MOV EAX,[0x005be600] (object base, not a ptr)
        if (nMode != 1) {                              // 004317ca JZ -> 0x00431896
            int32_t nVerts = this_->rockMeshVertCount3da8;   // loaded 004317d3, before the mode==0 jump
            uint8_t *pVerts = (uint8_t *)this_->rockMeshVerts3da4;
            if (nMode != 0 && fog->hw_table_fog == 0 && fog->table_fog_ok == 0) {
                if (nMode == 2) {
                    // 00431808-51: idx = ftol((tx^2+tz^2 - start_sq) * range_term), clamp 0..0x5f;
                    // tx = xform6c[12] (+0x9c) also re-rounded, tz = xform6c[14] (+0xa4).
                    ld tx = (ld)this_->xform6c[12];
                    ld tz = (ld)this_->xform6c[14];
                    ld d2 = tx * (ld)(float)tx + tz * tz;
                    int32_t idx = x87_ftol((d2 - (ld)fog->start_sq) * (ld)fog->range_term);
                    if (idx < 0) idx = 0;              // TEST/JGE + XOR 0043183b-41
                    if (idx > 0x5f) idx = 0x5f;        // 00431843-48
                    uint32_t spec = fog->table[idx];   // [EAX*4+0x5be640] 0043184d
                    if (fog->init_caps_p3_zero != 0 && (spec & 0xff) >= 0x60)
                        spec = 0xffffffff;             // 00431854-69 (EBX)
                    for (int32_t i = 0; i < nVerts; ++i)   // 0043186b-7c: stride 0x20, store +0x14
                        *(uint32_t *)(pVerts + 0x14 + 0x20 * i) = spec;
                } else {
                    // 0043187e-94: other non-zero modes: +0x10 = 0xffffffff, +0x14 = 0
                    for (int32_t i = 0; i < nVerts; ++i) {
                        *(uint32_t *)(pVerts + 0x10 + 0x20 * i) = 0xffffffffu;
                        *(uint32_t *)(pVerts + 0x14 + 0x20 * i) = 0;
                    }
                }
            }
        }
    }

    // 00431896-aa: renderable gate: flags bit 0x100 set AND unk7784 == 0
    // (both exits jump to 0x00431ab5).
    if ((this_->flags & 0x100) != 0 && this_->unk7784 == 0) {
        // 004318b0-d9: execute #1 - rock-state execute buffer on device1 when not active
        if (g_bTerrainInitExecBufRun_5be63c == 0 && g_pTerrainInitExecBuf_5be634 != NULL) {
            Com_Slot<D3DDev_ExecuteFn>(g_pD3DDevice_5fd48c, 0x20)(
                g_pD3DDevice_5fd48c, g_pTerrainInitExecBuf_5be634, g_pD3DViewport_5b719c, 2);
            g_bTerrainInitExecBufRun_5be63c = 1;       // 004318d9
        }
        // 004318e3-f1: SetTransform(1 = WORLD, &xform6c) on device2
        Com_Slot<D3DDev2_SetTransformFn>(g_pRenderContext_5fd490, 0x68)(
            g_pRenderContext_5fd490, 1, this_->xform6c);

        // 004318f4-3e: desired rock-surface style index
        int32_t nStyle;
        uint32_t f2e0 = this_->flags2e0;
        if (((CCameraController *)g_pCameraController_5bde80)->targetFortress == this_ &&
            (f2e0 & 1) != 0 && (f2e0 & 2) == 0) {
            nStyle = (f2e0 & 0x10) != 0 ? 0xa : 9;     // MOV EBP,9 0043190d before TEST AL,0x10
        } else if ((f2e0 & 0x10) != 0) {
            nStyle = 8;                                // 0043191b-24
        } else {
            nStyle = *(const int32_t *)&this_->byteAC; // dword at 0xac (byteAC + 3 pad bytes) 00431931
            if (this_->buildActive2a4 != 0) nStyle += 4;   // 00431937-3b
        }
        if (nStyle != this_->fieldB0) {                // 0043193e-44
            const FortressHexMatDef *def = &g_aFortHexMatDefs_5492a8[nStyle];
            this_->rockMaterial0b4 =
                CMaterialAsset_FindByName(def->matName, (void *)g_pMaterialAssetList_5bdd78);
            void *tex = CTextureAsset_FindByName(def->texName, (void *)g_pTextureAssetList_5bdd7c);
            uint32_t hTex = 0;
            if (tex != NULL) {                         // asset -> +0x08 -> +0x08 chain, both guarded
                void *inner = *(void **)((uint8_t *)tex + 0x08);
                if (inner != NULL) {
                    uint32_t h = *(uint32_t *)((uint8_t *)inner + 0x08);
                    if (h != 0) hTex = h;
                }
            }
            this_->rockTexHandle0b8 = hTex;            // 00431985 / 0043198d
            this_->fieldB0 = nStyle;                   // 00431997
        }

        // 0043199d-b1: SetLightState(1 = MATERIAL, material->+0x08) - NO null guard on
        // rockMaterial0b4 in the original (MOV EDX,[ESI+0xb4]; MOV EDX,[EDX+8]).
        uint32_t hMat = *(const uint32_t *)((const uint8_t *)this_->rockMaterial0b4 + 0x08);
        Com_Slot<D3DDev2_SetLightStateFn>(g_pRenderContext_5fd490, 0x64)(
            g_pRenderContext_5fd490, 1, hMat);

        // 004319b4-f2: render states: (4,1) (1,handle) (0x15,2) (0x29,0)
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(g_pRenderContext_5fd490, 4, 1);
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(
            g_pRenderContext_5fd490, 1, this_->rockTexHandle0b8);
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(g_pRenderContext_5fd490, 0x15, 2);
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(g_pRenderContext_5fd490, 0x29, 0);

        // 004319f5-a51: last-rendered rock stats; [0x574c78] written AGAIN when
        // vertCount + 0x100 != vertCap (CONFIRMED duplicate, 00431a4b-51).
        g_nLastRockVerts_574c9c = this_->rockMeshVertCount3da8;
        g_nRockVertCap_574cbc = this_->rockMeshVertCap3dac;
        g_nLastRockTris_574c78 = this_->rockMeshTriCount3db4;
        g_nLastRockBaseTris_574cdc = this_->rockMeshBaseTri3db8;
        g_pLastRockFort_574c70 = this_;
        g_pLastRockVerts_574cd8 = this_->rockMeshVerts3da4;
        if (this_->rockMeshVertCount3da8 + 0x100 != this_->rockMeshVertCap3dac)
            g_nLastRockTris_574c78 = this_->rockMeshTriCount3db4;

        // 00431a57-85: DrawIndexedPrimitive(TRIANGLELIST=4, LVERTEX=2, verts, vertCount,
        // indices, triCount*3, flags 8)
        Com_Slot<D3DDev2_DrawIndexedPrimitiveFn>(g_pRenderContext_5fd490, 0x78)(
            g_pRenderContext_5fd490, 4, 2, this_->rockMeshVerts3da4,
            this_->rockMeshVertCount3da8, this_->rockMeshIndices3dbc,
            (uint32_t)this_->rockMeshTriCount3db4 * 3, 8);

        // 00431a88-b2: restore render states: (4,0) (0x15,1) (0x29,1)
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(g_pRenderContext_5fd490, 4, 0);
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(g_pRenderContext_5fd490, 0x15, 1);
        Com_Slot<D3DDev2_SetRenderStateFn>(g_pRenderContext_5fd490, 0x5c)(g_pRenderContext_5fd490, 0x29, 1);
    }

    // 00431ab5-23: terrain shadow pass
    if (this_->shadowRenderer467c != NULL) {
        void *pDev1 = g_pD3DDevice_5fd48c;             // 00431ac5: read BEFORE the exec gate
        if (g_bTerrainInitExecBufRun_5be63c != 0 && g_pDefaultStateExecBuf_5be638 != NULL) {
            Com_Slot<D3DDev_ExecuteFn>(pDev1, 0x20)(
                pDev1, g_pDefaultStateExecBuf_5be638, g_pD3DViewport_5b719c, 2);
            pDev1 = g_pD3DDevice_5fd48c;               // 00431ae8 re-read AFTER the call
            g_bTerrainInitExecBufRun_5be63c = 0;       // 00431aed
        }
        // PUSH 0x558e08 / viewport / device; ECX = renderer; 3 eye floats in a
        // SUB ESP,0xc scratch block (00431af7-b23); RET 0x18.
        CFortressShadowRenderer_UpdateAndRender(
            this_->shadowRenderer467c, pDev1, g_pD3DViewport_5b719c,
            (const void *)&g_ViewMat_00558e08, camX, camY, camZ);
    }
}
RE_REPLACE_SIG(0x00431710, Fortress_RenderRockMeshAndShadow, "src/game/fortress.cpp", "a180de5b00");

// ===========================================================================
// I109 chunk (M095b, P095h prep): 0x00431be0 Fortress_UpdateComponentsAndPowerDistribution.
// Body 0x00431be0..0x00432391 read IN FULL from decomp/strat_all.asm THIS session
// (asm lines 65391..65952, switch table at 0x00432394 read via Ghidra read_memory).
// SUB ESP,0x18 + PUSH EBX/EBP/ESI/EDI; RET 0 (second epilogue at 0x0043238a-91,
// also the count==0 / gate-fail exit). ESI = this, EBP = 0 early (XOR 0x00431be8).
// ===========================================================================


#define CPowerGridManager_DistributePowerAndEnergy  RE_FUNC(void (__attribute__((thiscall)) *)(void *pGridMgr), 0x00443610)   // RET 0 (MOV ECX,[ESI+0x3d94] 0x00431e5f)
#define CFortressComponent_ProcessIncomingNetPacketsAndTick \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x0041eba0) // RET 0 (d3dapp.cpp:6466 RE_REPLACE canonical)
#define CFortressComponent_UpdateTick  RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x00440850) // RET 0 0x0043218e
#define CFortressComponent_RepairHealth  RE_FUNC(long double (__attribute__((thiscall)) *)(CFortressComponent *, float, int32_t), 0x00442fb0) // RET 8, result popped by FSTP ST0 0x00432266
#define CFortressComponent_ApplyDamage \
    RE_FUNC(long double (__attribute__((thiscall)) *)(CFortressComponent *, float, uint32_t), 0x00442e30) // RET 8 (menu.cpp:386 canonical)
#define SoundAccumChannel RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0) // RET 4 (msound.cpp:2580 canonical)
#define Proj_SpawnEffect \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, const void *, void *, int32_t), 0x00466e50) // RET 0x10 (projectile.cpp:291 canonical)

void __attribute__((thiscall)) Fortress_UpdateComponentsAndPowerDistribution(CFortress *this_) {
    this_->attract = 1.0f;                 // 00431beb: MOV dword [ESI+0x1c10],0x3f800000
    if (this_->isActive == 0) {            // 00431bf5: the NOT-local-authority branch
        int32_t nBound = this_->componentCount;
        int32_t i = 0;
        if (nBound > 0) {                  // JLE -> 0x0043238a (second epilogue)
            do {
                CFortressComponent *pComp =
                    (i < this_->componentCount) ? this_->components3d90[i] : NULL; // clamp 00431c0d-20
                CFortressComponent_ProcessIncomingNetPacketsAndTick(pComp);  // CALL 0x0041eba0 00431c24
                if (pComp->unk444 != 0) {  // 00431c29: read through pComp FIRST (faults if NULL, as orig)
                    if (pComp != NULL) {   // 00431c33 redundant orig TEST
                        CFortressComponent_Dtor(pComp);   // CALL 0x0043f730
                        Mem_Free(pComp);                  // CALL 0x00523220
                    }
                    nBound = this_->componentCount;       // 00431c47 re-read
                    --i;                                  // 00431c4d DEC / 0x00431c4e INC pair
                }
                ++i;
            } while (i < nBound);
        }
        return;                            // 00431c53-5a
    }

    // ---- shield dome effect (00431c5b-d56) --------------------------------
    CProjectileOrEffect *pShield = this_->proj1b0;
    if ((this_->flags2e0 & 0x8) != 0) {
        if (pShield == NULL) {
            this_->proj1b0 = this_->proj0e4;          // 00431c7e store BEFORE the JZ 00431c84
            if (this_->proj1b0 != NULL) {
                pShield = this_->proj1b0;
                pShield->hexRow14c = 0x10;            // 00431c90 [EAX+0x14c]
                pShield->hexCol150 = 0x10;            // 00431ca2 [EDX+0x150]
                int32_t nParity = this_->proj1b0->hexCol150 & 1;   // 00431cb3/8bbf.. AND 1
                // 00431cc3-cf6 x87: v0 = hexRow*hexColStep + parity*hexHalfW - hexHalfW*32
                long double v0 = (long double)pShield->hexRow14c * (long double)g_fHexColStep_53bd30
                               + (long double)nParity * (long double)g_fHexHalfWidth_574ca0
                               - (long double)g_fHexHalfWidth_574ca0 * (long double)g_fThirtyTwo_53bd74;
                // v2 (00431cf8-00431d25): hexHalfD*32 - hexCol*rowStepZ
                long double v2 = (long double)g_fHexHalfDepth_574c7c
                               * (long double)g_fThirtyTwo_53bd74
                               - (long double)pShield->hexCol150 * (long double)g_fHexRowStepZ_574cf4;
                // 0x00431cae LEA EDX,[ESP+0x20] before 3 pushes (0xc); [ESP+0x2c/30/34] = vBlk[0..2].
                float vBlk[3];
                vBlk[0] = (float)v0;                 // FSTP [ESP+0x2c] -> EDX[0]
                vBlk[1] = 0.1f;                      // MOV 0x3dcccccd at 0x00431d1b -> EDX[1]
                vBlk[2] = (float)v2;                 // FSTP [ESP+0x34] -> EDX[2]
                Proj_SpawnEffect(pShield, g_ShieldDomeArchetype_005afd30, vBlk, this_, 0);
                // 00431d2e-40: scale = radius * 0x00577930; EAX = [ESI+0x1b0] RE-READ, no guard
                float fScale = (float)((long double)this_->radius * (long double)g_fNetEffectScale_577930);
                this_->proj1b0->anim[1] = fScale;    // [EAX+0xa8]
            }
        }
    } else if (this_->proj1b0 != NULL) {   // 00431d48-56
        this_->proj1b0->pendingDestroy = 1;          // [EAX+0x1c0]
        this_->proj1b0 = NULL;
    }

    // ---- cheat flags -> state flags (00431d5c-dc0) -------------------------
    this_->flags2e0 &= 0xff85ffe0u;                  // 00431d62-70
    uint32_t uCheats = this_->flags1d7c;
    if (uCheats != 0) {
        if ((uCheats & 0x800) != 0)   this_->flags2e0 |= 0x1;       // TEST CH,0x8
        if ((uCheats & 0x1000) != 0)  this_->flags2e0 |= 0x4;
        if ((uCheats & 0x4000) != 0)  this_->flags2e0 |= 0x80000;
        if ((uCheats & 0x8000) != 0)  this_->flags2e0 |= 0x100000;
        if ((uCheats & 0x10000) != 0) this_->flags2e0 |= 0x200000;
    }

    // ---- status timers (00431dca-e5d) --------------------------------------
    // nine consecutive dwords 0x16c..0x18c (field16c/field170/i174/field178[6] in
    // component.h); flag map CONFIRMED from the switch table at 0x00432394
    // (Ghidra read_memory THIS session): idx 1..8 -> 0x2,0x1,0x8,0x20000,0x80000,
    // 0x100000,0x200000,0x400000; idx 0 no flag.
    static const uint32_t k_timerFlag[9] = {0, 0x2, 0x1, 0x8, 0x20000, 0x80000,
                                            0x100000, 0x200000, 0x400000};
    uint32_t *pTimers = &this_->field16c;  // 00431dcc LEA ECX,[ESI+0x16c]
    for (int32_t idx = 0; idx < 9; ++idx) {
        if (pTimers[idx] != 0) {
            pTimers[idx] -= 1;
            this_->flags2e0 |= k_timerFlag[idx];   // OR is a no-op for idx 0
        }
    }

    // ---- power grid (00431e5f-77) ------------------------------------------
    if (this_->powerGridMgr3d94 != NULL &&
        (this_->flags & 0x200000) == 0 && (this_->flags & 0x400000) != 0)
        CPowerGridManager_DistributePowerAndEnergy(this_->powerGridMgr3d94);

    // ---- cheat bonus stats (00431e7c-a0) -----------------------------------
    uCheats = this_->flags1d7c;
    this_->turnThrustBits2ac = 0;
    this_->fwdThrustBits2bc = 0;
    if ((uCheats & 0x80) != 0) {
        this_->fwdThrustBits2bc = 0x42480000;   // 50.0f bits (dword stores)
        this_->turnThrustBits2ac = 0x42480000;
    }

    // ---- zero/reset block + repair pool (00431ea6-f01) ---------------------
    this_->byte498 = 0;
    this_->passiveTurnThrustBits2b0 = 0;
    this_->passiveFwdThrustBits2c8 = 0;
    this_->brakeThrustBits2c0 = 0;
    this_->boostThrustBits2c4 = 0;
    // FLD [0x4d4]; FCOMP [0x53bd3c]; JNZ on C3 -> zero; else COPY the dword at *[0xcc]
    if (x87_c3((long double)this_->capFloatstone4d4, 0.0L))
        this_->field2d4 = 0;
    else
        this_->field2d4 = *this_->pFieldCc;
    this_->field2dc = 0;
    this_->field2d8 = 0;
    if ((uCheats & 0x100) != 0)          // 00431ef0 TEST CH,1
        this_->field2d4 = 0x461c4000;    // 10000.0f bits

    // ---- damaged-component scan (00431f0b-51) ------------------------------
    this_->field2e8 += 1;
    *(uint32_t *)&this_->byte2cc = 0;               // DWORD store (fortress.cpp:926 precedent)
    int32_t nCompCount = this_->componentCount;
    for (int32_t i = 0; i < nCompCount; ++i) {
        CFortressComponent *pComp =
            (i < this_->componentCount) ? this_->components3d90[i] : NULL;
        if ((pComp->stateFlags & 0x4) != 0)         // TEST byte [ECX+0x438],4
            *(uint32_t *)&this_->byte2cc += 1;
    }

    // ---- damage-state voice cues (00431f53-9b) ------------------------------
    if (this_ == *(CFortress ** volatile)g_pCameraController_5bde80) {
        uint32_t nDmg = *(uint32_t *)&this_->byte2cc;
        uint32_t nPrev = *(uint32_t *)&this_->byte2d0;
        if (nDmg == 0) {
            if (nPrev != 0) SoundAccumChannel(g_SoundMgr_5b78c8, 0xa6);
        } else {
            if (nPrev == 0) SoundAccumChannel(g_SoundMgr_5b78c8, 0xa5);
        }
    }

    this_->sum4fc = 0.0f;
    *(uint32_t *)&this_->byte2d0 = *(uint32_t *)&this_->byte2cc;   // 00431fa9 dword store
    this_->sum500 = 0.0f;
    nCompCount = this_->componentCount;

    // ---- core floatstone destruction (00431faf-0x432103) --------------------
    // 0x00431fe2 reads a dword at +0x4fc4 - INSIDE the hexFlags4784 grid (cell
    // [16][16]); the floatstone alive-counter store site is not reversed yet, so
    // read the slot by address (component.h histRingIdx494 precedent for size-overlapping reads).
    const int32_t nAlive4fc4 = *(const int32_t *)((const uint8_t *)this_ + 0x4fc4);
    if (this_->coreComponent != NULL &&
        (nCompCount == 1 || this_->unk198 != 0) &&
        (nAlive4fc4 == 0 || this_->unk198 != 0)) {
        CFortress_RebuildAllHexNeighborMasks(this_);          // CALL 0x004359c0 00431ff8
        CFortressComponent *pCore = this_->coreComponent;
        // soundX/Y/Z around the core component's local offset, THIS fortress' frame
        // (00431ffd-0x4320bc; the 2nd FastMath_Cos pair recomputes the same value)
        float fCosShift = FastMath_Cos((float)((long double)this_->heading
                                               - (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34));
        float fCosYaw = FastMath_Cos(this_->heading);
        float fSoundX = (float)((long double)fCosYaw * (long double)pCore->localPos.x
                                + (long double)fCosShift * (long double)pCore->localPos.z
                                + (long double)this_->posX);
        fCosShift = FastMath_Cos((float)((long double)this_->heading
                                         - (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34));
        fCosYaw = FastMath_Cos(this_->heading);
        float fSoundZ = (float)((long double)fCosYaw * (long double)pCore->localPos.z
                                + (long double)this_->posZ
                                - (long double)fCosShift * (long double)pCore->localPos.x);
        SoundSetChannelPos(g_SoundMgr_5b78c8, 0, fSoundX, this_->posY, fSoundZ, 0);
        pCore = this_->coreComponent;                  // 004320c1.. re-read [ESI+0xbc] each store
        pCore->unk3dc = 1; pCore->unk3e4 = 1; pCore->unk3e0 = 1; pCore->unk444 = 1;
        pCore->pad_3f8 = this_->b12c;                  // 004320f7-0fd: byte from [ESI+0x12c]
    }

    // ---- component tick / totals loop (00432103-0x004321c1) ----------------
    if (nCompCount > 0) {
        int32_t nBound = nCompCount;
        for (int32_t i = 0; i < nBound; ) {
            CFortressComponent *pComp =
                (i < this_->componentCount) ? this_->components3d90[i] : NULL; // 0043210d clamp
            if ((this_->flags & 0x200000) != 0) pComp->energy = 0.0f;   // 00432122-2d (EBX zeroed)
            if (pComp->ownerFortress == this_) {           // 00432137: +0x3f4, NOT +0x3f0
                this_->sum4fc = (float)((long double)pComp->curHealth550 + (long double)this_->sum4fc);
                this_->sum500 = (float)((long double)pComp->energy + (long double)this_->sum500);
            }
            if (g_TickInFrame == 0) {                      // 00432163 CMP [0x00574cd0],0
                pComp->powered198 = 0;
                pComp->weapon19c = 0;
                pComp->autoAimClearLoS1a0 = 0;             // 00432163 block; +0x1a0/+0x1a4
                pComp->autoAimed1a4 = 0;                   //   named I115 s145 (0x00441290)
            }
            if ((this_->flags & 0x400000) != 0) CFortressComponent_UpdateTick(pComp);      // 00432183-8e
            if (pComp->unk444 != 0) {                     // 00432193 (CMP against the 0ed EBX)
                if (pComp != NULL) {
                    CFortressComponent_Dtor(pComp);
                    Mem_Free(pComp);
                }
                nBound = this_->componentCount;           // 004321af re-read
                --i;
            }
            ++i;                                          // 004321be INC / 0x004321bf CMP
        }
    }

    // ---- repair the damaged components (004321c7-0x00432384) ----------------
    uint32_t nDamaged = *(uint32_t *)&this_->byte2cc;
    if (nDamaged != 0 && (this_->flags & 0x200000) == 0 && (this_->flags & 0x400000) != 0) {
        // repair-per-component = (pool 0x2dc + 0x2d8 + 0x2d4, bits read AS FLOATS
        // here while stored as bits above) / (float)nDamaged: FADD/FADD build the
        // 80-bit SUM, only THEN FDIVP by the FILD'd count (004321f2-216), FSTP rounds.
        float fRepair = (float)(((long double)*(const float *)&this_->field2dc
                                 + (long double)*(const float *)&this_->field2d8
                                 + (long double)*(const float *)&this_->field2d4)
                                / (long double)(float)nDamaged);
        int32_t nBound = this_->componentCount;
        for (int32_t i = 0; i < nBound; ) {
            CFortressComponent *pComp =
                (i < this_->componentCount) ? this_->components3d90[i] : NULL;
            if ((pComp->stateFlags & 0x4) != 0) {
                if (pComp->ownerFortress == pComp->fortress) {      // 0043224c-58 (+0x3f4 vs +0x3f0)
                    CFortressComponent_RepairHealth(pComp, fRepair, 1);                // 00432261; FSTP ST0 drops
                } else {
                    // 0043226d-77: MOV DL, byte [EDI+0x3f9]; PUSH EDX
                    long double dRes = CFortressComponent_ApplyDamage(pComp, fRepair, (uint32_t)pComp->ownerPlayer);
                    if (x87_c3(dRes, 0.0L)) {     // 0043227c FCOMP [0x53bd3c], C3 -> destroy
                        CFortress *pCamF = *(CFortress ** volatile)g_pCameraController_5bde80;
                        // 0043228d quirk (RE_NOTES s340): the sound frame uses the VIEWED
                        // fortress pCamF, not this_ - but the LOCAL offsets stay on pComp.
                        float fCosShift = FastMath_Cos((float)((long double)pCamF->heading
                                                               - (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34));
                        float fCosYaw = FastMath_Cos(pCamF->heading);
                        float fSoundX = (float)((long double)fCosYaw * (long double)pComp->localPos.x
                                                + (long double)fCosShift * (long double)pComp->localPos.z
                                                + (long double)pCamF->posX);
                        fCosShift = FastMath_Cos((float)((long double)pCamF->heading
                                                        - (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34));
                        fCosYaw = FastMath_Cos(pCamF->heading);
                        float fSoundZ = (float)((long double)fCosYaw * (long double)pComp->localPos.z
                                                + (long double)pCamF->posZ
                                                - (long double)fCosShift * (long double)pComp->localPos.x);
                        SoundSetChannelPos(g_SoundMgr_5b78c8, 2, fSoundX, pCamF->posY, fSoundZ, 0);
                        pComp->unk3dc = 1;
                        pComp->unk3e4 = 1;
                        pComp->unk3e0 = 1;
                        pComp->unk3ec = 0;
                        pComp->unk444 = 1;
                    }
                }
            }
            ++i;                                          // 00432381 (no free in this loop)
        }
    }
}
RE_REPLACE_SIG(0x00431be0, Fortress_UpdateComponentsAndPowerDistribution, "src/game/fortress.cpp", "83ec185355");

// ===========================================================================
// I109 chunk (M095b, P095j prep): 0x00432870 Fortress_ScanNearbyWorldStructures.
// Body 0x00432870..0x00432a81 read IN FULL from decomp/strat_all.asm THIS session
// (asm lines 66331..66477). SUB ESP,0x10 + PUSH EBX/ESI; POP ESI/EBX; ADD ESP,0x10;
// RET at 0x00432a7c-81 -> __thiscall, RET 0. ESI = this.
// CORRECTIONS vs the P095j prep:
//  - the prep's 0x1c stride for the 0x0058b194 def table was RIGHT (self-test
//    2026-11-12, FAIL 0x00432870 case 0): 004328d6-db is MOV EDX,EAX / SHL EDX,3 /
//    SUB EDX,EAX = 7*rec, indexed [EDX*4+0x58b194] -> byte stride 28. The old
//    comment here claimed SHL3/SUB was *9 - it is *7 (8-1); camera.cpp:1861 and
//    explore_render.cpp:71 already use the *7 stride from their own asm reads.
//  - the f16c/f170 zero-tests are FCOMP [0x0053bd3c] + C3 (equal OR NaN skips),
//    and the dist2 < radiusSq / < closest tests use C0 (less OR unordered) -
//    plain C comparisons land wrong on NaN.
// ===========================================================================

struct SWorldObjectDefEntry {          // 0x0058b194 table, stride 0x1c (004328d6-db:
    int32_t category;                  //   MOV EDX,EAX/SHL 3/SUB EAX = 7 dwords);
    uint32_t tail[6];                  //   +0x00 compared 6..9 (004328e4-f6);
};                                     //   +0x04..+0x18 not read here
static_assert(sizeof(SWorldObjectDefEntry) == 0x1c, "SWorldObjectDefEntry stride (0x004328d6 SHL3/SUB = *7)");

#define WorldEditor_GetFirstObjectInLayers \
    RE_FUNC(CEditorPlacedObject *(__attribute__((fastcall)) *)(int32_t filterMode, int32_t *pLayerIdx), \
            0x004578f0)                                                                // RET 0 (savegame.cpp:102)
#define WorldEditor_GetNextObjectInLayers \
    RE_FUNC(CEditorPlacedObject *(__attribute__((fastcall)) *)(int32_t filterMode, int32_t *pLayerIdx, \
                                                               CEditorPlacedObject *pCur), \
            0x00457930)                                                                // ECX/EDX + 1 stack arg, CALLEE pops (RET 4)

void __attribute__((thiscall)) Fortress_ScanNearbyWorldStructures(CFortress *this_) {
    uint8_t bFoundAlly = 0;                    // 00432877 XOR BL,BL (BL = ally-found flag)
    uint8_t bFoundEnemy = 0;                   // byte [ESP+0xb] written 0x00432893
    this_->targetObjCount1d40 = 0;             // 0x1d40 enemy-structure list count
    this_->targetObjCount1d44 = 0;             // 0x1d44 allied-structure list count
    // 00432882-9b: scan radius stays 80-bit; ONLY its square is rounded to float
    long double r80 = (long double)this_->maxWeaponPower510 * (long double)g_fScanRadiusMul_53bdd8;
    float radiusSq = (float)(r80 * r80);       // FLD ST0/FMUL ST1 + FSTP [ESP+0x10]
    this_->field1d54 = 0x501502f9;             // 00432879/af: raw dword (~2.8e21f) sentinel
    this_->field1d58 = 0x501502f9;             // 004328b5
    // the original NEVER initialises the layer slot ([ESP+0x14] 0043287e; savegame.cpp:3684
    // "NEVER initialised by the original") - the callees overwrite it before reading it,
    // so a named zero stands in per the repo rule.
    int32_t nLayerIdx = 0;

    for (CEditorPlacedObject *pObj = WorldEditor_GetFirstObjectInLayers(9, &nLayerIdx);  // MOV ECX,9 0043288e
         pObj != NULL;
         pObj = WorldEditor_GetNextObjectInLayers(9, &nLayerIdx, pObj))                 // 00432a47-51
    {
        int32_t nCat = ((const SWorldObjectDefEntry *)g_TerrainFlagTab)[pObj->record154].category;  // struct view of the globals.h int32 view; 7 dwords/record
        if (nCat != 6 && nCat != 7 && nCat != 8 && nCat != 9) continue;     // 004328e4-f6
        if (x87_c3((long double)pObj->f16c, 0.0L)) continue;                // 004328fc-90d
        if (x87_c3((long double)pObj->f170, 0.0L)) continue;                // 00432913-921

        // 0043292a-60: dist2 = dz*dz + dx*(float)dx, then ROUND the sum to the float
        // slot at [ESP+0xc] (FSTP) - all later tests read the ROUNDED value.
        long double dx80 = (long double)this_->posX - (long double)pObj->posWorldX14;
        long double dz80 = (long double)this_->posZ - (long double)pObj->posWorldZ1c;
        union { float f; uint32_t u; } dist;
        dist.f = (float)(dz80 * dz80 + dx80 * (long double)(float)dx80);

        if (pObj->i174 != this_->team) {                  // 0043295c-66 CMP/JZ -> else = ALLY
            // ---- enemy (00432968-0x004329de) ----
            if (!bFoundEnemy) {
                bFoundEnemy = 1;
                this_->field1d54 = dist.u;                // 00432970-79
            } else if (x87_c0((long double)dist.f,
                              (long double)*(const float *)&this_->field1d54)) {
                this_->field1d54 = dist.u;                // 00432992-96 (C0 = less OR unordered)
            }
            if (x87_c0((long double)dist.f, (long double)radiusSq) &&
                this_->targetObjCount1d40 < 7) {          // 0043299c-b8 (JGE 7 skips)
                union { float f; uint32_t u; } sq;
                sq.f = (float)x87_fsqrt((long double)dist.f); // FSQRT 004329c2 / FSTP float
                this_->apTargetObjList1_1cb8[this_->targetObjCount1d40] = pObj;   // 004329c4
                this_->auTargetObjData1_1cd8[this_->targetObjCount1d40] = sq.u;   // 004329cb-d1
                this_->targetObjCount1d40 += 1;           // INC 004329d8
            }
        } else {
            // ---- ally (004329e0-0x00432a41), mirror with BL / 0x1d58 / 0x1cf8 / 0x1d18 / 0x1d44
            if (!bFoundAlly) {
                bFoundAlly = 1;
                this_->field1d58 = dist.u;                // 004329e4-ea
            } else if (x87_c0((long double)dist.f,
                              (long double)*(const float *)&this_->field1d58)) {
                this_->field1d58 = dist.u;                // 00432a03-07
            }
            if (x87_c0((long double)dist.f, (long double)radiusSq) &&
                this_->targetObjCount1d44 < 7) {          // 00432a0d-25
                union { float f; uint32_t u; } sq;
                sq.f = (float)x87_fsqrt((long double)dist.f); // FSQRT 00432a2b
                this_->apTargetObjList2_1cf8[this_->targetObjCount1d44] = pObj;   // 00432a2d
                this_->auTargetObjData2_1d18[this_->targetObjCount1d44] = sq.u;   // 00432a34-3a
                this_->targetObjCount1d44 += 1;           // INC 00432a41
            }
        }
    }

    // 00432a60-76: sqrt BOTH closest sentinels, ALLY (0x1d58) FIRST, then ENEMY (0x1d54).
    // Un-found lists keep the 0x501502f9 sentinel through the sqrt (~2.8e21f -> 5.3e10f).
    union { float f; uint32_t u; } fin;
    fin.f = (float)x87_fsqrt((long double)*(const float *)&this_->field1d58);
    this_->field1d58 = fin.u;
    fin.f = (float)x87_fsqrt((long double)*(const float *)&this_->field1d54);
    this_->field1d54 = fin.u;
}
RE_REPLACE_SIG(0x00432870, Fortress_ScanNearbyWorldStructures, "src/game/fortress.cpp", "83ec105356");

// =====================================================================
// I109 chunk (M095d, P095k/P095l/P095m preps, session 103): the per-tick
// fortress trio. 0x00432a90 CFortress_UpdateTick and 0x00432d10
// CFortress_ProcessControlInputs are NOT TESTABLE (live world/net/input
// state) and were re-read IN FULL from decomp/strat_all.asm THIS session
// (fnctx dumps: 0x00432a90 638 B bare RET, 0x00432d10 745 B bare RET);
// 0x00433000 CFortress_CalculatePropulsionCoefficients is the reply's
// naked inline-asm thunk, SELF-TESTED (RE_SELFTEST 0x00433000,
// st_fortress.cpp). Ghidra already carries these names (V095 s341). The
// preps' own CFortress / CProjectileOrEffect / CPlayerCameraOrView struct
// copies were REJECTED - component.h is the single definition; its slots
// 0x214/0x260/0x268/0x26c/0x278..0x287/0x2ac..0x2c8/0x494/0x1bcc..0x1be0/
// 0x1c30/0x1c34/0x1d5c/0x1d60/0x471c..0x4724 and CCameraController 0xe8
// were renamed this session to the prep semantics, each confirmed against
// the asm above. Deltas vs the preps are in RE_NOTES "session 103".
// =====================================================================

// ---- this chunk: globals (shared names from data/globals.h: g_TickInFrame,
//      g_GameMs, PROJ_TICK_MS, g_NetSession_574644, g_bMultiplayerMode_5b8868,
//      g_bSkipTerrainRender_5b7888, g_pGameModeState_5b78d0, g_pModal573bbc,
//      g_pScreen5bbe64, g_pCameraController_5bde80) ----

// ---- this chunk: external callees (RE_FUNC; RET n checked against the
//      call sites in 0x00432a90/0x00432d10 asm THIS session) ----
#define CFortress_ClampAllComponentEnergyToMax \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x004bdf40) // REBUILT fortress_ai.cpp:1350
#define CFortress_TickAutoRebuildAndTileRepair \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429f70) // REBUILT d3dapp.cpp:14764
#define Proj_UpdatePhysicsStep \
    RE_FUNC(void (__attribute__((thiscall)) *)(CProjectileOrEffect *), 0x004675a0) // REBUILT projectile.cpp:440
#define Proj_UpdateLifetime \
    RE_FUNC(void (__attribute__((thiscall)) *)(CProjectileOrEffect *), 0x00469840) // REBUILT projectile.cpp:1095
#define Proj_DeactivateAndReturnToPool \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00466590) // REBUILT projectile.cpp:125; PUSH 0, RET 4, EAX = next node (0x00432cbd/c2)
#define CGameEntity_InterpolateNetTransform \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int32_t), 0x00406660) // RET 4 (PUSH EAX 0x00432c21, no ADD ESP at 0x00432c27)
#define CGameEntity_BroadcastTransformUpdateByDistanceLOD \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00406c80) // RET 0
// CFortress_UpdateSpawnAndSinkScale (0x00433580) is RE_REPLACE_SIG'd in THIS TU
// (P095n section below) - call the real function, no RE_FUNC macro.
// CFortress_IntegratePhysicsStep (0x00433660) is RE_REPLACE_SIG'd in THIS TU
// (P095o section below) - call the real function, no RE_FUNC macro.
#define CFortress_UpdateDeathSequence RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x0043bf80) // RET 0 (0x00432bfc)
#define CFortress_ProcessPendingBuildActions RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00437210) // RET 0 (0x00432c89)
#define CFortress_UpdateExposedCoreOverload RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x0043a3b0) // RET 0 (0x00432d06)
#define CFortress_UpdateObstacleAvoidanceSteering RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, uint32_t, uint32_t, uint32_t), 0x00437c30) // RET 0xc (three PUSHes 0x00432f7e-0x00432f80, no ADD ESP at 0x00432f9c)
#define CInputMapper_IsKeyDown \
    RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e48e0) // REBUILT input.cpp:563; CL=vk, EDX=1, RET 0
// CScriptVM_ExecuteSlice comes from sky.h:395 (0x004b10a0, thiscall, plain RET);
// CNetEntityProxy_SendOpcode_20 (0x004025b0) is defined above (line 2786).

// ---- P095n: 0x00433550 CFortress_RefreshActiveStateFlags ----
// __thiscall(CFortress *ECX), bare RET 0x0043357c (45 B; body re-read IN FULL from
// decomp/strat_all.asm THIS session). Mirrors the base flags flags10(+0x10) into the
// active-state mirror flags(+0x14) through three filters: bit0 clear -> AND
// 0xc5b011ff, (AL&6)!=0 -> AND 0xc5b073ff, (AH&0x10)!=0 (bit 0x1000) -> AND 0xffb013ff.
// The first AND runs into EDX and EAX is NEVER modified (0x0043355a-0x00433562), so
// all three TESTs see the UNFILTERED flags10 byte pair; mask2/mask3 AND [ECX+0x14]
// in place. The same pattern is inlined in CFortress_UpdateTick at
// 0x00432bc4-0x00432be4 (s103) and twice inside 0x00433580; every flags10 write in the
// exe is followed by this filter (component.h:324-328, callers in explore.cpp/
// scriptvm.cpp/world.cpp call 0x00433550 directly). SELF-TESTED (st_fortress.cpp).
void __attribute__((thiscall)) CFortress_RefreshActiveStateFlags(CFortress *this_)
{
    uint32_t uFlags = this_->flags10;            // 0x00433550 MOV EAX,[ECX+0x10]
    this_->flags = uFlags;                       // 0x00433555 MOV [ECX+0x14],EAX
    if ((uFlags & 0x1u) == 0) {                  // 0x00433553 TEST AL,1 / JNZ 0x00433565
        this_->flags = uFlags & 0xc5b011ffu;     // 0x0043355a-62 MOV EDX,EAX; AND; MOV [ECX+0x14]
    }
    if ((uFlags & 0x6u) != 0) {                  // 0x00433565 TEST AL,6 / JZ 0x00433570 (unfiltered AL)
        this_->flags &= 0xc5b073ffu;             // 0x00433569 AND [ECX+0x14],0xc5b073ff
    }
    if ((uFlags & 0x1000u) != 0) {               // 0x00433570 TEST AH,0x10 / JZ 0x0043357c (unfiltered AH)
        this_->flags &= 0xffb013ffu;             // 0x00433575 AND [ECX+0x14],0xffb013ff
    }
}
RE_REPLACE_SIG(0x00433550, CFortress_RefreshActiveStateFlags, "fortress.cpp", "8b4110a801");

// ---- P095n: 0x00433580 CFortress_UpdateSpawnAndSinkScale ----
// __thiscall(CFortress *ECX), bare RET 0x00433656 (215 B; body re-read IN FULL THIS
// session). No-op unless flags(+0x14) bit0 set. SINKING (bit1): f218(+0x218) -=
// f21c(+0x21c); the gate is FCOM [0x0053bd3c] + FNSTSW + TEST AH,0x41 / JZ->RET
// (0x0043359b-ac), i.e. RET only when strictly > 0.0 - clamp on <0, ==0 OR NaN (the
// prep's `<= 0.0f` dropped NaN -> written here as !(fScale > 0.0f)). Clamp stores
// 0.0f, clears bits0+1 in flags10 (AND AL,0xfc 0x004335bf, stored at 0x004335c3) and
// re-runs the three filters over the fresh value (0x004335c6-0x004335ed: [0x10] and
// [0x14] both = EAX there and only AL&1/AL&6/AH&0x10 are tested -> exactly
// CFortress_RefreshActiveStateFlags). SPAWNING (else bit2): f218 += f21c (FLD [0x21c];
// FADD [0x218] 0x004335f2-f8); gate FCOM [0x0053bd80] + TEST AH,0x1 / JNZ->RET
// (0x004335fe-0x0043360f): C0 = <1.0 OR NaN skips, so clamp iff !(fScale >= 1.0f) -
// the prep's `>=` agrees. Clamp stores 1.0f, clears bit2 (AND AL,0xfb) with the
// filter tail (0x0043362f-0x0043364f), and zeroes field1c00 (0x00433620).
// SELF-TESTED (st_fortress.cpp).
void __attribute__((thiscall)) CFortress_UpdateSpawnAndSinkScale(CFortress *this_)
{
    uint32_t uActive = this_->flags;             // 0x00433580 MOV EAX,[ECX+0x14]
    if ((uActive & 0x1u) == 0) return;           // 0x00433583 TEST AL,1 / JZ 0x00433656

    if ((uActive & 0x2u) != 0) {                 // 0x0043358b TEST AL,2 / JZ 0x004335ee
        float fScale = this_->f218 - this_->f21c;// 0x0043358f FLD [0x218]; 0x00433595 FSUB [0x21c]
        this_->f218 = fScale;                    // 0x004335a1 FSTP [0x218] (FCOM ran BEFORE the store;
                                                 // finite values: rounded compare == the asm's C0/C3 arm)
        if (fScale > g_fZero_53bd3c) return;     // 0x004335a9-0x004335ac TEST AH,0x41 / JZ 0x00433656
        this_->f218 = 0.0f;                      // 0x004335b5 MOV [ECX+0x218],0
        this_->flags10 &= ~0x3u;                 // 0x004335bf AND AL,0xfc; 0x004335c3 MOV [ECX+0x10],EAX
        CFortress_RefreshActiveStateFlags(this_);// 0x004335c6-0x004335ed inline filter (equivalent call)
    } else {
        if ((uActive & 0x4u) == 0) return;       // 0x004335ee TEST AL,4 / JZ 0x00433656
        float fScale = this_->f21c + this_->f218;// 0x004335f2 FLD [0x21c]; 0x004335f8 FADD [0x218]
        this_->f218 = fScale;                    // 0x00433604 FCOM [0x0053bd80] ran first; FSTP [0x218]
        if (!(fScale >= g_fOne_53bd80)) return;  // 0x0043360c TEST AH,0x1 / JNZ 0x00433656 (NaN skips)
        this_->f218 = 1.0f;                      // 0x00433614 MOV [ECX+0x218],0x3f800000
        this_->flags10 &= ~0x4u;                 // 0x0043361e AND AL,0xfb; 0x0043362c MOV [ECX+0x10],EAX
        this_->field1c00 = 0;                    // 0x00433620 MOV [ECX+0x1c00],0
        CFortress_RefreshActiveStateFlags(this_);// 0x0043362f-0x0043364f inline filter (equivalent call)
    }
}
RE_REPLACE_SIG(0x00433580, CFortress_UpdateSpawnAndSinkScale, "fortress.cpp", "8b4114a801");

// ---- P095o: 0x00433660 CFortress_IntegratePhysicsStep ---------------------
// 2393 B, 0x00433660..0x00433fb8 (bare RET at 0x00433fb8), thiscall ECX=this,
// ONE caller: CFortress_UpdateTick 0x00432c03 ("always"). Body re-read IN FULL
// from decomp/strat_all.asm lines 67374-68051 THIS session; the FST/FXCH slot
// dance of 0x00433a88-0x00433e10 was replayed symbolically (scratch) with stack
// depth verified at every store, because the 0x0043398d FST (no pop) keeps the
// UNROUNDED 80-bit lateral dot on the x87 stack through the whole
// stop-threshold/recombine block (FastMath_Vec2DotNormalized returns long
// double for exactly this reason, explore.cpp:3712). Gates encode x87 flag
// semantics (C0=below-or-NaN, C3=equal-or-NaN), not IEEE, so NaN paths match.
// Constants verified by read_memory THIS session (P095o's table was wrong):
// [0x0053bd34]=0.5f, [0x0053bd38]=0.25f, [0x0053bd40]=-1.0f (NOT -0.5f),
// [0x0053bde4]=5.0f, [0x0053bdf0]=1.1f (NOT -2.0f), [0x0053bdf4]=-2.0f (NOT
// 0.9f); 0x00589964..0x005899cc are runtime .data (zero in the image,
// read_memory 0x00589960 len 48). Prep bugs fixed: sink velocity is x -2.0
// (0x00433935/3d), not x0.9; the trapezoid step uses -1.0 (full old+new sum),
// not -0.5 (0x00433b66/ba6); the pitch/roll restore gates are the 2*step /
// 1.1*step trees shown below (0x00433e16-0x00433f6b), not +-2*step; the stop /
// reverse-max gates and the pitch clamp zero-or-clamp on NaN (prep IEEE did
// not); the wind add gate is "ordered non-zero" (C3 semantics, 0x00433832).
// NOT self-testable (P095o STEP 1 + verified here): callees
// CFortress_DampImpactTilt 0x0049db60 and WindGrid_SampleAtWorldXZ 0x0045cc30
// need live wind-grid/fortress state. asm-checked only.

#define CFortress_DampImpactTilt \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x0049db60) \
    // world.cpp:23235 REBUILT + hooked; call through 0x0049db60 lands on it (RET 0)
#define WindGrid_SampleAtWorldXZ \
    RE_FUNC(void (__attribute__((thiscall)) *)(float *pOut2, float x, float z), 0x0045cc30) \
    // world.cpp:674 REBUILT + hooked (sky.h:385 same); RET 8 pops x,z (0x00433832 ESP back)
#define FastMath_AngleDeltaRadians \
    RE_FUNC(long double (__attribute__((stdcall)) *)(float a, float b), 0x004adb20) \
    // explore.cpp:3727 REBUILT + hooked; returns b - a with ONE +-2pi wrap; RET 8.
    // M144-49: binding widened float -> long double - the callee's RET leaves the raw
    // 80-bit ST0 (asm 0x004adb20..61: FSUB/FADD/FSUBP, NO FSTP before RET), and the
    // caller at 0x00433c2a consumes it RAW in FCOM 0.0 (0x00433c2f) / FCHS / FCOMPP
    // vs pi*0.5 (0x00433c4c). The float-typed C-name callers stay unaffected when
    // they store into a float (0x00433c24 FSTP, 3811).

#define FastMath_Vec2DotNormalized \
    RE_FUNC(long double (__attribute__((fastcall)) *)(const float *v1, const float *v2), 0x004adb70) \
    // explore.cpp:3716 REBUILT + hooked; ECX/EDX float[2], RET 0, UNROUNDED 80-bit ST0

void __attribute__((thiscall)) CFortress_IntegratePhysicsStep(CFortress *this_)
{
    // one float view over the uint32 slots (this TU's idiom, cf. line 1222):
    float *pitchVel234 = (float *)&this_->field234[0]; // 0x234/0x238 float slots
    float *rollVel238  = (float *)&this_->field234[1]; // (zeroed as dwords by Init, s549)
    float *histSpd     = (float *)&this_->field31c[0]; // 0x31c..0x39b: 32 floats
    float *histTurn    = (float *)&this_->field39c[0]; // 0x39c..0x41b: 32 floats
    float *spdSum424   = (float *)&this_->field41c[2]; // 0x424, 0x428: running sums
    float *turnSum428  = (float *)&this_->field41c[3];

    CFortress_DampImpactTilt(this_);                   // 0x00433668 (thiscall, ECX=this)

    // 0x0043366d-0x00433683: flags 0x14 bit 0x200 (moving) clear OR 1c34 != 0
    // -> the shared freeze block 0x00433f6c/0x00433f6e (the two entries differ
    // only in the XOR ECX,ECX at 0x00433f6c; ECX is already 0 from 0x0043367f).
    if ((this_->flags & 0x200) == 0 || this_->controlsLocked1c34 != 0) {
        if (this_->controlsLocked1c34 != 0)            // 0x00433f6e-0x00433f79
            --this_->controlsLocked1c34;               //   DEC [ESI+0x1c34]
        this_->f250 = 0.0f;                            // 0x00433f85 (ECX=0 store)
        *(uint32_t *)&this_->f220 =                    // 0x00433f7f MOV EDX,[0x20c] /
            *(uint32_t *)&this_->heading;              //   0x00433f8b MOV [0x220],EDX
                                                       //   (raw copy, M144-49)
        *pitchVel234 = 0.0f;                           // 0x00433f91
        *rollVel238 = 0.0f;                            // 0x00433f97
        this_->tiltTargetPitch22c = 0.0f;              // 0x00433f9d
        this_->tiltTargetRoll230 = 0.0f;               // 0x00433fa3
        return;                                        // 0x00433fa9-0x00433faf
    }

    // 0x00433689-0x004336c3: angular accel scratch, ± the script turn command
    this_->angAccel24c = this_->extAngAccel258;        // 0x00433689-0x0043368f
    if (this_->scriptVelCmd2a8 & 1)                    // 0x00433695 TEST byte[2a8],0x1
        this_->angAccel24c -= this_->angAccel254;      // 0x0043369e-0x004336a4
    if (this_->scriptVelCmd2a8 & 2)                    // 0x004336ae TEST byte[2a8],0x2
        this_->angAccel24c = this_->angAccel254 + this_->angAccel24c; // 0x004336b7-0x004336c3

    // 0x004336c9-0x00433735: clamp angAccel24c when the turn rate has reached
    // the maxAngVel274 bound in the commanded direction (FCOMP/FCOMPP gates:
    // the >0 test excludes 0 and NaN; the <0 test INCLUDES NaN).
    if (this_->angAccel24c > 0.0f) {                   // 0x004336c9-0x004336da JNZ 0x004336fa
        if ((this_->scriptVelCmd2a8 & 2) != 0 &&       // 0x004336dc
            this_->f244 > this_->maxAngVel274)         // 0x004336eb-0x004336f3 strict GT
            this_->angAccel24c = 0.0f;                 // 0x0043372f MOV [24c],ECX(0)
    } else if (!(this_->angAccel24c >= 0.0f)) {        // 0x004336fa-0x0043370b: below 0 OR NaN
        if ((this_->scriptVelCmd2a8 & 1) != 0 &&       // 0x0043370d
            !(this_->f244 >= -this_->maxAngVel274))    // 0x00433716-0x0043372a FCOMPP: below -max OR NaN
            this_->angAccel24c = 0.0f;                 // 0x0043372f
    }

    // 0x00433735-0x00433771: turn-rate damping. fabs (FCHS when <0/NaN), then
    // 0x0043374a FCOMP [0x005899a0] TEST AH,0x1 / JZ damping: ZERO when below
    // OR NaN (prep's IEEE kept NaN damping), else [244] -= [270]*[244] in one
    // 80-bit chain (0x0043375f-0x00433771).
    float absRate = (this_->f244 < 0.0f) ? -this_->f244 : this_->f244; // 0x00433735-0x00433748
    if (!(absRate >= g_fMinAngVelThreshold_5899a0))    // 0x0043374a-0x00433755
        this_->f244 = 0.0f;                            // 0x00433757 MOV [244],ECX(0)
    else
        this_->f244 = (float)((long double)this_->f244
                              - (long double)this_->angDamp270 * (long double)this_->f244);

    // 0x00433777-0x0043379d: heading += angAccel24c - 1.1*f244 (FMUL [0x0053bdf0]
    // = 1.1f and FMUL [0x0053bd40] = -1.0f verified this session; one 80-bit
    // chain, single round at the FSTP [EBP]), then normalize in place.
    this_->heading = (float)((long double)this_->heading
                             - ((long double)this_->angAccel24c
                                - (long double)this_->f244 * g_fNegTwo_53bdf0)
                               * g_fNegOne_53bd40);
    FastMath_NormalizeAngleRadians(&this_->heading);   // 0x0043379d (ECX = &heading)

    this_->f244 = this_->f244 + this_->angAccel24c;    // 0x004337a2-0x004337bc (after heading)
    // M144-49: raw dword copy (0x004337c2 MOV EAX,[ESI+0x260] / 0x004337c9
    // MOV [ESI+0x248],EAX). A float-typed C assignment quiets an SNaN that the
    // 1998 copy passes through (caught by the self-test: byte +0x24a bd vs fd).
    *(uint32_t *)&this_->linAccel248 =
        *(uint32_t *)&this_->passiveFwdAccel260;
    float dragFwd  = this_->dragFwd280;                // spilled 0x004337ae-0x004337b4 to R-0x2c
    float dragSide = this_->dragSide284;               // and R-0x30

    // 0x004337cf-0x00433809: the two direction cosines. pi*0.5 is exact in f32
    // (0x0053bd28 x [0x0053bd34]); the heading-pi/2 chain rounds once at the
    // FSTP of the call argument. fwd = {cos1, cos2}, right = {cos2, -cos1}
    // (the 0x0043381e-0x00433829 FCHS/FSTP/MOV build the right pair, verified
    // by the replay: R-0x10=cos2, R-0x0c=-cos1).
    // M140i-5: the 004337ee call-argument chain keeps pi*0.5 UNROUNDED in ST0
    // (x87expr slot[E-0x50] = ([EBP] - (g_0053bd28 * g_0053bd34))): the FMUL
    // result is only stored (FSTP) with the heading subtraction, so the argument
    // rounds ONCE, from the 80-bit product. A rounded float fPiHalf would round
    // twice. (The 00433c4c gate uses the (float) product form: float pi * 0.5 is
    // EXACT in f32, so that gate cannot see a difference either way.)
    float fwdX = FastMath_Cos((float)((long double)this_->heading
                                      - (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34));
                                                       // 0x004337db-0x004337f1
    float fwdZ = FastMath_Cos(this_->heading);         // 0x004337f6-0x004337fe (live [EBP])

    // 0x0043380d-0x0043382d: wind at the world position (RET 8 pops x,z).
    float wind[2];
    WindGrid_SampleAtWorldXZ(wind, this_->posX, this_->posZ);

    // 0x00433832-0x00433872: add wind only on an ORDERED non-zero component
    // (TEST AH,0x40: NaN counts as equal -> falls to wind[1], both NaN -> skip;
    // prep's IEEE "!= 0" would add for a NaN).
    if (wind[0] < 0.0f || wind[0] > 0.0f || wind[1] < 0.0f || wind[1] > 0.0f) {
        this_->velX23c += wind[0];                     // 0x0043385c FADD [23c]
        this_->velZ240 += wind[1];                     // 0x00433864
    }

    // 0x00433878-0x00433918: knockback countdown: if speed > 5.0f (strict,
    // 0x004338b3 FCOM [0x0053bde4]) normalize the velocity to 5.0f; at or below
    // 5.0f (or NaN) add the knockback velocity pair 0x190/0x194 instead.
    if (this_->field16c != 0) {                        // 0x00433878-0x00433880
        --this_->field16c;                             // 0x0043388c-0x00433897
        long double spd = x87_fsqrt((long double)this_->velX23c * this_->velX23c
                                + (long double)this_->velZ240 * this_->velZ240); // 0x0043388d-0x004338af
        if (spd > (long double)g_fFive_53bde4) {       // 0x004338b3-0x004338be
            this_->velX23c = (float)((long double)this_->velX23c / spd
                                     * g_fFive_53bde4);// 0x004338cc FDIV ST0,ST2 x5.0
            this_->velZ240 = (float)((long double)this_->velZ240 / spd
                                     * g_fFive_53bde4);// 0x004338d0
        } else {
            float kbX = *(float *)&this_->field190;    // 0x004338fc FLD [ESI+0x190]
            float kbZ = *(float *)&this_->field194;    // 0x004338f6 FLD [ESI+0x194]
            this_->velX23c += kbX;                     // 0x00433902
            this_->velZ240 += kbZ;                     // 0x0043390a
        }
    }

    // 0x0043391e-0x0043394b: "sinking/awake" velocity change: flags bit1 set OR
    // bit0 clear -> multiply BOTH velocity components by -2.0f (verified
    // constant at [0x0053bdf4]; the prep table wrongly said 0.9).
    if ((this_->flags & 2) != 0 || (this_->flags & 1) == 0) {
        this_->velX23c *= g_fNegTwo_53bdf4;            // 0x00433935
        this_->velZ240 *= g_fNegTwo_53bdf4;            // 0x0043393d
    }

    // 0x00433951-0x0043398d: decompose the velocity on the fwd/right basis via
    // FastMath_Vec2DotNormalized (ECX = {velX,velZ} slot pair 0x0043395d-0x00433969).
    float velPair[2]  = { this_->velX23c, this_->velZ240 };
    float fwdPair[2]  = { fwdX, fwdZ };                // R-0x20/R-0x1c
    float rightPair[2] = { fwdZ, -fwdX };              // R-0x10/R-0x0c
    float fwdDot = (float)FastMath_Vec2DotNormalized(velPair, fwdPair);   // 0x0043396d;
                                                       // 0x00433972/0x00433976 FST+FSTP:
                                                       // all later reads see the ROUNDED f32
    long double latDot = FastMath_Vec2DotNormalized(velPair, rightPair);  // 0x00433982;
                                                       // 0x0043398d FST keeps it UNROUNDED on
                                                       // the stack (bottom) until 0x00433b06
    float latDotF = (float)latDot;                     // the R-0x24 rounded copy

    // 0x00433987-0x00433a03: linear-accel command terms. scriptAccelCmd2b4
    // bit0 += accelRate25c (0x00433998), flags2e0 0x400000 (boost) +=
    // brakeDecel268 (0x004339b8 - the component.h name stands, but this gate
    // adds it while boosting), bit2 -= decelRate264 (0x004339d1), bit3 scales
    // BOTH drag locals by boostMult26c (0x004339e7-0x00433a03).
    uint32_t uAccelCmd = (uint32_t)this_->scriptAccelCmd2b4;  // 0x00433987 MOV EAX,[2b4]
    if (uAccelCmd & 1)
        this_->linAccel248 += this_->accelRate25c;     // 0x00433998-0x004339a4
    uint32_t uBoost = this_->flags2e0 & 0x400000u;     // 0x004339aa-0x004339b0 (EDI)
    if (uBoost != 0)
        this_->linAccel248 += this_->brakeDecel268;    // 0x004339b8-0x004339c4
    if (uAccelCmd & 2)
        this_->linAccel248 -= this_->decelRate264;     // 0x004339d1-0x004339dd
    if (uAccelCmd & 8) {                               // 0x004339e3 TEST AL,0x8
        dragFwd  *= this_->boostMult26c;               // 0x004339e7-0x00433a03
        dragSide *= this_->boostMult26c;
    }

    // 0x00433a07-0x00433a88: max-speed gates on linAccel248 (fwdDot = the
    // rounded slot R-0x40). Positive accel: boost flag first (else bit0 of the
    // command); negative accel branch INCLUDES NaN (0x00433a56 TEST AH,0x1 /
    // JZ skips only an ordered >= 0) and the reverse bound zeroes on
    // fwdDot < -(maxFwd*ratio) OR NaN (FCOMPP at 0x00433a75).
    if (this_->linAccel248 > 0.0f) {
        if (uBoost != 0) {
            if (fwdDot > this_->maxBoostSpeed27c)      // 0x00433a1e-0x00433a2d
                this_->linAccel248 = 0.0f;             // 0x00433a7e MOV [248],0
        } else if ((uAccelCmd & 1) != 0) {             // 0x00433a31 TEST EDX
            if (fwdDot > this_->maxFwdSpeed278)        // 0x00433a35-0x00433a41
                this_->linAccel248 = 0.0f;
        }
    } else if (!(this_->linAccel248 >= 0.0f)) {        // 0x00433a48-0x00433a59
        if ((uAccelCmd & 2) != 0 &&                    // 0x00433a5b TEST ECX
            !(fwdDot >= -(this_->maxFwdSpeed278 * g_fReverseSpeedRatio_589964)))
                                                       // 0x00433a5f-0x00433a79 FCOMPP
            this_->linAccel248 = 0.0f;
    }

    // 0x00433a88-0x00433b06: forward/lateral stop-threshold damping. The gate
    // is fabs(value) vs g_fLinearStopThr*0.25 ([0x0053bd38]=0.25f verified):
    // damping runs only when fabs >= thr25 ORDERED (NaN -> ZERO, prep IEEE kept
    // it); the products stay in 80-bit (the lateral dot is the UNROUNDED stack
    // copy, the forward one the rounded R-0x40/R-0x28 slot value).
    long double thr25 = (long double)g_fLinearStopThr_589978 * (long double)g_fQuarter_53bd38;
    float absFwd = (fwdDot < 0.0f) ? -fwdDot : fwdDot; // 0x00433a88-0x00433a9d
    long double fwdFinal;
    if ((long double)absFwd >= thr25)                  // 0x00433aa5-0x00433ab4 JZ 0x00433abe
        fwdFinal = (long double)fwdDot - (long double)dragFwd * (long double)fwdDot;
    else
        fwdFinal = 0.0L;                               // 0x00433ab6 FLD zero
    fwdFinal += (long double)this_->linAccel248;       // 0x00433ad2 FADD [248]
    float fFwdNew = (float)fwdFinal;                   // 0x00433add FSTP R-0x40 (rounded)
    long double absLat = (latDot < 0.0L) ? -latDot : latDot;  // 0x00433ae1-0x00433ae5
    long double latNew;
    if (absLat >= thr25)                               // 0x00433ae7-0x00433af0 JZ 0x00433afe
        latNew = latDot - (long double)dragSide * latDot;     // 0x00433afe-0x00433b04
    else
        latNew = 0.0L;                                 // 0x00433af4 MOV [R-0x2c],0
    float latNewF = (float)latNew;                     // the R-0x2c rounded slot (0x00433b06
                                                       // FSTP): all recombine FMULs read it back
    // 0x00433b0c-0x00433bdc (replay-verified stack dance): recombine
    // newVel = fwd * fFwdNew + right * latNew (both operands are the ROUNDED
    // slot values R-0x40/R-0x2c), then the trapezoid position step uses the
    // ROUNDED new velocities and the FULL sum (no halving): posX -=
    // (velXold + newVelX) * -1.0f ([0x0053bd40]).
    float nvXf = (float)((long double)fwdX * fFwdNew + (long double)fwdZ * latNewF); // -> R-0x30
    float nvZf = (float)((long double)fwdZ * fFwdNew - (long double)fwdX * latNewF); // FSTP [240]
    float oldX = this_->velX23c;                       // 0x00433b22 FLD [ESI+0x23c]
    float oldZ = this_->velZ240;                       // 0x00433b2e
    this_->posX = (float)((long double)this_->posX
                          - ((long double)oldX + (long double)nvXf) * g_fNegOne_53bd40);
    this_->velX23c = nvXf;                             // 0x00433b86 MOV [23c],EDX
    this_->posZ = (float)((long double)this_->posZ
                          - ((long double)oldZ + (long double)nvZf) * g_fNegOne_53bd40);
    this_->velZ240 = nvZf;                             // 0x00433bce FSTP [240]
    long double speed = x87_fsqrt((long double)nvXf * nvXf + (long double)nvZf * nvZf);
                                                       // 0x00433b9c-0x00433bbc (squares of the
                                                       // ROUNDED pair, slot copies 0x00433b56/0x00433b8c/0x00433b98)
    this_->f250 = (float)speed;                        // 0x00433bdc FSTP [250]

    // 0x00433be2-0x00433c08: velocity angle; 0x00433bc2 FCOMP zero on the RAW
    // 80-bit sqrt, so NaN/zero -> copy heading (0x00433c05 dword copy), else
    // atan2(y = newVelX, x = newVelZ) (push order 0x00433bf0-0x00433bf1) +
    // normalize.
    float velAngle;
    if (speed > 0.0L || speed < 0.0L) {                // C3: neither zero nor NaN
        velAngle = FastMath_Atan2(nvXf, nvZf);         // 0x00433bf6 FSTP rounded
        FastMath_NormalizeAngleRadians(&velAngle);     // 0x00433bfe
    } else {
        velAngle = this_->heading;                     // 0x00433c05-0x00433c08
    }

    // 0x00433c0c-0x00433c2f: turnDelta = AngleDelta(old f220, velAngle) (rounded
    // into R-0x30 for the history) and the heading-vs-velocity delta.
    float turnDelta = FastMath_AngleDeltaRadians(this_->f220, velAngle); // 0x00433c18;
                                                       // 0x00433c24 FSTP R-0x1c: the float
                                                       // variable IS the rounded spill
    long double dHV = FastMath_AngleDeltaRadians(this_->heading, velAngle); // 0x00433c2a;
                                                       // NO spill here: 0x00433c2f FCOM
                                                       // 0.0, 0x00433c3c FCHS and the
                                                       // 0x00433c4c FCOMPP read raw ST0
    // 0x00433c2f-0x00433c5d: negate f250 when |dHV| > pi*0.5 STRICTLY (FCOMPP
    // at 0x00433c4c after the FXCH: C0 = |dHV| < halfpi; JNZ skips negate for
    // below, equal AND NaN).
    if (dHV < 0.0L)
        dHV = -dHV;                                    // 0x00433c37-3c FCHS on C0
    if (dHV > (long double)g_fPi_53bd28 * (long double)g_fHalf_53bd34)
        this_->f250 = -this_->f250;                    // 0x00433c55-0x00433c5d FCHS

    // 0x00433c63-0x00433d45: 32-slot sliding window of signed speed / turn
    // delta, with running sums at 0x424/0x428 (field41c[2]/[3], float view).
    int32_t count = this_->field41c[0];                // 0x41c
    int32_t wr = this_->field41c[1];                   // 0x420
    if (count == 31) {                                 // 0x00433c6f CMP EAX,0x1f JNZ 0x00433cfe
        wr = wr + 1;                                   // 0x00433c78-0x00433c7b
        if (wr >= 32) wr = 0;                          // 0x00433c81-0x00433c86
        this_->field41c[1] = wr;
        // 0x00433c90-0x00433cfa: sum += [250] - hist[wr]; hist[wr] = [250], and
        // the same pair for turnDelta (the interleaved FST/FLD spills all read
        // back the just-rounded slot values; replay-verified).
        *spdSum424 = (float)((long double)*spdSum424 + this_->f250
                             - (long double)histSpd[wr]);  // ONE round: the FSUB at
                                                           // 0x00433cbd reads the UNROUNDED
                                                           // FLD ST1 copy (0x00433cac)
        histSpd[wr] = this_->f250;                     // 0x00433ccd MOV [EAX],ECX
        // M144-49: the turn chain is NOT the mirror form. 0x00433ccf FADD builds
        // T_un = turnDelta + *428 (80-bit); 0x00433ce2 FST + 0x00433ce6 FLD round it
        // through a float slot; 0x00433cec FSTP writes (float)T_un to the field; the
        // 0x00433cf2 FSUB then subtracts histTurn[wr] from the ROUNDED float and
        // 0x00433cf4 FSTP overwrites the field: TWO float roundings.
        float tRound = (float)((long double)*turnSum428 + (long double)turnDelta);
        *turnSum428 = (float)((long double)tRound - (long double)histTurn[wr]);
        histTurn[wr] = turnDelta;                      // 0x00433cfa FSTP [EAX]
    } else {                                           // 0x00433cfe-0x00433d45 grow
        count = count + 1;                             // 0x00433d0a-0x00433d0c
        this_->field41c[0] = count;
        wr = wr + 1;                                   // 0x00433d0a/0x00433d18
        this_->field41c[1] = wr;
        *spdSum424 = (float)((long double)*spdSum424 + this_->f250); // 0x00433cfe-0x00433d1e
        histSpd[wr] = this_->f250;                     // 0x00433d28 dword copy
        *turnSum428 = (float)((long double)*turnSum428 + turnDelta); // 0x00433d35-0x00433d3b
        histTurn[wr] = turnDelta;                      // 0x00433d45
    }

    // 0x00433d4c-0x00433d82: averages (FILD [41c] -> FDIV ST0,ST2 pairs) and
    // velocityAngleRadians := velAngle (0x00433d80 FSTP [220]).
    this_->f42c = (float)((long double)*spdSum424 / (long double)count);   // 0x00433d58-0x00433d72
    this_->f430 = (float)((long double)*turnSum428 / (long double)count);  // 0x00433d52-0x00433d7a
    this_->f220 = velAngle;                                                // 0x00433d82

    // 0x00433d88-0x00433e10: tilt velocities from the forward/lateral speed
    // DELTAS (replay-verified): pitchVel = (fwdDot - fFwdNew)*5899b0 + pitchVel
    // then *5899b4, each store rounding; rollVel = (rollVel - (latNew - latOld)*
    // 5899c0)*5899c4 (latOld = the R-0x24 ROUNDED copy at 0x00433d92, latNew the
    // R-0x2c slot). Then newPitch/newRoll = old tilt + the damped velocities.
    *pitchVel234 = (float)(((long double)fwdDot - (long double)fFwdNew)
                           * g_fPitchAccelScale_5899b0 + (long double)*pitchVel234);
                                                       // 0x00433d88-0x00433dac
    *pitchVel234 = (float)(g_fPitchVelDamp_5899b4 * (long double)*pitchVel234); // 0x00433dc6-0x00433dd2
    // M144-49: the difference is NOT rounded at the asm: 0x00433d8e FLD R-0x2c
    // (latNewF), 0x00433d92 FSUB R-0x24 (latDotF) keep the raw 80-bit difference
    // into FMUL [0x005899c0] (0x00433db4) and FSUBR [238] (0x00433dba); one FSTP
    // rounds at 0x00433dc0. (The old `float dLat` added a spurious early round.)
    long double dLat = (long double)latNewF - (long double)latDotF;
    *rollVel238 = (float)((long double)*rollVel238 - dLat
                          * g_fRollAccelScale_5899c0);// 0x00433db4-0x00433dc0
    *rollVel238 = (float)(g_fRollVelDamp_5899c4 * (long double)*rollVel238);  // 0x00433dd8-0x00433dee
    long double newP = (long double)this_->tiltTargetPitch22c + (long double)*pitchVel234;
                                                       // 0x00433de6/0x00433e0a (unrounded compare operand)
    float newR = (float)((long double)this_->tiltTargetRoll230 + (long double)*rollVel238);
                                                       // 0x00433df4/0x00433e04/0x00433e10:
                                                       // the roll gates read this ROUNDED copy
    this_->tiltTargetPitch22c = (float)newP;
    this_->tiltTargetRoll230 = newR;

    // 0x00433e16-0x00433eb8: pitch restore tree (FCOMPP/FCOMP flag semantics;
    // NaN folds to the LAST branch). B = g_fPitchRestoreStep, max = g_fPitchMaxAngle.
    if (newP > 2.0L * (long double)g_fPitchRestoreStep_5899b8) {
                                                       // 0x00433e16-0x00433e27 JNZ 0x00433e60
        *pitchVel234 = *pitchVel234 - g_fPitchRestoreStep_5899b8;   // 0x00433e2b-0x00433e3f
        if (this_->tiltTargetPitch22c > g_fPitchMaxAngle_5899bc)    // 0x00433e45-0x00433e50 strict GT
            this_->tiltTargetPitch22c = g_fPitchMaxAngle_5899bc;    // 0x00433e52-0x00433e58 dword MOV
    } else if (newP >= (long double)g_fPitchRestoreStep_5899b8 * g_fNegTwo_53bdf0) {
                                                       // 0x00433e60-0x00433e75 JZ 0x00433eac
                                                       // (NaN folds to the else below)
        this_->tiltTargetPitch22c = 0.0f;              // 0x00433eac MOV [22c],0
    } else {
        *pitchVel234 = g_fPitchRestoreStep_5899b8 + *pitchVel234;   // 0x00433e77-0x00433e8b
        if (!(this_->tiltTargetPitch22c >= -g_fPitchMaxAngle_5899bc))  // FCOMP 0x00433e9b: clamp on
            this_->tiltTargetPitch22c = -g_fPitchMaxAngle_5899bc;       // below OR NaN
    }

    // 0x00433eba-0x00433f6b: the roll tree - SAME shape but the gate operands
    // are the ROUNDED newR slot (0x00433ec2 FCOMP [ESP+0x20]), and NaN folds to
    // the FIRST branch here (0x00433ec2 FCOMP [slot] vs 2C: NaN -> C0=1 -> NOT
    // JZ -> the -= branch; at 0x00433f16 the second gate NaN -> zero [230]).
    float C = g_fRollRestoreStep_5899c8;
    if (!(newR <= 2.0f * C)) {                         // newR > 2C OR NaN -> 0x00433ecd
        *rollVel238 = *rollVel238 - C;                 // 0x00433ecd-0x00433ee1
        if (this_->tiltTargetRoll230 > g_fRollMaxAngle_5899cc)      // 0x00433ee7-0x00433ef2 strict GT
            this_->tiltTargetRoll230 = g_fRollMaxAngle_5899cc;      // 0x00433ef8-0x00433efd
    } else if (newR < (float)((long double)C * (long double)(-2.0f))) { // 0x00433f0a-0x00433f1f JNZ 0x00433f5b
                                                       // (ordered; NaN already gone)
        *rollVel238 = *rollVel238 + C;                 // 0x00433f21-0x00433f35
        if (!(this_->tiltTargetRoll230 >= -g_fRollMaxAngle_5899cc)) // FCOMP 0x00433f45: clamp on
            this_->tiltTargetRoll230 = -g_fRollMaxAngle_5899cc;     // below OR NaN
    } else {
        this_->tiltTargetRoll230 = 0.0f;               // 0x00433f5b MOV [230],0
    }
    // 0x00433f03/f54/f65/fb0-fb8: five epilogue copies, all POP EDI/ESI/EBP,
    // ADD ESP,0x40, RET; the leftover x87 register values are dead on every path.
}
RE_REPLACE_SIG(0x00433660, CFortress_IntegratePhysicsStep, "fortress.cpp", "83ec405556");
// sig = read_memory 0x00433660 THIS session: 83 ec 40 55 56 = SUB ESP,0x40;
// PUSH EBP/ESI/EDI (entry 0x00433660, first 5 bytes).

// ---- P095m: 0x00433000 CFortress_CalculatePropulsionCoefficients ----
// __thiscall(CFortress *ECX), bare RET 0x00433000..(size 0x2f0-?); SELF-TESTED.
// Recomputes the angular/linear accel, max-speed and drag floats (0x254..0x284)
// from the thrust dwords 0x2ac..0x2c8, the normalised mass 0x1c30, the speed
// scales 0x1bf8/0x1bfc and the crew-efficiency byte 0x498 clamped to 15 through
// the 16-float table 0x00546410. x87-dense leaf -> kept as the reply's exact
// instruction sequence (labels unchanged); the differential test covers the
// clamping, both 0x254/0x268 FCOM gates, the boost/max-speed pick at 0x278/0x27c
// and the [0x2bc]>0 halving tail.
__attribute__((naked)) void __attribute__((thiscall)) CFortress_CalculatePropulsionCoefficients(CFortress *thisPtr) {
    // naked: ECX = this is read directly by the asm; no prologue/epilogue, no C
    // statements (repo precedent: world.cpp:24175 CollisionCache_FormatHex...).
    __asm__ volatile(
        ".intel_syntax noprefix\n\t"
        "mov al, byte ptr [ecx + 0x498]\n\t"
        "sub esp, 0x20\n\t"
        "cmp al, 0xf\n\t"
        "jle 1f\n\t"
        "mov eax, 0xf\n\t"
        "jmp 2f\n"
        "1:\n\t"
        "movsx eax, al\n"
        "2:\n\t"
        "fld dword ptr [eax*4 + 0x546410]\n\t"
        "fld dword ptr [ecx + 0x2ac]\n\t"
        "fld dword ptr [ecx + 0x1c30]\n\t"
        "fmul dword ptr [0x0053bddc]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [esp + 0xc]\n\t"
        "fmul dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "fsub dword ptr [0x0053bde0]\n\t"
        "fld dword ptr [0x0058998c]\n\t"
        "fld st(2)\n\t"
        "fmul dword ptr [esp + 0xc]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [esp + 0x8]\n\t"
        "fxch st(1)\n\t"
        "fdiv dword ptr [esp + 0x8]\n\t"
        "fxch st(2)\n\t"
        "mov edx, 0\n\t"
        "fdiv dword ptr [esp + 0x8]\n\t"
        "fmulp st(2), st(0)\n\t"
        "fst dword ptr [esp + 0x4]\n\t"
        "fxch st(1)\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [0x00589994]\n\t"
        "fld dword ptr [esp + 0x4]\n\t"
        "fxch st(2)\n\t"
        "fdivr dword ptr [0x0053bd80]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [ecx + 0x1c30]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [0x0058999c]\n\t"
        "fxch st(1)\n\t"
        "fsubr dword ptr [0x0053bd80]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [esp]\n\t"
        "fadd dword ptr [esp]\n\t"
        "fld dword ptr [esp + 0x4]\n\t"
        "fsub dword ptr [esp]\n\t"
        "fld dword ptr [ecx + 0x2b0]\n\t"
        "fxch st(3)\n\t"
        "fst dword ptr [esp + 0x10]\n\t"
        "fxch st(3)\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fxch st(1)\n\t"
        "fxch st(2)\n\t"
        "fxch st(1)\n\t"
        "fxch st(1)\n\t"
        "fmul st(0), st(2)\n\t"
        "fld dword ptr [esp + 0xc]\n\t"
        "fld dword ptr [ecx + 0x2c4]\n\t"
        "fld dword ptr [ecx + 0x2c0]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [ecx + 0x2bc]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [esp + 0xc]\n\t"
        "fxch st(3)\n\t"
        "fadd st(0), st(4)\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [esp + 0x14]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [esp + 0x1c]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [esp + 0xc]\n\t"
        "fnstsw ax\n\t"
        "fstp dword ptr [ecx + 0x254]\n\t"
        "test ah, 0x40\n\t"
        "jnz 6f\n\t"
        "fld dword ptr [ecx + 0x2b0]\n\t"
        "fdiv dword ptr [esp + 0x8]\n\t"
        "fld st(0)\n\t"
        "fmul st(0), st(1)\n\t"
        "fld dword ptr [ecx + 0x2b0]\n\t"
        "fxch st(1)\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fxch st(1)\n\t"
        "fstp st(2)\n\t"
        "fld st(1)\n\t"
        "fxch st(1)\n\t"
        "fdivr dword ptr [0x0053bd80]\n\t"
        "fxch st(1)\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fsubr dword ptr [0x0053bd80]\n\t"
        "fnstsw ax\n\t"
        "fstp dword ptr [esp + 0x18]\n\t"
        "test ah, 0x40\n\t"
        "jz 3f\n\t"
        "fstp st(0)\n\t"
        "fld dword ptr [0x0053bd3c]\n\t"
        "jmp 5f\n"
        "3:\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fnstsw ax\n\t"
        "test ah, 0x1\n\t"
        "jz 4f\n\t"
        "fld dword ptr [0x0053bd64]\n\t"
        "jmp 5f\n"
        "4:\n\t"
        "fld dword ptr [0x0053bd80]\n"
        "5:\n\t"
        "fld dword ptr [esp + 0x18]\n\t"
        "fmul st(0), st(3)\n\t"
        "fadd st(0), st(2)\n\t"
        "fmul st(0), st(1)\n\t"
        "fstp dword ptr [ecx + 0x258]\n\t"
        "fstp st(0)\n\t"
        "fstp st(0)\n\t"
        "fstp st(0)\n\t"
        "jmp 7f\n"
        "6:\n\t"
        "fstp st(0)\n\t"
        "fstp st(0)\n\t"
        "mov dword ptr [ecx + 0x258], edx\n"
        "7:\n\t"
        "fld dword ptr [0x005899a4]\n\t"
        "fld dword ptr [esp + 0x14]\n\t"
        "fld st(1)\n\t"
        "fmul dword ptr [0x00589990]\n\t"
        "fld st(2)\n\t"
        "fxch st(2)\n\t"
        "fdiv dword ptr [esp + 0x8]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [ecx + 0x1c30]\n\t"
        "fld dword ptr [esp + 0xc]\n\t"
        "fxch st(3)\n\t"
        "fmul dword ptr [0x00589998]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [esp]\n\t"
        "fadd dword ptr [esp]\n\t"
        "fxch st(2)\n\t"
        "fdiv dword ptr [esp + 0x8]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [esp + 0x10]\n\t"
        "fxch st(3)\n\t"
        "fsub dword ptr [esp]\n\t"
        "fxch st(1)\n\t"
        "fst dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "faddp st(3), st(0)\n\t"
        "fmul dword ptr [esp + 0xc]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [ecx + 0x1bfc]\n\t"
        "fxch st(2)\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fxch st(1)\n\t"
        "fst dword ptr [esp + 0xc]\n\t"
        "fxch st(2)\n\t"
        "fst dword ptr [esp]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [esp + 0xc]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [ecx + 0x274]\n\t"
        "fld dword ptr [0x005899a8]\n\t"
        "fmul dword ptr [esp]\n\t"
        "fxch st(1)\n\t"
        "fdivr dword ptr [0x0053bd80]\n\t"
        "fxch st(1)\n\t"
        "fdivr dword ptr [ecx + 0x254]\n\t"
        "fxch st(2)\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [ecx + 0x270]\n\t"
        "fxch st(1)\n\t"
        "fdivr dword ptr [0x0053bd80]\n\t"
        "mov eax, dword ptr [0x00589960]\n\t"
        "mov dword ptr [esp + 0x4], eax\n\t"
        "fld dword ptr [esp + 0x4]\n\t"
        "fmul dword ptr [0x0058996c]\n\t"
        "fld dword ptr [esp + 0x4]\n\t"
        "fmul dword ptr [0x00589974]\n\t"
        "fxch st(3)\n\t"
        "fsubr dword ptr [0x0053bd80]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [ecx + 0x1c30]\n\t"
        "fld dword ptr [esp + 0x4]\n\t"
        "fld dword ptr [esp + 0x4]\n\t"
        "fxch st(3)\n\t"
        "fxch st(5)\n\t"
        "fxch st(4)\n\t"
        "fxch st(3)\n\t"
        "fxch st(2)\n\t"
        "fxch st(1)\n\t"
        "fld st(5)\n\t"
        "fxch st(4)\n\t"
        "fsubr dword ptr [0x0053bd80]\n\t"
        "fstp dword ptr [esp + 0x14]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [esp]\n\t"
        "fxch st(3)\n\t"
        "fadd dword ptr [esp]\n\t"
        "fxch st(3)\n\t"
        "fsub dword ptr [esp]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [0x0053bde4]\n\t"
        "fxch st(3)\n\t"
        "fst dword ptr [esp + 0x4]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [esp + 0x4]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [0x0053bde4]\n\t"
        "fxch st(1)\n\t"
        "fadd dword ptr [esp + 0xc]\n\t"
        "fxch st(2)\n\t"
        "fsub dword ptr [esp]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [esp + 0x14]\n\t"
        "fxch st(2)\n\t"
        "fst dword ptr [esp]\n\t"
        "fxch st(2)\n\t"
        "faddp st(1), st(0)\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [ecx + 0x25c]\n\t"
        "fstp dword ptr [ecx + 0x268]\n\t"
        "fld dword ptr [esp + 0x1c]\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fld dword ptr [ecx + 0x2c8]\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fld dword ptr [0x00589964]\n\t"
        "fmul dword ptr [esp]\n\t"
        "fxch st(1)\n\t"
        "fst dword ptr [esp + 0x18]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [ecx + 0x264]\n\t"
        "fnstsw ax\n\t"
        "fstp dword ptr [ecx + 0x26c]\n\t"
        "test ah, 0x40\n\t"
        "jnz 11f\n\t"
        "fld dword ptr [ecx + 0x2c8]\n\t"
        "fdiv dword ptr [esp + 0x8]\n\t"
        "fld st(0)\n\t"
        "fmul st(0), st(1)\n\t"
        "fld dword ptr [ecx + 0x2c8]\n\t"
        "fxch st(1)\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fxch st(1)\n\t"
        "fstp st(2)\n\t"
        "fld st(1)\n\t"
        "fxch st(1)\n\t"
        "fdivr dword ptr [0x0053bd80]\n\t"
        "fxch st(1)\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fsubr dword ptr [0x0053bd80]\n\t"
        "fnstsw ax\n\t"
        "fstp dword ptr [esp + 0x1c]\n\t"
        "test ah, 0x40\n\t"
        "jz 8f\n\t"
        "fstp st(0)\n\t"
        "fld dword ptr [0x0053bd3c]\n\t"
        "jmp 10f\n"
        "8:\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fnstsw ax\n\t"
        "test ah, 0x1\n\t"
        "jz 9f\n\t"
        "fld dword ptr [0x0053bd64]\n\t"
        "jmp 10f\n"
        "9:\n\t"
        "fld dword ptr [0x0053bd80]\n"
        "10:\n\t"
        "fld dword ptr [esp + 0x1c]\n\t"
        "fmul dword ptr [esp + 0x4]\n\t"
        "fadd dword ptr [esp + 0xc]\n\t"
        "fmul st(0), st(1)\n\t"
        "fstp dword ptr [ecx + 0x260]\n\t"
        "fstp st(0)\n\t"
        "jmp 12f\n"
        "11:\n\t"
        "mov dword ptr [ecx + 0x260], edx\n"
        "12:\n\t"
        "fld dword ptr [0x0058997c]\n\t"
        "fxch st(1)\n\t"
        "fld st(1)\n\t"
        "fmul dword ptr [0x00589968]\n\t"
        "fld st(2)\n\t"
        "fmul dword ptr [0x00589970]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [ecx + 0x1c30]\n\t"
        "fld dword ptr [esp + 0x14]\n\t"
        "fld dword ptr [ecx + 0x1bf8]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [esp]\n\t"
        "fxch st(2)\n\t"
        "fadd dword ptr [esp]\n\t"
        "fxch st(4)\n\t"
        "fsub dword ptr [esp]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [0x0053bde8]\n\t"
        "fxch st(4)\n\t"
        "fstp dword ptr [esp + 0x4]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [esp + 0x4]\n\t"
        "fxch st(2)\n\t"
        "fstp dword ptr [esp + 0xc]\n\t"
        "fmul dword ptr [esp + 0x4]\n\t"
        "fxch st(1)\n\t"
        "fadd dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "fadd dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "fmul dword ptr [ecx + 0x1bf8]\n\t"
        "fxch st(2)\n\t"
        "fmulp st(1), st(0)\n\t"
        "fxch st(1)\n\t"
        "fst dword ptr [esp + 0xc]\n\t"
        "fmul dword ptr [0x0053bdec]\n\t"
        "fxch st(1)\n\t"
        "fst dword ptr [esp + 0x14]\n\t"
        "fld dword ptr [esp + 0xc]\n\t"
        "fxch st(1)\n\t"
        "fcomp st(2)\n\t"
        "fld dword ptr [esp + 0x14]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [ecx + 0x278]\n\t"
        "fstp dword ptr [ecx + 0x27c]\n\t"
        "fnstsw ax\n\t"
        "test ah, 0x1\n\t"
        "jz 13f\n\t"
        "fstp dword ptr [ecx + 0x27c]\n\t"
        "jmp 14f\n"
        "13:\n\t"
        "fstp st(0)\n"
        "14:\n\t"
        "fld dword ptr [ecx + 0x2bc]\n\t"
        "fcomp dword ptr [0x0053bd3c]\n\t"
        "fnstsw ax\n\t"
        "test ah, 0x40\n\t"
        "jz 15f\n\t"
        "fld dword ptr [ecx + 0x25c]\n\t"
        "fld dword ptr [ecx + 0x264]\n\t"
        "fld dword ptr [esp + 0x18]\n\t"
        "fld dword ptr [ecx + 0x260]\n\t"
        "fld dword ptr [esp + 0xc]\n\t"
        "fxch st(4)\n\t"
        "fmul dword ptr [0x0053bd38]\n\t"
        "fxch st(3)\n\t"
        "fmul dword ptr [0x0053bd38]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [0x0053bd38]\n\t"
        "fxch st(3)\n\t"
        "fstp dword ptr [ecx + 0x25c]\n\t"
        "fmul dword ptr [0x0053bd38]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [ecx + 0x264]\n\t"
        "fxch st(2)\n\t"
        "fmul dword ptr [0x0053bd38]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [ecx + 0x26c]\n\t"
        "fxch st(1)\n\t"
        "fstp dword ptr [ecx + 0x260]\n\t"
        "fstp dword ptr [ecx + 0x278]\n"
        "15:\n\t"
        "fld dword ptr [0x00589980]\n\t"
        "fmul dword ptr [ecx + 0x278]\n\t"
        "fld dword ptr [esp + 0x10]\n\t"
        "fxch st(1)\n\t"
        "fdivr dword ptr [ecx + 0x25c]\n\t"
        "fstp dword ptr [ecx + 0x280]\n\t"
        "fld dword ptr [0x00589984]\n\t"
        "fmul dword ptr [ecx + 0x278]\n\t"
        "fdivr dword ptr [ecx + 0x25c]\n\t"
        "fxch st(1)\n\t"
        "fld st(1)\n\t"
        "fstp dword ptr [ecx + 0x284]\n\t"
        "fmul dword ptr [0x00589988]\n\t"
        "fsub dword ptr [0x0053bd64]\n\t"
        "fmul st(0), st(1)\n\t"
        "fstp dword ptr [ecx + 0x284]\n\t"
        "fstp st(0)\n\t"
        "add esp, 0x20\n\t"
        "ret\n\t"
        ".att_syntax\n\t"
    );
}
RE_REPLACE_SIG(0x00433000, CFortress_CalculatePropulsionCoefficients, "fortress.cpp", "8a81980400");

// ---- P095l: 0x00432d10 CFortress_ProcessControlInputs ----
// __thiscall(CFortress *ECX), bare RET 0x00432ff8 (asm s103, whole body).
// Per tick for locally-authoritative fortresses: (re)computes the propulsion
// coefficients when dirty or on sub-step 0 (0x00432d22-d41), clears and then
// rebuilds the turn/thrust control-bit dwords 0x2a8/0x2b4 from keyboard
// (VK_LEFT/RIGHT/UP/DOWN + SHIFT via CInputMapper_IsKeyDown) and joystick
// ([0x005eee3c] low 8 bits) for the player fortress, from the script VM /
// forced avoidance for AI fortresses, runs obstacle avoidance CFortress_UpdateObstacleAvoidanceSteering,
// and keeps the 0x471c/0x4720 PREV copies + 0x4724 changed flag for net sync.
// NOT TESTABLE: live input mapper, camera controller, script VM, avoidance and
// propulsion subsystems -> ASM-CHECKED IN FULL this session instead.
// Deltas vs the prep (see RE_NOTES s103): the bit-8 boost gate at 0x00432e75
// fires on C0 = LESS-THAN **or NaN** (prep's `< 0.0f` misses NaN: FLD [0x250]
// FCOMP [0x0053bd3c]=0.0; TEST AH,0x1), while the 0x00432ef9 one is TEST
// AH,0x41 JNZ -> strictly GREATER (prep right); the [0x1bd8] clear and the
// 0x471c/0x4720 copy tail are SKIPPED by both early returns (prep right);
// 0x005bde80/0x005eee3c are re-read at every use site like the original.
void __attribute__((thiscall)) CFortress_ProcessControlInputs(CFortress *this_) {
    // 0x00432d16 CMP [ESI+0x4700],EBX / JZ -> tail-skipping RET
    if (this_->isActive == 0) {
        return;
    }

    // 0x00432d22-00432d41: recompute gate - dirty flag OR first sub-step, and
    // only while the "has propulsion" bit 0x100 is set in flags (TEST AH,0x1).
    if (this_->propulsionDirty214 != 0 || g_TickInFrame == 0) {
        if ((this_->flags & 0x100u) != 0) {
            CFortress_CalculatePropulsionCoefficients(this_);   // 0x00432d3c
            this_->propulsionDirty214 = 0;                      // 0x00432d41
        }
    }

    // 0x00432d47: zero both control-bit dwords FIRST, then bail if locked
    int32_t nLocked = this_->controlsLocked1c34;
    this_->scriptVelCmd2a8 = 0;
    this_->scriptAccelCmd2b4 = 0;
    if (nLocked != 0) {
        return;
    }

    // 0x00432d61: TEST EAX,0x40000 -> player branch; else TEST 0x80000 -> AI
    uint32_t uFlags = this_->flags;
    if ((uFlags & 0x40000u) != 0) {
        // 0x00432d6f-00432db1: only the viewed fortress, no screen-view focus
        // byte ([0x005bbe64]+1), not game-mode-blocked ([0x005b78d0]+0x16, the
        // NULL slot passes), not in build mode ([0x005b7888]==0)
        CFortress *pPlayerFort =
            *(CFortress *volatile *)(uintptr_t)g_pCameraController_5bde80;   // 0x00432d6f/74
        if (pPlayerFort != NULL &&
            *(const uint8_t *)((const uint8_t *)g_pScreen5bbe64 + 0x01) == 0 &&
            this_ == pPlayerFort &&
            (g_pGameModeState_5b78d0 == NULL || g_pGameModeState_5b78d0[0x16] != 0) &&
            g_bSkipTerrainRender_5b7888 == 0) {

            // 0x00432db7: chat/modal input gate: no object, or dword +0xa0 == 0
            if (g_pModal573bbc == NULL ||
                *(const int32_t *)((const uint8_t *)g_pModal573bbc + 0xa0) == 0) {

                // 0x00432dcc: LEFT or joy bit 2 -> turn bit 0x1 (OR into dword)
                if (CInputMapper_IsKeyDown(0x25, 1) != 0 ||
                    (((g_uJoystickButtons_5eee3c & 0xff) >> 2) & 1) != 0) {
                    this_->scriptVelCmd2a8 |= 1;
                }
                // 0x00432dfe: RIGHT or joy bit 3 -> turn bit 0x2
                if (CInputMapper_IsKeyDown(0x27, 1) != 0 ||
                    (((g_uJoystickButtons_5eee3c & 0xff) >> 3) & 1) != 0) {
                    this_->scriptVelCmd2a8 |= 2;
                }
                // 0x00432e30: UP or joy bit 0 -> thrust bit 0x1 (+4 brake, +8 boost)
                if (CInputMapper_IsKeyDown(0x26, 1) != 0 ||
                    (g_uJoystickButtons_5eee3c & 1) != 0) {
                    // 0x00432e51: SHIFT held or joy bit 5
                    if (CInputMapper_IsKeyDown(0x10, 1) != 0 ||
                        (((g_uJoystickButtons_5eee3c & 0xff) >> 5) & 1) != 0) {
                        // 0x00432e75: FLD [ESI+0x250] / FCOMP 0.0 / TEST AH,0x1 -
                        // C0 = speed < 0.0 OR NaN -> boost bit 0x8
                        if (!(this_->f250 >= 0.0f)) {
                            this_->scriptAccelCmd2b4 |= 8;
                        }
                        this_->scriptAccelCmd2b4 |= 4;            // 0x00432e96
                    }
                    this_->scriptAccelCmd2b4 |= 1;                // 0x00432ea4
                }
                // 0x00432eb2: DOWN or joy bit 1 -> reverse bit 0x2 (+8 boost)
                if (CInputMapper_IsKeyDown(0x28, 1) != 0 ||
                    (((g_uJoystickButtons_5eee3c & 0xff) >> 1) & 1) != 0) {
                    // 0x00432ed5: SHIFT or joy bit 5; bit 0x8 only when forward
                    // speed STRICTLY > 0.0 (0x00432ef9: TEST AH,0x41 JNZ skips
                    // on C0(<) or C3(=/NaN))
                    if (CInputMapper_IsKeyDown(0x10, 1) != 0 ||
                        (((g_uJoystickButtons_5eee3c & 0xff) >> 5) & 1) != 0) {
                        if (this_->f250 > 0.0f) {
                            this_->scriptAccelCmd2b4 |= 8;
                        }
                    }
                    this_->scriptAccelCmd2b4 |= 2;                // 0x00432f1a
                }
            }

            // 0x00432f28: camera controller +0xe8 gates avoidance (re-read slot)
            if (*(const int32_t *)((const uint8_t *)g_pCameraController_5bde80 + 0xe8) != 0) {
                CFortress_UpdateObstacleAvoidanceSteering(this_, 1, 1, 1);                     // 0x00432f8f-0x00432f97
            } else {
                this_->avoidanceActive1bd8 = 0;                   // 0x00432f36
            }
        }
    } else if ((uFlags & 0x80000u) != 0) {
        if (g_bAIDisabled_574b50 != 0) {
            // 0x00432f83: AI switched off -> neutral commands, forced avoidance
            this_->scriptVelCmd2a8 = 0;
            this_->scriptAccelCmd2b4 = 0;
            CFortress_UpdateObstacleAvoidanceSteering(this_, 1, 1, 1);
        } else {
            // 0x00432f4d: run one script-VM slice (the VM fills scriptVelCmd2a8 /
            // scriptAccelCmd2b4 at its exit, 0x004b3a63-0x004b3a7b)
            CScriptVM_ExecuteSlice(this_->regBlock1b34);
            // 0x00432f58-00432f81: avoidance per the 0x1bcc/0x1bd0/0x1bd4 toggles
            if (this_->avoidFortresses1bd0 == 0 && this_->avoidTerrain1bcc == 0) {
                this_->avoidanceActive1bd8 = 0;
            } else {
                // PUSH order 0x00432f7e-0x00432f80: terrain, fortresses, hazards
                CFortress_UpdateObstacleAvoidanceSteering(this_,
                             (uint32_t)this_->avoidTerrain1bcc,
                             (uint32_t)this_->avoidFortresses1bd0,
                             (uint32_t)this_->avoidHazards1bd4);
            }
        }
    }

    // 0x00432f9c-00432fd4: net-sync change flag only with a live session and
    // the 0x100 propulsion bit
    if (g_NetSession_574644 != 0 && (this_->flags & 0x100u) != 0) {
        if ((uint32_t)this_->scriptVelCmd2a8 == this_->prevTurnCmd471c &&
            (uint32_t)this_->scriptAccelCmd2b4 == this_->prevThrustCmd4720) {
            this_->ctrlCmdChanged4724 = 0;
        } else {
            this_->ctrlCmdChanged4724 = 1;
        }
    }

    // 0x00432fde-0x00432ff0: the PREV pair is updated on every path that got
    // here (both early RETURNs above jump past this tail)
    this_->prevTurnCmd471c = (uint32_t)this_->scriptVelCmd2a8;
    this_->prevThrustCmd4720 = (uint32_t)this_->scriptAccelCmd2b4;
}
RE_REPLACE_SIG(0x00432d10, CFortress_ProcessControlInputs, "fortress.cpp", "53568bf133");

// ---- P095k: 0x00432a90 CFortress_UpdateTick ----
// __thiscall(CFortress *ECX), bare RET 0x00432d0d; caller Clock_MissionTick (the
// sim-tick loop) CALL at 0x004a4082. Whole body re-read from decomp/strat_all.asm
// THIS session (638 B). NOT TESTABLE (world/net/D3D callees) -> asm-checked.
// Per tick: build/pause gate (skip non-viewed fortress, clamp energy in build
// mode), time-based sensor scans, the 8-slot position/yaw history ring, the
// prevPos/prevHeading mirror, then the LOCAL-authority chain (0x00433580, flags
// filter, controls, 0x0043bf80, physics 0x00433660, net transform broadcast) or
// the REMOTE interpolation branch (0x00406660 + f42c -> f250 dword copy),
// components/power (0x00431be0), the mesh-dirty notify/rebuild, 0x00437210,
// attached-projectile stepping on sub-step 0, and the auto-rebuild/AI tail.
// Deltas vs the prep (RE_NOTES s103): all conditions matched the asm; the ring
// index is the DWORD at 0x494 with INC-then-store-0 (no modulo); the authority
// branch RE-STORES the prev triple and re-reads posZ for 0x208 (0x00432ba0-bb4);
// the tail guard re-reads [0x4700] a second time at 0x00432cdd.
void __attribute__((thiscall)) CFortress_UpdateTick(CFortress *this_) {
    // 0x00432a90/00432a98: both bytes loaded at entry into AL (order irrelevant)
    uint8_t bSpecialGate = g_bMultiplayerMode_5b8868;   // "mp" byte (globals.h name)
    uint8_t bBuildGate = g_bSkipTerrainRender_5b7888;   // build/edit-mode byte (s103 note)

    // 0x00432a90-00432ac7: (mp!=0 && [0x005b78d0]+0x16==0) || build-mode:
    // only the VIEWED fortress continues; in build mode clamp component energy.
    if ((bSpecialGate != 0 && g_pGameModeState_5b78d0[0x16] == 0) || bBuildGate != 0) {
        if (this_ != *(CFortress *volatile *)(uintptr_t)g_pCameraController_5bde80) {
            return;                                     // 0x00432abb JNZ 0x00432d0b
        }
        if (bBuildGate != 0) {                          // 0x00432ac1 TEST AL,AL
            CFortress_ClampAllComponentEnergyToMax(this_);   // 0x00432ac7
        }
    }

    // 0x00432acc-00432b1c: sensor scans when game time reached 0x1d60; the
    // reschedule keeps the DIV only when eval+interval UNDERFLOWED past next
    // (JC 0x00432af5), and all compares are UNSIGNED (JC/JAE).
    uint32_t uEvalTime = (uint32_t)g_GameMs + (uint32_t)PROJ_TICK_MS[g_TickInFrame];
    uint32_t uNextScan = this_->nextSensorScanMs1d60;
    if (uEvalTime >= uNextScan) {
        uint32_t uInterval = this_->sensorScanMs1d5c;   // DIV by 0 faults like the original
        if (uEvalTime + uInterval >= uNextScan) {
            this_->nextSensorScanMs1d60 = uInterval + uNextScan;      // 0x00432af7
        } else {
            this_->nextSensorScanMs1d60 =
                ((uEvalTime - uNextScan) / uInterval + 1) * uInterval + uNextScan;
        }
        Fortress_ScanNearbyFortresses(this_);           // 0x00432b15 (RE_REPLACE'd above)
        Fortress_ScanNearbyWorldStructures(this_);      // 0x00432b1c
    }

    // 0x00432b21-00432b68: 8-slot (x,z)-pair + 8-entry yaw history ring; the
    // dword copies of the float slots keep sNaN bits like the original MOVs.
    int32_t nIdx = this_->histRingIdx494;
    uint32_t uPosX = *(const uint32_t *)&this_->posX;
    uint32_t uPosZ = *(const uint32_t *)&this_->posZ;
    uint32_t uYaw = *(const uint32_t *)&this_->heading;
    ((uint32_t *)this_->histPos434)[2 * nIdx] = uPosX;         // 0x00432b2d
    ((uint32_t *)this_->histPos434)[2 * nIdx + 1] = uPosZ;     // 0x00432b3a
    ((uint32_t *)this_->histYaw474)[this_->histRingIdx494] = uYaw;  // 0x00432b4d (re-read)
    int32_t nNext = this_->histRingIdx494 + 1;                 // 0x00432b54 re-read
    this_->histRingIdx494 = nNext;
    if (nNext >= 8) {                                 // CMP EAX,8 / JL keeps / else 0
        this_->histRingIdx494 = 0;
    }

    // 0x00432b72-00432b9e: mirror the current pos/heading into the PREV slots;
    // the authority byte [0x4700] is read BETWEEN the stores (order per asm).
    *(uint32_t *)&this_->prevPosZ208 = uPosZ;          // 0x00432b84
    int32_t bAuthority = this_->isActive;              // 0x00432b8a
    *(uint32_t *)&this_->prevPosX204 = uPosX;          // 0x00432b90
    *(uint32_t *)&this_->prevHeading210 = uYaw;        // 0x00432b98 (before the JZ)
    if (bAuthority != 0) {
        // 0x00432ba0-0x00432bba: the original re-stores the triple (re-reading
        // posZ) right before the spawn/sink scale update - no intervening call
        // changes them.
        *(uint32_t *)&this_->prevHeading210 = uYaw;    // 0x00432ba6
        *(uint32_t *)&this_->prevPosX204 = uPosX;      // 0x00432bae
        *(uint32_t *)&this_->prevPosZ208 = *(const uint32_t *)&this_->posZ;  // 0x00432ba0/08
        CFortress_UpdateSpawnAndSinkScale(this_);      // 0x00432bba (hooked in this TU, P095n)

        // 0x00432bbf-0x00432be4: active flags = base flags with three filters
        // (AL&1, AL&6, AH&0x10 = bit 0x1000), each AND written in place.
        uint32_t uActive = this_->flags10;
        this_->flags = uActive;                        // 0x00432bc4
        if ((uActive & 0x1u) == 0) {
            uActive &= 0xc5b011ffu;
            this_->flags = uActive;                    // 0x00432bd1
        }
        if ((uActive & 0x6u) != 0) {
            uActive &= 0xc5b073ffu;
            this_->flags = uActive;                    // 0x00432bd8
        }
        if ((uActive & 0x1000u) != 0) {
            uActive &= 0xffb013ffu;
            this_->flags = uActive;                    // 0x00432be4
        }

        CFortress_ProcessControlInputs(this_);         // 0x00432bed (this TU)

        if ((this_->flags & 0x1000u) != 0) {           // 0x00432bf2 TEST AH,0x10
            CFortress_UpdateDeathSequence(this_);
        }
        CFortress_IntegratePhysicsStep(this_);         // 0x00432c03 (this TU, P095o)
        if (g_NetSession_574644 != 0) {                // 0x00432c08
            CGameEntity_BroadcastTransformUpdateByDistanceLOD(this_);
        }
    } else {
        // 0x00432c1a-0x00432c2d: remote entity: interpolate for this sub-step,
        // then forward speed := the interpolated net speed (raw dword copy).
        CGameEntity_InterpolateNetTransform(this_, g_TickInFrame);
        *(uint32_t *)&this_->f250 = *(const uint32_t *)&this_->f42c;
    }

    // 0x00432c35: components/power distribution (this TU, line 4285)
    Fortress_UpdateComponentsAndPowerDistribution(this_);

    // 0x00432c3a-0x00432c73: mesh-dirty: notify net, rebuild when bit 0x100,
    // clear the flag.
    if (this_->rebuildFlag4674 != 0) {
        if (this_->isActive != 0 && g_NetSession_574644 != 0) {
            CNetEntityProxy_SendOpcode_20(this_->netProxy);   // 0x00432c57/5d, no NULL guard
        }
        if ((this_->flags & 0x100u) != 0) {            // 0x00432c65 TEST AH,0x1
            CFortress_Rebuild3DMeshAndPerimeter(this_, 0);    // 0x00432c6e
        }
        this_->rebuildFlag4674 = 0;                    // 0x00432c73
    }

    // 0x00432c7d-0x00432c89
    if (this_->isActive != 0) {
        CFortress_ProcessPendingBuildActions(this_);
    }

    // 0x00432c8e-0x00432cc8: attached effects/projectiles advance only on the
    // FIRST sub-step of the frame; the pool-return call returns the next node.
    if (g_TickInFrame == 0) {
        CProjectileOrEffect *pProj = this_->projList0d4;
        while (pProj != NULL) {
            Proj_UpdatePhysicsStep(pProj);             // 0x00432ca3
            Proj_UpdateLifetime(pProj);                // 0x00432caa
            if (pProj->pendingDestroy != 0) {          // 0x00432caf [node+0x1c0]
                pProj = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(pProj, 0);
            } else {
                pProj = pProj->next;                   // 0x00432cc6
            }
        }
    }

    // 0x00432ccc-0x00432d06: local AI tail: auto-rebuild/repair tick, then the
    // alert-driven 0x0043a3b0 (flags2e0 bit 0x800, core present, and the 0x1000
    // bit of the FILTERED active flags CLEAR; [0x4700] read twice, 0x00432cd4/cdd)
    if (this_->isActive != 0) {
        CFortress_TickAutoRebuildAndTileRepair(this_);
        if (this_->isActive != 0 && (this_->flags2e0 & 0x800u) != 0 &&
            this_->coreComponent != NULL && (this_->flags & 0x1000u) == 0) {
            CFortress_UpdateExposedCoreOverload(this_);
        }
    }
}
RE_REPLACE_SIG(0x00432a90, CFortress_UpdateTick, "fortress.cpp", "a068885b00");

// End of RE_FUNC macro scope for functions defined later in this TU
#undef CFortress_UpdateDeathSequence
#undef CFortress_ProcessPendingBuildActions
#undef CFortress_UpdateExposedCoreOverload
#undef CFortress_UpdateObstacleAvoidanceSteering

// ================= I110 chunk 1 (session 106, P096a-P096e preps) =================
// Hex-grid query helpers + the influence-list container helpers. The prep files
// carried their own CFortress/CDynArray copies; REJECTED - this TU uses the
// component.h CFortress and containers.h CDynArray (repo rule: fix toward the
// repo header). Where the prep code disagreed with the exe bytes I checked this
// session (read_memory dumps quoted below), the BYTES win.

// 0x00434e40: __thiscall(CFortress *this_, const int32_t *pHex), RET 4.
// 1 if the hex is inside 0..31 on both axes and hexFlags(+0x5784) bit 0x10000
// ("hex exists") is set. Entry bytes THIS session: 8b542404 (MOV EDX,[ESP+4]),
// 8b02 (MOV EAX,[EDX]), 85c0/7c2b (x<0 -> ret0), 83f820/7d26 (x>=32 -> ret0).
int __attribute__((thiscall)) CFortress_IsHexOccupied(CFortress *this_, const int32_t *pHex)
{
    int32_t x = pHex[0];
    if (x < 0 || x >= 32) {                            // 0x00434e46-53
        return 0;
    }
    int32_t z = pHex[1];                               // second [EDX+4] read
    if (z < 0 || z >= 32) {
        return 0;
    }
    return (this_->hexFlags[x][z] & 0x10000u) != 0 ? 1 : 0;
}
RE_REPLACE_SIG(0x00434e40, CFortress_IsHexOccupied, "fortress.cpp", "8b5424048b");

// 0x00435230: __fastcall(CDynArray *this_ = ECX, int32_t index = EDX), plain RET.
// Removes element `index`; index<0 addresses the LAST element (LEA EDX,[ECX-1]
// 0x00435246); index>=nCount returns 0 (CMP EDX,ECX / JL back 0x004352a2-2a4).
// The tail slot is zeroed (REP STOSD/STOSB 0x0043528b-99) only when bZeroInit
// != 0: MOV EAX,[ESI+0x14] at 0x00435271 feeds TEST EAX,EAX at 0x00435276, and
// the JE 0x0043527e skips the zero on ZF (XOR EAX,EAX at 0x00435287 is just the
// STOS fill value). Full byte dump 0x00435230..0x004352ad read THIS session.
int __attribute__((fastcall)) CDynArray_RemoveAt(CDynArray *this_, int32_t nIndex)
{
    if (this_ == NULL) {                               // 0x00435237-3d TEST ESI / RET 0 path
        return 0;
    }
    int32_t nCount = this_->nCount;                    // 0x00435240 MOV ECX,[ESI+4]
    if (nIndex < 0) {
        nIndex = nCount - 1;                           // 0x00435246 LEA EDX,[ECX-1]
    } else if (nIndex >= nCount) {                     // 0x004352a2-2a4 CMP EDX,ECX / JL back
        return 0;                                      // 0x004352a7-2ad XOR EAX; RET
    }
    int32_t nElemSize = this_->nElemSize;              // 0x00435249 MOV EDI,[ESI+8]
    uint8_t *pElem = (uint8_t *)this_->pData + (size_t)nIndex * (size_t)nElemSize;
                                                       // 0x0043524e-5a IMUL / MOV EBX,[ESI] / ADD
    int32_t nMove = nCount - nIndex - 1;               // 0x00435258-5c SUB ECX,EDX / DEC ECX
    if (nMove > 0) {                                   // 0x0043525e TEST/JLE
        CRT_memmove(pElem, pElem + nElemSize, (size_t)nMove * (size_t)nElemSize); // CALL 0x00435265 (memmove)
    }
    int32_t bZeroInit = this_->bZeroInit;              // 0x00435271 MOV EAX,[ESI+0x14]
    nCount = this_->nCount - 1;                        // 0x0043526d/74-75 DEC, store
    this_->nCount = nCount;
    if (bZeroInit != 0) {                              // 0x00435276 TEST EAX,EAX / 0x0043527e JE skips
        memset((uint8_t *)this_->pData + (size_t)nCount * (size_t)nElemSize, 0, (size_t)nElemSize);
                                                       // REP STOSD + REP STOSB 0x0043528b-99
    }
    return 1;                                          // 0x00435297 MOV EAX,1
}
RE_REPLACE_SIG(0x00435230, CDynArray_RemoveAt, "fortress.cpp", "53568bf157");

// 0x004352b0: __fastcall(CDynArray *array = ECX, int32_t index = EDX), plain RET.
// Canonical name + convention from clock_fixes.cpp:162 / scenevis.cpp:23 (and the
// scenevis.cpp:362 inline twin). Bytes THIS session (0x004352b0..0x004352d7):
// NULL array -> NULL (85 c9 / 33 c0 / c3); i<0 -> MOV EDX,[ECX+4], DEC, IMUL
// EAX,[ECX+8], ADD EAX,[ECX] (03 01 = pData DEREFERENCED, not the ECX register)
// -> last element; i>=count (CMP EDX,[ECX+4] 0x004352c8) -> NULL; else
// pData + index*nElemSize. Matches the prep; the earlier draft of this function
// used the OBJECT as base - a ModRM misread of 03 01, caught by the self-test.
void *__attribute__((fastcall)) CDynArray_GetElementPtr(CDynArray *pArray, int32_t nIndex)
{
    if (pArray == NULL) {                              // 0x004352b0-0xb6
        return NULL;
    }
    if (nIndex < 0) {                                  // 0x004352b8 85d2 / 7d0d
        return (uint8_t *)pArray->pData + (size_t)pArray->nElemSize * (size_t)(pArray->nCount - 1);
    }
    if (nIndex >= pArray->nCount) {                    // 0x004352c8 3b51 04 / 7c03
        return NULL;                                   // 0x004352cd-2c XOR EAX; RET
    }
    return (uint8_t *)pArray->pData + (size_t)pArray->nElemSize * (size_t)nIndex;
}
RE_REPLACE_SIG(0x004352b0, CDynArray_GetElementPtr, "fortress.cpp", "85c9750333");

// 0x00434380: __thiscall(CFortress *this_, uint32_t nDir, int32_t *pHex), RET 8.
// Steps the hex coord pHex[] one cell in direction 0..5; nDir>5 leaves it
// unchanged; this_ unused. Body shape per P096a (early-return jumps in the
// odd-parity dirs 2/4 and dir 3, matching the original's jump structure);
// entry bytes 8b 44 24 08 53 read_memory THIS session. Result pairs:
// d0 (-1,0) d1 (even?-1:0,-1) d2 (odd?+1:0,-1) d3 (+1,0)
// d4 (odd?+1:0,+1) d5 (even?-1:0,+1). Self-tested over all dirs (see
// st_fortress.cpp), so no original per-line addresses are quoted.
void __attribute__((thiscall)) CFortress_StepHexInDirection(CFortress *this_, uint32_t nDir, int32_t *pHex)
{
    (void)this_;
    int32_t dx = 0, dz = 0;
    switch (nDir) {
    case 0: dx = -1; break;
    case 1: dz = -1; if ((pHex[1] & 1) == 0) dx = -1; break;
    case 2: dz = -1;
        if ((pHex[1] & 1) != 0) { pHex[0] += 1; pHex[1] += dz; return; }
        break;
    case 3: pHex[0] += 1; return;                             // dz always 0 here
    case 4: dz = 1;
        if ((pHex[1] & 1) != 0) { pHex[0] += 1; pHex[1] += dz; return; }
        break;
    case 5: dz = 1; if ((pHex[1] & 1) == 0) dx = -1; break;
    default: break;
    }
    pHex[0] += dx; pHex[1] += dz;
}
RE_REPLACE_SIG(0x00434380, CFortress_StepHexInDirection, "fortress.cpp", "8b44240853");

// 0x0053bd80 = 1.0f (bytes 00 00 80 3f read_memory THIS session); the health-
// ratio limit in ValidateHexAction (Ghidra _DAT_0053bd80).
// 0x00436530 CFortress_SimulateHexBuildTotalCost was the P096c RE_FUNC hypothesis
// until I111 chunk 1 (P097a, THIS session) rebuilt it - prototype now, body at the
// "P097a" section at the end of this file; the ValidateHexAction tail below calls
// the real function. The "can afford/borrow" check is still original (RE_FUNC):
// prototype was the P096c hypothesis (thiscall + shown stack args -> RET 0xC); the
// ValidateHexAction differential pins it via the self-test runner's ESP-change check.
int __attribute__((thiscall)) CFortress_SimulateHexBuildTotalCost(CFortress *this_,
        const int32_t *pHex, int32_t bFortify, int32_t bBaseCostOnly);
// I112 s115: REBUILT in this TU (body at end of file); forward declaration so the
// cost-simulation callers below bind the real definition.
int __attribute__((thiscall)) CFortress_CanAffordResourceCost(CFortress *this_,
        float fOreCost, float fFloatstoneCost, float fCrystalCost);  // RET 0xc
// 0x0043b010 (I112 s116 P098e) - the RE_FUNC at the ProcessPendingBuildActions
// block is gone; defined below next to 0x0043aec0, callers bind direct.
void __attribute__((thiscall)) CFortress_DeductResourceCost(CFortress *this_,
        float fOreCost, float fFloatstoneCost, float fCrystalCost);  // RET 0xc

// 0x00434660: __thiscall(CFortress *this_, const int32_t *pHex, int param_2,
// int param_3, int param_4, int param_5, int param_6), RET 0x18. Structure,
// gates, +0x46f4/f8/fc <-> f1d68/floatstone(0x1d70)/f1d6c cost-stock PAIRING,
// the fixed six (15/16/17) centre-neighbour probes, the dir-5 CFortress_StepHexInDirection
// call in the trial loop and the "stock < cost" FORM in the simulate block
// were all read from the Ghidra decompile of 0x00434660 pulled THIS session;
// the busy gates read the FULL dwords at +0x13c and +0x148 (decompile:
// *(int *)(this + 0x13c)), dword view via the d3dapp.cpp:14785 idiom.
// No per-line original addresses are quoted (body not read from the asm: the
// function is self-tested; label = self-tested).
// param_2 != 0 = check add/repair, == 0 = check delete. param_3 = fortify variant.
// param_4 = allow the simulated-total-cost tail. param_5 gates the "busy" early
// exits on (dword@0x13c != 0 || field148 != 0). Returns 0/1/2/3/5/6/7/8.
int __attribute__((thiscall)) CFortress_ValidateHexAction(CFortress *this_, const int32_t *pHex,
                                                          int32_t param_2, int32_t param_3,
                                                          int32_t param_4, int32_t param_5,
                                                          int32_t param_6)
{
    // zero the action-cost triplet (Ghidra: stores of 0 at +0x46fc, +0x46f8, +0x46f4)
    this_->fActionCost46fc = 0.0f;
    this_->fActionCost46f8 = 0.0f;
    this_->fActionCost46f4 = 0.0f;

    if ((this_->flags & 0x400u) == 0) {                       // Ghidra: +0x14 & 0x400
        return 0;
    }
    int32_t hx = pHex[0];                                     // bounds 1..30 on both axes
    if (hx < 1 || hx > 30) {
        return 0;
    }
    int32_t hz = pHex[1];
    if (hz < 1 || hz > 30) {
        return 0;
    }
    if (hx == 16 && hz == 16) {                               // centre floatstone hex (Ghidra 0x10,0x10)
        return 1;
    }

    uint32_t uState = this_->hexFlags[hx][hz];                // +0x5784 at hx*0x20+hz (Ghidra)
    int32_t *pQueued13c = (int32_t *)&this_->byte13c;         // dword view (d3dapp.cpp:14785 idiom)

    if ((uState & 0x10000u) != 0) {
        // ---- hex EXISTS ----
        if (param_2 != 0) {
            // repair/fortify request
            if ((*pQueued13c != 0 || this_->field148 != 0) && param_5 != 0) {
                return 3;                                     // busy
            }
            if (this_->hexGrid[hx][hz] != 0) {                // unit on the hex (+0x2d88 dword cell)
                return 3;
            }
            int32_t nHp = (int32_t)(uState & 0xFFFFu);
            long double fRatio;                               // x87: FILD + FDIV (80-bit)
            if ((uState & 0x80000u) == 0 && param_3 == 0) {   // Ghidra: & 0x80000 / param_3 gate
                fRatio = (long double)nHp / (long double)g_fHexMaxHPNormal_589950;
            } else {
                fRatio = (long double)nHp / (long double)g_fHexMaxHPFortified_589954;
                // M144-49 (rows TRUE): 0x00434759 FCOM 1.0 / TEST AH,0x1 enters the
                // cost computation on C0 = BELOW OR UNORDERED, so a NaN ratio writes
                // the NaN triplet (0x00434766-92); IEEE `<` skipped it.
                if (!(fRatio >= (long double)g_fOne_53bd80)) { // cost = missing * Fortified triplet
                    long double fMissing = (long double)g_fOne_53bd80 - fRatio;
                    this_->fActionCost46f4 = (float)(g_fHexCostFortified0_5898fc * fMissing);
                    this_->fActionCost46f8 = (float)(g_fHexCostFortified1_589900 * fMissing);
                    this_->fActionCost46fc = (float)(g_fHexCostFortified2_589904 * fMissing);
                }
            }
            // M144-49 rows 2/3 TRUE: 0x0043479a FCOM 1.0 runs the stock ladder on
            // C0 (below OR NaN); 0x004347ad/c0/d3 TEST AH,0x41 JZ abort to the
            // borrow check ONLY on ORDERED cost > stock, so any NaN comparison
            // CONTINUES and returns 7 (0x004347e0); 0x004347f1 FCOMP 1.0 calls
            // CanAfford on C0 (below OR NaN) as well.
            if (!(fRatio >= (long double)g_fOne_53bd80) &&    // payable from stocks -> repair OK
                !(this_->fActionCost46f4 > this_->f1d68) &&
                !(this_->fActionCost46f8 > this_->floatstone) &&
                !(this_->fActionCost46fc > this_->f1d6c)) {
                return 7;
            }
            if (!(fRatio >= (long double)g_fOne_53bd80) &&    // or via the borrow check
                CFortress_CanAffordResourceCost(this_, this_->fActionCost46f4,
                                                this_->fActionCost46f8,
                                                this_->fActionCost46fc) != 0) {
                return 7;
            }
            return 3;
        }
        // delete request: only when the topology word allows deletion (bit 0x80);
        // Ghidra indexes the 0x00546358 word table with *(int*)(this+0x4784+cell*4).
        if ((g_auHexTopologyTable_546358[(uint32_t)this_->hexFlags4784[hx][hz]] & 0x80u) == 0) {
            return 1;
        }
        this_->hexFlags[hx][hz] = uState & ~0x10000u;         // temp UN-mark (Ghidra AND 0xfffeffff)
        int32_t pair[2];
        int32_t s0, s1, s2, s3, s4, s5;
        pair[0] = 15; pair[1] = 16; s0 = CFortress_IsHexOccupied(this_, pair); // six fixed probes
        pair[0] = 15; pair[1] = 15; s1 = CFortress_IsHexOccupied(this_, pair); // (Ghidra 0xf/0x10/0x11)
        pair[0] = 16; pair[1] = 15; s2 = CFortress_IsHexOccupied(this_, pair);
        pair[0] = 17; pair[1] = 16; s3 = CFortress_IsHexOccupied(this_, pair);
        pair[0] = 16; pair[1] = 17; s4 = CFortress_IsHexOccupied(this_, pair);
        pair[0] = 15; pair[1] = 17; s5 = CFortress_IsHexOccupied(this_, pair);
        this_->hexFlags[hx][hz] = this_->hexFlags[hx][hz] | 0x10000u; // restore (reloaded OR)
        if ((s0 | s1 | s2 | s3 | s4 | s5) == 0) {             // lone hex -> not deletable
            return 1;
        }
        if ((*pQueued13c != 0 || this_->field148 != 0) && param_5 != 0) {
            return 1;                                         // busy
        }
        return 5;                                             // deletable
    }

    // ---- hex ABSENT ----
    if (param_2 == 0) {                                       // delete a non-existent hex
        return 1;
    }
    if ((*pQueued13c != 0 || this_->field148 != 0) && param_5 != 0) {
        return 2;                                             // busy
    }
    if ((uState & 0x800000u) != 0) {                          // Ghidra: & 0x800000 -> refuse
        return 2;
    }
    if (param_3 != 0) {                                       // set the fortified triplet
        this_->fActionCost46f4 = g_fHexCostFortified0_5898fc;
        this_->fActionCost46f8 = g_fHexCostFortified1_589900;
        this_->fActionCost46fc = g_fHexCostFortified2_589904;
    } else {                                                  // set the normal triplet
        this_->fActionCost46f4 = g_fFortCapNormal0_5898f0;
        this_->fActionCost46f8 = g_fFortCapNormal1_5898f4;
        this_->fActionCost46fc = g_fFortCapNormal2_5898f8;
    }
    if (this_->hexFlags4784[hx][hz] == 0) {                   // neighbour mask empty
        return 2;
    }
    // M144-49 row 4 TRUE: 0x00434a54 FLD *c4; FCOMP grid; TEST AH,0x1 JNZ ->
    // return-2 on C0 = radius BELOW grid OR UNORDERED (NaN radius/grid returns 2
    // here, while IEEE `grid > radius` fell through to the stock ladder).
    if (!(*this_->boundaryRadius_c4 >= g_afHexCenterDistGrid_5bc4f0[hx][hz])) {
        return 2;                                            // outside build radius (or NaN)
    }
    // M144-49 row 5 TRUE: 0x00434a70/a83/a96 TEST AH,0x41 abort to CanAfford
    // (0x00434aa3) ONLY on ORDERED cost > stock; a NaN cost/stock continues the
    // ladder and skips CanAfford entirely (0x00434aa1 JNZ -> 0x00434ac5).
    if ((this_->fActionCost46f4 > this_->f1d68 ||            // payable from stocks
         this_->fActionCost46f8 > this_->floatstone ||
         this_->fActionCost46fc > this_->f1d6c) &&
        CFortress_CanAffordResourceCost(this_, this_->fActionCost46f4,
                                        this_->fActionCost46f8,
                                        this_->fActionCost46fc) == 0) {
        return 2;
    }
    this_->hexFlags[hx][hz] = this_->hexFlags[hx][hz] | 0x10000u; // trial mark

    int32_t nDir = 0;                                         // 6-direction topology trial loop
    for (; nDir < 6; ++nDir) {
        int32_t dx = 0, dz = 0;
        switch (nDir) {                                       // Ghidra switchD_00434af6 + joined
        case 0: dx = -1; break;                               //        _r0x00434b3f (parity on hz)
        case 1: dz = -1; if ((hz & 1) == 0) dx = -1; break;
        case 2: dz = -1; if ((hz & 1) != 0) dx = 1; break;
        case 3: dx = 1; break;
        case 4: dz = 1;  if ((hz & 1) == 0) dx = -1; break;
        case 5: dz = 1;  if ((hz & 1) != 0) dx = 1; break;
        }
        int32_t nx = hx + dx;
        int32_t nz = hz + dz;
        if (nx >= 0 && nx < 32 && nz >= 0 && nz < 32 &&
            g_afHexCenterDistGrid_5bc4f0[nx][nz] <= *this_->boundaryRadius_c4) {
            int32_t b[2];
            int32_t s0, s1, s2, s3, s4, s5;
            b[0] = nx - 1; b[1] = nz;
            s0 = CFortress_IsHexOccupied(this_, b);
            b[0] = nx + ((nz & 1) != 0 ? 0 : -1); b[1] = nz - 1;
            s1 = CFortress_IsHexOccupied(this_, b);
            b[0] = nx + ((nz & 1) != 0 ? 1 : 0); b[1] = nz - 1;
            s2 = CFortress_IsHexOccupied(this_, b);
            b[0] = nx + 1; b[1] = nz;
            s3 = CFortress_IsHexOccupied(this_, b);
            b[0] = nx + ((nz & 1) != 0 ? 1 : 0); b[1] = nz + 1;
            s4 = CFortress_IsHexOccupied(this_, b);
            b[0] = nx; b[1] = nz;                             // Ghidra: this dir goes through
            CFortress_StepHexInDirection(this_, 5, b);        // CFortress_StepHexInDirection(5, pair), then an
            s5 = (b[0] >= 0 && b[0] < 32 && b[1] >= 0 && b[1] < 32 &&
                  (this_->hexFlags[b[0]][b[1]] & 0x10000u) != 0) ? 1 : 0;   // inline bounds+bit test
            uint32_t uMask = (uint32_t)(s0 | (s1 << 1) | (s2 << 2) | (s3 << 3) | (s4 << 4) | (s5 << 5));
            if ((this_->hexFlags[nx][nz] & 0x10000u) == 0 &&  // empty neighbour + bad topology
                ((g_auHexTopologyTable_546358[uMask] & 0x80u) == 0 ||
                 (g_auHexTopologyTable_546358[uMask] & 0x100u) != 0)) {
                break;                                        // -> loop ends with nDir < 6
            }
        }
    }
    this_->hexFlags[hx][hz] = this_->hexFlags[hx][hz] & ~0x10000u; // un-trial (Ghidra & 0xfffeffff)

    if (nDir == 6) {                                          // all six dirs clean
        return 6;
    }
    if (param_4 == 0) {
        return 2;
    }
    if (param_5 != 0) {                                       // simulated total cost tail
        if (CFortress_SimulateHexBuildTotalCost(this_, pHex, param_3, param_6) == 0) {
            return 2;
        }
        if ((this_->f1d68 < this_->fActionCost46f4 ||         // "stock < cost" FORM per the Ghidra
             this_->floatstone < this_->fActionCost46f8 ||    // decompile (matters if Simulate left
             this_->f1d6c < this_->fActionCost46fc) &&        // a NaN cost: it skips CanAfford)
            CFortress_CanAffordResourceCost(this_, this_->fActionCost46f4,
                                            this_->fActionCost46f8,
                                            this_->fActionCost46fc) == 0) {
            return 2;
        }
    }
    return 8;
}
RE_REPLACE_SIG(0x00434660, CFortress_ValidateHexAction, "fortress.cpp", "83ec405355");

// ================= P096j (I110 chunk 4, last of M096) =================
// Footprint lookup tables (same addresses/typings as d3dapp.cpp:14165-14169 and
// fortfile.cpp:142-144: stride-2 hex-pair records at 0x00548679 (packed byte at
// pFp[-1], flags at pFp), int16 start-offset table at 0x00576740, rotation byte
// tables 0x00575b67 (rotX) / 0x00575567 (rotY) indexed by raw rotIdx - every read
// size taken from the asm of 0x00436260/0x004363f0 THIS session; world.cpp:3620-
// 3621 cites the same 0x00576740 -> 0x00548679 chain).
#define g_FootprintOffsetTable   ((const int16_t *)(uintptr_t)0x00576740u)
#define g_FootprintHexData       ((const uint8_t *)(uintptr_t)0x00548679u)
#define g_acFootprintRotX        ((const int8_t *)(uintptr_t)0x00575b67u)
#define g_acFootprintRotY        ((const int8_t *)(uintptr_t)0x00575567u)

// 0x00436100: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nAction),
// RET 0x8 (size 192; asm read in full THIS session). Queues a hex build/fortify/
// delete action. The action is the FULL DWORD at +0x13c (byte13c slot; dword-view
// cast = the byte150 precedent at fortress.cpp:1073) and the coords go to
// +0x140/+0x144 (00436109/00436114/0043611e).
// nAction != 3 (CMP 00436111, JZ -> 00436173): if field51c (auto-repair tile
// count, component.h:687) != 0 and hexFlags bit 0x200000 set (TEST 0043613a),
// decrement field51c (single read 00436126, DEC+store 00436147-48); then the cell
// ANDs 0xfedfffff (load 0043615f, store 0043616c).
// nAction == 3 (00436173-4361bb): same shape with dmgFortCount520 and bit
// 0x400000, clearing via AND 0xffbfffff.
void __attribute__((thiscall)) CFortress_QueueHexBuildAction(CFortress *this_,
        const int32_t *pHex, int32_t nAction)
{
    *(int32_t *)&this_->byte13c = nAction;                     // 00436109 DWORD store
    this_->field140 = pHex[0];                                 // 00436114
    this_->field144 = pHex[1];                                 // 0043611e
    if (nAction != 3) {
        if (this_->field51c != 0 &&
            (this_->hexFlags[pHex[0]][pHex[1]] & 0x200000u) != 0) {
            this_->field51c -= 1;                              // 00436147-48
        }
        this_->hexFlags[pHex[0]][pHex[1]] &= 0xfedfffffu;       // 0043615f-6c
    } else {
        if (this_->dmgFortCount520 != 0 &&
            (this_->hexFlags[pHex[0]][pHex[1]] & 0x400000u) != 0) {
            this_->dmgFortCount520 -= 1;                       // 00436194-95
        }
        this_->hexFlags[pHex[0]][pHex[1]] &= 0xffbfffffu;       // 004361ae-bb
    }
}
RE_REPLACE_SIG(0x00436100, CFortress_QueueHexBuildAction, "fortress.cpp", "8b5424088b");

// 0x004361c0: __thiscall(CFortress *this_, int32_t nSlot), RET 0x4 (size 92; asm
// THIS session). Queues a unit REBUILD from repair-blueprint slot nSlot of
// queue530 (component.h:704; stride 0x58 via LEA 5x/11x at 004361de-e1). The
// entry field map is the one d3dapp.cpp:14194-14205 already documented from the
// decompile, confirmed by this asm:
//   dword@+0x168 (byte168 slot) = 1              "queued build is a rebuild" (004361c4)
//   dword@+0x164 (byte164 slot) = nSlot          (004361ce)
//   buildActive14c = 2                           queued-unit action 2 (004361d4)
//   field154 = entry+0x0c hexX, field158 = entry+0x10 hexY (004361e4/004361f1)
//   dword@+0x15c (byte15c slot) = DWORD at entry+0x08 = facing (00436201; the
//     entry's +0x08 is read as a DWORD here although the save serializer copies
//     it as a byte - component.h:109)
//   buildDef160 = entry+0x00 compDef             (0043620d-13)
void __attribute__((thiscall)) CFortress_QueueUnitRebuildFromBlueprint(
        CFortress *this_, int32_t nSlot)
{
    *(int32_t *)&this_->byte168 = 1;                           // 004361c4
    *(int32_t *)&this_->byte164 = nSlot;                       // 004361ce
    this_->buildActive14c = 2;                                 // 004361d4
    const uint8_t *pEntry = this_->queue530 + (size_t)nSlot * 0x58u;
    this_->field154 = *(const int32_t *)(pEntry + 0x0c);       // 004361e4 hexX0c
    this_->field158 = *(const int32_t *)(pEntry + 0x10);       // 004361f1 hexY10
    *(int32_t *)&this_->byte15c = *(const int32_t *)(pEntry + 0x08); // 00436201 facing08
    this_->buildDef160 = *(CComponentDef *const *)(pEntry + 0x00);   // 0043620d compDef
}
RE_REPLACE_SIG(0x004361c0, CFortress_QueueUnitRebuildFromBlueprint, "fortress.cpp", "8b442404c7");

// 0x00436220: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nDir,
// CComponentDef *pDef), RET 0xC (size 64; asm THIS session; the explore.cpp:1244
// RE_FUNC twin has the same shape). Queues a NEW unit build at pHex facing nDir
// with def pDef: buildActive14c = 2 (00436224), field154/field158 = hex pair
// (00436230/0043623d), dword@+0x15c (byte15c slot) = nDir (00436247),
// buildDef160 = pDef (0043624d), dword@+0x168 (byte168 slot) = 0: NOT a rebuild
// (00436253).
void __attribute__((thiscall)) CFortress_QueueNewUnitBuild(CFortress *this_,
        const int32_t *pHex, int32_t nDir, CComponentDef *pDef)
{
    this_->buildActive14c = 2;                                 // 00436224
    this_->field154 = pHex[0];                                 // 00436230
    this_->field158 = pHex[1];                                 // 0043623d
    *(int32_t *)&this_->byte15c = nDir;                        // 00436247
    this_->buildDef160 = pDef;                                 // 0043624d
    *(int32_t *)&this_->byte168 = 0;                           // 00436253
}
RE_REPLACE_SIG(0x00436220, CFortress_QueueNewUnitBuild, "fortress.cpp", "8b442404c7");

// 0x00436260: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nDir,
// const CComponentDef *pDef, int32_t nNoWaterOk), RET 0x10 (size 390; asm read in
// full THIS session). Returns 1 when a unit of def pDef can stand at pHex facing
// nDir, else 0.
// 1) affordability (0043626a-4362b4): FLD pDef cost10/14/18, FCOMP against the
//    stock floats f1d68 / floatstone(+0x1d70) / f1d6c, TEST AH,0x41 + JZ: proceed
//    when cost <= stock (C3 set = EQ-or-NaN, C0 set = LT-or-NaN); a cost strictly
//    ABOVE its stock diverts to CFortress_CanAffordResourceCost(this, cost10,
//    cost14, cost18) (push order 004362a8-aa: cost18, cost14, cost10; the FST at
//    0043626d spills cost10 into the arg3 stack slot for it) and return 0 when
//    that call returns 0 (TEST 004362b2). A NaN cost sets C0|C3 (AH&0x41 = 0x41),
//    so it NEVER diverts: the divert test is the strict ordered `cost > stock`,
//    mirrored by !x87_c0c3 (M144-4; a C `<=` chain would divert on NaN).
// 2) footprint walk (004362ba-4363cb): idx = MOVSX pDef->footprintIdx34, off =
//    MOVSX word[idx*2+0x576740], pFp = 0x548679 + off*2; *pFp == 0 = empty
//    footprint -> success. Per record: packed = pFp[-1] zero-extended (004362fb),
//    rotIdx = (((packed & 0xF) - 8 + (nDir << 4)) << 4) + ((packed >> 4) - 8)
//    (004362fb-00436311), dx = g_acFootprintRotX[rotIdx], dy =
//    g_acFootprintRotY[rotIdx] (MOVSX 00436315/1c); odd base row AND odd dy bump
//    dx by 1 (00436323-2a); hex = base + (dx,dy); bounds 0..31 on BOTH axes via
//    JL/JGE (00436337-53) -> out of bounds fails.
// 3) the flag byte *pFp bit 0x40 (TEST 00436359):
//    SET  = non-land hex required (0043635e-76): fail if hexFlags bit 0x10000 set
//      OR bit 0x800000 set.
//    CLEAR = land hex required (0043637a-4363c1): bit 0x10000 set -> the
//      hexGrid(+0x2d88, same dword cell index) value must be 0 (0043638e-97);
//      bit CLEAR -> bit 0x800000 set fails (0043639b), nNoWaterOk != 0 fails
//      (004363a3), else FLD *boundaryRadius_c4 (pointer at +0xc4) then FLD dist,
//      FCOMPP (004363b1-c1): fail exactly when dist > radius (proceed on EQ/LT/NaN).
int __attribute__((thiscall)) CFortress_CanPlaceUnitFootprint(CFortress *this_,
        const int32_t *pHex, int32_t nDir, const CComponentDef *pDef, int32_t nNoWaterOk)
{
    if (!x87_c0c3((ld)pDef->cost10, (ld)this_->f1d68) ||       // 0043626a/71
        !x87_c0c3((ld)pDef->cost14, (ld)this_->floatstone) ||  // 0043627e/81
        !x87_c0c3((ld)pDef->cost18, (ld)this_->f1d6c)) {       // 0043628e/91
        if (CFortress_CanAffordResourceCost(this_, pDef->cost10, pDef->cost14,
                                            pDef->cost18) == 0) {
            return 0;                                          // 004362b2-4363dd
        }
    }
    int32_t nOff = g_FootprintOffsetTable[pDef->footprintIdx34]; // 004362ba-c2 double MOVSX
    const uint8_t *pFp = g_FootprintHexData + nOff * 2;         // 004362c6-2cd
    if (*pFp != 0) {
        int32_t baseX = pHex[0], baseY = pHex[1];               // 004362e7/ec
        int32_t nRowOdd = baseY & 1;                            // 004362f0 AND EBX,1
        int32_t nDirShift = nDir << 4;                          // 004362e4 SHL ESI,4
        do {
            uint8_t uPacked = pFp[-1];                          // 004362fb MOV AL (zero-ext)
            int32_t rotIdx = (((uPacked & 0x0F) - 8 + nDirShift) << 4)
                           + ((uPacked >> 4) - 8);              // 00436303-311
            int32_t dx = g_acFootprintRotX[rotIdx];             // 00436315 MOVSX byte
            int32_t dy = g_acFootprintRotY[rotIdx];             // 0043631c MOVSX byte
            if (nRowOdd != 0 && (dy & 1) != 0) ++dx;            // 00436323-2a
            int32_t hx = baseX + dx, hy = baseY + dy;           // 0043632f/335
            if (hx < 0 || hx >= 32 || hy < 0 || hy >= 32) return 0; // 00436337-53
            if ((*pFp & 0x40) != 0) {
                uint32_t uState = this_->hexFlags[hx][hy];      // 00436363
                if ((uState & 0x10000u) != 0 || (uState & 0x800000u) != 0)
                    return 0;                                  // 0043636a-76
            } else {
                uint32_t uState = this_->hexFlags[hx][hy];      // 0043637f
                if ((uState & 0x10000u) != 0) {
                    if (this_->hexGrid[hx][hy] != 0) return 0;  // 0043638e-97
                } else {
                    if ((uState & 0x800000u) != 0) return 0;    // 0043639b-a1
                    if (nNoWaterOk != 0) return 0;              // 004363a3-a9
                    if (g_afHexCenterDistGrid_5bc4f0[hx][hy] > *this_->boundaryRadius_c4)
                        return 0;                              // 004363b1-c1 FCOMPP
                }
            }
            pFp += 2;                                           // 004363c3-cb
        } while (*pFp != 0);
    }
    return 1;                                    // 004363d1 MOV EAX,1
}
RE_REPLACE_SIG(0x00436260, CFortress_CanPlaceUnitFootprint, "fortress.cpp", "5355568b74");

// 0x004363f0: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nDir,
// const CComponentDef *pDef), RET 0xC (size 312; asm read in full THIS session).
// Busy gate: dword@+0x13c (byte13c slot) != 0 OR field148 != 0 -> return 8
// (004363f8-43640f, FULL dword reads, same shape as CFortress_ValidateHexAction).
// result var = 6 (00436419), becomes 8 as soon as a missing or damaged land hex is
// seen. The footprint walk is identical to CFortress_CanPlaceUnitFootprint
// (rotIdx 0043644e-66, rot tables 00436468/6f, odd-row bump 00436476-83) but has
// NO bounds check, and only records whose flag byte bit 0x40 is CLEAR are handled
// (TEST CL,0x40 JNZ -> next record, 0043648e-95):
// - hexFlags(+0x5784) bit 0x10000 CLEAR, hex missing (0043649d-a9): result = 8
//   (004364b2, set BEFORE the terrain test); CALL CFortress_QueueHexBuildAction
//   (this, &hexCoord, 2) only when the hexFlags4784(+0x4784) cell is != 0
//   (MOV 004364ab, TEST 004364ba JZ skip).
// - bit 0x10000 SET (004364c7-4364f5): nHp = uState & 0xFFFF, x87 FILD + FDIV
//   dword[0x00589950] (g_fHexMaxHPNormal_589950) + FCOMP[0x0053bd80] (g_fOne),
//   TEST AH,0x1 (C0 = LT-or-NaN), JZ skips the queue: the branch (result = 8 at
//   004364ed + QueueHexBuildAction(this, &hexCoord, 2)) is taken when ratio < 1.0
//   OR unordered - a NaN ratio (0/0 when g_fHexMaxHPNormal_589950 == 0.0f, or a
//   NaN max) queues; a C `<` would not (M144-4, x87_c0).
// The pair passed is the frame local (E-0x8/E-0x4) holding (hx, hy)
// (0043648a/436491 stores, LEA at 004364be/004364e7). Loop advance 004364fd-436505.
int __attribute__((thiscall)) CFortress_BuildMissingHexesForUnitFootprint(
        CFortress *this_, const int32_t *pHex, int32_t nDir, const CComponentDef *pDef)
{
    if (*(int32_t *)&this_->byte13c != 0 || this_->field148 != 0)
        return 8;                                              // 00436519 MOV EAX,8
    int32_t result = 6;                                        // 00436419
    int32_t nOff = g_FootprintOffsetTable[pDef->footprintIdx34]; // 00436421-25
    const uint8_t *pFp = g_FootprintHexData + nOff * 2;         // 0043642d-3b
    if (*pFp != 0) {
        int32_t nDirShift = nDir << 4;                          // 0043644b
        do {
            uint8_t uPacked = pFp[-1];                          // 00436450
            int32_t rotIdx = (((uPacked & 0x0F) - 8 + nDirShift) << 4)
                           + ((uPacked >> 4) - 8);              // 00436455-66
            int32_t dx = g_acFootprintRotX[rotIdx];             // 00436468
            int32_t dy = g_acFootprintRotY[rotIdx];             // 0043646f
            int32_t baseY = pHex[1];                            // 00436476
            if ((baseY & 1) != 0 && (dy & 1) != 0) ++dx;        // 00436479-83
            int32_t hexCoord[2];
            hexCoord[0] = pHex[0] + dx;                         // 00436484 (E-0x8)
            hexCoord[1] = baseY + dy;                           // 00436486 (E-0x4)
            if ((*pFp & 0x40) == 0) {
                uint32_t uState = this_->hexFlags[hexCoord[0]][hexCoord[1]]; // 0043649d
                if ((uState & 0x10000u) == 0) {
                    result = 8;                                 // 004364b2
                    if (this_->hexFlags4784[hexCoord[0]][hexCoord[1]] != 0)
                        CFortress_QueueHexBuildAction(this_, hexCoord, 2);
                } else {
                    int32_t nHp = (int32_t)(uState & 0xFFFFu);  // 004364c7
                    long double fRatio = (long double)nHp /
                                         (long double)g_fHexMaxHPNormal_589950; // 004364d0-d4
                    if (x87_c0(fRatio, (long double)g_fOne_53bd80)) { // 004364da-e5 FCOMP
                        result = 8;                             // 004364ed
                        CFortress_QueueHexBuildAction(this_, hexCoord, 2);
                    }
                }
            }
            pFp += 2;                                           // 004364fd-436505
        } while (*pFp != 0);
    }
    return result;                                   // 0043650b
}
RE_REPLACE_SIG(0x004363f0, CFortress_BuildMissingHexesForUnitFootprint, "fortress.cpp", "83ec0c538b");

// 0x00434410: __thiscall(CFortress *this_, int32_t param_1, int32_t param_2,
// int32_t param_3, uint32_t param_4, int32_t *param_5), RET 0x14. P096b.
// ASM-CHECKED IN FULL THIS session (decomp/strat_all.asm lines 68435-68642):
// clears hexFlags bit 0x20000 over the whole grid (AND 0xfffdffff, REP-free
// nested loop 0x0043442c-444a), then per hex direction (switch table 0x0043463c,
// same parity-on-param_4 shape as CFortress_FindNextBridgeHexToBuild and
// CFortress_FloodFillHexGrid): neighbour (param_3+dx, param_4+dz) in bounds and
// g_afHexCenterDistGrid_5bc4f0 <= *boundaryRadius_c4 ORDERED (0x004344e6 FLD
// [radius], 0x004344e8 FCOMP [dist], FNSTSW, 0x004344f1 TEST AH,0x1 (C0 = LT-or-
// NaN of RADIUS vs dist), 0x004344f4 JNZ -> next direction; a NaN operand sets C0
// and skips, M144-4 x87_c0), neighbour
// hexFlags bit 0x10000 CLEAR, neighbour != (param_1, param_2), neighbour bit
// 0x20000 CLEAR (tested on the value read at 0x004344fa, BEFORE the second
// grid clear 0x0043452b). Then: clear 0x20000 again, trial-mark (param_3,
// param_4) AND (param_1, param_2) with 0x10000 (0x0043454d-0x00434594),
// CALL CFortress_FloodFillHexGrid(pair(nx,nz), mode 1) at 0x00434596, un-mark
// both, and if hexFlags[0][0] lost bit 0x20000 the fill could not reach the
// grid corner -> (param_3, param_4) seals an interior hole. The hole scan
// (0x004345c2-0x00434606) walks COL outer (EDI, +4), ROW inner (ESI, +0x80):
// first cell still carrying 0x20000 -> writes param_5 = {row, col} (0x004345db-
// 0x004345de) and CFortress_ValidateHexAction(param_5, 1, 0, 1, 0, 1) (coord =
// the out buffer itself); Validate==6 -> return 6. Every other case -> next
// candidate/dir; exhausted -> return 8.
int __attribute__((thiscall)) CFortress_FindEnclosedHoleHexToBuild(CFortress *this_, int32_t param_1,
                                                                   int32_t param_2, int32_t param_3,
                                                                   uint32_t param_4, int32_t *param_5)
{
    // clear bit 0x20000 over the whole grid (0x00434418-444a)
    for (int32_t row = 0; row < 32; ++row) {
        for (int32_t col = 0; col < 32; ++col) {
            this_->hexFlags[row][col] &= ~0x20000u;
        }
    }

    for (int32_t nDir = 0; nDir < 6; ++nDir) {
        int32_t dx = 0, dz = 0;
        switch (nDir) {                                       // switch table 0x0043463c
        case 0: dx = -1; break;
        case 1: dz = -1; if ((param_4 & 1u) == 0) dx = -1; break;
        case 2: dz = -1; if ((param_4 & 1u) != 0) dx = 1; break;
        case 3: dx = 1; break;
        case 4: dz = 1;  if ((param_4 & 1u) == 0) dx = -1; break;
        case 5: dz = 1;  if ((param_4 & 1u) != 0) dx = 1; break;
        }
        int32_t nx = param_3 + dx;                            // 0x004344a2-0x004344ac
        int32_t nz = (int32_t)param_4 + dz;
        if (nx < 0 || nx >= 32 || nz < 0 || nz >= 32) {       // 0x004344b2-0x004344d7
            continue;
        }
        if (x87_c0((ld)*this_->boundaryRadius_c4,
                   (ld)g_afHexCenterDistGrid_5bc4f0[nx][nz])) {  // 0x004344e0-0x004344f4
            continue;                                            // radius < dist or NaN
        }
        uint32_t uState = this_->hexFlags[nx][nz];            // 0x004344fa
        if ((uState & 0x10000u) != 0) {                       // 0x00434501
            continue;
        }
        if (nx == param_1 && nz == param_2) {                 // 0x0043450d-0x00434519
            continue;
        }
        if ((uState & 0x20000u) != 0) {                       // 0x0043451f (pre-clear value)
            continue;
        }

        // clear 0x20000 again (0x0043452b-54b, byte-AND 0xfd at dword+2)
        for (int32_t row = 0; row < 32; ++row) {
            for (int32_t col = 0; col < 32; ++col) {
                this_->hexFlags[row][col] &= ~0x20000u;
            }
        }
        this_->hexFlags[param_3][param_4] |= 0x10000u;        // 0x00434561-7a
        this_->hexFlags[param_1][param_2] |= 0x10000u;        // 0x0043457f-0x00434594

        int32_t pairStart[2] = { nx, nz };
        CFortress_FloodFillHexGrid(this_, pairStart, 1);      // CALL 0x00434596 (REBUILT above)

        this_->hexFlags[param_3][param_4] &= ~0x10000u;       // 0x0043459b-0x004345b0
        this_->hexFlags[param_1][param_2] &= ~0x10000u;

        if ((this_->hexFlags[0][0] & 0x20000u) != 0) {        // 0x004345b2: corner reached -> no hole
            continue;
        }
        // hole scan: COL outer, ROW inner (0x004345c2-0x00434606)
        for (int32_t col = 0; col < 32; ++col) {
            for (int32_t row = 0; row < 32; ++row) {
                if ((this_->hexFlags[row][col] & 0x20000u) != 0) {
                    param_5[0] = row;                         // 0x004345db-0x004345de
                    param_5[1] = col;
                    if (CFortress_ValidateHexAction(this_, param_5, 1, 0, 1, 0, 1) == 6) {
                        return 6;                             // 0x004345e6-0x0043462d
                    }
                }
            }
        }
    }
    return 8;                                                 // 0x0043461e
}
RE_REPLACE_SIG(0x00434410, CFortress_FindEnclosedHoleHexToBuild, "fortress.cpp", "83ec14538b");

// 0x00433fc0: __thiscall(CFortress *this_, int32_t param_1, uint32_t param_2,
// int32_t *param_3), RET 0xC. P096a. ASM-CHECKED IN FULL THIS session
// (strat_all.asm lines 68054-68375, jump table 0x0043435c incl. 0x00434410's
// head): per direction (same parity-on-param_2 switch shape) neighbour
// (param_1+dx, param_2+dz); bounds (nx then nz), g_afHexCenterDistGrid_5bc4f0
// <= *boundaryRadius_c4 (FCOMP C0 form, 0x0043404d-0x00434067), hexFlags bit
// 0x10000 CLEAR (0x00434067-75), then CFortress_ValidateHexAction(coord, 1, 0,
// 1, 0, 1) == 6 (0x0043408c-0x00434094): mark (param_1, param_2) 0x10000
// (0x0043409a-af), probe all SIX neighbours of (nx,nz) through
// CFortress_StepHexInDirection dirs 0..5 + bounds + bit 0x10000 (0x004340b2-
// 0x004342c1, byte-shift/OR fold), clear the (param_1, param_2) mark,
// topology = g_auHexTopologyTable_546358[mask]: (topo & 0x80)==0 OR (topo &
// 0x100)!=0 -> write param_3 = {nx, nz} (LAB_00434332) and return 6.
// Otherwise / Validate != 6: CFortress_FindEnclosedHoleHexToBuild(param_1,
// param_2, nx, nz, param_3) at LAB_004342ef; return it on 6 or 2 (0x00434307-
// 0x0043430f), else next direction. Exhausted -> 2 (0x00434323).
// NOTE the param order into FindEnclosedHole: (param_1, param_2, nx, nz) -
// the (param_1, param_2) exclusion hex is FIRST, the candidate SECOND.
int __attribute__((thiscall)) CFortress_FindNextBridgeHexToBuild(CFortress *this_, int32_t param_1,
                                                                 uint32_t param_2, int32_t *param_3)
{
    for (int32_t nDir = 0; nDir < 6; ++nDir) {
        int32_t dx = 0, dz = 0;
        switch (nDir) {                                       // switch table 0x0043435c
        case 0: dx = -1; break;
        case 1: dz = -1; if ((param_2 & 1u) == 0) dx = -1; break;
        case 2: dz = -1; if ((param_2 & 1u) != 0) dx = 1; break;
        case 3: dx = 1; break;
        case 4: dz = 1;  if ((param_2 & 1u) == 0) dx = -1; break;
        case 5: dz = 1;  if ((param_2 & 1u) != 0) dx = 1; break;
        }
        int32_t nx = param_1 + dx;                            // EBP = param_1, EAX = dx part
        int32_t nz = (int32_t)param_2 + dz;                   // EBX = param_2, ECX = dz part
        if (nx < 0 || nx >= 32 || nz < 0 || nz >= 32) {       // 0x00434022-0x00434047
            continue;
        }
        // M143o (review 1126 CHECK row): 00434053 FLD *boundaryRadius_c4, 00434055
        // FCOMP dword [ECX*4+0x5bc4f0] (ST0 = radius), 0043405e TEST AH,0x1 = C0
        // (radius < dist OR UNORDERED) + 00434061 JNZ -> the next direction. The old
        // ordered `dist > radius` was false on NaN and let a NaN radius proceed.
        if (x87_c0((long double)*this_->boundaryRadius_c4,        // 0x0043404d-67 (C0)
                   (long double)g_afHexCenterDistGrid_5bc4f0[nx][nz])) {
            continue;
        }
        if ((this_->hexFlags[nx][nz] & 0x10000u) != 0) {      // 0x00434067-75
            continue;
        }

        int32_t coord[2] = { nx, nz };                        // LEA ECX,[ESP+0x24] = the nx/nz pair
        if (CFortress_ValidateHexAction(this_, coord, 1, 0, 1, 0, 1) == 6) {  // 0x0043408c
            this_->hexFlags[param_1][param_2] |= 0x10000u;    // 0x0043409a-af origin trial mark

            int32_t mask = 0;
            for (int32_t d = 0; d < 6; ++d) {                 // 0x004340b2-0x004342c1 six samples
                int32_t c[2] = { nx, nz };
                CFortress_StepHexInDirection(this_, (uint32_t)d, c);
                int32_t bit = (c[0] >= 0 && c[0] < 32 && c[1] >= 0 && c[1] < 32 &&
                               (this_->hexFlags[c[0]][c[1]] & 0x10000u) != 0) ? 1 : 0;
                mask = (mask | (bit << d)) & 0xFF;            // SHL AL / MOVSX / OR fold
            }
            this_->hexFlags[param_1][param_2] &= ~0x10000u;   // 0x004342c1-0x004342d2 origin un-mark

            uint16_t uTopo = g_auHexTopologyTable_546358[(uint32_t)mask]; // 0x004342d5
            if ((uTopo & 0x80u) == 0 || (uTopo & 0x100u) != 0) {
                param_3[0] = nx;                              // LAB_00434332
                param_3[1] = nz;
                return 6;
            }
        }

        int32_t nHole = CFortress_FindEnclosedHoleHexToBuild(this_, param_1, (int32_t)param_2,
                                                             nx, (uint32_t)nz, param_3); // LAB_004342ef
        if (nHole == 6 || nHole == 2) {                       // 0x00434307-0x0043430f
            return nHole;
        }
    }
    return 2;                                                 // 0x00434323
}
RE_REPLACE_SIG(0x00433fc0, CFortress_FindNextBridgeHexToBuild, "fortress.cpp", "83ec3c538b");

// ---- influence-node list (P096e batch; structs live here, not in component.h:
// only this family's bodies pin the +0/+4 fields; component.h keeps its
// void*/CDynArray* views of the same fort+0x1d80..0x2d87 window) ----
// SInfluenceEntry and SInfluenceListNode: ONE definition in src/game/shared_structs.h
// (H2 session 186 / HC3).

// View over the CFortress +0x1d80 window: influenceGridArray1d80 /
// ownsInfluenceElements1d84 / localizedShields1d88 (component.h) ARE the same
// storage this function walks as influence nodes: a non-NULL slot derefs to
// {pEntries CDynArray*, ...} matching the I93 view (list {entries@0, count@+4},
// entries {component@0, float@+4} stride 8, 0x0049c667-0x0049c698).
struct CFortressInfluenceGrid {
    CDynArray *pNodeArray;                  // +0x00 = fort +0x1d80 (0x00434f3a [ESI+0])
    uint32_t ownsInfluenceElements;         // +0x04 = fort +0x1d84 (never read here)
    SInfluenceListNode *apHexNodes[32][32]; // +0x08 = fort +0x1d88 (0x00434e9c [ESI+EAX*4+8])
};
static_assert(sizeof(CFortressInfluenceGrid) == 0x1008, "influence grid size");
static_assert(offsetof(CFortressInfluenceGrid, apHexNodes) == 0x08, "influence grid nodes");
static_assert(offsetof(CFortress, influenceGridArray1d80) == 0x1d80, "fort influence window");

#define CDynArray_InsertAt \
    RE_FUNC(int (__attribute__((fastcall)) *)(CDynArray *, const void *, int), 0x00409c40)  // canonical (net_transport.cpp:43); RET 4

// 0x00434e80: __thiscall(CFortressInfluenceGrid *this_, CFortressComponent *param_1,
// float param_2, int32_t param_3, int32_t param_4), RET 0x10. P096e.
// NOT TESTABLE (CRT heap: operator new 0x00523420 / CDynArray_Create 0x0040f900 /
// realloc 0x005231c0 / free 0x00523220 / InsertAt 0x00409c40). ASM-CHECKED IN
// FULL THIS session (strat_all.asm lines 69304-69712 incl. the inlined getter at
// 0x00435213). Semantics: add {param_1, param_2} to the influence list of hex
// (param_3, param_4): share-on-write - if the cell's node is shared
// (nRefCount>... after DEC, != 0), copy its entries array (Create(8,oldCount,8,0)
// + count*8-byte block copy + nCount copy, 0x00434eb0-0x00434f2d) and leave the
// old node alone; if the DEC hit 0, the old node is unlinked from pNodeArray
// (GetElementPtr scan 0x00434f49-0x00434f5f, then free pData/pEntries/node and
// CDynArray_RemoveAt(pNodeArray, idx) 0x00434f5f-0x00434f93). Entries are kept
// DESCENDING by fValue: insert at the first index where NOT (param_2 < entry)
// with x87 flags semantics - NaN param_2 keeps walking (C0=1 loop form
// 0x00435005-0x00435018), NOT the IEEE !(x<y) form the prep used. Then dedup:
// scan pNodeArray for a node whose entry set equals ours (same count; for each
// of our entries SOME candidate entry with equal pUnit and fValue COMPARE equal
// OR unordered - FCOMP C3 at 0x004350d1, again not the prep's ==). Match ->
// cell = that node, refcount++, free our fresh node chain (0x00435107-0x00435156);
// no match -> cell = our node and append the pointer to pNodeArray (realloc-grow
// (cap+growBy)*elemSize with bZeroInit tail-zero, never-shifting pos=nCount,
// MOVSD elem copy, nCount++, 0x00435159-0x00435206). OOM: operator new(NULL) is
// followed by MOV ECX,[ECX] at 0x00434fe1 - the ORIGINAL faults there (after the
// old node was already freed/unlinked when the DEC hit 0); this body reproduces
// that by dereferencing pNewNode unguarded (natural NULL fault at address 0,
// not a fabricated write).
void __attribute__((thiscall)) CFortressInfluenceGrid_AddUnitInfluenceToHex(
        CFortressInfluenceGrid *this_, CFortressComponent *param_1, float param_2,
        int32_t param_3, int32_t param_4)
{
    SInfluenceListNode **ppCell = &this_->apHexNodes[param_3][param_4];   // 0x00434e93-0x00434ea6
    SInfluenceListNode *pNewNode = NULL;
    SInfluenceListNode *pOldNode = *ppCell;

    if (pOldNode != NULL) {
        pOldNode->nRefCount -= 1;                            // 0x00434eb0-0x00434eb6
        pNewNode = (SInfluenceListNode *)Mem_Alloc(sizeof(SInfluenceListNode)); // 0x00434eb3 CALL 0x00523420
        if (pNewNode != NULL) {                              // 0x00434ec5 NULL -> skip copy (OOM path)
            int32_t nOldCount = (pOldNode->pEntries != NULL) ? pOldNode->pEntries->nCount : 0;
            pNewNode->pEntries = CDynArray_Create(8, nOldCount, 8, 0);   // 0x00434ed4-0x00434ee3
            void *pSrc = (pOldNode->pEntries != NULL) ? pOldNode->pEntries->pData : NULL; // 0x00434ef0
            void *pDst = (pNewNode->pEntries != NULL) ? pNewNode->pEntries->pData : NULL; // 0x00434efa
            CRT_memmove(pDst, pSrc, (size_t)nOldCount * 8u); // 0x00434efc-0x00434f13 REP MOVSD/MOVSB
            pNewNode->pEntries->nCount = pOldNode->pEntries->nCount;     // 0x00434f15-0x00434f23
            pNewNode->nRefCount = 1;                         // 0x00434f26
        }
        if (pOldNode->nRefCount == 0) {                      // 0x00434f35 JNZ -> 0x00434f95 keep old
            int32_t nNodeCount = (this_->pNodeArray != NULL) ? this_->pNodeArray->nCount : 0;
            int32_t idx = 0;                                 // 0x00434f45 JLE skip
            for (; idx < nNodeCount; ++idx) {                // 0x00434f49-0x00434f5d
                SInfluenceListNode **ppElem =
                    (SInfluenceListNode **)CDynArray_GetElementPtr(this_->pNodeArray, idx);
                if (ppElem != NULL && pOldNode == *ppElem) {
                    break;                                   // 0x00434f56 CMP EBX,[EAX] / JZ
                }
            }
            CDynArray *pOldArr = pOldNode->pEntries;         // 0x00434f5f-0x00434f7d free chain
            if (pOldArr != NULL) {
                if (pOldArr->pData != NULL) {
                    Mem_Free(pOldArr->pData);
                }
                Mem_Free(pOldArr);
            }
            Mem_Free(pOldNode);                              // 0x00434f7d-0x00434f83
            CDynArray_RemoveAt(this_->pNodeArray, idx);      // 0x00434f8c-0x00434f8e
        }
    } else {
        pNewNode = (SInfluenceListNode *)Mem_Alloc(sizeof(SInfluenceListNode)); // 0x00434f9b-0x00434fa2
        if (pNewNode != NULL) {
            pNewNode->pEntries = CDynArray_Create(8, 8, 8, 0);           // 0x00434fb0-0x00434fba
            pNewNode->nRefCount = 1;                                    // 0x00434fbc
        }
    }

    // (0x00434fe1 MOV ECX,[ECX]) faults here when pNewNode == NULL (OOM) - the
    // original dies the same way; do NOT guard.
    SInfluenceEntry newEntry;
    newEntry.pUnit = param_1;
    newEntry.fValue = param_2;

    CDynArray *pEntries = pNewNode->pEntries;
    int32_t entryCount = (pEntries != NULL) ? pEntries->nCount : 0;
    SInfluenceEntry *pData = (pEntries != NULL) ? (SInfluenceEntry *)pEntries->pData : NULL;

    int32_t insertIdx = 0;                                   // 0x00434ffc-0x00435018 insert walk
    for (; insertIdx < entryCount; ++insertIdx) {
        if (param_2 >= pData[insertIdx].fValue) {            // loop body runs while C0=1 (value<entry
            break;                                           //   OR NaN): ordered-GE break, NOT !(x<y)
        }
    }
    CDynArray_InsertAt(pEntries, &newEntry, insertIdx);      // 0x0043501a-0x0043501f

    pEntries = pNewNode->pEntries;                           // re-read AFTER InsertAt (may realloc)
    entryCount = (pEntries != NULL) ? pEntries->nCount : 0;  // 0x00435024-0x00435033
    pData = (pEntries != NULL) ? (SInfluenceEntry *)pEntries->pData : NULL; // 0x00435035-0x00435041

    CDynArray *pNodeArr = this_->pNodeArray;                 // 0x00435045-0x0043505c
    int32_t nNodeCount = (pNodeArr != NULL) ? pNodeArr->nCount : 0;
    int32_t nodeIdx = 0;
    SInfluenceListNode *pMatchNode = NULL;
    for (; nodeIdx < nNodeCount; ++nodeIdx) {                // 0x0043506e-0x00435101 candidate walk
        SInfluenceListNode **ppSlot =
            (SInfluenceListNode **)CDynArray_GetElementPtr(pNodeArr, nodeIdx); // inlined getter 0x0043506e-0x0043508c
        if (ppSlot == NULL) {
            continue;                                        // only when the getter says out-of-range
        }
        SInfluenceListNode *pCand = *ppSlot;
        CDynArray *pCandArr = pCand->pEntries;               // 0x00435094-0x004350ad
        int32_t candCount = (pCandArr != NULL) ? pCandArr->nCount : 0;
        SInfluenceEntry *pCandData = (pCandArr != NULL) ? (SInfluenceEntry *)pCandArr->pData : NULL;
        if (candCount != entryCount) {                       // 0x004350b1 CMP EAX,EBX / JNZ
            continue;
        }
        int32_t i = 0;                                       // EBP outer, ESI our entry (0x004350b5-0x004350e8)
        for (; i < entryCount; ++i) {
            int32_t j = 0;                                   // EDX inner, ECX candidate entry (0x004350c5-0x004350dc)
            for (; j < entryCount; ++j) {
                if (pData[i].pUnit == pCandData[j].pUnit) {  // 0x004350c5
                    float a = pData[i].fValue;               // FLD 0x004350c9 / FCOMP 0x004350cc
                    float b = pCandData[j].fValue;
                    if (!(a < b) && !(b < a)) {              // C3 (AH&0x40) = equal OR unordered
                        break;
                    }
                }
            }
            if (j == entryCount) {
                break;                                       // 0x004350de-0x004350e0 candidate differs
            }
        }
        if (i == entryCount) {                               // 0x004350f6/0x004350f8 -> LAB_00435107
            pMatchNode = pCand;                              // EBP reloaded from [ESP+0x38] = slot value
            break;
        }
    }

    if (nodeIdx < nNodeCount) {                              // MATCH: reuse the existing node
        *ppCell = pMatchNode;                                // 0x0043510f-0x00435117
        pMatchNode->nRefCount += 1;                          // 0x00435119-0x0043511f
        if (pNewNode != NULL) {                              // 0x00435122 JZ -> RET
            CDynArray *pNewArr = pNewNode->pEntries;         // 0x00435128-0x0043514f free our node
            if (pNewArr != NULL) {
                if (pNewArr->pData != NULL) {
                    Mem_Free(pNewArr->pData);
                }
                Mem_Free(pNewArr);
            }
            Mem_Free(pNewNode);
        }
        return;                                              // 0x0043514f-0x00435156 RET 0x10
    }

    *ppCell = pNewNode;                                      // NO MATCH: LAB_00435159, cell = our node
    if (pNodeArr == NULL) {                                  // 0x0043516d JZ -> RET (no list push)
        return;
    }
    int32_t pos = pNodeArr->nCount;                          // 0x00435175 EBP
    int32_t cap = pNodeArr->nCapacity;
    if (pos == cap) {                                        // 0x0043517b JNZ -> skip grow
        int32_t nNewBytes = (pNodeArr->nGrowBy + cap) * pNodeArr->nElemSize; // 0x0043517f-0x00435189
        int32_t nOldBytes = cap * pNodeArr->nElemSize;       // 0x0043518c IMUL EDI,ECX
        void *pNewBuf = CRT_realloc(pNodeArr->pData, (size_t)nNewBytes);     // 0x0043518f-93
        if (pNewBuf == NULL) {                               // 0x0043519f JZ -> RET 0x10
            return;
        }
        pNodeArr->pData = pNewBuf;                           // 0x004351a9
        pNodeArr->nCapacity += pNodeArr->nGrowBy;            // 0x004351ab
        if (pNodeArr->bZeroInit != 0) {                      // 0x004351ae-0x004351c9 zero grown tail
            memset((uint8_t *)pNewBuf + nOldBytes, 0, (size_t)(nNewBytes - nOldBytes));
        }
    }
    int32_t nElemSize = pNodeArr->nElemSize;                 // 0x004351cb-0x004351dc
    uint8_t *pDstSlot = (uint8_t *)pNodeArr->pData + (size_t)pos * (size_t)nElemSize;
    int32_t nShift = pNodeArr->nCount - pos;                 // always 0 (pos == nCount) - kept verbatim
    if (nShift > 0) {                                        // 0x004351d7-0x004351ee
        CRT_memmove(pDstSlot + nElemSize, pDstSlot, (size_t)nShift * (size_t)nElemSize);
    }
    CRT_memmove(pDstSlot, &pNewNode, (size_t)nElemSize);     // 0x004351f1-0x00435204 REP MOVSD/MOVSB
    pNodeArr->nCount += 1;                                   // 0x00435206 INC [EBX+4]
}
RE_REPLACE_SIG(0x00434e80, CFortressInfluenceGrid_AddUnitInfluenceToHex, "fortress.cpp", "83ec188b44");

// ---- I110 chunk 2 (P096f/P096g): node entry lookup + neighbour-mask topology ----

// 0x00435620: __thiscall(SInfluenceListNode *this_, CFortressComponent *pUnit),
// RET 4 (P096f). Linear scan of the node's pEntries array for the entry with
// entry.pUnit == pUnit; returns its index, or -1 when absent (NULL pEntries
// counts as empty). SELF-TESTED this session (st_fortress.cpp).
int __attribute__((thiscall)) SInfluenceListNode_FindUnitIndex(SInfluenceListNode *this_,
                                                               CFortressComponent *pUnit)
{
    CDynArray *pEntries = this_->pEntries;                    // 0x00435620 MOV EAX,[ECX]
    int32_t nCount = (pEntries != NULL) ? pEntries->nCount : 0;
    SInfluenceEntry *pData = (pEntries != NULL) ? (SInfluenceEntry *)pEntries->pData : NULL;

    int32_t idx = 0;                                          // 0x00435638-0x0043564c
    for (; idx < nCount; ++idx) {
        if (pData[idx].pUnit == pUnit) {
            break;
        }
    }
    if (idx == nCount) {                                      // 0x0043564e-0x00435655
        idx = -1;
    }
    return idx;
}
RE_REPLACE_SIG(0x00435620, SInfluenceListNode_FindUnitIndex, "fortress.cpp", "8b015685c0");

// 0x00435910: __thiscall(CFortress *this_, const int32_t *pHex, uint32_t nDir),
// RET 8 (P096g). Step pHex one step to neighbour direction nDir (0..5; >=6
// leaves the coordinate unchanged) and return 1 iff the target cell is in
// bounds and hexFlags(+0x5784) bit 0x10000 (hex exists) is set. SELF-TESTED
// this session.
int __attribute__((thiscall)) CFortress_IsNeighborHexOccupied(CFortress *this_,
                                                              const int32_t *pHex,
                                                              uint32_t nDir)
{
    int32_t hx = pHex[0];
    int32_t hz = pHex[1];
    int32_t dx = 0;
    int32_t dy = 0;
    switch (nDir) {                                           // 00435920..00435963
    case 0: dx = -1; break;
    case 1: dy = -1; if ((hz & 1) == 0) { dx = -1; } break;
    case 2: dy = -1; if ((hz & 1) != 0) { dx =  1; } break;
    case 3: dx =  1; break;
    case 4: dy =  1; if ((hz & 1) != 0) { dx =  1; } break;
    case 5: dy =  1; if ((hz & 1) == 0) { dx = -1; } break;
    default: break;
    }
    int32_t nx = hx + dx;
    int32_t ny = hz + dy;
    if (nx >= 0 && nx < 32 && ny >= 0 && ny < 32 &&           // 00435963..0043599b
        (this_->hexFlags[nx][ny] & 0x10000u) != 0) {
        return 1;
    }
    return 0;
}
RE_REPLACE_SIG(0x00435910, CFortress_IsNeighborHexOccupied, "fortress.cpp", "8b44240453");

// 0x00435660: __thiscall(CFortress *this_, const int32_t *pHex), RET 4 (P096g).
// Recompute the 6-bit neighbour-occupancy bitmask in hexFlags4784(+0x4784) for
// pHex and its six neighbours. The centre probes dirs 0..3 and 5 through
// StepHexInDirection + IsHexOccupied but INLINES the bit-0x10000 test for dir 4
// (0043572c..00435777); every neighbour is stepped with the inline direction
// switch and probed for dir 0 via Step+IsHexOccupied and dirs 1..5 via
// IsNeighborHexOccupied; stores are guarded by the 0..31 bounds test
// (004357b6..004358df). SELF-TESTED this session.
void __attribute__((thiscall)) CFortress_UpdateHexAndNeighborsTopology(CFortress *this_,
                                                                       const int32_t *pHex)
{
    // 0043566c..00435694: dir 0
    int32_t c0[2] = { pHex[0], pHex[1] };
    CFortress_StepHexInDirection(this_, 0, c0);
    uint32_t b0 = (uint32_t)CFortress_IsHexOccupied(this_, c0);

    // 00435695..004356c9: dir 1
    int32_t c1[2] = { pHex[0], pHex[1] };
    CFortress_StepHexInDirection(this_, 1, c1);
    int8_t b1 = (int8_t)CFortress_IsHexOccupied(this_, c1);

    // 004356ca..004356fb: dir 2
    int32_t c2[2] = { pHex[0], pHex[1] };
    CFortress_StepHexInDirection(this_, 2, c2);
    int8_t b2 = (int8_t)CFortress_IsHexOccupied(this_, c2);

    // 004356fc..0043572b: dir 3
    int32_t c3[2] = { pHex[0], pHex[1] };
    CFortress_StepHexInDirection(this_, 3, c3);
    int8_t b3 = (int8_t)CFortress_IsHexOccupied(this_, c3);

    // 0043572c..00435777: dir 4, bit-0x10000 test inlined (no IsHexOccupied call)
    int32_t c4[2] = { pHex[0], pHex[1] };
    CFortress_StepHexInDirection(this_, 4, c4);
    uint8_t b4 = (c4[0] >= 0 && c4[0] < 32 && c4[1] >= 0 && c4[1] < 32 &&
                  (this_->hexFlags[c4[0]][c4[1]] & 0x10000u) != 0) ? 1 : 0;

    // 00435777..004357af: dir 5
    int32_t c5[2] = { pHex[0], pHex[1] };
    CFortress_StepHexInDirection(this_, 5, c5);
    uint8_t b5 = (uint8_t)CFortress_IsHexOccupied(this_, c5);

    // 004357af..004357b8: combine and store at the centre cell
    uint32_t centerMask = b0 |
                          (int32_t)(int8_t)(b1 << 1) |
                          (int32_t)(int8_t)(b2 << 2) |
                          (int32_t)(int8_t)(b3 << 3) |
                          (int32_t)(int8_t)(((b5 << 1) | b4) << 4);
    this_->hexFlags4784[pHex[0]][pHex[1]] = (int32_t)centerMask;

    // 004357b6..004358df: same mask for all six neighbours (EBX = 0..5)
    for (uint32_t dir = 0; (int32_t)dir < 6; ++dir) {
        int32_t hx = pHex[0];
        int32_t hz = pHex[1];
        int32_t dx = 0;
        int32_t dy = 0;
        switch (dir) {
        case 0: dx = -1; break;
        case 1: dy = -1; if ((hz & 1) == 0) { dx = -1; } break;
        case 2: dy = -1; if ((hz & 1) != 0) { dx =  1; } break;
        case 3: dx =  1; break;
        case 4: dy =  1; if ((hz & 1) != 0) { dx =  1; } break;
        case 5: dy =  1; if ((hz & 1) == 0) { dx = -1; } break;
        default: break;
        }
        int32_t nx = hx + dx;
        int32_t ny = hz + dy;
        int32_t nCoord[2] = { nx, ny };
        if (nx >= 0 && nx < 32 && ny >= 0 && ny < 32) {
            int32_t s0[2] = { nx, ny };
            CFortress_StepHexInDirection(this_, 0, s0);
            uint32_t nb0 = (uint32_t)CFortress_IsHexOccupied(this_, s0);
            int8_t nb1 = (int8_t)CFortress_IsNeighborHexOccupied(this_, nCoord, 1);
            int8_t nb2 = (int8_t)CFortress_IsNeighborHexOccupied(this_, nCoord, 2);
            int8_t nb3 = (int8_t)CFortress_IsNeighborHexOccupied(this_, nCoord, 3);
            int8_t nb4 = (int8_t)CFortress_IsNeighborHexOccupied(this_, nCoord, 4);
            int8_t nb5 = (int8_t)CFortress_IsNeighborHexOccupied(this_, nCoord, 5);

            this_->hexFlags4784[nx][ny] = (int32_t)(
                nb0 |
                (int32_t)(int8_t)(nb1 << 1) |
                (int32_t)(int8_t)(nb2 << 2) |
                (int32_t)(int8_t)(nb3 << 3) |
                (int32_t)(int8_t)(nb4 << 4) |
                (int32_t)(int8_t)(nb5 << 5));
        }
    }
}
RE_REPLACE_SIG(0x00435660, CFortress_UpdateHexAndNeighborsTopology, "fortress.cpp", "83ec305355");

// ---- I110 chunk 2 (P096h): neighbour-mask rebuild, max-height scan, floatstone score ----

// 0x004359c0: __thiscall(CFortress *this_), RET 0 (P096h). Recompute the 6-bit
// neighbour-occupancy bitmask in hexFlags4784(+0x4784) for ALL 32x32 hexes:
// per hex and dir 0..5 step via StepHexInDirection, then inline bounds test +
// hexFlags(+0x5784) bit 0x10000 (no IsHexOccupied call anywhere in this body).
// The original unrolls the six dirs; the loop form is what the differential
// verified. SELF-TESTED this session.
void __attribute__((thiscall)) CFortress_RebuildAllHexNeighborMasks(CFortress *this_)
{
    for (int32_t r = 0; r < 32; ++r) {
        for (int32_t c = 0; c < 32; ++c) {
            uint32_t mask = 0;
            for (uint32_t dir = 0; dir < 6; ++dir) {
                int32_t coord[2] = { r, c };
                CFortress_StepHexInDirection(this_, dir, coord);
                if (coord[0] >= 0 && coord[0] < 32 && coord[1] >= 0 && coord[1] < 32 &&
                    (this_->hexFlags[coord[0]][coord[1]] & 0x10000u) != 0) {
                    mask |= (1u << dir);
                }
            }
            this_->hexFlags4784[r][c] = (int32_t)mask;
        }
    }
}
RE_REPLACE_SIG(0x004359c0, CFortress_RebuildAllHexNeighborMasks, "fortress.cpp", "83ec345355");

// 0x00435c00: __thiscall(CFortress *this_), RET 0 (P096h). maxStructureHeight298(+0x298) =
// max over all hexes of (the FIRST influence entry's fValue at the cell's node
// - the influence nodes ARE the localizedShields1d88(+0x1d88) slots, see the
// P096e note above; pData[0] is read unguarded once the node is non-NULL) and
// (hexHeights6784(+0x6784) for every existing hex, hexFlags bit 0x10000).
// SELF-TESTED this session.
void __attribute__((thiscall)) CFortress_UpdateMaxStructureHeight(CFortress *this_)
{
    this_->maxStructureHeight298 = 0.0f;                                        // 0x00435c00-0x00435c0c
    for (int32_t r = 0; r < 32; ++r) {
        for (int32_t c = 0; c < 32; ++c) {
            SInfluenceListNode *pNode =
                (SInfluenceListNode *)this_->localizedShields1d88[r][c]; // +0x1d88 cell
            if (pNode != NULL) {
                CDynArray *pEntries = pNode->pEntries;
                SInfluenceEntry *pData =
                    (pEntries != NULL) ? (SInfluenceEntry *)pEntries->pData : NULL;
                // 0x00435c30 FLD [max298] / 0x00435c36 FCOMP [pData+4] / TEST AH,0x1
                // (C0 = LT-or-NaN) / JZ skip: a NaN either side ASSIGNS (M144-4).
                if (x87_c0((ld)this_->maxStructureHeight298, (ld)pData[0].fValue)) {
                    this_->maxStructureHeight298 = pData[0].fValue;
                }
            }
            if ((this_->hexFlags[r][c] & 0x10000u) != 0) {
                // 0x00435c54 FLD [height] / 0x00435c57 FCOMP [max298] / TEST AH,0x41
                // / JNZ skip: assigns only on strictly ordered height > max (NaN
                // skips) - the C `max < height` is the same ordered test.
                float fHexHeight = this_->hexHeights6784[r][c];
                if (this_->maxStructureHeight298 < fHexHeight) {
                    this_->maxStructureHeight298 = fHexHeight;
                }
            }
        }
    }
}
RE_REPLACE_SIG(0x00435c00, CFortress_UpdateMaxStructureHeight, "fortress.cpp", "535657c781");


// 0x00435c90: __thiscall(CFortress *this_), RET 0, float value in ST(0) (P096h).
// Point value of the core (floatstone) component: def(+0x54c)->voiceCue48(+0x48)
// holds the floatstone TIER for these defs (8..12; the 0x00576988 unit-def block
// uses this word as the unit-model id - fortress.cpp:217 note); NULL core returns
// the tier-12 value, an id outside 8..12 returns 0.0f (g_fZero_53bd3c). The C
// signature uses double like the other ST(0) getters (float->double is exact);
// the original FLDs the dword constant. SELF-TESTED this session.
double __attribute__((thiscall)) CFortress_GetFloatstonePointValue(CFortress *this_)
{
    CFortressComponent *pCore = this_->coreComponent;              // +0xbc
    if (pCore == NULL) {
        return (double)g_fFloatstonePts12_53be08;
    }
    switch (pCore->def->voiceCue48) {                              // def +0x48, tier 8..12
    case 8:
        return (double)g_fFloatstonePts8_53bdf8;
    case 9:
        return (double)g_fFloatstonePts9_53bdfc;
    case 10:
        return (double)g_fFloatstonePts10_53be00;
    case 11:
        return (double)g_fFloatstonePts11_53be04;
    case 12:
        return (double)g_fFloatstonePts12_53be08;
    default:
        return (double)g_fZero_53bd3c;
    }
}
RE_REPLACE_SIG(0x00435c90, CFortress_GetFloatstonePointValue, "fortress.cpp", "8b81bc0000");

// ---- I110 chunk 2 batch C (P096f/P096h): the heap-touching pair, asm-checked ----

// 0x004352e0: __thiscall(CFortressInfluenceGrid *this_, CFortressComponent *pUnit),
// RET 4 (P096f). Removes pUnit from every influence list, garbage-collects the
// emptied lists and merges list duplicates. The ONLY caller is
// CFortressComponent_Dtor 0x0043f730 (CALL at 0x0043ff73). NOT TESTABLE (it
// frees nodes/entry arrays through Mem_Free 0x00523220). ASM-CHECKED IN FULL
// this session (0x004352e0-0x0043561f):
//  loop 1 (0x00435305-0x0043536c): nodeCount snapshot at entry (0x004352fa);
//    per node slot the inlined GetElementPtr getter (0x0043530b-0x0043532f:
//    NULL array / index >= nCount lands on MOV ESI,[0] and faults - reproduced
//    by dereferencing the getter's NULL return unguarded); FindUnitIndex CALL
//    0x00435620; idx != -1 -> CDynArray_RemoveAt(node->pEntries, idx) CALL
//    0x00435230; then node->+0x08 = NULL (0x0043534d) and node->+0x0C = 1 iff
//    (pEntries ? nCount : 0) == 0 (0x00435347-0x00435362).
//  loop 2 (0x00435378-0x004354c1): for i < nodeCount-1 over UNMARKED nodeA and
//    every later unmarked nodeB with the SAME entry count: subset test "for
//    EVERY A[k] there is SOME B[m] with pUnit == AND fValue equal-OR-UNORDERED
//    under x87 flags (FLD/FCOMP/FNSTSW/TEST AH,0x40 at 0x00435466-71, so a NaN
//    counts EQUAL - the prep's IEEE == was wrong; m scans B only to EBX =
//    countA)". Pass -> nodeB->+0x0C = 1, nodeB->+0x08 = nodeA (0x00435493-9a).
//  loop 3 (0x004354cb-0x004354f1): every apHexNodes cell whose node is marked
//    is replaced by node->+0x08 (may be NULL).
//  loop 4 (0x004354f3-0x00435602): curTotal re-snapshotted after loop 3; per
//    marked node: pMergedInto->nRefCount += node->nRefCount (0x0043554f-57);
//    free pData, pEntries, node in that order (CALL 0x00523220 chain
//    0x0043555a-83); then the unlink: fresh [this+0], negative i -> nCount-1,
//    i >= nCount skips the move but NOT the bookkeeping tail (JGE 0x0043559c),
//    forward CRT_memcpy (0x00527ee0) shift of the tail, nCount-- (0x004355c9),
//    ONE tail element zeroed only when bZeroInit != 0 (TEST [ESI+0x14]; JZ
//    0x004355ce - unlike the STOSD/STOSB pair this IS the memset), then
//    DEC EBX / DEC curTotal so the shifted element at i is retested
//    (0x004355ec-0x004355fd).
void __attribute__((thiscall)) CFortressInfluenceGrid_RemoveUnitInfluence(CFortressInfluenceGrid *this_,
                                                                          CFortressComponent *pUnit)
{
    int32_t nodeCount = (this_->pNodeArray != NULL) ? this_->pNodeArray->nCount : 0; // 0x004352e3-0x004352fa

    for (int32_t i = 0; i < nodeCount; ++i) {                        // 0x00435305 / 0x00435365-6c
        SInfluenceListNode *pNode =                                  // inlined getter 0x0043530b-0x0043532f
            *(SInfluenceListNode **)CDynArray_GetElementPtr(this_->pNodeArray, i);
        int32_t idx = SInfluenceListNode_FindUnitIndex(pNode, pUnit);            // 0x00435331-34
        if (idx != -1) {                                             // 0x00435339-3c
            CDynArray_RemoveAt(pNode->pEntries, idx);                // 0x0043533e-42
        }
        pNode->pMergedInto = NULL;                                   // 0x0043534d
        int32_t nRem = (pNode->pEntries != NULL) ? pNode->pEntries->nCount : 0;  // 0x00435347-57
        pNode->bMarkedForDelete = (nRem == 0) ? 1 : 0;               // 0x00435359-62
    }

    for (int32_t i = 0; i < nodeCount - 1; ++i) {                    // 0x00435378-81 / 0x004354ba-c1
        SInfluenceListNode *pNodeA =                                 // getter 0x00435387-0x004353b2
            *(SInfluenceListNode **)CDynArray_GetElementPtr(this_->pNodeArray, i);
        if (pNodeA->bMarkedForDelete != 0) {                         // 0x004353b8-bd JNZ
            continue;
        }
        CDynArray *pArrA = pNodeA->pEntries;                         // 0x004353c3-0x004353db
        SInfluenceEntry *pDataA = (pArrA != NULL) ? (SInfluenceEntry *)pArrA->pData : NULL;
        int32_t countA = (pArrA != NULL) ? pArrA->nCount : 0;
        for (int32_t j = i + 1; j < nodeCount; ++j) {                // 0x004353de-eb / 0x0043549d-ac
            SInfluenceListNode *pNodeB =                             // getter 0x004353f7-0x00435420
                *(SInfluenceListNode **)CDynArray_GetElementPtr(this_->pNodeArray, j);
            if (pNodeB->bMarkedForDelete != 0) {                     // 0x00435426-2b JNZ
                continue;
            }
            CDynArray *pArrB = pNodeB->pEntries;                     // 0x0043542d-0x00435448
            SInfluenceEntry *pDataB = (pArrB != NULL) ? (SInfluenceEntry *)pArrB->pData : NULL;
            int32_t countB = (pArrB != NULL) ? pArrB->nCount : 0;
            if (countB != countA) {                                  // 0x0043544c JNZ
                continue;
            }
            int32_t k = 0;                                           // EBP = 0 at 0x00435450
            for (; k < countA; ++k) {                                // 0x00435454-0x00435485
                int32_t m = 0;
                for (; m < countA; ++m) {                            // 0x00435462-79 (B scanned to countA)
                    if (pDataA[k].pUnit == pDataB[m].pUnit &&        // 0x00435462 CMP EDI,[ECX]
                        x87_c3((long double)pDataA[k].fValue,        // 0x00435466-71 FLD/FCOMP
                               (long double)pDataB[m].fValue)) {     //       TEST AH,0x40 (C3)
                        break;
                    }
                }
                if (m == countA) {                                   // 0x0043547b JZ -> 0x00435487
                    break;                                           // with k < countA: no merge
                }
            }
            if (k == countA) {                                       // 0x00435487-89
                pNodeB->bMarkedForDelete = 1;                        // 0x00435493
                pNodeB->pMergedInto = pNodeA;                        // 0x0043549a
            }
        }
    }

    for (int32_t r = 0; r < 32; ++r) {                               // 0x004354cb-0x004354f1
        for (int32_t c = 0; c < 32; ++c) {
            SInfluenceListNode *pNode = this_->apHexNodes[r][c];
            if (pNode != NULL && pNode->bMarkedForDelete != 0) {
                this_->apHexNodes[r][c] = pNode->pMergedInto;
            }
        }
    }

    int32_t curTotal = (this_->pNodeArray != NULL) ? this_->pNodeArray->nCount : 0; // fresh at 0x004354f3
    for (int32_t i = 0; i < curTotal; ++i) {                         // 0x0043550b-0d / 0x004355f6-fd
        SInfluenceListNode *pNode =                                  // getter 0x00435513-0x0043553b
            *(SInfluenceListNode **)CDynArray_GetElementPtr(this_->pNodeArray, i);
        if (pNode->bMarkedForDelete == 0) {                          // 0x0043553d-42 JZ
            continue;
        }
        if (pNode->pMergedInto != NULL) {                            // 0x00435548-4d
            pNode->pMergedInto->nRefCount += pNode->nRefCount;       // 0x0043554f-57
        }
        CDynArray *pEntries = pNode->pEntries;                       // free chain 0x0043555a-83
        if (pEntries != NULL) {
            if (pEntries->pData != NULL) {
                Mem_Free(pEntries->pData);                           // 0x0043556a
            }
            Mem_Free(pEntries);                                      // 0x00435574
        }
        Mem_Free(pNode);                                             // 0x0043557d
        CDynArray *pArr = this_->pNodeArray;                         // 0x00435585
        if (pArr != NULL) {
            int32_t nCount = pArr->nCount;
            int32_t remIdx = i;
            if (i < 0) {                                             // 0x00435591-98
                remIdx = nCount - 1;
            } else if (i < nCount) {
                int32_t elemSize = pArr->nElemSize;                  // 0x0043559e-0x004355a6
                uint8_t *pElem = (uint8_t *)pArr->pData + (size_t)remIdx * (size_t)elemSize;
                int32_t nMove = nCount - remIdx - 1;                 // 0x004355a8-0x004355ad
                if (nMove > 0) {
                    CRT_memmove(pElem, pElem + elemSize,             // CALL 0x00527ee0 (dst < src,
                                (size_t)nMove * (size_t)elemSize);    //   whole-tail forward copy)
                }
                int32_t nNew = nCount - 1;                           // 0x004355c0-0x004355c9
                pArr->nCount = nNew;
                if (pArr->bZeroInit != 0) {                          // 0x004355c3/0x004355ce JZ -> tail
                    memset((uint8_t *)pArr->pData + (size_t)nNew * (size_t)elemSize,
                           0, (size_t)elemSize);                     // 0x004355d0-0x004355ea STOSD/STOSB
                }
            }                                                        // else (0x0043559c JGE): move skipped
        }
        --i;         // 0x004355ec DEC EBX (+ loop INC retests index i)
        --curTotal;  // 0x004355f1 DEC EAX
    }
}
RE_REPLACE_SIG(0x004352e0, CFortressInfluenceGrid_RemoveUnitInfluence, "fortress.cpp", "83ec208b01");

// 0x00435d00: __thiscall(CFortress *this_), RET 0 (P096h); returns 1/0 in AL
// (caller 0x0047e990 tests AL at 0x0047eb81; also 0x004e6410 Alt+0 and 0x004f5e60).
// Upgrade the core floatstone ONE tier. Refuse (return 0) when coreComponent
// (+0xbc) is NULL, when i1f4(+0x1f4) != 0 ("busy"), or when the def tier
// def(+0x54c)->voiceCue48(+0x48, MOVSX word at 0x00435d38) >= 12 (signed JGE
// 0x00435d3f - a negative id passes the gate and indexes BELOW the def table;
// reproduced). Then zero comp +0x3dc/+0x3e0/+0x3e4/+0x3e8 (the original
// re-reads fort+0xbc before each store; nothing writes +0xbc in between, the
// local is equivalent), destroy + free the old core (dtor CALL 0x0043f730 at
// 0x00435d7b, Mem_Free 0x00435d81), and Mem_Alloc(0x6a0) (PUSH 0x6a0; CALL
// 0x00523420 at 0x00435d89-8f) + CompCtor(new, fort, fort, {16,16} stack pair,
// facing 0, def, 1, 0) (CALL 0x0043dce0; arg order from the push sequence
// 0x00435d9e-0x00435db7). The def pointer is the asm LEA chain 9x/19x/77x/*8
// (0x00435d9b-0x00435da7) = 0x00576988 + (tier+1)*0x268 - g_aUnitDefs entries
// are 0x268 CComponentDef records (the AI audit's stride point; no SUnitTypeDef
// struct needed). ALLOC-FAILURE PATH: new -> NULL skips the ctor (0x00435d97
// JZ) but i1f4 is STILL zeroed and the function STILL returns 1 - reproduced.
// NOT TESTABLE (heap dtor/new/CompCtor on live components); ASM-CHECKED IN
// FULL this session (0x00435d00-0x00435dd7).
uint8_t __attribute__((thiscall)) CFortress_UpgradeFloatstone(CFortress *this_)
{
    int32_t centerCoord[2] = { 16, 16 };                     // 0x00435d08-0x00435d13 (both 0x10)
    CFortressComponent *pCore = this_->coreComponent;        // +0xbc
    if (pCore == NULL) {                                     // 0x00435d1e-0x00435d20
        return 0;
    }
    if (this_->i1f4 != 0) {                                  // busy gate 0x00435d26-0x00435d2c
        return 0;
    }
    int32_t tier = pCore->def->voiceCue48;                   // MOVSX word [def+0x48] 0x00435d32-38
    if (tier >= 12) {                                        // 0x00435d3c-0x00435d3f, signed
        return 0;
    }
    pCore->unk3dc = 0;                                       // 0x00435d45 (re-reads +0xbc per store)
    pCore->unk3e0 = 0;                                       // 0x00435d4b-0x00435d51
    pCore->unk3e4 = 0;                                       // 0x00435d57-0x00435d5d
    pCore->flag3e8 = 0;                                      // 0x00435d63-0x00435d69
    CFortressComponent *pOld = this_->coreComponent;         // 0x00435d6f-0x00435d77
    if (pOld != NULL) {
        CFortressComponent_Dtor(pOld);                       // CALL 0x0043f730 at 0x00435d7b
        Mem_Free(pOld);                                      // CALL 0x00523220 at 0x00435d81
    }
    CFortressComponent *pNew = (CFortressComponent *)Mem_Alloc(0x6a0); // 0x00435d89-0x00435d94
    if (pNew != NULL) {                                      // 0x00435d97-0x00435d99
        CComponentDef *pDef = (CComponentDef *)              // LEA chain 0x00435d9b-0x00435da7
            ((uintptr_t)g_aUnitDefs + (uint32_t)(tier + 1) * 0x268u);
        CompCtor(pNew, this_, this_, centerCoord, 0, pDef, 1, 0);   // CALL 0x0043dce0 at 0x00435db9
    }
    this_->i1f4 = 0;                                         // 0x00435dbe, even when new failed
    return 1;                                                // 0x00435dc4 MOV AL,1
}
RE_REPLACE_SIG(0x00435d00, CFortress_UpgradeFloatstone, "fortress.cpp", "83ec085355");

// 0x0043ad40 thiscall(this = CFortress *), RET 0, int result in EAX (CALL at
// 0x00435e1a + CMP EAX,0x3 with no ADD ESP; name already canonical - screens.cpp:334).
// I112 s115: REBUILT in this TU (body at end of file); forward declaration.
int32_t __attribute__((thiscall)) CFortress_CanDowngradeFloatstone(CFortress *this_); // RET 0
// 0x0043adf0 thiscall(this = CFortress *), RET 0 (CALL 0x00435eaf, ECX=ESI at
// 0x00435ea7, no ADD ESP). Name NEW this session (no prior use in src/).
// I112 s115: REBUILT in this TU (body at end of file); forward declaration.
void __attribute__((thiscall)) CFortress_TrimHexesOutsideFloatstoneRadius(CFortress *this_); // RET 0

// 0x00435de0: __thiscall(CFortress *this_), RET 0 (P096i); returns 1/0 in AL
// (callers 0x0043baf8, 0x004e68b4 Alt+9, 0x004f6a43). The DOWNGRADE pair of
// 0x00435d00 above; asm read IN FULL 0x00435de0-0x00435ec7. Refuse (AL=0) when
// coreComponent (+0xbc) is NULL, when i1f4 (+0x1f4) != 0, or when
// CFortress_CanDowngradeFloatstone returns 3 (CMP EAX,0x3 / JZ 0x00435e22).
// tierIdx comes from coreComponent->i5d4 (+0x5d4, MOV EDI,[EAX+0x5d4] 0x00435e12)
// - NOT def->voiceCue48 (the upgrade path) and NOT the prep's "nUnitTypeIndex".
// Zero comp +0x3dc/0x3e0/0x3e4/0x3e8 (the original re-reads fort+0xbc before each
// store; nothing writes +0xbc in between, the local is equivalent), destroy + free
// the old core (dtor CALL 0x0043f730 at 0x00435e64, Mem_Free 0x00523220 at
// 0x00435e6a; the second NULL retest 0x00435e5e/60 kept), then Mem_Alloc(0x6a0)
// (PUSH 0x6a0, DEC EDI, CALL 0x00523420 at 0x00435e72-78) and CompCtor(new, fort,
// fort, {16,16} stack pair, 0, def, 1, 0) (push order 0x00435e87-0x00435ea0, same
// 8-arg shape as 0x00435d00). The def pointer is the LEA chain 9x/19x/77x/*8
// (0x00435e84-0x00435e90) = 0x00576988 + (tierIdx-1)*0x268 (g_aUnitDefs, records
// are 0x268-byte CComponentDefs; prep's SUnitTypeDef 0x4D0 is moot, its STEP 4
// question answered by the 0x00435d00 asm already checked here). NO tier-range
// gate unlike the upgrade: tierIdx <= 0 indexes AT/BELOW the table head -
// reproduced. ALLOC-FAILURE PATH: new -> NULL (JZ 0x00435e82 -> 0x00435ea7)
// skips the ctor but i1f4 is STILL zeroed, the trim STILL runs and AL=1 is STILL
// returned. NOT TESTABLE (heap dtor/new/CompCtor on live components);
// ASM-CHECKED IN FULL this session.
uint8_t __attribute__((thiscall)) CFortress_DowngradeFloatstone(CFortress *this_)
{
    int32_t centerCoord[2] = { 16, 16 };                     // 0x00435de8-0x00435df3 (both 0x10)
    CFortressComponent *pCore = this_->coreComponent;        // +0xbc
    if (pCore == NULL) {                                     // 0x00435dfd-0x00435e00
        return 0;
    }
    if (this_->i1f4 != 0) {                                  // busy gate 0x00435e06-0x00435e0c
        return 0;
    }
    int32_t tierIdx = pCore->i5d4;                           // 0x00435e12 MOV EDI,[EAX+0x5d4]
    if (CFortress_CanDowngradeFloatstone(this_) == 3) {      // CALL 0x00435e1a; JZ fail 0x00435e22
        return 0;
    }
    pCore->unk3dc = 0;                                       // 0x00435e2e (re-reads +0xbc per store)
    pCore->unk3e0 = 0;                                       // 0x00435e3a
    pCore->unk3e4 = 0;                                       // 0x00435e46
    pCore->flag3e8 = 0;                                      // 0x00435e52
    CFortressComponent *pOld = this_->coreComponent;         // 0x00435e58
    if (pOld != NULL) {                                      // 0x00435e5e-0x00435e60
        CFortressComponent_Dtor(pOld);                       // CALL 0x0043f730 at 0x00435e64
        Mem_Free(pOld);                                      // CALL 0x00523220 at 0x00435e6a
    }
    CFortressComponent *pNew = (CFortressComponent *)Mem_Alloc(0x6a0); // 0x00435e72-0x00435e7c
    if (pNew != NULL) {                                      // 0x00435e80-0x00435e82
        CComponentDef *pDef = (CComponentDef *)              // LEA chain 0x00435e84-0x00435e90,
            ((uintptr_t)g_aUnitDefs +                        // DEC EDI 0x00435e77 folded in
             (uint32_t)(tierIdx - 1) * 0x268u);
        CompCtor(pNew, this_, this_, centerCoord, 0, pDef, 1, 0);   // CALL 0x0043dce0 at 0x00435ea2
    }
    this_->i1f4 = 0;                                         // 0x00435ea9, even when new failed
    CFortress_TrimHexesOutsideFloatstoneRadius(this_);       // CALL 0x0043adf0 at 0x00435eaf
    return 1;                                                // 0x00435eb4 MOV AL,1
}
RE_REPLACE_SIG(0x00435de0, CFortress_DowngradeFloatstone, "fortress.cpp", "83ec085355");

// Destroy-notification callees, __thiscall(self, pDead on stack), RET 4 (callee pops:
// PUSH arg before every CALL at 0x00435efd/0x00435f0e/..., no ADD ESP after; same
// shape as the ThisArg1Fn typedef projectile.h:113 and the landed clearers in
// scriptvm.cpp:5016-5057). 0x00444dd0 has no prior name in src/ (name NEW here).
#define CFortressComponent_NotifyComponentDestroyed \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *, CFortressComponent *), 0x00444dd0)
// 0x004bacf0 CScriptVM_ClearComponentReferences is REBUILT already (scriptvm.cpp:5031,
// RE_REPLACE_SIG 2026 session 163); this macro calls the patched VA. "VM" = the
// fortress regBlock1b34 (+0x1b34) pointer (ECX loaded from it at 0x00435f07).
#define CScriptVM_ClearComponentReferences \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pVM, CFortressComponent *), 0x004bacf0)

// 0x00435ed0: __thiscall(CFortress *this_, CFortressComponent *pDead), RET 0x4
// (PUSH ECX 0x00435ed0; RET 0C20400 at 0x00435f7d). Single caller 0x0043f80e inside
// CFortressComponent_Dtor 0x0043f730 (every component destruction runs this). P096i;
// asm read IN FULL 0x00435ed0-0x00435f7d this session.
// 1) Notify every component (0x00435ee7-0x00435f05): loop bound EDI is the
//    componentCount SNAPSHOT at 0x00435edb, but the element guard RE-READS
//    [this+0x3d8c] at every top (0x00435ee7) and passes NULL when i >= the fresh
//    count (XOR ECX 0x00435efa) - reproduced exactly.
// 2) CScriptVM_ClearComponentReferences(this->regBlock1b34, pDead) with NO NULL
//    guard on the VM pointer (0x00435f07-0e) - the original faults when +0x1b34 is
//    NULL; kept.
// 3) Build-queue cleanup (0x00435f13-0x00435f76): queueCount528 (+0x528) entries in
//    queue530 (+0x530, 0x58 B each); the 8 priority slots of entry e live at
//    +0x554+0x58e .. +0x570+0x58e (EDI = fort+0x570+0x58e, ESI = EDI-0x1c).
//    Scan k=0..7: on a match forward-shift the 7-k following dwords (0x00435f39-4b),
//    always zero the LAST slot (MOV [EDI],0 0x00435f51), and do NOT advance k
//    (JMP 0x00435f57) - a duplicate can be removed next round. Non-match advances
//    k/ESI (0x00435f59-5a). The outer bottom test re-reads queueCount528 each
//    iteration (0x00435f66). NOT TESTABLE (drives live game objects via
//    NotifyComponentDestroyed/CScriptVM); ASM-CHECKED.
void __attribute__((thiscall)) CFortress_OnExternalComponentDestroyed(
        CFortress *this_, CFortressComponent *pDead)
{
    int32_t n = this_->componentCount;                     // snapshot 0x00435edb
    for (int32_t i = 0; i < n; ++i) {                      // INC/CMP ESI,EDI/JL 0x00435f02-05
        CFortressComponent *pComp =                        // 0x00435ee7-0x00435efc
            (i < this_->componentCount) ? this_->components3d90[i] : NULL;
        CFortressComponent_NotifyComponentDestroyed(pComp, pDead); // CALL 0x00444dd0 (RET 4)
    }
    CScriptVM_ClearComponentReferences(this_->regBlock1b34, pDead); // 0x00435f07-0e, no guard
    for (int32_t e = 0; e < this_->queueCount528; ++e) {   // 0x00435f13; bottom re-reads 0x00435f66
        CFortressComponent **ppLast =                      // EDI = fort+0x570+0x58e (0x00435f25/6d)
            (CFortressComponent **)(this_->queue530 + 0x40 + (size_t)e * 0x58u);
        CFortressComponent **pp = ppLast - 7;              // ESI = EDI-0x1c, slot 0 (0x00435f2d)
        for (int32_t k = 0; k < 8; ) {                     // CMP EDX,8 / JL 0x00435f5d-60
            if (*pp == pDead) {                            // 0x00435f30 CMP [ESI],EBP
                if (k < 7) {                               // 0x00435f34-37
                    CFortressComponent **pDst = pp;
                    for (int32_t m = 7 - k; m != 0; --m) { // 0x00435f39-4b forward shift
                        *pDst = pDst[1];
                        ++pDst;
                    }
                }
                *ppLast = NULL;                            // 0x00435f51; k NOT advanced (0x00435f57)
            } else {
                ++k;                                       // 0x00435f59-5a
                ++pp;
            }
        }
    }
}
RE_REPLACE_SIG(0x00435ed0, CFortress_OnExternalComponentDestroyed, "fortress.cpp", "5153558b6c");

// 0x00445090 thiscall(self, pDead stack arg), RET 4 (PUSH/CALL at 0x00435fad-ae with
// no ADD ESP after). Name NEW here (no prior use in src/). 0x00444eb0 same shape.
#define CFortressComponent_NotifyEntityDestroyed \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *, CProjectileOrEffect *), 0x00445090)
#define CFortressComponent_NotifyFortressDestroyed \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *, CFortress *), 0x00444eb0)
// 0x004bad50 CScriptVM_ClearProjectileReferences is REBUILT (scriptvm.cpp:5046);
// this macro calls the patched VA (projectile.h:140 has the same shape for its TU).
#define CScriptVM_ClearProjectileReferences \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pVM, CProjectileOrEffect *), 0x004bad50)

// 0x00435f80: __thiscall(CFortress *this_, CProjectileOrEffect *pDead), RET 0x4
// (RET C20400 at 0x00436042; callers 0x00466590/0x0046e0e0/0x0046e1b0 - projectile
// death paths; projectile.h:139 calls the VA as Fort_OnProjDestroyed). P096i; asm
// read IN FULL 0x00435f80-0x00436042 this session.
// 1) component notify loop 0x00435f88-0x00435fb6: same shape as 0x00435ed0 part 1
//    (loop bound = componentCount SNAPSHOT EBX, element guard RE-READS +0x3d8c and
//    passes NULL past the fresh count).
// 2) CScriptVM_ClearProjectileReferences only WHEN regBlock1b34 != NULL
//    (0x00435fb8-c7) - unlike 0x00435ed0 which is unguarded.
// 3) clear proj1ac/proj1b0 (+0x1ac/+0x1b0) when they equal pDead (0x00435fcc-fe2).
// 4) guided list (this is the "active projectiles" array: guided[8] at +0x1b4,
//    guidedCount at +0x1d4 - component.h:471/475): 1-BASED walk idx=1, ptr=fort+0x1b4,
//    while (idx-1 < fresh count) (0x0043602d-3c re-reads). On a match:
//      idx == count -> just count = count-1 (JZ 0x00436003, no shift);
//      idx >  count -> STILL count = fresh-1 (JGE 0x00436007 -> 0x00436020) - kept;
//      idx <  count -> forward-shift slot k+1 into k for k = idx..fresh-count-1, the
//        bound re-read EVERY iteration (MOV EBP,[ESI+0x1d4] 0x00436013), then
//        count = fresh-1 (0x00436020-27).
//    The slot pointer and idx advance UNCONDITIONALLY (0x00436033-36).
// NOT TESTABLE (live game objects via NotifyEntityDestroyed/CScriptVM); ASM-CHECKED.
void __attribute__((thiscall)) CFortress_OnProjectileDestroyed(
        CFortress *this_, CProjectileOrEffect *pDead)
{
    int32_t n = this_->componentCount;                     // snapshot 0x00435f88
    for (int32_t i = 0; i < n; ++i) {                      // INC/CMP EDI,EBX/JL 0x00435fb3-6
        CFortressComponent *pComp =                        // 0x00435f94-0x00435fa7
            (i < this_->componentCount) ? this_->components3d90[i] : NULL;
        CFortressComponent_NotifyEntityDestroyed(pComp, pDead); // CALL 0x00445090 (RET 4)
    }
    if (this_->regBlock1b34 != NULL) {                     // 0x00435fb8-c4
        CScriptVM_ClearProjectileReferences(this_->regBlock1b34, pDead); // CALL 0x004bad50
    }
    if (this_->proj1ac == pDead) this_->proj1ac = NULL;    // 0x00435fcc-d4
    if (this_->proj1b0 == pDead) this_->proj1b0 = NULL;    // 0x00435fda-fe2
    if (this_->guidedCount > 0) {                          // 0x00435fe8-f0
        CProjectileOrEffect **pp = this_->guided;          // LEA EDI,[ESI+0x1b4] 0x00435ff7
        int32_t idx1 = 1;                                  // MOV EDX,1 0x00435ff2
        do {
            if (*pp == pDead) {                            // 0x00435ffd
                if (idx1 != this_->guidedCount) {          // 0x00436001-03
                    if (idx1 < this_->guidedCount) {       // 0x00436005-09
                        CProjectileOrEffect **pDst = pp;
                        int32_t k = idx1;                  // MOV ECX,EDX 0x00436007
                        do {                               // 0x0043600d-1e
                            *pDst = pDst[1];
                            ++pDst;
                            ++k;
                        } while (k < this_->guidedCount);  // bound re-read 0x00436013
                    }
                }
                this_->guidedCount = this_->guidedCount - 1; // 0x00436020-27 fresh DEC+store
            }
            ++pp;                                          // 0x00436033
            ++idx1;                                        // 0x00436036
        } while (idx1 - 1 < this_->guidedCount);           // 0x00436037-3c re-read
    }
}
RE_REPLACE_SIG(0x00435f80, CFortress_OnProjectileDestroyed, "fortress.cpp", "5355568bf1");

// 0x00436050: __thiscall(CFortress *this_, CFortress *pGone), RET 0x4 (RET C20400 at
// 0x004360fc). Single caller 0x0042d954 in CFortress_Shutdown 0x0042d870 (walks the
// fortress list 0x00574c80 and calls this on every survivor, I104 s549 notes). P096i;
// asm read IN FULL 0x00436050-0x004360fc this session.
// 1) component notify loop 0x0043605c-84: snapshot bound + re-read element guard
//    (same shape as 0x00435ed0/0x00435f80), callee CFortressComponent_
//    NotifyFortressDestroyed 0x00444eb0 (thiscall, RET 4, name NEW here).
// 2) hoverFortress (+0x128, "self if none"): if it pointed at the dying fortress,
//    point it at SELF (0x00436086-8e MOV [EDI+0x128],EDI) - the prep's
//    "pTargetFortress" misnomer.
// 3) CScriptVM_ClearFortressReferences guarded on regBlock1b34 != NULL
//    (0x00436094-9f; the clearer is rebuilt in scriptvm.cpp:5016).
// 4) target list 1: 8 dwords at +0x1c38 = primaryFortress + pad_1c3c entries 1..7
//    (component.h:838-842: "ALSO target-list-1 entry 0"), walk
//    i < targetFortCount1d38 (count re-read at loop bottom 0x004360c0), zero any
//    entry == pGone (MOV [EAX],0 0x004360ba) - NO compaction, holes allowed.
// 5) target list 2: apTargetFortList2_1c78[8] + targetFortCount1d3c, same
//    clear-only walk (0x004360ce-f6). The prep's "nProximityCountA/B" model was
//    wrong: these are the two TARGET lists serialized at record +0x1653/+0x167b.
// NOT TESTABLE (live game objects via NotifyFortressDestroyed/CScriptVM); ASM-CHECKED.
void __attribute__((thiscall)) CFortress_OnOtherFortressDestroyed(
        CFortress *this_, CFortress *pGone)
{
    int32_t n = this_->componentCount;                     // snapshot 0x0043605c
    for (int32_t i = 0; i < n; ++i) {                      // INC/CMP ESI,EBX/JL 0x00436081-4
        CFortressComponent *pComp =                        // 0x00436066-79
            (i < this_->componentCount) ? this_->components3d90[i] : NULL;
        CFortressComponent_NotifyFortressDestroyed(pComp, pGone); // CALL 0x00444eb0 (RET 4)
    }
    if (this_->hoverFortress == pGone) {                   // 0x00436086-8e
        this_->hoverFortress = this_;
    }
    if (this_->regBlock1b34 != NULL) {                     // 0x00436094-9c
        CScriptVM_ClearFortressReferences(this_->regBlock1b34, pGone); // CALL 0x004bac80
    }
    CFortress **ppA = (CFortress **)&this_->primaryFortress; // +0x1c38..0x1c54 (8 dwords,
    for (int32_t i = 0; i < this_->targetFortCount1d38; ++i) {// pad_1c3c is contiguous)
        if (ppA[i] == pGone) ppA[i] = NULL;                // 0x004360b6-ba
    }
    for (int32_t i = 0; i < this_->targetFortCount1d3c; ++i) { // +0x1c78, 8 dwords
        if ((CFortress *)this_->apTargetFortList2_1c78[i] == pGone)
            this_->apTargetFortList2_1c78[i] = NULL;       // 0x004360e0-e4
    }
}
RE_REPLACE_SIG(0x00436050, CFortress_OnOtherFortressDestroyed, "fortress.cpp", "5355568b6c");

// ================= P097a (I111 chunk 1): M097 total-cost simulations =================
// 0x00436530 CFortress_SimulateHexBuildTotalCost and 0x00436780
// CFortress_SimulateUnitPlacementTotalCost - prepared by AI Studio (P097a_prep),
// landed THIS session with repo-canonical names: CFortress fields from component.h
// (f1d68/f1d6c/floatstone, rebuildFlag4674, fActionCost46f4/46f8/46fc, hexFlags at
// +0x5784, hexFlags4784 at +0x4784), the P096j footprint #defines (this file,
// "P096j" section), g_fHexCostNormal/Fortified0..2 (0x005898f0..0x00589904),
// g_afHexCenterDistGrid_5bc4f0, g_auHexTopologyTable_546358; the unit def is
// CComponentDef (cost10/14/18 at +0x10/14/18, footprintIdx34 at +0x34 - exactly
// the prep's UnitFootprintDef layout, so no new type). All callees are rebuilt
// functions of this TU (CFortress_SimulateBridgeHexBuildRecursive is the P097b
// body further down in this same section).
// Labels: 0x00436530 self-tested AND its dry-run loop then RE-READ FROM THE ASM
// THIS SESSION (the loop was untested: no test reaches it - the ValidateHexAction
// differential never enters it because its random byte13c/field148 make the busy
// gate fire first); 0x00436780 self-tested. For 0x00436530 the asm CONFIRMED the
// prep's loop ("spins on any status that is not 6/8 unless the bridge already
// failed": 00436655-667a CMP 6 / CMP 8-JNZ 6676 / bridge-TEST-JNZ 6676 /
// EBP(fail)-TEST-JNZ 66bc / JMP 6644) and pinned the triplet selection as a BIT
// copy (0043654d-6589 MOV EAX,[table]/MOV [ESI+0x46f4],EAX -> memcpy, not float
// assignment, which would quiet an sNaN cost global). The grid save/restore is
// the flat 2x1024-dword copy of BOTH grids (004365e2-661a pairs +0x4784 with
// +0x5784 per column), and the deduction/tail are x87 chains: each deduction is
// one FLD/FSUB/FSTP (0043667c-66b6, single-op rounding = C float -=), the tail
// three single FSUBs of [0x0053be30] against the live fields (004366bc-66f4,
// budget read FROM THE GLOBAL, not an immediate), resources restored from the
// frame with FLD/FSTP (004366e6-6726).

// Simulation budget: the three resource fields go to 100000.0f (0x47c35000) for
// the dry run and the spent totals are budget-minus-remaining afterwards
// (0043662d-6643 per the prep).
// Per-record status table parallel to the footprint records (same index as the
// pFp walk, (pFp - 0x00548679)/2): the placement simulation marks hexes that
// fail its checks with 2. Only seen through the prep so far (label caveat above).
#define g_anFootprintHexStatus_5765a4  ((int32_t *)(uintptr_t)0x005765a4u)

// P097b (THIS chunk, asm-checked in full): the two dry-run helpers. Prototypes
// first because the two P097a bodies above call them; bodies follow the P097a
// hooks at the end of this section.
int __attribute__((thiscall)) CFortress_SimulateBridgeHexBuildRecursive(CFortress *this_,
        int32_t hexX, int32_t hexY);
int __attribute__((thiscall)) CFortress_SimulateHoleFillHexBuild(CFortress *this_,
        int32_t origX, int32_t origY, int32_t bridgeX, int32_t bridgeY);

// 0x00436530: __thiscall(CFortress *this_, const int32_t *pHex, int32_t bFortify,
// int32_t bBaseCostOnly), RET 0xc. Frame 0x2018 bytes (prologue "MOV EAX,0x2018" =
// sig b8 18 20 00 00: 2 grids x 1024 dwords + locals). Total-cost simulation of
// building (bFortify == 0) / fortifying (bFortify != 0) the hex pHex:
// - the per-hex cost triplet from the fortify/normal table goes straight into
//   fActionCost46f4/f8/fc (0043653a-6595), and with bBaseCostOnly != 0 that IS
//   the answer (00436596-65ab, return 1);
// - else the live resources (f1d68/floatstone/f1d6c) and rebuildFlag4674 are
//   saved, both 32x32 grids are copied to the frame, the resources are set to the
//   100000.0f budget, and the pair (00436644-66bb) dry-runs
//   CFortress_ValidateHexAction(this_, pHex, 1, bFortify, 1, 0, 1) in a loop:
//   status 6 deducts the triplet from the simulated resources and breaks;
//   status 8 dry-runs CFortress_SimulateBridgeHexBuildRecursive(pHex[0], pHex[1])
//   (PUSH hy then hx, RET 8) and a 0 there sets the fail flag EBP; ANY other
//   status re-loops through 00436676 TEST-EBP-JNZ(escape)/JMP-6644 - the original
//   spins identically, the fail flag only ever breaks out (00436655-667a);
// - the triplet then holds the TOTAL spent per resource (budget - remaining,
//   pairing f1d68<->46f4, floatstone<->46f8, f1d6c<->46fc as in
//   CFortress_ValidateHexAction's header note), the saved state and grids are
//   restored, and 1/0 = success/failure is returned (004366bc-6777).
int __attribute__((thiscall)) CFortress_SimulateHexBuildTotalCost(CFortress *this_,
        const int32_t *pHex, int32_t bFortify, int32_t bBaseCostOnly)
{
    // Triplet selection is a BIT copy in the original (MOV EAX,[table]; MOV
    // [ESI+0x46f4],EAX at 0043654d-6589), not a float FLD/FSTP: a float
    // assignment in this toolchain quiets an sNaN table entry (the known
    // gotcha), so keep the bits with a dword memcpy.
    if (bFortify != 0) {                                      // 0043653a-6595
        memcpy(&this_->fActionCost46f4, &g_fHexCostFortified0_5898fc, 4);
        memcpy(&this_->fActionCost46f8, &g_fHexCostFortified1_589900, 4);
        memcpy(&this_->fActionCost46fc, &g_fHexCostFortified2_589904, 4);
    } else {
        memcpy(&this_->fActionCost46f4, &g_fFortCapNormal0_5898f0, 4);
        memcpy(&this_->fActionCost46f8, &g_fFortCapNormal1_5898f4, 4);
        memcpy(&this_->fActionCost46fc, &g_fFortCapNormal2_5898f8, 4);
    }
    if (bBaseCostOnly != 0) {                                 // 00436596-65ab
        return 1;
    }

    float fSave1d68 = this_->f1d68;                           // 004365ac-65e1
    float fSave1d70 = this_->floatstone;
    float fSave1d6c = this_->f1d6c;
    int32_t nSave4674 = this_->rebuildFlag4674;

    uint32_t aSave5784[1024];                                 // 004365e2-661a
    uint32_t aSave4784[1024];                                 // (flat REP MOVSD copies;
    for (int32_t i = 0; i < 1024; ++i) {                      //  int32_t<->uint32_t is a
        aSave5784[i] = ((const uint32_t *)this_->hexFlags)[i];//  strict-aliasing-legal
        aSave4784[i] = ((const uint32_t *)this_->hexFlags4784)[i]; //  same-type variant)
    }

    this_->f1d6c = 100000.0f;                                 // 0043662d-6643: the INIT
    this_->floatstone = 100000.0f;                            // is the immediate
    this_->f1d68 = 100000.0f;                                 // MOV EAX,0x47c35000.

    int32_t bFailed = 0;
    for (;;) {                                                // 00436644-66bb
        int32_t nStatus = CFortress_ValidateHexAction(this_, pHex, 1, bFortify, 1, 0, 1);
        if (nStatus == 6) {
            this_->f1d68      -= this_->fActionCost46f4;
            this_->floatstone -= this_->fActionCost46f8;
            this_->f1d6c      -= this_->fActionCost46fc;
            break;
        }
        if (nStatus == 8) {
            if (CFortress_SimulateBridgeHexBuildRecursive(this_, pHex[0], pHex[1]) == 0)
                bFailed = 1;
        }
        if (bFailed != 0) break;
    }

    this_->fActionCost46fc = g_fSimBudgetInit_53be30 - this_->f1d6c; // 004366bc-672b
    this_->fActionCost46f8 = g_fSimBudgetInit_53be30 - this_->floatstone;
    this_->fActionCost46f4 = g_fSimBudgetInit_53be30 - this_->f1d68;
    this_->f1d68 = fSave1d68;
    this_->floatstone = fSave1d70;
    this_->rebuildFlag4674 = nSave4674;
    this_->f1d6c = fSave1d6c;

    for (int32_t i = 0; i < 1024; ++i) {                      // 0043672c-6765
        ((uint32_t *)this_->hexFlags)[i] = aSave5784[i];
        ((uint32_t *)this_->hexFlags4784)[i] = aSave4784[i];
    }

    return (bFailed == 0) ? 1 : 0;                            // 00436766-6777
}
RE_REPLACE_SIG(0x00436530, CFortress_SimulateHexBuildTotalCost, "src/game/fortress.cpp", "b818200000");

// 0x00436780: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nDir,
// const CComponentDef *pDef, int32_t bBaseCostOnly), RET 0x10. Frame 0x202c
// (prologue "MOV EAX,0x202c" = sig b8 2c 20 00 00). The unit-build twin of
// 0x00436530, with the def's own cost triplet up front (0043678a-67b1) and no
// rebuildFlag4674 save/restore. After the bBaseCostOnly early exit (004367b2-67d0)
// the same budget/grid save dance (004367d1-684e), then the multi-pass placement
// simulation (0043684f-6adb):
// - pass 1 (00436878-69e7) walks the def's footprint records (rotIdx/rot-table
//   idiom identical to CFortress_CanPlaceUnitFootprint 00436260, NO bounds test as
//   in CFortress_BuildMissingHexesForUnitFootprint 004363f0); records whose flag
//   byte bit 0x40 is CLEAR are required land hexes: hexFlags bit 0x10000 CLEAR ->
//   passStatus = 8 (re-walk later), and if hexFlags4784[hx][hy] != 0 (00436906)
//   dry-run CFortress_ValidateHexAction(cell, 1, 0, 1, 0, 1): 6 deducts the hex
//   cost and CFortress_SetHexStateSilent(cell, 2) (0043693e-698c), 8 dry-runs the
//   bridge (0043698e-69d1; a 0 there sets bFailed and writes status record = 2),
// - pass 2 (004369e8-6acb) walks again for flag bit 0x40 SET records: hexFlags
//   bit 0x10000 SET -> bFailed + status = 2 (unit may not stand on existing land),
// - re-run while passStatus == 8 && bFailed == 0 (bridge hexes may have changed
//   the missing-hex verdict).
// Cost tail (00436adf-6b56): fActionCost46f4/f8/fc = (budget - remaining) +
// pDef->cost10/14/18 - the original keeps (budget - remaining) in ST0 until the
// FADD, so the pairs are computed in long double and rounded once at the store.
int __attribute__((thiscall)) CFortress_SimulateUnitPlacementTotalCost(CFortress *this_,
        const int32_t *pHex, int32_t nDir, const CComponentDef *pDef, int32_t bBaseCostOnly)
{
    this_->fActionCost46f4 = pDef->cost10;                    // 0043678a-67b1
    this_->fActionCost46f8 = pDef->cost14;
    this_->fActionCost46fc = pDef->cost18;
    if (bBaseCostOnly != 0) {                                 // 004367b2-67d0
        return 1;
    }

    float fSave1d68 = this_->f1d68;                           // 004367d1-67fe
    float fSave1d70 = this_->floatstone;
    float fSave1d6c = this_->f1d6c;
    uint32_t aSave5784[1024];                                 // 004367ff-6837
    uint32_t aSave4784[1024];
    for (int32_t i = 0; i < 1024; ++i) {
        aSave5784[i] = ((const uint32_t *)this_->hexFlags)[i];
        aSave4784[i] = ((const uint32_t *)this_->hexFlags4784)[i];
    }
    this_->f1d6c = g_fSimBudgetInit_53be30;                   // 00436838-684e
    this_->floatstone = g_fSimBudgetInit_53be30;
    this_->f1d68 = g_fSimBudgetInit_53be30;

    int32_t nOff = g_FootprintOffsetTable[pDef->footprintIdx34]; // MOVSX idiom (0x00436260)
    int32_t bFailed = 0;
    int32_t nPassStatus;
    do {                                                      // 0043684f-6adb
        nPassStatus = 6;
        const uint8_t *pFp = g_FootprintHexData + nOff * 2;
        int32_t nDirShift = nDir << 4;
        for (int32_t nRec = 0; *pFp != 0; ++nRec, pFp += 2) { // pass 1: land hexes
            uint8_t uPacked = pFp[-1];
            int32_t rotIdx = (((uPacked & 0x0F) - 8 + nDirShift) << 4)
                           + ((uPacked >> 4) - 8);
            int32_t dx = g_acFootprintRotX[rotIdx];
            int32_t dy = g_acFootprintRotY[rotIdx];
            if ((pHex[1] & 1) != 0 && (dy & 1) != 0) ++dx;
            int32_t cell[2];
            cell[0] = pHex[0] + dx;
            cell[1] = pHex[1] + dy;
            if ((*pFp & 0x40) == 0 &&
                (this_->hexFlags[cell[0]][cell[1]] & 0x10000u) == 0) {
                nPassStatus = 8;                              // 004368fc
                if (this_->hexFlags4784[cell[0]][cell[1]] != 0) {
                    int32_t nVal = CFortress_ValidateHexAction(this_, cell, 1, 0, 1, 0, 1);
                    if (nVal == 6) {                          // 0043693e-698c
                        // M140i-5: the 1998 accumulator chain rounds at EVERY store
                        // (x87expr 0043696a: [EBP+0x1d68] = ([EBP+0x1d68] - [EBP+0x46f4])
                        // via FLD/FSUB/FSTP dword, re-read by the next pass; 00436972 and
                        // 0043697e likewise for 0x1d70/0x1d6c). Plain `-=` let GCC keep the
                        // running value in ST0 (80-bit, no m32 round trips in the object).
                        this_->f1d68      = (float)((long double)this_->f1d68
                                                    - (long double)this_->fActionCost46f4);
                        this_->floatstone = (float)((long double)this_->floatstone
                                                    - (long double)this_->fActionCost46f8);
                        this_->f1d6c      = (float)((long double)this_->f1d6c
                                                    - (long double)this_->fActionCost46fc);
                        CFortress_SetHexStateSilent(this_, cell, 2);
                    } else if (nVal == 8) {                   // 0043698e-69d1
                        if (CFortress_SimulateBridgeHexBuildRecursive(this_, cell[0], cell[1]) == 0) {
                            bFailed = 1;
                            g_anFootprintHexStatus_5765a4[nRec] = 2;
                        }
                    }
                }
            }
        }
        pFp = g_FootprintHexData + nOff * 2;                  // 004369e8-6acb: pass 2
        for (int32_t nRec = 0; *pFp != 0; ++nRec, pFp += 2) {
            uint8_t uPacked = pFp[-1];
            int32_t rotIdx = (((uPacked & 0x0F) - 8 + nDirShift) << 4)
                           + ((uPacked >> 4) - 8);
            int32_t dx = g_acFootprintRotX[rotIdx];
            int32_t dy = g_acFootprintRotY[rotIdx];
            if ((pHex[1] & 1) != 0 && (dy & 1) != 0) ++dx;
            int32_t cell[2];
            cell[0] = pHex[0] + dx;
            cell[1] = pHex[1] + dy;
            if ((*pFp & 0x40) != 0 &&
                (this_->hexFlags[cell[0]][cell[1]] & 0x10000u) != 0) {
                bFailed = 1;
                g_anFootprintHexStatus_5765a4[nRec] = 2;
            }
        }
    } while (nPassStatus != 6 && bFailed == 0);

    this_->fActionCost46f4 = (float)((long double)g_fSimBudgetInit_53be30
                                     - (long double)this_->f1d68 + (long double)pDef->cost10);
    this_->fActionCost46f8 = (float)((long double)g_fSimBudgetInit_53be30
                                     - (long double)this_->floatstone + (long double)pDef->cost14);
    this_->fActionCost46fc = (float)((long double)g_fSimBudgetInit_53be30
                                     - (long double)this_->f1d6c + (long double)pDef->cost18);
    this_->f1d68 = fSave1d68;                                 // 00436b3e-6b56
    this_->floatstone = fSave1d70;
    this_->f1d6c = fSave1d6c;
    for (int32_t i = 0; i < 1024; ++i) {                      // 00436b57-6b8e
        ((uint32_t *)this_->hexFlags)[i] = aSave5784[i];
        ((uint32_t *)this_->hexFlags4784)[i] = aSave4784[i];
    }
    return (bFailed == 0) ? 1 : 0;                            // 00436b8f-6ba4
}
RE_REPLACE_SIG(0x00436780, CFortress_SimulateUnitPlacementTotalCost, "src/game/fortress.cpp", "b82c200000");

// ================= P097b (I111 chunk 1 cont.): bridge/hole-fill dry runs =================
// 0x00436bb0 CFortress_SimulateBridgeHexBuildRecursive and 0x00436f80
// CFortress_SimulateHoleFillHexBuild - prepared by AI Studio (P097b_prep),
// marked NOT TESTABLE there (they walk live CFortress state and call complex
// fortress methods), so BOTH bodies were re-read from the asm IN FULL THIS
// SESSION (asm.py 0x00436bb0 / 0x00436f80; per-line citations below are from
// those dumps). Label: asm-checked.
//
// Deviation from the prep found in the asm: the distance gate is
// FLD *boundaryRadius_c4 (0xc4) / FCOMP dword [EBX*4 + 0x5bc4f0] / FNSTSW /
// TEST AH,0x1 / JNZ-skip (00436c41-6c55 and 00437019-702d) = C0-style compare,
// so an UNORDERED pair SKIPS the hex; the prep's C test `!(*r < dist)` proceeds
// on NaN. Rebuilt with the repo helper x87_c0 (x87.h: "a < b or unordered").
// Otherwise the prep matched: the six- neighbour switch, the (0,31) bounds
// gates (00436c1c-6c36), ValidateHexAction(pair,1,0,1,0,1) (00436c7e-6c8f),
// the set-bit -> six-neighbour-mask -> clear-bit dance on the ORIGINAL cell
// pointer (00436c9d-6cb2 / 6e90-6e9b), the 6-bit mask built per neighbour with
// its own bounds test (dirs 0,1,2,4,5 via CFortress_StepHexInDirection; dir 3
// inline (nbX+1,nbY) via CFortress_IsHexOccupied, 00436dc1-6de8), the
// topology gate (00436ea4-6eb8: proceed unless (uTopo&0x80)!=0 && (uTopo&0x100)==0),
// the deduct-then-SetHexStateSilent(pair,2) build (00436eba-6f06, interleaved
// like the asm: 1d68 first, LEA/PUSH for SetHexStateSilent before the other
// two FSUBs - not observable), and the do{for dir<6}while(builtAny) rescan
// (00436f24-6f3e). On Validate != 6: status 8 calls the hole-fill (arg order
// PUSH nby, nbx, hexY, hexX -> RET 0x10; on THIS path EBP still holds hexX, the
// cell-pointer LEA at 00436caa belongs to the ==6 path only) and any other
// status returns 0 (00436f08-6f22).

// 0x00436bb0: __thiscall(CFortress *this_, int32_t hexX, int32_t hexY), RET 8.
// Dry-run helper: repeatedly builds every reachable neighbour bridge hex of
// (hexX,hexY) on the temporary simulation grids (deducting fActionCost46f4/f8/fc
// from f1d68/floatstone/f1d6c and marking cells via CFortress_SetHexStateSilent
// ..,2) until a full 6-dir pass builds nothing new; enclosed-hole neighbours go
// through CFortress_SimulateHoleFillHexBuild. Returns 0 the first time a
// neighbour validation fails unrecoverably.
int __attribute__((thiscall)) CFortress_SimulateBridgeHexBuildRecursive(CFortress *this_,
        int32_t hexX, int32_t hexY)
{
    int32_t bBuiltAny;
    do {                                                     // 00436bbd / 00436f3e
        bBuiltAny = 0;
        for (int32_t dir = 0; dir < 6; ++dir) {              // 00436bc7-6f30 switch
            int32_t dx = 0, dy = 0;                          //   table 0x00436f60
            int32_t yOdd = hexY & 1;                         // TEST BL,1 idiom
            switch (dir) {
            case 0: dx = -1; break;                          // 00436bf7
            case 1:                                          // 00436bd7
                dy = -1; if (yOdd == 0) dx = -1; break;
            case 2:                                          // 00436be4
                dy = -1; if (yOdd != 0) dx = 1; break;
            case 3: dx = 1; break;                           // 00436c05
            case 4:                                          // 00436bee
                dy = 1; if (yOdd == 0) dx = -1; break;
            case 5:                                          // 00436bfc
                dy = 1; if (yOdd != 0) dx = 1; break;
            }
            int32_t nbX = hexX + dx, nbY = hexY + dy;        // 00436c0e-6c18
            if (nbX < 0 || nbX >= 32 || nbY < 0 || nbY >= 32)// 00436c1c-6c36
                continue;
            if (x87_c0((ld)*this_->boundaryRadius_c4,       // 00436c41-6c55 FCOMP
                       (ld)g_afHexCenterDistGrid_5bc4f0[nbX][nbY]))
                continue;                                   //   C0: radius < dist or unordered
            if ((this_->hexFlags[nbX][nbY] & 0x10000u) != 0)// 00436c5b-6c69 exists
                continue;
            if (this_->hexFlags4784[nbX][nbY] == 0)         // 00436c6f-6c78 terrain
                continue;
            int32_t nb[2] = { nbX, nbY };
            int32_t nVal = CFortress_ValidateHexAction(this_, nb, 1, 0, 1, 0, 1);
            if (nVal == 6) {                                // 00436c97 -> 6c9d
                uint32_t *pOrig = &this_->hexFlags[hexX][hexY];
                *pOrig |= 0x10000u;                         // 00436ca2-6cb2 trial
                int32_t s0, s1, s2, s4, s5;
                int32_t st0[2] = { nbX, nbY };
                CFortress_StepHexInDirection(this_, 0, st0); // 00436cb5-6d02
                s0 = (st0[0] >= 0 && st0[0] < 32 && st0[1] >= 0 && st0[1] < 32 &&
                      (this_->hexFlags[st0[0]][st0[1]] & 0x10000u) != 0);
                int32_t st1[2] = { nbX, nbY };
                CFortress_StepHexInDirection(this_, 1, st1); // 00436d04-6d64
                s1 = (st1[0] >= 0 && st1[0] < 32 && st1[1] >= 0 && st1[1] < 32 &&
                      (this_->hexFlags[st1[0]][st1[1]] & 0x10000u) != 0);
                int32_t st2[2] = { nbX, nbY };
                CFortress_StepHexInDirection(this_, 2, st2); // 00436d66-6dbf
                s2 = (st2[0] >= 0 && st2[0] < 32 && st2[1] >= 0 && st2[1] < 32 &&
                      (this_->hexFlags[st2[0]][st2[1]] & 0x10000u) != 0);
                int32_t st3[2] = { nbX + 1, nbY };          // 00436dc1-6dd1 (slots re-counted with
                int32_t s3 = CFortress_IsHexOccupied(this_, st3); // the 00436bb0-6bbb prologue THIS
                                                            // session): base EDX = E-0x8; nbX/nbY go
                                                            // to E-0x8/E-0x4, then PUSH EDX shifts
                                                            // ESP and MOV [ESP+0x4c] lands on E-0x8
                                                            // again = nbX+1. Pair = { nbX+1, nbY }.
                int32_t st4[2] = { nbX, nbY };
                CFortress_StepHexInDirection(this_, 4, st4); // 00436dea-6e43
                s4 = (st4[0] >= 0 && st4[0] < 32 && st4[1] >= 0 && st4[1] < 32 &&
                      (this_->hexFlags[st4[0]][st4[1]] & 0x10000u) != 0);
                int32_t st5[2] = { nbX, nbY };
                CFortress_StepHexInDirection(this_, 5, st5); // 00436e45-6e99
                s5 = (st5[0] >= 0 && st5[0] < 32 && st5[1] >= 0 && st5[1] < 32 &&
                      (this_->hexFlags[st5[0]][st5[1]] & 0x10000u) != 0);
                *pOrig &= ~0x10000u;                        // 00436e90-6e9b un-trial
                uint32_t uMask = (uint32_t)(s0 | (s1 << 1) | (s2 << 2) |
                                           (s3 << 3) | (s4 << 4) | (s5 << 5));
                uint16_t uTopo = g_auHexTopologyTable_546358[uMask]; // 00436ea4-6eb8
                if ((uTopo & 0x80u) != 0 && (uTopo & 0x100u) == 0)
                    continue;                               // -> 00436f24 next dir
                this_->f1d68      -= this_->fActionCost46f4; // 00436eba-6ef3
                this_->floatstone -= this_->fActionCost46f8;
                this_->f1d6c      -= this_->fActionCost46fc;
                CFortress_SetHexStateSilent(this_, nb, 2);  // 00436ec6-6ef9
                bBuiltAny = 1;                              // 00436efe
            } else {                                        // 00436f08
                if (nVal != 8)
                    return 0;
                if (CFortress_SimulateHoleFillHexBuild(this_, hexX, hexY, nbX, nbY) == 0)
                    return 0;
            }
        }
    } while (bBuiltAny != 0);
    return 1;                                               // 00436f4f
}
RE_REPLACE_SIG(0x00436bb0, CFortress_SimulateBridgeHexBuildRecursive, "src/game/fortress.cpp", "83ec40538b");

// 0x00436f80: __thiscall(CFortress *this_, int32_t origX, int32_t origY,
// int32_t bridgeX, int32_t bridgeY), RET 0x10 (arg mapping pinned by the call at
// 00436f15-6f1b: PUSH nby, nbx, hexY, hexX; and by the body: arg1/arg2 are the
// ORIGINAL (x,y) VALUES - the LEA cell-pointer form of EBP at 00436caa belongs to
// the ==6 path of the caller only). Dry run for enclosed-hole fills: for each
// neighbour of the bridge hex that is empty, out-of-... (see per-line notes);
// returns 0 when a fill validation returns 2, 1 otherwise.
int __attribute__((thiscall)) CFortress_SimulateHoleFillHexBuild(CFortress *this_,
        int32_t origX, int32_t origY, int32_t bridgeX, int32_t bridgeY)
{
    for (int32_t dir = 0; dir < 6; ++dir) {                  // 00436f8b-6f9c, table
        int32_t dx = 0, dy = 0;                              //   0x004371f4
        int32_t yOdd = bridgeY & 1;                          // TEST [E+0x10]b,1
        switch (dir) {
        case 0: dx = -1; break;                              // 00436fc4
        case 1:                                              // 00436fa5
            dy = -1; if (yOdd == 0) dx = -1; break;
        case 2:                                              // 00436faa
            dy = -1; if (yOdd != 0) dx = 1; break;
        case 3: dx = 1; break;                               // 00436fd6
        case 4:                                              // 00436fb8
            dy = 1; if (yOdd == 0) dx = -1; break;
        case 5:                                              // 00436fc9
            dy = 1; if (yOdd != 0) dx = 1; break;
        }
        int32_t nbX = bridgeX + dx, nbY = bridgeY + dy;      // 00436fdb-6fed
        if (nbX < 0 || nbX >= 32 || nbY < 0 || nbY >= 32)    // 00436ff1-700b
            continue;
        if (x87_c0((ld)*this_->boundaryRadius_c4,           // 00437019-702d FCOMP
                   (ld)g_afHexCenterDistGrid_5bc4f0[nbX][nbY]))
            continue;                                       //   C0 again
        if ((this_->hexFlags[nbX][nbY] & 0x10000u) != 0)    // 00437033-703e exists
            continue;
        if (nbX == origX && nbY == origY)                   // 00437044-7050 back-
            continue;                                       //   neighbour skip
        for (int32_t x = 0; x < 32; ++x)                    // 00437056-7078: clear
            for (int32_t y = 0; y < 32; ++y)                //   the 0x20000 fill
                this_->hexFlags[x][y] &= ~0x20000u;         //   marker everywhere
        uint32_t *pBridge = &this_->hexFlags[bridgeX][bridgeY];
        uint32_t *pOrig = &this_->hexFlags[origX][origY];
        *pBridge |= 0x10000u;                               // 0043707a-70b7 trial
        *pOrig |= 0x10000u;
        int32_t nb[2] = { nbX, nbY };
        CFortress_FloodFillHexGrid(this_, nb, 1);           // 004370ba-70c1 mode 1
        *pBridge &= ~0x10000u;                              // 004370c6-70d9
        *pOrig &= ~0x10000u;
        if ((this_->hexFlags[0][0] & 0x20000u) != 0)        // 004370dc-70e7: cell
            continue;                                       //   (0,0) reached = open
        int32_t bBuiltAny;                                  //   region, skip fill
        do {                                                // 004370ed-71c1
            bBuiltAny = 0;
            // Visit order matters: the first Validate == 2 EXITS the scan (00437191-94),
            // so the set of hexes built before it depends on order. Asm: OUTER loop steps
            // the +4 dimension (COL: INC EBX/ADD EDI,4 at 004371aa-ab), INNER steps the
            // +0x80 dimension (ROW: INC EBP/ADD EDI,0x80 at 00437196-97); Validate pair =
            // {EBP(row), EBX(col)} at 00437128-2c. (Self-test 2026-11-12 FAIL 0x00436f80
            // case 18: the old loop was row-outer.)
            for (int32_t col = 0; col < 32; ++col) {        // outer coord (+4 step)
                for (int32_t row = 0; row < 32; ++row) {    // inner coord (0x80 step)
                    if ((this_->hexFlags[row][col] & 0x20000u) == 0)
                        continue;                           // 00437101
                    if (this_->hexFlags4784[row][col] == 0) // 0043710d [EDI-0x1000]
                        continue;
                    int32_t cell[2] = { row, col };         // 00437128-712c pair
                    int32_t nVal = CFortress_ValidateHexAction(this_, cell, 1, 0, 1, 0, 1);
                    if (nVal == 6) {                        // 0043713a-718d
                        this_->f1d68      -= this_->fActionCost46f4;
                        this_->floatstone -= this_->fActionCost46f8;
                        this_->f1d6c      -= this_->fActionCost46fc;
                        CFortress_SetHexStateSilent(this_, cell, 2);
                        bBuiltAny = 1;
                        this_->hexFlags[row][col] &= ~0x20000u; // 0043717e-718d AFTER
                    } else if (nVal == 2) {                 //   the call
                        return 0;                           // 00437191-7194
                    }                                       // other vals: 00437196 next
                }
            }
        } while (bBuiltAny != 0);
    }
    return 1;                                               // 004371d9
}
RE_REPLACE_SIG(0x00436f80, CFortress_SimulateHoleFillHexBuild, "src/game/fortress.cpp", "83ec1c5355");

// ================= P097d (I111 chunk 2, s111): neighbour probes + swept collision box
// Shared new types went to component.h (SAngleInterval, SSweptCollisionBox2D) -
// the preps' local CFortress/CFortressComponent/SUnitBlueprintType copies REJECTED;
// component.h layouts and the P096j dword-cast field pattern used throughout.

// 0x004378b0: __thiscall(CFortress *this_, const int32_t *pHex), RET 0x4 (P097d).
// 1 when any of the six neighbour cells has hexFlags(+0x5784) bit 0x10000 (hex
// exists). The direction switch is the same row-parity table as the P096g body
// (fortress.cpp UpdateHexAndNeighborsTopology); the flat index ((col+dCol)<<5) +
// row+dRow is 00437909-00437910 and the probe 00437912. NO bounds check in the
// original (unlike IsHexOccupied). SELF-TESTED session 111.
int __attribute__((thiscall)) CFortress_HasAnyOccupiedNeighborHex(CFortress *this_,
                                                                  const int32_t *pHex)
{
    int32_t col = pHex[0];                                       // 004378b7
    int32_t row = pHex[1];                                       // 004378bb

    for (uint32_t dir = 0; (int32_t)dir < 6; ++dir) {            // 004378bd
        int32_t dCol = 0;
        int32_t dRow = 0;
        switch (dir) {
        case 0: dCol = -1; break;                                // 00437906
        case 1: dRow = -1; if ((row & 1) == 0) { dCol = -1; } break; // 004378d4
        case 2: dRow = -1; if ((row & 1) != 0) { dCol =  1; } break; // 004378de
        case 3: dCol =  1; break;                                // 004378f6
        case 4: dRow =  1; if ((row & 1) != 0) { dCol =  1; } break; // 004378ed
        case 5: dRow =  1; if ((row & 1) == 0) { dCol = -1; } break; // 004378fd
        default: break;
        }
        int32_t idx = ((dCol + col) << 5) + dRow + row;          // 00437909-00437910
        if ((this_->hexFlags[idx >> 5][idx & 31] & 0x10000u) != 0)  // 00437912
            return 1;
    }
    return 0;                                                    // 00437921
}
RE_REPLACE_SIG(0x004378b0, CFortress_HasAnyOccupiedNeighborHex, "fortress.cpp", "8b44240453");

// 0x00437950: __thiscall(CFortress *this_, const int32_t *pHex), RET 0x4 (P097d).
// 1 when any neighbour cell has hexFlags bit 0x10000 AND a non-null component
// entry in hexGrid(+0x2d88). Same parity switch (004379a6/7974/797e/7996/798d/
// 799d), combined test 004379b2-004379c4, index 004379a9-004379b0. SELF-TESTED
// session 111.
int __attribute__((thiscall)) CFortress_HasAnyComponentNeighborHex(CFortress *this_,
                                                                  const int32_t *pHex)
{
    int32_t col = pHex[0];                                       // 00437957
    int32_t row = pHex[1];                                       // 0043795b

    for (uint32_t dir = 0; (int32_t)dir < 6; ++dir) {            // 0043795d
        int32_t dCol = 0;
        int32_t dRow = 0;
        switch (dir) {
        case 0: dCol = -1; break;                                // 004379a6
        case 1: dRow = -1; if ((row & 1) == 0) { dCol = -1; } break; // 00437974
        case 2: dRow = -1; if ((row & 1) != 0) { dCol =  1; } break; // 0043797e
        case 3: dCol =  1; break;                                // 00437996
        case 4: dRow =  1; if ((row & 1) != 0) { dCol =  1; } break; // 0043798d
        case 5: dRow =  1; if ((row & 1) == 0) { dCol = -1; } break; // 0043799d
        default: break;
        }
        int32_t idx = ((dCol + col) << 5) + dRow + row;          // 004379a9-004379b0
        if ((this_->hexFlags[idx >> 5][idx & 31] & 0x10000u) != 0 &&  // 004379b2
            this_->hexGrid[idx >> 5][idx & 31] != 0) {                // 004379bc-004379c4
            return 1;
        }
    }
    return 0;                                                    // 004379cc
}
RE_REPLACE_SIG(0x00437950, CFortress_HasAnyComponentNeighborHex, "fortress.cpp", "8b44240453");

// 0x00437a00: __thiscall(CFortress *this_, float fLookaheadTime, float fRadiusScale,
// SSweptCollisionBox2D *outBox), RET 0xC (P097d). Swept 2D collision box: the
// movement segment pos -> pos+vel*t thickened by radius*scale, perpendicular to
// the travel direction (or perpendicular to heading when the segment is empty,
// via FastMath_Cos), plus the AABB min/max over the four corners (init +/-.
// 50000.0f 00437b2c-00437b3e). SELF-TESTED session 111; the prep's plain-FLOAT
// arithmetic FAILED the differential (1 ULP at afCorners[0][0], case 0) - the
// body replays the x87 chain (long double = ST registers kept 80-bit; every
// FLD/FST/FSTP mem operand rounds to float once, memory is float):
//   endX = FADD[slot posX] of FMUL[slot arg1] (00437a06-1e), FST float copies
//   to E-0x18/E-0x10 (00437a3a/40) while endX/endZ stay extended;
//   dx = FSUB [E-0xc]=float(posX) -> EXTENDED (00437a4a); FST dx to slot E+0x4
//   and dz to E-0x2c (00437a62/68) but the FMULs at 00437a6e/74 multiply
//   EXTENDED dx/dz by their FLOAT slot copies;
//   scaledRadius = float(r*s) stored at slot E+0x8 (FSTP 00437a8e);
//   dist = FSQRT of the extended sum (00437a80-82), NEVER rounded;
//   gate: FCOMP [0x0053bd3c] + TEST AH,0x40 JNZ (00437a88-97) -> the heading
//   branch is taken when dist == 0 OR UNORDERED (prep's `!=` sent NaN the wrong
//   way); scaled path FDIVR float-slot / EXTENDED dist (00437a99).
void __attribute__((thiscall)) CFortress_BuildSweptCollisionBox2D(CFortress *this_,
        float fLookaheadTime, float fRadiusScale, SSweptCollisionBox2D *outBox)
{
    long double endXe = (long double)this_->velX23c * (long double)fLookaheadTime
                        + (long double)this_->posX;              // 00437a06-00437a1e
    long double endZe = (long double)this_->velZ240 * (long double)fLookaheadTime
                        + (long double)this_->posZ;              // 00437a28-00437a2c
    float endXf = (float)endXe;                                  // FST [E-0x18] 00437a3a
    float endZf = (float)endZe;                                  // FST [E-0x10] 00437a40

    long double dxe = endXe - (long double)this_->posX;          // FSUB [E-0xc] 00437a4a
    long double dze = endZe - (long double)this_->posZ;          // FSUB [E-0x4] 00437a56
    float dxf = (float)dxe;                                      // FST [E+0x4] 00437a62
    float dzf = (float)dze;                                      // FST [E-0x2c] 00437a68

    float scaledRadius = this_->radius * fRadiusScale;           // FSTP [E+0x8] 00437a8e
    long double dist = x87_fsqrt(dxe * (long double)dxf
                                 + dze * (long double)dzf);      // FMUL/FADDP/FSQRT a7a-82

    float dirX;
    float dirZ;
    if (dist == dist && dist != 0.0L) {                          // FCOMP/TEST AH,0x40
                                                                 // JNZ 00437a88-00437a97
        long double inv = (long double)scaledRadius / dist;      // FDIVR slot/EXT 00437a99
        dirX = (float)(inv * (long double)dxf);                  // FMUL slot 00437a9f
        dirZ = (float)(inv * (long double)dzf);                  // FMUL slot 00437aa5
    } else {
        // 00437ab1-00437af0: no travel (or NaN dist) - perpendicular to heading.
        // pi*0.5 is exact in float; FastMath_Cos gets float(heading - piHalf)
        // (FSTP [E-0x34] 00437aca). The FIRST return is FSTP'd to a FLOAT slot
        // [E-0x28] (00437ad8) and read back from the slot at 00437ae7
        // (x87expr: slot[E-0x24] = slot[E+0x8] * slot[E-0x28]); the SECOND return
        // is used UNROUNDED (00437af4: slot[E-0x1c] = ret_00437aeb * slot[E+0x8]).
        // volatile float forces the slot round (127i-4 0x0049a390 precedent: GCC
        // otherwise keeps the callee's 80-bit ST0, which only matches while the
        // callee returns float-representable values).
        float ang = this_->heading - g_fPi_53bd28 * g_fHalf_53bd34;
        volatile float cosAng = FastMath_Cos(ang);
        dirX = scaledRadius * cosAng;                            // FMUL [E-0x28] 00437ae7
        dirZ = FastMath_Cos(this_->heading) * scaledRadius;      // FMUL [E+0x8] 00437af4
    }


    long double smdXe = (long double)this_->posX - (long double)dirX;  // FSUB [E-0x24] 00437b00
    long double smdZe = (long double)this_->posZ - (long double)dirZ;  // FSUB [E-0x1c] 00437b06
    float dirSum = dirZ + dirX;                                  // FADD 00437b0e, FSTP [E+0x8] 00437b83

    outBox->fMinZ = 50000.0f;                                    // MOV [ECX+0x2c] 00437b38
    outBox->fMinX = 50000.0f;                                    // MOV [ECX+0x28] 00437b3b
    outBox->afCorners[0][0] = (float)(smdXe - (long double)dirZ);// FSTP [ECX] 00437b3e
    outBox->fMaxZ = -50000.0f;                                   // MOV [ECX+0x34] 00437b51
    outBox->fMaxX = -50000.0f;                                   // MOV [ECX+0x30] 00437b54
    outBox->afCorners[0][1] = (float)((long double)dirX + smdZe);// FSTP [ECX+0x4] 00437b57
    outBox->afCorners[1][0] = (float)(                           // FADD endXf-slot 00437b5c /
        (long double)dirX + (long double)endXf                   // FSUB dirZf 00437b60,
        - (long double)dirZ);                                    // FSTP [ECX+0x8] 00437b64
    outBox->afCorners[1][1] = (float)(
        (long double)endZf + (long double)dirSum);               // FADD 00437b89, FSTP [ECX+0xc] 00437b93
    outBox->afCorners[2][0] = (float)(
        (long double)endXf + (long double)dirSum);               // FADD 00437b9c, FSTP [ECX+0x10] 00437ba0
    // corner[2][1]: dZe = dirZf+endZf (FADD [E-0x10] 00437b71) survives on the
    // stack through the half/center chain; FSUB dirXf at 00437ba5, ONE round
    // at FSTP [ECX+0x14] 00437bc3.
    outBox->afCorners[2][1] = (float)(
        (long double)dirZ + (long double)endZf - (long double)dirX);
    // corner[3][0]: dirZf + FLOAT-rounded smdX (FST [E+0x4] 00437b20 -> FADD
    // 00437bab), TWO roundings; corner[3][1]: (posZf - dirZf) - dirXf, ONE
    // round (FSUB 00437bb1, FSTP [ECX+0x1c] 00437bcb).
    float smdXf = this_->posX - dirX;                            // FST [E+0x4] 00437b20
    outBox->afCorners[3][0] = dirZ + smdXf;                      // FADD 00437bab, FSTP [ECX+0x18] 00437bc8
    outBox->afCorners[3][1] = (float)(smdZe - (long double)dirX);
    // centers: dxf and dzf FLOAT slot copies (FLD 00437b12/00437b16) × 0.5f
    // (FMUL [0x0053bd34] 00437b69/00437b77) + startX/startZ FLOAT slots (FADD
    // [E-0xc] 00437bb7 / [E-0x4] 00437bbd), FSTP [ECX+0x20]/[ECX+0x24].
    outBox->fCenterX = dxf * 0.5f + this_->posX;
    outBox->fCenterZ = dzf * 0.5f + this_->posZ;

    // Min/max walk 00437bd8-00437c24 (EDX walks corners stride 8, ESI = 4 down):
    // FCOMP with the NEW corner in ST0; min updates on TEST AH,0x1 (C0: new < cur
    // or unordered); max updates on TEST AH,0x41 NOT set (new > cur STRICTLY -
    // NaN keeps the current bound, unlike C's `>`).
    const float *pCorner = &outBox->afCorners[0][0];
    for (int i = 0; i < 4; ++i) {
        if (x87_c0(pCorner[0], outBox->fMinX)) { outBox->fMinX = pCorner[0]; }
        if (!x87_c0c3(pCorner[0], outBox->fMaxX)) { outBox->fMaxX = pCorner[0]; }
        if (x87_c0(pCorner[1], outBox->fMinZ)) { outBox->fMinZ = pCorner[1]; }
        if (!x87_c0c3(pCorner[1], outBox->fMaxZ)) { outBox->fMaxZ = pCorner[1]; }
        pCorner += 2;
    }
}
RE_REPLACE_SIG(0x00437a00, CFortress_BuildSweptCollisionBox2D, "fortress.cpp", "83ec2c568b");

// ---- I111 chunk 3 (P097e + P097f, s112): the two "other object" avoidance scans ----
// Shapes pinned by the caller 0x00437c30 asm (s111): all four scan callees are
// thiscall with (SAngleInterval *intervals, int32_t nMode); the three scanners
// return the triggered flag in EAX (stores at 00437c84/00437ca2/00437cc0) and
// 0x00439260 consumes the interval array (no ADD ESP after any CALL -> RET 0x8).
// Canonical names = the live Ghidra project (renamed by the V097 review; checked
// with get_function_by_address THIS session):
//   0x00437d00 CFortress_CheckProjectileHazardAvoidance      (built below, P097e)
//   0x00438250 CFortress_CheckFortressAvoidance              (built below, P007f)
//   0x004387d0 CFortress_CheckTerrainAvoidanceAndCollision   (built below, P097g s113)
//   0x00438ea0 CTerrainObstacle_ClipEdgesAgainstSweptBox     (built below, P097h s113)
//   0x00439260 CFortress_ApplyAvoidanceSteeringOverride     (built below, P097i s114)
//   0x004396c0 AngleIntervalList_SubtractWedge              (built below, P097i s114)
// The RE_FUNC macros for 0x004387d0 (removed s113) and 0x00439260/0x004396c0
// (removed s114: definitions in the I111 chunk-5 block below) no longer live here,
// so every scan caller and 00437c7f (CFortress_UpdateObstacleAvoidanceSteering
// 0x00437c30) bind to the real bodies directly. SubtractWedge ABI (from the old
// macro comment, s112 asm): __thiscall ECX = this_ fortress (MOV ECX,ESI
// 004387ad / 004381b0 / 00438208 / 00438229), stack (start, sweep, interval
// array) - the sweep is FSTP'd straight into the argument slot (00438791 /
// 004387a9 / 004381b6 / 00438204 / 00438219 / 0043822f) - and RET 0xC (three
// stack args, callee-cleaned: no ADD ESP follows).

// Tuning floats of both scans: all ZERO in the image (runtime-set; Ghidra
// read_memory 0x00589ab8 len 64 THIS session), addresses are the FLD/FCOMP/FMUL
// operands of the two bodies (asm 0x00438250 dumped THIS session; 0x00437d00 by
// P097e_prep + the differential self-test).
// Terrain-scan tuning (same 0x00589ab8.. read above: also zero in the image, runtime-set;
// operands of the 0x004387d0 body - the st_fortress.cpp differential writes them).
                                                                             // CollisionBox2D arg
// Wedge half-widths added/subtracted from the heading (FSUB/FADD pairs
// 0043872a-00438742 in 0x00438250 and 0043814d-00438165 in 0x00437d00, THIS session).
// Constants checked by Ghidra read_memory 0x0053bde0/0x0053be20 THIS session:
// 0x0053bdf0 = -2.0f (FMUL -> -2*pi at 00438779/0043819c), 0x0053be38 = DOUBLE 0.5
// (FMUL qword with pi at 0043868a/004386cc -> the pi/2 comparison threshold keeps
// its extra double->80-bit rounding; pi/0.5f at 0x0053be34 is a separate 0.0f slot).
// g_fPi_53bd28, g_fZero_53bd3c and g_fOne_53bd80 are defined further up in this file.
// 32-entry turn-direction table, .rdata (Ghidra read_memory 0x00546450 THIS session:
// 00 00 01 00 01 00 00 00 | 00 01 01 01 01 01 00 01 | 00 00 00 00 01 00 00 00 |
// 01 01 01 01 01 01 00 01); both scans index it with their 5-bit dirFlags
// (MOV AL,[EDI+0x546450] 00438718 / 0043813b).
#define g_aAvoidTurnDir_546450 ((const uint8_t *)(uintptr_t)0x00546450u)

// ==================== I111 chunk 5 (s114, P097i): avoidance steering ====================
// Thrust-angle thresholds of CFortress_ApplyAvoidanceSteeringOverride 0x00439260
// (00439260-0043928e picks one by bMode; ZERO in the image like the tuning block
// above, runtime-set .data).
// The AngleDeltaRadians result is REGISTER-resident at 00439577 (never spilled to
// a float slot between CALL and the FCOMP chain) - the same register/spill split as
// the FastMath_Atan2 vs FastMath_Atan2_ld macros; the threshold comparison and sign
// tests below therefore run at 80-bit and reproduce no rounding step.
#define FastMath_AngleDeltaRadians_ld                                                      \
    RE_FUNC(ld (__attribute__((stdcall)) *)(float a, float b), 0x004adb20) // RET 8

// 0x00439260: __thiscall(CFortress *this_, SAngleInterval *intervals, int32_t bMode),
// RET 0x8 (no ADD ESP after the CALL at 00437ceb, s112). Consumes the wedge list the
// three avoidance scans built: when the fortress's desired heading (+0x220) lies in
// an open interval - and for bMode != 0 also the actual MOVE heading (heading, or
// heading+pi when driving backwards, f250 < 0) - the steering override installed in
// an earlier pass is UNDONE (restore thrust +0x2b4/turn +0x2a8 from the saved pair
// +0x1bdc/+0x1be0, decrement the nesting counter +0x1bd8). Otherwise the override is
// (re)installed: the first activation saves the thrust command and zeroes the turn
// command; the chosen interval edge nearest the move heading (minAngleDist scan,
// slot kept as float and compared in 80-bit) becomes the target of one
// AngleDeltaRadians, |delta| vs the threshold selects thrust 1/2 (2 when reversing),
// the delta SIGN selects turn 1/2. When bCurrentHeadingOpen, only the saved turn
// command is restored and thrust goes to 1 (2 when reversing). g_574b48 draws every
// open wedge and the chosen arc through the rebuilt Wireframe3D adders (centre = the
// posX/posZ float pair; open-wedge colour 0x0057695f, chosen-arc colour 0x0057695b).
// P097i_prep; audit OK; SELF-TESTED 300 cases.
void __attribute__((thiscall)) CFortress_ApplyAvoidanceSteeringOverride(
    CFortress *this_, SAngleInterval *intervals, int32_t bMode)
{
    int32_t bDesiredOpen = 0;      // desired heading inside an open interval
    int32_t bAnyOpen = 0;          // any active interval seen
    int32_t bCurOpen = 0;          // move heading inside an open interval
    float thrustThreshold = (bMode != 0) ? g_fSteerThrustAngleAlt_589ad8
                                         : g_fSteerThrustAngleDef_589ae0;
    // 0043928e-004392a2: FLD pi; FADD ST0,ST0; FSTP dword [ESP+0x14]
    volatile float minAngleDist = (float)((ld)g_fPi_53bd28 + (ld)g_fPi_53bd28);
    // bestTargetAngle is only read on the bCurOpen==0 path, which every branch
    // reaching it has written; fixed 0.0f init per the repo no-uninitialised rule.
    float bestTargetAngle = 0.0f;
    float moveHeading = 0.0f;

    SAngleInterval *pCur = intervals;
    for (int32_t i = 0; i < 0x20; ++i, ++pCur) {          // 004394c8-004394d4
        if (pCur->nActive == 0)
            continue;                                     // 004392a6-004392ab
        if (g_574b48 != 0) {                              // 004392b1-004392eb
            volatile float arcEnd =
                (float)((ld)pCur->fStartAngle + (ld)pCur->fSpanAngle);
            Wireframe3D_AddPolarArcSector(&this_->posX, g_uColor5_57695f,
                                          pCur->fStartAngle, arcEnd, 20.0f, 40.0f);
        }
        bAnyOpen = 1;                                     // 004392eb-00439303
        float startA = pCur->fStartAngle;
        float endA = (float)((ld)pCur->fSpanAngle + (ld)pCur->fStartAngle);
        FastMath_NormalizeAngleRadians(&endA);
        moveHeading = this_->heading;                     // 00439308-00439337
        // 0043930e FCOMP 0.0 / 00439320 TEST AH,0x1 (C0 = LT-or-NaN) / JZ skip:
        // a NaN f250 DOES add pi (M144-4).
        if (x87_c0((ld)this_->f250, (ld)g_fZero_53bd3c))
            moveHeading = (float)((ld)moveHeading + (ld)g_fPi_53bd28);
        FastMath_NormalizeAngleRadians(&moveHeading);

        // 0043933c FLD startA / 00439340 FCOMP endA (compare#1) / 00439344 FLD
        // f220 / 0043934c FCOMP startA (compare#2) / 0043934a+00439353 FNSTSW /
        // 00439350 TEST AH,0x41 (compare#1) + 00439355 JNZ: the WRAP arm is the
        // strictly ordered startA > endA (NaN goes to the else arm, like C `>`).
        if ((ld)startA > (ld)endA) {                      // 0043933c-00439355 wrap
            // 0043935b TEST AH,0x1 on compare#2 = C0 ONLY: f220 >= startA
            // (equal included) sets the bit; else 00439360-6c tests
            // f220 < endA-or-NaN (M144-4: the row's NaN arm reaches this pair,
            // the old C `<`-chain sent a NaN f220 into the open side).
            if (!x87_c0((ld)this_->f220, (ld)startA) || x87_c0((ld)this_->f220, (ld)endA))
                bDesiredOpen = 1;                         // 0043935b-00439371
            // 0043937a FCOMP startA / 00439380 TEST AH,0x1 (C0 only) + JZ -> the
            // bCurOpen side on f220.. moveHeading >= startA (equal included); else
            // 00439389-96 TEST AH,0x41 = moveHeading <= endA OR unordered. A NaN
            // moveHeading ends open either way (both terms' C0/C3 masks).
            if (!x87_c0((ld)moveHeading, (ld)startA) || x87_c0c3((ld)moveHeading, (ld)endA)) {
                bCurOpen = 1;                             // 00439376-00439396
            } else {
                ld dStart = (ld)startA - (ld)moveHeading; // 0043939c-004393bd
                // every minAngleDist update below: 004393a4/004393c7 (and
                // 00439419/00439448/00439480/004394a3) FCOM the float slot,
                // TEST AH,0x1 (C0) + JZ skip -> NaN ENTERS (M144-4, x87_c0).
                if (x87_c0(dStart, (ld)minAngleDist)) {
                    minAngleDist = (float)dStart;
                    bestTargetAngle = startA;
                }
                ld dEnd = (ld)moveHeading - (ld)endA;     // 004393bf-004393e2
                if (x87_c0(dEnd, (ld)minAngleDist)) {
                    minAngleDist = (float)dEnd;
                    bestTargetAngle = endA;
                }
            }
        } else {
            // 004393e7 TEST AH,0x41 on compare#2 (f220 vs startA): proceed only on
            // STRICTLY ordered f220 > startA; 004393ec-004393fb then sets the bit on
            // f220 < endA OR unordered (a NaN endA opens, the old C `<` closed —
            // reached by the row's NaN-span arm).
            if (!x87_c0c3((ld)this_->f220, (ld)startA) && x87_c0((ld)this_->f220, (ld)endA))
                bDesiredOpen = 1;                         // 004393e7-00439402
            // 00439402 FLD moveHeading / 00439406 FCOMP startA / TEST AH,0x1 /
            // JZ 00439461: a NaN moveHeading takes the "< startA" arm (M144-4).
            if (x87_c0((ld)moveHeading, (ld)startA)) {    // 00439402-0043945f
                ld dStart = (ld)startA - (ld)moveHeading;
                if (x87_c0(dStart, (ld)minAngleDist)) {
                    minAngleDist = (float)dStart;
                    bestTargetAngle = startA;
                }
                ld dEndWrap =
                    ((ld)moveHeading - ((ld)g_fPi_53bd28 * (ld)g_fNegTwo_53bdf0))
                    - (ld)endA;                           // pi*-2 = -2pi
                if (x87_c0(dEndWrap, (ld)minAngleDist)) {
                    minAngleDist = (float)dEndWrap;
                    bestTargetAngle = endA;
                }
            // 00439465 FCOMP endA / TEST AH,0x41 / JNZ 004394bc: NaN counts as
            // <= and sets bCurOpen (M144-4).
            } else if (x87_c0c3((ld)moveHeading, (ld)endA)) { // 00439461-0043946e
                bCurOpen = 1;                             // / 004394bc
            } else {                                      // 00439470-004394ba
                ld dStartWrap = (ld)startA
                    - ((ld)moveHeading
                       - ((ld)g_fPi_53bd28 + (ld)g_fPi_53bd28));
                if (x87_c0(dStartWrap, (ld)minAngleDist)) {
                    minAngleDist = (float)dStartWrap;
                    bestTargetAngle = startA;
                }
                ld dEnd = (ld)moveHeading - (ld)endA;
                if (x87_c0(dEnd, (ld)minAngleDist)) {
                    minAngleDist = (float)dEnd;
                    bestTargetAngle = endA;
                }
            }
        }
    }

    if (bAnyOpen == 0) {                                  // 004394da + 00439676-004396a6
        if (this_->avoidanceActive1bd8 != 0) {
            this_->scriptAccelCmd2b4 = (int32_t)this_->field1bdc[0];
            this_->scriptVelCmd2a8 = (int32_t)this_->field1bdc[1];
            this_->avoidanceActive1bd8--;
        }
        return;
    }
    if (bDesiredOpen != 0 && (bMode == 0 || bCurOpen != 0)) {  // 004394e2-0043952a
        if (this_->avoidanceActive1bd8 != 0) {
            this_->scriptAccelCmd2b4 = (int32_t)this_->field1bdc[0];
            this_->scriptVelCmd2a8 = (int32_t)this_->field1bdc[1];
            this_->avoidanceActive1bd8--;
        }
        return;
    }
    int32_t nActive = this_->avoidanceActive1bd8;         // 0043952d-00439566
    if (nActive == 0) {
        this_->field1bdc[0] = (uint32_t)this_->scriptAccelCmd2b4;
        this_->field1bdc[1] = 0;                          // the saved turn is a PLAIN 0
        this_->avoidanceActive1bd8 = 1;
    } else if (nActive < 1) {
        this_->avoidanceActive1bd8 = nActive + 1;
    }

    if (bCurOpen != 0) {                                  // 0043956b-00439571
        this_->scriptVelCmd2a8 = (int32_t)this_->field1bdc[1];
        // 00439639 FCOMP 0.0 / 0043964d TEST AH,0x1 / JNZ 00439662: NaN f250 -> 2
        if (x87_c0((ld)this_->f250, (ld)g_fZero_53bd3c))  // 00439633-00439673
            this_->scriptAccelCmd2b4 = 2;
        else
            this_->scriptAccelCmd2b4 = 1;
        return;
    }

    ld dDelta = FastMath_AngleDeltaRadians_ld(moveHeading, bestTargetAngle);
    ld absDelta = dDelta;                                 // 00439577-00439597
    if (x87_c0(dDelta, (ld)g_fZero_53bd3c))               // 00439590 TEST AH,0x1
        absDelta = -dDelta;
    int32_t bReverse = x87_c0((ld)this_->f250, (ld)g_fZero_53bd3c) ? 1 : 0; // 004395ae
    // 00439597 FCOMP [threshold] / 004395ae TEST AH,0x1 (C0 = LT-or-NaN): a NaN
    // absDelta or a NaN threshold takes the "<" arm (M144-4).
    if (x87_c0(absDelta, (ld)thrustThreshold)) {          // 00439597-004395d5
        this_->scriptAccelCmd2b4 = bReverse ? 2 : 1;
    } else {
        this_->scriptAccelCmd2b4 = bReverse ? 1 : 2;
    }
    // 004395d5 FCOM 0.0 / 004395dd TEST AH,0x41 / JNZ: NaN counts as <= -> turn 1
    if (x87_c0c3(dDelta, (ld)g_fZero_53bd3c))             // 004395d5-004395f0
        this_->scriptVelCmd2a8 = 1;
    else
        this_->scriptVelCmd2a8 = 2;
    if (g_574b48 != 0) {                                  // 004395f0-00439630
        volatile float arcEnd = (float)((ld)moveHeading + dDelta);
        Wireframe3D_AddPolarArcSector(&this_->posX, g_uColor7_57695b,
                                      moveHeading, arcEnd, 10.0f, 35.0f);
    }
}
RE_REPLACE_SIG(0x00439260, CFortress_ApplyAvoidanceSteeringOverride, "fortress.cpp", "83ec208b44");

// 0x004396c0: __thiscall(CFortress *this_, float fWedgeStart, float fWedgeSpan,
// SAngleInterval *intervals), RET 0xC - ABI in the chunk-3 comment above. The body
// never reads ECX (P097i; differential). Carve the wedge [start, start+span] out of
// every ACTIVE interval of the caller's 32-entry list (start>intervalEnd skips, the
// wedge fully inside trims the interval front or splits off the tail into the FIRST
// INACTIVE slot and stops the whole function when no slot is free, the wedge fully
// covering clears the interval); with NO active interval at all the list gets one
// wraparound interval [wedgeEnd, 2pi-wedgeSpan]. P097i_prep; audit OK; SELF-TESTED
// 300 cases.
void __attribute__((thiscall)) AngleIntervalList_SubtractWedge(
    CFortress *this_, float fWedgeStart, float fWedgeSpan, SAngleInterval *intervals)
{
    (void)this_;                       // ECX set by the callers, never read (s114 diff)
    ld endFull = (ld)fWedgeSpan + (ld)fWedgeStart;        // 004396c0-004396db
    float normEnd = (float)endFull;
    FastMath_NormalizeAngleRadians(&normEnd);
    volatile float unnormEnd = (float)endFull;

    int32_t bFoundActive = 0;
    SAngleInterval *pCur = intervals;
    for (int32_t i = 0; i < 0x20; ++i, ++pCur) {
        if (pCur->nActive == 0)
            continue;                                     // 004396f3-004396f6
        // M142b (edge-fp sweep): these FCOMP/FNSTSW gates treat UNORDERED like the
        // flag bit, which C's operators do not (an injected NaN wedge took the wrong
        // arm: orig stored NaN interval ends + nActive 1, new stored zeros):
        //   00439711 TEST AH,0x41 (C3|C0) JNZ 00439788 = start <= fStart OR unordered
        //   00439723 TEST AH,0x01 (C0)   JZ  exit      = skip only when start >= intEnd
        //                                                 ORDERED (NaN proceeds)
        // x87.h's helpers encode exactly those flag semantics.
        bool bStartLE = x87_c0c3((ld)fWedgeStart, (ld)pCur->fStartAngle);
        volatile float intEnd =
            (float)((ld)pCur->fSpanAngle + (ld)pCur->fStartAngle);
        bFoundActive = 1;                                 // 004396fc-00439714
        if (!bStartLE) {                                  // 00439716-00439786
            if (x87_c0((ld)fWedgeStart, (ld)intEnd)) {
                if (x87_c0((ld)unnormEnd, (ld)intEnd)) {  // split: tail -> free slot
                    int32_t nFree = 0;
                    while (nFree < 0x20) {
                        if (intervals[nFree].nActive == 0)
                            break;
                        nFree++;
                    }
                    if (nFree == 0x20)
                        return;
                    intervals[nFree].fStartAngle = normEnd;
                    intervals[nFree].fSpanAngle = (float)((ld)intEnd - (ld)unnormEnd);
                    pCur->fSpanAngle =
                        (float)((ld)fWedgeStart - (ld)pCur->fStartAngle);
                    intervals[nFree].nActive = 1;
                } else {                                  // wedgeEnd >= intEnd: trim
                    pCur->fSpanAngle =
                        (float)((ld)fWedgeStart - (ld)pCur->fStartAngle);
                }
            }
        } else {                                          // 00439788-004397b7
            if ((ld)unnormEnd > (ld)pCur->fStartAngle) {  // 00439793 C3|C0 skip: strict, ordered (NaN skips - matches C)
                if (x87_c0((ld)unnormEnd, (ld)intEnd)) {  // 004397a2 C0: proceeds on < OR unordered
                    pCur->fStartAngle = normEnd;
                    pCur->fSpanAngle = (float)((ld)intEnd - (ld)unnormEnd);
                } else {                                  // fully covered
                    pCur->nActive = 0;
                }
            }
        }
    }

    if (bFoundActive == 0) {                              // 004397c7-004397e2
        intervals[0].fStartAngle = normEnd;
        intervals[0].nActive = 1;
        intervals[0].fSpanAngle =
            (float)(((ld)g_fPi_53bd28 + (ld)g_fPi_53bd28) - (ld)fWedgeSpan);
    }
}
RE_REPLACE_SIG(0x004396c0, AngleIntervalList_SubtractWedge, "fortress.cpp", "83ec0cd944");
// Terrain-scan operands of 0x004387d0 (s113; differential-pinned): the effRadius
// subtraction slot, the 9x9 outcode->edge table (81 dwords, indexed code0 + 9 *
// code1, outcodes 0..8 - the same table shape world.cpp:19362 uses for the hull
// clip), and the terrain chunk array walked as {data,count,stride} slots
// (CDynArray prefix; elements are CTerrainObstacle *).
// 0x0053be40 is a .rdata CONSTANT (Ghidra list_segments: .rdata = 0x0053b000..
// 0x0053ebff r--; the self-test must NOT write it): read_memory 0x0053be40 THIS
// session gives bytes 6f 12 83 ba = about -5.07e-4f, and 0x0053be44 = 10.0f.
#define g_aTerrainOutcodeEdgeTab_558908    ((const int32_t *)(uintptr_t)0x00558908u)

// ----------------------------------------------------------------------------
// 0x00437d00: __thiscall(CFortress *this_, SAngleInterval *intervals, int32_t
// nMode), RET 0x8 (P097e_prep, FAST PATH: V097/Argon audited it against the full
// asm). Walks the ACTIVE COMBAT list g_pObjListA_5acc40 (the prep's
// "CProjectileHazard" is the repo's CProjectileOrEffect - component.h: +0x110
// ownerFort, +0x144 arch, vel.x/vel.z at +0x154/+0x15c, pos.x/pos.z at
// +0x16c/+0x174) and carves a hazard wedge out of the caller's 32 interval
// records through AngleIntervalList_SubtractWedge 0x004396c0. SELF-TESTED
// (st_fortress.cpp): the differential pins the archetype fields +0x11/+0x14/
// +0x18 and the 0x00589aec.. tuning floats; the wedge tail below was read from
// the original directly (0x0043813b..0x00438249, sed slice THIS session) because
// 0x00438250's sibling structure had to be verified anyway - both branches call
// SubtractWedge TWICE (second call at start +-2*pi), unlike 0x00438250.
// nMode == 1 also lets this fortress' own projectiles through the owner filter.
// ----------------------------------------------------------------------------
int __attribute__((thiscall)) CFortress_CheckProjectileHazardAvoidance(CFortress *this_,
        SAngleInterval *intervals, int32_t nMode)
{
    int32_t result = 0;
    CProjectileOrEffect *pHaz = g_pObjListA_5acc40;
    if (pHaz == NULL)
        return 0;

    do {
        ProjArchetype *pArch = pHaz->arch;
        if (pArch->avoidFlag11 != 0 && (nMode == 1 || pHaz->ownerFort != this_)) {
            ld dx80 = (ld)pHaz->pos.x - (ld)this_->posX;
            ld dz80 = (ld)pHaz->pos.z - (ld)this_->posZ;
            volatile float dx = (float)dx80;                  // FST slots (0x00437d5x)
            volatile float dz = (float)dz80;
            // x87expr 00437d77: each square is UNROUNDED-register * ROUNDED-slot
            // (FST keeps the register, the FMUL reads the slot back).
            ld distSq80 = (ld)dx80 * (ld)dx + (ld)dz80 * (ld)dz;
            volatile float distSq = (float)distSq80;

            // M138j x87 audit (x87expr 00437d77/7d7b/00437dd9): the gate FCOMP
            // runs on the 80-bit sum (skip only when C0 CLEAR, i.e. >= ordered),
            // but the FSQRT re-reads the ROUNDED slot[E-0x30] copy.
            if (!(distSq80 >= (ld)g_fProjAvoidMaxDistSq_589aec)) {
                volatile float dist = (float)x87_fsqrt((ld)distSq);
                ld safeR = (ld)pArch->hazardRadius14 * (ld)g_fProjAvoidDistScale_589af0
                         * (ld)this_->scriptF1ba4 + (ld)this_->radius;
                volatile float sepDist = (float)((ld)dist - safeR);

                ld absFwd = (ld)this_->f250;
                if (!(absFwd >= (ld)g_fZero_53bd3c)) absFwd = -absFwd;  // JZ/FCHS: C0 incl. NaN

                volatile float relVelX = (float)((ld)this_->velX23c - (ld)pHaz->vel.x);
                volatile float relVelZ = (float)((ld)this_->velZ240 - (ld)pHaz->vel.z);
                ld relSpeed80 = x87_fsqrt((ld)relVelX * (ld)relVelX + (ld)relVelZ * (ld)relVelZ);
                volatile float scaledRelSpeed =
                    (float)(relSpeed80 * (ld)pArch->hazardSpeedScale18 * (ld)this_->scriptF1ba4);

                ld ratio = (ld)g_fOne_53bd80;
                if (!(absFwd >= (ld)scaledRelSpeed))         // JNZ 00437e38: C0 (below OR NaN) -> FDIV
                    ratio = absFwd / (ld)scaledRelSpeed;

                ld turnM = (ld)this_->decelRate264 * (ld)g_fProjAvoidTurnScale_589af4
                         / (ld)this_->scriptF1ba4;
                volatile float decelM =
                    (float)((ld)this_->angAccel254 * (ld)g_fProjAvoidDecelScale_589af8
                            / (ld)this_->scriptF1ba4);
                ld minM = !(turnM >= (ld)decelM) ? turnM : (ld)decelM; // JNZ 00437e7f keeps turnM on C0/NaN

                ld prod = ratio * minM * (ld)dist;
                ld stop = x87_fsqrt(prod + prod);

                if ((ld)scaledRelSpeed > stop || !((ld)sepDist >= (ld)g_fZero_53bd3c)) {
                    float angleToHazard = FastMath_Atan2(dx, dz);
                    volatile float coneHalf =
                        (float)((ld)pArch->hazardRadius14 * (ld)g_fProjAvoidConeScale_589afc
                                * (ld)this_->scriptF1ba4 + (ld)this_->radius);
                    volatile float halfCone = FastMath_Atan2(coneHalf, dist);

                    // fortress in the way of this hazard? (same FADD-twice quirk as
                    // 0x00438250's third-party scan, verified there at
                    // 0x00438512-16 THIS session)
                    int32_t bBlocked = 0;
                    for (CFortress *pF = g_pEntityListHead_574c80;
                         pF != NULL; pF = pF->next) {
                        if (pF == this_)
                            continue;
                        ld fdx80 = (ld)pF->posX - (ld)this_->posX;
                        volatile float fdx = (float)fdx80;
                        ld fdz80 = (ld)pF->posZ - (ld)this_->posZ;
                        volatile float fdz = (float)fdz80;
                        // x87expr 00437f3f: fdx_reg * fdx_slot + fdz_slot + fdz_slot
                        // (the FADD-twice quirk), compared with the ROUNDED hazard
                        // distSq slot; proceed on C0 (below OR unordered).
                        if (!((ld)fdx80 * (ld)fdx + (ld)fdz + (ld)fdz >= (ld)distSq)) {
                            ld diff = (ld)FastMath_AngleDeltaRadians(
                                angleToHazard, FastMath_Atan2(fdx, fdz));
                            if (!(diff >= (ld)g_fZero_53bd3c)) diff = -diff;  // JZ/FCHS: C0
                            if (!(diff >= (ld)halfCone)) { bBlocked = 1; break; } // C0 incl. NaN
                        }
                    }
                    if (bBlocked) { pHaz = pHaz->next; continue; }

                    ld relDiff = (ld)FastMath_AngleDeltaRadians(
                        angleToHazard, FastMath_Atan2(relVelX, relVelZ));
                    if (!(relDiff >= (ld)g_fZero_53bd3c)) relDiff = -relDiff; // JZ/FCHS: C0
                    // triggered only when the closing heading is inside the cone
                    // (FCOMP halfCone; TEST AH,0x41 JNZ -> trigger on C0 OR C3, i.e.
                    // <= halfCone or unordered), or when already inside the hazard's
                    // separation (sepDist < 0 or unordered -> C0).
                    if (!(!((ld)halfCone < (ld)relDiff) || !((ld)sepDist >= (ld)g_fZero_53bd3c))) {
                        pHaz = pHaz->next;
                        continue;
                    }

                    // ---- triggered: 0x00437ff0..0x00438232 ----
                    result = 1;
                    float moveHeading = this_->heading;
                    // 00437ff0-0x00438027: FLD [0x250]; FCOMP 0.0; TEST AH,0x1;
                    // JZ skip -> the +pi flip runs on C0 (below OR unordered).
                    if (!((ld)this_->f250 >= (ld)g_fZero_53bd3c)) {
                        moveHeading = (float)((ld)moveHeading + (ld)g_fPi_53bd28);
                        FastMath_NormalizeAngleRadians(&moveHeading);
                    }
                    float revAngle = (float)((ld)angleToHazard + (ld)g_fPi_53bd28);
                    FastMath_NormalizeAngleRadians(&revAngle);

                    uint32_t dirFlags = 0;
                    ld d1 = (ld)FastMath_AngleDeltaRadians(
                        FastMath_Atan2(pHaz->vel.x, pHaz->vel.z), revAngle);
                    // 0043806b-0x0043809f: all three run on TEST AH,0x1 (C0 = less
                    // OR unordered): =2, FCHS, and the pi*DOUBLE-0.5 threshold compare.
                    if (!((ld)d1 >= (ld)g_fZero_53bd3c)) dirFlags = 2;
                    if (!((ld)d1 >= (ld)g_fZero_53bd3c)) d1 = -d1;
                    if (!((ld)g_fPi_53bd28 * (ld)g_dHalf_53be38 >= d1)) dirFlags |= 1;

                    ld d2 = (ld)FastMath_AngleDeltaRadians(moveHeading, angleToHazard);
                    if (!((ld)d2 >= (ld)g_fZero_53bd3c)) dirFlags |= 8;   // C0 incl. NaN
                    if (!((ld)d2 >= (ld)g_fZero_53bd3c)) d2 = -d2;
                    if (!((ld)g_fPi_53bd28 * (ld)g_dHalf_53be38 >= d2)) dirFlags |= 4;

                    volatile float hazSpeed =
                        (float)x87_fsqrt((ld)pHaz->vel.x * (ld)pHaz->vel.x
                                     + (ld)pHaz->vel.z * (ld)pHaz->vel.z);
                    ld myAbs = (ld)this_->f250;
                    if (!(myAbs >= (ld)g_fZero_53bd3c)) myAbs = -myAbs;  // FCHS on C0
                    // 0043812d-38: FCOMP + TEST AH,0x41 JNZ -> OR 0x10 only when
                    // myAbs > hazSpeed STRICTLY ordered (NaN skips; plain > agrees).
                    if (myAbs > (ld)hazSpeed) dirFlags |= 0x10;

                    float angleStart, angleEnd;                 // [E-0x10] / [E-0x18]
                    if (g_aAvoidTurnDir_546450[dirFlags] != 0) {
                        angleStart = (float)((ld)moveHeading - (ld)g_fWedgeAngleB_589b04);
                        angleEnd   = (float)((ld)moveHeading + (ld)g_fWedgeAngleA_589b00);
                    } else {
                        angleStart = (float)((ld)moveHeading - (ld)g_fWedgeAngleA_589b00);
                        angleEnd   = (float)((ld)moveHeading + (ld)g_fWedgeAngleB_589b04);
                    }
                    FastMath_NormalizeAngleRadians(&angleStart);   // 00438171-82
                    FastMath_NormalizeAngleRadians(&angleEnd);

                    if (angleStart > angleEnd) {                // 00438187-91 (start > end)
                        float sweep = (float)(((ld)angleEnd
                                                - (ld)g_fPi_53bd28 * (ld)g_fNegTwo_53bdf0)
                                              - (ld)angleStart);   // 004381ac-004381b6
                        AngleIntervalList_SubtractWedge(this_, angleStart, sweep, intervals);
                        // 004381bf-004381ed: a SECOND wedge at angleStart - 2*pi, sweep
                        // unchanged (pi+pi by FADD ST0,ST0 = the exact doubling).
                        float sweep2 = (float)(((ld)angleEnd
                                                 + ((ld)g_fPi_53bd28 + (ld)g_fPi_53bd28))
                                               - (ld)angleStart);
                        float start2 = (float)((ld)angleStart
                                               - ((ld)g_fPi_53bd28 + (ld)g_fPi_53bd28));
                        AngleIntervalList_SubtractWedge(this_, start2, sweep2, intervals);
                    } else {                                    // 004381f2..00438232
                        float sweep = (float)((ld)angleEnd - (ld)angleStart);
                        AngleIntervalList_SubtractWedge(this_, angleStart, sweep, intervals);
                        // 0043820f-0043822f: again a second wedge, here at start + 2*pi
                        // (-2*pi by FMUL [0x0053bdf0], FSUBR -> start - (-2pi))
                        float start2 = (float)((ld)angleStart
                                               - (ld)g_fPi_53bd28 * (ld)g_fNegTwo_53bdf0);
                        AngleIntervalList_SubtractWedge(this_, start2, sweep, intervals);
                    }
                }
            }
        }
        pHaz = pHaz->next;                                       // 00438237-3b
    } while (pHaz != NULL);

    return result;
}
RE_REPLACE_SIG(0x00437d00, CFortress_CheckProjectileHazardAvoidance, "fortress.cpp", "83ec44538b");

// ----------------------------------------------------------------------------
// 0x00438250: __thiscall(CFortress *this_, SAngleInterval *intervals, int32_t
// nMode), RET 0x8 (0xc20800 at 0x004387c9). P097f_prep marks it NOT TESTABLE: the
// walk needs live CFortress nodes (the +0x4700 / +0x14 / +0x1b98 arbitration gate
// reads fields a test buffer cannot fake meaningfully) and the wedge carve ends in
// the un-rebuilt 0x004396c0. It was therefore ASM-CHECKED IN FULL THIS SESSION
// (one asm.py dump, 0x00438250..0x004387c9); every x87 comparison below is written
// with the x87_c0*/x87_c3 helpers so the unordered cases land where the original's
// TEST AH bit puts them, and the float-vs-80-bit split follows the FST/FSTP slots
// printed in that dump. Frame slots of the original: [E-0x1c] result, [E-0x18] dx,
// [E-0x14] dz, [E-0x2c] distSq (later reused for the third angle), [E-0x30] dist
// (same reuse), [E-0x24] sepDist, [E-0x8]/[E-0x4] relVelX/relVelZ, [E-0x34]
// relSpeed then angleToOther, [E-0x28] deceleration metric then halfCone,
// [E-0x10]/[E-0xc] third tdx/tdy, [E-0x44] moveHeading, [E-0x38] other's heading,
// [E-0x20] reversed bearing, [E-0x40]/[E-0x3c] angleStart/angleEnd.
// nMode == 2 restricts the walk to the SAME team and turns on the enemy-cone
// masking scan; the caller 0x00437c30 passes its own bCheckFortress flag.
// ----------------------------------------------------------------------------
int __attribute__((thiscall)) CFortress_CheckFortressAvoidance(CFortress *this_,
        SAngleInterval *intervals, int32_t nMode)
{
    int32_t result = 0;                                  // 0043825f MOV [E-0x1c],0
    for (CFortress *pOther = g_pEntityListHead_574c80;   // 00438254 MOV EBX,[0x574c80]
         pOther != NULL; pOther = pOther->next)          // 004387b4-7b8 loop step
    {
        if (pOther == this_)                             // 0043826f-71
            continue;
        if (nMode == 2 && pOther->team != this_->team)   // 00438277-8e
            continue;
        if ((this_->flags2e0 & 0x200000) == 0 &&         // 00438294 TEST [+0x2e0],0x200000
            (pOther->flags2e0 & 1) != 0 &&               // 004382a6 TEST AL,0x1
            (pOther->flags2e0 & 2) == 0)                 // 004382aa-0f84 JZ -> skip node
            continue;
        // 004382b2-00438300 right-of-way arbitration: an AI-controlled opponent
        // (+0x4700 != 0 AND +0x14 bit 0x80000) is skipped when its priority weight
        // +0x1b98 is strictly below ours, and when the weights are equal (or
        // unordered) and its forward speed +0x250 is strictly above ours.
        // 004382ef-02: the f250 tie-break is an x87 ABOVE test (C0=0 AND C3=0,
        // s520 audit): the opponent is skipped only when it is STRICTLY faster -
        // equal speeds (or unordered) keep the node.
        if (pOther->isActive != 0 && (pOther->flags & 0x80000) != 0 &&
            x87_c0c3((ld)pOther->scriptF1b98, (ld)this_->scriptF1b98) &&
            (!x87_c3((ld)pOther->scriptF1b98, (ld)this_->scriptF1b98) ||
             (!x87_c0((ld)pOther->f250, (ld)this_->f250) &&
              !x87_c3((ld)pOther->f250, (ld)this_->f250))))
            continue;

        // ---- 00438306..00438349 ground distance ----
        // Both differences are 80-bit (FSUB) but stored to float slots BEFORE the
        // squaring (FMUL dword [slot]); only the sum of the products is stored.
        ld dx80 = (ld)pOther->posX - (ld)this_->posX;
        volatile float dx = (float)dx80;                                   // FST [E-0x18]
        ld dz80 = (ld)pOther->posZ - (ld)this_->posZ;
        volatile float dz = (float)dz80;                                   // FST [E-0x14]
        // M138j x87 audit (x87expr 0043833a/33e/39f): each square is the
        // UNROUNDED register times the ROUNDED slot (FST keeps the register,
        // FMUL reads the slot back); the distance GATE (FCOMP [0x00589abc],
        // TEST AH,0x1 / JZ skip) compares the 80-bit SUM, while the FSQRT
        // re-reads the rounded FST copy (dist = sqrt of the rounded slot).
        ld distSq80 = (ld)dx80 * (ld)dx + (ld)dz80 * (ld)dz;
        volatile float distSq = (float)distSq80;                           // FST [E-0x2c]
        if (!x87_c0(distSq80, (ld)g_fFortressAvoidMaxDistSq_589abc))       // 0043833e-49
            continue;

        // ---- 0043834f..004383bc separation distance ----
        volatile float dist = (float)x87_fsqrt((ld)distSq);  // FSQRT 00438353, FSTP [E-0x30]
        ld safeR = (ld)g_fFortressAvoidDistScale_589ac0 * (ld)this_->scriptF1b9c
                 * (ld)pOther->radius + (ld)this_->radius;             // 00438355-79
        volatile float sepDist = (float)((ld)dist - safeR);            // FSUBR 004383a5, FSTP [E-0x24]
        ld absFwd = (ld)this_->f250;                                  // FLD 00438361, FCHS 004383be
        if (x87_c0(absFwd, 0.0L)) absFwd = -absFwd;
        volatile float relVelX = (float)((ld)this_->velX23c - (ld)pOther->velX23c); // [E-0x8]
        volatile float relVelZ = (float)((ld)this_->velZ240 - (ld)pOther->velZ240); // [E-0x4]

        // ---- 004383c0..004383f1 relative speed and speed ratio ----
        volatile float relSpeed = (float)x87_fsqrt((ld)relVelX * (ld)relVelX
                                               + (ld)relVelZ * (ld)relVelZ);   // FSTP [E-0x34]
        ld ratio = x87_c0(absFwd, (ld)relSpeed) ? absFwd / (ld)relSpeed        // FDIV 004383f1
                                                : (ld)g_fOne_53bd80;           // 004383e9

        // ---- 004383f5..00438434 turn vs deceleration authority ----
        // +0x264 pairs with the turn scale, +0x254 with the deceleration scale; both
        // divide by the fortress-avoid scale +0x1b9c. The deceleration side is stored
        // to the float slot [E-0x28] and the MIN is taken by FCOMP of the still-80-bit
        // turn value against that ROUNDED slot (C0, unordered included, keeps turn).
        ld turnM = (ld)this_->decelRate264 * (ld)g_fFortressAvoidTurnScale_589ac4
                 / (ld)this_->scriptF1b9c;
        volatile float decelM = (float)((ld)this_->angAccel254
                                        * (ld)g_fFortressAvoidDecelScale_589ac8
                                        / (ld)this_->scriptF1b9c);             // FSTP [E-0x28]
        ld minM = turnM;
        if (!x87_c0(turnM, (ld)decelM)) minM = (ld)decelM;

        // ---- 00438438..0043846e can it get out of the way in time? ----
        ld prod = (ratio * minM) * (ld)dist;             // 0043843a-42
        ld stop = x87_fsqrt(prod + prod);                    // FADD ST0,ST0 + FSQRT 00438446-48
        if (x87_c0c3((ld)relSpeed, stop) &&              // FCOMPP 00438454-5d
            !x87_c0((ld)sepDist, (ld)g_fZero_53bd3c))    // 0043845f-6e
            continue;

        // ---- 00438474..004384ad bearing and cone half-angle ----
        // PUSH dz (0043847c) then PUSH dx -> FastMath_Atan2(y = dx, x = dz).
        volatile float angleToOther = FastMath_Atan2(dx, dz);          // FSTP [E-0x34]
        volatile float halfCone = FastMath_Atan2(                      // FSTP [ESP] 004384a5
            (float)((ld)g_fFortressAvoidConeScale_589acc * (ld)this_->scriptF1b9c
                    * (ld)pOther->radius + (ld)this_->radius),
            dist);

        // ---- 004384b1..00438572 (nMode 2 only) enemy cone masking ----
        int32_t bBlockedByThird = 0;                                 // XOR EBP,EBP 004384b1
        if (nMode == 2) {
            for (CFortress *pThird = g_pEntityListHead_574c80;
                 pThird != NULL; pThird = pThird->next) {
                if (pThird == this_ || pThird == pOther)            // 004384ca-d4
                    continue;
                if (pThird->team == this_->team)                    // 004384da-e8: only foes mask
                    continue;
                ld tdx80 = (ld)pThird->posX - (ld)this_->posX;
                volatile float tdx = (float)tdx80;                               // [E-0x10]
                volatile float tdy = (float)((ld)pThird->posZ - (ld)this_->posZ); // [E-0xc]
                // QUIRK 00438512-16 (asm THIS session): the original adds the tdy slot
                // TWICE (FADD, FADD) - tdy is never squared; x87expr 0043851a: the tdx
                // product is the unrounded register times the rounded slot.
                if (!x87_c0((ld)tdx80 * (ld)tdx + (ld)tdy + (ld)tdy, (ld)distSq))
                    continue;
                float angleToThird = FastMath_Atan2(tdx, tdy);       // FSTP [E-0x30]
                ld diff = (ld)FastMath_AngleDeltaRadians(angleToOther, angleToThird);
                if (x87_c0(diff, 0.0L)) diff = -diff;                // FCOM+FCHS 00438547-54
                if (x87_c0(diff, (ld)halfCone)) {                    // FCOMP 00438556-5f
                    bBlockedByThird = 1;
                    break;
                }
            }
        }
        if (bBlockedByThird)                                         // 00438572-74
            continue;

        // ---- 0043857a..004385c5 is the closing heading inside the cone? ----
        float relVelAngle = FastMath_Atan2(relVelX, relVelZ);        // FSTP [E-0x2c]
        ld relDiff = (ld)FastMath_AngleDeltaRadians(angleToOther, relVelAngle);
        if (x87_c0(relDiff, 0.0L)) relDiff = -relDiff;               // 0043859c-a9
        if (!(x87_c0c3(relDiff, (ld)halfCone) ||                     // 004385ab-b4
              x87_c0((ld)sepDist, (ld)g_fZero_53bd3c)))              // 004385b6-6e
            continue;

        // ---- triggered: 004385cb..004387af ----
        result = 1;                                                  // 004385dd MOV [E-0x1c],1
        float moveHeading = this_->heading;                          // 004385d7/004385e5
        if (x87_c0((ld)this_->f250, 0.0L)) {                         // 004385cb-d1 + 004385eb-ee
            moveHeading = (float)((ld)moveHeading + (ld)g_fPi_53bd28);
            FastMath_NormalizeAngleRadians(&moveHeading);            // 004385fa-602
        }
        float revBearing = (float)((ld)angleToOther + (ld)g_fPi_53bd28);  // 00438607-15
        FastMath_NormalizeAngleRadians(&revBearing);                      // 00438619
        float otherHeading = pOther->heading;                             // 0043861e-24
        if (x87_c0((ld)pOther->f250, 0.0L)) {                             // 00438628-39
            otherHeading = (float)((ld)otherHeading + (ld)g_fPi_53bd28);
            FastMath_NormalizeAngleRadians(&otherHeading);                // 00438645-4d
        }

        // dirFlags (EDI, XOR EDI at 0043865c). Note the +2 is an ASSIGNMENT (MOV EDI,2),
        // not an OR, and the pi/2 threshold is pi * DOUBLE [0x0053be38] = 0.5, so it
        // keeps one extra 80-bit rounding (FMUL qword 0043868a/004386cc).
        uint32_t dirFlags = 0;
        ld d1 = (ld)FastMath_AngleDeltaRadians(otherHeading, revBearing);   // 00438652-5e
        if (x87_c0(d1, 0.0L)) dirFlags = 2;                                 // 00438663-6e
        if (x87_c0(d1, 0.0L)) d1 = -d1;                                     // 00438675-82
        if (x87_c0((ld)g_fPi_53bd28 * (ld)g_dHalf_53be38, d1))              // FCOMPP 00438684-99
            dirFlags |= 1;
        ld d2 = (ld)FastMath_AngleDeltaRadians(moveHeading, angleToOther);  // 0043869c-a2
        if (x87_c0(d2, 0.0L)) dirFlags |= 8;                                // 004386a7-b4
        if (x87_c0(d2, 0.0L)) d2 = -d2;                                     // 004386b7-c4
        if (x87_c0((ld)g_fPi_53bd28 * (ld)g_dHalf_53be38, d2))              // 004386c6-db
            dirFlags |= 4;
        ld myAbs = (ld)this_->f250;                                         // 004386de-f1
        if (x87_c0(myAbs, 0.0L)) myAbs = -myAbs;
        ld otherAbs = (ld)pOther->f250;                                     // 004386f3-706
        if (x87_c0(otherAbs, 0.0L)) otherAbs = -otherAbs;
        if (!x87_c0c3(myAbs, otherAbs))                                     // FCOMP 00438708-15
            dirFlags |= 0x10;                                               // this_ strictly faster

        float angleStart, angleEnd;                        // [E-0x40] / [E-0x3c]
        if (g_aAvoidTurnDir_546450[dirFlags] != 0) {       // 00438718-28
            angleStart = (float)((ld)moveHeading - (ld)g_fWedgeAngleB_589b04);
            angleEnd   = (float)((ld)moveHeading + (ld)g_fWedgeAngleA_589b00);
        } else {                                           // 0043873a-42
            angleStart = (float)((ld)moveHeading - (ld)g_fWedgeAngleA_589b00);
            angleEnd   = (float)((ld)moveHeading + (ld)g_fWedgeAngleB_589b04);
        }
        FastMath_NormalizeAngleRadians(&angleStart);       // 0043874e-56
        FastMath_NormalizeAngleRadians(&angleEnd);         // 0043875b-5f
        // Unlike its sibling 0x00437d00 this scan carves ONE wedge: the wrap case
        // (angleStart > angleEnd STRICTLY, 00438764-71) spans 2*pi into the negative,
        // the other case a plain end - start.
        if (!x87_c0c3((ld)angleStart, (ld)angleEnd)) {
            float sweep = (float)(((ld)angleEnd - (ld)g_fPi_53bd28 * (ld)g_fNegTwo_53bdf0)
                                  - (ld)angleStart);       // FSUBR/FSUB 00438789-8d
            AngleIntervalList_SubtractWedge(this_, angleStart, sweep, intervals);
        } else {
            float sweep = (float)((ld)angleEnd - (ld)angleStart);   // 004387a3
            AngleIntervalList_SubtractWedge(this_, angleStart, sweep, intervals);
        }
    }
    return result;                                        // 004387c0 MOV EAX,[E-0x1c]
}
RE_REPLACE_SIG(0x00438250, CFortress_CheckFortressAvoidance, "fortress.cpp", "83ec44538b");

// ==================== I111 chunk 4 (s113): M097d terrain avoidance ====================
// Callee of 0x00438ea0 from the M097e group: thiscall ECX = fortress, stack
// (STerrainPolygon *, int32_t edgeIdx), RET 8 - appends one STerrainImpactSpan to
// terrainImpactSpans/+0x45b4 (nTerrainImpactSpans at +0x462c). Its RE_FUNC macro that
// lived here is removed by s114: the definition (I111 chunk 5) is below the
// FastMath_Atan2_ld macro, so the 0x00438ea0 call site binds direct.
// FastMath_Atan2 0x004ad920 (REBUILT in explore.cpp) is already defined above as
// long double(__stdcall *)(float, float); FastMath_Atan2_ld unified into it.

// ================== I111 chunk 5 cont. (s114, P097j + P097k) ===========================
// 0x004397f0: __thiscall(CFortress *this_, STerrainPolygon *pPoly, int32_t nEdgeIdx),
// RET 8 (hook bytes 8B 91 2C 46 00 = MOV EDX,[ECX+0x462c] confirm thiscall).
// P097j_prep; audit OK; SELF-TESTED 300 cases. If pPoly is already one of the
// terrainImpactSpans records, widen its modular [nStartEdge..nEndEdge] ring span by
// nEdgeIdx (distances mod the polygon's nVerts +0x04 = "edge count" in the prep):
// the edge closer to end than to start AND beyond the current span moves START,
// otherwise an edge beyond the current span moves END. Not found and count < 10
// (cap: the 10 records at +0x45b4 are immediately followed by the count slot):
// append {pPoly, edge, edge} and ++count; count >= 10 drops the record.
void __attribute__((thiscall)) CFortress_RecordImpactedPolygonEdge(
    CFortress *this_, STerrainPolygon *pPoly, int32_t nEdgeIdx)
{
    int32_t nCount = this_->nTerrainImpactSpans;          // 004397f0-00439814 scan
    for (int32_t i = 0; i < nCount; ++i) {
        if (this_->terrainImpactSpans[i].pPoly != pPoly)
            continue;
        int32_t start = this_->terrainImpactSpans[i].nStartEdge;  // MOV EDI 00439862
        int32_t end = this_->terrainImpactSpans[i].nEndEdge;      // MOV ECX 0043986c
        // [pPoly + 0x04] is read ONLY as the wrap ADD inside the three negative
        // branches (ADD EAX,[EBP+4] 00439879, ADD ECX,[EBP+4] 00439884,
        // ADD EDX,[EBP+4] 0043988d) - the 1998 code NEVER dereferences pPoly
        // when all three differences are >= 0 (objdump of the old eager load
        // at +0x7b faulted on a harness-unmapped pPoly; the original returns).
        int32_t curSpan = end - start;                    // 00439873-77 JNS
        if (curSpan < 0)
            curSpan += pPoly->nVerts;                     // 00439879
        int32_t beforeEnd = end - nEdgeIdx;               // 00439880-82 JNS
        if (beforeEnd < 0)
            beforeEnd += pPoly->nVerts;                   // 00439884
        int32_t afterStart = nEdgeIdx - start;            // 00439887-8b JNS
        if (afterStart < 0)
            afterStart += pPoly->nVerts;                  // 0043988d
        if (beforeEnd < afterStart && beforeEnd > curSpan) {   // 00439890-004398a2
            this_->terrainImpactSpans[i].nStartEdge = nEdgeIdx;
            return;
        }
        if (afterStart > curSpan)                              // 004398a5-004398b3
            this_->terrainImpactSpans[i].nEndEdge = nEdgeIdx;
        return;
    }
    if (nCount < 10) {                                       // 00439816-00439858
        this_->terrainImpactSpans[nCount].pPoly = pPoly;
        this_->terrainImpactSpans[nCount].nStartEdge = nEdgeIdx;
        this_->terrainImpactSpans[nCount].nEndEdge = nEdgeIdx;
        this_->nTerrainImpactSpans = nCount + 1;
    }
}
RE_REPLACE_SIG(0x004397f0, CFortress_RecordImpactedPolygonEdge, "fortress.cpp", "8b912c4600");

// Sensor-profile weights used by CFortress_CheckTargetFortressRangeAndLOS 0x00439c50:
// 16 x {front,side,rear} float triples at .rdata 0x005463d8, indexed by the +0x1bbc
// profile with NO bound check (the FLD/FSUB/FMUL chain 00439d0a..00439d5e; P097k).
struct SSensorDirectionWeights {
    float fFrontWeight;                  // +0x00
    float fSideWeight;                   // +0x04
    float fRearWeight;                   // +0x08
};
static_assert(sizeof(SSensorDirectionWeights) == 0x0c, "sensor weights size");
static_assert(offsetof(SSensorDirectionWeights, fFrontWeight) == 0x00 &&
              offsetof(SSensorDirectionWeights, fSideWeight) == 0x04 &&
              offsetof(SSensorDirectionWeights, fRearWeight) == 0x08,
              "sensor weights fields");
typedef SSensorDirectionWeights SensorDirectionWeightsTable[16];

// View of one collider record of the dynamic array at 0x005b7540 (name
// g_pObstacleList_5b7540 as in fortress_ai.cpp:35 / scriptvm.cpp:5288; here typed as
// CDynArray of 4-byte record POINTERS, P097k). +0x28 is the collider object (same
// slot the CTerrainObstacle comment calls "collider") with the vtable at +0x00 and
// the segment-intersection method at vtable+0x18; +0xb0..0xe8 is the 3x4 world
// matrix the LOS segment is transformed through (FLD operands
// 00439e12..00439f68).
struct STerrainCollisionShape;
struct STerrainCollisionShapeVtbl {
    uint8_t unk_00[0x18];
    int32_t (__attribute__((thiscall)) *pfnIntersectSegment)( // +0x18
        void *pShape, const Vec3f *pStart, const Vec3f *pEnd, Vec3f *pOutHit);
};
static_assert(offsetof(STerrainCollisionShapeVtbl, pfnIntersectSegment) == 0x18,
              "shape vtable fn");
struct STerrainCollisionShape {
    STerrainCollisionShapeVtbl *pVtbl;   // +0x00
};
struct STerrainObstacleRec {
    uint8_t unk_00[0x28];
    STerrainCollisionShape *pCollider;   // +0x28
    uint8_t unk_2c[0x84];
    float m00, m01, m02, m03;            // +0xb0..0xbc (row 0 + translation)
    float m10, m11, m12, m13;            // +0xc0..0xcc
    float m20, m21, m22, m23;            // +0xd0..0xdc
    float m30, m31, m32;                 // +0xe0..0xe8
};
static_assert(offsetof(STerrainObstacleRec, pCollider) == 0x28, "rec collider");
static_assert(offsetof(STerrainObstacleRec, m00) == 0xb0 &&
              offsetof(STerrainObstacleRec, m13) == 0xcc &&
              offsetof(STerrainObstacleRec, m23) == 0xdc &&
              offsetof(STerrainObstacleRec, m32) == 0xe8, "rec matrix");

// I112 s115 (M098a): the two M097f placeholders are now REBUILT in this TU
// (forward declarations; bodies follow CFortress_EvaluateTargetQuery below). The
// case 8-13 / 14-17 / 18 calls in EvaluateTargetQuery bind these definitions.
int32_t __attribute__((thiscall)) CFortress_CheckWorldPointRangeAndLOS(
    CFortress *this_, const float *pWorldPos, float *pOutDist);   // RET 8
int32_t __attribute__((thiscall)) CFortress_FindClosestVisibleResourceDeposit(
    CFortress *this_, SAITargetQueryContext *pCtx, uint32_t uResourceMask,
    float *pOutDist);                                             // RET 0xc

// 0x00439c50: __thiscall(CFortress *this_, CFortress *pTarget, float *pOutDist),
// RET 8 (P097k_prep; audit OK; SELF-TESTED 300 cases). Detection gate: a sensorless
// fortress (flags2e0 bit 0x200000 CLEAR) only sees targets with bit 0x1 SET and 0x2
// CLEAR. Then the 2D distance is squared from the ROUNDED dx/dz slots (distSq keeps
// the float-rounded differences) and FSQRT'd into *pOutDist; the bearing
// FastMath_Atan2(dx,dz) stays register-resident (+heading, NormalizeAngleRadians,
// fabs). A piecewise-linear front/side/rear weight (80-bit, profile +0x1bbc into the
// table above, kink at 80-bit pi/2) scales the distance for the sensor-range
// (+0x1bc0) gate. bRequireLOS (+0x1bc8): the segment (this_->posX,
// g_DefaultWeatherCamY_589a84, posZ) -> (target x,z, SAME altitude) is transformed
// into every collider record of the 0x005b7540 array (element access with the same
// bounds pattern as CDynArray_GetElementPtr, inlined 00439de7-00439e05) and tested
// with vtable+0x18; clear of ALL -> visible.
// M140i-5 (2026-11-22): x87-ok (x87expr 0x00439c50) - the dx/dz slots E-0x3c/E-0x38
// (00439c9a/0x9ca0) round once and are re-read rounded by the atan2 args and the six
// transform FMULs; the distSq MIXES the unrounded diff register with the rounded slot
// operand (00439cbe), as the dX*(ld)fDx form below does; *pOutDist and relAngle slots
// round once. No change.
int32_t __attribute__((thiscall)) CFortress_CheckTargetFortressRangeAndLOS(
    CFortress *this_, CFortress *pTarget, float *pOutDist)
{
    if ((this_->flags2e0 & 0x200000u) == 0) {             // 00439c5c-00439c74
        uint32_t uTf = pTarget->flags2e0;
        if ((uTf & 0x1u) != 0 && (uTf & 0x2u) == 0)
            return 0;
    }
    ld dZ = (ld)pTarget->posZ - (ld)this_->posZ;          // 00439c7a-00439cbe
    ld dX = (ld)pTarget->posX - (ld)this_->posX;
    float fDz = (float)dZ;
    float fDx = (float)dX;
    ld distSq = dX * (ld)fDx + dZ * (ld)fDz;              // squares of the ROUNDED diffs
    *pOutDist = (float)x87_fsqrt(distSq);

    ld atan = FastMath_Atan2(fDx, fDz);                // 00439cc0-00439cf2 register
    float relAngle = (float)(atan + (ld)this_->heading);
    FastMath_NormalizeAngleRadians(&relAngle);
    if (relAngle < g_fZero_53bd3c)
        relAngle = -relAngle;

    ld halfPi = (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34;    // 00439cf3-00439d6e
    const SSensorDirectionWeights *pW =
        &g_aSensorDirectionWeights_5463d8[this_->i1bbc];
    ld dirWeight;
    if ((ld)relAngle < halfPi) {
        ld t = ((ld)relAngle + (ld)relAngle) / (ld)g_fPi_53bd28;
        dirWeight = ((ld)pW->fSideWeight - (ld)pW->fFrontWeight) * t
                    + (ld)pW->fFrontWeight;
    } else {
        ld sub = (ld)relAngle - halfPi;
        ld t = (sub + sub) / (ld)g_fPi_53bd28;
        dirWeight = ((ld)pW->fRearWeight - (ld)pW->fSideWeight) * t
                    + (ld)pW->fSideWeight;
    }

    ld weightedDist = (ld)(*pOutDist) * dirWeight;        // 00439d70-00439d91
    int32_t bReqLos = this_->i1bc8;
    int32_t bInRange = ((ld)this_->f1bc0 > weightedDist) ? 1 : 0;
    if (bReqLos == 0)
        return bInRange;                                  // 00439f8b-00439f9b
    if (bInRange == 0)
        return 0;                                         // 00439f9e

    float srcX = this_->posX;                             // 00439d97-00439de1
    float srcY = g_DefaultWeatherCamY_589a84;
    float srcZ = this_->posZ;
    float dstX = pTarget->posX;
    float dstZ = pTarget->posZ;
    float dstY = srcY;

    CDynArray *pArr = g_pObstacleList_5b7540;
    int32_t nCount = (pArr != NULL) ? pArr->nCount : 0;
    int32_t i = 0;
    if (nCount > 0) {
        do {
            STerrainObstacleRec *pNode =
                *(STerrainObstacleRec **)CDynArray_GetElementPtr(pArr, i);
            STerrainCollisionShape *pShape = pNode->pCollider;
            if (pShape != NULL) {
                // 00439e12-00439f68: both endpoints into record-local space with the
                // row accumulations in FPU-stack order, then the intersection query.
                Vec3f vSrc, vDst, vHit;
                ld sX0 = (ld)srcX * (ld)pNode->m00 + (ld)srcY * (ld)pNode->m10;
                ld dZ20 = (ld)pNode->m20 * (ld)dstZ;
                ld dX00 = (ld)dstX * (ld)pNode->m00;
                vSrc.x = (float)(sX0 + (ld)pNode->m20 * (ld)srcZ + (ld)pNode->m30);
                ld sY0 = (ld)pNode->m01 * (ld)srcX + (ld)pNode->m11 * (ld)srcY;
                ld sZ0 = (ld)pNode->m02 * (ld)srcX + (ld)pNode->m12 * (ld)srcY;
                ld dZ21 = (ld)pNode->m21 * (ld)dstZ;
                vSrc.y = (float)(sY0 + (ld)pNode->m21 * (ld)srcZ + (ld)pNode->m31);
                ld sZ1 = sZ0 + (ld)pNode->m22 * (ld)srcZ;
                ld dX01 = (ld)pNode->m01 * (ld)dstX;
                vSrc.z = (float)(sZ1 + (ld)pNode->m32);
                ld dX1 = dX00 + (ld)pNode->m10 * (ld)dstY + dZ20;
                ld dY0 = dX01 + (ld)pNode->m11 * (ld)dstY;
                vDst.x = (float)(dX1 + (ld)pNode->m30);
                ld dY1 = dY0 + dZ21;
                ld dZ0 = (ld)pNode->m02 * (ld)dstX + (ld)pNode->m12 * (ld)dstY;
                ld dZ1 = dZ0 + (ld)pNode->m22 * (ld)dstZ;
                vDst.y = (float)(dY1 + (ld)pNode->m31);
                vDst.z = (float)(dZ1 + (ld)pNode->m32);
                if (pShape->pVtbl->pfnIntersectSegment(pShape, &vSrc, &vDst, &vHit) != 0)
                    break;
                pArr = g_pObstacleList_5b7540;            // header re-read per round
            }
            i++;
        } while (i < nCount);
    }
    return (i == nCount) ? 1 : 0;                         // 00439f79-00439f88
}
RE_REPLACE_SIG(0x00439c50, CFortress_CheckTargetFortressRangeAndLOS, "fortress.cpp", "83ec3c5356");

// 0x004398c0: __thiscall(CFortress *this_, SAITargetQueryContext *pCtx), RET 4
// (P097j_prep; audit OK; SELF-TESTED 300 cases). Case table on aiTargetType1bc4
// (script int property 0x73): 0..5 check one named candidate fortress through
// CFortress_CheckTargetFortressRangeAndLOS; 6/7 scan the active list for the CLOSEST
// enemy resp. allied (not self) visible fortress and store it as the PRIMARY;
// 8..13 test one structure candidate (+0x14 = its world position) through
// CFortress_CheckWorldPointRangeAndLOS; 14..17 ask CFortress_FindClosestVisibleResourceDeposit with a resource mask (0x70000/0x10000/
// 0x20000/0x40000); 18 tests the script AI point +0x1be8; anything else fails.
// The list-scan keeps the best distance in a local only (the winner goes to the
// context, not to +0x1be0-adjacent fields).
int32_t __attribute__((thiscall)) CFortress_EvaluateTargetQuery(
    CFortress *this_, SAITargetQueryContext *pCtx)
{
    float fDist = 0.0f;
    float fBestDist = 0.0f;        // only read after pBest set; fixed value per rule
    CFortress *pTgt = NULL;

    switch (this_->aiTargetType1bc4) {                    // 004398c8-004398d7
    case 0:  pTgt = pCtx->pPrimaryFortress;   goto checkTgt;   // 004398de
    case 1:  pTgt = pCtx->ppFortressSlots[0]; goto checkTgt;   // 004398ea
    case 2:  pTgt = pCtx->ppFortressSlots[1]; goto checkTgt;   // 004398f8
    case 3:  pTgt = pCtx->ppFortressSlots[2]; goto checkTgt;   // 00439907
    case 4:  pTgt = pCtx->ppFortressSlots[3]; goto checkTgt;   // 00439916
    case 5:  pTgt = pCtx->pSecondaryFortress;
    checkTgt:                                               // 0043992f-0043994a
        if (pTgt != NULL)
            return CFortress_CheckTargetFortressRangeAndLOS(this_, pTgt, &fDist);
        break;

    case 6: {                                              // 0043994d-004399c6
        CFortress *pBest = NULL;
        for (CFortress *pCur = g_pEntityListHead_574c80; pCur != NULL;
             pCur = pCur->next) {
            if (pCur->team != this_->team &&
                CFortress_CheckTargetFortressRangeAndLOS(this_, pCur, &fDist) != 0) {
                // 00439982 FCOMP [bestDist] / 00439988 TEST AH,0x1 (C0 = LT-or-NaN)
                // / JZ skip: a NaN fDist REPLACES the best (M144-4).
                if (pBest == NULL || x87_c0((ld)fDist, (ld)fBestDist)) {
                    pBest = pCur;
                    fBestDist = fDist;
                }
            }
        }
        if (pBest != NULL) {
            pCtx->pPrimaryFortress = pBest;
            return 1;
        }
        break;
    }
    case 7: {                                              // 004399c9-00439a46
        CFortress *pBest = NULL;
        for (CFortress *pCur = g_pEntityListHead_574c80; pCur != NULL;
             pCur = pCur->next) {
            if (pCur->team == this_->team && pCur != this_ &&
                CFortress_CheckTargetFortressRangeAndLOS(this_, pCur, &fDist) != 0) {
                // 00439a02 FCOMP [bestDist] / 00439a08 TEST AH,0x1 / JZ skip: same
                // C0 rule, NaN replaces (M144-4).
                if (pBest == NULL || x87_c0((ld)fDist, (ld)fBestDist)) {
                    pBest = pCur;
                    fBestDist = fDist;
                }
            }
        }
        if (pBest != NULL) {
            pCtx->pPrimaryFortress = pBest;
            return 1;
        }
        break;
    }

    case 8:                                                // 00439a49-00439a71
        if (pCtx->pPrimaryStructure != NULL)
            return CFortress_CheckWorldPointRangeAndLOS(this_, (const float *)(pCtx->pPrimaryStructure + 0x14), &fDist);
        break;
    case 9:                                                // 00439a74-00439a9e
        if (pCtx->ppStructureSlots[0] != NULL)
            return CFortress_CheckWorldPointRangeAndLOS(this_, (const float *)(pCtx->ppStructureSlots[0] + 0x14), &fDist);
        break;
    case 10:                                               // 00439aa1-00439acc
        if (pCtx->ppStructureSlots[1] != NULL)
            return CFortress_CheckWorldPointRangeAndLOS(this_, (const float *)(pCtx->ppStructureSlots[1] + 0x14), &fDist);
        break;
    case 11:                                               // 00439acf-00439afa
        if (pCtx->ppStructureSlots[2] != NULL)
            return CFortress_CheckWorldPointRangeAndLOS(this_, (const float *)(pCtx->ppStructureSlots[2] + 0x14), &fDist);
        break;
    case 12:                                               // 00439afd-00439b28
        if (pCtx->ppStructureSlots[3] != NULL)
            return CFortress_CheckWorldPointRangeAndLOS(this_, (const float *)(pCtx->ppStructureSlots[3] + 0x14), &fDist);
        break;
    case 13:                                               // 00439b2b-00439b53
        if (pCtx->pSecondaryStructure != NULL)
            return CFortress_CheckWorldPointRangeAndLOS(this_, (const float *)(pCtx->pSecondaryStructure + 0x14), &fDist);
        break;

    case 14: return CFortress_FindClosestVisibleResourceDeposit(this_, pCtx, 0x70000, &fDist);  // 00439b56-00439b72
    case 15: return CFortress_FindClosestVisibleResourceDeposit(this_, pCtx, 0x10000, &fDist);  // 00439b75-00439b91
    case 16: return CFortress_FindClosestVisibleResourceDeposit(this_, pCtx, 0x20000, &fDist);  // 00439b94-00439bb0
    case 17: return CFortress_FindClosestVisibleResourceDeposit(this_, pCtx, 0x40000, &fDist);  // 00439bb3-00439bcf

    case 18:                                               // 00439bd2-00439beb
        return CFortress_CheckWorldPointRangeAndLOS(this_, this_->scriptAiPoint1be8, &fDist);

    default:
        break;
    }
    return 0;                                             // 00439bee-00439bf6
}
RE_REPLACE_SIG(0x004398c0, CFortress_EvaluateTargetQuery, "fortress.cpp", "83ec085356");

// 0x00438ea0: __thiscall(CTerrainObstacle *this_, CFortress *pFort,
// STerrainPolygon *pPoly, SSweptCollisionBox2D *pBox), RET 0xC (P097h_prep; audit
// OK; SELF-TESTED 300 cases). Intersects the candidate edges collected by 0x004387d0
// (this_ +0x48/+0x54) against the hull edge indices ClipQuadEdgesToAABB 0x0049a5f0
// left in pFort->hullActiveEdges/hullEdgeCount this pass. Every intersection point
// appends an impacted edge through CFortress_RecordImpactedPolygonEdge 0x004397f0
// and is kept in a local array (max 10); returns 0 when nothing was hit, else 1
// after storing the FARTHEST hit-point pair as the intersection chord in
// this_->chordX0..chordZ1 (+0x58..+0x64) and pFort->collSegWorldX0..Z1 (+0x4630..
// +0x463c, the pair CFortress_ComputeTerrainCollisionNormal 0x00494910/I92 reads).
// The original keeps the four chord values AND the two loop counters plus the hit-
// write cursor and the hull-edge cursor in four reused stack slots ([E-0x38]/
// [E-0x34]/[E-0x30]/[E-0x28]); with exactly ONE hit no pair updates them and the
// original stores the counter/cursor dwords. All four slots are modelled as unions
// so every value is written before the final stores (no uninitialised local), but
// those dwords are FRAME ADDRESSES in the nHits==1 path - they cannot match between
// the two sides of the differential, so st_fortress.cpp keeps the random geometry
// away from nHits==1 (documented there too).
int32_t __attribute__((thiscall)) CTerrainObstacle_ClipEdgesAgainstSweptBox(
        CTerrainObstacle *this_, CFortress *pFort, STerrainPolygon *pPoly,
        SSweptCollisionBox2D *pBox)
{
    struct HitPt { float x, z; };                 // one kept intersection point
    HitPt hits[10];                               // 00438ea0 SUB ESP,0x80 local array
    union { int32_t i; float f; } cOuter, cInner; // [E-0x38]/[E-0x34]: counters,
    union { float *p; float f; } curZ;            // [E-0x30]: hit write cursor,
    union { int32_t *p; float f; } hullCur;       // [E-0x28]: hull-edge cursor,
                                                  // then all four are chord floats
    int32_t nHits = 0;

    cOuter.i = 0;                                        // 00438ec1
    if (this_->nCandidateEdges > 0) {                    // 00438ec4-cc
        do {
            cInner.i = 0;                                // 00438ec9
            int32_t edgeIdx = this_->pCandidateEdges[cOuter.i];   // 00438ece-d4
            int32_t iNext = edgeIdx + 1;                 // 00438ee0-eb
            if (iNext == pPoly->nVerts) iNext = 0;       // (CMP/JNZ -> XOR)

            if (pFort->hullEdgeCount > 0) {              // 00438f03-08
                curZ.p = &hits[nHits].z;                 // 00438f0e-14 (LEA)
                hullCur.p = &pFort->hullActiveEdges[0];  // 00438f16-1c
                do {
                    int32_t q = *hullCur.p;              // 00438f2c
                    Vec3f *pv = pPoly->pVerts;
                    float dPolyX = pv[iNext].x - pv[edgeIdx].x;   // FADD/FSTP slot
                    float dPolyZ = pv[iNext].z - pv[edgeIdx].z;

                    int32_t qn = q + 1;                  // 00438f5b-67
                    if (qn == 4) qn = 0;
                    const float *pQA = &pBox->afCorners[q][0];
                    const float *pQB = &pBox->afCorners[qn][0];

                    // straddle test 1 (00438f76..00438fec): the two box corners of
                    // the quad edge against the polygon edge's line, base pVerts[iNext];
                    // the SECOND cross is FSTP'd to a float slot, the first stays in ST0.
                    ld c1 = ((ld)pQB[1] - (ld)pv[iNext].z) * (ld)dPolyX
                          - ((ld)pQB[0] - (ld)pv[iNext].x) * (ld)dPolyZ;
                    float c2 = (float)(((ld)pQA[1] - (ld)pv[iNext].z) * (ld)dPolyX
                                     - ((ld)pQA[0] - (ld)pv[iNext].x) * (ld)dPolyZ);
                    // M144-24 (neon x87_nan_compare): the 1998 gates are FLAG tests, not
                    // ordered compares (x87expr THIS session: 00438f9a compares the UNROUNDED
                    // c1 chain, 00438fad FSTPs c2 to the dword slot, then
                    // 00438faa TEST AH,0x41 + JNZ 00438fc4 = NOT(c1 > 0),
                    // 00438fbf TEST AH,0x1 + JNZ 00438fec = c2 < 0 OR NaN -> enter,
                    // 00438fcc TEST AH,0x1 + JZ 00439131 = NOT(c1 < 0 OR NaN) -> fail,
                    // 00438fe1 TEST AH,0x41 + JNZ 00439131 = NOT(c2 > 0) -> fail).
                    // Entry = (c1 > 0 AND (c2 < 0 OR NaN)) OR ((c1 < 0 OR NaN) AND c2 > 0);
                    // the old ordered `<`/`>` skipped the half where one cross is NaN (e.g.
                    // 0*(-Inf) from an overflowed FSTP'd dPoly slot) and the other is > 0.
                    // x87_c0(a,0) = C0 = a < 0 OR unordered (src/game/x87.h:25).
                    if ((c1 > (ld)g_dZero_53bda0 && x87_c0((ld)c2, (ld)g_dZero_53bda0))
                        || (x87_c0(c1, (ld)g_dZero_53bda0) && (ld)c2 > (ld)g_dZero_53bda0)) {
                        float dQuadX = pQB[0] - pQA[0];  // FSUB/FSTP slots
                        float dQuadZ = pQB[1] - pQA[1];
                        // straddle test 2 (00438fee..00439091): the polygon edge's
                        // endpoints against the quad edge's line, base pVerts[iNext].
                        ld c3 = ((ld)pv[iNext].z - (ld)pQB[1]) * (ld)dQuadX
                              - ((ld)pv[iNext].x - (ld)pQB[0]) * (ld)dQuadZ;
                        float c4 = (float)(((ld)pv[edgeIdx].z - (ld)pQB[1]) * (ld)dQuadX
                                         - ((ld)pv[edgeIdx].x - (ld)pQB[0]) * (ld)dQuadZ);
                        // M144-24: same flag-class twin (x87expr: 0043903f compares the
                        // unrounded c3, 00439052 FSTPs c4; 0043904f TEST AH,0x41 + JNZ
                        // 00439069, 00439064 TEST AH,0x1 + JNZ 00439091, 00439071 TEST
                        // AH,0x1 + JZ 00439131, 00439086 TEST AH,0x41 + JNZ 00439131).
                        if ((c3 > (ld)g_dZero_53bda0 && x87_c0((ld)c4, (ld)g_dZero_53bda0))
                            || (x87_c0(c3, (ld)g_dZero_53bda0) && (ld)c4 > (ld)g_dZero_53bda0)) {
                            // 00439093..0043912d: line intersection at base pVerts[edgeIdx]
                            ld num = ((ld)pv[edgeIdx].z - (ld)pQA[1]) * (ld)dQuadX
                                   - ((ld)pv[edgeIdx].x - (ld)pQA[0]) * (ld)dQuadZ;
                            ld den = (ld)dQuadZ * (ld)dPolyX - (ld)dQuadX * (ld)dPolyZ;
                            ld t = num / den;            // FDIV (den == 0 -> inf, kept)
                            float hitX = (float)(t * (ld)dPolyX + (ld)pv[edgeIdx].x);
                            float hitZ = (float)(t * (ld)dPolyZ + (ld)pv[edgeIdx].z);
                            CFortress_RecordImpactedPolygonEdge(pFort, pPoly, edgeIdx);
                            if (nHits < 10) {            // 00439108-0x00439127
                                float *pW = curZ.p;
                                pW[-1] = hitX;           // MOV [E-0x34],.. / [E-0x30]
                                pW[0] = hitZ;
                                nHits++;
                                curZ.p = pW + 2;
                            }
                        }
                    }

                    hullCur.p = hullCur.p + 1;           // 00439131-35
                    cInner.i = cInner.i + 1;             // 00439136-3a
                } while (cInner.i < pFort->hullEdgeCount);
            }

            cOuter.i = cOuter.i + 1;                     // 00439160-64
        } while (cOuter.i < this_->nCandidateEdges);     // 00439165-6c
    }

    if (nHits == 0) return 0;                            // 00439172-74 XOR

    // 0043917a..004391f3: pairwise over the kept hits, keep the LONGEST squared
    // distance pair (the chord). The dz product goes through a float slot; dx stays.
    float bestDistSq = 0.0f;                             // FLD [0x0053bd3c] chain init
    {
        int32_t j0 = 1;
        const HitPt *pI = &hits[0];
        do {
            if (j0 < nHits) {
                int32_t rem = nHits - j0;
                const float *pJZ = &hits[j0].z;          // walks pairs: [0]=z, [-1]=x
                do {
                    ld dz = (ld)pI->z - (ld)pJZ[0];
                    ld dx = (ld)pI->x - (ld)pJZ[-1];
                    float dzf = (float)dz;               // FSTP slot
                    ld distSq = dx * dx + dz * (ld)dzf;
                    if (distSq > (ld)bestDistSq) {       // FCOMP [E-0x34]; JBE skips
                        cOuter.f = pI->x;                // the 4 chord-holder slots,
                        bestDistSq = (float)distSq;      // FSTP
                        cInner.f = pI->z;                // overwriting the counters
                        curZ.f = pJZ[-1];
                        hullCur.f = pJZ[0];
                    }
                    pJZ += 2;
                    rem--;
                } while (rem != 0);
            }
            j0++;
            pI++;
        } while (j0 - 1 < nHits);
    }

    // 004391f5..0x00439247: store the chord on BOTH records: MOV/FSTP pairs
    // [EDI+0x58..0x64] (this_) and [EBX+0x4630..0x463c] (pFort), same values.
    this_->chordX0 = cOuter.f;      pFort->collSegWorldX0 = cOuter.f;
    this_->chordZ0 = cInner.f;      pFort->collSegWorldZ0 = cInner.f;
    this_->chordX1 = curZ.f;        pFort->collSegWorldX1 = curZ.f;
    this_->chordZ1 = hullCur.f;     pFort->collSegWorldZ1 = hullCur.f;
    return 1;
}
RE_REPLACE_SIG(0x00438ea0, CTerrainObstacle_ClipEdgesAgainstSweptBox, "fortress.cpp", "81ec800000");

// 0x004387d0: __thiscall(CFortress *this_, SAngleInterval *intervals, int32_t
// nMode), RET 0x8 (P097g_prep; audit OK; SELF-TESTED 200 cases). nMode is NEVER
// read in the body (only its CALL site 00437c7f gates on it). Tests the fortress
// swept box (built ahead of the fortress by a braking-lookahead time) against the
// terrain chunk array g_TerrainChunkArray_5b7538; per overlapping polygon it keeps
// the edges straddling the intersection AABB via the 0x00558908 outcode table,
// clips the box quad through ClipQuadEdgesToAABB 0x0049a5f0 and calls
// CTerrainObstacle_ClipEdgesAgainstSweptBox 0x00438ea0 above. On a hit the impacted
// edge spans (0x004397f0 appends) are walked: every front-facing span edge carves
// its heading wedge (atan2 +- the half-angle of the inflated collision radius) out
// of the caller's interval array through AngleIntervalList_SubtractWedge 0x004396c0,
// twice per edge when ang0 > ang1 (second call at start - 2*pi, like the s112
// scans' wedge tails at 004381b0/00438229). Returns bHit -> caller stores it in
// scriptI1bac (the terrain trigger of CFortress_UpdateObstacleAvoidanceSteering).
int32_t __attribute__((thiscall)) CFortress_CheckTerrainAvoidanceAndCollision(
        CFortress *this_, SAngleInterval *intervals, int32_t nMode)
{
    (void)nMode;                                         // see header comment
    this_->nTerrainImpactSpans = 0;                      // entry clear 004387dd-ish

    // 0x004387dd..0x00438831: braking lookahead time. FCOMP 0.0 + TEST AH,0x40
    // (JZ -> compute): the ZERO value is taken when C3, i.e. equal OR unordered
    // (M138j: a NaN decelRate264 takes the zero path, == alone would compute).
    float lookaheadTime;
    if (x87_c3((ld)this_->decelRate264, 0.0L)) {         // 004387e3/e9/f5-7fa
        lookaheadTime = 0.0f;
    } else {
        ld sp = (ld)this_->f250;
        if (x87_c0(sp, 0.0L)) sp = -sp;                  // 0043880a/12: FCHS on C0 (incl. NaN)
        ld denom = ((ld)g_fTerrainBrakingScale_589ae4 * (ld)this_->decelRate264)
                 / (ld)this_->scriptF1ba0;               // FDIV (0 -> inf, kept)
        lookaheadTime = (float)(sp / denom);
    }

    // 0x00438833..0x0043884b: the swept box lands in this_->sweptBox2_4684.
    CFortress_BuildSweptCollisionBox2D(this_, lookaheadTime,
                                       g_fTerrainSweptBoxWidth_589ae8,
                                       &this_->sweptBox2_4684);
    SSweptCollisionBox2D *pBox = &this_->sweptBox2_4684;

    // 0x00438850..0x004388a5: debug draw of the box outline (editor flag gate).
    if (g_574b48 != 0) {
        Wireframe3D_AddHorizontalLineSegment(&pBox->afCorners[0][0],
                                             &pBox->afCorners[1][0], g_uColor6_57695d);
        Wireframe3D_AddHorizontalLineSegment(&pBox->afCorners[1][0],
                                             &pBox->afCorners[2][0], g_uColor6_57695d);
        Wireframe3D_AddHorizontalLineSegment(&pBox->afCorners[2][0],
                                             &pBox->afCorners[3][0], g_uColor6_57695d);
        Wireframe3D_AddHorizontalLineSegment(&pBox->afCorners[3][0],
                                             &pBox->afCorners[0][0], g_uColor6_57695d);
    }

    // 0x004388aa..0x00438b3d: obstacles (pointer elements) x polygons.
    CDynArray *arr = g_TerrainChunkArray_5b7538;         // 004388b3
    int32_t bHit = 0;
    int32_t iObs = 0;
    int32_t nObs = (arr != NULL) ? arr->nCount : 0;      // 004388bb-c7
    if (nObs > 0) {
        do {
            // inline slot lookup, same shape as world.cpp DynArr_SlotPtr
            // (00438e8d-98 out-of-line helper): NULL -> NULL, idx < 0 -> count-1,
            // idx >= count -> NULL, else data + stride*idx.
            CTerrainObstacle **ppSlot;
            if (arr == NULL) ppSlot = NULL;
            else if (iObs < 0)
                ppSlot = (CTerrainObstacle **)(arr->pData
                          + (size_t)arr->nElemSize * (uint32_t)(arr->nCount - 1));
            else if (iObs < arr->nCount)
                ppSlot = (CTerrainObstacle **)(arr->pData
                          + (size_t)arr->nElemSize * (uint32_t)iObs);
            else ppSlot = NULL;
            CTerrainObstacle *obs = *ppSlot;

            if (obs->nPolygons != 0 && obs->nPolygons > 0) {   // 004388f5-00438912
                int32_t iPoly = 0;
                uint32_t polyOff = 0;
                do {
                    STerrainPolygon *poly = (STerrainPolygon *)
                        ((uint8_t *)obs->pPolygons + polyOff);  // 0043891c-21
                    // 00438927-0x0043898d: bounding circle (dx goes through a float
                    // slot, dz does not) + AABB overlap. M144-48: the flag tests decide
                    // NaN landing - 0043893f TEST AH,0x1 (enter on LT-or-NaN), 00438952/
                    // 74 TEST AH,0x1; JNZ (enter on ordered >=), 00438963/85 TEST
                    // AH,0x41; JZ (enter on LE-or-NaN). So each operand pair uses the
                    // C operator whose NaN answer equals the asm's branch.
                    ld dz = (ld)pBox->fCenterZ - (ld)poly->centerZ;
                    ld dx = (ld)pBox->fCenterX - (ld)poly->centerX;
                    float dxf = (float)dx;               // FSTP slot
                    ld distSq = dx * (ld)dxf + dz * dz;
                    if (!(distSq >= (ld)poly->radiusSq)
                        && pBox->fMaxX >= poly->minX && !(pBox->fMinX > poly->maxX)
                        && pBox->fMaxZ >= poly->minZ && !(pBox->fMinZ > poly->maxZ)) {
                        // 00438993..0x00438a03: the intersection rectangle. FCOMPP +
                        // TEST AH,0x1; JZ (min selects poly on ordered >=, pBox on
                        // LT-or-NaN) at 00438999/cf; FCOMPP + TEST AH,0x41; JNZ (max
                        // selects poly on LE-or-NaN, pBox on ordered >) at 004389b4/ea.
                        float ixMin = !(poly->minX >= pBox->fMinX) ? pBox->fMinX : poly->minX;
                        float ixMax = !(poly->maxX > pBox->fMaxX) ? poly->maxX : pBox->fMaxX;
                        float izMin = !(poly->minZ >= pBox->fMinZ) ? pBox->fMinZ : poly->minZ;
                        float izMax = !(poly->maxZ > pBox->fMaxZ) ? poly->maxZ : pBox->fMaxZ;

                        // 00438a0a..0x00438a69: 3x3 outcodes of the vertices (0..8)
                        // into the obstacle's scratch code array.
                        obs->nCandidateEdges = 0;
                        if (poly->nVerts > 0) {
                            int32_t vi = 0;
                            uint32_t vOff = 0;
                            do {
                                Vec3f *pv = (Vec3f *)((uint8_t *)poly->pVerts + vOff);
                                int32_t code = 0;
                                // M144-48: TEST AH,0x1; JNZ skip at 00438a1d/3e (bit on
                                // ordered >= only) and TEST AH,0x41; JNZ skip at
                                // 00438a2f/4f (bit on ordered > only) - NaN sets
                                // C0/C3, so the code bits stay 0: use plain >= / >.
                                if (pv->x >= ixMin) code = 1;
                                if (pv->x > ixMax) code += 1;
                                if (pv->z >= izMin) code += 3;
                                if (pv->z > izMax) code += 3;
                                vi++;
                                vOff += sizeof(Vec3f);
                                obs->pVertCodes[vi - 1] = code;
                            } while (vi < poly->nVerts);
                        }

                        // 00438a6d..0x00438ab1: edges whose ENDPOINTS' code pair is
                        // accepted by the 9x9 table at 0x00558908 become candidates.
                        int32_t nV = poly->nVerts;
                        int32_t ei = 0;
                        if (nV > 0) {
                            do {
                                int32_t nxt = ei + 1;
                                int32_t w = (nxt != nV) ? nxt : 0;
                                int32_t *pc = obs->pVertCodes;
                                if (g_aTerrainOutcodeEdgeTab_558908[pc[w] * 9 + pc[ei]] != 0) {
                                    obs->pCandidateEdges[obs->nCandidateEdges] = ei;
                                    obs->nCandidateEdges = obs->nCandidateEdges + 1;
                                }
                                nV = poly->nVerts;       // re-read at loop bottom
                                ei = nxt;
                            } while (ei < nV);
                        }

                        // 0x00438ab3..0x00438b2c: hull-clip the box quad, then the
                        // straddle tests of 0x00438ea0 on the candidate edges.
                        if (obs->nCandidateEdges != 0) {
                            ClipQuadEdgesToAABB(this_, ixMin, izMin, ixMax, izMax,
                                                &pBox->afCorners[0][0]);
                            if (this_->hullEdgeCount != 0) {
                                if (CTerrainObstacle_ClipEdgesAgainstSweptBox(
                                        obs, this_, poly, pBox) != 0) {
                                    arr = g_TerrainChunkArray_5b7538;  // global re-read
                                    bHit = 1;
                                    break;
                                }
                            }
                        }
                        arr = g_TerrainChunkArray_5b7538; // re-read after the polygon
                    }

                    iPoly++;                             // 00438afc-0x00438b17
                    polyOff += (uint32_t)sizeof(STerrainPolygon);
                } while (iPoly < obs->nPolygons);
            }

            iObs++;                                      // 00438b32-3d
        } while (iObs < nObs);
    }

    // 0x00438b43..0x00438e79: only when something was hit, walk the recorded edge
    // spans and carve the blocked heading wedges.
    if (bHit != 0 && this_->nTerrainImpactSpans > 0) {
        int32_t iSpan = 0;
        STerrainImpactSpan *span = &this_->terrainImpactSpans[0];
        do {
            STerrainPolygon *poly = span->pPoly;
            int32_t spanLen = span->nEndEdge - span->nStartEdge;
            int32_t nV = poly->nVerts;
            if (spanLen < 0) spanLen += nV;              // wrap-around span 00438b84-8c

            int32_t step = 0;
            if (spanLen >= 0) {                          // 00438b92 (always taken now)
                do {
                    // 00438b98..0x00438bb5: wrap the two vertex indices mod nVerts
                    // (compare-subtract loops, NOT idiv).
                    int32_t i0 = step + span->nStartEdge;
                    while (i0 >= nV) i0 -= nV;
                    int32_t i1 = i0 + 1;
                    while (i1 >= nV) i1 -= nV;

                    // 00438bb7..0x00438cc7: segment endpoints at the weather-cam plane
                    // +1 (ground altitude), distances and angular half-widths. The
                    // dx/dz products go through float slots EXCEPT dz0, and dist0 has
                    // NO float slot between FDIV/FMUL (only dist1's dz side).
                    float altY = g_DefaultWeatherCamY_589a84 - g_fNegOne_53bd40;
                    Vec3f *pv = poly->pVerts;
                    Vec3f segP0 = { pv[i0].x, altY, pv[i0].z };   // FSTP record slots
                    Vec3f segP1 = { pv[i1].x, altY, pv[i1].z };

                    ld dx0 = (ld)segP0.x - (ld)this_->posX;
                    ld dz0 = (ld)segP0.z - (ld)this_->posZ;
                    ld dx1 = (ld)segP1.x - (ld)this_->posX;
                    ld dz1 = (ld)segP1.z - (ld)this_->posZ;
                    float dx0f = (float)dx0;             // FSTP slots
                    float dx1f = (float)dx1;
                    float dz1f = (float)dz1;
                    ld dist0Sq = dx0 * (ld)dx0f + dz0 * dz0;
                    ld dist1Sq = dx1 * (ld)dx1f + dz1 * (ld)dz1f;
                    float dist0 = (float)x87_fsqrt(dist0Sq); // FSQRT + FSTP slot
                    float dist1 = (float)x87_fsqrt(dist1Sq);
                    float effRadius = (float)(((ld)this_->radius * (ld)this_->scriptF1ba0
                                               * (ld)g_fTerrainAvoidRadiusScale_589adc)
                                              - (ld)g_fTerrainRadiusBias_53be40);
                    float half0 = FastMath_Atan2(effRadius, dist0);  // FSTP'd slot
                    float half1 = FastMath_Atan2(effRadius, dist1);

                    if (g_574b48 != 0)                  // 0x00438ccb-0x00438cde draw
                        Wireframe3D_Add3DLineSegment(&segP0.x, &segP1.x, g_uColor7_57695b);

                    // 0x00438ce3..0x00438d24: front-facing 2D cross product (all
                    // in-register, compared against dword 0.0 -> strict >, unordered
                    // skips).
                    ld cross = ((ld)segP0.x - (ld)segP1.x) * ((ld)this_->posZ - (ld)segP0.z)
                             - ((ld)segP0.z - (ld)segP1.z) * ((ld)this_->posX - (ld)segP0.x);
                    if (cross > (ld)g_fZero_53bd3c) {
                        // 0x00438d2a..0x00438e43: heading +- half-angle; both angles
                        // normalized to [0,2pi) by 0x004adac0, then one or two wedges.
                        float ang0 = (float)(FastMath_Atan2(segP0.x - this_->posX,
                                                               segP0.z - this_->posZ)
                                             - (ld)half0);
                        float ang1 = (float)(FastMath_Atan2(segP1.x - this_->posX,
                                                               segP1.z - this_->posZ)
                                             + (ld)half1);
                        FastMath_NormalizeAngleRadians(&ang0);
                        FastMath_NormalizeAngleRadians(&ang1);
                        // 00438d98-0x00438da5: FCOMP + TEST AH,0x41 + JNZ - the double
                        // path is taken when ang0 > ang1 STRICTLY; NaN (C0|C3 set) goes
                        // to the single path. M138j: C now says `ang0 > ang1` (the old
                        // !(<=) form put NaN in the double path, which the asm does not).
                        if (ang0 > ang1) {
                            float sweep = (float)(((ld)ang1
                                    - (ld)g_fPi_53bd28 * (ld)g_fNegTwo_53bdf0)
                                    - (ld)ang0);         // 00438d8x FSUBR/FSUB pair
                            AngleIntervalList_SubtractWedge(this_, ang0, sweep, intervals);
                            float start2 = (float)((ld)ang0
                                    - ((ld)g_fPi_53bd28 + (ld)g_fPi_53bd28));
                            AngleIntervalList_SubtractWedge(this_, start2, sweep, intervals);
                        } else {
                            float sweep = ang1 - ang0;   // plain float pair
                            AngleIntervalList_SubtractWedge(this_, ang0, sweep, intervals);
                            float start2 = (float)((ld)ang0
                                    - (ld)g_fPi_53bd28 * (ld)g_fNegTwo_53bdf0);
                            AngleIntervalList_SubtractWedge(this_, start2, sweep, intervals);
                        }
                    }

                    step++;                              // 0x00438e48-0x00438e5b
                } while (step <= spanLen);               // INCLUSIVE end edge
            }

            iSpan++;                                     // 0x00438e61-0x00438e79
            span++;
        } while (iSpan < this_->nTerrainImpactSpans);
    }

    return bHit;                                         // EAX at 0x00438e8a
}
RE_REPLACE_SIG(0x004387d0, CFortress_CheckTerrainAvoidanceAndCollision, "fortress.cpp", "83ec445355");

// 0x00437c30: __thiscall(CFortress *this_, int32_t bCheckTerrain, int32_t
// bCheckFortress, int32_t bCheckHazards), RET 0xC (P097d; NOT TESTABLE - the
// four scan callees walk the live world). ASM-CHECKED IN FULL session 111:
// SUB ESP,0x180 = 32 SAngleInterval at frame base E-0x180 (call LEAs 00437c78/
// 00437c95/00437cb3/00437ce4); the zero loop 00437c60-6a (base+0x8, stride 0xC)
// clears ONLY each record's +0x08 active flag - start/end angles stay
// uninitialised exactly as in the original; 1ba8/1bac/1bb0 zeroed at 00437c42-56;
// arg1 gates 0x004387d0 -> +0x1bac, arg2 gates 0x00438250 -> +0x1ba8, arg3 gates
// 0x00437d00 -> +0x1bb0; bAnyDynamic = (1ba8 || 1bb0) ? 1 : 0 (00437cc6-00437ce3,
// the 1bac terrain trigger is NOT part of it); CALL 0x00439260(intervals, bAny-
// Dynamic) at 00437ceb.
void __attribute__((thiscall)) CFortress_UpdateObstacleAvoidanceSteering(CFortress *this_,
        int32_t bCheckTerrain, int32_t bCheckFortress, int32_t bCheckHazards)
{
    SAngleInterval intervals[32];                              // SUB ESP,0x180 00437c30

    this_->scriptI1ba8 = 0;                                    // 00437c42
    this_->scriptI1bac = 0;                                    // 00437c4c
    this_->scriptI1bb0 = 0;                                    // 00437c56

    for (int i = 0; i < 32; ++i) {                             // 00437c60-00437c6a
        intervals[i].nActive = 0;
    }

    if (bCheckTerrain != 0) {                                  // 00437c6c-00437c75
        this_->scriptI1bac = CFortress_CheckTerrainAvoidanceAndCollision(
            this_, intervals, bCheckTerrain);                  // CALL 0x004387d0 00437c7f
    }
    if (bCheckFortress != 0) {                                 // 00437c8a-00437c93
        this_->scriptI1ba8 = CFortress_CheckFortressAvoidance(
            this_, intervals, bCheckFortress);                 // REBUILT (s112) 0x00438250 00437c9d
    }
    if (bCheckHazards != 0) {                                  // 00437ca8-00437cb1
        this_->scriptI1bb0 = CFortress_CheckProjectileHazardAvoidance(
            this_, intervals, bCheckHazards);                  // REBUILT (s112) 0x00437d00 00437cbb
    }

    int32_t bAnyDynamic =                                      // 00437cc6-00437ce3
        (this_->scriptI1ba8 != 0 || this_->scriptI1bb0 != 0) ? 1 : 0;
    CFortress_ApplyAvoidanceSteeringOverride(this_, intervals, bAnyDynamic);  // 00437ceb
}
RE_REPLACE_SIG(0x00437c30, CFortress_UpdateObstacleAvoidanceSteering, "fortress.cpp", "81ec800100");

// ================= P097c (I111 chunk 2, s111): pending build actions =================
// Not-yet-rebuilt callees of 0x00437210 (names per the AI catalog, part_03; the
// call shapes below are pinned by THIS session's asm dump of 0x00437210):
// CFortress_DeductResourceCost 0x0043b010 REBUILT (I112 s116 P098e) - forward
// declaration next to CFortress_CanAffordResourceCost at 0x0043aec0 above.
#define CFortress_SelectHighestPriorityRepairBlueprint                                 \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429d20)
#define SoundPlayChannel                                                               \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)
// 0x00589958/0x0058995c build-time globals; same names as d3dapp.cpp:14170-14171.

// All (int)float conversions go through x87_ftol (CALL 0x005283d0 = MSVC __ftol,
// FISTP truncation): cooldown stores from g_fNormal/FortifiedTileBuildTime and
// the def fBuildDelay44 * 0.5. The camera gate [[0x005bde80]] is DEREFERENCED
// UNGUARDED (004372a3/004372f6/...), exactly as the original.

// 0x00437210: __thiscall(CFortress *this_), RET 0 (P097c; NOT TESTABLE - Mem_Alloc/
// CompCtor heap, live sound+camera globals, six rebuilt callee bodies over live
// grids). ASM-CHECKED IN FULL session 111 (asm.py dump; jump table 0x00437894,
// cases 1..5; every deviation from the prep listed in the comments):
//   +0x13c hex action 0..5, +0x140/144 coords pair, +0x148 hex cooldown,
//   +0x14c unit action, dword@+0x150 unit cooldown (byte150 slot dword view),
//   +0x154/158 unit coords, dword@+0x15c facing, +0x160 def, dword@+0x164 slot,
//   dword@+0x168 is-repair flag (all dword views follow the P096j pattern).
void __attribute__((thiscall)) CFortress_ProcessPendingBuildActions(CFortress *this_)
{
    int32_t bridgePair[2];                                   // LEA [ESP+0x14]/[ESP+0x18]

    // 0043721b-00437247: hex/unit cooldown ticks: >0 dec, else store 0.
    int32_t v = this_->field148;
    this_->field148 = (v > 0) ? v - 1 : 0;
    v = *(int32_t *)&this_->byte150;
    *(int32_t *)&this_->byte150 = (v > 0) ? v - 1 : 0;

    int32_t *pHex = (int32_t *)&this_->field140;             // LEA ESI,[EBP+0x140]
    switch (*(int32_t *)&this_->byte13c) {                   // 0043724d, table 00437894
    case 1:                                                  // 00437263
        if (this_->field148 == 0) {
            *(int32_t *)&this_->byte13c = 0;                 // 0043726f
        }
        break;

    case 2: {                                               // 0043727a (EDI=1 at 00437286)
        if (this_->field148 != 0) break;
        int32_t nStatus = CFortress_ValidateHexAction(this_, pHex, 1, 0, 1, 0, 1); // 00437299
        if (nStatus == 6) {                                  // 004372a3
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;            // 004372a3-004372b0
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 8);      // CALL 0x005220f0 004372ba
            }
            CFortress_AddOrFortifyHex(this_, pHex, 2, 0);    // 004372c5
            *(int32_t *)&this_->byte13c = 1;                 // 004372ca
            // shared tail LAB_00437490 (reached also from case 3 bridge-6):
            this_->field148 = x87_ftol((ld)g_fNormalTileBuildTime);   // FLD 589958+ftol
            CFortress_DeductResourceCost(this_, this_->fActionCost46f4,
                                         this_->fActionCost46f8,
                                         this_->fActionCost46fc);     // 004374b8
            break;
        }
        if (nStatus == 8) {                                  // 004372d5
            nStatus = CFortress_FindNextBridgeHexToBuild(this_, pHex[0], pHex[1],
                                                         bridgePair);  // 004372e8
            if (nStatus == 6) {                              // 004372f6
                CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                    ->targetFortress;
                if (mf != 0 && mf == this_) {
                    SoundPlayChannel(g_SoundMgr_5b78c8, 8);  // 0043730e
                }
                CFortress_AddOrFortifyHex(this_, bridgePair, 2, 0);   // 0043731d
                // NO +0x13c write on this path
                this_->field148 = x87_ftol((ld)g_fNormalTileBuildTime); // 00437322-2d
                CFortress_DeductResourceCost(this_, this_->fActionCost46f4,
                                             this_->fActionCost46f8,
                                             this_->fActionCost46fc);  // 0043734a
                break;
            }
            if (nStatus == 2) {                              // 004374c2 -> 0043761b
                *(int32_t *)&this_->byte13c = 1;
            }
            break;                                           // other: no write 004374c2
        }
        if (nStatus == 7) {                                  // 00437354
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 8);      // 00437374
            }
            CFortress_HealHex(this_, pHex, 0);               // 0043737d
            this_->field148 = x87_ftol((ld)g_fNormalTileBuildTime);   // 00437382-99
            *(int32_t *)&this_->byte13c = 1;                 // 004373aa (EDI, before CALL)
            CFortress_DeductResourceCost(this_, this_->fActionCost46f4,
                                         this_->fActionCost46f8,
                                         this_->fActionCost46fc);     // 004373b0
            break;
        }
        *(int32_t *)&this_->byte13c = 1;                     // 00437533 (EDI = 1)
        break;
    }

    case 3: {                                               // 004373ba (EDI=1 at 004373c6)
        if (this_->field148 != 0) break;
        int32_t nStatus = CFortress_ValidateHexAction(this_, pHex, 1, 1, 1, 0, 1); // 004373d9
        if (nStatus == 6) {                                  // 004373e3
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 8);      // 004373fb
            }
            CFortress_AddOrFortifyHex(this_, pHex, 3, 0);    // 00437406
            *(int32_t *)&this_->byte13c = 1;                 // 0043740b
            this_->field148 = x87_ftol((ld)g_fFortifiedTileBuildTime); // FLD 58995c 00437411
            CFortress_DeductResourceCost(this_, this_->fActionCost46f4,
                                         this_->fActionCost46f8,
                                         this_->fActionCost46fc);     // 00437439
            break;
        }
        if (nStatus == 8) {                                  // 00437443
            nStatus = CFortress_FindNextBridgeHexToBuild(this_, pHex[0], pHex[1],
                                                         bridgePair);  // 0043745a
            if (nStatus == 6) {                              // 00437464
                CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                    ->targetFortress;
                if (mf != 0 && mf == this_) {
                    SoundPlayChannel(g_SoundMgr_5b78c8, 8);  // 0043747c
                }
                CFortress_AddOrFortifyHex(this_, bridgePair, 2, 0);   // 0043748b
                // falls into shared LAB_00437490: NORMAL time + deduct, no +0x13c
                this_->field148 = x87_ftol((ld)g_fNormalTileBuildTime);
                CFortress_DeductResourceCost(this_, this_->fActionCost46f4,
                                             this_->fActionCost46f8,
                                             this_->fActionCost46fc); // 004374b8
                break;
            }
            if (nStatus == 2) {                              // 004374c2 -> 0043761b
                *(int32_t *)&this_->byte13c = 1;
            }
            break;                                           // other: no write
        }
        if (nStatus == 7) {                                  // 004374d0
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 8);      // 004374ed
            }
            CFortress_HealHex(this_, pHex, 1);               // 004374f6 (arg = EDI = 1)
            this_->field148 = x87_ftol((ld)g_fFortifiedTileBuildTime); // 004374fb-512
            *(int32_t *)&this_->byte13c = 1;                 // 00437523 (EDI, before CALL)
            CFortress_DeductResourceCost(this_, this_->fActionCost46f4,
                                         this_->fActionCost46f8,
                                         this_->fActionCost46fc);     // 00437529
            break;
        }
        *(int32_t *)&this_->byte13c = 1;                     // 00437533
        break;
    }

    case 4:                                                  // 0043753e
        if (this_->field148 != 0) break;
        {
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 8);      // 00437562
            }
        }
        this_->field148 = x87_ftol((ld)g_fNormalTileBuildTime);       // 00437567-72
        if (g_bMultiplayerMode_5b8868 == 0 && g_bSkipTerrainRender_5b7888 == 0) {
            CFortress_DestroyHexAndCheckCalving(this_, pHex, 1, 0, 0, 0, 0, 0); // 0043759a
        } else {
            CFortress_DestroyHexAndCheckCalving(this_, pHex, 0, 0, 0, 0, 0, 0); // 004375b0
        }
        *(int32_t *)&this_->byte13c = 1;                     // 0043761b (literal 1)
        break;

    case 5:                                                  // 004375b7
        if (this_->field148 != 0) break;
        {
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 8);      // 004375d7
            }
        }
        this_->field148 = x87_ftol((ld)g_fNormalTileBuildTime);       // 004375dc-e7
        // arg2 = 1 only while BOTH 0x005b8868 (multiplayer mode) and 0x005b7888
        // (skip terrain render) are zero - order of the byte tests 004375ed-75fd
        CFortress_SellOrStripHexOrUnit(
            this_, pHex,
            (g_bMultiplayerMode_5b8868 == 0 && g_bSkipTerrainRender_5b7888 == 0) ? 1 : 0,
            0);                                              // 00437616
        *(int32_t *)&this_->byte13c = 1;                     // 0043761b
        break;

    default:
        break;                                               // 00437256 JA / caseD_0 00437625
    }

    // 00437625: unit build/rebuild part. Reached by EVERY hex-path exit too
    // (no early RET in the original - "return" here matches the JMP 0043788a).
    int32_t nUnitAction = this_->buildActive14c;
    if (nUnitAction == 0) {                                  // 0043762d
        return;
    }
    if (nUnitAction == 1) {                                  // 0043787c
        if (*(int32_t *)&this_->byte150 == 0) {
            this_->buildActive14c = 0;
        }
        return;
    }
    if (nUnitAction != 2) {                                  // 0043763b
        return;
    }

    if (*(int32_t *)&this_->byte168 != 0) {                  // 00437641 is-repair
        // 00437649-52: the camera controller slot is DEREFERENCED UNGUARDED;
        // cam+0x38 (mode38, the game/build/delete/inspect/repair UI mode) non-
        // zero cancels the queued rebuild.
        CCameraController *cam = (CCameraController *)g_pCameraController_5bde80;
        if (cam->mode38 != 0) {
            this_->buildActive14c = 0;                       // 00437884
            return;
        }
    }
    if (*(int32_t *)&this_->byte150 != 0) {                  // 00437658
        return;
    }

    int32_t *pUnit = (int32_t *)&this_->field154;            // LEA ESI,[EBP+0x154] 00437670
    // M144-49 STALE_LOAD row TRUE: the original RE-LOADS [EBP+0x15c]/[EBP+0x160]
    // fresh in front of EVERY call (0x00437664/6a footprint, 0x00437689/8f
    // CanPlace after CALL 0x004363f0, 0x004376e1/e7 CompCtor after Mem_Alloc,
    // 0x0043783e after CALL 0x00429d20 for the cost triplet) - a callee that
    // re-selects the blueprint (0x00429d20 = SelectHighestPriorityRepairBlueprint)
    // legitimately changes them. One cached local would hand a stale def/facing
    // to the later calls, so each site reads the fields directly.
    int32_t nFoot = CFortress_BuildMissingHexesForUnitFootprint(
        this_, pUnit, *(int32_t *)&this_->byte15c, this_->buildDef160);
                                                       // CALL 0x004363f0 0043767b
    if (nFoot != 6) {
        if (nFoot == 2) {                                    // 00437869-6e
            this_->buildActive14c = 0;
        }
        return;                                              // other: no write
    }
    *(int32_t *)&this_->byte150 = 10;                        // 0043769c, BEFORE the call
    if (CFortress_CanPlaceUnitFootprint(this_, pUnit, *(int32_t *)&this_->byte15c,
                                        this_->buildDef160, 1) != 0) { // 00437689-9a
        {
            CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                ->targetFortress;
            if (mf != 0 && mf == this_) {
                SoundPlayChannel(g_SoundMgr_5b78c8, 9);      // PUSH 0x9, 004376cb
            }
        }
        // 004376d0: operator new(0x6a0) + component ctor; the thiscall ctor
        // returns its this in EAX (004376fc MOV ESI,EAX), so pComp keeps the
        // Mem_Alloc pointer.
        CFortressComponent *pComp =
            (CFortressComponent *)Mem_Alloc(0x6a0);          // 004376d0-76da
        if (pComp != 0) {
            // 0x004376e1/e7 re-read facing/def after the CALL 0x00523420
            CompCtor(pComp, this_, this_, pUnit, *(int32_t *)&this_->byte15c,
                     this_->buildDef160, 1, 0);         // 004376f7
        }

        if (*(int32_t *)&this_->byte168 != 0) {              // 00437702 REBUILD branch
            if (pComp == 0) {
                // 00437700-0043772d: the original stores ESI=0 on the new-fail
                // path and faults on MOV [ESI+0x180] in the rebuild branch.
                Strat_Fault(0x0043772d);
            }
            int32_t nSlot = *(int32_t *)&this_->byte164;     // 0043770c (entry index)
            uint8_t *pEntry = this_->queue530 + (size_t)nSlot * 0x58u; // EAX*8 0043771f-29
            // The blueprint fields are read as FULL DWORDs at entry+0x18/+0x1c/
            // +0x20 (00437722/733/744) although the save serializer copies 0x18/
            // 0x20 as BYTES (component.h:121-124) - same split precedent as the
            // +0x08 facing dword in CFortress_QueueUnitRebuildFromBlueprint:
            pComp->i180 = *(const int32_t *)(pEntry + 0x18);            // -> comp 0x180
            pComp->selectionFlags =                                     // 00437733-3e
                *(const uint32_t *)(pEntry + 0x1c) & 0xfffcu;            // -> comp 0x15c
            pComp->i194 = *(const int32_t *)(pEntry + 0x20);            // -> comp 0x194
            memcpy(pComp->targetQueue, pEntry + 0x24, 0x20);  // 8 dw 0043775c-6f -> 0x160
            memcpy(&pComp->f52c, pEntry + 0x44, 0x10);        // 4 dw 00437785-98 -> 0x52c
            // node54 (the repair "ghost" UI object) at entry+0x54:
            void **ppNode = (void **)(pEntry + 0x54);
            if (*ppNode != 0) {                              // 0043779a-004377a8
                if ((((const uint8_t *)*ppNode)[0x20] & 0x80u) != 0 &&
                    pComp->obj_144 != 0) {                   // 004377aa-004377be
                    *(uint32_t *)((uint8_t *)pComp->obj_144 + 0x20) |= 0x80u; // 004377c0
                }
                if (*ppNode != 0) {                          // 004377c3 re-read
                    typedef void (__attribute__((thiscall))
                                  *DeletingDtor)(void *, int32_t);
                    DeletingDtor dtor =
                        (DeletingDtor)((*(void ***)*ppNode)[0]); // vtable[0]: MOV EDX,[ECX] 004377c9, CALL [EDX]
                    dtor(*ppNode, 1);                        // PUSH 1; CALL [EDX] 004377cd
                }
                *ppNode = 0;                                 // 004377cf
            }
            this_->queueCount528 -= 1;                       // 004377d5-e4, always
            if (this_->i514 != 0) {                          // 004377ea auto-repair on
                *(int32_t *)&this_->byte150 =
                    x87_ftol((ld)pComp->def->fBuildDelay44
                             * (ld)g_fHalf_53bd34);          // FLD+FMUL+ftol 004377ec-00437800
            }
            // 00437806-00437835: close the queue gap; entries shift DOWN one slot,
            // 0x58 bytes of BIT copy each (REP MOVSD); the moved entry's node54
            // gets its +0xfc slot index rewritten. queueCount528 re-read per test.
            for (int32_t idx = nSlot; idx < this_->queueCount528; ++idx) {
                uint8_t *pDst = this_->queue530 + (size_t)idx * 0x58u;
                memcpy(pDst, pDst + 0x58, 0x58);             // 00437818-1b
                void *pMoved = *(void **)(pDst + 0x54);      // [EAX] AFTER the copy
                if (pMoved != 0) {
                    *(int32_t *)((uint8_t *)pMoved + 0xfc) = idx;   // 00437823
                }
            }
            CFortress_SelectHighestPriorityRepairBlueprint(this_);    // 00437839
        }

        // 0043783e-52: deduct the def's own cost triplet (cost10/14/18 FLOAT);
        // runs for NEW builds and rebuilds alike. 0x0043783e reloads [EBP+0x160]
        // AFTER CALL 0x00429d20 (00437839) - the selector may have re-pointed it.
        CComponentDef *pDefNow = this_->buildDef160;    // 0x0043783e MOV EAX,[EBP+0x160]
        CFortress_DeductResourceCost(this_, pDefNow->cost10, pDefNow->cost14,
                                     pDefNow->cost18);
    }
    this_->buildActive14c = 1;                               // 00437857 (also when
                                                             // CanPlace failed, 004376ad)
}
RE_REPLACE_SIG(0x00437210, CFortress_ProcessPendingBuildActions, "fortress.cpp", "83ec0c5355");

// ---- I112 chunk 1 (session 115): M098a P098a/P098b; audit: FIXED only the
// CWorldObstacle matrix row-stride (float[4][3] -> 16-B rows), which the repo's
// STerrainObstacleRec (m00..m32, s114 above) already satisfies. Prep structs
// CFortress / CFortressComponent / CDynArray / Vec3f REJECTED (component.h /
// containers.h / mathtypes.h already have them).
//
// The resource-deposit list node (head 0x005acc08; next +0x00 like the entity
// lists; def +0x144; world position +0x16c..+0x174). Def resource flags at
// dword +0x04; EvaluateTargetQuery cases 14-17 use masks 0x70000/0x10000/
// 0x20000/0x40000 (00439b56-bcf).
struct CResourceDepositDef {
    uint8_t  pad_00[0x04];
    uint32_t resourceFlags04;          // +0x04: TEST [EAX+0x4],EBP 0043a32d
};
static_assert(offsetof(CResourceDepositDef, resourceFlags04) == 0x04, "deposit def");
struct CResourceDeposit {
    CResourceDeposit *next;            // +0x00: 0043a372 MOV ESI,[ESI]
    uint8_t  pad_04[0x140];
    CResourceDepositDef *def;          // +0x144: 0043a327 MOV EAX,[ESI+0x144]
    uint8_t  pad_148[0x24];
    Vec3f pos;                         // +0x16c: 0043a336 LEA EDX,[ESI+0x16c]
};
static_assert(sizeof(CResourceDeposit) == 0x178, "deposit size");
static_assert(offsetof(CResourceDeposit, next) == 0x00 &&
              offsetof(CResourceDeposit, def) == 0x144 &&
              offsetof(CResourceDeposit, pos) == 0x16c, "deposit fields");
                                                                      // block, s554

// 0x00439fc0: __thiscall(CFortress *this_, const float *pWorldPos, float *pOutDist),
// RET 8 (P098a_prep; audit OK besides the struct-stride fix; SELF-TESTED 300 cases).
// World-position variant of CFortress_CheckTargetFortressRangeAndLOS 0x00439c50:
// no target-detection gate, then the same 2D distance (80-bit diffs, distSq keeps
// the ROUNDED dx/dz squares), the same FastMath_Atan2_ld bearing + heading +
// Normalize + fabs, the same piecewise front/side/rear weight (80-bit, kink at
// 80-bit pi/2) scaling the distance for the +0x1bc0 sensor gate, and the same
// i1bc8 LOS walk of the 0x005b7540 obstacle array with both segment endpoints at
// g_DefaultWeatherCamY_589a84 (0043a0e4-0043a2bb; body ranges 00439fd0..0043a2ee
// per P098a).
// M140i-5 (2026-11-22): x87-ok - x87expr 0x00439fc0 shows the same slot pattern as
// 0x00439c50 above (00439fe7/00439fed dx/dz slots, mixed distSq at 0043a00b); no change.
int32_t __attribute__((thiscall)) CFortress_CheckWorldPointRangeAndLOS(
    CFortress *this_, const float *pWorldPos, float *pOutDist)
{
    ld dZ = (ld)pWorldPos[2] - (ld)this_->posZ;          // 00439fd0-0043a00b
    ld dX = (ld)pWorldPos[0] - (ld)this_->posX;
    float fDz = (float)dZ;
    float fDx = (float)dX;
    *pOutDist = (float)x87_fsqrt(dX * (ld)fDx + dZ * (ld)fDz);

    ld atan = FastMath_Atan2(fDx, fDz);               // 0043a00d-0043a03c
    float relAngle = (float)(atan + (ld)this_->heading);
    FastMath_NormalizeAngleRadians(&relAngle);
    if (relAngle < g_fZero_53bd3c)
        relAngle = -relAngle;

    ld halfPi = (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34;  // 0043a040-0043a0bb
    const SSensorDirectionWeights *pW =
        &g_aSensorDirectionWeights_5463d8[this_->i1bbc];
    ld dirWeight;
    if ((ld)relAngle < halfPi) {
        ld t = ((ld)relAngle + (ld)relAngle) / (ld)g_fPi_53bd28;
        dirWeight = ((ld)pW->fSideWeight - (ld)pW->fFrontWeight) * t
                    + (ld)pW->fFrontWeight;
    } else {
        ld sub = (ld)relAngle - halfPi;
        ld t = (sub + sub) / (ld)g_fPi_53bd28;
        dirWeight = ((ld)pW->fRearWeight - (ld)pW->fSideWeight) * t
                    + (ld)pW->fSideWeight;
    }

    ld weightedDist = (ld)(*pOutDist) * dirWeight;      // 0043a0bd-0043a0de
    if (this_->i1bc8 == 0)
        return ((ld)this_->f1bc0 > weightedDist) ? 1 : 0;  // 0043a2d3-ee
    if (!((ld)this_->f1bc0 > weightedDist))
        return 0;

    float srcX = this_->posX;                           // 0043a0e4-0043a127
    float srcY = g_DefaultWeatherCamY_589a84;
    float srcZ = this_->posZ;
    float dstX = pWorldPos[0];
    float dstY = srcY;
    float dstZ = pWorldPos[2];

    CDynArray *pArr = g_pObstacleList_5b7540;           // 0043a12d-0043a2bb
    int32_t nCount = (pArr != NULL) ? pArr->nCount : 0;
    int32_t i = 0;
    if (nCount > 0) {
        do {
            STerrainObstacleRec *pNode =
                *(STerrainObstacleRec **)CDynArray_GetElementPtr(pArr, i);
            STerrainCollisionShape *pShape = pNode->pCollider;
            if (pShape != NULL) {
                // both endpoints into record-local space, then vtable+0x18
                // (same FPU-stack order as the 00439e12 chain in 0x00439c50)
                Vec3f vSrc, vDst, vHit;
                ld sX0 = (ld)srcX * (ld)pNode->m00 + (ld)srcY * (ld)pNode->m10;
                ld dZ20 = (ld)pNode->m20 * (ld)dstZ;
                ld dX00 = (ld)dstX * (ld)pNode->m00;
                vSrc.x = (float)(sX0 + (ld)pNode->m20 * (ld)srcZ + (ld)pNode->m30);
                ld sY0 = (ld)pNode->m01 * (ld)srcX + (ld)pNode->m11 * (ld)srcY;
                ld sZ0 = (ld)pNode->m02 * (ld)srcX + (ld)pNode->m12 * (ld)srcY;
                ld dZ21 = (ld)pNode->m21 * (ld)dstZ;
                vSrc.y = (float)(sY0 + (ld)pNode->m21 * (ld)srcZ + (ld)pNode->m31);
                ld sZ1 = sZ0 + (ld)pNode->m22 * (ld)srcZ;
                ld dX01 = (ld)pNode->m01 * (ld)dstX;
                vSrc.z = (float)(sZ1 + (ld)pNode->m32);
                ld dX1 = dX00 + (ld)pNode->m10 * (ld)dstY + dZ20;
                ld dY0 = dX01 + (ld)pNode->m11 * (ld)dstY;
                vDst.x = (float)(dX1 + (ld)pNode->m30);
                ld dY1 = dY0 + dZ21;
                ld dZ0 = (ld)pNode->m02 * (ld)dstX + (ld)pNode->m12 * (ld)dstY;
                ld dZ1 = dZ0 + (ld)pNode->m22 * (ld)dstZ;
                vDst.y = (float)(dY1 + (ld)pNode->m31);
                vDst.z = (float)(dZ1 + (ld)pNode->m32);
                if (pShape->pVtbl->pfnIntersectSegment(pShape, &vSrc, &vDst, &vHit) != 0)
                    break;
                pArr = g_pObstacleList_5b7540;          // header re-read per round
            }
            i++;
        } while (i < nCount);
    }
    return (i == nCount) ? 1 : 0;                       // 0043a2c1-0043a2d0
}
RE_REPLACE_SIG(0x00439fc0, CFortress_CheckWorldPointRangeAndLOS, "fortress.cpp", "83ec3c5356");

// 0x0043a310: __thiscall(CFortress *this_, SAITargetQueryContext *pCtx,
// uint32_t uResourceMask, float *pOutDist), RET 0xc (P098a_prep; audit OK;
// SELF-TESTED 300 cases). Walks the deposit list at 0x005acc08: skip unless
// def+0x04 & mask (0043a327-30); ask CFortress_CheckWorldPointRangeAndLOS at
// +0x16c (CALL 0043a340); of the visible ones keep the CLOSEST - 0043a34d-5a is
// FLD new / FCOMP best / FNSTSW / TEST AH,0x1 / JZ skip: the skip needs C0 CLEAR,
// i.e. ordered new >= best (M144-9: the old comment had this inverted). NaN sets
// C0, so an unordered (NaN) distance DOES overwrite pBest/fBestDist (0043a35c-62);
// unreachable via CFortress_CheckWorldPointRangeAndLOS (its 0043a2d3-ee gate
// f1bc0 > weightedDist is false for NaN, so a NaN candidate never returns 1);
// the FIRST winner stores
// unconditionally (TEST EDI JZ 0043a368). Winner -> pCtx+0x110 (MOV [EDX+0x110],
// EDI 0043a388; the SAITargetQueryContext field added in component.h) and
// FLD slot / FSTP [EAX] to *pOutDist (0043a384-8e); nothing found -> 0 with NO
// store (0043a378-7a).
int32_t __attribute__((thiscall)) CFortress_FindClosestVisibleResourceDeposit(
    CFortress *this_, SAITargetQueryContext *pCtx, uint32_t uResourceMask,
    float *pOutDist)
{
    CResourceDeposit *pBest = NULL;
    float fBestDist = 0.0f;                             // [E-0x4], set before read
    for (CResourceDeposit *pCur = (CResourceDeposit *)g_pObjListB_5acc08; pCur != NULL;  // contents view (was local g_pResourceDepositList_5acc08)
         pCur = pCur->next) {                           // 0043a314-21 / 0043a372-76
        if ((pCur->def->resourceFlags04 & uResourceMask) == 0)   // 0043a327-30
            continue;
        float fDist = 0.0f;
        if (CFortress_CheckWorldPointRangeAndLOS(this_, &pCur->pos.x, &fDist) == 0)
            continue;                                  // 0043a345-47
        if (pBest != NULL && fDist >= fBestDist)      // 0043a349-5a: JZ needs C0 CLEAR
            continue;                                 // (ordered new >= best); NaN -> update
        pBest = pCur;                                  // 0043a35c-62 / 0043a368-6e
        fBestDist = fDist;
    }
    if (pBest == NULL)
        return 0;                                      // 0043a378-7a
    pCtx->pClosestDeposit110 = pBest;                  // 0043a388
    *pOutDist = fBestDist;                             // 0043a384-8e
    return 1;                                          // 0043a390
}
RE_REPLACE_SIG(0x0043a310, CFortress_FindClosestVisibleResourceDeposit, "fortress.cpp", "515355568b");

// 0x0043a3b0: __thiscall(CFortress *this_), RET 0 (P098b_prep; audit OK;
// SELF-TESTED 400 cases). Core-overload escalation while the floatstone core is
// exposed. Skipped when flags(+0x10) bit 0x1000 set (TEST AH,0x10 0043a3b9-3f).
// now = (g_ClockPauseCount_5bd960 ? g_ClockPausedAt_5bd964
//       : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968), re-issued at EVERY
// test/store (0043a3c5-..): now - timer310 <= 8000 (0x1f40) -> alarm cue 0xD3 via
// SoundPlayChannel once per 1000 ms (0x3e8) and timer314 = now (0043a622-73);
// <= 10000 (0x2710) -> positional alarm SoundSetChannelPos(0xD3) once per 250 ms
// (0xfa) at (posX, g_DefaultWeatherCamY_589a84, posZ) (0043a5bf-0043a621); beyond
// 10000 ms the core detonates. The >10 s branch (0043a435-6a) first places SFX
// channel 0 at the ROTATED core offset: "sin" = FastMath_Cos((float)(heading -
// pi*0.5 in 80-bit)) then FastMath_Cos(heading); soundX = cosY*core.localPos.x +
// sin*core.localPos.z + posX and soundZ = cosY2*core.localPos.z + posZ -
// sin2*core.localPos.x, both with 80-bit products/sums rounded once at the FSTP
// (0043a474-0043a4e7), then SoundSetChannelPos(0, soundX, posY(+0x294), soundZ, 0)
// (0043a4df-0043a4f4). The core copies the fort's ownerId(+0x12d) into its
// last-attacker byte pad_3f8 when field130 + 0x7530 < now unsigned (same rule as
// lastHitTime3fc at 0042e102-112; 0043a4f9-561). Then unk3dc = 1, unk3e0 = 1,
// unk3e4 = 0, unk444 = 1 (the Alt+7 instakill set), field170 RAISEN to
// g_nCoreOverloadAlert_5464ac when below it (signed CMP), and flags2e0 |= 0x40000
// (0043a561-0043a5b7).
void __attribute__((thiscall)) CFortress_UpdateExposedCoreOverload(CFortress *this_)
{
    if ((this_->flags10 & 0x1000u) != 0)               // flags10 = +0x10 (P098b)
        return;                                        // 0043a3b9-3f

    if ((uint32_t)(
            ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
             : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968)
            - (uint32_t)this_->timer310) <= 0x1F40u) { // 0043a3f5 (<= 8000 ms)
        if ((uint32_t)(
                ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
                 : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968)
                - (uint32_t)this_->timer314) <= 0x3E8u)
            return;                                    // 0043a622-3d
        SoundPlayChannel(g_SoundMgr_5b78c8, 0xD3);        // 0043a63f-4a (canonical name)
        this_->timer314 = (int32_t)                    // 0043a64f-73 paused-or-clock
            ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
             : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        return;
    }
    if ((uint32_t)(
            ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
             : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968)
            - (uint32_t)this_->timer310) <= 0x2710u) { // 0043a406-2f (<= 10000 ms)
        if ((uint32_t)(
                ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
                 : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968)
                - (uint32_t)this_->timer314) <= 0xFAu)
            return;                                    // 0043a5bf-
        SoundSetChannelPos(g_SoundMgr_5b78c8, 0xD3, this_->posX,
                           g_DefaultWeatherCamY_589a84, this_->posZ, 0);  // 0043a5e0-01
        this_->timer314 = (int32_t)                    // 0043a606-21 / 0043a66b
            ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
             : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
        return;
    }

    // > 10 s: the core is gone - rotate its local offset by the fort heading with
    // the 80-bit yaw-minus-pi/2 argument (the pi*0.5 product never becomes a float
    // before FSUBR), 80-bit products, ONE rounding per channel coordinate.
    CFortressComponent *pCore = this_->coreComponent;  // [ESI+0xbc] 0043a435-6a
    ld halfPi = (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34;
    float fSin1 = FastMath_Cos((float)((ld)this_->heading - halfPi)); // 0043a435
    float fCos1 = FastMath_Cos(this_->heading);        // 0043a444
    ld termX = (ld)fCos1 * (ld)pCore->localPos.x;      // 0043a474-89
    ld termZ = (ld)fSin1 * (ld)pCore->localPos.z;
    ld sndX = (termX + termZ) + (ld)this_->posX;
    CFortressComponent *pCore2 = this_->coreComponent; // re-read 0043a47c
    float fSin2 = FastMath_Cos((float)((ld)this_->heading - halfPi)); // 0043a49a
    float fCos2 = FastMath_Cos(this_->heading);        // 0043a4a9
    ld termZ2 = (ld)fCos2 * (ld)pCore2->localPos.z;    // 0043a4c2-d7
    ld termX2 = (ld)fSin2 * (ld)pCore2->localPos.x;
    ld sndZ = (termZ2 + (ld)this_->posZ) - termX2;     // FSUBR order 0043a4dc-0043a4e7
    SoundSetChannelPos(g_SoundMgr_5b78c8, 0, (float)sndX, this_->posY,
                       (float)sndZ, 0);                // 0043a4df-0043a4f4

    if ((uint32_t)(this_->field130 + 0x7530u) <                       // 0043a4f9-561
            ((g_ClockPauseCount_5bd960 != 0) ? g_ClockPausedAt_5bd964
             : imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968))
        this_->coreComponent->pad_3f8 = this_->ownerId;

    this_->coreComponent->unk3dc = 1;                  // 0043a561-0043a5b7
    this_->coreComponent->unk3e0 = 1;
    this_->coreComponent->unk3e4 = 0;
    this_->coreComponent->unk444 = 1;
    if ((int32_t)this_->field170 < g_nCoreOverloadAlert_5464ac) // 0043a59f CMP; 0043a5a5 JGE
        this_->field170 = g_nCoreOverloadAlert_5464ac;
    this_->flags2e0 |= 0x40000u;
}
RE_REPLACE_SIG(0x0043a3b0, CFortress_UpdateExposedCoreOverload, "fortress.cpp", "83ec105355");

// Tier floatstone-radius table (the 0x00576988 CComponentDef-style stride 0x268
// block starts at 0x00576850; read by 0x0043ad74 FLD [77*t*4? -> t*0x268]+0x576850).
#define g_afFloatstoneTierRadii_576850 ((const float (*)[154])(uintptr_t)0x00576850u)
// Cost constants: values -2.0 / -10.0 read at 0x0043bdd6 / 0x0043bdc6 in the
// V098b session (docs/rebuild_progress.md M098b row); the P098d prep's "-4/-9"
// comments were WRONG (the ADDRESSES are right - the 0x0043aec0 differential
// 500/500 proves the operand slots; the stock-side 4.0/9.0 at 0x0053bd54/
// 0x0053bd70 are separately confirmed by the same row).
// s116 re-verified by Ghidra read_memory 0x0053be40 len 24: 0x0053be44=10.0f,
// 0x0053be48=-2.0f (C0800000), 0x0053be4c=-10.0f (C1100000), 0x0053be50=1/9f
// (3DE38E39 - exact 1/9, used by the 0x0043b010 proportional split).

// 0x0043ad40: __thiscall(CFortress *this_), RET 0 (P098d_prep; audit OK;
// SELF-TESTED 300 cases; ASM READ THIS SESSION 0043ad40-0043ade6, loop form
// re-verified: outer col +4 (EBX/EDI), inner row +0x80 = full 32x32 scan; the
// component pointer lives at [ECX] = hexGrid[row][col] and its flag at
// [ECX+0x29fc] = hexFlags[row][col]). Can the core floatstone DOWNGRADE a tier?
// No core or tier 8 -> 3. Tier radius = g_afFloatstoneTierRadii_576850[tier][0]
// (LEA chain 0043ad5e-71 = tier*0x268). For every hex whose flag bit 0x10000 is
// set, if the centre-dist grid value is STRICTLY greater than that radius
// (FCOMP + TEST AH,0x41 skip): result 1 (set at 0043ada0 BEFORE the component
// test), and if the hex ALSO holds a component -> immediate 2 (0043add1).
// Returns 0 when every flagged hex fits inside the next-smaller radius.
int32_t __attribute__((thiscall)) CFortress_CanDowngradeFloatstone(CFortress *this_)
{
    CFortressComponent *pCore = this_->coreComponent;  // 0043ad41-4d
    if (pCore == NULL)
        return 3;
    int32_t nTier = pCore->i5d4;                       // 0043ad53-59
    if (nTier == 8)
        return 3;                                      // 0043ad5c JZ
    float fTierRadius = g_afFloatstoneTierRadii_576850[nTier][0]; // 0043ad74-7b
    int32_t nResult = 0;                               // EBP, 0 at 0043ad61
    for (int32_t col = 0; col < 32; ++col) {           // EBX/EDI +4 0043adbb-c7
        for (int32_t row = 0; row < 32; ++row) {       // ECX/ESI +0x80 0043ada9-b9
            if ((this_->hexFlags[row][col] & 0x10000u) == 0)   // [ECX+0x29fc] 0043ad85
                continue;
            float hexDist = g_afHexCenterDistGrid_5bc4f0[row][col]; // FLD [ESI]/slot
            if (hexDist > fTierRadius) {               // 0043ad91-9c strict ordered
                nResult = 1;                           // 0043ada0
                if (this_->hexGrid[row][col] != 0)     // MOV EAX,[ECX] 0043ad9e
                    return 2;                          // 0043add1
            }
        }
    }
    return nResult;                                    // 0043adc9
}
RE_REPLACE_SIG(0x0043ad40, CFortress_CanDowngradeFloatstone, "fortress.cpp", "518b81bc00");

// 0x0043adf0: __thiscall(CFortress *this_), RET 0 (P098d_prep; audit OK;
// NOT TESTABLE: every round destroys the farthest hex through
// CFortress_DestroyHexAndCheckCalving 0x0042e340 (game heap, net proxy, wall
// clock - see this file's header) and only THAT clears the flag that ends the
// scan; ASM READ THIS SESSION 0043adf0-0043aeba). Loop: while the core exists,
// scan the whole 32x32 grid (outer col +4, inner row +0x80 - same form as
// 0x0043ad40) for the hex whose centre-dist is STRICTLY greater than
// *boundaryRadius_c4 (FCOMP [EAX] 0043ae38-45) AND greater than the running max
// (FCOMP ST0 0043ae47-52); keep (row, col) as dwords [E-8]/[E-4]. When the round
// found nothing (FCOMP [0x0053bd3c] C3 at 0043ae83: max == 0.0 OR unordered ->
// exit) return, else CALL 0x0042e340(this_, hex, 0,0,0,0,0,0) and rescan.
void __attribute__((thiscall)) CFortress_TrimHexesOutsideFloatstoneRadius(CFortress *this_)
{
    if (this_->coreComponent == NULL)                  // 0043adf3-adff
        return;
    while (true) {
        float fMaxDist = g_fZero_53bd3c;               // FLD [0x0053bd3c] 0043ae09
        int32_t hex[2] = {0, 0};                       // [E-8]=row / [E-4]=col (0043ae5a/5e)
        for (int32_t col = 0; col < 32; ++col) {       // EDI/EBX +4 outer 0043ae74-81
            for (int32_t row = 0; row < 32; ++row) {   // ESI/EDX +0x80 inner 0043ae62-72
                if ((this_->hexFlags[row][col] & 0x10000u) == 0)   // 0043ae22
                    continue;
                // walk base 0043ae11 MOV EDI,0x5bc4f0, end 0043ae7b CMP
                // EDI,0x5bc570 = base + 0x80 (32 cols x +4, 0043ae74); row
                // stride +0x80 at 0043ae69 (s520 re-check: 5bc570 is the
                // END constant, the grid itself is the same 0x005bc4f0 as
                // CFortress_CanDowngradeFloatstone / ValidateHexAction use).
                float hexDist = g_afHexCenterDistGrid_5bc4f0[row][col]; // slot E-0x10
                if (hexDist > *this_->boundaryRadius_c4            // 0043ae30-45
                        && hexDist > fMaxDist) {                   // 0043ae47-52
                    fMaxDist = hexDist;                            // FSTP/FLD 0043ae54-56
                    hex[0] = row;
                    hex[1] = col;
                }
            }
        }
        if (fMaxDist == g_fZero_53bd3c)                // 0043ae83-8e (C3: == or NaN)
            break;
        CFortress_DestroyHexAndCheckCalving(this_, hex, 0, 0, 0, 0, 0, 0); // 0043ae90-a5
    }
}
RE_REPLACE_SIG(0x0043adf0, CFortress_TrimHexesOutsideFloatstoneRadius, "fortress.cpp", "83ec108b81");

// 0x0043aec0: __thiscall(CFortress *this_, float fOreCost, float fFloatstoneCost,
// float fCrystalCost), RET 0xc (P098d_prep; SELF-TESTED 500 cases). Can the
// fortress AFFORD this cost? PARAMETER SEMANTICS corrected in s115 per the
// V098a audit STEP 4(4) (docs/rebuild_progress.md M098a/M098b rows, proven via
// 0x0043c9a0 AddHarvestedResource: flag 0x10000 -> +0x1d68, so 1d68 = ORE stock,
// +0x1d70 = FLOATSTONE stock - the repo field name `floatstone` - and
// +0x1d6c = CRYSTAL; the stock PAIRINGS arg1<->1d68, arg2<->1d70, arg3<->1d6c
// are directly visible in the asm below). The prep's own "floatstone, ore"
// comment names were wrong and must not be copied.
// First the SKIRMISH BUDGET path: the object at
// 0x005b78d0 (g_pGameModeState_5b78d0 = g_pGameModeState_5b78d0 in globals.h)
// with bInGameMode16 == 0, fort isActive(+0x4700) != 0 and flags(+0x14) bit
// 0x800000 set (0043aec0-0043aef1): deficits convert to budget points out of
// SFortYardPool::resourcePool164 - an ore deficit ADDS diff*-2.0
// (0x0053be48, value read at 0x0043bdd6 in the V098b session; NOT -4.0 as the
// prep commented) points (credit, 0043aef7-0043af25, negative -> fail), a
// floatstone deficit SUBTRACTS (int32_t)diff at face value (0043af2b-4d,
// negative -> fail), crystal at or below stock SUCCEEDS immediately, else its
// deficit ADDS diff*-10.0 (0x0053be4c, read at 0x0043bdc6)
// and the sign of the budget decides (0043af53-85). bInGameMode16 == 0 with the
// gate failing -> 0 (0043af88-91); NULL object or bInGameMode16 != 0 -> the
// RESOURCE CONVERTER path: with flags2e0 bit 0x20000 (0043af93-0043aff6) compare
// the 80-bit cost fFloatstoneCost - (fOreCost*-2 + fCrystalCost*-10) against the
// 80-bit pool (stockFloatstone(1d70)*1 + stockOre(1d68)*4.0 + stockCrystal(1d6c)*
// 9.0 - the same 4/9 stock weights V098b proved at 0x0043bc90), SPILLED ONCE to
// a 32-bit float (FSTP dword 0043afe9) and FCOMP'd with the exact cost (0043afed);
// fits -> 1, else 0 (0043b002).
int32_t __attribute__((thiscall)) CFortress_CanAffordResourceCost(CFortress *this_,
    float fOreCost, float fFloatstoneCost, float fCrystalCost)
{
    SFortYardPool *pPool = (SFortYardPool *)(void *)g_pGameModeState_5b78d0;
    if (pPool != NULL) {
        if (pPool->bInGameMode16 == 0 && this_->isActive != 0
                && (this_->flags & 0x800000u) != 0) {  // 0043aec0-0043aef1
            int32_t nBudget = pPool->resourcePool164;  // MOV [0x005b78d0] -> +0x164
            // M142f: the three deficits go through CALL 0x005283d0 (__ftol = low
            // dword of a 64-bit chop, WRAPS out-of-int32 per M142e); a bare
            // (int32_t) cast saturates - an injected FLT_MAX ore cost showed it.
            if (fOreCost > this_->f1d68) {             // 0043aef7-0043af25 (1d68 ORE)
                nBudget += x87_ftol(((ld)fOreCost - (ld)this_->f1d68)
                                    * (ld)g_fNegTwo_53be48);
                if (nBudget < 0)
                    return 0;
            }
            if (fFloatstoneCost > this_->floatstone) { // 0043af2b-4d (1d70 FLOATSTONE)
                nBudget -= x87_ftol((ld)fFloatstoneCost - (ld)this_->floatstone);
                if (nBudget < 0)
                    return 0;
            }
            // 0043af53-5e (1d6c CRYSTAL): FCOMP + TEST AH,0x41 + JNZ 0043aff8 takes
            // return 1 on `<=` OR unordered (C0|C3); a plain C `<=` is false on NaN.
            if (x87_c0c3((ld)fCrystalCost, (ld)this_->f1d6c))
                return 1;
            nBudget += x87_ftol(((ld)fCrystalCost - (ld)this_->f1d6c)
                                * (ld)g_fNegTen_53be4c);
            return (nBudget >= 0) ? 1 : 0;             // 0043af7b-85
        }
        if (pPool->bInGameMode16 == 0)
            return 0;                                  // 0043af88-91
    }

    if ((this_->flags2e0 & 0x20000u) != 0) {           // 0043af93: resource converter
        ld costOre2 = (ld)fOreCost * (ld)g_fNegTwo_53be48;      // FMUL 0043af9b..
        ld costCr10 = (ld)fCrystalCost * (ld)g_fNegTen_53be4c;
        ld stockOre4 = (ld)this_->f1d68 * (ld)g_fFortressRadiusSqMul_53bd54; // 4.0f
        ld negCost = costOre2 + costCr10;
        ld stockCr9 = (ld)this_->f1d6c * (ld)g_fNine_53bd70;    // 9.0f
        ld totalCost = (ld)fFloatstoneCost - negCost;
        ld stockPool = (ld)this_->floatstone + stockOre4;
        ld stockPool80 = stockPool + stockCr9;
        volatile float fStock32 = (float)stockPool80;  // FSTP dword 0043afe9 rounds here
        // M142f (--edge-fp sweep): FCOMP 0043afed + TEST AH,0x41 + JZ = "totalCost <=
        // stock OR unordered" (C0|C3) -> an injected NaN returns 1 in 1998; a plain C
        // `<=` is false when unordered (the sweep showed EAX orig 1 / new 0). The
        // x87.h helper mirrors the flag form exactly.
        if (x87_c0c3(totalCost, (ld)fStock32))         // FCOMP 0043afed, TEST AH,0x41, JZ 0043aff6
            return 1;
    }
    return 0;                                          // 0043b002
}
RE_REPLACE_SIG(0x0043aec0, CFortress_CanAffordResourceCost, "fortress.cpp", "a1d0785b00");

// 0x0043b010: __thiscall(CFortress *this_, float fOreCost, float fFloatstoneCost,
// float fCrystalCost), RET 0xc (P098e_prep; SELF-TESTED 500 cases s116; sig
// 83ec145355). DEDUCT a resource cost - same pairing as 0x0043aec0 above
// (arg1<->f1d68 ORE, arg2<->floatstone(0x1d70), arg3<->f1d6c CRYSTAL; the prep's
// inverted "floatstone/ore" field names and stale "-4/-9" comments were fixed to
// the repo semantics; constants re-verified by Ghidra read_memory THIS session).
// Control flow per the prep's asm ranges (the 500-case differential pins it):
//  (A) budget path (0x0043b017-0x0043b281): pool != NULL, bInGameMode16 == 0,
//      isActive(+0x4700), flags(+0x14) bit 0x800000 - the aec0 gate. Each
//      DEFICIT converts into resourcePool164 with the aec0 math (ore diff*-2.0,
//      floatstone face value SUBtracted, crystal diff*-10.0; the ore diff stays
//      80-bit, floatstone/crystal diffs spill to 32-bit slots first), then each
//      cost is CAPPED at its stock (0x0043b0a8/b0e1/b11e). PAY
//      (0x0043b129-0x0043b25d) at weights 4/1/9: when cost > b/4 (resp. b, b/9 -
//      FILD + FCOMP + TEST AH,1 = C0-or-unordered) spend the whole budget using
//      the original's integer forms (0043b161-75 `b + (rem-req)*4`, 0043b1c0-d1
//      `(rem + b) - req`, 0043b22f-44 `b + (rem-req)*9`; rem = ftol(cost) -
//      affordable) and subtract rem from the stock (80-bit); else pay
//      ftol(cost*weight). Clamp resourcePool164 to >= 0 (0043b25d-81); return.
//  (B) converter (prep: pool == NULL AND flags2e0 bit 0x20000; 0x0043b284-3e2):
//      spill weighted stocks ore*4.0@0x0053bd54 ([E+0x18]) and crystal*9.0@
//      0x0053bd70 ([E+0x1c]) plus the COST term fOreCost*[-2.0]@0x0053be48
//      ([E+0x14], stored at 0x0043b2d2); pool = (ore4_80 + (ld)cr9_32) + fs
//      (80-bit), cost = fFloatstoneCost - (cr10_80 + (ld)costTerm32), both
//      spilled once ([E+0x10]/[E+0x20]). All three costs within stock (three
//      FCOM + TEST AH,0x41 = a<=b-or-unordered, 0x0043b30e-67) -> deduct the
//      stocks directly; else cost32 <= pool32 (0x0043b36c) -> split the
//      remainder (pool32 - cost32, 80-bit) proportionally:
//        f1d68 = (rem * (ore4_32/pool32)) * 0.25f@0x0053bd38,
//        floatstone = rem * (COSTTERM32/pool32)  <- the original divides the
//          reused [E+0x14] ORE-COST slot, not the floatstone stock value: the
//          1998 quirk the P098e STEP 1 fix called out (asm 0x0043b383), and
//        f1d6c = (rem * (cr9_32/pool32)) * (1/9)@0x0053be50. Cost above pool ->
//      no change. Return.
//  (C) fall-through (0x0043b3e5-0x0043b420): each stock -= its cost (80-bit,
//      FSTP per stock).
void __attribute__((thiscall)) CFortress_DeductResourceCost(CFortress *this_,
    float fOreCost, float fFloatstoneCost, float fCrystalCost)
{
    SFortYardPool *pPool = (SFortYardPool *)(void *)g_pGameModeState_5b78d0;
    if (pPool != NULL && pPool->bInGameMode16 == 0 && this_->isActive != 0
            && (this_->flags & 0x800000u) != 0) {          // 0x0043b017-0x0043b047
        // deficits: ore stays 80-bit, floatstone/crystal spill to 32-bit slots
        ld diffOre80 = (ld)fOreCost - (ld)this_->f1d68;
        volatile float diffFs32 = (float)((ld)fFloatstoneCost - (ld)this_->floatstone);
        volatile float diffCr32 = (float)((ld)fCrystalCost - (ld)this_->f1d6c);

        if (diffOre80 > 0.0L) {                            // FCOMP 0 TEST AH,0x41
            pPool->resourcePool164 += x87_ftol(diffOre80 * (ld)g_fNegTwo_53be48);
            fOreCost = this_->f1d68;                       // cap at stock (0x0043b0a8)
        }
        if ((ld)diffFs32 > 0.0L) {                         // 0x0043b0b3-e7
            pPool->resourcePool164 -= x87_ftol((ld)diffFs32);   // face value
            fFloatstoneCost = this_->floatstone;           // 0x0043b0e1
        }
        if ((ld)diffCr32 > 0.0L) {                         // 0x0043b0eb-125
            pPool->resourcePool164 += x87_ftol((ld)diffCr32 * (ld)g_fNegTen_53be4c);
            fCrystalCost = this_->f1d6c;                   // 0x0043b11e
        }

        int32_t budget = pPool->resourcePool164;           // 0x0043b129
        int32_t afford = budget / 4;
        // 0043b140 FILD afford / 0043b144 FCOMP fOreCost / 0043b14e TEST AH,0x1 /
        // 0043b151 JZ 0x0043b17d: C0 only - a NaN cost ENTERS the short-fall path.
        if (x87_c0((ld)afford, (ld)fOreCost)) {
            int32_t req = x87_ftol((ld)fOreCost);
            int32_t rem = req - afford;
            pPool->resourcePool164 = budget + (rem - req) * 4;      // 0043b161-75
            this_->f1d68 = (float)((ld)this_->f1d68 - (ld)rem);
        } else {
            pPool->resourcePool164 =
                budget - x87_ftol((ld)fOreCost * (ld)g_fFortressRadiusSqMul_53bd54); // 4.0f
        }
        budget = pPool->resourcePool164;                   // re-read 0x0043b190
        if (x87_c0((ld)budget, (ld)fFloatstoneCost)) {     // 0043b1a4 FCOMP / 0043b1ae TEST AH,0x1 / 0043b1b1 JZ 0x0043b1dc: NaN enters (M144-3)
            int32_t req = x87_ftol((ld)fFloatstoneCost);
            int32_t rem = req - budget;
            pPool->resourcePool164 = (rem + budget) - req;          // 0043b1c0-d1
            this_->floatstone = (float)((ld)this_->floatstone - (ld)rem);
        } else {
            pPool->resourcePool164 = budget - x87_ftol((ld)fFloatstoneCost);
        }
        budget = pPool->resourcePool164;                   // 0x0043b1e9
        afford = budget / 9;
        if (x87_c0((ld)afford, (ld)fCrystalCost)) {        // 0043b20f FCOMP / 0043b219 TEST AH,0x1 / 0043b21c JZ 0x0043b24a: NaN enters (M144-3)
            int32_t req = x87_ftol((ld)fCrystalCost);
            int32_t rem = req - afford;
            pPool->resourcePool164 = budget + (rem - req) * 9;      // 0043b22f-44
            this_->f1d6c = (float)((ld)this_->f1d6c - (ld)rem);
        } else {
            pPool->resourcePool164 =
                budget - x87_ftol((ld)fCrystalCost * (ld)g_fNine_53bd70);            // 9.0f
        }
        if (pPool->resourcePool164 < 0)                    // 0x0043b25d-81
            pPool->resourcePool164 = 0;
        return;
    }

    if (pPool == NULL && (this_->flags2e0 & 0x20000u) != 0) {   // 0x0043b284-9c
        ld oreStock4 = (ld)this_->f1d68 * (ld)g_fFortressRadiusSqMul_53bd54; // 4.0f
        ld crStock9  = (ld)this_->f1d6c * (ld)g_fNine_53bd70;                // 9.0f
        ld oreCostNeg2 = (ld)fOreCost * (ld)g_fNegTwo_53be48;                // 80-bit
        ld crCostNeg10 = (ld)fCrystalCost * (ld)g_fNegTen_53be4c;            // 80-bit
        volatile float oreStock4_32 = (float)oreStock4;    // [ESP+0x14]
        volatile float crStock9_32 = (float)crStock9;      // [ESP+0x18]
        volatile float fsStock32 = (float)this_->floatstone; // [ESP+0x1c]
        ld pool80 = (crStock9 + (ld)fsStock32) + (ld)oreStock4_32;
        ld cost80 = (ld)fFloatstoneCost - (crCostNeg10 + oreCostNeg2);
        volatile float pool32 = (float)pool80;             // [ESP+0x10]
        volatile float cost32 = (float)cost80;             // [ESP+0x20]

        // direct deduction when every cost fits its stock (0x0043b30e-67: three
        // FCOM + TEST AH,0x41 -> branch when a<=b OR unordered)
        if (!(fOreCost > this_->f1d68) && !(fFloatstoneCost > this_->floatstone)
                && !(fCrystalCost > this_->f1d6c)) {
            this_->f1d68 = (float)((ld)this_->f1d68 - (ld)fOreCost);
            this_->floatstone = (float)((ld)this_->floatstone - (ld)fFloatstoneCost);
            this_->f1d6c = (float)((ld)this_->f1d6c - (ld)fCrystalCost);
            return;
        }
        if (!((ld)cost32 > (ld)pool32)) {                  // 0x0043b36c (C0|C3 form)
            ld rem80 = (ld)pool32 - (ld)cost32;
            this_->f1d68 = (float)((rem80 * ((ld)oreStock4_32 / (ld)pool32))
                                   * (ld)g_fQuarter_53bd38);              // 0.25f
            this_->floatstone =
                (float)(rem80 * ((ld)fsStock32 / (ld)pool32));            // 0x0043b383 slot
            this_->f1d6c = (float)((rem80 * ((ld)crStock9_32 / (ld)pool32))
                                   * (ld)g_fOneNinth_53be50);             // 1/9f
        }
        return;
    }

    // (C) plain deduction (0x0043b3e5-0x0043b420)
    this_->f1d68 = (float)((ld)this_->f1d68 - (ld)fOreCost);
    this_->floatstone = (float)((ld)this_->floatstone - (ld)fFloatstoneCost);
    this_->f1d6c = (float)((ld)this_->f1d6c - (ld)fCrystalCost);
}
RE_REPLACE_SIG(0x0043b010, CFortress_DeductResourceCost, "fortress.cpp", "83ec145355");

// 0x0043b430: __thiscall(CFortress *this_, float fOreCost, float fFloatstoneCost,
// float fCrystalCost), RET 0xc (P098e_prep; sig fixed 7 -> 5 bytes:
// 568b35d078 = PUSH ESI; MOV ESI,[0x005b78d0]; SELF-TESTED 300 cases s116).
// CREDIT resources. Gate (0x0043b431-0x0043b4a4 per the prep): pool != NULL &&
// isActive(+0x4700) && flags(+0x14) bit 0x800000 - the prep's reading shows NO
// bInGameMode16 test here (unlike aec0/b010); the s116 self-test randomizes
// pool[0x16] to keep that claim pinned. Budget: resourcePool164 +=
// ftol(cost*4.0@0x0053bd54), += ftol(cost), += ftol(cost*9.0@0x0053bd70 (three
// CALL __ftol 0x005283d0, x87 products). Gate fail: each stock += its cost
// (80-bit, FSTP per stock; 0x0043b4a7-0x0043b4e2).
void __attribute__((thiscall)) CFortress_AddResources(CFortress *this_,
    float fOreCost, float fFloatstoneCost, float fCrystalCost)
{
    SFortYardPool *pPool = (SFortYardPool *)(void *)g_pGameModeState_5b78d0;
    if (pPool != NULL && this_->isActive != 0 && (this_->flags & 0x800000u) != 0) {
        pPool->resourcePool164 += x87_ftol((ld)fOreCost
                                           * (ld)g_fFortressRadiusSqMul_53bd54); // 4.0f
        pPool->resourcePool164 += x87_ftol((ld)fFloatstoneCost);
        pPool->resourcePool164 += x87_ftol((ld)fCrystalCost
                                           * (ld)g_fNine_53bd70);                // 9.0f
        return;
    }
    this_->f1d68 = (float)((ld)fOreCost + (ld)this_->f1d68);
    this_->floatstone = (float)((ld)fFloatstoneCost + (ld)this_->floatstone);
    this_->f1d6c = (float)((ld)fCrystalCost + (ld)this_->f1d6c);
}
RE_REPLACE_SIG(0x0043b430, CFortress_AddResources, "fortress.cpp", "568b35d078");

// 0x0043b4f0: __thiscall(CFortress *this_), RET 0 (P098f_prep; NOT TESTABLE -
// every pruned hex goes through the rebuilt CFortress_DestroyHexAndCheckCalving
// 0x0042e340 (game heap / net proxy / wall clock) and the other callee needs the
// live grids; ASM-CHECKED IN FULL THIS session 0043b4f0-0x0043b7bb, sig
// 83ec0c5355 = SUB ESP,0xc; PUSH EBX/EBP/ESI/EDI; MOV ESI,ECX). Prune
// unfortified, unoccupied PERIMETER land hexes in a do/while over four quadrant
// passes until a whole round removes nothing (removed-flag BYTE at [E-0x9]:
// 0043b4f9 clears, 0043b58c/b637/b6e5/b78f set, 0043b7a8-ac reads). Loop vars:
// EDI = EBP*0x20 + EBX so EBP = row (inner loop), EBX = col (outer loop)
// (0043b502-507); quadrant bounds/directions read fresh:
//   Q1 0043b500-9f: col EBX 0..15 (XOR/INC/JL 0x10),  row EBP 0..15
//   Q2 0043b5a5-4a: col EBX 0..15,                   row EBP 31..16 (MOV 0x1f/DEC/JGE)
//   Q3 0043b650-f8: col EBX 31..16 (MOV 0x1f/DEC/JGE), row EBP 31..16
//   Q4 0043b6fe-a2: col EBX 31..16,                   row EBP 0..15
// Per-cell block (identical in all four quadrants): hexFlags(+0x5784) bit
// 0x10000 set (0043b50a) AND not the centre pair (0043b517-1e CMP EBP,0x10 then
// CMP EBX,EBP -> skip (16,16)); CALL 0x00434660 REBUILT
// CFortress_ValidateHexAction(this_, hex, 0, 0, 0, 1, 1) == 5 (0043b520-41;
// hex[2] = {row, col} at slots E-0x8/E-0x4, stored 0043b531-35); hexGrid
// (+0x2d88) cell == 0 (0043b543-4c); hexFlags bit 0x80000 CLEAR (0043b54e-59);
// geo word g_auHexTopologyTable_546358[hexFlags4784(+0x4784) cell] bit 0x100
// CLEAR (0043b55b-72 MOV AX,[EDX*2+0x546358]; AND EAX,0x100; TEST AX,AX). Then
// CALL 0x0042e340 REBUILT CFortress_DestroyHexAndCheckCalving(this_, hex, 0, 0,
// 0, 0, 0, 0) (0043b574-87, RET 0x1c) and set the removed flag.
void __attribute__((thiscall)) CFortress_PruneUnfortifiedPerimeterHexes(CFortress *this_)
{
    int32_t bRemovedAny;
    int32_t hex[2];                                        // slots E-0x8 / E-0x4
    for (;;) {                                             // 0x0043b4f9 do {
        bRemovedAny = 0;                                   // MOV byte [E-0x9],0

        for (int32_t col = 0; col < 16; ++col) {           // Q1
            for (int32_t row = 0; row < 16; ++row) {
                if ((this_->hexFlags[row][col] & 0x10000u) != 0 && !(row == 16 && col == 16)) {
                    hex[0] = row; hex[1] = col;            // 0043b531-35
                    if (CFortress_ValidateHexAction(this_, hex, 0, 0, 0, 1, 1) == 5
                            && this_->hexGrid[row][col] == 0
                            && (this_->hexFlags[row][col] & 0x80000u) == 0
                            && (g_auHexTopologyTable_546358[this_->hexFlags4784[row][col]]
                                & 0x100) == 0) {
                        CFortress_DestroyHexAndCheckCalving(this_, hex, 0, 0, 0, 0, 0, 0);
                        bRemovedAny = 1;                   // MOV byte [E-0x9],1
                    }
                }
            }
        }
        for (int32_t col = 0; col < 16; ++col) {           // Q2
            for (int32_t row = 31; row >= 16; --row) {
                if ((this_->hexFlags[row][col] & 0x10000u) != 0 && !(row == 16 && col == 16)) {
                    hex[0] = row; hex[1] = col;            // 0043b5db-df
                    if (CFortress_ValidateHexAction(this_, hex, 0, 0, 0, 1, 1) == 5
                            && this_->hexGrid[row][col] == 0
                            && (this_->hexFlags[row][col] & 0x80000u) == 0
                            && (g_auHexTopologyTable_546358[this_->hexFlags4784[row][col]]
                                & 0x100) == 0) {
                        CFortress_DestroyHexAndCheckCalving(this_, hex, 0, 0, 0, 0, 0, 0);
                        bRemovedAny = 1;
                    }
                }
            }
        }
        for (int32_t col = 31; col >= 16; --col) {         // Q3
            for (int32_t row = 31; row >= 16; --row) {
                if ((this_->hexFlags[row][col] & 0x10000u) != 0 && !(row == 16 && col == 16)) {
                    hex[0] = row; hex[1] = col;            // 0043b689-8d
                    if (CFortress_ValidateHexAction(this_, hex, 0, 0, 0, 1, 1) == 5
                            && this_->hexGrid[row][col] == 0
                            && (this_->hexFlags[row][col] & 0x80000u) == 0
                            && (g_auHexTopologyTable_546358[this_->hexFlags4784[row][col]]
                                & 0x100) == 0) {
                        CFortress_DestroyHexAndCheckCalving(this_, hex, 0, 0, 0, 0, 0, 0);
                        bRemovedAny = 1;
                    }
                }
            }
        }
        for (int32_t col = 31; col >= 16; --col) {         // Q4
            for (int32_t row = 0; row < 16; ++row) {
                if ((this_->hexFlags[row][col] & 0x10000u) != 0 && !(row == 16 && col == 16)) {
                    hex[0] = row; hex[1] = col;            // 0043b734-38
                    if (CFortress_ValidateHexAction(this_, hex, 0, 0, 0, 1, 1) == 5
                            && this_->hexGrid[row][col] == 0
                            && (this_->hexFlags[row][col] & 0x80000u) == 0
                            && (g_auHexTopologyTable_546358[this_->hexFlags4784[row][col]]
                                & 0x100) == 0) {
                        CFortress_DestroyHexAndCheckCalving(this_, hex, 0, 0, 0, 0, 0, 0);
                        bRemovedAny = 1;
                    }
                }
            }
        }
        if (bRemovedAny == 0)                              // 0043b7a8-ac
            break;
    }
}
RE_REPLACE_SIG(0x0043b4f0, CFortress_PruneUnfortifiedPerimeterHexes, "fortress.cpp", "83ec0c5355");

// ================= M098b budget/tech/death cluster 0x0043b7c0..0x0043c468 =================
// Prepared by AI Studio P098g/P098h/P098i (reply M098b), adapted to the repo: component.h
// structs (coreComponent/proj0e4/proj1ac/f1d68/f1d6c/floatstone/techLevel_1d74/byte1d79/
// componentCount/components3d90/hexFlags, comp->def/unk444/i5d4), the existing macros
// (g_fNine_53bd70, g_fFortressRadiusSqMul_53bd54, g_fZero_53bd3c, g_fCueSizeLo_53bd6c=3.0f,
// g_fOne_53bd80, g_fHexCostFortified0..2, g_fNegTwo_53be48/g_fNegTen_53be4c,
// g_fOneNinth_53be50, g_fPi_53bd28, g_fHexColStep_53bd30, g_fThirtyTwo_53bd74,
// g_fHexHalfDepth/HalfWidth/RowStepZ_574c7c/ca0/cf4, g_fOneOver128_53bd88,
// g_fHalf_53bd34, Crt_Rand, SoundSetChannelPos, SpawnHexSurfaceEffect,
// CFortressComponent_ApplyDamage, Proj_SpawnEffect), and CFortress_DowngradeFloatstone
// (0x00435de0, REBUILT at fortress.cpp:7056) bound DIRECT. Ghidra read_memory values
// verified THIS session: 0x0053be58=0.9d, 0x0053be60=1.1d, 0x0053be68=0.03125f (=1/32,
// the prep's "1/64" name was wrong); int32 caps 0x00546340 = {200000,250000,300000,
// 360000,420000,800000}; durations 0x00546470 = {32,48,64,80,96}; radii 0x00546488 =
// {15,20,30,40,50}.

#define g_aSkirmishBudgetCaps_546340 ((const int32_t *)(uintptr_t)0x00546340u)
#define g_aDeathDurationByTier_546470 ((const int32_t *)(uintptr_t)0x00546470u)
#define g_aDeathMaxRadiusByTier_546488 ((const float *)(uintptr_t)0x00546488u)

// 0x0043bc90: __thiscall(CFortress *this_), RET 0. Total skirmish "point cost" of the
// fortress: base resources weighted (crystal 9 / ore 4 / floatstone 1) + the unlocked
// tech tier as a fall-through step table + the center-floatstone tier table + every
// non-floatstone, not-stripped component at def+0x14 minus (def+0x18 * -10.0f) and
// (def+0x10 * -2.0f) in 80-bit + fortified-hex count * the same weighted tile cost
// (hexFlags bit 0x80000). All (int)float conversions via x87_ftol. Forward decl: the
// three budget functions at lower addresses call it directly.
int32_t __attribute__((thiscall)) CFortress_CalculateTotalPointCost(CFortress *this_);
RE_REPLACE_SIG(0x0043bc90, CFortress_CalculateTotalPointCost, "fortress.cpp", "83ec0cd905");

// 0x0043b7c0: __thiscall(CFortress *this_), RET 0. Skirmish budget tier from the total
// point cost. Gate: net session [0x00574644] != NULL -> RET (multiplayer never tiers -
// the prep's "campaign/fixed budget flag" name was this pointer). Tier byte 0x1d79 is
// only RAISED: each branch writes t only while (int8)tier <= t. Threshold immediates
// 200000/250000/300000/360000/800000, else tier=5 unconditionally. ASM-CHECKED IN FULL
// this session (s117); NOT self-tested (calls bc90 over live components; the tier byte
// and cost logic match the read).
void __attribute__((thiscall)) CFortress_UpdateBudgetSizeTierFromCost(CFortress *this_)
{
    if (g_NetSession_574644 != NULL)                        // 0043b7c0-c8 MOV EAX,[0x574644]; TEST; JNZ 0043b862
        return;

    int32_t nCost = CFortress_CalculateTotalPointCost(this_);   // CALL 0043bc90 0043b7d0
    int8_t nTier = (int8_t)this_->byte1d79;                     // signed TEST/CMP-JG gates
    if (nCost <= 200000) {                                      // 0043b7d5 CMP EAX,0x30d40
        if (nTier <= 0) this_->byte1d79 = 0;
    } else if (nCost <= 250000) {                               // 0043b7ef CMP EAX,0x3d090
        if (nTier <= 1) this_->byte1d79 = 1;
    } else if (nCost <= 300000) {                               // 0043b80a CMP EAX,0x493e0
        if (nTier <= 2) this_->byte1d79 = 2;
    } else if (nCost <= 360000) {                               // 0043b825 CMP EAX,0x57e40
        if (nTier <= 3) this_->byte1d79 = 3;
    } else if (nCost <= 800000) {                               // 0043b840 CMP EAX,0xc3500
        if (nTier <= 4) this_->byte1d79 = 4;
    } else {
        this_->byte1d79 = 5;                                    // 0043b85b
    }
}
RE_REPLACE_SIG(0x0043b7c0, CFortress_UpdateBudgetSizeTierFromCost, "fortress.cpp", "a144465700");

// 0x0043b870: __thiscall(CFortress *this_), RET 0. If the three raw resource shares do
// NOT sum (80-bit) into [0.9d, 1.1d], re-normalize them (same weighted 9/4/1 -> /sum
// scheme as 0x0043b9e0, numerators spilled to float slots per the FSTPs here). Then
// save the shares, zero the fields, CALL 0x0043bc90 (cost WITHOUT the pools), and give
// the difference caps[tier](MOVSX byte 0x1d79) - cost out again: floatstone = R*fs,
// crystal = (R*cr)*(1/9f), ore = (R*ore)*0.25f, all 80-bit chains (FXCH-dense block
// 0043b993-c9 replayed symbolically THIS session). R < 0 or NaN -> leave resources zero.
// ASM-CHECKED IN FULL this session (s117); NOT self-tested (calls bc90 over live
// components; global caps table read).
void __attribute__((thiscall)) CFortress_AllocateRemainingBudgetToResources(CFortress *this_)
{
    ld ldSum = (ld)this_->f1d6c + (ld)this_->f1d68 + (ld)this_->floatstone;  // 0043b876-82
    if (!(ldSum >= (ld)g_dNinetyHundredths_53be58 && ldSum <= (ld)g_dOnePointOne_53be60)) {
        // 0043b8aa-: weighted numerators, crystal/ore spill to float slots
        ld ldWeightedCrystal = (ld)this_->f1d6c * (ld)g_fNine_53bd70;
        ld ldWeightedOre     = (ld)this_->f1d68 * (ld)g_fFortressRadiusSqMul_53bd54;
        float fWeightedFloatstone = this_->floatstone;
        float fWeightedCrystal = (float)ldWeightedCrystal;                    // FSTP E-0xc
        float fWeightedOre = (float)ldWeightedOre;                            // FSTP E-0x10
        ld ldTotalWeight = (ld)fWeightedFloatstone + (ld)fWeightedCrystal
                         + (ld)fWeightedOre;                                  // 80-bit chain
        if (x87_c3(ldTotalWeight, 0.0L)) {                                    // TEST AH,0x40
            ldTotalWeight = (ld)g_fCueSizeLo_53bd6c;                          // 3.0f
            fWeightedCrystal = g_fOne_53bd80;
            fWeightedFloatstone = g_fOne_53bd80;
            fWeightedOre = g_fOne_53bd80;
        }
        this_->floatstone = (float)(fWeightedFloatstone / ldTotalWeight);     // FDIV fs/total
        this_->f1d6c      = (float)(fWeightedCrystal  / ldTotalWeight);
        this_->f1d68      = (float)(fWeightedOre      / ldTotalWeight);
    }

    // 0043b937-65: save the three share dwords, zero the fields
    float fShareOre = this_->f1d68, fShareCrystal = this_->f1d6c, fShareFloatstone = this_->floatstone;
    this_->floatstone = 0.0f;
    this_->f1d6c = 0.0f;
    this_->f1d68 = 0.0f;

    // 0043b96b-91: remaining = caps[(int8_t)byte1d79] - used, integer -> FILD/FISUB
    int32_t nUsed = CFortress_CalculateTotalPointCost(this_);
    ld ldRemaining = (ld)g_aSkirmishBudgetCaps_546340[(int32_t)(int8_t)this_->byte1d79]
                   - (ld)nUsed;
    if (ldRemaining >= 0.0L) {                                                // FCOM 0.0; TEST AH,0x1; JNZ
        this_->floatstone = (float)(ldRemaining * (ld)fShareFloatstone);      // 0043b9a5/0043b9bb
        this_->f1d6c = (float)(ldRemaining * (ld)fShareCrystal * (ld)g_fOneNinth_53be50);
        this_->f1d68 = (float)(ldRemaining * (ld)fShareOre * (ld)g_fQuarter_53bd38);
    }
}
RE_REPLACE_SIG(0x0043b870, CFortress_AllocateRemainingBudgetToResources, "fortress.cpp", "83ec10568b");

// 0x0043ba70: __thiscall(CFortress *this_), RET 0. Enforce the skirmish budget: save+
// zero the resource fields, cost = 0x0043bc90(); if cost > caps[(int8)byte1d79]:
//  1) downgrade the center floatstone while cost > cap and (MOVSX def+0x48)-8 > 0
//     (re-reads +0xbc/+0x54c/+0x48 AFTER each downgrade - the downgrader frees and
//     reallocates the core);
//  2) if still over: while techLevel_1d74 > 0.0f (FCOMP + TEST AH,0x41; <= 0 or NaN
//     skips the whole loop): techLevel_1d74 -= 1.0f (80-bit, float slot), then strip
//     every non-floatstone component whose (techLevel_1d74 + 1.0f) < def.fSize0c (0x0c,
//     the "required tech" slot) or where the compare is unordered (TEST AH,0x1; JZ =
//     keep): unk3dc/3e0/3e4 = 0, unk444 = 1; recalc cost; loop while cost > cap AND
//     techLevel > 0;
//  3) final single pass stripping EVERY non-floatstone component until cost <= cap;
//     still over after all components -> byte1d79 = 0.
// Restore the saved shares (floatstone E-0xc, crystal E-0x8, ore E-0x4) on EVERY
// non-net path. Net session [0x00574644] != NULL -> straight RET (before the save).
// ASM-CHECKED IN FULL this session (s117); NOT self-tested (live component graph +
// DowngradeFloatstone heap). CFortress_DowngradeFloatstone (0x00435de0) bound direct.
void __attribute__((thiscall)) CFortress_EnforceBudgetTierCap(CFortress *this_)
{
    if (g_NetSession_574644 != NULL)                        // 0043ba70-80 JNZ 0043bc86
        return;

    float fSavedCrystal   = this_->f1d6c;                   // 0043ba86-a4 slots E-0x8/E-0xc/E-0x4
    float fSavedFloatstone = this_->floatstone;
    float fSavedOre       = this_->f1d68;
    this_->floatstone = 0.0f;                               // 0043baa8-b4
    this_->f1d6c = 0.0f;
    this_->f1d68 = 0.0f;

    int32_t nCost = CFortress_CalculateTotalPointCost(this_);          // 0043baba
    int32_t nCap  = g_aSkirmishBudgetCaps_546340[(int32_t)(int8_t)this_->byte1d79]; // 0043bac1-c8

    if (nCost > nCap) {                                                // 0043bad1-8e JLE -> restore
        CFortressComponent *pCore = this_->coreComponent;              // 0043badb NO NULL guard
        int32_t nFsTier = (int32_t)pCore->def->voiceCue48 - 8;         // 0043bae7-eb
        while (nCost > nCap && nFsTier > 0) {                          // 0043baee/0043baf2-47
            CFortress_DowngradeFloatstone(this_);                      // CALL 00435de0 0043baf8
            nFsTier = (int32_t)this_->coreComponent->def->voiceCue48 - 8;  // 0043bb03-0f re-reads
            nCost = CFortress_CalculateTotalPointCost(this_);          // 0043bb12
        }                                                              // 0043bb1b-1f tier>0

        if (nCost > nCap) {                                            // 0043bb21-28
            // 0043bb2e-3f: FLD [1d74]; FCOMP 0.0; TEST AH,0x41; JNZ skip -> enter only > 0
            if (!x87_c0c3((ld)this_->techLevel_1d74, 0.0L)) {
                for (;;) {
                    if (nCost <= nCap) break;                          // 0043bb45-47 JLE -> restore
                    this_->techLevel_1d74 = (float)((ld)this_->techLevel_1d74 - (ld)g_fOne_53bd80); // 0043bb4d-5b
                    int32_t nCount = this_->componentCount;            // 0043bb61
                    for (int32_t i = 0; nCount > 0 && i < nCount; ++i) {  // entry guard + JL backedge
                        CFortressComponent *pComp = this_->components3d90[i];
                        CComponentDef *pDef = pComp->def;              // 0043bb88
                        // 0043bb7c-96: FCOMP def+0x0c; TEST AH,0x1; JZ keep ->
                        // strip when (tech - (-1.0f)) < def.fSize0c OR unordered
                        if (x87_c0((ld)this_->techLevel_1d74 - (ld)g_fOddRowXShift_53bd64,
                                   (ld)pDef->fSize0c)) {
                            int16_t nType = pDef->voiceCue48;          // 0043bb98-9c
                            if (nType < 8 || nType > 12) {             // 0043bba0/0043bba6
                                pComp->unk3dc = 0;                     // 0043bba8-ac-e0
                                pComp->unk3e4 = 0;
                                pComp->unk3e0 = 0;
                                pComp->unk444 = 1;                     // 0043bbba MOV [ECX+0x444],EBP(1)
                            }
                        }
                        nCount = this_->componentCount;                // 0043bbc0
                    }
                    nCost = CFortress_CalculateTotalPointCost(this_);  // 0043bbcd
                    if (x87_c0c3((ld)this_->techLevel_1d74, 0.0L))     // 0043bbd2-e9 FCOMP 0.0;
                        break;                                         // JZ backedge only >0
                }
            }

            // 0043bbef: still over the cap? one pass stripping every non-floatstone comp
            if (nCost > nCap) {
                int32_t nCount = this_->componentCount;
                for (int32_t i = 0; nCount > 0 && i < nCount; ++i) {
                    CFortressComponent *pComp = this_->components3d90[i];
                    CComponentDef *pDef = pComp->def;                  // 0043bc10-16
                    int16_t nType = pDef->voiceCue48;
                    if (nType < 8 || nType > 12) {                     // 0043bc1a-24
                        pComp->unk3dc = 0;                             // 0043bc26-3a
                        pComp->unk3e4 = 0;
                        pComp->unk3e0 = 0;
                        pComp->unk444 = 1;
                        nCost = CFortress_CalculateTotalPointCost(this_);  // 0043bc40
                    }
                    if (nCost <= nCap) break;                          // 0043bc47-4b
                    nCount = this_->componentCount;                    // 0043bc4d
                }
                if (nCost > nCap) this_->byte1d79 = 0;                 // 0043bc5c-60
            }
        }
    }

    // 0043bc66-7f: restore the three saved dwords (every non-net path)
    this_->floatstone = fSavedFloatstone;
    this_->f1d6c = fSavedCrystal;
    this_->f1d68 = fSavedOre;
}
RE_REPLACE_SIG(0x0043ba70, CFortress_EnforceBudgetTierCap, "fortress.cpp", "a144465700");

// (definition of CFortress_CalculateTotalPointCost lives here; the prototype above

// 0x0043b9e0: __thiscall(CFortress *this_), RET 0. Re-normalize the three resource
// shares: weighted sum (ore 4.0 / crystal 9.0 / floatstone 1.0) kept 80-bit, then each
// share divided 80-bit by that total. Zero-or-NaN total (FCOM 0.0 + TEST AH,0x40 ->
// x87_c3) falls back to total 3.0 and three 1.0 numerators. P098g body, asm order of
// the two 80-bit-vs-float spill mixes kept (crystal stays 80-bit into the sum, ore
// spills to float). SELF-TESTED (300 cases, s117).
void __attribute__((thiscall)) CFortress_NormalizeResourceRatios(CFortress *this_)
{
    ld ldWeightedCrystal = (ld)this_->f1d6c * (ld)g_fNine_53bd70;                      // 0043b9e3-995
    ld ldWeightedOre     = (ld)this_->f1d68 * (ld)g_fFortressRadiusSqMul_53bd54;       // 0043b9ee-...
    float fWeightedFloatstone = this_->floatstone;
    float fWeightedCrystal = (float)ldWeightedCrystal;                                 // FSTP spill
    ld ldTotalWeight = ldWeightedCrystal + (ld)fWeightedFloatstone;
    float fWeightedOre = (float)ldWeightedOre;                                         // FSTP spill
    ldTotalWeight += (ld)fWeightedOre;

    if (x87_c3(ldTotalWeight, 0.0L)) {                                                 // 0043ba19-2c
        ldTotalWeight      = (ld)g_fCueSizeLo_53bd6c;                                  // 3.0f
        fWeightedCrystal   = g_fOne_53bd80;
        fWeightedFloatstone = g_fOne_53bd80;
        fWeightedOre       = g_fOne_53bd80;
    }
    this_->floatstone = (float)((ld)fWeightedFloatstone / ldTotalWeight);              // 0043ba4c-58
    this_->f1d6c      = (float)((ld)fWeightedCrystal  / ldTotalWeight);                // 0043ba5c-60
    this_->f1d68      = (float)((ld)fWeightedOre      / ldTotalWeight);                // 0043ba64-68
}
RE_REPLACE_SIG(0x0043b9e0, CFortress_NormalizeResourceRatios, "fortress.cpp", "83ec0cd981");

// (definition of CFortress_CalculateTotalPointCost lives here; the prototype above
// lets the three lower-address budget functions bind it)
int32_t __attribute__((thiscall)) CFortress_CalculateTotalPointCost(CFortress *this_)
{
    // 0043bc93-0043bcca: fortified-hex per-tile cost from the same 9/4/1 weights
    int32_t nHexOre      = x87_ftol((ld)g_fHexCostFortified0_5898fc);
    int32_t nHexCrystal  = x87_ftol((ld)g_fHexCostFortified2_589904);
    int32_t nHexFloatstone = x87_ftol((ld)g_fHexCostFortified1_589900);
    int32_t nFortHexCost = nHexCrystal * 9 + nHexOre * 4 + nHexFloatstone;

    // 0043bcc2-0043bcf7: the base resource pools with the same weights
    int32_t nTotalCost = x87_ftol((ld)this_->f1d6c) * 9
                       + x87_ftol((ld)this_->f1d68) * 4
                       + x87_ftol((ld)this_->floatstone);

    // 0043bcef-0043bd37: unlocked tech tier -> fall-through step table
    switch (x87_ftol((ld)this_->techLevel_1d74)) {
    case 8: nTotalCost += 70000; /* fall through */
    case 7: nTotalCost += 50000; /* fall through */
    case 6: nTotalCost += 35000; /* fall through */
    case 5: nTotalCost += 20000; /* fall through */
    case 4: nTotalCost += 10000; /* fall through */
    case 3: nTotalCost += 9000;  /* fall through */
    case 2: nTotalCost += 6000;  /* fall through */
    default: break;
    }

    // 0043bd3b-0043bd7a: center floatstone tier table
    if (this_->coreComponent != NULL) {
        int32_t nTier = (int32_t)this_->coreComponent->def->voiceCue48 - 8;   // P098h def+0x48
        switch (nTier) {
        case 4: nTotalCost += 75000; /* fall through */
        case 3: nTotalCost += 45000; /* fall through */
        case 2: nTotalCost += 35000; /* fall through */
        case 1: nTotalCost += 30000; /* fall through */
        default: break;
        }
    }

    // 0043bd7e-0043be02: components that are neither floatstone (8..12) nor stripped
    int32_t nCount = this_->componentCount;
    if (nCount > 0) {
        int32_t i = 0;
        CFortressComponent *pComp = this_->components3d90[0];
        for (;;) {
            CComponentDef *pDef = pComp->def;
            int16_t nType = pDef->voiceCue48;                                 // P098h def+0x48
            if ((nType < 8 || nType > 12) && pComp->unk444 == 0) {
                nTotalCost += x87_ftol((ld)pDef->cost14)
                            - x87_ftol((ld)pDef->cost18 * (ld)g_fNegTen_53be4c)
                            - x87_ftol((ld)pDef->cost10 * (ld)g_fNegTwo_53be48);
            }
            nCount = this_->componentCount;                                   // re-read 0043be00
            ++i;
            if (i >= nCount) break;                                           // 0043be00-02
            pComp = this_->components3d90[i];
        }
    }

    // 0043be06-0043be30: 32x32 hex grid, bit 0x80000 = fortified tile
    for (int32_t col = 0; col < 32; ++col)
        for (int32_t row = 0; row < 32; ++row)
            if ((this_->hexFlags[row][col] & 0x80000u) != 0)
                nTotalCost += nFortHexCost;

    return nTotalCost;
}

// 0x0043be70: __thiscall(CFortress *this_, int8_t killerPlayer on stack), RET 0x4.
// Start the death sequence: attribute the kill (killer != ownerId -> store killer +
// clock stamp at 0x130; same owner -> only when field130 + 0x7530 < now, unsigned,
// per the ADD/CMP-JNC at 0043bed2-dc), raise the alert field170 to [0x005464ac]
// (g_nCoreOverloadAlert_5464ac, signed JGE skip), set bit 0x1000 of flags10, mirror
// it into flags (0x14) then the three conditional masks (0xc5b011ff when bit0 clear,
// 0xc5b073ff when bits 1|2 set, 0xffb013ff always - bit 0x1000 is set at this point),
// stage = 0, timer = 1 iff the FINAL flags bit 0x100 survives the masks, seed =
// Crt_Rand(), tier = (MOVSX coreComponent->def+0x48) - 8 (no NULL guard, 0043bf5c).
// NOT self-tested: Crt_Rand 0x005283a0 hangs the selftest process (st_stats.cpp:823).
// ASM-CHECKED IN FULL this session (s117).
void __attribute__((thiscall)) CFortress_StartDeathSequence(CFortress *this_, int8_t killerPlayer)
{
    if ((uint8_t)killerPlayer != (uint8_t)this_->ownerId) {          // 0043be78 CMP BL,byte
        this_->b12c = killerPlayer;                                  // 0043be80
        if (g_ClockPauseCount_5bd960 != 0)                           // 0043be86-c0
            this_->field130 = g_ClockPausedAt_5bd964;
        else
            this_->field130 = (uint32_t)(imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);
    } else {
        uint32_t uNow;
        if (g_ClockPauseCount_5bd960 != 0)
            uNow = g_ClockPausedAt_5bd964;                           // 0043beb0-b9
        else
            uNow = (uint32_t)(imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968); // 0043bec0-c6
        if (this_->field130 + 0x7530u < uNow)                        // 0043becc-eb ADD/CMP JNC
            this_->b12c = killerPlayer;
    }

    if ((int32_t)this_->field170 < g_nCoreOverloadAlert_5464ac)      // 0043bee2-ef signed
        this_->field170 = (uint32_t)g_nCoreOverloadAlert_5464ac;

    uint32_t uNew = this_->flags10 | 0x1000u;                        // 0043bef7-80 OR DH,0x10
    this_->flags10 = uNew;
    this_->flags = uNew;                                             // 0043bf04
    if ((uNew & 1u) == 0)   this_->flags &= 0xc5b011ffu;             // 0043bf02-0f
    if ((uNew & 6u) != 0)   this_->flags &= 0xc5b073ffu;             // 0043bf12-16
    if ((uNew & 0x1000u) != 0) this_->flags &= 0xffb013ffu;          // 0043bf1d-22

    this_->deathStage19c = 0;                                        // 0043bf2c MOV dword
    this_->deathTimer1a0 = (this_->flags & 0x100u) ? 1 : 0;          // 0043bf36-4f TEST AH,0x1
    this_->deathRandSeed1a4 = Crt_Rand();                            // 0043bf51 CALL 005283a0
    this_->deathFloatstoneTier1a8 = (int32_t)this_->coreComponent->def->voiceCue48 - 8;
}                                                                    // 0043bf5c-6f
RE_REPLACE_SIG(0x0043be70, CFortress_StartDeathSequence, "fortress.cpp", "538a5c2408");

// The death FX callees are REBUILT (projectile.cpp): declare them directly so the
// calls link to the rebuilt bodies (the hook addresses stay patched for the original
// code paths). Fortress_SpawnRadialDebrisRing 0x0046ac50 (CFortress*,count,archIdx,
// x,y,z,speed RET 0x18, projectile.cpp:1911-1913) and ParticleSpawnBurst 0x0046ae40
// (fastcall ECX=group EDX=count + 5 stack args RET 0x14, projectile.cpp:2188-2199).
void __attribute__((thiscall)) Fortress_SpawnRadialDebrisRing(CFortress *self, int32_t count,
    int32_t archIdx, float x, float y, float z, float speed);
void __attribute__((fastcall)) ParticleSpawnBurst(uint32_t group, int32_t count, float p1,
    uint32_t p2, float p3, int32_t idx, uint32_t mat);
// Explosion archetype object at 0x005af988 (PUSH 0x5af988 at 0x0043c43e).
#define g_DeathExplosionArchetype_5af988 ((void *)(uintptr_t)0x005af988u)

// 0x0043bf80: __thiscall(CFortress *this_), RET 0. Advance the fortress death
// sequence, stage in deathStage19c (0 = pre-burst, 1 = explosion; anything else RET).
// Stage 0 (0043c335-0043c468): spin flags from the seed - (seed&1)?2a8|=1:2a8|=2,
// (seed&2)?2b4|=1:2b4|=2; timer-- (return while > 0); on reaching 0: stage=1,
// timer=durations[tier] (0x00546470), proj1ac = proj0e4; if that is NULL return;
// else hexRow14c = hexCol150 = 16 and the effect is spawned with
// Proj_SpawnEffect(proj1ac, 0x005af988, &pos, this_, 0) (ECX = [ESI+0x1ac] at 0043c3e4,
// args PUSHed EBX/ESI(this)/EDI(&pos)/arch, RET 0x10 = the canonical macro shape).
// pos = {16*2.5099f + (hexCol150&1)*halfWidth_574ca0 - halfWidth*32, 0.1f,
//        (float)hexCol150 - 0.0f*32*rowStepZ}: the FLD 0.0 at 0043c3d8 and the
// FILD [eff+0x150] at 0043c447 really do make pos.z the CONSTANT 16.0f here (the
// halfDepth_574c7c FLD at 0043c431 lands in the y slot and is overwritten by the
// 0x3dcccccd store - the P098i prep had this inverted).
// Stage 1 (0043bfa0-0043c334): on ticks with (timer & 7) != 0 just timer-- (and i1f4=1
// when it reaches 0); the burst tick radius = (durations[tier] - timer) / TIMER *
// maxRadii[tier] (the FDIV ST0,ST1 at 0043bc... divides by the timer - the prep's
// "divided by duration" was wrong); timer > 10 -> proj1ac->pendingDestroy(0x1c0)=1 and
// proj1ac = 0; while proj1ac != 0: proj1ac->anim[0] = timer * 0.03125f [0x0053be68,
// NOT 1/64]; then the component walk: the blast gate compares ONLY localPos.x^2
// against radiusSq (0x0043c057 FADD ST(1),ST(0) computes x^2+z^2 in the WRONG slot
// and 0x0043c062 discards it - the FCOMP at 0x0043c059 takes x^2), damage via
// CFortressComponent_ApplyDamage(pComp, 10000.0f, attacker byte 0x12c in the low byte
// of a PUSH EDX whose high 24 bits are stale caller values - reproduced as the low
// byte, the upper bits are never read by the rebuilt/owning code), and on
// x87_c3(res,0) (0 HP or NaN) the owner fortress (comp->fortress 0x3f0) rotates the
// component into world space (the verified 4276-4287 sin/cos idiom),
// SoundSetChannelPos(g_SoundMgr_5b78c8, 0, X, owner.posY, Z, 0), sets unk3e0=0, unk3dc=1,
// unk3e4=0, unk3ec=0, unk444=1 and BREAKS the walk. Then (0043c17b): Crt_Rand&0xff
// angle, local offset {r*sin(a), 0.1f, r*cos(a)}, world explosion pos (same rotation
// idiom, y = this_->posY), SpawnHexSurfaceEffect(this_, 0x4f, local), and
// (flags2e0 & 0x40000) ? Fortress_SpawnRadialDebrisRing(this_, 8, 0x27, world, 1.0f)
// : ParticleSpawnBurst(0, 2, world.x, world.y, world.z, 0, 0); finally timer-- with
// i1f4=1 at 0. TESTABLE PART: stage dispatch, spin bits, both timer/countdown paths,
// i1f4 completion (300 cases - the burst tick and the Proj/sound/particle calls are
// gated by Crt_Rand, which hangs the selftest process, so they are ASM-READ only:
// the FADD/FSUB ST(2),ST(0)-form ops at 0043c0f8/0043c104/0043c1f6/0043c251 were
// not disambiguated beyond the byte dumps this session; the transforms mirror the
// self-tested sibling bodies at fortress.cpp:1454-1469 / 4276-4287).
void __attribute__((thiscall)) CFortress_UpdateDeathSequence(CFortress *this_)
{
    int32_t nStage = this_->deathStage19c;                 // 0043bf8b-9a
    if (nStage != 0 && nStage != 1) return;

    if (nStage == 1) {
        int32_t nTimer = this_->deathTimer1a0;             // 0043bfa0
        if ((nTimer & 7) == 0) {                           // 0043bfa9 TEST CL,0x7; JNZ
            int32_t nTier = this_->deathFloatstoneTier1a8; // 0043bfb3 (index int32, no clamp)
            float fRadius = (float)(((ld)g_aDeathDurationByTier_546470[nTier]
                                   - (ld)nTimer) / (ld)g_aDeathDurationByTier_546470[nTier]
                                   * (ld)g_aDeathMaxRadiusByTier_546488[nTier]); // 0043bfbf-0043bfd3
            float fRadiusSq = (float)((ld)fRadius * (ld)fRadius);              // 0043bfd9-e1

            if (nTimer > 10 && this_->proj1ac != NULL) {   // 0043bfe5 JLE (flags of CMP ECX,0xa)
                this_->proj1ac->pendingDestroy = 1;        // 0043bff1 [+0x1c0]
                this_->proj1ac = NULL;                     // 0043bffb
            }
            if (this_->proj1ac != NULL)                    // 0043c001
                this_->proj1ac->anim[0] = (float)((ld)this_->deathTimer1a0
                                                * (ld)g_fOneOver32_53be68);    // 0043c00b-17 [eff+0xa4]

            int32_t nCount = this_->componentCount;        // 0043c01d
            for (int32_t i = 0; nCount > 0 && i < nCount; ++i) {   // entry guard + JL backedge
                CFortressComponent *pComp = this_->components3d90[i];
                // 0043c03e-0043c064: gate on localPos.x^2 + localPos.z^2 vs radiusSq
                if (x87_c0((ld)pComp->localPos.x * (ld)pComp->localPos.x
                         + (ld)pComp->localPos.z * (ld)pComp->localPos.z,
                           (ld)fRadiusSq)) {
                    uint32_t uAttacker = (uint32_t)(uint8_t)this_->b12c;  // 0043c066 MOV DL +
                    // PUSH EDX with stale high 24 bits (see header note)
                    ld ldHp = CFortressComponent_ApplyDamage(pComp, 10000.0f, uAttacker);
                    if (x87_c3(ldHp, 0.0L)) {              // 0043c079-84 FCOMP 0.0; TEST AH,0x40
                        CFortress *pOwn = pComp->fortress; // 0043c09c [EDI+0x3f0]
                        // 0043c096-0043c155: the verified sin/cos world transform
                        float fSin1 = FastMath_Cos((float)((ld)pOwn->heading
                                                        - (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34));
                        float fCosY1 = FastMath_Cos(pOwn->heading);
                        float fWorldX = (float)((ld)fCosY1 * (ld)pComp->localPos.x
                                              + (ld)fSin1 * (ld)pComp->localPos.z
                                              + (ld)pOwn->posX);
                        float fSin2 = FastMath_Cos((float)((ld)pOwn->heading
                                                        - (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34));
                        float fCosY2 = FastMath_Cos(pOwn->heading);
                        float fWorldZ = (float)((ld)fCosY2 * (ld)pComp->localPos.z
                                              + (ld)pOwn->posZ
                                              - (ld)fSin2 * (ld)pComp->localPos.x);
                        SoundSetChannelPos(g_SoundMgr_5b78c8, 0, fWorldX, pOwn->posY, fWorldZ, 0);
                        pComp->unk3e0 = 0;                 // 0043c15d-75 store order
                        pComp->unk3dc = 1;
                        pComp->unk3e4 = 0;
                        pComp->unk3ec = 0;
                        pComp->unk444 = 1;
                        break;                             // 0043c175 falls to 0043c17b
                    }
                }
                nCount = this_->componentCount;            // 0043c086
            }

            // 0043c17b-0043c309: explosion FX around a random angle
            int32_t nAngleIdx = Crt_Rand() & 0xff;         // 0043c17b
            float fAngle = (float)((ld)nAngleIdx * (ld)g_fPi_53bd28 * (ld)g_fOneOver128_53bd88);
            float fSinA = FastMath_Cos((float)((ld)fAngle - (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34));
            Vec3f vLocal;
            vLocal.x = (float)((ld)fRadius * (ld)fSinA);   // 0043c1b8-0043c1d3
            vLocal.y = 0.1f;                               // 0043c1ca immediate store
            float fCosA = FastMath_Cos(fAngle);            // 0043c1d7
            vLocal.z = (float)((ld)fCosA * (ld)fRadius);   // 0043c1f0
            float fSinF = FastMath_Cos((float)((ld)this_->heading
                                            - (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34)); // 0043c1dc-ea
            float fCosF = FastMath_Cos(this_->heading);
            Vec3f vWorld;
            vWorld.x = (float)((ld)fCosF * (ld)vLocal.x + (ld)fSinF * (ld)vLocal.z
                             + (ld)this_->posX);           // 0043c1f0-0043c251
            vWorld.y = this_->posY;                        // 0043c1f9-c1ff
            fSinF = FastMath_Cos((float)((ld)this_->heading
                                       - (ld)g_fPi_53bd28 * (ld)g_fHalf_53bd34)); // 0043c25b recompute
            fCosF = FastMath_Cos(this_->heading);
            vWorld.z = (float)((ld)fCosF * (ld)vLocal.z + (ld)this_->posZ
                             - (ld)fSinF * (ld)vLocal.x);  // 0043c270-0043c286
            SpawnHexSurfaceEffect(this_, 0x4f, vLocal.x, vLocal.y, vLocal.z); // 0043c28a-a9
            if ((this_->flags2e0 & 0x40000u) != 0)         // 0043c2ae
                Fortress_SpawnRadialDebrisRing(this_, 8, 0x27,
                    vWorld.x, vWorld.y, vWorld.z, 1.0f);   // 0043c2ba-0043c2de
            else {
                // 0043c2e5-0043c307: SUB ESP,0xc + MOV [EAX],ECX / [EAX+4] / [EAX+8]
                // copies the three FLOAT stack slots ([ESP+0x28]/+0x40/+0x44) raw into
                // ParticleSpawnBurst's (p1, p2bit, p3) argument slots. p2 is a bit slot
                // (SpawnParticleSpread F32_SetBits it back to a float), so vWorld.y's
                // bits must be bit-copied: a float argument into the uint32_t p2 would
                // truncate (5.5f -> 5u -> 7e-45f downstream). Same shape as
                // component.cpp:2092-2097.
                uint32_t uY;
                memcpy(&uY, &vWorld.y, sizeof uY);
                ParticleSpawnBurst(0, 2, vWorld.x, uY, vWorld.z, 0, 0);
            }
        }

        nTimer = this_->deathTimer1a0 - 1;                 // 0043c30c-15
        this_->deathTimer1a0 = nTimer;
        if (nTimer > 0) return;                            // 0043c31b-1d JG
        this_->i1f4 = 1;                                   // 0043c323
        return;                                            // 0043c32d-34
    }

    // ---- stage 0: 0043c335-0043c468 ----
    uint32_t uSeed = (uint32_t)this_->deathRandSeed1a4;    // 0043c335
    if (uSeed & 1u) {                                      // 0043c340 TEST AL,1
        this_->scriptVelCmd2a8 |= 1u;                      // 0043c344-51
    } else {
        this_->scriptVelCmd2a8 |= 2u;                      // 0043c359-61
    }
    if (uSeed & 2u) this_->scriptAccelCmd2b4 |= 1u;        // 0043c36c-78
    else            this_->scriptAccelCmd2b4 |= 2u;        // 0043c37a

    int32_t nTimer = this_->deathTimer1a0 - 1;             // 0043c37c-8b
    this_->deathTimer1a0 = nTimer;
    if (nTimer > 0) return;                                // 0043c391 JG

    this_->deathStage19c = 1;                              // 0043c39f MOV [0x19c],EDX(1)
    this_->deathTimer1a0 = g_aDeathDurationByTier_546470[this_->deathFloatstoneTier1a8];
    this_->proj1ac = this_->proj0e4;                       // 0043c3ac-ba
    if (this_->proj1ac == NULL) return;                    // 0043c3c0 JZ

    CProjectileOrEffect *pEff = this_->proj1ac;
    pEff->hexRow14c = 16;                                  // 0043c3cc [eff+0x14c]
    pEff->hexCol150 = 16;                                  // 0043c3de [eff+0x150]
    Vec3f vPos;
    vPos.x = (float)((ld)pEff->hexRow14c * (ld)g_fHexColStep_53bd30
                   + (ld)(pEff->hexCol150 & 1) * (ld)g_fHexHalfWidth_574ca0
                   - (ld)g_fHexHalfWidth_574ca0 * (ld)g_fThirtyTwo_53bd74); // 0043c3f1-0043c42f
    vPos.y = 0.1f;                                         // 0043c45a (the hd store at c439 is dead)
    vPos.z = (float)((ld)g_fHexHalfDepth_574c7c * (ld)g_fThirtyTwo_53bd74
                   - (ld)pEff->hexCol150 * (ld)g_fHexRowStepZ_574cf4); // 0043c431-0043c464
    Proj_SpawnEffect(pEff, g_DeathExplosionArchetype_5af988, &vPos.x, this_, 0); // 0043c468
}
RE_REPLACE_SIG(0x0043bf80, CFortress_UpdateDeathSequence, "fortress.cpp", "83ec245355");

// ---- helpers for the two placement-preview renderers (M098a P098c/P098d) ----
// The pointer-set the placement preview keeps its distinct neighbour components in
// (CTor 0x00443230(cap), dtor 0x004432b0, insert 0x004432c0; the 0x0043a690 body
// reads +0x04 count / +0x08 items per round, slots E-0x124/E-0x120 THIS session).
// CPtrSet (this TU's view saw capacity 0x40 from its CTor call): ONE definition
// in src/game/shared_structs.h (H2, session 186).
#define CPtrSet_AddUnique                                                                           \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *compSet, void *pItem), 0x004432c0) // RET 4
// Mat4_Multiply 0x00427560 (canonical; rebuilt d3dapp.cpp:12253) fastcall
// ECX=out, EDX=a, stack=b RET 4. Euler_ToMatrixZXY 0x004d3070 comes from
// projectile.h:167 (REBUILT explore_render.cpp:1299).
#define Mat4_Multiply                                                                          \
    RE_FUNC(void (__attribute__((fastcall)) *)(float *pOut, const float *pA,                   \
                                               const float *pB), 0x00427560)  // RET 4
#define g_afOrientationYaw_589b20 ((const float *)(uintptr_t)0x00589b20u) // rotation-slot yaws

// Cross-TU prototypes (definitions in src/game/world.cpp, same types -> same
// C++ mangling): the conduit renderers and the arc/arrow previews.
void __attribute__((fastcall)) PowerGrid_RenderConduitModelBetweenPoints(
    const float *pStartPos, const float *pEndPos, float animRate);      // 0x00472840
void __attribute__((fastcall)) CFortressComponent_RenderPowerGridConduits(
    CFortressComponent *comp, int32_t bUsePassedRate, float animRate);  // 0x00472760
void __attribute__((fastcall)) UnitDef_RenderFiringArcPreview(
    const void *mat, const void *unitDef, const void *clipRect);        // 0x00473150
void __attribute__((fastcall)) UnitDef_RenderFootprintOrientationArrow(
    const void *mat, const void *unitDef, const void *clipRect);        // 0x004735e0

// 0x0043a690: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nOrientation,
// const CComponentDef *pDef), RET 0xc (P098c_prep; audit OK; NOT TESTABLE - the
// CPtrSet CTor/dtor allocate on the CRT game heap (0x00443230) and the two
// conduit renderers draw 3D models; ALL FLOW RE-READ FROM ASM THIS SESSION
// 0x0043a690-0x0043ab54). Power-conduit PLACEMENT PREVIEW: insert the distinct
// non-null hexGrid neighbours of every footprint hex of the candidate unit into
// a 0x40-slot set (skip footprint entries whose flag byte bit 0x40 is set);
// accumulate the 80-bit-round-tripped per-group supply(+0x14)/demand(+0x0c) of
// each set member's group ONCE (stack groupVisited window [E-0x100], group count
// = gridMgr+0x04); HUD ints g_nHudPowerSupply/Demand = __ftol((def cap100/cap110
// + bonus) * [0x0053be44]); the conduit animation scale is 0.0f when DEMAND >=
// SUPPLY, else 5.0f, else 3.0f when 2*DEMAND >= SUPPLY (both FCOM/FCOMP C0 tests
// INCLUDE unordered - kept with !(a >= b) below); draw
// PowerGrid_RenderConduitModelBetweenPoints(hexWorldPos, &comp->localPos, scale)
// for every set member, zero powerTimer1a8 on ALL components (componentCount
// snapshot bound, guard RE-READS +0x3d8c per element and MOVs through the NULL
// clamp exactly like the original fault), then CFortressComponent_
// RenderPowerGridConduits(comp, 1, scale) for the components whose group was
// visited; dtor the set. hexWorldPos uses the same 80-bit chain as 0x0043ab60.
void __attribute__((thiscall)) CFortress_RenderPlacementPowerConduits(
    CFortress *this_, const int32_t *pHex, int32_t nOrientation, const CComponentDef *pDef)
{
    CPtrSet adjSet;
    CPtrSet_Init(&adjSet, 0x40);                       // 0043a699-9f
    volatile float fSupplyBonus = 0.0f;                // slots E-0x114 (supply) /
    volatile float fDemandBonus = 0.0f;                // E-0x118 (demand): the original
                                                       // FADD's from / FSTPs to these
                                                       // float dwords every round
    if (this_->powerGridMgr3d94 == NULL) {             // 0043a6a8-c0
        CPtrSet_Destroy(&adjSet);
        return;                                        // RET 0xc
    }
    int32_t nGroups = this_->powerGridMgr3d94->groupCount04;  // MOV EAX,[EAX+4] 0043a6d5
    int32_t groupVisited[64];
    // The original REP-STOSDs only nGroups dwords (0043a6df-e9) and then indexes
    // the window by comp->powerGridIdx1b0 with NO bound check - out-of-group
    // indices read STACK GARBAGE there. That cannot be mimicked with an
    // uninitialised local, so the whole window is zeroed (fixed value; a
    // gridIdx >= nGroups then simply treats the group as unvisited).
    for (int i = 0; i < 64; ++i)
        groupVisited[i] = 0;
    if (nGroups > 0) { }                               // (the REP STOSD is subsumed above)

    int16_t fpIdx = pDef->footprintIdx34;              // 0043a6f7 MOVSX [EAX+0x34]
    const uint8_t *pFp = g_FootprintHexData
                         + (ptrdiff_t)g_FootprintOffsetTable[fpIdx] * 2; // 0043a6fb-703
    if (*pFp != 0) {                                   // 0043a70a-713
        int32_t rotOff = nOrientation << 4;            // SHL EDX,0x4 0043a724
        do {
            uint8_t packed = pFp[-1];                  // 0043a737 MOV AL,[ECX-1]
            int32_t lut = ((int32_t)(packed >> 4) - 8)
                          + ((((packed & 0x0F) - 8) + rotOff) << 4);   // 0043a73a-74d
            int32_t hx = (int32_t)g_acFootprintRotX[lut];              // 0043a74f
            int32_t hy = (int32_t)g_acFootprintRotY[lut];              // 0043a756
            if ((pHex[1] & 1) != 0 && (hy & 1) != 0)   // 0043a75d-69 odd-row nudge
                hx++;
            hy += pHex[1];                             // 0043a76c
            hx += pHex[0];                             // 0043a771

            if ((*pFp & 0x40) == 0) {                  // TEST AL,0x40 0043a773-75
                int32_t xm1 = hx - 1, xp1 = hx + 1, ym1 = hy - 1, yp1 = hy + 1;
                // four straight neighbours 0043a77b-0043a856
                if (xm1 >= 0 && xm1 < 32 && hy >= 0 && hy < 32) {
                    CFortressComponent *pComp =
                        (CFortressComponent *)(uintptr_t)this_->hexGrid[xm1][hy];
                    if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                }
                if (xp1 >= 0 && xp1 < 32 && hy >= 0 && hy < 32) {
                    CFortressComponent *pComp =
                        (CFortressComponent *)(uintptr_t)this_->hexGrid[xp1][hy];
                    if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                }
                if (hx >= 0 && hx < 32 && ym1 >= 0 && ym1 < 32) {
                    CFortressComponent *pComp =
                        (CFortressComponent *)(uintptr_t)this_->hexGrid[hx][ym1];
                    if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                }
                if (hx >= 0 && hx < 32 && yp1 >= 0 && yp1 < 32) {
                    CFortressComponent *pComp =
                        (CFortressComponent *)(uintptr_t)this_->hexGrid[hx][yp1];
                    if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                }
                // diagonals, parity of hy: odd -> (xp1,ym1),(xp1,yp1)
                // 0043a857-0043a8ce; even -> (xm1,ym1),(xm1,yp1) 0043a8cf-0043a93c
                if (hy & 1) {
                    if (xp1 >= 0) {
                        if (xp1 < 32 && ym1 >= 0 && ym1 < 32) {
                            CFortressComponent *pComp =
                                (CFortressComponent *)(uintptr_t)this_->hexGrid[xp1][ym1];
                            if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                        }
                        if (xp1 < 32 && yp1 >= 0 && yp1 < 32) {
                            CFortressComponent *pComp =
                                (CFortressComponent *)(uintptr_t)this_->hexGrid[xp1][yp1];
                            if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                        }
                    }
                } else {
                    if (xm1 >= 0) {
                        if (xm1 < 32 && ym1 >= 0 && ym1 < 32) {
                            CFortressComponent *pComp =
                                (CFortressComponent *)(uintptr_t)this_->hexGrid[xm1][ym1];
                            if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                        }
                        if (xm1 < 32 && yp1 >= 0 && yp1 < 32) {
                            CFortressComponent *pComp =
                                (CFortressComponent *)(uintptr_t)this_->hexGrid[xm1][yp1];
                            if (pComp != NULL) CPtrSet_AddUnique(&adjSet, pComp);
                        }
                    }
                }
            }
            pFp += 2;                                  // 0043a93d-4b
        } while (*pFp != 0);                           // 0043a951-54
    }

    // per-group supply/demand accumulation 0043a95a-0043a9c6; adjSet.count is
    // read ONCE here (EBP), the loop then clamps elements against that snapshot.
    int32_t nAdj = adjSet.count;
    for (int32_t i = 0; i < nAdj; ++i) {
        CFortressComponent *pComp =
            (i < nAdj) ? (CFortressComponent *)adjSet.items[i] : NULL;
        int32_t grp = pComp->powerGridIdx1b0;
        if (grp >= 0 && grp < 64) {
            if (groupVisited[grp] != 0)
                continue;
            groupVisited[grp] = 1;
        } else {
            // gridIdx outside the zeroed window read stack bytes in the original
            // (garbage, UNINIT); the C model skips such members (see note above)
            continue;
        }
        PowerGridManager *pGrid = this_->powerGridMgr3d94;  // RE-READ [ESI+0x3d94] 0043a995
        fDemandBonus = fDemandBonus + pGrid->sumPowerGen0c[grp];  // FLD/FADD/FSTP slots 0043a9a1-b7
        fSupplyBonus = fSupplyBonus + pGrid->sumMaxPriDemand14[grp];
    }

    // totals + HUD ints 0043a9c7-0043aa03 (x87_ftol = the CALL 0x005283d0 __ftol)
    ld fSupply = (ld)pDef->cap100 + (ld)fSupplyBonus;  // def 0x100 supply cap (cap100)
    ld fDemand = (ld)pDef->cap110 + (ld)fDemandBonus;  // def 0x110 demand cap (cap110)
    g_InspectorHotkeyVal1_5b6f08 = x87_ftol(fSupply * (ld)g_fTen_53be44);
    g_InspectorHotkeyVal2_5b70f0 = x87_ftol(fDemand * (ld)g_fTen_53be44);

    // animation scale 0043aa01-38: FCOM DEMAND vs SUPPLY (C0 incl. UNORDERED ->
    // 5/3 branch), then FCOMP 2*DEMAND vs SUPPLY (C0 incl. UNORDERED keeps 5).
    float fScale;
    if (!(fDemand >= fSupply)) {                       // C0 = LT or unordered
        if (!(fDemand + fDemand >= fSupply))           // second FCOMP C0
            fScale = 5.0f;                             // 0x40a00000
        else
            fScale = 3.0f;                             // 0x40400000
    } else {
        fScale = 0.0f;                                 // 0043aa13
    }

    // hex world centre 0043aa3a-0043aa9c (same 80-bit chain as 0x0043ab60)
    float fPos[3];
    ld xTerm = (ld)pHex[0] * (ld)g_fHexColStep_53bd30;
    ld oddTerm = (ld)(pHex[1] & 1) * (ld)g_fHexHalfWidth_574ca0;
    fPos[0] = (float)((oddTerm + xTerm)
                      - (ld)g_fHexHalfWidth_574ca0 * (ld)g_fThirtyTwo_53bd74);
    fPos[1] = g_fZero_53bd3c;
    fPos[2] = (float)((ld)g_fHexHalfDepth_574c7c * (ld)g_fThirtyTwo_53bd74
                      - (ld)pHex[1] * (ld)g_fHexRowStepZ_574cf4);

    for (int32_t i = 0; i < nAdj; ++i) {               // bound = snapshot EBX; element
        CFortressComponent *pComp =                   // guard RE-READS adjSet.count
            (i < adjSet.count) ? (CFortressComponent *)adjSet.items[i] : NULL;
        PowerGrid_RenderConduitModelBetweenPoints(fPos, (const float *)pComp, fScale);
    }

    // zero powerTimer1a8 on every component 0043aad4-0043ab05 (the NULL clamp is
    // still stored through: the original MOVs [NULL+0x1a8],0 -> faults, and the
    // rebuilt body must fault too)
    int32_t nComp = this_->componentCount;             // EBP snapshot 0043aadc
    for (int32_t i = 0; i < nComp; ++i) {
        CFortressComponent *pComp =
            (i < this_->componentCount) ? this_->components3d90[i] : NULL;
        pComp->powerTimer1a8 = 0;
    }
    for (int32_t i = 0; i < nComp; ++i) {              // 0043ab06-0043ab40
        CFortressComponent *pComp =
            (i < this_->componentCount) ? this_->components3d90[i] : NULL;
        int32_t grp = pComp->powerGridIdx1b0;
        if (grp >= 0 && grp < 64 && groupVisited[grp] != 0)
            CFortressComponent_RenderPowerGridConduits(pComp, 1, fScale);
    }
    CPtrSet_Destroy(&adjSet);                             // 0043ab41-45
}
RE_REPLACE_SIG(0x0043a690, CFortress_RenderPlacementPowerConduits, "fortress.cpp", "81ec340100");

// 0x0043ab60: __thiscall(CFortress *this_, const int32_t *pHex, int32_t
// nOrientation, const CComponentDef *pDef, const void *pClipCtx), RET 0x10
// (P098d_prep; audit OK; NOT TESTABLE - UnitDef_RenderFiringArcPreview
// 0x00473150 / UnitDef_RenderFootprintOrientationArrow 0x004735e0 draw into the
// live render state; ALL FLOW RE-READ FROM ASM THIS SESSION 0x0043ab60-
// 0x0043ad32). Draws the ghost-unit firing arc + footprint orientation arrow at
// a candidate hex: localPos = (oddRow nudge hex centre, 0.1f, z centre), Euler
// Y = (pi + def->angleOffset(+0xdc)) + g_afOrientationYaw_589b20[nOrientation],
// Euler_ToMatrixZXY -> matLocal; with g_DebugDraw [0x00574a60] != 0 the chain is
// matTemp = matLocal * this_->matrix(+0x2c), matLocal = matTemp *
// g_ViewProjMatrix(0x5b7598) and BOTH draws use matLocal; with it == 0 each draw
// uses matTemp = matLocal * this_->matrix (NO view-projection factor). The arrow
// rebuilds the Euler with Y = pi + yawTable[nOrientation] (no def angleOffset).
// arg4 flows through as the renderers' 3rd (clip) parameter unchanged.
void __attribute__((thiscall)) CFortress_RenderPlacementArcAndArrow(
    CFortress *this_, const int32_t *pHex, int32_t nOrientation, const CComponentDef *pDef,
    const void *pClipCtx)
{
    float fPos[3], fEuler[3], matLocal[16], matTemp[16];

    // 0043ab77-0043ac1f: the hex centre chain (same constants/80-bit form as in
    // 0x0043a690's fPos above) and the two Euler slots.
    ld xTerm = (ld)pHex[0] * (ld)g_fHexColStep_53bd30;
    ld oddTerm = (ld)(pHex[1] & 1) * (ld)g_fHexHalfWidth_574ca0;
    ld yawArc = (ld)g_fPi_53bd28 + (ld)pDef->angleOffset;   // FLD pi 0043ab91, FADD [ESI+0xdc]
    fPos[0] = (float)((oddTerm + xTerm)
                      - (ld)g_fHexHalfWidth_574ca0 * (ld)g_fThirtyTwo_53bd74);
    fPos[1] = 0.1f;                                    // dword 0x3dcccccd 0043ac07
    fPos[2] = (float)((ld)g_fHexHalfDepth_574c7c * (ld)g_fThirtyTwo_53bd74
                      - (ld)pHex[1] * (ld)g_fHexRowStepZ_574cf4);
    fEuler[0] = 0.0f;                                  // dword store 0043ac0f
    fEuler[1] = (float)(yawArc + (ld)g_afOrientationYaw_589b20[nOrientation]); // 0043abec/abff
    fEuler[2] = g_fZero_53bd3c;                        // FLD [0x0053bd3c] 0043abf3
    Euler_ToMatrixZXY(fPos, fEuler, matLocal);     // CALL 0x004d3070 0043ac23

    if (g_DebugDraw != 0) {                            // 0043ac28-2f MOV EAX,[0x00574a60]
        Mat4_Multiply(matTemp, matLocal, this_->matrix);       // 0043ac35-41
        Mat4_Multiply(matLocal, matTemp, (const float *)g_ViewProjMatrix); // 0043ac46-53
        UnitDef_RenderFiringArcPreview(matLocal, pDef, pClipCtx);  // 0043ac66
        fEuler[1] = (float)((ld)g_fPi_53bd28
                            + (ld)g_afOrientationYaw_589b20[nOrientation]); // 0043ac6b-85
        Euler_ToMatrixZXY(fPos, fEuler, matLocal); // 0043ac89
        Mat4_Multiply(matTemp, matLocal, this_->matrix);       // 0043ac8e-97
        Mat4_Multiply(matLocal, matTemp, (const float *)g_ViewProjMatrix); // 0043ac9c-a9
        UnitDef_RenderFootprintOrientationArrow(matLocal, pDef, pClipCtx);     // 0043acb5
    } else {
        Mat4_Multiply(matTemp, matLocal, this_->matrix);       // 0043acc7-88? accf-d3
        UnitDef_RenderFiringArcPreview(matTemp, pDef, pClipCtx);   // 0043ace6
        fEuler[1] = (float)((ld)g_fPi_53bd28
                            + (ld)g_afOrientationYaw_589b20[nOrientation]); // 0043aceb-f8
        Euler_ToMatrixZXY(fPos, fEuler, matLocal); // 0043ad09
        Mat4_Multiply(matTemp, matLocal, this_->matrix);       // 0043ad0e-17
        UnitDef_RenderFootprintOrientationArrow(matTemp, pDef, pClipCtx);      // 0043ad23
    }
}
RE_REPLACE_SIG(0x0043ab60, CFortress_RenderPlacementArcAndArrow, "fortress.cpp", "81eca00000");

// ============================================================================
// I112 session 118 (M098b chunks P098j/P098k of reply M098b_reply): the
// screen-space bounding square, the power toggle for selected components, the
// harvested-resource entry point, damage attribution, the player-vs-player
// team test and the two alert-timer raisers. Field offsets and call semantics
// below are the PREP's (address comments from P098j/P098k_prep); pinned by the
// differential self-tests in src/selftest/st_fortress.cpp. 0x0043c480 was
// ALSO re-read in full from decomp/strat_all.asm THIS session (its test failed
// on the prep's max-X line; everything else in the body matched the asm:
// byte gate TEST [hud18+0x20],2 at 0x0043c490, loop i=0..6, corner picks
// 3dd0/3dd8 + 3dd4/3ddc and y=+/-4.0f at 0x0043c55a-9e, the four rect updates
// 0x0043c5c5-602 ([0]=minX [4]=minY [8]=maxX [0xc]=maxY), the min-6 pads at
// 0x0043c613-65a (newMax = oldMin - pad + 6) and the 80-bit FILD/FMUL/FDIV +
// __ftol chain at 0x0043c4f0-525 including the two *pOutSize stores. The other
// six functions keep prep semantics pinned by their passing tests only
// (chunk rule: only failing tests get the asm re-checked).
// Repo-name mapping: prep CUnitDef -> repo CComponentDef (comp->def,
// maxHealth28); uSelectionFlags -> selectionFlags (0x15c); prep's
// pOwnerFortress/pOriginalFortress -> +0x3f0 fortress / +0x3f4 ownerFortress;
// uPowerFlags -> stateFlags (0x438) bit 0x4; fCurrentHealth -> curHealth550;
// nComponentCount/ppComponents -> componentCount/components3d90; the bounds ->
// bounds_3dd0[4] with index order [0]=3dd0 [1]=3dd4 [2]=3dd8 [3]=3ddc (as
// stored by 0x00430a80 at :968-971); the 0x2cc/0x2d0 counters keep the
// *(uint32_t *)&byte2cc dword idiom (precedent :938, :4164-4185; the save
// record copies only the low byte); fResource* -> f1d68/f1d6c/floatstone;
// nAlertTimer -> field170 (uint32 with the signed compares of :3504).
// ============================================================================

// Callee macros new to this file. CMatrix4x4_ProjectPointToScreen shape from
// st_explore.cpp:463-474 (fastcall ECX=matrix, EDX=world, stack out int32[3]
// then viewport, RET 8). The stats trio is ALREADY REBUILT in stats.cpp
// (st_stats.cpp:377-414) - calling through the VA goes through our hook.
#define CMatrix4x4_ProjectPointToScreen \
    RE_FUNC(void (__attribute__((fastcall)) *)(const float *pMat, const Vec3f *pWorld, \
                                               int32_t *pOut3, const void *pViewport), 0x004a6cd0)
#define CGameStatsScreen_AddFloatstoneGathered \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pStats, int32_t nPlayerIdx, int32_t nAmount), 0x0051b0e0)
#define CGameStatsScreen_AddOreGathered \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pStats, int32_t nPlayerIdx, int32_t nAmount), 0x0051b120)
#define CGameStatsScreen_AddCrystalGathered \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pStats, int32_t nPlayerIdx, int32_t nAmount), 0x0051b160)
// int32 table at 0x005464a0; entries 0/1 are the g_aAlertThresholds_5464a0 /
// g_nAlertThreshold2_5464a4 globals already named at :2811-2812.

// 0x0043c480: __thiscall(CFortress *this_, int32_t *pOutRect, int32_t *pOutSize),
// RET 0x8 (P098j). Screen-space square around the fortress: rect =
// [minX, minY, maxX, maxY], size = min(height, width); 0 = not visible / behind
// the clip plane. The halfWidth * [0x0053bd7c] / clipW division stays in 80-bit
// until __ftol (x87.h convention of this file: explicit long double).
int32_t __attribute__((thiscall)) CFortress_GetScreenSpaceBoundingRect(CFortress *this_, int32_t *pOutRect, int32_t *pOutSize)
{
    // 0x0043c48d: gate on bit 0x2 of the HUD-bracket dword [hud18+0x20] (bit
    // 0x80 of the same dword marks the selected CORE component, component.h:463)
    if (((*(const uint32_t *)((const uint8_t *)this_->hud18 + 0x20)) & 0x2u) == 0)
        return 0;

    // 0x0043c49a: combined = fortress world matrix * g_ViewProjMatrix
    float mCombined[16];
    Mat4_Multiply(mCombined, this_->matrix, (const float *)g_ViewProjMatrix);

    // 0x0043c4ab: project the local origin
    Vec3f vPoint;
    vPoint.x = 0.0f;
    vPoint.y = 0.0f;
    vPoint.z = 0.0f;
    int32_t vScreen[3];
    CMatrix4x4_ProjectPointToScreen(mCombined, &vPoint, vScreen, g_ViewportB_5b71d8);

    // 0x0043c4da..0x0043c525: perspective size at the origin (clipW = row-3 dot
    // of the point; vPoint is still (0,0,0) here, so it is just mCombined[15])
    int32_t nHalfWidth = (g_ClipRight_5b6d58 - g_ClipLeft_5b6d50) / 2;
    long double ldScaledHalfWidth = (long double)nHalfWidth
                                  * (long double)g_fCalvingForceImpact2_53bd7c;
    long double ldClipW = (long double)vPoint.x * (long double)mCombined[3]
                        + (long double)vPoint.y * (long double)mCombined[7]
                        + (long double)vPoint.z * (long double)mCombined[11]
                        + (long double)mCombined[15];
    *pOutSize = x87_ftol((long double)(ldScaledHalfWidth / ldClipW));   // FILD/FMUL/FDIV + CALL 0x005283d0

    // 0x0043c527: behind the clip plane -> nothing to draw
    if (vScreen[2] < 0)
        return 0;

    // 0x0043c533..0x0043c548: seed the rect with the projected origin
    pOutRect[3] = vScreen[1];
    pOutRect[1] = vScreen[1];
    pOutRect[2] = vScreen[0];
    pOutRect[0] = vScreen[0];

    int32_t nMinY = pOutRect[1];
    int32_t nMaxY = pOutRect[3];
    int32_t nMinX = pOutRect[0];
    int32_t nMaxX = pOutRect[2];

    // 0x0043c54a..0x0043c60d: project hull-box corners 0..6; y extent fixed
    // +/-4.0f, x/z from bounds_3dd0 ([0]=3dd0 [1]=3dd4 max side as picked by
    // bits 1/4 of the index, [2]=3dd8 [3]=3ddc the other side)
    for (int32_t i = 0; i < 7; ++i) {
        vPoint.x = ((i & 1) != 0) ? this_->bounds_3dd0[0] : this_->bounds_3dd0[2];
        vPoint.y = ((i & 2) != 0) ? 4.0f : -4.0f;
        vPoint.z = ((i & 4) != 0) ? this_->bounds_3dd0[1] : this_->bounds_3dd0[3];

        CMatrix4x4_ProjectPointToScreen(mCombined, &vPoint, vScreen, g_ViewportB_5b71d8);
        if (vScreen[2] < 0)
            return 0;

        nMinY = pOutRect[1];                      // 0x0043c5c5: min Y
        if (nMinY >= vScreen[1]) nMinY = vScreen[1];
        pOutRect[1] = nMinY;
        nMaxY = pOutRect[3];                      // 0x0043c5d4: max Y
        if (nMaxY <= vScreen[1]) nMaxY = vScreen[1];
        pOutRect[3] = nMaxY;
        nMinX = pOutRect[0];                      // 0x0043c5e2: min X
        if (nMinX >= vScreen[0]) nMinX = vScreen[0];
        pOutRect[0] = nMinX;
        nMaxX = pOutRect[2];                      // 0x0043c5f3: max X =
        if (nMaxX <= vScreen[0]) nMaxX = vScreen[0];  // max([+8], x) (CMP/JLE
        pOutRect[2] = nMaxX;                              // 0x0043c5f8-5fa; the
                                                          // PREP text was a
                                                          // mistranscription)
    }

    // 0x0043c613..0x0043c636: enforce a minimum height of 6, centred
    int32_t nHeight = nMaxY - nMinY;
    if (nHeight < 6) {
        int32_t nPadY = (6 - nHeight) >> 1;
        nMinY -= nPadY;
        pOutRect[1] = nMinY;
        nMaxY = (nMaxY - nHeight - nPadY) + 6;
        pOutRect[3] = nMaxY;
        nHeight = nMaxY - nMinY;
    }

    // 0x0043c638..0x0043c65a: same for the width
    int32_t nWidth = nMaxX - nMinX;
    if (nWidth < 6) {
        int32_t nPadX = (6 - nWidth) >> 1;
        nMinX -= nPadX;
        pOutRect[0] = nMinX;
        nMaxX = (nMaxX - nWidth - nPadX) + 6;
        pOutRect[2] = nMaxX;
        nWidth = nMaxX - nMinX;
    }

    // 0x0043c65c: size = min(height, width)
    if (nHeight < nWidth)
        nWidth = nHeight;
    *pOutSize = nWidth;
    return 1;
}
RE_REPLACE_SIG(0x0043c480, CFortress_GetScreenSpaceBoundingRect, "fortress.cpp", "83ec605355");

// 0x0043c690: __thiscall(CFortress *this_), RET 0 (P098j). The "T" power
// toggle: with components selected (selectionFlags bits 0x3) it turns the
// "powered off" flag (stateFlags bit 0x4 at +0x438) on for every selected
// eligible component, or clears it on the selected ones if none was off;
// with nothing selected it does the same over ALL components. Eligible means:
// +0x3f4 == +0x3f0 (not a borrowed/clone component), or if borrowed also
// curHealth550 < def->maxHealth28 (per the PREP's branch split). The counters
// at +0x2cc (previous tick) / +0x2d0 (this tick) use the dword-alias idiom;
// a change of the unselected-flagged count plays voice cue 0xcf.
void __attribute__((thiscall)) CFortress_ToggleSelectedComponentsPower(CFortress *this_)
{
    // 0x0043c696..0x0043c6ce: count components with selection bits 0x3 set
    int32_t nCount = this_->componentCount;
    int32_t nSelectedCount = 0;
    for (int32_t i = 0; i < nCount; ++i) {
        if ((this_->components3d90[i]->selectionFlags & 3u) != 0)
            ++nSelectedCount;
    }

    // 0x0043c6d0..0x0043c990: at least one component selected
    if (nSelectedCount != 0) {
        // 0x0043c6d8..0x0043c747: count selected eligible components WITHOUT flag 0x4
        int32_t nEligibleUnflagged = 0;
        for (int32_t i = 0; i < this_->componentCount; ++i) {
            CFortressComponent *pComp = this_->components3d90[i];
            uint32_t uSel = pComp->selectionFlags;
            if (pComp->fortress == pComp->ownerFortress) {
                if ((uSel & 3u) != 0 && pComp->curHealth550 < pComp->def->maxHealth28) {
                    if ((pComp->stateFlags & 4u) == 0)
                        ++nEligibleUnflagged;
                }
            } else {
                if ((uSel & 3u) != 0 && (pComp->stateFlags & 4u) == 0)
                    ++nEligibleUnflagged;
            }
        }

        if (nEligibleUnflagged != 0) {
            // 0x0043c749..0x0043c7da: some selected component is still powered:
            // switch ALL selected eligible ones off
            for (int32_t i = 0; i < this_->componentCount; ++i) {
                CFortressComponent *pComp = this_->components3d90[i];
                uint32_t uSel = pComp->selectionFlags;
                if (pComp->fortress == pComp->ownerFortress) {
                    if ((uSel & 3u) != 0 && pComp->curHealth550 < pComp->def->maxHealth28) {
                        if ((pComp->stateFlags & 4u) == 0)
                            pComp->stateFlags |= 4u;
                    }
                } else {
                    if ((uSel & 3u) != 0 && (pComp->stateFlags & 4u) == 0)
                        pComp->stateFlags |= 4u;
                }
            }
            *(uint32_t *)&this_->byte2d0 = 0;             // +0x2d0 dword store
            return;
        }
        // 0x0043c7db..0x0043c849: all selected eligible ones already off:
        // clear flag 0x4 on the selected ones, count the flag that REMAINS on
        // unselected components, and play cue 0xcf when that count changes
        int32_t nRemainingFlagged = 0;
        for (int32_t i = 0; i < this_->componentCount; ++i) {
            CFortressComponent *pComp = this_->components3d90[i];
            if ((pComp->selectionFlags & 3u) != 0)
                pComp->stateFlags &= ~4u;
            else if ((pComp->stateFlags & 4u) != 0)
                ++nRemainingFlagged;
        }
        int32_t nPrev = (int32_t)*(uint32_t *)&this_->byte2cc;      // +0x2cc
        *(uint32_t *)&this_->byte2d0 = (uint32_t)nRemainingFlagged; // +0x2d0
        if (nPrev != nRemainingFlagged)
            SoundAccumChannel(g_SoundMgr_5b78c8, 0xcf);               // 0x005221c0 RET 4
        return;
    }

    // 0x0043c84a..0x0043c990: nothing selected -> the same over ALL components
    int32_t nEligibleUnflagged = 0;
    for (int32_t i = 0; i < this_->componentCount; ++i) {
        CFortressComponent *pComp = this_->components3d90[i];
        if (pComp->fortress == pComp->ownerFortress) {
            if (pComp->curHealth550 < pComp->def->maxHealth28) {
                if ((pComp->stateFlags & 4u) == 0)
                    ++nEligibleUnflagged;
            }
        } else {
            if ((pComp->stateFlags & 4u) == 0)
                ++nEligibleUnflagged;
        }
    }

    if (nEligibleUnflagged != 0) {
        // 0x0043c8af..0x0043c92e: switch every eligible component off
        for (int32_t i = 0; i < this_->componentCount; ++i) {
            CFortressComponent *pComp = this_->components3d90[i];
            if (pComp->fortress == pComp->ownerFortress) {
                if (pComp->curHealth550 < pComp->def->maxHealth28) {
                    if ((pComp->stateFlags & 4u) == 0)
                        pComp->stateFlags |= 4u;
                }
            } else {
                if ((pComp->stateFlags & 4u) == 0)
                    pComp->stateFlags |= 4u;
            }
        }
        *(uint32_t *)&this_->byte2d0 = 0;
    } else {
        // 0x0043c92f..0x0043c990: all already off -> clear flag 0x4 everywhere
        // and play cue 0xcf when anything actually was flagged
        int32_t nClearedCount = 0;
        for (int32_t i = 0; i < this_->componentCount; ++i) {
            CFortressComponent *pComp = this_->components3d90[i];
            if ((pComp->stateFlags & 4u) != 0)
                ++nClearedCount;
            pComp->stateFlags &= ~4u;
        }
        if (nClearedCount != 0)
            SoundAccumChannel(g_SoundMgr_5b78c8, 0xcf);
        *(uint32_t *)&this_->byte2d0 = 0;
    }
}
RE_REPLACE_SIG(0x0043c690, CFortress_ToggleSelectedComponentsPower, "fortress.cpp", "5153558be9");

// 0x0043c9a0: __thiscall(CFortress *this_, int32_t resourceType, float fAmount),
// RET 0x8 (P098k). Resource harvesting credit: add fAmount to the matching
// fortress counter (0x10000 -> f1d68, 0x20000 -> floatstone, 0x40000 -> f1d6c)
// and, while the net-session pointer at 0x00574644 is live (the PREP called
// this gate "campaign/fixed budget"; the repo has had this VA named
// g_NetSession_574644 since the net milestones), stamp the per-player gathered
// total in the stats screen for a NON-team player id (ownerId bit 0x10 clear).
void __attribute__((thiscall)) CFortress_AddHarvestedResource(CFortress *this_, int32_t resourceType, float fAmount)
{
    // 0x0043c9a0..0x0043c9ec
    if (resourceType == 0x10000)
        this_->f1d68 += fAmount;
    else if (resourceType == 0x20000)
        this_->floatstone += fAmount;
    else if (resourceType == 0x40000)
        this_->f1d6c += fAmount;

    // 0x0043c9ee..0x0043ca66
    if (g_NetSession_574644 != 0) {
        int8_t nOwner = this_->ownerId;                   // +0x12d
        if ((nOwner & 0x10) == 0) {
            int32_t nPlayerIdx = (int32_t)nOwner;
            if (resourceType == 0x10000)
                CGameStatsScreen_AddOreGathered(g_GameStats_5bc4a8, nPlayerIdx, (int32_t)fAmount);
            else if (resourceType == 0x20000)
                CGameStatsScreen_AddFloatstoneGathered(g_GameStats_5bc4a8, nPlayerIdx, (int32_t)fAmount);
            else if (resourceType == 0x40000)
                CGameStatsScreen_AddCrystalGathered(g_GameStats_5bc4a8, nPlayerIdx, (int32_t)fAmount);
        }
    }
}
RE_REPLACE_SIG(0x0043c9a0, CFortress_AddHarvestedResource, "fortress.cpp", "8b44240456");

// 0x0043ca70: __fastcall(int8_t ownerIdx, int8_t *pOutAttackerIdx,
// int8_t attackerIdx, uint32_t *pInOutTimestamp), RET 0x8 (P098k). Free
// damage-attribution helper (callers pass fortress +0x12c/+0x130 fields):
// damage from ANOTHER player stamps the attacker and refreshes the "last
// attacked" clock right away; self-damage only re-stamps the attacker after
// the clock is older than 30000 ms (unsigned ADD/CMP, same shape as
// CFortressComponent lastHitTime3fc at :335-338). The clock is the standard
// GameTime pair: frozen [0x005bd964] while the pause counter [0x005bd960] is
// nonzero, else CALL [0x006007b0] timeGetTime - [0x005bd968].
void __attribute__((fastcall)) DamageAttribution_UpdateLastAttacker(int8_t ownerIdx, int8_t *pOutAttackerIdx, int8_t attackerIdx, uint32_t *pInOutTimestamp)
{
    uint32_t uNow = (g_ClockPauseCount_5bd960 != 0)
                  ? g_ClockPausedAt_5bd964
                  : (imp_timeGetTime_6007b0() - g_ClockBaseTick_5bd968);

    // 0x0043ca76..0x0043caad
    if (attackerIdx != ownerIdx) {
        *pOutAttackerIdx = attackerIdx;
        *pInOutTimestamp = uNow;
    } else {
        // 0x0043cab0..0x0043cae0: self-damage re-attribution window
        if (*pInOutTimestamp + 30000u < uNow)
            *pOutAttackerIdx = attackerIdx;
    }
}
RE_REPLACE_SIG(0x0043ca70, DamageAttribution_UpdateLastAttacker, "fortress.cpp", "538a5c2408");

// 0x0043caf0: __fastcall(uint8_t playerA, uint8_t playerB), RET 0 (P098k).
// TRUE when the two players are on different teams. Player id encodings:
// 0xff = no player (team 0xff), bit 0x10 set = team (id & 0x0f), otherwise a
// player slot whose team byte is PlayerStats::m_teamId at entry+0x55 of the
// 0xb4-stride table at [g_GameStats_5bc4a8 + 0x28] (stats.cpp:120
// m_pPlayerStats, :75 m_teamId). Indices are (int32)(int8_t) sign-extended.
#undef Player_ArePlayersEnemies
uint32_t __attribute__((fastcall)) Player_ArePlayersEnemies(uint8_t playerA, uint8_t playerB)
{
    // 0x0043caf1..0x0043cb17: team id for A (CL in the original)
    const uint8_t *pStats = (const uint8_t *)g_GameStats_5bc4a8;
    uint8_t uTeamA;
    if (playerA == 0xffu)
        uTeamA = 0xffu;
    else if ((playerA & 0x10u) != 0)
        uTeamA = playerA & 0x0fu;
    else {
        const uint8_t *pPlayers = *(const uint8_t **)(pStats + 0x28); // 0x0043cb0e
        uTeamA = pPlayers[(int32_t)(int8_t)playerA * 0xb4 + 0x55];
    }

    // 0x0043cb1b..0x0043cb54: team id for B and the compare
    if (playerB == 0xffu)
        return (uTeamA != 0xffu) ? 1u : 0u;
    if ((playerB & 0x10u) != 0)
        return (uTeamA != (uint8_t)(playerB & 0x0fu)) ? 1u : 0u;
    const uint8_t *pPlayersB = *(const uint8_t **)(pStats + 0x28);   // 0x0043cb45
    return (uTeamA != pPlayersB[(int32_t)(int8_t)playerB * 0xb4 + 0x55]) ? 1u : 0u;
}
RE_REPLACE_SIG(0x0043caf0, Player_ArePlayersEnemies, "fortress.cpp", "568b35a8c4");

// 0x0043cb60: __thiscall(CFortress *this_, uint32_t damageType), RET 0x4
// (P098k). Raise the alert clock field170 (+0x170) to the threshold for the
// damage type: type 1 -> g_aAlertThresholds_5464a0, types 2/3 ->
// g_nAlertThreshold2_5464a4, type 0 / out of range -> untouched. Signed
// compare, identical shape to CFortress_ApplyRammingCollisionDamage :3504.
void __attribute__((thiscall)) CFortress_RaiseAlertTimerByDamageType(CFortress *this_, uint32_t damageType)
{
    switch (damageType) {
    case 1:
        if ((int32_t)this_->field170 < g_aAlertThresholds_5464a0[0]) // contents = table[0]
            this_->field170 = (uint32_t)g_aAlertThresholds_5464a0[0];
        break;
    case 2:
    case 3:
        if ((int32_t)this_->field170 < g_nAlertThreshold2_5464a4)
            this_->field170 = (uint32_t)g_nAlertThreshold2_5464a4;
        break;
    default:
        break;
    }
}
RE_REPLACE_SIG(0x0043cb60, CFortress_RaiseAlertTimerByDamageType, "fortress.cpp", "8b44240483");

// 0x0043cbb0: __thiscall(CFortress *this_, int32_t alertIndex), RET 0x4
// (P098k). Same raise with the threshold INDEX given by the caller into the
// 0x005464a0 int32 table (no range check on the index in the original per the
// PREP; callers pass the damage-type derived slots).
void __attribute__((thiscall)) CFortress_RaiseAlertTimerByIndex(CFortress *this_, int32_t alertIndex)
{
    int32_t nTarget = g_aAlertThresholds_5464a0[alertIndex];
    if ((int32_t)this_->field170 < nTarget)
        this_->field170 = (uint32_t)nTarget;
}
RE_REPLACE_SIG(0x0043cbb0, CFortress_RaiseAlertTimerByIndex, "fortress.cpp", "8b4424048b");

// ============================================================================
// I113 (M099) chunk 1 - P099a: effect-array owner teardown + the footprint
// lookup-table builders. Prepared by AI Studio (P099a_prep); names below are
// repo-canonical (CDynArray/CDynArrayPtrOwner from containers.h, the P096j
// g_FootprintOffsetTable/g_FootprintHexData views at this file's 5970-5973).
// ============================================================================

// Effect/projectile destructor (0x00466620, REBUILT in projectile.cpp:146 -
// the call through the original address hits our hook; same macro idiom as
// component.cpp:75 / net_sync.cpp:228).
#define Proj_Destroy RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00466620)

// Footprint/height-grid geometry (.rdata constants + .data floats; semantics
// pinned by the Footprint_InitLookupTables / footprint-preview differentials,
// see RE_NOTES Session 119):
// Height tables: ONE float slot at 0x005753e4, then the 63-entry table
// 0x005753e8..0x005754e0 (build loop end 0x005754e4 = past the LAST entry).
#define g_afFootprintHeightTable_5753e8 ((float *)(uintptr_t)0x005753e8u)
// 64-entry dword lookup the placement-preview bodies read with flags&0x3f
// (base 0x005753e4 = the single slot above + the 63-entry table shifted by 1).
#define g_aFootprintHeightLookup_5753e4 ((const uint32_t *)(uintptr_t)0x005753e4u)
// The two 6-row x 256-byte rotation tables written by
// Footprint_BuildHexRotationTables below; the P096j g_acFootprintRotX/Y macros
// (0x00575b67 / 0x00575567) are the +0x77 (row-0, "dir 7-ish") read views of
// these same tables.
#define g_aaFootprintRotY_5754f0       ((int8_t (*)[256])(uintptr_t)0x005754f0u)
#define g_aaFootprintRotX_575af0       ((int8_t (*)[256])(uintptr_t)0x00575af0u)
// 32x32 octant/hash grid written per hex-cell by Footprint_InitLookupTables.
#define g_auHexOctantHash_5b8a10       ((uint32_t (*)[32])(uintptr_t)0x005b8a10u)

// 0x0043cbd0: __thiscall(CDynArrayPtrOwner *this_ptr), RET 0 (P099a).
// The dtor/cleanup of the managed-effect HOLDER (ECX = the 8-byte owner at
// CFortress::managedEffectArray0d0, NOT the CFortress itself - V099 row).
// With bIsOwner set: for every non-NULL element call Proj_Destroy (0x00466620,
// rebuilt) then Mem_Free it; pArray == NULL or nCount <= 0 are no-ops.
// SELF-TESTED (session 119; Proj_Destroy/Mem_Free paths not reached - all
// item slots NULL in the test per P099a STEP 1).
void __attribute__((thiscall)) CFortress_DestroyManagedEffectArray(CDynArrayPtrOwner *this_ptr)
{
    if (this_ptr->bIsOwner != 0) {                          // 0x0043cbd0-cbd8
        CDynArray *pArr = this_ptr->pArray;
        int32_t nCount = (pArr != NULL) ? pArr->nCount : 0;
        void **ppItems = (pArr != NULL) ? (void **)pArr->pData : NULL;
        if (nCount > 0) {                                   // 0x0043cbed
            do {
                void *pElem = *ppItems;
                if (pElem != NULL) {
                    Proj_Destroy(pElem);                    // CALL 0x00466620
                    Mem_Free(pElem);                        // CALL 0x00523220
                }
                ppItems++;
                nCount--;
            } while (nCount != 0);
        }
    }
    // 0x0043cc0f-cc12: bare RET
}
RE_REPLACE_SIG(0x0043cbd0, CFortress_DestroyManagedEffectArray, "fortress.cpp", "8b41045356");

// 0x0043d0f0: __cdecl(void), RET 0 (P099a). Precomputes the two rotation
// tables: row 0 = identity offsets (col-7, row-7) for every 16x16 cell, rows
// 1..5 = the 5 further 60-degree hex rotations, each derived from the PREVIOUS
// direction's (x,y) by the same rule (integer div floors = SAR, see test).
// SELF-TESTED (session 119).
void __cdecl Footprint_BuildHexRotationTables(void)
{
    for (int32_t row = 0, rowBase = 0; rowBase < 0x100; rowBase += 0x10, row++) {
        for (int32_t col = 0; col < 0x10; col++) {          // 0x0043d155-16e
            int32_t idx = rowBase + col;
            g_aaFootprintRotX_575af0[0][idx] = (int8_t)(row - 7);
            g_aaFootprintRotY_5754f0[0][idx] = (int8_t)(col - 7);

            int32_t curY = col - 7;
            int32_t curX = row - 7;
            for (int32_t dir = 1; dir <= 5; dir++) {        // 0x0043d170-1ba
                int32_t t1 = (curY > 0) ? (curY + 1) : curY;
                int8_t nextY = (int8_t)((t1 / 2) + curX);

                int32_t t2 = (curY <= 0) ? (curY - 1) : curY;
                int32_t t3 = (-curY - (t2 / 2)) + curX;
                if (t3 < 0) {
                    t3 -= 1;
                }
                int8_t nextX = (int8_t)(t3 / 2);

                g_aaFootprintRotY_5754f0[dir][idx] = nextY;
                g_aaFootprintRotX_575af0[dir][idx] = nextX;

                curX = (int32_t)nextX;
                curY = (int32_t)nextY;
            }
        }
    }
}
RE_REPLACE_SIG(0x0043d0f0, Footprint_BuildHexRotationTables, "fortress.cpp", "83ec205355");

// 0x0043cdc0: __cdecl(void), RET 0 (P099a). The one-time init of the
// footprint subsystem: walk the stride-2 footprint records at 0x00548679 and
// write each record-run END index into the 154-entry offset table at
// 0x00576740 (entry 0 = 0), call Footprint_BuildHexRotationTables (0x0043ce03),
// fill the 63-entry squared-height table at 0x005753e8 (80-bit chain:
// (i*i)*k in x87, spilled once at the FSTP), and fill the 32x32 octant/hash
// grid at 0x005b8a10 around the grid centre - dx is kept 80-bit for |dx| but
// ALSO spilled to a 32-bit float (FST [ESP+0x1c]) whose rounded value drives
// the sign tests. SELF-TESTED (session 119).
void __cdecl Footprint_InitLookupTables(void)
{
    // 0x0043cdc0-cdf4: record-run ends -> g_FootprintOffsetTable (the const
    // P096j view is for readers; this builder writes the table, hence the
    // non-const local pointer).
    int16_t *pOutOffset = (int16_t *)(uintptr_t)0x00576740u;
    *pOutOffset = 0;
    pOutOffset++;
    int32_t idx = 0;
    do {
        const uint8_t *pCur = g_FootprintHexData + idx * 2;
        while (*pCur != 0) {
            pCur += 2;
            idx++;
        }
        idx++;                                              // terminator record
        *pOutOffset = (int16_t)idx;
        pOutOffset++;
    } while ((uintptr_t)pOutOffset < 0x00576874u);          // 154 entries total

    Footprint_BuildHexRotationTables();                     // CALL 0x0043d0f0

    // 0x0043ce08-ce35: 63 squared-height floats, 80-bit product chain.
    for (int32_t hIdx = 0; hIdx < 63; hIdx++) {
        long double fVal = (long double)hIdx;
        g_afFootprintHeightTable_5753e8[hIdx] =
            (float)((fVal * fVal) * (long double)k_fHeightStepScale_53be80);
    }

    // 0x0043ce37-ce4f: grid centre kept in x87 (ST3/ST2 across the loop).
    long double centerX = (long double)g_fHexHalfStepX_5754e8 * (long double)k_fGridExtent32_53be84;
    long double centerZ = (long double)g_fHexHalfStepZ_574d90 * (long double)k_fGridExtent32_53be84;
    long double zero = (long double)k_fZero_53be88;

    // 0x0043ce55-cfd7: 32x32 octant/hash lookup grid (cell [col][row]).
    for (int32_t row = 0; row < 32; row++) {
        int32_t rowParity = row & 1;
        uint32_t rowShift = (uint32_t)(row << 6);
        uint32_t *pGridCell = &g_auHexOctantHash_5b8a10[0][row];
        long double rowOffsetX = (long double)rowParity * (long double)g_fHexHalfStepX_5754e8;
        long double dz = centerZ - (long double)row * (long double)g_fHexStepZ_576880;

        for (int32_t col = 0; col < 32; col++) {
            // FST [ESP+0x1c] rounds dx to float for the sign checks while
            // the 80-bit value drives |dx|.
            long double dx80 = ((long double)col * (long double)k_fFootprintColStep_53be74 + rowOffsetX) - centerX;
            volatile float dx32 = (float)dx80;
            long double absDx = (dx80 < zero) ? -dx80 : dx80;
            long double absDz = (dz < zero) ? -dz : dz;

            // 0x0043ceba-cee7: hash = ((col | row<<6) * 0xFEE7) << 8 & 0x3ff00
            uint32_t combined = (uint32_t)col | rowShift;
            uint32_t hash = (((combined * (uint32_t)(-0x119)) << 8) & 0x3ff00u);
            *pGridCell = hash;

            // 0x0043cee9-cf42: dx >= 0 half (C3/C0 = FCOMP-style, x87)
            if ((long double)dx32 >= zero) {
                if (dz >= zero) {
                    if (absDx <= absDz) {
                        hash |= 0x01u;
                        *pGridCell = hash;
                    }
                    if (absDz <= absDx) {
                        *pGridCell |= 0x02u;
                    }
                }
                if (dz <= zero) {
                    if (absDz <= absDx) {
                        *pGridCell |= 0x04u;
                    }
                    if (absDx <= absDz) {
                        *pGridCell |= 0x08u;
                    }
                }
            }
            // 0x0043cf44-cfaf: dx <= 0 half
            if ((long double)dx32 <= zero) {
                if (dz <= zero) {
                    if (absDx <= absDz) {
                        *pGridCell |= 0x10u;
                    }
                    if (absDz <= absDx) {
                        *pGridCell |= 0x20u;
                    }
                }
                if (dz >= zero) {
                    if (absDz <= absDx) {
                        *pGridCell |= 0x40u;
                    }
                    if (absDx <= absDz) {
                        *pGridCell |= 0x80u;
                    }
                }
            }
            pGridCell += 32;
        }
    }
}
RE_REPLACE_SIG(0x0043cdc0, Footprint_InitLookupTables, "fortress.cpp", "83ec14ba42");

// Printf-style writer on a VFS file (0x00426940, REBUILT in d3dapp.cpp:11827,
// __cdecl(pFile, fmt, ...), plain RET; call sites here all use caller
// ADD ESP,0x8/0xc/0x10 like 0043d046/0043d067/0043d0c4).
#define VFile_PrintfFormatted RE_FUNC(void (__cdecl *)(void *, const char *, ...), 0x00426940)

// 0x0043cff0: __cdecl(void), bare RET (P099a; canonical name = the macro
// menu.cpp:340 already registers, Footprint_DumpTxt; the 0x004e4c80 cheat
// dumper CALLs it at 0x004e5388). NOT TESTABLE (writes footdata.txt through
// the real VFS). asm-read IN FULL THIS session (241 B; source file label
// "C:\strat\strat\asource\Fprint.cpp" in the binary itself):
// - open (0x0043cff1-d00e): VFS_Open (0x004dbcf0, thiscall
//   ECX=[0x005eaec0]) with "footdata.txt" (0x005466f0), mode 0x00545560,
//   src file 0x00546700, line 0x70; file ptr EBX, NULL -> straight to RET
//   (0x0043d010-12).
// - for i = 0..0x99 (JL 0043d0ae): "//%s\n" (0x005466e8) with the name
//   POINTER table [i] at 0x00548fb0 (MOV EAX,[EBP*4+0x548fb0] 0043d01d);
//   MOVSX word table at 0x00576740 (0043d024) -> walk g_FootprintHexData +
//   off*2 printing "{0x%02x,0x%02x}, " (0x005466d4) with (pCur[-1], pCur[0])
//   (PUSH CL-byte then DL-byte order 0043d053-5f), a raw newline (0x00541294)
//   while (count&7)==7 (0043d065-7c), until the flag byte at +2 is 0;
//   terminator "{NULL,NULL},\n" (0x005466c4) or, for i == 0x99 (CMP 0043d08a),
//   "{NULL,NULL}\n" (0x005466b4).
// - tail (0x0043d0b4): printf(0x005466ac, &g at 0x005bbd60), then
//   VFS_CloseFile (0x004dbd80) on the frame slot holding
//   EBX (LEA/MOV/PUSH 0043d0c7-cf).
void __cdecl Footprint_DumpTxt(void)
{
    void *pFile = VFS_Open(
        g_pFileManager_5eaec0,
        (const char *)(uintptr_t)0x005466f0u,          // "footdata.txt"
        (const char *)(uintptr_t)0x00545560u,          // open mode
        (const char *)(uintptr_t)0x00546700u,          // "C:\strat\strat\asource\Fprint.cpp"
        0x70);
    if (pFile == NULL)                                 // 0x0043d010-12
        return;

    const char * const *pNames = (const char * const *)(uintptr_t)0x00548fb0u;
    for (int32_t i = 0; i < 0x9a; i++) {               // 0x0043d01d-d0ae
        VFile_PrintfFormatted(pFile, (const char *)(uintptr_t)0x005466e8u, pNames[i]);
        const uint8_t *pCur = g_FootprintHexData + (int32_t)g_FootprintOffsetTable[i] * 2;
        int32_t nCount = 0;
        if (*pCur != 0) {                              // 0x0043d04b-4d
            do {
                VFile_PrintfFormatted(pFile, (const char *)(uintptr_t)0x005466d4u,
                                      (uint32_t)pCur[-1], (uint32_t)pCur[0]);
                if ((nCount & 7) == 7)                 // 0x0043d065-7c
                    VFile_PrintfFormatted(pFile, (const char *)(uintptr_t)0x00541294u);
                pCur += 2;
                nCount++;
            } while (*pCur != 0);                      // 0x0043d07f-88
        }
        VFile_PrintfFormatted(pFile, (i == 0x99) ? (const char *)(uintptr_t)0x005466b4u
                                                 : (const char *)(uintptr_t)0x005466c4u);
    }
    VFile_PrintfFormatted(pFile, (const char *)(uintptr_t)0x005466acu,
                          (const void *)(uintptr_t)0x005bbd60u);
    void *pFileToClose = pFile;                        // 0x0043d0c7-cb
    VFS_CloseFile(g_pFileManager_5eaec0, &pFileToClose);
}
RE_REPLACE_SIG(0x0043cff0, Footprint_DumpTxt, "fortress.cpp", "518b0dc0ae");

// ---- P099b (I113 chunk 1): the unit-placement footprint PREVIEW builder ----
// Preview hex entries: (x, y) hex pair + height dword + status color, all
// parallel arrays indexed by OUTPUT record (NOT by hex index).
struct SHexCoord2D {
    int32_t x;  // +0x00
    int32_t y;  // +0x04
};
static_assert(sizeof(SHexCoord2D) == 0x08, "SHexCoord2D size");

#define g_aUnitPreviewCoords_5760f4    ((SHexCoord2D *)(uintptr_t)0x005760f4u)
#define g_afUnitPreviewHeights_576414  ((float *)(uintptr_t)0x00576414u)
// unit colors = the SAME int32 array CFortress_SimulateUnitPlacementTotalCost
// (0x00436780, this file 7308) calls g_anFootprintHexStatus_5765a4; one
// canonical name per address.
// aura trio (new globals, semantics pinned by the d200/dac0 differentials):
#define g_aAuraPreviewCoords_574d9c    ((SHexCoord2D *)(uintptr_t)0x00574d9cu)
#define g_afAuraPreviewHeights_5750bc  ((float *)(uintptr_t)0x005750bcu)
#define g_auAuraPreviewColors_57524c   ((uint32_t *)(uintptr_t)0x0057524cu)
// auraType (def +0x229, 1..) -> footprint table index (int16 at stride 4):
#define g_aAuraFootprintIdx_549218     ((const uint8_t *)(uintptr_t)0x00549218u)

// 0x0043d200: __thiscall(CFortress *this_, const int32_t *pHex, int32_t nFacing,
// const CComponentDef *pDef, int32_t bAllowBridgeSim, int32_t nSimArg),
// RET 0x14 (P099b). Builds the unit-placement ghost preview: copies the def's
// cost triplet (BIT copy through fActionCost46f4..46fc, the 0043654d-6589
// memcpy idiom of CFortress_SimulateHexBuildTotalCost above), walks the def's
// footprint records (rotIdx at pFp[-1] rotated via g_acFootprintRotX/Y + the
// odd-row x nudge), classifies each cell into a status color (out-of-grid or
// flags bit 0x800 clear -> 2; flag bit 0x40 set branch 0x0b/((f&0x800000)|
// 0x5000000)>>23; exists-hex branches 2/2/6 with hexGrid / bit 0x800000; the
// build-boundary check reads *boundaryRadius_c4 vs the 0x005bc4f0 grid and
// CFortress_HasAnyOccupiedNeighborHex), emits blink-gated entries through the
// camera object [0x005bde80] (+0x98 enable / +0xa0 keep-index vs g_5b89bc&7 <
// 2), then the auraType footprint (colors 9 inside / 4 outside the grid), the
// busy/component-cap gate (byte13c, field148, buildActive14c, byte150 dwords,
// componentCount >= 0x40), the bridge check via
// CFortress_SimulateUnitPlacementTotalCost (nSimArg = its bBaseCostOnly), the
// affordability gate via CFortress_CanAffordResourceCost, and on any forced
// invalid overwrites unit colors with 2 and aura colors with 4. Returns the
// valid flag. SELF-TESTED (session 119; bridge/afford callees gated off in the
// test per P099b STEP 3).
int32_t __attribute__((thiscall)) CFortress_EvaluateUnitPlacementFootprintPreview(
    CFortress *this_, const int32_t *pHex, int32_t nFacing,
    const CComponentDef *pDef, int32_t bAllowBridgeSim, int32_t nSimArg)
{
    // 0x0043d200-263: cost triplet, footprint start, running counters
    memcpy(&this_->fActionCost46f4, &pDef->cost10, 4);
    memcpy(&this_->fActionCost46f8, &pDef->cost14, 4);
    memcpy(&this_->fActionCost46fc, &pDef->cost18, 4);

    int32_t bForceInvalidColors = 0;
    int32_t bValidPlacement = 1;
    int32_t nUnitHexCount = 0;
    int32_t nFootIdx = g_FootprintOffsetTable[pDef->footprintIdx34];
    const uint8_t *pFootCur = g_FootprintHexData + nFootIdx * 2;
    int32_t nBridgeOrExistingCount = 0;

    if (*pFootCur != 0) {
        int32_t facingShift = nFacing << 4;                  // 0x0043d269-28a
        uint32_t *pOutColor = (uint32_t *)&g_anFootprintHexStatus_5765a4[0];
        float *pOutHeight = &g_afUnitPreviewHeights_576414[0];
        SHexCoord2D *pOutCoord = &g_aUnitPreviewCoords_5760f4[0];

        do {
            // 0x0043d294-2d5: rotate the packed (dx,dy) nibble offset
            uint8_t packedOff = pFootCur[-1];
            int32_t rotLookupIdx = ((packedOff >> 4) - 8) + (((packedOff & 0x0f) - 8) + facingShift) * 16;
            int32_t hx = (int32_t)g_acFootprintRotX[rotLookupIdx];
            int32_t hy = (int32_t)g_acFootprintRotY[rotLookupIdx];
            if ((pHex[1] & 1) != 0 && (hy & 1) != 0)
                hx++;
            hx += pHex[0];
            hy += pHex[1];

            SHexCoord2D curHex;
            curHex.x = hx;
            curHex.y = hy;

            // 0x0043d2d9-3fc: cell classification -> status color
            uint32_t uColor;
            if (hx < 0 || hx >= 32 || hy < 0 || hy >= 32 || (this_->flags & 0x800u) == 0) {
                uColor = 2;                                  // 0x0043d76f
            } else {
                uint8_t flags = *pFootCur;
                uint32_t uCellFlags = this_->hexFlags[hx][hy];
                if ((flags & 0x40u) != 0) {
                    // 0x0043d318-345: floatstone-radius marker hex
                    if ((uCellFlags & 0x10000u) != 0) {
                        uColor = 0x0b;
                    } else {
                        uColor = ((uCellFlags & 0x800000u) | 0x5000000u) >> 23;
                    }
                } else {
                    // 0x0043d34a-3fc: land hex
                    if ((uCellFlags & 0x10000u) != 0) {
                        if (this_->hexGrid[hx][hy] != 0) {
                            uColor = 2; nBridgeOrExistingCount++;
                        } else if ((uCellFlags & 0x80000u) != 0) {
                            uColor = 2; nBridgeOrExistingCount++;
                        } else {
                            uColor = 6; nBridgeOrExistingCount++;
                        }
                    } else {
                        if ((uCellFlags & 0x800000u) != 0 || bAllowBridgeSim == 0) {
                            uColor = 2;
                        } else {
                            float fMaxRadiusSq = *this_->boundaryRadius_c4; // 0043d3.. FLD [[+0xc4]]
                            if (fMaxRadiusSq < g_afHexCenterDistGrid_5bc4f0[hx][hy]) {
                                uColor = 2;
                            } else {
                                uColor = 6;
                                if (CFortress_HasAnyOccupiedNeighborHex(this_, (const int32_t *)&curHex) != 0)
                                    nBridgeOrExistingCount++;
                            }
                        }
                    }
                }
            }

            // 0x0043d400-417: colors 6/8/10 keep the placement valid
            if (uColor != 6 && uColor != 8 && uColor != 10)
                bValidPlacement = 0;

            // 0x0043d417-480: emit the preview entry (camera-object blink gate)
            uint8_t *pView = (uint8_t *)g_pCameraController_5bde80;
            if (*(int32_t *)(pView + 0x98) != 0) {
                if (nFootIdx != *(int32_t *)(pView + 0xa0) || (int8_t)(g_5b89bc & 7u) < 2) {
                    pOutCoord->x = curHex.x;
                    pOutCoord->y = curHex.y;
                    *(uint32_t *)pOutHeight = g_aFootprintHeightLookup_5753e4[*pFootCur & 0x3fu];
                    nUnitHexCount++;
                    pOutCoord++;
                    *pOutColor = uColor;
                    pOutHeight++;
                    pOutColor++;
                }
            } else {
                pOutCoord->x = curHex.x;
                pOutCoord->y = curHex.y;
                *(uint32_t *)pOutHeight = 0;
                nUnitHexCount++;
                pOutCoord++;
                *pOutColor = uColor;
                pOutHeight++;
                pOutColor++;
            }

            // 0x0043d480-497: next footprint record
            pFootCur += 2;
            nFootIdx++;
        } while (*pFootCur != 0);
    }

    // 0x0043d4ac-62e: store unit count; aura footprint preview
    g_nUnitPreviewHexCount_5760f0 = nUnitHexCount;

    int8_t auraType = *(const int8_t *)((const uint8_t *)pDef + 0x229);
    if (auraType != 0) {
        int32_t nAuraHexCount = 0;
        int32_t nAuraFootIdx = *(const int16_t *)(g_aAuraFootprintIdx_549218 + (int32_t)auraType * 4);
        nAuraFootIdx = g_FootprintOffsetTable[nAuraFootIdx];
        const uint8_t *pAuraCur = g_FootprintHexData + nAuraFootIdx * 2;
        if (*pAuraCur != 0) {
            int32_t facingShift = nFacing << 4;
            uint32_t *pOutColor = &g_auAuraPreviewColors_57524c[0];
            float *pOutHeight = &g_afAuraPreviewHeights_5750bc[0];
            SHexCoord2D *pOutCoord = &g_aAuraPreviewCoords_574d9c[0];

            do {
                // 0x0043d51c-587: rotate + bounds
                uint8_t packedOff = pAuraCur[-1];
                int32_t rotLookupIdx = ((packedOff >> 4) - 8) + (((packedOff & 0x0f) - 8) + facingShift) * 16;
                int32_t hx = (int32_t)g_acFootprintRotX[rotLookupIdx];
                int32_t hy = (int32_t)g_acFootprintRotY[rotLookupIdx];
                if ((pHex[1] & 1) != 0 && (hy & 1) != 0)
                    hx++;
                hx += pHex[0];
                hy += pHex[1];

                uint32_t uAuraColor;
                if (hx >= 0 && hx < 32 && hy >= 0 && hy < 32) {
                    uAuraColor = 9;
                } else {
                    bValidPlacement = 0;
                    uAuraColor = 4;
                }

                // 0x0043d587-5f8: emit with the same blink gate
                uint8_t *pView = (uint8_t *)g_pCameraController_5bde80;
                if (*(int32_t *)(pView + 0x98) != 0) {
                    if (nAuraFootIdx != *(int32_t *)(pView + 0xa0) || (int8_t)(g_5b89bc & 7u) < 2) {
                        pOutCoord->x = hx;
                        pOutCoord->y = hy;
                        *(uint32_t *)pOutHeight = g_aFootprintHeightLookup_5753e4[*pAuraCur & 0x3fu];
                        nAuraHexCount++;
                        pOutCoord++;
                        *pOutColor = uAuraColor;
                        pOutHeight++;
                        pOutColor++;
                    }
                } else {
                    pOutCoord->x = hx;
                    pOutCoord->y = hy;
                    *(uint32_t *)pOutHeight = 0;
                    nAuraHexCount++;
                    pOutCoord++;
                    *pOutColor = uAuraColor;
                    pOutHeight++;
                    pOutColor++;
                }

                // 0x0043d5f8-60d: advance (terminator peeked before advancing)
                uint8_t nextB = pAuraCur[2];
                pAuraCur += 2;
                nAuraFootIdx++;
                if (nextB == 0)
                    break;
            } while (1);
        }
        g_nAuraPreviewHexCount_574d98 = nAuraHexCount;
    } else {
        g_nAuraPreviewHexCount_574d98 = 0;
    }

    // 0x0043d634-678: busy flags / component cap
    if (*(int32_t *)&this_->byte13c != 0 ||
        this_->field148 != 0 ||
        this_->buildActive14c != 0 ||
        *(int32_t *)&this_->byte150 != 0 ||
        this_->componentCount >= 0x40) {
        bValidPlacement = 0;
        bForceInvalidColors = 1;
    }

    // 0x0043d678-6ca: a land hex must exist; bridge simulation (0x00436780,
    // this TU) may reset the cost triplet and fail the placement
    if (bValidPlacement != 0) {
        if (nBridgeOrExistingCount == 0) {
            bForceInvalidColors = 1;
            bValidPlacement = 0;
        } else if (bAllowBridgeSim != 0) {
            if (CFortress_SimulateUnitPlacementTotalCost(this_, pHex, nFacing, pDef, nSimArg) == 0) {
                memcpy(&this_->fActionCost46f4, &pDef->cost10, 4);
                memcpy(&this_->fActionCost46f8, &pDef->cost14, 4);
                memcpy(&this_->fActionCost46fc, &pDef->cost18, 4);
                bValidPlacement = 0;
            }
        }
    }

    // 0x0043d6ca-72d: resource affordability
    float fCostOre = this_->fActionCost46f4;
    if (fCostOre > this_->f1d68 ||
        this_->fActionCost46f8 > this_->floatstone ||
        this_->fActionCost46fc > this_->f1d6c) {
        if (CFortress_CanAffordResourceCost(this_, fCostOre, this_->fActionCost46f8,
                                            this_->fActionCost46fc) == 0) {
            bForceInvalidColors = 1;
            bValidPlacement = 0;
        }
    }

    // 0x0043d72d-761: forced-invalid repaint
    if (bForceInvalidColors != 0) {
        int32_t uCount = g_nUnitPreviewHexCount_5760f0;
        for (int32_t i = 0; i < uCount; i++)
            g_anFootprintHexStatus_5765a4[i] = 2;
        int32_t aCount = g_nAuraPreviewHexCount_574d98;
        for (int32_t i = 0; i < aCount; i++)
            g_auAuraPreviewColors_57524c[i] = 4;
    }

    return bValidPlacement;                                  // 0x0043d761-76c
}
RE_REPLACE_SIG(0x0043d200, CFortress_EvaluateUnitPlacementFootprintPreview, "fortress.cpp", "83ec2c5355");

// ---- P099c (I113 chunk 1): the three placement-preview render calls ----
// The callee used by d780/d850 (world.cpp:5086 UnitPreview_Render3DComponentModel):
// fastcall(ECX = pivot float[3], EDX = worldOffset float[3]; stack: euler, scale,
// unitDef-ish byte block read at +0x48 (model id) / +0xec (team light row); RET 0xc).
#define UnitPreview_Render3DComponentModel \
    RE_FUNC(void (__attribute__((fastcall)) *)(const float *, const float *, const float *, \
                                               const float *, const uint8_t *), 0x00476790)
// .rdata constants of the two render wrappers:
// The camera near/ground float at [0x005bde3c] (camera.cpp calls it the "near
// dist" slot; used here as world Z base).

// 0x0043d780: __stdcall(uint8_t *pRingOwner, float fPitch), RET 0x8 (P099c;
// canonical name per the V099 row, Footprint_RenderFloatstoneRadiusRing).
// NOT TESTABLE (renders through the live 0x00476790 - st_world.cpp:2633 says
// no fake can stand in for it). asm-read IN FULL THIS session (196 B):
// frame: pivot = dwords [pRingOwner+0xc0/+0xc4/+0xc8] (0043d7b5-808:
// MOV+MOV+MOV), worldPos = {0,0,[0x005bde3c] - (-200.0f)} (FLD [5bde3c] /
// FSUB [0x0053be8c] / FSTP 0043d7d3, 814/830 store the two 0.0f), euler =
// {fPitch, (tick&0x7f)*(pi*0.0490874-chain) with ONE final 80-bit spill, 0.0}
// (FILD/FMULP/FSTP 0043d7bb-7f6), scale = {s,s,s} with s = FLD [EAX+0xcc] *
// FMUL [0x0053be94] spilled thrice (0043d7e7/80e/814). Call at 0043d838 is
// the 5-argument form the digest fixed for the M099 reply (docs/
// rebuild_replies_digest.md line 1369 item 2): ECX = &pivot (LEA 0043d81c),
// EDX = &worldPos (LEA 0043d818), stack &euler, &scale, pRingOwner. The
// caller 0x0047af70 (world.cpp) forwards two dwords; arg1 feeds 0x00476790's
// unitDef reads (+0x48 model id, +0xec light row), so it behaves like the
// ring's CComponentDef block - keep the byte pointer.
void __stdcall Footprint_RenderFloatstoneRadiusRing(uint8_t *pRingOwner, float fPitch)
{
    uint32_t tickMasked = (uint32_t)g_5b89bc & 0x7fu;                    // 0043d787-ad

    float fScale = (float)((long double)*(const float *)(pRingOwner + 0xcc)
                           * (long double)k_fTen_53be94);                // 0043d793-99
    float afScale[3];
    afScale[0] = fScale;                                                 // 0043d7e7-814
    afScale[1] = fScale;
    afScale[2] = fScale;

    // one 80-bit chain (K6c*K90*FILD tick), spilled exactly once at the FSTP:
    float afEuler[3];
    afEuler[0] = fPitch;                                                 // 0043d7c7-7dd
    afEuler[1] = (float)((long double)k_fPi_53be6c * (long double)k_fRingRotStep_53be90
                         * (long double)(int32_t)tickMasked);            // 0043d7d7-7f6
    afEuler[2] = 0.0f;                                                   // 0043d7eb-ed

    float afWorldPos[3];
    afWorldPos[0] = 0.0f;                                                // 0043d828-30
    afWorldPos[1] = 0.0f;
    afWorldPos[2] = (float)((long double)g_fCamGround_5bde3c
                            - (long double)k_fNeg200_53be8c);            // 0043d7a7-c1

    float afPivot[3];
    *(uint32_t *)&afPivot[0] = *(const uint32_t *)(pRingOwner + 0xc0);   // 0043d7b5/7fe
    *(uint32_t *)&afPivot[1] = *(const uint32_t *)(pRingOwner + 0xc4);   // 0043d802
    *(uint32_t *)&afPivot[2] = *(const uint32_t *)(pRingOwner + 0xc8);   // 0043d808

    UnitPreview_Render3DComponentModel(afPivot, afWorldPos, afEuler, afScale, pRingOwner);
}
RE_REPLACE_SIG(0x0043d780, Footprint_RenderFloatstoneRadiusRing, "fortress.cpp", "83ec308b44");

// CModelInstance (0xfc bytes): ONE definition in src/game/model_asset.h (HC3).
// In 0x0043d850: +0x40 holds pLightingContext, +0x94 animTimes holds the raw
// team-lighting dwords, +0xD8 is pSubObj, +0xEC is cached_model_verts (Mem_Free arg1),
// +0xF4 is pCustomColors (Mem_Free arg2), +0xF8 is nNumCustomColors (not freed here).

// Matrix builder / hierarchical renderer used by d850 (both REBUILT
// elsewhere; conventions per the sites cited in their canonical comments):
#define Euler_PivotScaleYXZ \
    RE_FUNC(void (__attribute__((fastcall)) *)(const float *pivot, const float *worldOffset, \
                                               const float *ang, const float *scale, float *outMat), 0x004d36b0) // explore_render.cpp:1459, RET 0xc
#define CModelInstance_RenderHierarchical \
    RE_FUNC(int (__attribute__((fastcall)) *)(void *self, int32_t edxFlag, int32_t stackArg), 0x004d0dd0) // renderqueue.cpp:2593, RET 4
#define HexOverlay_RenderColored3DHex \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *fort, const int32_t *hexPair, \
                                               float yPos, int32_t colorIdx), 0x004759c0) // world.cpp:4424, RET 8

// 0x0043d850: __stdcall(const int32_t *pHexCoord, int32_t nFacing,
// const uint8_t *pUnitDef), RET 0xc (P099c). NOT TESTABLE (0x004cc540 model
// loader + 0x004d0dd0 live renderer + CRT heap). asm-read IN FULL THIS
// session (623 B): builds the 0xfc-byte CModelInstance above (all init stores
// cited in the struct); worldPos = {x*2.51 + (y&1)*halfX - halfX*32, 0.2f,
// halfZ*32 - y*stepZ} with every term kept 80-bit and ONE FSTP per slot
// (E-0x120/E-0x11c/E-0x118); euler = {0, yaw[nFacing] + def[0xdc] + pi, 0}
// (E-0x12c..124); pivot = def+0xd0/d4/d8 (E-0x114..10c); scale =
// {def+0xe0 x3} (E-0x108/104/100). Model slot: g_aUnitModelTable[MOVSX
// def+0x48] (SHL 5 / ADD 5ba2f0 0043d9be-c1); demand-load through the
// FASTCALL LoadModel macro above (ECX=filename 0043d9e8, EDX=+0x08, stack
// slots+arg10..1c - matches the 0043da00 PUSH chain), FatalErrorBox("Unable
// to load unit %d\n", +0x08) when filename NULL (0043da07-12); model_asset =
// slots[subIndex] or the entry's own +0x00 when slots == NULL (0043da15-1f).
// Team-light row: g_TeamLightingTable[MOVSX byte def+0xec * 0x44] 17 dwords
// REP MOVSD (0043da22-50). Matrix = Euler_PivotScaleYXZ(pivot, worldPos,
// euler, scale, &matLocal) at 0043da65; render =
// CModelInstance_RenderHierarchical(&block, EDX=1, stack 1) at 0043da75.
// Tail (0043da7a-af): vtable slot-0 deleting dtor (PUSH 1) on +0xD8 when
// non-NULL, re-zero +0xD8, Mem_Free(+0xEC) then Mem_Free(+0xF4) - the
// Gemini-audit fix CONFIRMED from the asm: 0043da99 PUSH EAX then 0043da9f
// MOV ECX,[ESP+0x140] reads the PUSH-shifted slot E-0x8 = +0xF4 (NOT +0xF8;
// the 0x00476790 twin frees +0xF8 - this site differs).
void __stdcall Footprint_RenderGhostUnitModel(const int32_t *pHexCoord, int32_t nFacing,
                                              const uint8_t *pUnitDef)
{
    int32_t hexX = pHexCoord[0];                                 // 0043d86d FILD [ESI]
    int32_t hexY = pHexCoord[1];                                 // 0043d863
    int32_t hexYParity = hexY & 1;                               // 0043d873

    CModelInstance modelInst;
    modelInst.pLightingContext = NULL;                           // 0043d8bc
    modelInst.damageLevel = 0;                                   // 0043d8c3
    modelInst.unk_85 = 0;                                        // 0043d8ca
    modelInst.uDword88 = 0;                                      // 0043d8d1
    modelInst.uDword8C = 0;                                      // 0043d8d8
    for (int32_t i = 0; i < 17; i++)                             // 0043d8df REP STOSD
        modelInst.animTimesU32[i] = 0;
    modelInst.fRadiusSq = 0.0f;                                  // 0043d8e1 FSTP (0.0 chain)
    modelInst.model_asset = NULL;                                // 0043d8ff
    modelInst.pSubObj = NULL;                                    // 0043d906
    modelInst.uDwordDC = 0;                                      // 0043d914
    modelInst.uDwordE4 = 0;                                      // 0043d90d
    modelInst.nIntE8 = -1;                                       // 0043d91b
    modelInst.cached_model_verts = NULL;                         // 0043d926
    modelInst.cached_vert_count = 0;                             // 0043d92d
    modelInst.pCustomColors = NULL;                              // 0043d934
    modelInst.nNumCustomColors = 0;                              // 0043d93b

    // FLD [EBP+0xe0] 0x0043d8f4; three FST copies at 0x0043d94a/4e/52
    // (x87expr 0x0043d780-batch session 521: slots E-0x100/E-0x104/E-0x108 = scale x3;
    // the earlier comment cited 0x0043d9f4, which is a model-record field load).
    float fUnitScale = *(const float *)(pUnitDef + 0xe0);
    float afScale[3] = { fUnitScale, fUnitScale, fUnitScale };

    // worldPos: single 80-bit chains, one spill per slot (0043d881-d9d1)
    float afWorldPos[3];
    afWorldPos[0] = (float)((long double)hexX * (long double)k_fFootprintColStep_53be74
                            + (long double)hexYParity * (long double)g_fHexHalfStepX_5754e8
                            - (long double)g_fHexHalfStepX_5754e8 * (long double)k_fGridExtent32_53be84);
    *(uint32_t *)&afWorldPos[1] = 0x3e4ccccdu;                   // 0043d9b0 = 0.2f
    afWorldPos[2] = (float)((long double)g_fHexHalfStepZ_574d90 * (long double)k_fGridExtent32_53be84
                            - (long double)hexY * (long double)g_fHexStepZ_576880);

    float afEuler[3];
    afEuler[0] = 0.0f;                                           // 0043d9b8
    afEuler[1] = (float)((long double)g_afOrientationYaw_589b20[nFacing]
                         + (long double)*(const float *)(pUnitDef + 0xdc)
                         + (long double)k_fPi_53be6c);           // 0043d8a1-d9d5
    afEuler[2] = 0.0f;                                           // 0043d98b-d9d1

    float afPivot[3];
    *(uint32_t *)&afPivot[0] = *(const uint32_t *)(pUnitDef + 0xd0); // 0043d944/9a4
    *(uint32_t *)&afPivot[1] = *(const uint32_t *)(pUnitDef + 0xd4); // 0043d982/9a8
    *(uint32_t *)&afPivot[2] = *(const uint32_t *)(pUnitDef + 0xd8); // 0043d99e/9ac

    // 0x0043d8fa-d997: lighting context [[0x005bde80]] + 0x2c (DOUBLE deref)
    modelInst.pLightingContext = (uint8_t *)(*(const uint8_t **)(*(const uint8_t **)
                                         (uintptr_t)0x005bde80u)) + 0x2c;

    // 0x0043d993-da29: model table entry + demand load
    int32_t modelIdx = (int16_t)*(const uint16_t *)(pUnitDef + 0x48); // 0043d993 MOVSX
    SUnitModelEntry *pEntry = &g_aUnitModelTable[modelIdx];
    if (pEntry->ppModelSlots != NULL && pEntry->ppModelSlots[pEntry->nSubModelIndex] == NULL) {
        if (pEntry->pszFilename != NULL) {                       // 0043d9e8
            LoadModel(pEntry->pszFilename, pEntry->nSubModelIndex, pEntry->ppModelSlots,
                      pEntry->uLoadArg10, pEntry->uLoadArg14, pEntry->uLoadArg18,
                      pEntry->uLoadArg1C);                       // CALL 0x004cc540 0043da00
        } else {
            Stratosphere_FatalErrorBox(g_szErrUnableToLoadUnit, pEntry->nSubModelIndex); // 0043da07-12
        }
    }
    modelInst.model_asset = (CModelAsset *)((pEntry->ppModelSlots != NULL)
                              ? pEntry->ppModelSlots[pEntry->nSubModelIndex]
                              : pEntry->pDirectModel);            // 0043da15-1f / da29-da39

    // 0x0043da22-da50: 17-dword team-lighting row (MOVSX byte def+0xec);
    // g_TeamLightingTable is world.cpp:4333's name for 0x00549588 (there a
    // file-local #define, so the address is spelled out here).
    int32_t matRow = (int8_t)pUnitDef[0xec];
    const uint32_t *pSrcMat = ((const uint32_t *)(uintptr_t)0x00549588u) + matRow * 17;
    for (int32_t i = 0; i < 17; i++)
        modelInst.animTimesU32[i] = pSrcMat[i];

    // 0x0043da52-da75: transform matrix, then the hierarchical render
    Euler_PivotScaleYXZ(afPivot, afWorldPos, afEuler, afScale, modelInst.matLocal);
    CModelInstance_RenderHierarchical(&modelInst, 1, 1);

    // 0x0043da7a-dab1: cleanup tail (see header - frees +0xEC then +0xF4)
    if (modelInst.pSubObj != NULL) {
        typedef void (__attribute__((thiscall)) *DtorFn)(void *, int32_t);
        (*(DtorFn **)modelInst.pSubObj)[0](modelInst.pSubObj, 1);  // 0043da85-89 CALL [EDX]
    }
    modelInst.pSubObj = NULL;                                    // 0043da92
    Mem_Free(modelInst.cached_model_verts);                      // 0043da99-9a
    Mem_Free(modelInst.pCustomColors);                           // 0043da9f-aa (audit fix, asm-confirmed)
}
RE_REPLACE_SIG(0x0043d850, Footprint_RenderGhostUnitModel, "fortress.cpp", "81ec340100");

// 0x0043dac0: __thiscall(CFortress *this_), RET 0 (P099c; canonical name per
// RE_NOTES:8586 Footprint_RenderPlacementHexHighlights). Renders both preview
// sets through HexOverlay_RenderColored3DHex (0x004759c0, rebuilt in
// world.cpp; ECX = thiscall-style fortress - digest M099 item 3 - EDX =
// &coords[i], stack (height, color)). SELF-TESTED (non-positive counts;
// positive counts need the live world/renderer, P099c STEP 1).
void __attribute__((thiscall)) Footprint_RenderPlacementHexHighlights(CFortress *this_)
{
    for (int32_t i = 0; i < g_nUnitPreviewHexCount_5760f0; i++) { // 0x0043dac0-dafc
        HexOverlay_RenderColored3DHex(
            this_,
            (const int32_t *)&g_aUnitPreviewCoords_5760f4[i],
            g_afUnitPreviewHeights_576414[i],
            g_anFootprintHexStatus_5765a4[i]);
    }
    for (int32_t i = 0; i < g_nAuraPreviewHexCount_574d98; i++) { // 0x0043dafe-db3a
        HexOverlay_RenderColored3DHex(
            this_,
            (const int32_t *)&g_aAuraPreviewCoords_574d9c[i],
            g_afAuraPreviewHeights_5750bc[i],
            (int32_t)g_auAuraPreviewColors_57524c[i]);
    }
}
RE_REPLACE_SIG(0x0043dac0, Footprint_RenderPlacementHexHighlights, "fortress.cpp", "a1f0605700");

// ---- helpers for the savegame component ctor 0x0043ec70 (I113 chunk 3, P099d) ----
// Coordinate set the ctor keeps at CFortressComponent +0x53c (occupied footprint
// hexes) and +0x540 (aura hexes) - component.h models those slots as pad_53c:
// {cap, count, pX, pY} header (0x10) plus two count-element int32 arrays.
// new(0x10) 0043f244/0043f3c6; cap AND count := tile count (0043f256/259,
// 0043f3dc/df); pX/pY arrays via two new(count*4) 0043f265-27d / 0043f3eb-403.
struct SHexCoordSet {
    int32_t  capacity;                 // +0x00 (always equal to count here)
    int32_t  count;                    // +0x04
    int32_t *pX;                       // +0x08 (LEFT WRITTEN-GARBAGE when count == 0:
    int32_t *pY;                       // +0x0C  0043f25b/0043f3e1 JZ skips both new()s)
};
static_assert(offsetof(SHexCoordSet, capacity) == 0x00, "coordset cap");
static_assert(offsetof(SHexCoordSet, count) == 0x04, "coordset count");
static_assert(offsetof(SHexCoordSet, pX) == 0x08, "coordset pX");
static_assert(offsetof(SHexCoordSet, pY) == 0x0C, "coordset pY");

// Cross-TU prototypes (definitions in src/game/savegame.cpp, REBUILT there since
// I43; same types -> same C++ mangling, direct calls bind):
void *__attribute__((fastcall)) SaveGame_GetUnitTypeDefById(int16_t nId);   // CX, 0x004c1eb0
void __attribute__((thiscall)) CFortressComponent_DeserializeFromSaveRecord(
    CFortressComponent *self, const uint8_t *rec);                          // 0x004c28a0, RET 4

// Not-yet-rebuilt callees (names per docs/aistudio_findings.tsv 627/630 and
// digest:2482 - CPtrSet ctor/dtor/AddUnique macros are at fortress.cpp:10882-95):
#define CDamageStatScaler_RegisterScalableStat                                   \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *scaler, float fHealthy,     \
              float fDamaged, float *pStat, float *pInvStat), 0x00443c30) // RET 0x10
#define CFortressComponent_RebuildAdjacentComponentSet                           \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x004403f0)
#define CPowerGridManager_BuildConnectedGroups                                   \
    RE_FUNC(void (__attribute__((thiscall)) *)(PowerGridManager *gridMgr,        \
              CPtrSet *pAllComponents), 0x004433c0) // RET 4 (0043f5e5-f8)
                                                      // (FLD/FMUL 0043ed94-0ed; V101 23387)

// 0x0043ec70: __thiscall(CFortressComponent *this_ = ECX, uint8_t *pFortress,
// const uint8_t *pSaveRecord), RET 0x8, returns this (EAX=ESI 0043f71e).
// Savegame component constructor (P099d; canonical name aistudio_findings.tsv:607,
// digest:1371/2468; called for every 0x47a-byte record by the already-rebuilt
// CSaveGameManager loader, savegame.cpp:4251). ZEROES the runtime fields, resolves
// the def via (int16)record+0x89 through SaveGame_GetUnitTypeDefById, registers 19
// scalable stats (CDamageStatScaler new(0x198) at +0x620, cap 19 exactly saturated -
// V101 23385), stamps hexGrid(+0x2d88 occupancy=comp), hexFlags(+0x5784 |=0x800000)
// and hexHeights6784 from the footprint stream (same stride-2/g_FootprintOffsetTable
// walk as the preview code above, incl. the odd-row hx bump), keeps the tile list in
// the +0x53c set (temp lists capped QUIRK: write before the check, 40/100 entries),
// rebuilds the aura hexes into the +0x540 set through the REBUILT
// CFortressInfluenceGrid_AddUnitInfluenceToHex, rebuilds the adjacency pair +0x544/
// +0x548 (per-pass +0x544 RE-READ and the NULL-past-count receiver, digest:1372),
// inserts itself into the fort component set at fort+0x3d88 (inline CPtrSet::
// AddUnique QUIRK, RE_NOTES 23375-77), destroys+rebuilds the CPowerGridManager,
// demand-loads the model through g_aUnitModelTable (same chain as Footprint_
// RenderGhostUnitModel), builds two Euler_PivotScaleYXZ matrices from the record,
// runs the optional def+0xeb restore handler from table 0x005477c8, deserializes
// the record over the fresh fields (isAuthority=1) and frees the four temp arrays.
// NOT TESTABLE (CRT game heap, the model loader and the restore-handler table need
// the live game) - all 805 asm lines strat_all.asm 82308-83112 read against the
// prep THIS session; no correction was needed (audit OK), the repo views and named
// fields replaced the prep's local structs/macros.
void *__attribute__((thiscall)) CFortressComponent_CtorFromSave(
    CFortressComponent *this_, uint8_t *pFortress, const uint8_t *pSaveRecord)
{
    uint8_t *comp = (uint8_t *)this_;                     // MOV ESI,ECX 0043ec76

    // 0x0043ec7b-0043ece8: zero the runtime fields (17-dword STOSD covers
    // +0xdc..+0x11F); +0x130 = -1. Fixed values everywhere, never uninitialised.
    *(uint32_t *)(comp + 0x88) = 0;                       // 0043ec88
    comp[0xcc] = 0;                                       // 0043ec8e byte store
    comp[0xcd] = 0;                                       // 0043ec94
    *(uint32_t *)(comp + 0xd0) = 0;                       // 0043ec9a
    *(uint32_t *)(comp + 0xd4) = 0;                       // 0043eca0
    uint32_t *pDw = (uint32_t *)(comp + 0xdc);            // LEA/CLD 0043ec7b-86
    for (int32_t i = 0; i < 17; i++)
        pDw[i] = 0;                                       // REP STOSD 0043eca6
    *(uint32_t *)(comp + 0xd8)  = 0;                      // 0043ecae
    *(uint32_t *)(comp + 0x120) = 0;                      // 0043ecb4
    *(uint32_t *)(comp + 0x128) = 0;                      // 0043ecba
    *(uint32_t *)(comp + 0x12c) = 0;                      // 0043ecc0
    *(uint32_t *)(comp + 0x124) = 0;                      // 0043ecc6
    *(uint32_t *)(comp + 0x130) = 0xffffffffu;            // 0043eccc
    *(uint32_t *)(comp + 0x134) = 0;                      // 0043ecd6
    *(uint32_t *)(comp + 0x138) = 0;                      // 0043ecdc
    *(uint32_t *)(comp + 0x13c) = 0;                      // 0043ece2
    *(uint32_t *)(comp + 0x140) = 0;                      // 0043ece8
    SWeaponImpactParams_ClearOffset8(comp + 0x68c);       // LEA ECX 0043ecae / CALL 0043ecee

    // 0x0043ecf3-0043ed42: four temp coordinate arrays on the CRT game heap.
    // NO NULL check (the original stores through the new() results at 0043f169
    // etc. and faults on allocation failure; reproduced by the plain derefs).
    int32_t nUnitTiles = 0;                               // XOR EBP 0043ecf3
    int32_t *pUnitXT = (int32_t *)Mem_Alloc(0xa0);        // CALL 0x00523420 0043ecfa
    int32_t *pUnitYT = (int32_t *)Mem_Alloc(0xa0);        // 0043ed0b
    int32_t nAuraTiles = 0;                               // MOV [E+0x28],0 0043ed17
    int32_t *pAuraXT = (int32_t *)Mem_Alloc(0x190);       // 0043ed20
    int32_t *pAuraYT = (int32_t *)Mem_Alloc(0x190);       // 0043ed31

    // 0x0043ed3e-0043ed69: parent fortress and the unit/component definition.
    this_->fortress = (CFortress *)pFortress;             // MOV [ESI+0x3f0] 0043ed45
    this_->def = (CComponentDef *)SaveGame_GetUnitTypeDefById(
        *(const int16_t *)(pSaveRecord + 0x89));          // MOV CX 0043ed4b / CALL 0043ed52
    int32_t hexX   = *(const int32_t *)(pSaveRecord + 0x3a6); // 0043ed5d
    int32_t hexY   = *(const int32_t *)(pSaveRecord + 0x3aa); // 0043ed63
    int32_t nFacing = *(const int32_t *)(pSaveRecord + 0x3a2); // 0043ed69

    // 0x0043ed6f-0043edb5: CDamageStatScaler, 0x198 bytes (V101 23385: statCount
    // @+0x00 max 19, invMaxHealth +0x194). x87 chain FLD 1.0f / FLD maxHealth28 /
    // FMUL dword 0.5f / FXCH / FDIV 0043ed94-edad = 1.0f/(maxHealth28*0.5f), the
    // division done on the 80-bit stack (long double form, x87.h convention).
    void *pScalerT = Mem_Alloc(0x198);                    // CALL 0043ed80
    if (pScalerT != NULL) {
        *(uint32_t *)pScalerT = 0;                        // statCount = 0 0043eda5
        *(float *)((uint8_t *)pScalerT + 0x194) =
            (float)((long double)g_fOne_53beb8
                    / ((long double)this_->def->maxHealth28
                       * (long double)g_fHalf_53beac));   // FSTP +0x194 0043eda9
    }                                                     // NULL branch XOR ECX 0043edb3
    *(void **)(comp + 0x620) = pScalerT;                  // 0043edc8

    // 0x0043edb5-0043f0bf: the 19 RegisterScalableStat calls (def pairs ->
    // comp stat floats +0x554..+0x5bc and inverse-span slots +0x604..+0x61c;
    // pInvStat NULL = PUSH EBX(0)). The asm RELOADS [this+0x54c] and
    // [this+0x620] before EVERY call (0043edcf..f0be) - kept visible by spelling
    // the loads out. The def stat fields are NOT named in CComponentDef (they
    // live in its pad_114/pad_1ac/pad_1dc ranges), hence the raw dword reads.
// (pInvStat NULL = PUSH EBX(0) at the sites: pass NULL, NOT comp+0.)
#define STAT_PAIR(oDefA, oDefB, oCompA, pInv)                                     \
    CDamageStatScaler_RegisterScalableStat(*(void **)(comp + 0x620),              \
        *(const float *)((const uint8_t *)this_->def + (oDefA)),                  \
        *(const float *)((const uint8_t *)this_->def + (oDefB)),                  \
        (float *)(comp + (oCompA)), pInv)
    STAT_PAIR(0xf0, 0xf4, 0x554, (float *)(comp + 0x604));    // 0043edcf-ee0a
    STAT_PAIR(0x100, 0x104, 0x55c, (float *)(comp + 0x60c));  // (cap100/cap110 named
    STAT_PAIR(0x108, 0x10c, 0x564, (float *)(comp + 0x608));  //  in component.h: their
    STAT_PAIR(0x110, 0x114, 0x56c, NULL);                     //  pair partners are
    STAT_PAIR(0x118, 0x11c, 0x570, NULL);                     //  unnamed slots in the
    STAT_PAIR(0x120, 0x124, 0x574, NULL);                     //  pad_114 block)
    STAT_PAIR(0x128, 0x12c, 0x578, NULL);
    STAT_PAIR(0x1ac, 0x1b0, 0x58c, (float *)(comp + 0x610));
    STAT_PAIR(0x1b4, 0x1b8, 0x598, (float *)(comp + 0x614));  // shotEnergy@598 named
    STAT_PAIR(0x1c0, 0x1c4, 0x59c, NULL);
    STAT_PAIR(0x1c8, 0x1cc, 0x5a0, (float *)(comp + 0x618));  // arcMin1c8 named partner
    STAT_PAIR(0x1d0, 0x1d4, 0x5a4, (float *)(comp + 0x61c));  // arcMax1d0 named partner
    STAT_PAIR(0x1d8, 0x1dc, 0x5a8, NULL);                     // arcRange1d8 named partner
    STAT_PAIR(0x1e0, 0x1e4, 0x5b0, NULL);
    STAT_PAIR(0x1e8, 0x1ec, 0x5b4, NULL);
    STAT_PAIR(0x1f4, 0x1f8, 0x5b8, NULL);
    STAT_PAIR(0x204, 0x208, 0x5bc, NULL);
    STAT_PAIR(0x130, 0x134, 0x57c, NULL);                     // abilityDrain@57c named
    STAT_PAIR(0x138, 0x13c, 0x584, NULL);
#undef STAT_PAIR

    // 0x0043f0c4-0043f0d0: default ownership/team byte at component +0x148
    // (byte store into component.h pad_148[0]; byte lvalue - allowed aliasing).
    this_->pad_148[0] = g_uColor8_576961;

    // 0x0043f0d6-0043f244: decode the unit footprint onto the fortress hex grid.
    // Same record format as the preview walkers (rotIdx byte at pFp[-1], flags at
    // pFp, stride 2). NO bounds check here (the preview 0x0043d200 has one): the
    // original indexes hexGrid/hexFlags with the raw (hx<<5)+hy - faithfully kept.
    // QUIRK (both temp lists): the write happens BEFORE the count cap test, so the
    // 41st/101st tile writes one dword past the 0xa0/0x190 buffer (0043f169-f17d).
    const uint8_t *pFootCur = g_FootprintHexData
        + g_FootprintOffsetTable[this_->def->footprintIdx34] * 2;  // double MOVSX 0043f0d6-0e2
    if (*pFootCur != 0) {                                 // 0043f0e9-0f2 JZ 0043f244
        int32_t facingShift = nFacing << 4;               // 0043f0fc-106
        int32_t yParity = hexY & 1;                       // 0043f101/10a
        for (;;) {
            uint8_t uPacked = pFootCur[-1];               // MOV AL,[EDI-1] 0043f11a
            int32_t rotIdx = ((uPacked >> 4) - 8)
                             + (((uPacked & 0x0f) - 8) + facingShift) * 16; // 0043f11d-134
            int32_t hx = g_acFootprintRotX[rotIdx];       // MOVSX 0043f138
            int32_t hy = g_acFootprintRotY[rotIdx];       // MOVSX 0043f13f
            if (yParity != 0 && (hy & 1) != 0)            // TEST/JZ 0043f136/146-14d
                hx++;                                     // odd base row bump
            hx += hexX;                                   // 0043f14e-158
            hy += hexY;
            if ((*pFootCur & 0x40u) != 0) {
                // 0043f161-f196: blocked/collision entry: list only + "hex exists"
                // flag (the stored X carries the 0x40 bit in the temp list -
                // 0043f169-78 OR the dword back through the slot).
                pUnitXT[nUnitTiles] = hx | 0x40;
                pUnitYT[nUnitTiles] = hy;
                if (nUnitTiles < 0x28) nUnitTiles++;
                this_->fortress->hexFlags[hx][hy] |= 0x800000u;  // LEA 0043f17e-90
            } else {
                // 0043f19b-f22b: solid part of the unit: the hexGrid cell may be
                // taken by another component (two log lines + no grid change).
                int32_t *pCell = &this_->fortress->hexGrid[hx][hy];
                if (*pCell == 0) {                        // CMP ...,0 0043f1a8
                    pUnitXT[nUnitTiles] = hx;             // 0043f1c0 (no 0x40 bit)
                    pUnitYT[nUnitTiles] = hy;             // 0043f1c7
                    if (nUnitTiles < 0x28) nUnitTiles++;  // 0043f1bd-1cc
                    *pCell = (int32_t)(uintptr_t)this_;   // [ECX+EDI]=ESI 0043f1d3
                    *(uint32_t *)&this_->fortress->hexHeights6784[hx][hy] =
                        g_aFootprintHeightLookup_5753e4[*pFootCur & 0x3fu]; // 0043f1e0-ec
                } else {
                    // 0043f1f5-f22b: clash: bare-RET log stub 0x00404200 twice;
                    // second line gets BOTH def type-name strings (def+0x00).
                    NullSub_DebugLogStub((const char *)(uintptr_t)0x005469ccu);
                    CFortressComponent *pOther =
                        (CFortressComponent *)(uintptr_t)*pCell;
                    NullSub_DebugLogStub((const char *)(uintptr_t)0x005469acu,
                                         this_->def->pszName0,
                                         pOther->def->pszName0);
                }
            }
            // 0043f22e-23e: next stride-2 record
            uint8_t uNext = pFootCur[2];
            pFootCur += 2;
            if (uNext == 0)
                break;
        }
    }

    // 0x0043f244-0043f2c8: occupied-hexes SHexCoordSet at +0x53c.
    SHexCoordSet *pOcc = (SHexCoordSet *)Mem_Alloc(0x10); // 0043f244-4a
    if (pOcc != NULL) {
        pOcc->count = nUnitTiles;                         // 0043f256
        pOcc->capacity = nUnitTiles;                      // 0043f259
        if (nUnitTiles != 0) {                            // 0043f25b JZ keeps pX/pY
            pOcc->pX = (int32_t *)Mem_Alloc((size_t)nUnitTiles * 4); // 0043f265
            pOcc->pY = (int32_t *)Mem_Alloc((size_t)nUnitTiles * 4); // 0043f278
            for (int32_t i = 0; i < nUnitTiles; i++) {    // 0043f283-2ba
                pOcc->pX[i] = pUnitXT[i];
                pOcc->pY[i] = pUnitYT[i];
            }
        }
    }
    *(SHexCoordSet **)(comp + 0x53c) = pOcc;              // 0043f2c8

    // 0x0043f2ce-0043f450: the aura footprint (def+0x229 aura type id, same
    // 0x00549218 word lookup + offset table as CFortress_EvaluateUnitPlacement-
    // FootprintPreview at :11994). This variant checks 0<=hx,hy<32 and feeds every
    // in-range hex to the REBUILT influence-grid insert; the temp list cap is 100
    // (0x64) with the same write-before-cap QUIRK.
    int8_t nAuraType = *(const int8_t *)((const uint8_t *)this_->def + 0x229); // 0043f2ce
    if (nAuraType != 0) {
        int16_t nAuraFootIdx = *(const int16_t *)(g_aAuraFootprintIdx_549218
                                                  + (int32_t)nAuraType * 4);   // 0043f2df
        const uint8_t *pAuraCur = g_FootprintHexData
            + g_FootprintOffsetTable[nAuraFootIdx] * 2;   // 0043f2e7-ef
        if (*pAuraCur != 0) {                             // 0043f2f6-ff
            int32_t facingShift = nFacing << 4;           // 0043f305-13
            int32_t yParity = hexY & 1;                   // 0043f309-17
            for (;;) {
                uint8_t uPacked = pAuraCur[-1];           // 0043f321
                int32_t rotIdx = ((uPacked >> 4) - 8)
                                 + (((uPacked & 0x0f) - 8) + facingShift) * 16; // 0043f324-37
                int32_t hx = g_acFootprintRotX[rotIdx];   // 0043f33b
                int32_t hy = g_acFootprintRotY[rotIdx];   // 0043f342
                if (yParity != 0 && (hy & 1) != 0)        // 0043f349-4f
                    hx++;
                hx += hexX;                               // 0043f350-5a
                hy += hexY;
                if (hx >= 0 && hx < 32 && hy >= 0 && hy < 32) {  // 0043f35c-6c
                    pAuraXT[nAuraTiles] = hx;             // 0043f379
                    pAuraYT[nAuraTiles] = hy;             // 0043f381
                    if (nAuraTiles < 100) nAuraTiles++;   // 0043f389-8f
                    // 0043f393-af: influence insert at (hx,hy), height = the LUT
                    // dword passed raw as float (union pun, no rounding).
                    union { uint32_t u; float f; } uH;
                    uH.u = g_aFootprintHeightLookup_5753e4[*pAuraCur & 0x3fu];
                    CFortressInfluenceGrid_AddUnitInfluenceToHex(
                        (CFortressInfluenceGrid *)((uint8_t *)this_->fortress + 0x1d80),
                        this_, uH.f, hx, hy);
                }
                uint8_t uNext = pAuraCur[2];              // 0043f3b8-c0
                pAuraCur += 2;
                if (uNext == 0)
                    break;
            }
        }
        // 0x0043f3c6-0043f448: aura-hexes SHexCoordSet at +0x540 (built even for an
        // EMPTY aura footprint - the JZ at 0043f2ff jumps to the set build).
        SHexCoordSet *pAura = (SHexCoordSet *)Mem_Alloc(0x10);
        if (pAura != NULL) {
            pAura->count = nAuraTiles;                    // 0043f3dc
            pAura->capacity = nAuraTiles;                 // 0043f3df
            if (nAuraTiles != 0) {                        // 0043f3e1 JZ keeps pX/pY
                pAura->pX = (int32_t *)Mem_Alloc((size_t)nAuraTiles * 4); // 0043f3eb
                pAura->pY = (int32_t *)Mem_Alloc((size_t)nAuraTiles * 4); // 0043f3fe
                for (int32_t i = 0; i < nAuraTiles; i++) {// 0043f409-43a
                    pAura->pX[i] = pAuraXT[i];
                    pAura->pY[i] = pAuraYT[i];
                }
            }
        }
        *(SHexCoordSet **)(comp + 0x540) = pAura;         // 0043f43e / 0043f448
    } else {
        *(SHexCoordSet **)(comp + 0x540) = NULL;          // 0043f450
    }

    // 0x0043f456-0043f495: rebuild the adjacency sets. +0x544 is component.h's
    // conduits544 slot (same CPtrSet-family header; +0x548 = the group id set by
    // the power DFS, RE_NOTES 23383). digest:1372: per-pass RE-READ of +0x544 and
    // ECX = NULL for i >= count (CALL with NULL receiver - as the original).
    *(CPtrSet **)(comp + 0x544) = NULL;                   // 0043f458
    *(CPtrSet **)(comp + 0x548) = NULL;                   // 0043f45e
    CFortressComponent_RebuildAdjacentComponentSet(this_); // CALL 0043f464
    int32_t nAdj = (*(CPtrSet **)(comp + 0x544))->count;  // 0043f469-71 (no guard -
                                                          // NULL faults, as original)
    for (int32_t i = 0; i < nAdj; i++) {                  // EBP snapshot 0043f474-95
        CPtrSet *pAdj = *(CPtrSet **)(comp + 0x544);      // RE-READ 0043f478
        CFortressComponent *pNb = (i < pAdj->count)
                                    ? (CFortressComponent *)pAdj->items[i] : NULL;
        CFortressComponent_RebuildAdjacentComponentSet(pNb); // CALL 0043f48d
    }

    // 0x0043f497-0043f4cc: insert into the fort component set at fort+0x3d88
    // (CPtrSet shape; component.h keeps the slot as pad_3d88, its componentCount
    // 0x3d8c IS this set's count - see 0043f4a5). INLINE AddUnique QUIRK
    // (RE_NOTES 23375-77): items[count] written before the capacity test.
    CPtrSet *pAll = (CPtrSet *)((uint8_t *)this_->fortress + 0x3d88); // ADD EDI 0043f49f
    int32_t nAll = pAll->count;                           // 0043f4a5
    bool bPresent = false;
    for (int32_t i = 0; i < nAll; i++) {                  // scan 0043f4af-4b9
        if (pAll->items[i] == this_) { bPresent = true; break; }
    }
    if (!bPresent) {
        pAll->items[nAll] = this_;                        // 0043f4be (QUIRK)
        if (pAll->count < pAll->capacity) pAll->count++;  // 0043f4c1-4c9
    }
    // 0x0043f4cc-0043f4d2: recompute the structure-height cap (REBUILT above at
    // :6763, ECX = [this+0x3f0]).
    CFortress_UpdateMaxStructureHeight(this_->fortress);

    // 0x0043f4d7-0043f5d9: DESTROY the old CPowerGridManager (per-group items then
    // header, then groups array and the four 0x100-byte arrays, then the object -
    // order exactly 0043f502-f569) and rebuild a fresh one (new(0x1c): cap 0x40,
    // count 0, five 0x100 blocks 0043f56c-f5d2). No guard: the original calls the
    // free chain with raw stored pointers and calls BuildConnectedGroups with
    // ECX=NULL when the new() failed.
    PowerGridManager *pOldGrid = this_->fortress->powerGridMgr3d94; // 0043f4d7-4dd
    if (pOldGrid != NULL) {
        for (int32_t i = 0; i < pOldGrid->groupCount04; i++) {  // count RE-READ 0043f51b
            CPtrSet *pGrp = (CPtrSet *)pOldGrid->groups08[i];
            if (pGrp != NULL) {
                Mem_Free(pGrp->items);                    // 0043f502-50b
                Mem_Free(pGrp);                           // 0043f50e-14
            }
        }
        Mem_Free(pOldGrid->groups08);                     // 0043f527-30
        Mem_Free(pOldGrid->sumPowerGen0c);                     // 0043f530-37
        Mem_Free(pOldGrid->sumMaxBattery10);                        // 0043f53c-43
        Mem_Free(pOldGrid->sumMaxPriDemand14);                     // 0043f548-4f
        Mem_Free(pOldGrid->sumMaxSecDemand18);                        // 0043f554-5b
        Mem_Free(pOldGrid);                               // 0043f563-69
    }
    PowerGridManager *pNewGrid =
        (PowerGridManager *)Mem_Alloc(sizeof(PowerGridManager)); // PUSH 0x1c 0043f56c
    if (pNewGrid != NULL) {
        pNewGrid->groupCount04 = 0;                       // 0043f581
        pNewGrid->capacity00 = 0x40;                      // 0043f584
        pNewGrid->groups08 = (void **)Mem_Alloc(0x100);   // 0043f58a
        pNewGrid->sumPowerGen0c = (float *)Mem_Alloc(0x100);   // 0043f59a
        pNewGrid->sumMaxBattery10 = (float *)Mem_Alloc(0x100);               // 0043f5aa
        pNewGrid->sumMaxPriDemand14 = (float *)Mem_Alloc(0x100);   // 0043f5ba
        pNewGrid->sumMaxSecDemand18 = (float *)Mem_Alloc(0x100);               // 0043f5ca
    }
    this_->fortress->powerGridMgr3d94 = pNewGrid;         // 0043f5d9
    CPowerGridManager_BuildConnectedGroups(
        this_->fortress->powerGridMgr3d94,                // RE-READ [EAX+0x3d94] 0043f5f2
        (CPtrSet *)((uint8_t *)this_->fortress + 0x3d88));// LEA ECX 0043f5eb

    // 0x0043f5fd-0043f60c: render context pointer = the fortress world matrix
    // (component.h:1867 fort matrix @0x2c).
    *(uint32_t **)(comp + 0x88) = (uint32_t *)((uint8_t *)this_->fortress + 0x2c);
    // 0x0043f612-0043f671: model-table entry (def+0x48, raw like Footprint_
    // RenderGhostUnitModel at :12302) + demand load through the FASTCALL LoadModel
    // macro; +0xd8 = the (now loaded) model slot. When ppModelSlots is NULL the
    // original reads the ENTRY's first dword (0043f65b-68 keeps EDI = entry base).
    int32_t modelIdx = (int16_t)*(const uint16_t *)
                       ((const uint8_t *)this_->def + 0x48);        // MOVSX 0043f612
    SUnitModelEntry *pEntry = &g_aUnitModelTable[modelIdx]; // SHL 5 + 5ba2f0 0043f616-19
    if (pEntry->ppModelSlots != NULL &&
        pEntry->ppModelSlots[pEntry->nSubModelIndex] == NULL) {     // 0043f61f-2c
        if (pEntry->pszFilename != NULL) {                          // 0043f631
            LoadModel(pEntry->pszFilename, pEntry->nSubModelIndex, pEntry->ppModelSlots,
                      pEntry->uLoadArg10, pEntry->uLoadArg14, pEntry->uLoadArg18,
                      pEntry->uLoadArg1C);                          // CALL 0043f646
        } else {
            Stratosphere_FatalErrorBox(g_szErrUnableToLoadUnit,
                                       pEntry->nSubModelIndex);     // 0043f64d-58
        }
    }
    uint32_t uModelSlot = (pEntry->ppModelSlots != NULL)
        ? (uint32_t)(uintptr_t)pEntry->ppModelSlots[pEntry->nSubModelIndex]
        : *(const uint32_t *)pEntry;                                // 0043f65b-68
    *(uint32_t *)(comp + 0xd8) = uModelSlot;                        // 0043f671

    // 0x0043f66e-0043f69d: the two placement matrices (Euler_PivotScaleYXZ,
    // REBUILT explore_render.cpp; record float blocks 0x41 worldPos, 0x4d/0x71
    // euler, 0x59 scale, 0x65/0x7d pivot).
    Euler_PivotScaleYXZ((const float *)(pSaveRecord + 0x65),
                        (const float *)(pSaveRecord + 0x41),
                        (const float *)(pSaveRecord + 0x4d),
                        (const float *)(pSaveRecord + 0x59),
                        (float *)(comp + 0x48));                    // 0043f67a-86
    Euler_PivotScaleYXZ((const float *)(pSaveRecord + 0x7d),
                        (const float *)(pSaveRecord + 0x41),
                        (const float *)(pSaveRecord + 0x71),
                        (const float *)(pSaveRecord + 0x59),
                        (float *)(comp + 0x450));                   // matLocal 0043f694-9d

    // 0x0043f6a2-0043f6ba: clear runtime state (all named in component.h).
    this_->screenPosValid = 0;                          // +0x51c 0043f6a8
    this_->aimMatrixValid = 0;                          // +0x44c 0043f6ae
    this_->slotData = NULL;                             // +0x1d4 0043f6b4
    this_->pNetParams = NULL;                           // +0x69c 0043f6ba

    // 0x0043f6c0-0043f6d8: optional def restore handler: int8 id at def+0xeb
    // indexes the function table 0x005477c8; thiscall(this, 1), handler pops its
    // own arg (no ADD ESP at the site).
    int8_t nRestoreFn = *(const int8_t *)((const uint8_t *)this_->def + 0xeb); // 0043f6c0
    if (nRestoreFn != 0) {
        typedef void (__attribute__((thiscall)) *RestoreHandlerFn)(
            CFortressComponent *, int32_t);
        RestoreHandlerFn pfn = *(RestoreHandlerFn *)(uintptr_t)(
            0x005477c8u + (int32_t)nRestoreFn * 4);     // CALL [EDX*4+0x5477c8] 0043f6d1
        pfn(this_, 1);                                  // PUSH 1 0043f6cd
    }

    // 0x0043f6d8-0043f6e4: load the record fields over the fresh component
    // (REBUILT in savegame.cpp, binds direct), then this machine owns the sim.
    CFortressComponent_DeserializeFromSaveRecord(this_, pSaveRecord); // CALL 0043f6db
    this_->isAuthority = 1;                             // MOV 1,[ESI+0x624] 0043f6e4

    // 0x0043f6e0-0043f71b: free the temp arrays in the asm order (auraX 0043f6e0-ef,
    // auraY f6f4-6fc, unitX f701-709, unitY f70e-716) and return this (0043f71e).
    Mem_Free(pAuraXT);
    Mem_Free(pAuraYT);
    Mem_Free(pUnitXT);
    Mem_Free(pUnitYT);
    return this_;
}
RE_REPLACE_SIG(0x0043ec70, CFortressComponent_CtorFromSave, "fortress.cpp", "83ec345355");

// ---- helpers for the primary component ctor 0x0043dce0 (I113 chunk 4, M099) ----
// Cross-TU callees REBUILT elsewhere; called through their original address, the
// installed hook redirects to the rebuilt body (same idiom as the
// CFortress_RecalculateAggregateStats macro at :521):
#define CFortressComponent_AllocNetParamArray                       \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x0041f510)
    // RE_REPLACE d3dapp.cpp:6864, RET 0 (canonical name component.h:448)
#define CFortressComponent_RegisterNetworkId                        \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *), 0x0041e220)
    // RE_REPLACE d3dapp.cpp:5788, RET 0 (d3dapp.cpp:5710)
#define CUiFortressNode_InsertComponentNodeSorted                   \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *pUiNode,       \
              CFortressComponent *), 0x00483170)  // RE_REPLACE world.cpp:12010, RET 4
#define CNetEntityProxy_SendSpawnSubObject_21                       \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *pProxy, void *pComp, \
              const void *pCoords, uint16_t nSubId, void *pOwnerComp, \
              uint16_t nCompType), 0x00402690)  // net_sync.cpp:1593, RET 0x14

// Float constants THIS ctor loads. Values read through Ghidra read_memory
// 0x0053bea0 (32 bytes) THIS session: 53bea0 = 40490fdb (pi), 53bea8 = 2.51f
// (X hex column step), 53beb4 = 0.0f, 53bebc = 32.0f. The 0x00576880.. block
// is .data: image bytes ZERO (read_memory 0x00576880, 64 bytes, all 00), so
// those three hex-step floats are written at startup by the Footprint table
// builders; the names follow the reply's role reading.

// 0x0043dce0: __thiscall(void *mem = ECX, CFortress *pFortress(arg1),
// CFortress *pOwnerFortress(arg2), const int32_t *pHexCoord(arg3),
// int32_t nFacing(arg4), CComponentDef *pUnitTypeDef(arg5),
// int32_t bRequiresConstruction(arg6), const uint32_t *pInitData20(arg7)),
// RET 0x1c (fnctx header), returns mem (MOV EAX,EBP 0043ec56).
// The PRIMARY component constructor, 10 call sites (fnctx callers list).
// Structure: zero the runtime fields (same block as the savegame ctor at
// 0043ec88-edec, here 0043dcf8-dd58), SWeaponImpactParams_ClearOffset8(+0x68c),
// four CRT temp coordinate arrays, copy the optional 5-dword init block to
// +0x424 (REP MOVSD 0043ddbe), the "BUILD UNIT %s pos %d,%d on fort %s index
// %d" debug log (string 0x0054697c) under debug flag [0x00574b4c]&1, the
// owner/team byte stamp (+0x3f8 = fort+0x12c, +0x3f9 = owner+0x12d, +0x3dc..
// 3e8 = 1), the +0x438 flags (def->flags0e4 bit 0x2000000 -> 2; a foreign-
// owned sub-fort gets a 1/4 Crt_Rand() chance of bit 4 - TEST AL,3 / JNZ
// 0043deca), the unit footprint walk onto the hex grid (same record walk as
// CtorFromSave :12529 WITHOUT its collision logs - the occupied-cell clash at
// 0043dfc0 JNZ jumps straight to the record advance 0043e002), the occupied
// SHexCoordSet +0x53c, the aura footprint + influence (+0x540 set, bounds
// 0..31), the adjacency rebuild pair (per-pass +0x544 re-read 0043e232,
// NULL-past-count receiver 0043e23b->e245), the inline CPtrSet::AddUnique
// insert into fort+0x3d88 (0043e251-283), UpdateMaxStructureHeight, the
// power-grid DESTROY+rebuild then BuildConnectedGroups (chain identical to
// the savegame ctor's, verified there; only its head/tail 0043e291-e2e1 and
// 0043e385-e3a4 were re-read here), +0x54c = def (0043e3ad), the build-at-
// placement decision (0043e3b9-e451), runtime-state zeros + +0x438 |= 1, the
// reciprocal stat scalars +0x5f4..+0x600 (FCOMP [0x0053beb4] / TEST AH,0x40:
// ORDERED non-zero divides, zero/NaN store 0), the placement transform from
// the hex (one 80-bit chain per field 0043e911-e991; FILD parity*576898 +
// FILD hexX*2.51 - 576898*32.0 for +0x00; scale = constructing ? 0 :
// def->rangeScale_e0 0043e97b-8b), the def+0xd0..d8 pivot and the model-table
// demand load (g_aUnitModelTable chain, fatal box 0x0054229c), the 17-dword
// animChannel matrix row from g_TeamLightingTable (0x00549588) with the
// def+0xec row byte RE-READ from the arg5 slot every iteration
// (0043ea1a-ea41), the two Euler matrices, the +0x148 default byte, runtime-
// slot zeros (8 x {+0x1b4 slot dword, 16 dwords at +0x1d8+0x40*s}), the
// optional def+0xeb init handler from table 0x005477a8 (NOT the savegame
// restore table 0x005477c8) and the def->fireFnIndex handler from
// 0x00546a88 wrapped by +0x3d8 = 7 / slotData = this+0x398 (0043eb47-eb8e),
// CFortress_RecalculateAggregateStats, the UI node add (fort+0x18 hud18,
// TEST byte [hud18+0x20],2 -> insert else +0x144 = 0), RegisterNetworkId,
// and when isAuthority && g_NetSession_574644 the SendSpawnSubObject_21 wire
// (netProxy, this, hex, facing as WORD subId, def, 0) plus the "Local unit
// %x (fort: %d)" log (0x00546960); finally free the four temp arrays in slot
// order (E-0x18 auraX, E-0x14 auraY, E-0x8 unitX, E-0x4 unitY 0043ec22-ec4e)
// and return mem.
// Corrections vs the M099_reply prep (two): the FIRST Euler_PivotScaleYXZ call
// passes pEuler = NULL (PUSH EBX(0) 0043ea59 - the prep guessed comp+0x0c,
// which the asm never pushes there) and the prep's +0x54c/arg5 reload points
// are spelled out (stats + decision read [EBP+0x54c]; model index 0043e9a3
// and the matrix row 0043ea1a read the RAW arg5 slot).
// NOT TESTABLE (CRT game heap, model loader, Crt_Rand, handler tables, live
// net session). asm-read THIS session: fnctx.py 0x0043dce0 --no-c full dump,
// windows read: entry/zero-init, init-block + debug log, flags/rand, unit
// walk, set build, adjacency/insert/grid head, decision + reciprocals,
// scaler, stats tail + placement + model chain, matrix loop + Eulers + slot
// zeroing, handlers + UI, net block + tail frees.
void *__attribute__((thiscall)) CompCtor(
    void *mem, CFortress *pFortress, CFortress *pOwnerFortress,
    const int32_t *pHexCoord, int32_t nFacing, CComponentDef *pUnitTypeDef,
    int32_t bRequiresConstruction, const uint32_t *pInitData20)
{
    CFortressComponent *const this_ = (CFortressComponent *)mem;
    uint8_t *const comp = (uint8_t *)mem;

    // 0x0043dcf8-0043dd5e: zero the runtime fields; byte form cc/cd and
    // +0x130 = -1 exactly as the savegame ctor twin.
    *(uint32_t *)(comp + 0x88)  = 0;                      // 0043dcf8
    *(uint8_t  *)(comp + 0xcc)  = 0;                      // 0043dcfe
    *(uint8_t  *)(comp + 0xcd)  = 0;                      // 0043dd04
    *(uint32_t *)(comp + 0xd0)  = 0;                      // 0043dd0a
    *(uint32_t *)(comp + 0xd4)  = 0;                      // 0043dd10
    uint32_t *pDw = (uint32_t *)(comp + 0xdc);
    for (int32_t i = 0; i < 17; i++)
        pDw[i] = 0;                                       // REP STOSD 0043dd16
    *(uint32_t *)(comp + 0xd8)  = 0;                      // 0043dd1e
    *(uint32_t *)(comp + 0x120) = 0;                      // 0043dd24
    *(uint32_t *)(comp + 0x128) = 0;                      // 0043dd2a
    *(uint32_t *)(comp + 0x12c) = 0;                      // 0043dd30
    *(uint32_t *)(comp + 0x124) = 0;                      // 0043dd36
    *(uint32_t *)(comp + 0x130) = 0xffffffffu;            // 0043dd3c
    *(uint32_t *)(comp + 0x134) = 0;                      // 0043dd46
    *(uint32_t *)(comp + 0x138) = 0;                      // 0043dd4c
    *(uint32_t *)(comp + 0x13c) = 0;                      // 0043dd52
    *(uint32_t *)(comp + 0x140) = 0;                      // 0043dd58
    SWeaponImpactParams_ClearOffset8(comp + 0x68c);       // LEA 0043dd18 / CALL 0043dd5e

    // 0x0043dd63-0043dda8: four temp coordinate arrays (NO NULL checks; unit
    // list slots E-0x8/E-0x4 (0xa0), aura slots E-0x18/E-0x14 (0x190)); the
    // unit counter lives in EBX (0 since 0043dce9), the aura counter in E-0x1c.
    int32_t nUnitTiles = 0;
    int32_t *pUnitXT = (int32_t *)Mem_Alloc(0xa0);        // CALL 0043dd68
    int32_t *pUnitYT = (int32_t *)Mem_Alloc(0xa0);        // 0043dd79
    int32_t nAuraTiles = 0;                               // MOV [E-0x1c],0 0043dd85
    int32_t *pAuraXT = (int32_t *)Mem_Alloc(0x190);       // 0043dd8e
    int32_t *pAuraYT = (int32_t *)Mem_Alloc(0x190);       // 0043dd9f

    // 0x0043dda4-0043ddc2: the optional 5-dword init block (REP MOVSD).
    if (pInitData20 != NULL) {
        uint32_t *pDst = (uint32_t *)(comp + 0x424);
        for (int32_t i = 0; i < 5; i++)                   // ECX=5 MOVSD 0043ddb3-be
            pDst[i] = pInitData20[i];
    } else {
        *(uint32_t *)(comp + 0x424) = 0;                  // 0043ddc2
    }
    *(uint32_t *)(comp + 0x410) = 0;                      // 0043ddce
    if ((g_bDebugLogFlags_574b4c & 1) != 0) {             // ddd4-ddda TEST CL,1
        NullSub_DebugLogStub(kStr_54697c,
                             pUnitTypeDef->pszName0,      // MOV EDX,[ECX] def+0x00 ddfd
                             pHexCoord[0], pHexCoord[1],  // ddfd-ddff
                             pFortress->name2ed,          // LEA +0x2ed dde7
                             pFortress->fortIndex24);     // dde4 (6 args, ADD ESP,0x18)
    }
    *(uint32_t *)(comp + 0x144) = 0;                      // de10 (EAX 0 on both paths)
    this_->fortress = pFortress;                          // de16
    this_->ownerFortress = pOwnerFortress;                // de1c-de20 (arg2 re-read)
    *(uint8_t *)(comp + 0x3f9) = (uint8_t)pOwnerFortress->ownerId; // de26-de2c
    *(uint32_t *)(comp + 0x3fc) = 0;                      // de32
    *(uint8_t *)(comp + 0x3f8) = (uint8_t)pFortress->b12c;// de38-de46
    *(uint32_t *)(comp + 0x400) = 0;                      // de4c
    // 140l-5: CompCtor leaves +0x3ec uninitialized in 1998, which CFortressComponent_Dtor
    // reads as splash damage when destroyed by CScriptVM case 0xcc without setting unk3ec.
    if (!Config_Strict1998()) {
        this_->unk3ec = 0;
    }
    *(uint32_t *)(comp + 0x404) = 0;                      // de52
    *(uint32_t *)(comp + 0x408) = 0;                      // de5c
    *(uint32_t *)(comp + 0x40c) = 0;                      // de62
    *(uint32_t *)(comp + 0x3dc) = 1;                      // de68 (EDI = 1 from dddd)
    *(uint32_t *)(comp + 0x3e0) = 1;                      // de6e
    *(uint32_t *)(comp + 0x3e4) = 1;                      // de74
    *(uint32_t *)(comp + 0x3e8) = 1;                      // de7a
    *(uint32_t *)(comp + 0x444) = 0;                      // de80
    *(uint32_t *)(comp + 0x448) = 0;                      // de86

    // 0x0043de8c-0043dedc: +0x438 def-mode flag, then the random-owner bit.
    *(uint32_t *)(comp + 0x438) =
        ((pUnitTypeDef->flags0e4 & 0x02000000u) != 0) ? 2u : 0u; // de8c-dea6
    if (this_->fortress != this_->ownerFortress &&       // deac-deba
        (this_->fortress->flags10 & 0x00800000u) == 0 && // debc TEST [EAX+0x10],0x800000
        (Crt_Rand() & 3) == 0) {                         // dec5-decc CALL 0x005283a0
        *(uint32_t *)(comp + 0x438) |= 4u;               // dece-ded6 OR AL,4
    }

    // 0x0043dee2-0043def1: per-component hex-action state.
    *(uint32_t *)(comp + 0x520) = 0;                     // dee2
    *(uint16_t *)(comp + 0x524) = 1;                     // dee8 MOV word
    *(uint32_t *)(comp + 0x528) = 0;                     // def1

    // 0x0043def7-0043e016: unit footprint walk (record format = the twin at
    // :12529; NO collision logs here). Write-before-cap QUIRK kept (temp
    // stores 0043df7b/df7e/dfc9/dfd0 before CMP 0x28 at df87/dfc6).
    const uint8_t *pFootCur = g_FootprintHexData
        + g_FootprintOffsetTable[pUnitTypeDef->footprintIdx34] * 2; // def0-def7
    if (*pFootCur != 0) {                                 // df0e-11 JZ 0043e01c
        int32_t facingShift = nFacing << 4;               // df1f
        for (;;) {
            uint8_t uPacked = pFootCur[-1];               // df32
            int32_t rotIdx = ((uPacked >> 4) - 8)
                             + (((uPacked & 0x0f) - 8) + facingShift) * 16; // df35-4b
            int32_t hx = g_acFootprintRotX[rotIdx];       // df50 MOVSX +0x575b67
            int32_t hy = g_acFootprintRotY[rotIdx];       // df57 MOVSX +0x575567
            if ((pHexCoord[1] & 1) != 0 && (hy & 1) != 0) // df4d/df5e-63
                hx++;                                     // df65
            hx += pHexCoord[0];                           // df66
            hy += pHexCoord[1];                           // df68
            if ((*pFootCur & 0x40u) != 0) {
                // 0043df6e-dfa8: blocked entry: the temp-list X carries the
                // 0x40 bit (OR back through the slot at df81-8a - value-
                // equivalent to one store) and hexFlags gets "hex exists";
                // the grid index uses the PLAIN hx. NO occupancy write.
                pUnitXT[nUnitTiles] = hx | 0x40;
                pUnitYT[nUnitTiles] = hy;
                if (nUnitTiles < 0x28) nUnitTiles++;
                this_->fortress->hexFlags[hx][hy] |= 0x800000u;  // df9b-dfa2
            } else {
                int32_t *pCell = &this_->fortress->hexGrid[hx][hy]; // dfaf-dfb7
                if (*pCell == 0) {                        // dfbe JNZ e002 (silent)
                    pUnitXT[nUnitTiles] = hx;             // dfc9
                    pUnitYT[nUnitTiles] = hy;             // dfd0
                    if (nUnitTiles < 0x28) nUnitTiles++;  // dfc6-dfd5
                    *pCell = (int32_t)(uintptr_t)this_;   // dfe0
                    *(uint32_t *)&this_->fortress->hexHeights6784[hx][hy] =
                        g_aFootprintHeightLookup_5753e4[*pFootCur & 0x3fu]; // dfe7-ff9
                }
            }
            uint8_t uNext = pFootCur[2];                  // e006-e00e
            pFootCur += 2;
            if (uNext == 0)
                break;                                    // e016 JNZ loops
        }
    }

    // 0x0043e01c-0043e091: occupied-hexes SHexCoordSet at +0x53c (twin :12582;
    // pX/pY keep the new(0x10) garbage when the list is empty - 0043e033 JZ).
    SHexCoordSet *pOcc = (SHexCoordSet *)Mem_Alloc(0x10); // e01c-e023
    if (pOcc != NULL) {
        pOcc->count = nUnitTiles;                         // e02e
        pOcc->capacity = nUnitTiles;                      // e031
        if (nUnitTiles != 0) {
            pOcc->pX = (int32_t *)Mem_Alloc((size_t)nUnitTiles * 4); // e03d
            pOcc->pY = (int32_t *)Mem_Alloc((size_t)nUnitTiles * 4); // e04d
            for (int32_t i = 0; i < nUnitTiles; i++) {
                pOcc->pX[i] = pUnitXT[i];
                pOcc->pY[i] = pUnitYT[i];
            }
        }
    }
    *(SHexCoordSet **)(comp + 0x53c) = pOcc;

    // 0x0043e09c-0043e204: aura footprint -> influence, +0x540 set. Identical
    // structure to the twin at :12598 (bounds 0..31, height LUT dword passed
    // raw as float, write-before-cap 100); the set is built even for an EMPTY
    // aura footprint; def+0x229 aura type read raw.
    int8_t nAuraType = *(const int8_t *)((const uint8_t *)pUnitTypeDef + 0x229);
    if (nAuraType != 0) {
        int16_t nAuraFootIdx = *(const int16_t *)(g_aAuraFootprintIdx_549218
                                                  + (int32_t)nAuraType * 4);
        const uint8_t *pAuraCur = g_FootprintHexData
            + g_FootprintOffsetTable[nAuraFootIdx] * 2;
        if (*pAuraCur != 0) {
            int32_t facingShift = nFacing << 4;
            for (;;) {
                uint8_t uPacked = pAuraCur[-1];
                int32_t rotIdx = ((uPacked >> 4) - 8)
                                 + (((uPacked & 0x0f) - 8) + facingShift) * 16;
                int32_t hx = g_acFootprintRotX[rotIdx];
                int32_t hy = g_acFootprintRotY[rotIdx];
                if ((pHexCoord[1] & 1) != 0 && (hy & 1) != 0)
                    hx++;
                hx += pHexCoord[0];
                hy += pHexCoord[1];
                if (hx >= 0 && hx < 32 && hy >= 0 && hy < 32) {
                    pAuraXT[nAuraTiles] = hx;
                    pAuraYT[nAuraTiles] = hy;
                    if (nAuraTiles < 100) nAuraTiles++;
                    union { uint32_t u; float f; } uH;
                    uH.u = g_aFootprintHeightLookup_5753e4[*pAuraCur & 0x3fu];
                    CFortressInfluenceGrid_AddUnitInfluenceToHex(
                        (CFortressInfluenceGrid *)((uint8_t *)this_->fortress + 0x1d80),
                        this_, uH.f, hx, hy);
                }
                uint8_t uNext = pAuraCur[2];
                pAuraCur += 2;
                if (uNext == 0)
                    break;
            }
        }
        SHexCoordSet *pAura = (SHexCoordSet *)Mem_Alloc(0x10);
        if (pAura != NULL) {
            pAura->count = nAuraTiles;
            pAura->capacity = nAuraTiles;
            if (nAuraTiles != 0) {
                pAura->pX = (int32_t *)Mem_Alloc((size_t)nAuraTiles * 4);
                pAura->pY = (int32_t *)Mem_Alloc((size_t)nAuraTiles * 4);
                for (int32_t i = 0; i < nAuraTiles; i++) {
                    pAura->pX[i] = pAuraXT[i];
                    pAura->pY[i] = pAuraYT[i];
                }
            }
        }
        *(SHexCoordSet **)(comp + 0x540) = pAura;         // e1ee / e204
    } else {
        *(SHexCoordSet **)(comp + 0x540) = NULL;          // e204
    }

    // 0x0043e20e-0043e24f: rebuild the adjacency sets (twin :12660; count
    // snapshot EBX e22b, per-pass +0x544 RE-READ e232, NULL-past-count
    // receiver XOR ECX,ECX e245 else items[i] e240, CALL e247).
    *(CPtrSet **)(comp + 0x544) = NULL;                   // e212
    *(CPtrSet **)(comp + 0x548) = NULL;                   // e218
    CFortressComponent_RebuildAdjacentComponentSet(this_); // CALL e21e
    int32_t nAdj = (*(CPtrSet **)(comp + 0x544))->count;  // e223-e22b (no guard)
    for (int32_t i = 0; i < nAdj; i++) {
        CPtrSet *pAdj = *(CPtrSet **)(comp + 0x544);      // RE-READ e232
        CFortressComponent *pNb = (i < pAdj->count)
                                    ? (CFortressComponent *)pAdj->items[i] : NULL;
        CFortressComponent_RebuildAdjacentComponentSet(pNb); // CALL e247
    }

    // 0x0043e251-0043e283: insert into the fort component set at fort+0x3d88
    // (inline CPtrSet::AddUnique QUIRK: items[count] written at e278 BEFORE
    // the capacity test e27e-83; twin :12676).
    CPtrSet *pAll = (CPtrSet *)((uint8_t *)this_->fortress + 0x3d88); // e251-e259
    int32_t nAll = pAll->count;                           // e25f
    bool bPresent = false;
    for (int32_t i = 0; i < nAll; i++) {                  // scan e266-e273
        if (pAll->items[i] == this_) { bPresent = true; break; } // e269-26b
    }
    if (!bPresent) {
        pAll->items[nAll] = this_;                        // e278 (QUIRK)
        if (pAll->count < pAll->capacity) pAll->count++;  // e27e-e283
    }
    CFortress_UpdateMaxStructureHeight(this_->fortress);  // CALL e28c

    // 0x0043e291-0043e3a4: destroy+rebuild the power grid, then
    // BuildConnectedGroups. Chain identical to the twin at :12694 (per-group
    // items/header free e2b4-cc, groups array e2d1, +0x0C e2e0, then the
    // 0x10/0x14/0x18 arrays and the object; new(0x1c) cap 0x40 count 0 five
    // 0x100 blocks; store e385, RE-READ for the group DFS e391-97, RET 4 arg
    // LEA +0x3d88 e39d, CALL e3a4).
    PowerGridManager *pOldGrid = this_->fortress->powerGridMgr3d94; // e291-e297
    if (pOldGrid != NULL) {                               // e29d JZ e318
        for (int32_t i = 0; i < pOldGrid->groupCount04; i++) { // count RE-READ e2c9
            CPtrSet *pGrp = (CPtrSet *)pOldGrid->groups08[i]; // e2aa-e2ad
            if (pGrp != NULL) {                           // e2b2
                Mem_Free(pGrp->items);                    // e2b4-e2bc
                Mem_Free(pGrp);                           // e2c0-e2c6
            }
        }
        Mem_Free(pOldGrid->groups08);                     // e2d1-e2d5
        Mem_Free(pOldGrid->sumPowerGen0c);                     // e2e0
        Mem_Free(pOldGrid->sumMaxBattery10);
        Mem_Free(pOldGrid->sumMaxPriDemand14);
        Mem_Free(pOldGrid->sumMaxSecDemand18);
        Mem_Free(pOldGrid);
    }
    PowerGridManager *pNewGrid =
        (PowerGridManager *)Mem_Alloc(sizeof(PowerGridManager)); // PUSH 0x1c
    if (pNewGrid != NULL) {
        pNewGrid->groupCount04 = 0;
        pNewGrid->capacity00 = 0x40;
        pNewGrid->groups08 = (void **)Mem_Alloc(0x100);
        pNewGrid->sumPowerGen0c = (float *)Mem_Alloc(0x100);
        pNewGrid->sumMaxBattery10 = (float *)Mem_Alloc(0x100);
        pNewGrid->sumMaxPriDemand14 = (float *)Mem_Alloc(0x100);
        pNewGrid->sumMaxSecDemand18 = (float *)Mem_Alloc(0x100);
    }
    this_->fortress->powerGridMgr3d94 = pNewGrid;         // e385-e38b
    CPowerGridManager_BuildConnectedGroups(
        this_->fortress->powerGridMgr3d94,                // RE-READ e391-e397
        (CPtrSet *)((uint8_t *)this_->fortress + 0x3d88));// LEA e39d, CALL e3a4

    // 0x0043e3ad-e3b3: the component now owns its def (raw arg5 slot read).
    this_->def = pUnitTypeDef;
    // 0043e3b9-e3e4: build-at-placement decision. CMP arg6,0 JZ built; FLD
    // def->fBuildDelay44, FCOMP [0x0053beb4], TEST AH,0x40 (C3 = EQ-or-NaN)
    // JNZ built -> "constructing" requires ORDERED and non-zero (NaN builds,
    // the x87 flag rule); then the mp byte and the game-mode/flag pair
    // (0043e3cb-e3eb).
    bool bUnderConstruction = false;
    if (bRequiresConstruction != 0) {
        const float fDelay = pUnitTypeDef->fBuildDelay44;
        if (fDelay != 0.0f && fDelay == fDelay) {         // ordered non-zero
            if (g_bMultiplayerMode_5b8868 == 0) {         // e3cb-e3d2
                bUnderConstruction = true;
            } else {
                const uint8_t *pGameMode = g_pGameModeState_5b78d0; // e3d4-e3d9
                if ((pGameMode == NULL || pGameMode[0x16] != 0) &&  // e3dd-e3e2
                    g_bSkipTerrainRender_5b7888 == 0)     // e3e4-e3eb
                    bUnderConstruction = true;
            }
        }
    }
    if (bUnderConstruction) {                             // e3ed-e418
        *(uint32_t *)(comp + 0x150) = 1;
        *(uint32_t *)(comp + 0x154) = 0;
        *(uint32_t *)(comp + 0x158) = 0;
        *(uint32_t *)(comp + 0x550) =                     // raw dword COPY
            *(const uint32_t *)((const uint8_t *)this_->def + 0x28); // MOV ECX e409
        *(float *)(comp + 0x558) = 0.0f;                  // e412 (EDI 0 bits)
    } else {                                              // e41a-e451
        *(uint32_t *)(comp + 0x154) = 1;
        *(uint32_t *)(comp + 0x150) = 0;
        *(uint32_t *)(comp + 0x158) = 0;
        *(uint32_t *)(comp + 0x550) =                     // raw dword COPY
            *(const uint32_t *)((const uint8_t *)this_->def + 0x28); // e436
        *(float *)(comp + 0x558) =                        // FLD fc, FMUL f0,
            this_->def->energyFactorFC * this_->def->energyFactorF0; // FSTP e445-e451
    }

    // 0x0043e457-e499: runtime state; +0x5c0 = 5, +0x438 |= 1 (OR AL,1).
    *(uint32_t *)(comp + 0x594) = 0;
    *(uint32_t *)(comp + 0x5c0) = 5;
    *(uint32_t *)(comp + 0x568) = 0;
    *(uint32_t *)(comp + 0x560) = 0;
    *(uint32_t *)(comp + 0x590) = 0;
    *(uint32_t *)(comp + 0x5ac) = 0;
    *(uint32_t *)(comp + 0x5dc) = 0;
    *(uint32_t *)(comp + 0x438) |= 1u;                    // e485-e493
    *(uint32_t *)(comp + 0x15c) = 0;                      // e499

    // 0x0043e49f-e541: reciprocal stat scalars. 1.0f/maxHealth28 is
    // UNCONDITIONAL (FDIV e4a5, division by zero -> inf kept); the gated
    // +0x118/+0x110/+0xf0 reciprocals use the FCOMP-eq-or-NaN rule: zero or
    // NaN stores 0 (else-branch MOV ...,EDI). def is read from [EBP+0x54c].
    *(float *)(comp + 0x5f4) = g_fOne_53beb8 / this_->def->maxHealth28; // e48b-e4a8
    const float f118 = *(const float *)((const uint8_t *)this_->def + 0x118);
    *(float *)(comp + 0x5fc) = (f118 != 0.0f && f118 == f118)
        ? g_fOne_53beb8 / f118 : 0.0f;                    // e4ae-e4db
    const float f110 = this_->def->cap110;
    *(float *)(comp + 0x600) = (f110 != 0.0f && f110 == f110)
        ? g_fOne_53beb8 / f110 : 0.0f;                    // e4e1-e50e
    const float fF0 = this_->def->energyFactorF0;
    *(float *)(comp + 0x5f8) = (fF0 != 0.0f && fF0 == fF0)
        ? g_fOne_53beb8 / fF0 : 0.0f;                     // e514-e541

    // 0x0043e547-e5a2: facing/hex stamp + def array index. The magic
    // 0x3531dec1 multiply + SHR 7 (e577-e57c) is exact / 0x268 over the def
    // array range (CComponentDef stride 616).
    *(float *)(comp + 0x5c4) = g_afOrientationYaw_589b20[nFacing]; // e557-e563
    *(int32_t  *)(comp + 0x5c8) = nFacing;                // e569
    *(int32_t  *)(comp + 0x5cc) = pHexCoord[0];           // e56f-e571
    *(int32_t  *)(comp + 0x5d0) = pHexCoord[1];           // e57e-e584
    *(uint32_t *)(comp + 0x5d4) =
        ((uint32_t)(uintptr_t)pUnitTypeDef - 0x00576988u) / 0x268u; // e54f-e58a
    *(uint32_t *)(comp + 0x538) = 0;                      // e590
    *(uint32_t *)(comp + 0x534) = 0;                      // e596
    *(uint32_t *)(comp + 0x530) = 0;                      // e59c
    *(uint32_t *)(comp + 0x52c) = 0;                      // e5a2

    // 0x0043e55e-0043e5dd: CDamageStatScaler, 0x198 bytes (the 19 stats below
    // saturate it exactly - V101 23385); the x87 chain FLD 1.0f / FLD
    // maxHealth28 / FMUL 0.5f / FXCH / FDIV (e5bc-e5d1) = 1.0f/
    // (maxHealth28*0.5f) done 80-bit, FSTP +0x194; NULL -> +0x620 = 0
    // (e5db-e5dd). def re-read from [EBP+0x54c] at e5b4.
    void *pScalerT = Mem_Alloc(0x198);                    // CALL e5a8
    if (pScalerT != NULL) {
        *(uint32_t *)pScalerT = 0;                        // statCount = 0 e5cd
        *(float *)((uint8_t *)pScalerT + 0x194) =
            (float)((long double)g_fOne_53beb8
                    / ((long double)this_->def->maxHealth28
                       * (long double)g_fHalf_53beac));   // FSTP +0x194 e5d1
    }
    *(void **)(comp + 0x620) = pScalerT;                  // e5dd

    // 0x0043e5dd-0043e8e7: the 19 RegisterScalableStat calls (def pairs ->
    // comp stat floats +0x554..+0x5bc and inverse-span slots +0x604..+0x61c;
    // the asm RELOADS [EBP+0x620] and [EBP+0x54c] before EVERY call, twin
    // rule :12488; def stat fields are not named in CComponentDef -> raw
    // dword reads. Same 19 pairs as the twin at :12498-12516.)
    // (pInvStat NULL = PUSH EBX(0) at the sites: pass NULL, NOT comp+0.)
#define STAT_PAIR_CTOR(oDefA, oDefB, oCompA, pInv)                                        \
    CDamageStatScaler_RegisterScalableStat(*(void **)(comp + 0x620),                      \
        *(const float *)((const uint8_t *)this_->def + (oDefA)),                          \
        *(const float *)((const uint8_t *)this_->def + (oDefB)),                          \
        (float *)(comp + (oCompA)), pInv)
    STAT_PAIR_CTOR(0xf0, 0xf4, 0x554, (float *)(comp + 0x604));
    STAT_PAIR_CTOR(0x100, 0x104, 0x55c, (float *)(comp + 0x60c));
    STAT_PAIR_CTOR(0x108, 0x10c, 0x564, (float *)(comp + 0x608));
    STAT_PAIR_CTOR(0x110, 0x114, 0x56c, NULL);
    STAT_PAIR_CTOR(0x118, 0x11c, 0x570, NULL);
    STAT_PAIR_CTOR(0x120, 0x124, 0x574, NULL);
    STAT_PAIR_CTOR(0x128, 0x12c, 0x578, NULL);
    STAT_PAIR_CTOR(0x1ac, 0x1b0, 0x58c, (float *)(comp + 0x610));
    STAT_PAIR_CTOR(0x1b4, 0x1b8, 0x598, (float *)(comp + 0x614));
    STAT_PAIR_CTOR(0x1c0, 0x1c4, 0x59c, NULL);
    STAT_PAIR_CTOR(0x1c8, 0x1cc, 0x5a0, (float *)(comp + 0x618));
    STAT_PAIR_CTOR(0x1d0, 0x1d4, 0x5a4, (float *)(comp + 0x61c));
    STAT_PAIR_CTOR(0x1d8, 0x1dc, 0x5a8, NULL);
    STAT_PAIR_CTOR(0x1e0, 0x1e4, 0x5b0, NULL);
    STAT_PAIR_CTOR(0x1e8, 0x1ec, 0x5b4, NULL);
    STAT_PAIR_CTOR(0x1f4, 0x1f8, 0x5b8, NULL);
    STAT_PAIR_CTOR(0x204, 0x208, 0x5bc, NULL);
    STAT_PAIR_CTOR(0x130, 0x134, 0x57c, NULL);
    STAT_PAIR_CTOR(0x138, 0x13c, 0x584, NULL);
#undef STAT_PAIR_CTOR

    // 0x0043e8ec-0043e9b0: render context = the fortress world matrix; the
    // placement transform: each of +0x00/08/10 is ONE 80-bit chain (C float
    // expressions on x87 keep exactly the FILD/FMUL/FADDP/FSUBP chains, one
    // FSTP rounding to float; the zero dwords e933/e953/e971 follow each).
    // Scale: TEST [+0x150] / FLD zero vs def->rangeScale_e0 (e90b, e97b-e98b),
    // three FST/FST (e98b-e991); pivot +0x24..2c = raw dword copies of
    // def+0xd0/d4/d8 (e994-e9b0, inside CComponentDef pad_0c0).
    *(uint32_t **)(comp + 0x88) = (uint32_t *)((uint8_t *)this_->fortress + 0x2c); // e8ec-e8f5
    int32_t yParity = pHexCoord[1] & 1;                   // e8fb-e901
    uint32_t nConstructing = *(const uint32_t *)(comp + 0x150); // e90b
    *(uint32_t *)(comp + 0x04) = 0;                       // e933
    *(float *)(comp + 0x00) =
        (float)yParity * g_fCompHexHalfStepX_576898
        + (float)pHexCoord[0] * g_fHexStepX_53bea8
        - g_fCompHexHalfStepX_576898 * g_fGrid32_53bebc;  // FADDP/FSUBP e911-e93b
    *(uint32_t *)(comp + 0x0c) = 0;                       // e953
    *(float *)(comp + 0x08) =
        g_fCompHexHalfStepZ_576888 * g_fGrid32_53bebc
        - (float)pHexCoord[1] * g_fCompHexStepZ_5768b4;   // e93e-e95b
    *(uint32_t *)(comp + 0x14) = 0;                       // e971
    *(float *)(comp + 0x10) =
        g_fPi_53bea0 + this_->def->angleOffset
        + g_afOrientationYaw_589b20[nFacing];             // e95e-e978
    float fScale = (nConstructing != 0)
        ? g_fZero_53beb4 : this_->def->rangeScale_e0;     // e97b-e98b
    *(float *)(comp + 0x20) = fScale;                     // FST e98b
    *(float *)(comp + 0x1c) = fScale;                     // FST e98e
    *(float *)(comp + 0x18) = fScale;                     // FSTP e991
    *(uint32_t *)(comp + 0x24) =
        *(const uint32_t *)((const uint8_t *)this_->def + 0xd0); // e994-e99a
    *(uint32_t *)(comp + 0x28) =
        *(const uint32_t *)((const uint8_t *)this_->def + 0xd4); // e99d-e9a7
    *(uint32_t *)(comp + 0x2c) =
        *(const uint32_t *)((const uint8_t *)this_->def + 0xd8); // e9aa-e9b0

    // 0x0043e9a3-0043ea0e: model-table demand load. The def base is the RAW
    // arg5 slot (e9a3 MOV ECX,[E+0x14]), NOT the +0x54c reload; fatal box
    // string g_szErrUnableToLoadUnit = 0x0054229c (fnctx string list).
    int32_t nModelIdx = (int16_t)*(const uint16_t *)
                        ((const uint8_t *)pUnitTypeDef + 0x48); // MOVSX e9b3
    SUnitModelEntry *pEntry = &g_aUnitModelTable[nModelIdx]; // SHL 5 + 5ba2f0 e9b7-ba
    if (pEntry->ppModelSlots != NULL &&
        pEntry->ppModelSlots[pEntry->nSubModelIndex] == NULL) {     // e9c0-e9ce
        if (pEntry->pszFilename != NULL) {                          // e9d0-d5
            LoadModel(pEntry->pszFilename, pEntry->nSubModelIndex,
                      pEntry->ppModelSlots, pEntry->uLoadArg10, pEntry->uLoadArg14,
                      pEntry->uLoadArg18, pEntry->uLoadArg1C);      // e9d7-e9e8
        } else {
            Stratosphere_FatalErrorBox(g_szErrUnableToLoadUnit,
                                       pEntry->nSubModelIndex);     // e9ef-e9f5
        }
    }
    uint32_t uModelSlot = (pEntry->ppModelSlots != NULL)
        ? (uint32_t)(uintptr_t)pEntry->ppModelSlots[pEntry->nSubModelIndex]
        : *(const uint32_t *)pEntry;                                // e9fd-ea0a
    *(uint32_t *)(comp + 0xd8) = uModelSlot;                        // ea0c-ea0e

    // 0x0043ea14-ea41: the 17 animChannel dwords from g_TeamLightingTable
    // (0x00549588, world.cpp:4333 name); the row byte def+0xec is RE-READ
    // from the arg5 slot EVERY iteration (ea1a-ea23) and the source index is
    // row*17 + i (SHL 4/ADD row/add i, ea2c-ea34).
    uint32_t *pDstMat = (uint32_t *)(comp + 0xdc);
    for (int32_t i = 0; i < 17; i++) {
        int32_t nMatRow = *(const int8_t *)((const uint8_t *)pUnitTypeDef + 0xec);
        pDstMat[i] = *(const uint32_t *)((const uint8_t *)(uintptr_t)0x00549588u
                                         + ((uintptr_t)nMatRow * 17 + (uintptr_t)i) * 4);
    }

    // 0x0043ea43-ea98: the two Euler matrices. The FIRST call's euler is
    // PUSH EBX at 0043ea59 with EBX = LEA [EBP+0xc] = comp+0x0c since 0043e936
    // (EBX is only zeroed AFTER the call, 0043ea6e; PT2: it was passed as NULL
    // and Euler_PivotScaleYXZ faulted reading ang[0]); the second gets the euler block
    // +0x30..+0x38 = (0, pi + yaw[facing], 0) (FSTP +0x34 ea7a-ea95 happens
    // after the pushes but before the call) and the pivot +0x3c..+0x44 = 0.
    *(uint32_t *)(comp + 0x43c) = 0;                      // ea48
    *(uint32_t *)(comp + 0x440) = 0;                      // ea52
    Euler_PivotScaleYXZ((const float *)(comp + 0x24),
                        (const float *)(comp + 0x00),
                        (const float *)(comp + 0x0c),     // PUSH EBX 0043ea59 (EBX = comp+0xc)
                        (const float *)(comp + 0x18),
                        (float *)(comp + 0x48));          // fastcall ECX/EDX ea5c-ea5f
    *(uint32_t *)(comp + 0x3c) = 0;                       // ea70
    *(uint32_t *)(comp + 0x40) = 0;                       // ea72
    *(uint32_t *)(comp + 0x44) = 0;                       // ea75
    *(uint32_t *)(comp + 0x30) = 0;                       // ea78
    *(float *)(comp + 0x34) = g_fPi_53bea0 + g_afOrientationYaw_589b20[nFacing]; // ea7a-ea95
    *(uint32_t *)(comp + 0x38) = 0;                       // ea8d
    Euler_PivotScaleYXZ((const float *)(comp + 0x3c),
                        (const float *)(comp + 0x00),
                        (const float *)(comp + 0x30),
                        (const float *)(comp + 0x18),
                        (float *)(comp + 0x450));         // ea90-ea98

    // 0x0043ea9d-eb0d: default ownership byte, then the runtime-slot zeros:
    // 8 dwords at +0x160 (REP STOSD), +0x180/188/18c/190/1ac individually,
    // 8 x {+0x1b4 slot dword, 16 dwords in the slotBlock at +0x1d8+0x40*s}
    // (the loop counter reuses the arg7 stack slot eae1-eb05), slotData = 0.
    this_->pad_148[0] = g_uColor8_576961;                 // ea9d-eaa8
    for (int32_t i = 0; i < 8 * 4; i++)
        comp[0x160 + i] = 0;                              // REP STOSD eaab
    *(uint32_t *)(comp + 0x180) = 0;                      // eabd
    *(uint32_t *)(comp + 0x188) = 0;                      // eac3
    *(uint32_t *)(comp + 0x18c) = 0;                      // eac9
    *(uint32_t *)(comp + 0x190) = 0;                      // eacf
    *(uint32_t *)(comp + 0x1ac) = 0;                      // ead5
    for (int32_t s = 0; s < 8; s++) {                     // eae9-eb05
        *(uint32_t *)(comp + 0x1b4 + (uintptr_t)s * 4) = 0;
        for (int32_t j = 0; j < 0x40; j++)
            this_->slotBlock[s][j] = 0;                   // REP STOSD eaf4
    }
    this_->slotData = NULL;                               // +0x1d4 eb0d

    // 0x0043eb07-eb24: def+0x38 -> +0x5d8 (raw, def read from +0x54c at
    // eb07), +0x69c = 0, then the net-param array (REBUILT in d3dapp.cpp).
    *(uint32_t *)(comp + 0x5d8) =
        *(const uint32_t *)((const uint8_t *)this_->def + 0x38); // eb13-eb18
    *(uint32_t *)(comp + 0x69c) = 0;                      // eb1e
    CFortressComponent_AllocNetParamArray(this_);         // ECX=EBP CALL eb24

    // 0x0043eb29-eb40: optional def init handler: int8 id at def+0xeb
    // indexes the table 0x005477a8 (NOT the savegame restore table
    // 0x005477c8); thiscall(this, 1), the handler pops its own arg (no ADD
    // ESP at the site, eb3c-eb47).
    int8_t nInitFn = *(const int8_t *)((const uint8_t *)this_->def + 0xeb); // eb29
    if (nInitFn != 0) {
        typedef void (__attribute__((thiscall)) *InitHandlerFn)(
            CFortressComponent *, int32_t);
        InitHandlerFn pfn = *(InitHandlerFn *)(uintptr_t)(
            0x005477a8u + (int32_t)nInitFn * 4);          // CALL [EDX*4+0x5477a8] eb40
        pfn(this_, 1);                                    // PUSH 1 eb3c
    }

    // 0x0043eb47-eb8e: the def->fireFnIndex handler (table
    // g_ComponentFireFnTable_546a88, the same entry the Space hotkey
    // 0x004e587a uses): the component slots curSlot(+0x3d8) = 7 and
    // slotData = this+0x398 are set AROUND the call and curSlot cleared
    // after (c785d8030000 07000000 at eb5d, MOV 0 at eb8e).
    int8_t nFireFn = this_->def->fireFnIndex;             // eb47-eb53
    if (nFireFn != 0) {
        this_->curSlot = 7;                               // eb5d
        this_->slotData = (BehaviorWord *)((uint8_t *)this_ + 0x398); // eb57/eb67
        typedef void (__attribute__((thiscall)) *FireHandlerFn)(
            CFortressComponent *, int32_t, void *, int32_t);
        FireHandlerFn pfn = (FireHandlerFn)
            g_ComponentFireFnTable_546a88[(int32_t)nFireFn]; // CALL [EDX*4+0x546a88] eb87
        pfn(this_, this_->def->fireFnArg, &this_->def->fireData214[0], 1); // eb73-eb85
        this_->curSlot = 0;                               // eb8e
    }

    // 0x0043eb94-ebba: aggregate stats (REBUILT, macro :521), then the UI
    // node add: ECX = fort+0x18 hud18; TEST byte [hud18+0x20],2 (ebac)
    // selects the sorted component insert (PUSH EBP ebb2), else +0x144 = 0.
    CFortress_RecalculateAggregateStats(this_->fortress); // CALL eb9a
    void *pUiNode = this_->fortress->hud18;               // eb9f-eba5
    if (pUiNode != NULL &&
        (*(const uint8_t *)((const uint8_t *)pUiNode + 0x20) & 2u) != 0) { // ebac
        CUiFortressNode_InsertComponentNodeSorted(pUiNode, this_); // CALL ebb3
    } else {
        *(uint32_t *)(comp + 0x144) = 0;                  // ebba
    }

    // 0x0043ebc0-ec1f: network registration (arg mapping per net_sync.cpp
    // 1593: pComp = this, coords = arg3 slot, subId = facing as WORD,
    // pOwnerComp = the DEF pointer (packet WORD reads def+0x48), compType 0;
    // result ignored, no test after ebf4). The log's first argument is the
    // FIRST dword of the net session object ([[0x00574644]]), then the
    // component net id (+0x628, inside component.h pad_628) and the fortress
    // counter at +0x4708 (pad_4708).
    CFortressComponent_RegisterNetworkId(this_);          // CALL ebc2
    if (this_->isAuthority != 0 && g_NetSession_574644 != NULL) { // ebc7-ecd5
        CNetEntityProxy_SendSpawnSubObject_21(this_->fortress->netProxy, this_,
                                              pHexCoord, (uint16_t)nFacing,
                                              pUnitTypeDef, 0); // CALL ebf4
        NullSub_DebugLogStub(
            *(const char *const *)g_NetSession_574644,    // ec0b/ec12 MOV EAX,[574644]; MOV ECX,[EAX]
            kStr_546960,          // "Local unit %x (fort: %d)"
            *(const uint32_t *)(comp + 0x628),
            *(const uint32_t *)((const uint8_t *)this_->fortress + 0x4708)); // ec10-ec1a
    }

    // 0x0043ec22-ec56: free the temp arrays in the asm slot order (E-0x18
    // auraX ec22, E-0x14 auraY ec2c, E-0x8 unitX ec39, E-0x4 unitY ec46),
    // return mem (MOV EAX,EBP ec56) and RET 0x1c (fnctx header).
    Mem_Free(pAuraXT);
    Mem_Free(pAuraYT);
    Mem_Free(pUnitXT);
    Mem_Free(pUnitYT);
    return this_;
}
RE_REPLACE_SIG(0x0043dce0, CompCtor, "fortress.cpp", "83ec205355");
