// Differential self-tests for DirectPlay / D3DApp (src/game/d3dapp.cpp). See src/core/selftest.h.
#include <windows.h>
#include <commctrl.h>
#include <stddef.h>
#include <stdint.h>
#include "../core/selftest.h"
#include "../game/containers.h"
#include "../game/component.h"
#include "../game/shared_structs.h" // H2 (session 185): CBitStream - one definition there
#include "../data/globals.h"
// Array typedefs the globals.h macros g_D3DAppErrorBuf / g_D3DAppFrontDirtyRects /
// g_D3DAppBackDirtyRects expand to (same typedefs as d3dapp.cpp:8550-8552; separate
// TU, no clash; D11 s161).
typedef RECT RectList30[30];
typedef char ErrBuf256[256];

// DPGameSessionList: ONE definition in ../game/shared_structs.h (H2, session 186).

// DPGameSessionList_GetCount (0x00416910, thiscall ECX=this_ptr, [ESP+4]=pList, RET 4):
// Returns pList->pArray->nCount if pList and pList->pArray are valid, else 0.
RE_SELFTEST(0x00416910, "DPGameSessionList_GetCount", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(void *, DPGameSessionList *);
    void *this_ptr = (void *)(uintptr_t)st.rand();
    uint32_t mode = st.range(0, 4);

    if (mode == 0) {
        // NULL list pointer
        st.ret(st.call<Fn>(this_ptr, (DPGameSessionList *)NULL));
    } else if (mode == 1) {
        // Valid list, NULL pArray
        DPGameSessionList *list = (DPGameSessionList *)st.buf(0, sizeof(DPGameSessionList));
        st.fill(list, sizeof(DPGameSessionList));
        list->pArray = NULL;
        st.ret(st.call<Fn>(this_ptr, list));
    } else {
        // Valid list and pArray
        DPGameSessionList *list = (DPGameSessionList *)st.buf(0, sizeof(DPGameSessionList));
        st.fill(list, sizeof(DPGameSessionList));
        CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
        st.fill(arr, sizeof(CDynArray));
        list->pArray = arr;
        st.ret(st.call<Fn>(this_ptr, list));
    }
}

// ===========================================================================
// Milestone 136e batch 1, chunk 1 (session 368): 0x00416930..0x00417100.
// The old "NOT TESTABLE" notes were wrong on two counts: the SmartHeap of
// the exe DOES work in this harness (136a/136c idiom: st.ignore of the
// control block 0x0056f920,0x400 + crt_malloc/crt_free from
// src/core/crt_compat.h, heap addresses normalised in compared buffers),
// and there is no cross-side double free: the body runs once PER SIDE and
// allocates its own blocks each time (the 0x004162b0 gate at
// st_net_transport.cpp:5120 is the precedent). CNetSessionDesc_Assign
// 0x00405d60 / CopyCtor 0x00405b70 only touch the string fields
// (+0x30/+0x34, mpsetup.h:329/330) when they are non-NULL and non-empty
// (gates at st_net_sync.cpp:2865 and st_net_chat.cpp:121): pin them and
// no heap is touched at all. All asm quotes below are from the pack
// asm.py dumps read THIS session. Case counts stay small for the Q52
// heap-VA margin (session 367 left ~50 case-side slots of headroom).
// ===========================================================================

// DPGameSessionList_GetSessionDesc (0x00416930, thiscall ECX = this_ptr
// (unused in the body), stack {pList, index, pOutDesc}, RET 0xc; pack asm
// 00416930..0041697a THIS session): pList NULL -> return 0 (00416936).
// The dynarray lookup yields a NULL element pointer for pArray == NULL
// (00416942) and for index >= nCount (00416978); index < 0 maps to
// nCount-1 (0041694a/4b). 00416956 MOV EAX,[EAX] DEREFERENCES that NULL
// pointer: the original faults on those arms and both sides take the same
// access violation (the harness compares the exception; nothing was
// stored before the fault). Element slot NULL -> 0 (0041695a); else CALL
// CNetSessionDesc_Assign(pOutDesc, elem) (00416961) -> 1. Source string
// fields pinned NULL => no malloc, so this gate is heap-free.
RE_SELFTEST(0x00416930, "DPGameSessionList_GetSessionDesc", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(void *, DPGameSessionList *, int32_t, uint8_t *);
    void *this_ptr = (void *)(uintptr_t)st.rand();
    DPGameSessionList *list = (DPGameSessionList *)st.buf(0, sizeof(DPGameSessionList));
    CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
    uint32_t *data = (uint32_t *)st.buf(2, 8 * 4);
    uint8_t *descs = (uint8_t *)st.buf(3, 3 * 0x54);
    uint8_t *out = (uint8_t *)st.buf(4, 0x54);
    st.fill(list, sizeof *list);
    st.fill(arr, sizeof *arr);
    st.fill(data, 8 * 4);
    st.fill(descs, 3 * 0x54);
    st.fill(out, 0x54);
    for (int i = 0; i < 3; ++i) {                 // Assign: no deep copy, no heap
        *(uint32_t *)(descs + (size_t)i * 0x54 + 0x30) = 0;
        *(uint32_t *)(descs + (size_t)i * 0x54 + 0x34) = 0;
    }
    int32_t nCount = (st.range(0, 4) == 0) ? 0 : (int32_t)st.range(1, 3);
    arr->pData = data;                            // the slot table (0041694e ADD [ECX])
    arr->nCount = nCount;
    arr->nElemSize = 4;
    for (int i = 0; i < 8; ++i)
        data[i] = (i < nCount && (i & 3) != 3)
                      ? (uint32_t)(uintptr_t)(descs + (size_t)(i % 3) * 0x54)
                      : 0u;
    list->pArray = arr;
    int32_t index;
    // arm weights: 3 of 7 arms are in-range (the fault arms ~1/3 of all
    // cases - safely under the harness WEAK line at >50%)
    switch (st.range(0, 6)) {
        case 0:                                   // pList NULL (00416936)
            list = NULL; index = (int32_t)st.range(0, 3); break;
        case 1:                                   // pArray NULL -> fault at 00416956
            list->pArray = NULL; index = (int32_t)st.range(0, 5); break;
        case 2:                                   // negative -> nCount-1 (0041694a);
            index = (nCount > 0)                // nCount == 0 would address data[-1]
                        ? -(int32_t)st.range(1, nCount)   // (outside any slot)
                        : (int32_t)st.range(1, 5);        // -> the NULL-arm fault
            break;
        case 3:                                   // index >= nCount -> fault at 00416956
            index = nCount + (int32_t)st.range(0, 2); break;
        default:                                  // in range
            index = (nCount > 0) ? (int32_t)st.range(0, nCount - 1) : 0; break;
    }
    st.ret(st.call<Fn>(this_ptr, list, index, out));
}

// RE_SELFTEST_SKIP(0x00416980): CNetClientSession_ScalarDeletingDtor -
// stores vtable 0x0053b680 (00416983) then UNCONDITIONALLY CALLs
// 0x0040f9f0 CNetTransport_Dtor on the same object, skipped in 136c with
// reason at st_net_transport.cpp:2969 (Mem_Free chain over the
// transport's hash buckets at +0x444, every pool pBlockArray entry, the
// 512 KiB raw buffer at +0x30c, the 5 coalesce buffers and the two
// inline CDynArray destroys - "no differential fixture exists"). The
// flags&1 arm then Mem_Frees self (00416996 / ADD ESP,4): the
// 0x0040f9d0 precedent - freeing an st.buf fixture pointer corrupts
// SmartHeap for the rest of the suite. Pack asm THIS session
// (00416980..004169a1, RET 4).

// RE_SELFTEST_SKIP(0x004169b0): CNetProviderFactory_JoinGameSession -
// after the 00416930-style list/slot lookup (same fault arms, pack asm
// THIS session 004169b0..00416bec, RET 0x10): PUSH 0x18 + CALL 0x00523420
// + CNetPacketDispatcher_Ctor 0x004077e0 (004169f5..0a), PUSH 0x454 +
// CALL 0x00523420 + CNetTransport_Ctor 0x0040f450 (00416a18..3b), which
// 136c skips at st_net_transport.cpp:2952 ("heap everywhere: every fresh
// heap address lands in the compared self buffer"), indirect dtors via
// CALL [EDX] (00416aea / 00416ba3 / 00416bbb), CDynArray_InsertAt
// 0x00409c40 (00416b5a) and CNetTransport_JoinSession 0x00412370 into
// DirectPlay (00416b94), and it RETURNS the fresh heap transport. Every
// arm past the fault arms mixes the skipped 0x0040f450 ctor chain with
// fresh pointers - NONDET.

// DPGameSessionList_Destroy (0x00416c00, thiscall ECX unused - the body
// only reads the stack args; stack {ppList, bFreePlayers}, RET 8; pack
// asm 00416c00..00416cfe THIS session): pList = *ppList; pList NULL ->
// jump to the clear. bFreePlayers != 0 -> per element (dynarray lookup
// 00416c2e..4f with the negative-index wrap at 00416cf3): desc+0x50 ->
// CDynArray: free its pData (00416c63) then itself (00416c6c). Then
// list+0x04 (bOwnsElements, 00416c79): per element CNetSessionDesc_
// FreeStrings (00416ca6) + free(desc) (00416cac). Then ALWAYS free
// data (00416cc8), arr (00416cd1) and list (00416cda); 00416ce9 always
// stores *ppList = 0. Fixture: the whole chain is crt_malloc'd per side
// (the old double-free claim is wrong - each side frees only its own
// blocks, like the 0x004162b0 gate); no heap address is ever compared
// (the slot ends at 0 both sides), st.ret derives only that.
RE_SELFTEST(0x00416c00, "DPGameSessionList_Destroy", 12)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, DPGameSessionList **, int32_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    DPGameSessionList **ppList = (DPGameSessionList **)st.buf(0, sizeof(void *));
    int32_t arm = (int32_t)(st.index % 4);
    int32_t bFreePlayers = (int32_t)st.range(0, 1);
    *ppList = NULL;                               // the real NULL arm (00416c0c)
    if (arm != 0) {
        int32_t nCount = (int32_t)st.range(0, 3);
        uint8_t *memList = (uint8_t *)crt_malloc(8);
        uint8_t *memArr  = (uint8_t *)crt_malloc(0x18);
        uint8_t *memData = (uint8_t *)crt_malloc((size_t)(nCount > 0 ? nCount : 1) * 4);
        // the malloc-fail arm is never driven on purpose (Q52)
        memset(memArr, 0, 0x18);
        memset(memData, 0, (size_t)(nCount > 0 ? nCount : 1) * 4);
        *(uint32_t *)(memArr + 0x00) = (uint32_t)(uintptr_t)memData;
        *(int32_t *)(memArr + 0x04) = nCount;
        *(int32_t *)(memArr + 0x08) = 4;          // nElemSize (pointer slots)
        *(uint32_t *)(memList + 0x00) = (uint32_t)(uintptr_t)memArr;
        *(int32_t *)(memList + 0x04) =
            (arm == 1) ? 1 : (arm == 3 ? (int32_t)st.range(0, 1) : 0);
        for (int i = 0; i < nCount; ++i) {
            uint32_t desc = 0;
            if (st.range(0, 1) != 0) {
                uint8_t *d = (uint8_t *)crt_malloc(0x54);
                memset(d, 0, 0x54);               // strings +0x30/+0x34 NULL:
                                                  // FreeStrings takes both JZ arms
                if (st.range(0, 1) != 0) {        // player CDynArray at +0x50
                    uint8_t *pl = (uint8_t *)crt_malloc(0x18);
                    memset(pl, 0, 0x18);
                    if (st.range(0, 1) != 0)
                        *(uint32_t *)(pl + 0x00) = (uint32_t)(uintptr_t)crt_malloc(16);
                    *(uint32_t *)(d + 0x50) = (uint32_t)(uintptr_t)pl;
                }
                desc = (uint32_t)(uintptr_t)d;
            }
            *(uint32_t *)(memData + (size_t)i * 4) = desc;   // NULL slot arm too
        }
        *ppList = (DPGameSessionList *)memList;
    }
    st.call<Fn>((void *)(uintptr_t)st.rand(), ppList, bFreePlayers);
    st.ret((uint32_t)(*ppList == NULL));          // 00416ce9 store on every arm
}

// DPGameSessionList_EnumSessionsCallback (0x00416e10, stdcall, RET 0x10;
// pack asm 00416e10..00416f23 THIS session): lpThisSD NULL or dwFlags == 1
// (00416e1a/25) -> return (dwFlags != 1) (00416f13) with NO allocation.
// Else Mem_Alloc 0x54 (00416e2d) + CNetSessionDesc_CopyCtor 0x00405b70
// (00416e3c; derefs the SOURCE +0x30/+0x34 only when non-NULL - pinned
// NULL here, st_net_chat.cpp:121 mirror). lpContext->pArray NULL ->
// return 0 LEAKING the new desc (00416f0a, an original quirk). nCount ==
// nCapacity (00416e65) -> CRT_realloc(pData,(nGrowBy+cap)*elem)
// (00416e7d), store + cap += growBy (00416e98/9a), bZeroInit -> zero the
// grown tail (00416e9f..b3). The memmove shift (00416ec1..d8) always
// computes count - insertIdx = 0 (insertIdx = nCount at 00416e5f) ->
// dead in practice. The fresh desc pointer lands at data[old nCount]
// (00416edb..ee) and nCount++ (00416ef0). Fixture: the desc and (arm 4)
// the array buffer are crt_malloc'd (invisible to the compare); the one
// st.buf data slot that receives the fresh pointer is zeroed after the
// call, and nCount/nCapacity are the real differential.
RE_SELFTEST(0x00416e10, "DPGameSessionList_EnumSessionsCallback", 15)
{
    typedef int (__stdcall *Fn)(const uint8_t *, const uint32_t *, uint32_t, DPGameSessionList *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    uint8_t *sd = (uint8_t *)st.buf(0, 0x54);
    st.fill(sd, 0x54);
    *(uint32_t *)(sd + 0x30) = 0;                 // CopyCtor: no string heap
    *(uint32_t *)(sd + 0x34) = 0;
    DPGameSessionList *ctx = (DPGameSessionList *)st.buf(1, sizeof(DPGameSessionList));
    CDynArray *arr = (CDynArray *)st.buf(2, sizeof(CDynArray));
    st.fill(ctx, sizeof *ctx);
    st.fill(arr, sizeof *arr);
    int32_t arm = (int32_t)(st.index % 5);
    ctx->pArray = (arm >= 3) ? arr : NULL;
    int32_t oldCount = 0;
    if (arm >= 3) {
        oldCount = (int32_t)st.range(0, 4);
        arr->nCount = oldCount;
        arr->nElemSize = 4;
        arr->nGrowBy = (int32_t)st.range(1, 4);
        arr->bZeroInit = (int32_t)st.range(0, 1);
        if (arm == 3) {                           // pre-sized: no realloc
            arr->nCapacity = oldCount + (int32_t)st.range(1, 3);
            uint32_t *data = (uint32_t *)st.buf(3, 16 * 4);
            st.fill(data, 16 * 4);                // raw slots, never deref'd
            arr->pData = data;                    // stable both sides
        } else {                                  // realloc arm
            arr->nCapacity = oldCount;
            arr->pData = NULL;                    // realloc(NULL,n) allocates
        }
    }
    uint32_t flags = (arm == 1) ? 1u : (arm >= 2 ? (uint32_t)st.range(0, 1) * 2u
                                                 : st.range(0, 2));
    const uint8_t *psd = (arm == 0) ? NULL : sd;
    int r = st.call<Fn>(psd, (const uint32_t *)st.buf(4, 4), flags, ctx);
    st.ret((uint32_t)r);                          // == dwFlags != 1 everywhere
    if (arm >= 3) {
        st.ret((uint32_t)arr->nCount);            // oldCount + 1 (00416ef0)
        st.ret((uint32_t)arr->nCapacity);         // cap + nGrowBy on the realloc arm
        if (arm == 3)
            *(uint32_t *)((uint8_t *)arr->pData + (size_t)oldCount * 4) = 0; // fresh ptr
        arr->pData = NULL;                        // heap addresses: normalize
    }
}

// CDPGameSessionInfo_ScalarDeletingDtor (0x00417100, thiscall ECX = this,
// stack {flags}, RET 4; pack asm 00417100..1b THIS session): CALL
// CNetSessionDesc_FreeStrings 0x00405c50 (00417103) - frees self->+0x30
// then +0x34 when non-NULL, fields stay DANGLING (gate at
// st_net_sync.cpp:2782) - then TEST flags,0x1 (00417108) -> Mem_Free
// (self) (00417110); returns this (00417118). The st.buf arms keep
// flags&1 == 0 (0x0040f9d0 precedent); the heap arms (crt_malloc) free
// self inside the call, so the return value is normalised to != 0.
RE_SELFTEST(0x00417100, "CDPGameSessionInfo_ScalarDeletingDtor", 8)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    int32_t arm = (int32_t)(st.index % 4);
    if (arm <= 1) {
        uint8_t *d = (uint8_t *)st.buf(0, 0x54);
        st.fill(d, 0x54);
        char *name = NULL, *pass = NULL;
        if (arm == 1) {                           // both fields freed inside
            name = (char *)crt_malloc(8);
            pass = (char *)crt_malloc(8);
        }
        *(char **)(d + 0x30) = name;
        *(char **)(d + 0x34) = pass;
        void *r = st.call<Fn>(d, st.range(0, 1) * 2u);   // flags&1 == 0
        st.ret((uint32_t)(r == (void *)d));
        st.ret((uint32_t)(*(char **)(d + 0x30) == name));  // dangling by design
        st.ret((uint32_t)(*(char **)(d + 0x34) == pass));
        *(char **)(d + 0x30) = NULL;              // heap addresses: normalize
        *(char **)(d + 0x34) = NULL;
    } else {
        uint8_t *d = (uint8_t *)crt_malloc(0x54);
        memset(d, 0, 0x54);
        if (arm == 3) {                           // strings too
            *(char **)(d + 0x30) = (char *)crt_malloc(8);
            *(char **)(d + 0x34) = (char *)crt_malloc(8);
        }
        void *r = st.call<Fn>(d, st.range(0, 1) * 2u + 1u);  // flags&1 == 1
        st.ret((uint32_t)(r != NULL));            // heap address: normalize
    }
}

// DPProviderRecord, CNetProviderFactory and CNetConnectionWizard: ONE definition
// each in ../game/shared_structs.h (H2, session 186; the NetErrorCallbackFn
// typedef and the CNetPacketHandlerEntry = mpsetup.h SNetHandlerEntry typedef are
// there too). This TU's old `struct CNetPacketHandlerEntry` mirror is gone -
// its only use was CNetProviderFactory::m_pCustomHandlers.

// CNetConnectionWizard_Ctor (0x004172c0, thiscall ECX=this, RET 0x20):
// Tested with pszRegSubKey = NULL to avoid Mem_Alloc and registry creation.
// Exercises GUID copy, bAllowHost inversion, name copying, truncation at 63 bytes,
// empty/NULL name handling, and all field initialization.
// M144-2 (fixlog 0x004172c0): the arg7 != NULL leg (0x00417341 `PUSH 0x8;
// CALL 0x00523420`, then 0x0041734f-57 PUSH 0x80000002/PUSH EDI/MOV ECX,EAX/
// CALL 0x0041ab20, and 0x00417360 [ESI+0x68] = the object or 0 when the alloc
// failed) stays unarmed ON PURPOSE: Hook_RegCreateKey 0x0041ab20 CREATES an HKLM
// subkey (registry_fix.h:4, and 0x0041cb50 is skipped in this file for the same
// reason, st_d3dapp.cpp:778) - a self-test must not write the user's registry.
// The allocation size was checked against the asm this round: d3dapp.cpp:497
// passes 8 to Mem_Alloc (= crt_operator_new, d3dapp.cpp:35), exactly the
// `PUSH 0x8` at 0x00417341, so the reported malloc-arg mismatch is a scan
// artifact of the CRT bridge, not a struct-size bug.
RE_SELFTEST(0x004172c0, "CNetConnectionWizard_Ctor", 200)
{
    typedef CNetConnectionWizard *(__attribute__((thiscall)) *Fn)(
        CNetConnectionWizard *, CNetProviderFactory *, const GUID *,
        int, int, const char *, uint32_t, const char *, NetErrorCallbackFn);

    CNetConnectionWizard *self = (CNetConnectionWizard *)st.buf(0, sizeof(CNetConnectionWizard));
    st.fill(self, sizeof(CNetConnectionWizard));

    GUID *guid = (GUID *)st.buf(1, sizeof(GUID));
    st.fill(guid, sizeof(GUID));

    char *name = (char *)st.buf(2, 80);
    st.fill(name, 80);
    uint32_t nameChoice = st.range(0, 3);
    const char *pszName = NULL;
    if (nameChoice == 1) {
        name[0] = '\0';
        pszName = name;
    } else if (nameChoice == 2) {
        name[st.range(1, 30)] = '\0';
        pszName = name;
    } else if (nameChoice == 3) {
        name[79] = '\0';
        pszName = name;
    }

    CNetProviderFactory *lobby = (CNetProviderFactory *)(uintptr_t)st.rand();
    int bAllowHost = (int)st.range(0, 1);
    int nMaxPlayers = (int)st.rand();
    uint32_t dwSessionFlags = st.rand();
    NetErrorCallbackFn pfnCallback = (NetErrorCallbackFn)(uintptr_t)st.rand();

    st.ret(st.call<Fn>(self, lobby, guid, bAllowHost, nMaxPlayers, pszName, dwSessionFlags, (const char *)NULL, pfnCallback));
}

// CNetConnectionWizard_ScalarDeletingDtor (0x00417390, thiscall ECX = this,
// stack {flags}, RET 4; pack asm 00417390..00417408 THIS session): store
// vtable 0x0053b69c (0041739b), CALL CDynArray_FreeAndNullPtr 0x004162b0
// with holder = &this->m_pProviderArray (+0x70; ECX = [this+0x04] is
// unused there - st_net_transport.cpp:5112), CALL DPGameSessionList_
// Destroy 0x00416c00 with ppList = &this->m_pSessionList (+0xCC) and
// bFreePlayers = 1 (its ECX unused too), this->+0x68 != 0 -> CRegistryKey_
// Close 0x0041ab60 (Ghidra THIS session: `if (*obj != 0) RegFlushKey +
// RegCloseKey`) + Mem_Free(obj), free this->+0xE0 and +0xE4 when set,
// then flags&1 -> Mem_Free(self) (004173fc), return this.
// Fixture: every owned pointer NULL (both JZ arms) or a crt_malloc block
// (freed by the call itself, invisible to the compare). The provider and
// session-list slots of the compared wizard end at 0 on both sides
// (0x004162b0's clear / Destroy's 00416ce9 store), and the vtable store
// is visible. flags&1 stays 0 while self is an st.buf (0x0040f9d0
// precedent); the heap-self arm frees it and its return is normalised.
// The DIRECT arms of the registry close (real HKEY) and of the heap
// session list in +0xCC are not driven (Win32 handle / Q52 blocks).
RE_SELFTEST(0x00417390, "CNetConnectionWizard_ScalarDeletingDtor", 10)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CNetConnectionWizard *, uint32_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    int32_t arm = (int32_t)(st.index % 5);
    CNetConnectionWizard *self;
    void *r;
    if (arm == 4) {                               // self on the heap, freed inside
        self = (CNetConnectionWizard *)crt_malloc(sizeof(CNetConnectionWizard));
        memset(self, 0, sizeof *self);            // the malloc-fail arm is never
                                                  // driven on purpose (Q52)
        if (st.range(0, 1) != 0) {
            uint8_t *pl = (uint8_t *)crt_malloc(0x18);
            memset(pl, 0, 0x18);
            *(uint32_t *)(pl + 0x00) = (uint32_t)(uintptr_t)crt_malloc(8);
            self->m_pProviderArray = (CDynArray *)pl;   // freed by 0x004162b0
        }
        r = st.call<Fn>(self, st.range(0, 1) * 2u + 1u);   // flags&1 == 1
        st.ret((uint32_t)(r != NULL));            // heap address: normalize
        return;
    }
    self = (CNetConnectionWizard *)st.buf(0, sizeof(CNetConnectionWizard));
    st.fill(self, sizeof *self);
    self->m_pLobby = NULL;
    self->m_pRegKey = NULL;
    self->m_pProviderArray = NULL;
    self->m_pSessionList = NULL;
    self->m_pNewSessionList = NULL;
    self->m_ppTreeView = NULL;
    self->m_ppImageList = NULL;
    if (arm == 1) {                               // provider array freed + cleared
        uint8_t *pl = (uint8_t *)crt_malloc(0x18);
        memset(pl, 0, 0x18);
        if (st.range(0, 1) != 0)
            *(uint32_t *)(pl + 0x00) = (uint32_t)(uintptr_t)crt_malloc(8);
        self->m_pProviderArray = (CDynArray *)pl;
    } else if (arm == 2) {                        // session list arm: +0xCC NULL
        st.ret(0u);                               // (the heap-list arm would free
                                                  // more blocks than the Q52 budget)
    } else if (arm == 3) {                        // registry-object arm, handle NULL
        uint8_t *rk = (uint8_t *)crt_malloc(8);
        memset(rk, 0, 8);                         // 0x0041ab60: both APIs skipped
        self->m_pRegKey = rk;                     // freed at 004173c6
    }
    uint32_t flags = st.range(0, 1) * 2u;         // flags&1 == 0 (st.buf self)
    r = st.call<Fn>(self, flags);
    st.ret((uint32_t)(r == (void *)self));
    // 004173c5 frees the registry object but does NOT clear +0x68 (unlike the
    // provider/session holders): normalize the heap address.
    self->m_pRegKey = NULL;
}

// RE_SELFTEST_SKIP(0x00417410): CNetConnectionWizard_RunPropertySheet -
// five CALL [0x006006c4] LoadStringA (0041743e/56/6e/86/9e) and the modal
// CALL [0x0060049c] PropertySheetA (004175ce) with four dialog-proc page
// templates 0x6e..0x71 and HWND parent: Win32 UI, per the 136e skip rule.
// The tail strncpy (004175f3) reads this->+0x24 and writes the caller
// buffer, and the return value is this->+0x08 - all set only inside the
// dialog procs. Pack asm THIS session (00417410..0041760c, RET 0x10).

// 0x00417ff0 CNetConnectionWizard_JoinGamePageDlgProc is NOT TESTABLE:
// Win32 dialog procedure, requires HWND, window messaging and UI controls.

// 0x004182d0: CNetConnectionWizard_IsDirectPlayProviderIPXorTCP (thiscall ECX=this, stack pProvider, RET 0x4)
RE_SELFTEST(0x004182d0, "CNetConnectionWizard_IsDirectPlayProviderIPXorTCP", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(void *, const DPProviderRecord *);
    void *self = st.buf(0, 0x200);
    st.fill(self, 0x200);

    DPProviderRecord *prov = (DPProviderRecord *)st.buf(1, sizeof(DPProviderRecord));
    st.fill(prov, sizeof(DPProviderRecord));

    int nameLen = (int)st.range(0, 60);
    prov->szName[nameLen] = '\0';

    int mode = (int)st.range(0, 3);
    if (mode == 1 && nameLen >= 3) {
        int pos = (int)st.range(0, (uint32_t)(nameLen - 3));
        for (int i = 0; i < pos; ++i) {
            if (prov->szName[i] == '\0') {
                prov->szName[i] = (char)('A' + (st.rand() % 26));
            }
        }
        prov->szName[pos] = 'I';
        prov->szName[pos + 1] = 'P';
        prov->szName[pos + 2] = 'X';
    } else if (mode == 2 && nameLen >= 3) {
        int pos = (int)st.range(0, (uint32_t)(nameLen - 3));
        for (int i = 0; i < pos; ++i) {
            if (prov->szName[i] == '\0') {
                prov->szName[i] = (char)('A' + (st.rand() % 26));
            }
        }
        prov->szName[pos] = 'T';
        prov->szName[pos + 1] = 'C';
        prov->szName[pos + 2] = 'P';
    }

    st.ret(st.call<Fn>(self, prov));
}

// 0x00418340/0x004183a0/0x00418660/0x00418860/0x00418ac0/0x00418ae0/
// 0x00418b40: the stale "NOT TESTABLE" prose that stood here is replaced
// by the M136e chunk-2 block at the end of this file (gates
// 0x004183a0/0x00418ac0/0x00418ae0, RE_SELFTEST_SKIP for 0x00418340/
// 0x00418660/0x00418860/0x00418b40). 0x00418e10/0x00418f50/0x00419150/
// 0x00419290/0x00419660/0x00419700 stay for later 136e chunks.

// 0x00418e10 CNetConnectionWizard_UpdateWizardButtons is NOT TESTABLE:
// requires Win32 dialog HWND (hDlg) and TreeView HWND (*m_ppTreeView) with SendDlgItemMessageA and PostMessageA.

// 0x00418f50 CNetConnectionWizard_CleanupOrFinishJoinGame is NOT TESTABLE:
// requires an initialized HWND, Win32 TreeView control (SendMessageA TVM_GETNEXTITEM/TVM_GETITEMA),
// GetParent, MessageBoxA, SendDlgItemMessageA, KillTimer, Sleep, and DirectPlay lobby instances.

// 0x00419150 CNetConnectionWizard_SaveTreeViewSelection is NOT TESTABLE:
// requires an initialized HWND with a Win32 TreeView control to receive TVM_GETNEXTITEM and TVM_GETITEMA window messages.

// 0x00419290 CNetConnectionWizard_RestoreTreeViewSelection is NOT TESTABLE:
// requires an initialized Win32 TreeView control (HWND *m_ppTreeView) and SendMessageA calls (TVM_GETNEXTITEM, TVM_GETITEMA, TVM_SELECTITEM).

// 0x00419660 CWnd_CenterWindowOnParent is NOT TESTABLE:
// requires an initialized HWND and Win32 GUI subsystem (GetParent, GetWindowRect, SetWindowPos).

// 0x00419700 CNetConnectionWizard_ReportError is NOT TESTABLE:
// calls Win32 MessageBoxA (modal UI dialog) or invokes external callback.

// ---------------------------------------------------------------------------
// Milestone I98: P085a (0x004198e0, 0x004199f0, 0x00419aa0, 0x00419bd0)
// ---------------------------------------------------------------------------

// 0x004198e0 CNetMessageQueueMap_Ctor is NOT TESTABLE:
// calls CRT_malloc (heap not initialised in selftest).

// 0x004199f0 CNetMessageQueueMap_Dtor is NOT TESTABLE:
// calls Mem_Free (heap not initialised in selftest).

// 0x00419aa0 CNetMessageQueueMap_PurgeStaleQueues is NOT TESTABLE:
// calls CRT_malloc and Mem_Free (heap not initialised in selftest).

// SNetPacketNode, CNetMessageQueueEntry and CNetMessageQueueMap: ONE definition
// each in ../game/shared_structs.h (H2, session 186; SSlabBlockArray is
// forward-declared there, this TU only uses pointers).

// CNetMessageQueueMap_RemoveQueueByKey (0x00419bd0, thiscall ECX=this_ptr, stack=pKey, RET 0x4)
RE_SELFTEST(0x00419bd0, "CNetMessageQueueMap_RemoveQueueByKey", 300)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(CNetMessageQueueMap *, const uint32_t *);

    CNetMessageQueueMap *map = (CNetMessageQueueMap *)st.buf(0, sizeof(CNetMessageQueueMap));
    st.fill(map, sizeof(CNetMessageQueueMap));

    uint32_t *pKey = (uint32_t *)st.buf(1, sizeof(uint32_t));
    st.fill(pKey, sizeof(uint32_t));

    const uint32_t kBucketCount = 4;
    CNetMessageQueueEntry **buckets = (CNetMessageQueueEntry **)st.buf(2, kBucketCount * sizeof(CNetMessageQueueEntry *));
    st.fill(buckets, kBucketCount * sizeof(CNetMessageQueueEntry *));
    for (uint32_t i = 0; i < kBucketCount; ++i) {
        buckets[i] = NULL;
    }

    CNetMessageQueueEntry *entry = (CNetMessageQueueEntry *)st.buf(3, sizeof(CNetMessageQueueEntry));
    st.fill(entry, sizeof(CNetMessageQueueEntry));

    CNetMessageQueueEntry *entryPrev = (CNetMessageQueueEntry *)st.buf(4, sizeof(CNetMessageQueueEntry));
    st.fill(entryPrev, sizeof(CNetMessageQueueEntry));

    SNetPacketNode *node = (SNetPacketNode *)st.buf(5, sizeof(SNetPacketNode));
    st.fill(node, sizeof(SNetPacketNode));

    map->ppBuckets = buckets;
    map->uBucketCount = kBucketCount;
    map->uBucketMask = (st.range(0, 1) == 0) ? (kBucketCount - 1) : 0;
    map->pFreeEntryHead = NULL;
    map->pFreePacketHead = NULL;

    uint32_t mode = st.range(0, 3);
    uint32_t key = *pKey;

    if (mode == 0) {
        st.ret(st.call<Fn>(map, pKey));
    } else {
        uint32_t bucketIdx = (map->uBucketMask != 0) ? (key & map->uBucketMask) : (key % map->uBucketCount);
        entry->uKey = key;
        entry->pNextBucket = NULL;

        if (mode == 1) {
            entry->pHead = NULL;
            buckets[bucketIdx] = entry;
        } else if (mode == 2) {
            node->pLeft = NULL;
            node->pRight = NULL;
            node->pNext = NULL;
            entry->pHead = node;
            buckets[bucketIdx] = entry;
        } else {
            entry->pHead = NULL;
            entryPrev->uKey = key + 1;
            entryPrev->pNextBucket = entry;
            entryPrev->pHead = NULL;
            buckets[bucketIdx] = entryPrev;
        }

        st.ret(st.call<Fn>(map, pKey));
    }
}

// ---------------------------------------------------------------------------
// Milestone I98: P085b (0x00419cb0, 0x00419e70, 0x00419f80)
// ---------------------------------------------------------------------------

// 0x00419cb0 Net_MsgEntryScalarDtor is NOT TESTABLE:
// calls Mem_Free (heap deallocation, invalid on self-test buffer).

// 0x00419e70 CProjectileOrEffect_RegisterNetworkId is NOT TESTABLE:
// requires DirectPlay network session state, player table, and Win32 timeGetTime.

// 0x00419f80 Effect_UnregisterAndBroadcastDestroy is NOT TESTABLE:
// requires DirectPlay network session state and broadcasts packet via
// NetSend_TransformUpdate_08 (0x0040c7a0, hooked in src/game/net_sync.cpp).

// ---------------------------------------------------------------------------
// Milestone I98: P085c (0x0041a180, 0x0041a320)
// ---------------------------------------------------------------------------

// 0x0041a180 CProjectileOrEffect_ApplyNetworkStatePacket is NOT TESTABLE:
// calls Proj_RegisterIncomingWarning (0x0046ea70), CProjectileOrEffect_InitFromTemplateIndex (0x0041a700),
// and traverses g_NetWorldSyncManager hash table.

// 0x0041a320 CProjectileOrEffect_SendNetworkStateUpdate is NOT TESTABLE:
// transmits network packets via DirectPlay CNetSession (NetSend_TransformUpdate_08), calls
// CNetDistanceCuller_ComputeRecipientMask (0x0041a4f0), and reads global session state.

// ---------------------------------------------------------------------------
// Milestone I98: P085d (0x0041a4f0, 0x0041a5f0, 0x0041a700)
// ---------------------------------------------------------------------------

// SNetRateConfig and CNetRateTimer: mpsetup.h (one definition, work log 11.58); the
// header is included here instead of further down (line "Milestone I100 chunk 1").
#include "../game/mpsetup.h"


// CNetDistanceCuller_ComputeRecipientMask (0x0041a4f0, thiscall ECX=timer, stack: pOutMask, pPosXZ, bForceAllRings, RET 0xc)
RE_SELFTEST(0x0041a4f0, "CNetDistanceCuller_ComputeRecipientMask", 300)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(CNetRateTimer *, uint32_t *, const float *, int32_t);

    CNetRateTimer *timer = (CNetRateTimer *)st.buf(0, sizeof(CNetRateTimer));
    st.fill(timer, sizeof(CNetRateTimer));

    SNetRateConfig *cfg = (SNetRateConfig *)st.buf(1, sizeof(SNetRateConfig));
    st.fill(cfg, sizeof(SNetRateConfig));

    cfg->uFullSyncPeriod = st.range(1, 100);
    cfg->fDistSqRing0 = (float)st.range(10, 100);
    cfg->fDistSqRing1 = (float)st.range(101, 300);
    cfg->fDistSqRing2 = (float)st.range(301, 1000);
    timer->pConfig = cfg;
    timer->uCountdown = st.range(0, 10);

    uint32_t *pOutMask = (uint32_t *)st.buf(2, sizeof(uint32_t));
    st.fill(pOutMask, sizeof(uint32_t));

    float *pPosXZ = (float *)st.buf(3, 2 * sizeof(float));
    pPosXZ[0] = (float)(int32_t)st.range(0, 200) - 100.0f;
    pPosXZ[1] = (float)(int32_t)st.range(0, 200) - 100.0f;

    for (int i = 0; i < 4; ++i) {
        (&g_RemotePlayerActive_573c30)[i] = (st.range(0, 1) != 0) ? 1 : 0;
    }
    for (int i = 0; i < 8; ++i) {
        (&g_RemotePlayerPos_573c40)[i] = (float)(int32_t)st.range(0, 200) - 100.0f;
    }

    int32_t bForceAllRings = (int32_t)st.range(0, 1);

    uint8_t res = st.call<Fn>(timer, pOutMask, pPosXZ, bForceAllRings);
    st.ret(res);
}

// 0x0041a5f0 CProjectileOrEffect_ProcessIncomingNetPackets is NOT TESTABLE:
// requires game objects and uninitialized subsystems (g_NetWorldSyncManager queue map,
// packet BST destruction, projectile physics via Proj_SimulateMovementStep).

// 0x0041a700 CProjectileOrEffect_InitFromTemplateIndex is NOT TESTABLE:
// reads exe data tables (g_EffectTemplates_5acc70, g_ModelCategoryTable_5bb558)
// and calls LoadModel or Stratosphere_FatalErrorBox on uninitialized assets.

// 0x0041a830 CNetMessageQueueEntry_SpawnRemoteEffect is NOT TESTABLE:
// requires game entity system, archetype templates, effect pools, and network session.

// 0x0041a960 EffectManager_PurgeOrphanedRemoteEffects is NOT TESTABLE:
// requires active effect linked lists, projectile pool deactivator, and network sync manager.

// 0x0041aa60 CProjectileOrEffect_InitLocalEffect is NOT TESTABLE:
// requires game archetype templates and projectile archetype initialization.

// CFreeListPool_ReturnNode (0x0041ab00, thiscall ECX=ppFreeHead, stack=pNode, RET 4):
// Pushes a freed node back onto the singly-linked free list head.
RE_SELFTEST(0x0041ab00, "CFreeListPool_ReturnNode", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void **ppFreeHead, void *pNode);
    void **ppHead = (void **)st.buf(0, sizeof(void *));
    void *existingNode = st.buf(1, 16);
    st.fill(existingNode, 16);
    *ppHead = st.range(0, 1) ? existingNode : NULL;

    void *nodeBuf = st.buf(2, 16);
    st.fill(nodeBuf, 16);
    void *pNode = (st.range(0, 3) == 0) ? NULL : nodeBuf;

    st.call<Fn>(ppHead, pNode);
}

// 0x0041ab60 CRegistryKey_Close is NOT TESTABLE:
// calls Win32 RegFlushKey and RegCloseKey on HKEY handle.

// 0x0041ab80 CRegistryKey_SetValue is NOT TESTABLE:
// calls Win32 RegSetValueExA on HKEY handle.

// 0x0041abb0 CRegistryKey_QueryValue is NOT TESTABLE:
// requires open registry key and Win32 RegQueryValueExA API.

// CNetLobbyStateMachine: ONE definition in ../game/shared_structs.h (H2, session 186).

// CNetLobbyStateMachine_ResetState (0x0041ae00, thiscall ECX=this_ptr, RET 0):
// sets byte ptr [self+0x00] (uState) to 1.
typedef void * (__attribute__((thiscall)) *CNetLobbyStateMachine_ResetStateFn)(CNetLobbyStateMachine *);
RE_SELFTEST(0x0041ae00, "CNetLobbyStateMachine_ResetState", 100)
{
    CNetLobbyStateMachine *self = (CNetLobbyStateMachine *)st.buf(0, sizeof(CNetLobbyStateMachine));
    st.fill(self, sizeof(CNetLobbyStateMachine));
    st.ret(st.call<CNetLobbyStateMachine_ResetStateFn>(self));
}

// 0x0041ae10 CNetLobbyStateMachine_Tick is NOT TESTABLE: requires DirectX
// (DirectDraw COM surfaces, DirectPlay wizard), HWND, Win32 imports
// (MessageBoxA, Sleep), and heap allocations (Mem_Alloc). Checked against asm instead.

// Self-tests for src/game/d3dapp.cpp (P085h).
// 0x0041b280 (NetLobby_SetupLoadingBackgroundAndCursor): NOT TESTABLE (Win32 GDI/display/window/cursor calls, uninitialised game state).
// 0x0041b460 (DDraw_ClearBackBufferWithColor): NOT TESTABLE (DirectDraw COM surface g_BackBuffer_5fe230, Blt vtable call, Sleep).
// 0x0041b4d0 (DDraw_BltWithRetry): NOT TESTABLE (DirectDraw COM surfaces, Blt vtable call, Sleep).

// ---------------------------------------------------------------------------
// Milestone I99: P086a / P086b (0x0041b530, 0x0041bff0, 0x0041c4f0)
// ---------------------------------------------------------------------------

// 0x0041b530 CMultiplayerSetupScreen_ScalarDeletingDtor is NOT TESTABLE:
// it invokes CMultiplayerSetupScreen_Destruct (0x00510970) on an uninitialised game object
// and Mem_Free (0x00523220) on this_ when (uFlags & 1), which requires a valid CRT heap pointer.

// 0x0041bff0 (CNetSessionFacade_Ctor): NOT TESTABLE.
// Allocates dynamically via CRT_malloc (0x800 bucket array, 0x18 dynarray header, 0x20 data buffer)
// and CDynArray_Create. The test runner does not run CRT startup, and heap allocations cannot be
// reset across test sides via .data/.bss snapshotting.

// 0x0041c4f0 (CNetWorldSyncManager_WaitForHostStart): NOT TESTABLE.
// Runs a modal Win32 message/network loop with PeekMessageA, TranslateMessage, DispatchMessageA,
// IsWindow, DestroyWindow, timeGetTime, and CNetTransport network packet queue dispatch.

// ---------------------------------------------------------------------------
// Milestone I99: P086c (0x0041c7c0, 0x0041c990, 0x0041c9b0, 0x0041ca30, 0x0041ca90, 0x0041cac0)
// ---------------------------------------------------------------------------

// 0x0041c7c0 CNetWorldSyncManager_PollConnectionStatus is NOT TESTABLE:
// calls Win32 message pump (PeekMessage/DispatchMessage), window handle operations
// (IsWindow/DestroyWindow), and network queues. Checked against asm instead.

// NetOn*CallbackFn and CNetSessionFacade (0x90): mpsetup.h (one definition, work
// log 11.60; this file's copy named only +0x50..+0x5c and padded the rest).

// CNetWorldSyncManager_SetCallbacks (0x0041c990, thiscall ECX=this, RET 0x10):
// Stores pCallbackContext (+0x5c), pfnOnJoin (+0x50), pfnOnLeave (+0x54),
// and pfnOnServerDown (+0x58) into CNetSessionFacade.
RE_SELFTEST(0x0041c990, "CNetWorldSyncManager_SetCallbacks", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(
        CNetSessionFacade *, void *, NetOnJoinCallbackFn, NetOnLeaveCallbackFn, NetOnServerDownCallbackFn);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    void *ctx = (void *)(uintptr_t)st.rand();
    NetOnJoinCallbackFn fnJoin = (NetOnJoinCallbackFn)(uintptr_t)st.rand();
    NetOnLeaveCallbackFn fnLeave = (NetOnLeaveCallbackFn)(uintptr_t)st.rand();
    NetOnServerDownCallbackFn fnServerDown = (NetOnServerDownCallbackFn)(uintptr_t)st.rand();
    st.call<Fn>(self, ctx, fnJoin, fnLeave, fnServerDown);
}

// 0x0041c9b0 CNetWorldSyncManager_FindSlotByPlayerNumber is NOT TESTABLE:
// calls Win32 synchronization imports EnterCriticalSection and LeaveCriticalSection
// on playerTable.csLock. Checked against asm instead.

// 0x0041ca30 CNetWorldSyncManager_GetPlayerNumberBySlot is NOT TESTABLE:
// calls Win32 synchronization imports EnterCriticalSection and LeaveCriticalSection
// on playerTable.csLock. Checked against asm instead.

// 0x0041ca90 CNetWorldSyncManager_SetPlayerSlotField0 is NOT TESTABLE:
// calls CNetPlayerTable_SetPlayerSlotField which synchronizes player table slots via csLock.
// Checked against asm instead.

// 0x0041cac0 NetConfig_LoadPlayerNameFromRegistry is NOT TESTABLE:
// calls Win32 registry APIs (RegCreateKey/CRegistryKey_QueryValue/CRegistryKey_Close)
// and GetUserNameA. Checked against asm instead.

// 0x0041cb50 NetConfig_SavePlayerNameToRegistry: NOT TESTABLE (calls Win32 registry functions Hook_RegCreateKey, CRegistryKey_SetValue, CRegistryKey_Close writing to HKLM).
// 0x0041cba0 CNetWorldSyncManager_ResetWorldState: NOT TESTABLE (calls heap allocator Mem_Alloc/Mem_Free and CNetWorldSyncManager ctor/dtor).
// 0x0041cd30 CNetWorldSyncManager_DisconnectSession: NOT TESTABLE (contains Sleep loop, Win32 timeGetTime, Mem_Free, VFS_RemoveListener, and transport vtable calls).

// P086e (session 508, I99): all 7 fns NOT TESTABLE, checked against asm instead:
// 0x0041ce00 CNetWorldSyncManager_ShutdownAndDestroyGlobal: frees the whole facade via Mem_Free (double-free across the two differential sides) and calls DestroyWindow/IsWindow.
// 0x0041cef0 CNetWorldSyncManager_PumpNetwork: tail-jumps into CNetTransport_UpdateAndDispatchQueues (needs a live DirectPlay transport).
// 0x0041cf00 CNetWorldSyncManager_EnablePacketLogger: Mem_Alloc(0xc) + VFS_AddListener on the uninitialized VFS listener registry.
// 0x0041cf50 CNetWorldSyncManager_DisablePacketLogger: VFS_RemoveListener + Mem_Free of a heap block.
// 0x0041cf80 CNetWorldSyncManager_TickWorldSync: CRT_malloc + walks the live message-queue-map buckets, calls CNetWorldSyncManager_UpdatePreGameSync and SpawnRemoteEffect.
// 0x0041d030 CNetWorldSyncManager_PurgeStaleObjects: needs an initialized CNetTransport + message queue map (calls PurgeStaleQueues/EffectManager_PurgeOrphanedRemoteEffects).
// 0x0041d050 CNetWorldSyncManager_SetWorldSyncActive: calls FlushInitialSpawns (live sync mgr) and, on the 0 path, stores [pWorldSyncMgr+0] with NO NULL gate (faithful AV quirk).

// P086f/g/h (session 509, I99): all 5 fns NOT TESTABLE, checked against asm instead:
// 0x0041d080 CNetWorldSyncManager_SendFileBlocking: live packet dispatcher rebuild (qsort/Instantiate), CNetFileTransferManager_SendFile + blocking Sleep(50) pump loop.
// 0x0041d280 CNetWorldSyncManager_OnPlayerJoined: transport bIsHost state, CDynArray_InsertAt heap, NetSend_BroadcastOpcode_0A, status-dialog logging.
// 0x0041d3a0 CNetWorldSyncManager_OnPlayerLeft: IsWindow(hStatusDlg), g_pNetChatManager/g_GameStats_5bc4a8 singletons, Enter/LeaveCriticalSection on transport playerTable.csLock.
// 0x0041d6c0 CNetWorldSyncManager_RegisterReplicatedEntity: CreateEntityProxy on live sync mgr, dispatcher rebuild, CNetCommandQueue_SendAndEnqueue_36 (entity field +0x4700/+0x4704).
// 0x0041d860 CNetWorldSyncManager_AppendStatusDialogText: Win32 status dialog + edit control 0x3EC (WM_GETTEXTLENGTH/EM_SETSEL/EM_SCROLLCARET/EM_REPLACESEL, wvsprintfA).
// 0x0041c150 CNetWorldSyncManager_InitAndRunWizard: registry read/write, DirectPlay lobby + wizard property sheet, CreateDialogParamA status dialog, ShowWindow, player-table callback registration on live objects. NOT TESTABLE (session 510, asm-checked IN FULL; no selftest).

// ---------------------------------------------------------------------------
// Milestone I100 chunk 1 (M087a; PREP P087a/P087b/P087c)
// ---------------------------------------------------------------------------
#include "../game/mpsetup.h"   // CNetWorldSyncManager, CNetIdPool/CNetIdHash/CNetIdHashNode, CNetSession

// I100 P087a: 0x0041d920 CNetWorldSyncManager_UpdatePreGameSync and 0x0041dbe0
// CNetWorldSyncManager_SetPlayerReady: NOT TESTABLE - both need a net session with a
// live Win32 CRITICAL_SECTION (Enter/LeaveCriticalSection fault on pseudo-random bytes),
// call the DirectPlay senders 0x0040d620/0x0040d670 on a transport, use the
// g_pNetChatManager / g_pSoundSystem singletons (chat text + sound cue 0x98) and read
// non-deterministic timeGetTime() for the battle countdown.
// 0x0041dda0 CNetWorldSyncManager_StartBattle and 0x0041dfb0 CFreeListPool_ResetAndClear:
// the old NOT-TESTABLE verdict (VFS/heap pointer instability, chat manager) is SUPERSEDED -
// session 375 gates both (heap-pairing + slot-normalize recipe, mask-0/chat pins); see the
// gate comments at the session 375 section at the end of this file.
// 0x0041e220 CFortressComponent_RegisterNetworkId: NOT TESTABLE - needs a live owner
// fortress (+0x4700/+0x472c/+0x4730), the id allocator 0x004070c0, the sync manager
// singleton with a session and timeGetTime.
// 0x0041e410 CFortressComponent_SendNetworkStateUpdate: NOT TESTABLE - timeGetTime rate
// window, the un-built serializer 0x0041e630, NetSend_TransformUpdate_08 on the live session and the
// observer-slot globals. Checked against asm (decomp/strat_all.asm 40123-40312).


// CNetWorldSyncManager_AreAllEntitiesSynchronized (0x0041df00, thiscall ECX = facade,
// RET 0): 1 when the fortress list [0x00574c80] is empty or every fortress (+0x470c),
// component (+0x628) and projectile (+0x218) net id is non-zero; 0 on the first zero.
RE_SELFTEST(0x0041df00, "CNetWorldSyncManager_AreAllEntitiesSynchronized", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(void *);
    int mode = (int)st.range(0, 5);
    if (mode == 0) {
        g_pEntityListHead_574c80 = NULL;                       // empty list -> 1
    } else {
        uint8_t *pFort = (uint8_t *)st.buf(0, 0x4710);            // CFortress view
        st.fill(pFort, 0x4710);
        *(void **)pFort = NULL;                                   // next fortress
        *(int32_t *)(pFort + 0x470c) = (mode == 1) ? 0 : (int32_t)st.range(1, 100);

        void **ppComps = (void **)st.buf(1, 4 * sizeof(void *));  // +0x3d90 table
        uint8_t *pComp = (uint8_t *)st.buf(2, 0x630);             // CFortressComponent
        st.fill(pComp, 0x630);
        ppComps[0] = pComp;
        *(int32_t *)(pFort + 0x3d8c) = 1;                         // componentCount
        *(void **)(pFort + 0x3d90) = ppComps;
        *(uint32_t *)(pComp + 0x628) = (mode == 2) ? 0 : st.range(1, 100);

        if (mode == 3) {
            *(void **)(pFort + 0xd4) = NULL;                      // no projectiles
        } else {
            uint8_t *pProj = (uint8_t *)st.buf(3, 0x220);         // CProjectileOrEffect
            st.fill(pProj, 0x220);
            *(void **)pProj = NULL;                               // next projectile
            *(void **)(pFort + 0xd4) = pProj;
            *(uint32_t *)(pProj + 0x218) = (mode == 4) ? 0 : st.range(1, 100);
        }

        g_pEntityListHead_574c80 = (CFortress *)pFort;
    }
    st.ret(st.call<Fn>((void *)NULL));
}

// CFortressComponent_BindRemoteNetworkId (0x0041e390, thiscall ECX = component,
// uint32 netId [ESP+8], RET 0x4): stores the id at component+0x628, then (when the
// sync manager has a session) pops a node from its id pool (+0x38) and links it into
// the id hash (+0x44: count/buckets/mask).
RE_SELFTEST(0x0041e390, "CFortressComponent_BindRemoteNetworkId", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, uint32_t);

    uint8_t *pComp = (uint8_t *)st.buf(0, 0x630);
    st.fill(pComp, 0x630);

    CNetWorldSyncManager *pSyncMgr = (CNetWorldSyncManager *)st.buf(1, sizeof(CNetWorldSyncManager));
    st.fill(pSyncMgr, sizeof(CNetWorldSyncManager));
    g_NetSession_574644 = pSyncMgr;

    CNetSession *pSession = (CNetSession *)st.buf(2, sizeof(CNetSession));
    st.fill(pSession, sizeof(CNetSession));
    pSyncMgr->pSession = (st.range(0, 1) == 1) ? pSession : NULL;

    CNetIdHashNode *pNode = (CNetIdHashNode *)st.buf(3, sizeof(CNetIdHashNode));
    st.fill(pNode, sizeof(CNetIdHashNode));
    pNode->chain = NULL;
    pSyncMgr->idPool.freeHead = pNode;      // pool non-empty -> no GrowChunk (heap) call
    pSyncMgr->idPool.chunkCount = 0;

    CNetIdHashNode **ppBuckets = (CNetIdHashNode **)st.buf(4, 8 * sizeof(CNetIdHashNode *));
    for (int i = 0; i < 8; ++i) {
        ppBuckets[i] = NULL;
    }
    pSyncMgr->idHash.count = 8;             // divisor when mask == 0
    pSyncMgr->idHash.buckets = ppBuckets;
    pSyncMgr->idHash.mask = (st.range(0, 1) == 1) ? 7u : 0u;

    st.call<Fn>(pComp, st.rand());
}

// I100 chunk 2 (P087d/P087e): the CBitStream bit I/O pair. CBitStream comes from
// ../game/shared_structs.h (H2, session 185; one definition for d3dapp.cpp + here).

// CBitStream_Ctor (0x0041e7c0, thiscall, RET 0x14):
// Initializes CBitStream fields; clamps nMaxBits if < 1 or exceeds totalBits - nBitOffset;
// in write mode (bWriteMode != 0) zeroes pBuffer, in read mode sets nBitLength = nMaxBits.
RE_SELFTEST(0x0041e7c0, "CBitStream_Ctor", 300)
{
    typedef CBitStream *(__attribute__((thiscall)) *Fn)(CBitStream *, int, void *, uint32_t, int, int);

    CBitStream *self = (CBitStream *)st.buf(0, sizeof(CBitStream));
    st.fill(self, sizeof(CBitStream));

    uint8_t *payload = (uint8_t *)st.buf(1, 64);
    st.fill(payload, 64);

    void *pBuffer = (st.range(0, 4) == 0) ? NULL : payload;
    int bWriteMode = (int)st.range(0, 1);
    uint32_t uBufferBytes = 64;
    int nBitOffset = (int)st.range(0, 31);
    int nMaxBits = (int)st.range(0, 600);

    st.ret(st.call<Fn>(self, bWriteMode, pBuffer, uBufferBytes, nMaxBits, nBitOffset));
}

// CBitStream_SerializeBit (0x0041e850, thiscall, RET 0x0c):
// Reads or writes a single bit at the current cursor position within pBuffer.
RE_SELFTEST(0x0041e850, "CBitStream_SerializeBit", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CBitStream *, int, uint32_t *, int);

    CBitStream *self = (CBitStream *)st.buf(0, sizeof(CBitStream));
    st.fill(self, sizeof(CBitStream));

    uint8_t *payload = (uint8_t *)st.buf(1, 64);
    st.fill(payload, 64);

    uint32_t *pValue = (uint32_t *)st.buf(2, sizeof(uint32_t));
    *pValue = st.rand();

    self->vtable = g_p_53b734;
    self->pBuffer = payload;
    self->nTotalBufferBits = 512;
    self->nBitOffset = (int32_t)st.range(0, 31);
    self->nMaxBits = (int32_t)st.range(32, 400);
    self->nBitLength = (int32_t)st.range(0, self->nMaxBits);
    self->nBitCursor = (int32_t)st.range(0, self->nMaxBits + 10);

    int bWrite = (int)st.range(0, 1);
    int nBitIndex = (int)st.range(0, 31);

    st.call<Fn>(self, bWrite, pValue, nBitIndex);
}

// CFortressComponent_SerializeStateToBitstream (0x0041e630),
// CBitStreamBuffer_ScalarDeletingDtor (0x0041e930),
// CFortressComponent_DeserializeStateFromBitstream (0x0041e970): NOT TESTABLE.
// 0x0041e630 / 0x0041e970 require a live CFortressComponent with a valid component
// definition ([this+0x54c]), call the slot (de)serializers
// CFortressComponent_WriteNetParamToBitstream (0x0041f8d0) /
// CFortressComponent_ReadNetParamFromBitstream (0x0041fcd0) and the dirty-bit query
// CFortressComponent_IsNetParamDirty (0x0041ffc0), dispatch effect handlers
// through the 0x00546a88 table (970's trigger path) and reach the heap allocator
// (Mem_Alloc 0x00523420) when pBuffer is NULL. 0x0041e930 is a scalar deleting
// destructor (Mem_Free on heap memory). All three bodies were read against
// decomp/strat_all.asm in this session instead.

// I100 chunk 3 (P087f/P087g): CNetComponentParam (the 0x11 B network parameter
// the float-pair codecs read): ONE definition in ../game/shared_structs.h
// (H2, session 186; pack(1) pair included).

// CFortressComponent_ResetControlState (0x0041ecf0, thiscall ECX = component, RET 0):
// +0x444 := 1 and 0 into +0x3dc / +0x3e0 / +0x3e4 / +0x3ec (+0x3e8 untouched).
RE_SELFTEST(0x0041ecf0, "CFortressComponent_ResetControlState", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *);
    CFortressComponent *self = (CFortressComponent *)st.buf(0, 0x448);
    st.fill(self, 0x448);
    st.call<Fn>(self);
}

// CBitStream_ClampBitLength (0x0041f2c0, fastcall ECX = nNewPos, EDX = pValidBits,
// stack nMaxBits, RET 4): *p = max(*p, nNewPos); *p = nMaxBits when *p >= nMaxBits.
RE_SELFTEST(0x0041f2c0, "CBitStream_ClampBitLength", 300)
{
    typedef void (__attribute__((fastcall)) *Fn)(int32_t, int32_t *, int32_t);
    int32_t nNewPos = (int32_t)st.range(0, 500);
    int32_t *pValidBits = (int32_t *)st.buf(0, sizeof(int32_t));
    *pValidBits = (int32_t)st.range(0, 500);
    int32_t nMaxBits = (int32_t)st.range(0, 500);
    st.call<Fn>(nNewPos, pValidBits, nMaxBits);
    st.ret(*pValidBits);
}

// CNetComponentParam_PackNormalizedFloatPair (0x0041f010, stdcall pParam, pStream,
// RET 8): writes the quantized float pair / 1.0f flag bits per g_NetParamBitTable.
RE_SELFTEST(0x0041f010, "CNetComponentParam_PackNormalizedFloatPair", 300)
{
    typedef void (__attribute__((stdcall)) *Fn)(CNetComponentParam *, CBitStream *);
    CNetComponentParam *param = (CNetComponentParam *)st.buf(0, sizeof(CNetComponentParam));
    st.fill(param, sizeof(CNetComponentParam));
    param->uConfig = st.range(0, 7);
    if (st.range(0, 3) == 0) {
        param->uVal0 = 0x3f800000u;
    } else if (st.range(0, 5) == 0) {
        // M142e: keep st.fill's RAW fVal0 dword (huge/NaN/denormal) so the quant
        // conversion (0x0041f082 CALL 0x005283d0) runs out of int32: the 1998 chop
        // wraps mod 2^32, a bare (int32_t) cast gives 0x80000000 and would flip the
        // packed wire bits. x87_ftol on both quant sites in d3dapp.cpp mirrors it.
    } else {
        param->fVal0 = (float)st.range(0, 1000) / 1000.0f;
    }
    if (st.range(0, 3) == 0) {
        param->uVal1 = 0x3f800000u;
    } else {
        param->fVal1 = (float)st.range(0, 1000) / 1000.0f;
    }

    CBitStream *stream = (CBitStream *)st.buf(1, sizeof(CBitStream));
    st.fill(stream, sizeof(CBitStream));
    uint8_t *bitBuf = (uint8_t *)st.buf(2, 128);
    st.fill(bitBuf, 128);
    stream->vtable = g_p_53b734;
    stream->pBuffer = bitBuf;
    stream->nTotalBufferBits = 1024;
    stream->nBitOffset = (int32_t)st.range(0, 7);
    stream->nMaxBits = 128 * 8;
    stream->nBitLength = (int32_t)st.range(0, 64);
    stream->nBitCursor = (int32_t)st.range(0, 32);

    st.call<Fn>(param, stream);
    st.ret(stream->nBitCursor);
}

// CNetComponentParam_UnpackNormalizedFloatPair (0x0041f2e0, stdcall pParam, pStream,
// RET 8): the inverse - fVal0 dequantized from the stream bits, fVal1 from the table
// entry / flag constants.
RE_SELFTEST(0x0041f2e0, "CNetComponentParam_UnpackNormalizedFloatPair", 300)
{
    typedef void (__attribute__((stdcall)) *Fn)(CNetComponentParam *, CBitStream *);
    CNetComponentParam *param = (CNetComponentParam *)st.buf(0, sizeof(CNetComponentParam));
    st.fill(param, sizeof(CNetComponentParam));
    param->uConfig = st.range(0, 7);

    CBitStream *stream = (CBitStream *)st.buf(1, sizeof(CBitStream));
    st.fill(stream, sizeof(CBitStream));
    uint8_t *bitBuf = (uint8_t *)st.buf(2, 128);
    st.fill(bitBuf, 128);
    stream->vtable = g_p_53b734;
    stream->pBuffer = bitBuf;
    stream->nTotalBufferBits = 1024;
    stream->nBitOffset = (int32_t)st.range(0, 7);
    stream->nMaxBits = 128 * 8;
    stream->nBitLength = (int32_t)st.range(64, 128 * 8);
    stream->nBitCursor = (int32_t)st.range(0, 32);

    st.call<Fn>(param, stream);
    st.ret(param->fVal0);
}

// SUPERSEDED (session 376, milestone 136f batch 2 chunk 2): both functions below are
// now GATED by RE_SELFTESTs at the end of this file. The old "needs a live
// g_NetWorldSyncManager / reaches the CRT heap" reasoning is outdated: the queue map
// and hash buckets sit in st.buf buffers behind g_NetSession_574644 (same pins as the
// 375 chunk), 0x00406a90 is rebuilt (net_sync.cpp:4122), and the heap arms of
// 0x0041ed20 are driven with ST_MQ_* fixtures (kept sparse for the Q52 cliff).
// Historical wording: 0x0041eba0 "needs a live g_NetWorldSyncManager (0x00574644)
// with its queue map (+0x04) and packet pool, calls the rebuilt 0x0041e970 (needs a
// live component def at +0x54c) and the unbuilt 0x00406a90, and runs the slot tick
// callbacks at [this+0x1b4]"; 0x0041ed20 "reaches the CRT heap (malloc/realloc
// 0x005230f0 / 0x005231c0, memmove 0x00527ee0)".
// Both bodies plus 0x0041ecf0 were checked against decomp/strat_all.asm THIS session.

// ---------------------------------------------------------------------------
// I100 chunk 4 (M087b, PREP P087h/P087i): the CFortressComponent network-
// parameter array (0x0041f580 / 0x0041f710 / 0x0041f8d0) and its multi-bit
// stream helpers (0x0041fbc0 / 0x0041fca0). The CNetComponentParam and
// CBitStream views above plus component.h's CFortressComponent (+0x69c
// pNetParams, +0x624 isAuthority) cover all five.
// 0x0041f510 CFortressComponent_AllocNetParamArray is NOT TESTABLE: it calls
// Mem_Alloc (0x00523420), the CRT heap is not initialised here. Its body was read
// against decomp/strat_all.asm THIS session: guard [0x00574644] != 0 and
// [this+0x69c] == 0 (0x0041f511-2a), PUSH 0x88; CALL 0x00523420 (0x0041f52c-36),
// 8x stride-0x11 init nType=-1/uConfig=0/val0=0/val1=0 (0x0041f542-5e), store
// [ESI+0x69c] incl. NULL on allocation failure (0x0041f568), POP ECX; RET
// (0x0041f570-71).
// ---------------------------------------------------------------------------


// CFortressComponent_ConfigureNetParam (0x0041f580, thiscall ECX = this_ptr,
// stack = nSlot, uType, uConfig, RET 0xc). nSlot 8 passes the guard and writes
// a 9th record - the original's off-by-one, kept (params has 9 records).
RE_SELFTEST(0x0041f580, "CFortressComponent_ConfigureNetParam", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *, int32_t, uint32_t, uint32_t);
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CNetComponentParam *params = (CNetComponentParam *)st.buf(1, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));

    self->pNetParams = (st.range(0, 9) == 0) ? NULL : params;

    int32_t slot = (int32_t)st.range(0, 8);
    if (st.range(0, 9) == 0) {
        slot = st.range(0, 1) ? -1 : (int32_t)st.range(9, 20);
    }

    uint32_t type = st.range(0, 9);
    // type 4 reads dword [this+0xdc+uConfig*4]: keep it inside the filled object
    uint32_t config = (type == 4) ? st.range(0, 53) : st.rand();

    st.call<Fn>(self, slot, type, config);
}

// CFortressComponent_SetNetParamValue (0x0041f710, cdecl stack = this_ptr
// [ESP+4], nSlot, dVal0, dVal1, RET 0).
RE_SELFTEST(0x0041f710, "CFortressComponent_SetNetParamValue", 300)
{
    typedef void (__cdecl *Fn)(CFortressComponent *, int32_t, double, double);
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CNetComponentParam *params = (CNetComponentParam *)st.buf(1, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));

    self->pNetParams = (st.range(0, 9) == 0) ? NULL : params;

    int32_t slot = (int32_t)st.range(0, 8);
    if (st.range(0, 9) == 0) {
        slot = st.range(0, 1) ? -1 : (int32_t)st.range(9, 20);
    }

    uint32_t slotIdx = (slot >= 0 && slot <= 8) ? (uint32_t)slot : 0u;
    int32_t paramType = (int32_t)st.range(0, 9);
    params[slotIdx].nType = paramType;

    if (paramType == 4) {
        params[slotIdx].uConfig = st.range(0, 53);       // reads [this+0xdc+uConfig*4]
    } else if (paramType == 5 || paramType == 6) {
        // nCount <= 2 keeps the flag-dword walk inside the two stack doubles
        uint32_t count = st.range(0, 2);
        uint32_t high = st.range(0, 1) ? 0x100u : 0u;
        params[slotIdx].uConfig = high | count;
    } else {
        params[slotIdx].uConfig = st.rand();
    }

    double dVal0 = 0.0;
    double dVal1 = 0.0;
    if (st.range(0, 3) != 0) {
        dVal0 = (double)((int32_t)st.rand() - 1000000) / 100.0;
        dVal1 = (double)((int32_t)st.rand() - 1000000) / 100.0;
    }
    if (paramType == 2 && st.range(0, 1)) {
        dVal0 = (double)g_fConst_0053b754_53b754;
        self->isAuthority = (int32_t)st.range(0, 1);
    }

    st.call<Fn>(self, slot, dVal0, dVal1);
}

// CFortressComponent_WriteNetParamToBitstream (0x0041f8d0, thiscall ECX =
// this_ptr, stack = nSlot [ESP+8], pStream [ESP+0xc], RET 8). Write mode only
// (cursor stays far inside the 256 B stream buffer).
RE_SELFTEST(0x0041f8d0, "CFortressComponent_WriteNetParamToBitstream", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *, int32_t, CBitStream *);

    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));

    CNetComponentParam *params = (CNetComponentParam *)st.buf(1, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));
    comp->pNetParams = params;

    CBitStream *stream = (CBitStream *)st.buf(2, sizeof(CBitStream));
    st.fill(stream, sizeof(CBitStream));

    uint8_t *streamBuf = (uint8_t *)st.buf(3, 256);
    st.fill(streamBuf, 256);

    stream->vtable = g_p_53b734;
    stream->pBuffer = streamBuf;
    stream->nTotalBufferBits = 2048;
    stream->nBitOffset = (int32_t)st.range(0, 7);
    stream->nMaxBits = 2048;
    stream->nBitLength = (int32_t)st.range(64, 2048);
    stream->nBitCursor = (int32_t)st.range(0, 32);

    int32_t slot = (int32_t)st.range(0, 9);   // 9: guard-rejected; 8: 9th record (quirk)
    if (slot <= 8) {
        CNetComponentParam *p = &params[slot];
        p->nType = (int32_t)st.range(0, 8);
        p->fVal0 = (float)st.range(0, 1000) / 1000.0f;
        p->fVal1 = (float)st.range(0, 1000) / 1000.0f;
        // Type 0 goes to the PackNormalizedFloatPair codec whose g_NetParamBitTable
        // indexing (0x005426a8, 2 int8 per config) is only verified for 0..7 - the
        // game never carries a bigger config to a type-0 slot - so keep it in range.
        // Types 5/6: the config ConfigureNetParam produces (high <= 8 scale bits,
        // low <= 8 flag bits). Type 7: bit count <= 16.
        p->uConfig = (p->nType == 0) ? st.range(0, 7)
                     : (p->nType == 7) ? st.range(0, 16)
                                       : ((st.range(0, 8) << 8) | st.range(0, 8));
    }

    if (st.range(0, 15) == 0) {
        comp->pNetParams = NULL;
    }

    st.call<Fn>(comp, slot, stream);
    st.ret(stream->nBitCursor);
}

// CBitStream_SerializeBits (0x0041fbc0, thiscall ECX = this_ptr, stack =
// bWrite, pValue, nBits, RET 0xc). nMaxBits = 1016 (not the prep's 1024):
// the highest bit touched is nBitOffset(<=7) + cursor(<1016) = 1022, inside
// the 1024-bit buffer; the guard page behind st.buf would fault on bit 1024+.
RE_SELFTEST(0x0041fbc0, "CBitStream_SerializeBits", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CBitStream *, int32_t, uint32_t *, int32_t);

    CBitStream *stream = (CBitStream *)st.buf(0, sizeof(CBitStream));
    st.fill(stream, sizeof(CBitStream));

    uint8_t *buf = (uint8_t *)st.buf(1, 128);
    st.fill(buf, 128);

    uint32_t *valPtr = (uint32_t *)st.buf(2, sizeof(uint32_t));
    st.fill(valPtr, sizeof(uint32_t));

    stream->vtable = g_p_53b734;
    stream->pBuffer = buf;
    stream->nTotalBufferBits = 1024;
    stream->nBitOffset = (int32_t)st.range(0, 7);
    stream->nMaxBits = 1016;
    stream->nBitLength = (int32_t)st.range(0, 1016);
    stream->nBitCursor = (int32_t)st.range(0, stream->nBitLength);

    int32_t bWrite = (int32_t)st.range(0, 1);
    int32_t nBits = (int32_t)st.range(1, 32);

    st.call<Fn>(stream, bWrite, valPtr, nBits);
}

// BitfieldByte_SetOrClearBit (0x0041fca0, fastcall ECX = pByte, EDX =
// uBitIndex, stack = bSet (byte), RET 4).
RE_SELFTEST(0x0041fca0, "BitfieldByte_SetOrClearBit", 300)
{
    typedef void (__attribute__((fastcall)) *Fn)(uint8_t *, uint32_t, char);

    uint8_t *bytePtr = (uint8_t *)st.buf(0, 4);
    st.fill(bytePtr, 4);

    uint32_t bitIndex = st.range(0, 31);
    char bSet = (char)st.range(0, 2);

    st.call<Fn>(bytePtr, bitIndex, bSet);
}

// ---------------------------------------------------------------------------
// I101 chunk 1 (M088, P088a): CFortressComponent_IsNetParamDirty and
// CFortressComponent_GetNetParamValue.
// ---------------------------------------------------------------------------

// CFortressComponent_IsNetParamDirty (0x0041ffc0, thiscall ECX = this_ptr,
// stack = nSlot, RET 0x4). nSlot 0..8 always lands inside the 9-record params.
RE_SELFTEST(0x0041ffc0, "CFortressComponent_IsNetParamDirty", 200)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(CFortressComponent *, int);
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CNetComponentParam *params = (CNetComponentParam *)st.buf(1, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));

    int nullNetParams = (st.range(0, 4) == 0);
    self->pNetParams = nullNetParams ? NULL : params;

    int slot = (int)st.range(0, 8);
    st.ret(st.call<Fn>(self, slot));
}

// CFortressComponent_GetNetParamValue (0x0041fff0, cdecl stack = this_ptr,
// nSlot, pOut1, ... RET 0). nType 0..7, uConfig high byte 0/1 and flagBits
// 0..4: the flag-byte walk stays inside the record, the out-pointer walk
// inside 6 supplied dwords.
RE_SELFTEST(0x0041fff0, "CFortressComponent_GetNetParamValue", 300)
{
    typedef void (__cdecl *Fn)(CFortressComponent *, int, uint32_t *, ...);
    CFortressComponent *self = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(self, sizeof(CFortressComponent));
    CNetComponentParam *params = (CNetComponentParam *)st.buf(1, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));
    self->pNetParams = params;

    int slot = (int)st.range(0, 8);
    CNetComponentParam *param = &params[slot];

    static const int validTypes[] = {0, 1, 2, 3, 4, 5, 6, 7};
    param->nType = validTypes[st.range(0, 7)];
    int flagBits = (int)st.range(0, 4);
    param->uConfig = ((int)st.range(0, 1) ? 0x100 : 0) | (uint32_t)flagBits;

    uint32_t *outs = (uint32_t *)st.buf(2, 8 * sizeof(uint32_t));
    st.fill(outs, 8 * sizeof(uint32_t));

    if (st.range(0, 5) == 0) {
        if (st.range(0, 1)) {
            self->pNetParams = NULL;
        } else {
            slot = (int)st.range(9, 20);
        }
    }

    st.call<Fn>(self, slot, &outs[0], &outs[1], &outs[2], &outs[3], &outs[4], &outs[5]);
}

// The other five P088e functions (0x00421870 RestoreDisplayMode, 0x004218d0
// GetDisplayMode, 0x00421950 ClearBuffers, 0x00421b90 TotalVideoMemory,
// 0x00421dc0 CreateOffscreenSurface, 0x00421ea0 LoadBitmapSurface) are NOT
// TESTABLE: every one calls DirectDraw COM methods (and Win32 Sleep,
// LoadImageA/GetObjectA/DeleteObject). All were asm-checked in full this
// session.

// D3DApp_BPPToDBD (0x00421b00, fastcall ECX=bpp, RET 0):
// bits-per-pixel -> DDBD_* bit-depth flags; default -100.
RE_SELFTEST(0x00421b00, "D3DApp_BPPToDBD", 300)
{
    typedef int (__attribute__((fastcall)) *Fn)(int);
    int bpp;
    if (st.range(0, 3) == 0) {
        bpp = (int)st.rand();
    } else {
        bpp = (int)st.range(0, 40);
    }
    st.ret(st.call<Fn>(bpp));
}

// ---------------------------------------------------------------------------
// I102 chunk 1 (M089a/M089b, PREP P089a/P089b)
// ---------------------------------------------------------------------------


// D3DApp_AddDirtyRects (0x00422a50, fastcall ECX=numRects, EDX=rects, stack=flags, RET 0x4)
RE_SELFTEST(0x00422a50, "D3DApp_AddDirtyRects", 300)
{
    typedef int (__attribute__((fastcall)) *Fn)(uint32_t, const RECT *, uint32_t);
    uint32_t numRects = st.range(0, 30);
    RECT *rects = (RECT *)st.buf(0, 30 * sizeof(RECT));
    st.fill(rects, 30 * sizeof(RECT));
    uint32_t flags = st.range(0, 3);
    g_5fe378 = (int)st.range(1, 1920);
    g_5fe37c = (int)st.range(1, 1080);
    g_D3DAppBackDirtyCount_5fd274 = (int)st.range(0, 20);
    g_D3DAppFrontDirtyCount_5fc73c = (int)st.range(0, 20);
    st.ret(st.call<Fn>(numRects, rects, flags));
}

// D3DApp_GetLastErrorString (0x00422c90, cdecl void, RET 0)
RE_SELFTEST(0x00422c90, "D3DApp_GetLastErrorString", 10)
{
    typedef char *(__cdecl *Fn)(void);
    st.ret(st.call<Fn>());
}

// NOT TESTABLE notes (I102 chunk 1) - all five were checked against
// decomp/strat_all.asm THIS session instead:
// 0x00422140 DDrawUtil_ColorMatch: IDirectDrawSurface3 Lock/Unlock/GetDC/
//   ReleaseDC COM calls + GDI GetPixel/SetPixel; the dirty rect buffer and
//   the surface pixel would differ across the two differential sides.
// 0x00422230 DDrawUtil_SetColorKey: wraps ColorMatch + SetColorKey vtbl +0x74.
// 0x00422580 D3DApp_WindowProcHandler: HWND/Win32 cursor + window APIs,
//   SetPalette on the primary surface.
// 0x00422af0 D3DApp_Pause: palette Get/SetEntries + FlipToGDISurface +
//   DrawMenuBar/RedrawWindow on the game window.
// 0x00422ca0 D3DApp_Destroy: releases the real D3D/DDraw COM objects and
//   restores the display mode (double Release across the two sides).

// ---------------------------------------------------------------------------
// I102 chunk 3 (M089b, PREP P089c + P089d)
// ---------------------------------------------------------------------------
#include <string.h>

// D3DApp_ErrorToString (0x00422d60, fastcall ECX=hr, RET 0):
// maps DirectDraw / Direct3D HRESULT codes to diagnostic strings in .rdata
// (0x00542e54..0x00544c60).
RE_SELFTEST(0x00422d60, "D3DApp_ErrorToString", 300)
{
    typedef const char * (__attribute__((fastcall)) *Fn)(HRESULT);

    static const HRESULT s_knownErrors[] = {
        (HRESULT)0x00000000,
        (HRESULT)0x80004001,
        (HRESULT)0x80004005,
        (HRESULT)0x8007000e,
        (HRESULT)0x80070057,
        (HRESULT)0x88760005,
        (HRESULT)0x8876000a,
        (HRESULT)0x88760014,
        (HRESULT)0x88760028,
        (HRESULT)0x88760037,
        (HRESULT)0x8876005a,
        (HRESULT)0x8876005f,
        (HRESULT)0x88760064,
        (HRESULT)0x8876006e,
        (HRESULT)0x88760078,
        (HRESULT)0x88760082,
        (HRESULT)0x88760091,
        (HRESULT)0x88760096,
        (HRESULT)0x887600a0,
        (HRESULT)0x887600aa,
        (HRESULT)0x887600b4,
        (HRESULT)0x887600cd,
        (HRESULT)0x887600d2,
        (HRESULT)0x887600d4,
        (HRESULT)0x887600d7,
        (HRESULT)0x887600dc,
        (HRESULT)0x887600e1,
        (HRESULT)0x887600e6,
        (HRESULT)0x887600f0,
        (HRESULT)0x887600fa,
        (HRESULT)0x887600ff,
        (HRESULT)0x88760104,
        (HRESULT)0x88760118,
        (HRESULT)0x88760122,
        (HRESULT)0x88760136,
        (HRESULT)0x8876013c,
        (HRESULT)0x8876013d,
        (HRESULT)0x88760140,
        (HRESULT)0x8876014a,
        (HRESULT)0x8876014f,
        (HRESULT)0x88760154,
        (HRESULT)0x8876015e,
        (HRESULT)0x88760168,
        (HRESULT)0x8876017c,
        (HRESULT)0x8876017e,
        (HRESULT)0x88760180,
        (HRESULT)0x88760183,
        (HRESULT)0x88760190,
        (HRESULT)0x8876019a,
        (HRESULT)0x887601a4,
        (HRESULT)0x887601ae,
        (HRESULT)0x887601b8,
        (HRESULT)0x887601c2,
        (HRESULT)0x887601cc,
        (HRESULT)0x887601d6,
        (HRESULT)0x887601e0,
        (HRESULT)0x887601ea,
        (HRESULT)0x887601fe,
        (HRESULT)0x88760208,
        (HRESULT)0x88760219,
        (HRESULT)0x8876021c,
        (HRESULT)0x88760230,
        (HRESULT)0x88760231,
        (HRESULT)0x88760232,
        (HRESULT)0x88760233,
        (HRESULT)0x88760234,
        (HRESULT)0x88760235,
        (HRESULT)0x88760236,
        (HRESULT)0x88760237,
        (HRESULT)0x88760238,
        (HRESULT)0x88760239,
        (HRESULT)0x8876023a,
        (HRESULT)0x8876023b,
        (HRESULT)0x8876023c,
        (HRESULT)0x8876023d,
        (HRESULT)0x8876023e,
        (HRESULT)0x8876023f,
        (HRESULT)0x88760240,
        (HRESULT)0x88760241,
        (HRESULT)0x88760242,
        (HRESULT)0x88760243,
        (HRESULT)0x88760244,
        (HRESULT)0x88760245,
        (HRESULT)0x88760246,
        (HRESULT)0x88760247,
        (HRESULT)0x88760248,
        (HRESULT)0x88760249,
        (HRESULT)0x8876024a,
        (HRESULT)0x8876024b,
        (HRESULT)0x8876024c,
        (HRESULT)0x8876024d,
        (HRESULT)0x887602bc,
        (HRESULT)0x887602bd,
        (HRESULT)0x887602c6,
        (HRESULT)0x887602c7,
        (HRESULT)0x887602c8,
        (HRESULT)0x887602c9,
        (HRESULT)0x887602ca,
        (HRESULT)0x887602cb,
        (HRESULT)0x887602cc,
        (HRESULT)0x887602cd,
        (HRESULT)0x887602d0,
        (HRESULT)0x887602d1,
        (HRESULT)0x887602d2,
        (HRESULT)0x887602d3,
        (HRESULT)0x887602d4,
        (HRESULT)0x887602d5,
        (HRESULT)0x887602d7,
        (HRESULT)0x887602d8,
        (HRESULT)0x887602da,
        (HRESULT)0x887602db,
        (HRESULT)0x887602dc,
        (HRESULT)0x887602de,
        (HRESULT)0x887602e4,
        (HRESULT)0x887602e5,
        (HRESULT)0x887602e6,
        (HRESULT)0x887602ee,
        (HRESULT)0x8876030d,
        (HRESULT)0x8876030e,
        (HRESULT)0x8876030f,
        (HRESULT)0x88760310,
        (HRESULT)0x88760311,
        (HRESULT)0x88760312,
        (HRESULT)0x88760313,
        (HRESULT)0x88760314,
        (HRESULT)0x88760315,
        (HRESULT)0x88760316,
        (HRESULT)0x88760317,
        (HRESULT)0x88760318,
        (HRESULT)0x88760319
    };

    HRESULT hr;
    if (st.range(0, 1) == 0) {
        uint32_t count = (uint32_t)(sizeof(s_knownErrors) / sizeof(s_knownErrors[0]));
        hr = s_knownErrors[st.range(0, count - 1)];
    } else {
        hr = (HRESULT)st.rand();
    }

    st.ret(st.call<Fn>(hr));
}

// Types for the D3D driver-enum test. D3DAppDeviceDesc: ONE definition in
// ../game/shared_structs.h (H2, session 186). 0x00423590 asm: REP STOSD 0x54
// dwords zeroes the 0x150 entry, REP MOVSD 0x33 dwords copies the desc block
// at +0x60.


// D3DApp_EnumDeviceCallback (0x00423590, stdcall, RET 0x18): fills the
// D3DAppDriverInfo entry at 0x005fd4a8 + g_NumDrivers*0x150, may set
// g_RGBDriver, always increments g_NumDrivers; returns 1 while count != 5.
// Slot map (verified against the asm this session):
//   a1 GUID, a2 -> acAbout, a3 -> acName, a4 = HW caps, a5 = HEL caps,
//   a6 = context (never read). Writes go to .data and are compared wholesale.
RE_SELFTEST(0x00423590, "D3DApp_EnumDeviceCallback", 300)
{
    typedef HRESULT (__stdcall *Fn)(GUID *, char *, char *, D3DAppDeviceDesc *, D3DAppDeviceDesc *, void *);

    GUID *guid = (GUID *)st.buf(0, sizeof(GUID));
    st.fill(guid, sizeof(GUID));
    // 50% chance to match the RGB device GUID at 0x0053b890
    if (st.range(0, 1) == 0) {
        memcpy(guid, g_p_53b890, sizeof(GUID));
    }

    char *desc = (char *)st.buf(1, 64);
    st.fill(desc, 64);
    desc[st.range(0, 63)] = '\0';

    char *name = (char *)st.buf(2, 32);
    st.fill(name, 32);
    name[st.range(0, 31)] = '\0';

    D3DAppDeviceDesc *hwDesc = (D3DAppDeviceDesc *)st.buf(3, sizeof(D3DAppDeviceDesc));
    st.fill(hwDesc, sizeof(D3DAppDeviceDesc));
    hwDesc->dwSize = sizeof(D3DAppDeviceDesc);
    // 50% HW (dcmColorModel != 0), 50% HEL
    hwDesc->dcmColorModel = st.range(0, 1);

    D3DAppDeviceDesc *helDesc = (D3DAppDeviceDesc *)st.buf(4, sizeof(D3DAppDeviceDesc));
    st.fill(helDesc, sizeof(D3DAppDeviceDesc));
    helDesc->dwSize = sizeof(D3DAppDeviceDesc);
    helDesc->dcmColorModel = 0;

    g_NumDrivers_5fd49c = (int)st.range(0, 4);
    g_D3DAppAllowSW_5fe394 = (int)st.range(0, 1);
    g_IsPrimaryDDraw_5fe228 = (int)st.range(0, 1);
    static const int bpps[] = {8, 16, 24, 32};
    g_DesktopBPP_5fe370 = bpps[st.range(0, 3)];

    st.ret(st.call<Fn>(guid, desc, name, hwDesc, helDesc, nullptr));
}

// ---- NOT TESTABLE (I102 chunk 4, landed session 522, both asm-checked IN FULL) ----
// 0x00423b40 D3DApp_SetRenderState: needs the live IDirect3DDevice [0x005fd48c]
// and viewport [0x005fd494] COM chain (CreateExecuteBuffer/Lock/Unlock/SetData/
// BeginScene/Execute/EndScene/Release).
// 0x00424100 WinMain (P089f name "Stratosphere_WinMainCore"): Win32 process
// startup + message/frame loop (single-instance mutex, drive/dir/colour/swap
// checks with MessageBoxA, Peek/Translate/Dispatch pump, Win_CreateMainWindow
// 0x00424970). No deterministic boundary to drive without the game.

// ---- I102 chunk 5 (session 523, P089g/h/i/j) ----
// NOT TESTABLE: 0x00424970 Win_CreateMainWindow (Win32 window+class, Direct-
// Draw/Direct3D init, menu/resource loading, registry, directories);
// 0x00425180 Stratosphere_InitD3DAndClipper (device create + DDraw clipper
// COM chain); 0x00425360 Stratosphere_CreateD3DViewport (IDirect3D2/
// Device2/Viewport2 COM); 0x00425860/0x004258c0 SoftwareCursor_OnFront/
// BackBufferChanged (CRITICAL_SECTION + surface GetCaps/GetSurfaceDesc COM).

#include <d3d.h>

// 0x00425100 Stratosphere_BuildDisplayConfig (fastcall ECX=out ECX=D3DApp-
// CreateParams-sized 0x18 block, EDX=useDefault, plain RET): fills the mode/
// size/bpp/device-index fields from the video globals.
RE_SELFTEST(0x00425100, "Stratosphere_BuildDisplayConfig", 300)
{
    struct OutCfg { uint32_t mode; int32_t w, h, bpp, dev1, dev2; };
    typedef void (__attribute__((fastcall)) *Fn)(OutCfg *, int);

    OutCfg *cfg = (OutCfg *)st.buf(0, sizeof(OutCfg));
    st.fill(cfg, sizeof(OutCfg));

    g_FullscreenFlag = (int32_t)st.rand();   // g_FullscreenFlag
    g_Accel3DEnabled = (int32_t)st.rand();   // g_Accel3DEnabled
    g_DisplayModeSetting_5ef188 =
        (st.range(0, 1) ? (int32_t)st.range(0, 3) : (int32_t)st.rand()); // display-mode setting
    g_ViewportWidth_5749a8 = (int32_t)st.rand();   // g_ViewportWidth_5749a8
    g_ViewportHeight = (int32_t)st.rand();   // g_ViewportHeight
    g_TextureDepthBits = (int32_t)st.rand();   // g_TextureDepthBits

    int useDefault = (int)st.range(0, 1);
    st.call<Fn>(cfg, useDefault);
    (void)cfg;
}

// 0x00425510 Stratosphere_ReleaseD3DViewport (fastcall ECX=ppViewport, plain
// RET): releases *ppViewport through vtable +0x08 and NULLs the slot when
// non-NULL; always returns 1. Drives both NULL and stub-interface cases.
static ULONG __stdcall StubRelease(void *self)
{
    uint32_t *o = (uint32_t *)self;
    o[1] += 1;                                       // observed AddRef-side slot
    return o[2];
}

RE_SELFTEST(0x00425510, "Stratosphere_ReleaseD3DViewport", 100)
{
    typedef int (__attribute__((fastcall)) *Fn)(LPDIRECT3DVIEWPORT2 *);

    LPDIRECT3DVIEWPORT2 *ppVp =
        (LPDIRECT3DVIEWPORT2 *)st.buf(0, sizeof(LPDIRECT3DVIEWPORT2));
    uint32_t *fakeObj = (uint32_t *)st.buf(1, 16);
    void **fakeVtbl = (void **)st.buf(2, 16);
    st.fill(fakeObj, 16);
    st.fill(fakeVtbl, 16);

    fakeVtbl[2] = (void *)&StubRelease;              // +0x08 = IUnknown::Release slot
    fakeObj[0] = (uint32_t)(uintptr_t)fakeVtbl;

    *ppVp = st.range(0, 1) ? (LPDIRECT3DVIEWPORT2)fakeObj : NULL;
    st.ret(st.call<Fn>(ppVp));
}

// 0x00425ae0 Stratosphere_SetAppActiveFlag1 (fastcall ECX=value, plain RET):
// stores the value into the 0x00574b00 handler slot, returns 1.
RE_SELFTEST(0x00425ae0, "Stratosphere_SetAppActiveFlag1", 100)
{
    typedef int (__attribute__((fastcall)) *Fn)(uintptr_t);
    uintptr_t val = st.rand();
    st.ret(st.call<Fn>(val));
}

// ---------------------------------------------------------------------------
// I103 chunk 1 (M090_reply.txt, PREP P090a..P090e) - session 533
// ---------------------------------------------------------------------------


// Stratosphere_SetAppActiveFlag2 (0x00425af0, fastcall ECX=flag, plain RET):
// MOV [0x00574a7c],ECX; MOV EAX,1; RET - sibling of 0x00425ae0 above.
RE_SELFTEST(0x00425af0, "Stratosphere_SetAppActiveFlag2", 100)
{
    typedef int (__attribute__((fastcall)) *Fn)(int);
    *(int32_t *)&g_pKeyHandler_574a7c = (int32_t)st.rand();
    int flag = (int)st.rand();
    st.ret(st.call<Fn>(flag));
}

// 0x00425d80 Stratosphere_InitCommandLineMultiplayer is NOT TESTABLE:
// game-heap Mem_Alloc (0x00523420), the DirectPlay connection wizard
// (0x0041c150) and host-wait modal loop (0x0041c4f0), MessageBoxA on
// failure. Body asm-checked IN FULL this session instead (see
// d3dapp.cpp I103 section).
// 0x00426000 D3DApp_ApplyWindowStyle: USER32 imports SetRect /
// AdjustWindowRectEx / SetWindowLongA / SetWindowPos on g_hWnd - armed since
// M145-3 with a message-only window (see the gate block near 0x00425b00).
// Asm-checked IN FULL in session 378; matches RE_NOTES:1055.
// 0x004267f0 Stratosphere_ClearScreenBuffers is NOT TESTABLE: DDraw
// surface g_BackBuffer_5fe230 vtable +0x14 Blt plus the rebuilt
// D3D_Present 0x00425530 (COM + cursor manager). Asm-checked IN FULL.


// Stratosphere_PlayIntroFMVs (0x00425e70, fastcall ECX=this_ptr, plain RET):
// drives the movie-path formatting (exe sprintf 0x00528320 + inline strcat
// of "logo.fmv"/"intro.fmv") and, M145-3, the whole guard + OpenFile block:
// half the cases have g_bCutscenesEnabled_5b78cc != 0 AND g_dwCutscenesConfig_
// 544e90 != 0 (00425f05/00425f14) with a prefix under which NEITHER file exists,
// so both OpenFile(OF_EXIST) calls run (00425f2b-61, short-circuit OR) and the
// return-before-playback leg executes. Playback itself (0x00425f67-00425fe2:
// CSmackMoviePlayer ctor/InitDisplay/PlayMovieFile x2/Cleanup/Dtor) stays
// runtime-lane: game/fmv/logo.fmv + Intro.fmv exist, but PlayMovieFile is a
// frame loop bound to the clock and key polling - it would stall or time out
// the child and the two sides decode independently (heap + time divergence).
// The block writes no global on the OpenFile-fail leg, so the signal here is
// "the call completes identically on both sides"; no st.ret is meaningful.
RE_SELFTEST(0x00425e70, "Stratosphere_PlayIntroFMVs", 100)
{
    typedef void (__attribute__((fastcall)) *Fn)(void *);
    void *self = st.buf(0, 0x10);
    st.fill(self, 0x10);

    uint32_t openarm = st.index % 2;
    if (openarm == 0) {
        // g_szCdPrefix_5f0000: short lowercase prefix without '%' specifiers
        // (it is also the sprintf FORMAT string - a '%' would crash 1998 too).
        uint32_t len = st.range(0, 16);
        for (uint32_t i = 0; i < len; ++i) {
            g_szCdPrefix_5f0000[i] = (char)st.range('a', 'z');
        }
        g_szCdPrefix_5f0000[len] = '\0';
        // Force at least one flag to 0: OpenFile never entered (early-out leg).
        if (st.range(0, 1) == 0) {
            g_bCutscenesEnabled_5b78cc = 0;
            g_dwCutscenesConfig_544e90 = (int32_t)st.rand();
        } else {
            g_bCutscenesEnabled_5b78cc = (uint8_t)st.range(1, 255);
            g_dwCutscenesConfig_544e90 = 0;
        }
    } else {
        // Guards both set, prefix names a non-existent directory relative to
        // the child's CWD: OpenFile OF_EXIST returns HFILE_ERROR for both
        // "<prefix>logo.fmv" and "<prefix>intro.fmv".
        const char *pfx = "st_missing_00425e70\\";
        memcpy(g_szCdPrefix_5f0000, pfx, 20);       // 19 chars + NUL
        g_bCutscenesEnabled_5b78cc = (uint8_t)st.range(1, 255);
        g_dwCutscenesConfig_544e90 = (int32_t)st.range(1, 3);
    }

    st.call<Fn>(self);
}

#include "../game/vfs.h"
#include <stdarg.h>

static int __attribute__((thiscall)) st_MockVprintf(CVirtualFile *self, const char *fmt, va_list args)
{
    int a0 = va_arg(args, int);
    int a1 = va_arg(args, int);
    return (int)((uintptr_t)self ^ (uintptr_t)fmt ^ (uint32_t)a0 ^ ((uint32_t)a1 << 1));
}

// VFile_PrintfFormatted (0x00426940, cdecl (pFile, fmt, ...), plain RET):
// forwards (pFile, fmt, va_list) to vtable[5] (+0x14) and passes the return
// value to VFS_NotifyWrite (0x004de2c0, fastcall ECX=pFile EDX=res);
// returns the same value.
RE_SELFTEST(0x00426940, "VFile_PrintfFormatted", 200)
{
    typedef int (__cdecl *Fn)(CVirtualFile *, const char *, int, int);
    CVirtualFile *f = (CVirtualFile *)st.buf(0, 0x40);
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    char *fmt = (char *)st.buf(2, 0x10);
    st.fill(f, 0x40);
    st.fill(vtbl, 0x20);
    st.fill(fmt, 0x10);
    fmt[0x0f] = 0;
    vtbl[5] = (uintptr_t)&st_MockVprintf;
    f->vtable = (CVirtualFileVtbl *)vtbl;
    int a0 = (int)st.rand();
    int a1 = (int)st.rand();
    st.ret(st.call<Fn>(f, fmt, a0, a1));
}

// CBaseObject_ScalarDeletingDtor (0x00427430, thiscall ECX=self, flags pushed,
// RET 4): CALL 0x00403f60 (NullSub, bare RET), TEST byte [ESP+8],1 (0042743f);
// M145-3: flags stay RANDOM (0x0042743f TEST -> 00427442 JZ), so about half the
// cases take the free leg 00427445 (PUSH self / CALL Mem_Free 0x00523220 / ADD
// ESP,4) - there `self` must be a block the 1998 allocator owns: crt_malloc'ed
// and freed inside the same run (0x004e24f0 sprite rule, st_cursor.cpp:204),
// with the SmartHeap control block ignored (Q52). The bit-0-cleared leg keeps
// the st.buf self and now compares EAX == self (the old raw st.ret of a heap
// address was the reason the free leg had been dodged; 0x00405950 pattern).
RE_SELFTEST(0x00427430, "CBaseObject_ScalarDeletingDtor", 100)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint8_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    uint8_t flags = (uint8_t)st.range(0, 255);    // bit 0 decides the free leg
    if (flags & 1) {
        void *self = crt_malloc(0x10);            // freed BY THE BODY via 0x00523220
        st.ret(self != NULL);                     // heap value only as bool
        if (self) st.call<Fn>(self, flags);
    } else {
        uint8_t *self = (uint8_t *)st.buf(0, 0x10);
        st.fill(self, 0x10);
        st.ret(st.call<Fn>(self, flags) == (void *)self);  // EAX = thisPtr
    }
}

// Vec3_Normalize (0x00427490, thiscall ECX=v, RET 0; projectile.h:124
// convention): normalises the 3-float vector in place unless every component
// is zero-or-NaN, and returns v (P090g, session 535).
RE_SELFTEST(0x00427490, "Vec3_Normalize", 300)
{
    typedef float *(__attribute__((thiscall)) *Fn)(float *);
    float *v = (float *)st.buf(0, 3 * sizeof(float));
    if (st.range(0, 7) == 0) {
        v[0] = 0.0f;
        v[1] = 0.0f;
        v[2] = 0.0f;
    } else {
        for (int i = 0; i < 3; ++i) {
            v[i] = ((int32_t)st.range(0, 200000) - 100000) * 0.001f;
        }
        if (st.range(0, 3) == 0) {
            v[st.range(0, 2)] = 0.0f;
        }
    }
    st.ret(st.call<Fn>(v));
}

// Vec3_CrossProduct (0x00427520, fastcall ECX=out, EDX=a, stack=b, RET 4):
// *out = a x b, returns out (P090g, session 535).
RE_SELFTEST(0x00427520, "Vec3_CrossProduct", 300)
{
    typedef float *(__attribute__((fastcall)) *Fn)(float *, int, const float *);
    float *out = (float *)st.buf(0, 3 * sizeof(float));
    float *a = (float *)st.buf(1, 3 * sizeof(float));
    float *b = (float *)st.buf(2, 3 * sizeof(float));
    for (int i = 0; i < 3; ++i) {
        a[i] = ((int32_t)st.range(0, 200000) - 100000) * 0.001f;
        b[i] = ((int32_t)st.range(0, 200000) - 100000) * 0.001f;
    }
    st.ret(st.call<Fn>(out, (int)(uintptr_t)a, b));
}

// SoftwareCursor_InitAndLoadCursors (0x00427950) is NOT TESTABLE: it calls
// Win32 SetCursor/SetRect/Enter/LeaveCriticalSection, the heap
// Mem_Alloc/Mem_Free, DirectInput + worker-thread init (0x004e1c20) and the
// DirectDraw vtable GetCaps (P090h; checked against the asm instead).

// Mat4_Multiply (0x00427560, fastcall ECX=out, EDX=a, stack=b, RET 4):
// *out = *a * *b via stack copies, so out may alias a or b (P090g, session 535).
RE_SELFTEST(0x00427560, "Mat4_Multiply", 300)
{
    typedef void (__attribute__((fastcall)) *Fn)(float *, const float *, const float *);
    float *out = (float *)st.buf(0, 16 * sizeof(float));
    float *a = (float *)st.buf(1, 16 * sizeof(float));
    float *b = (float *)st.buf(2, 16 * sizeof(float));
    for (int i = 0; i < 16; ++i) {
        out[i] = ((int32_t)st.range(0, 20000) - 10000) * 0.01f;
        a[i] = ((int32_t)st.range(0, 20000) - 10000) * 0.01f;
        b[i] = ((int32_t)st.range(0, 20000) - 10000) * 0.01f;
    }
    uint32_t aliasMode = st.range(0, 3);
    const float *argA = (aliasMode == 1) ? out : a;
    const float *argB = (aliasMode == 2) ? out : b;
    st.call<Fn>(out, argA, argB);
}

// ============================================================================
// I104 chunk 1 (P091a_prep, session 538): the six self-testable cursor-region
// helpers 0x00428120..0x00428260. 0x00428070 CSoftwareCursorFrame_BltToSurface
// and 0x00428320 SoftwareCursor_Destroy are NOT TESTABLE (DirectDraw surface COM
// vtable + restore helper 0x00421f50; CRITICAL_SECTION + heap teardown) and were
// checked against the FULL asm of each instead.
// ============================================================================

// Rect_OffsetToLocal (0x00428120, __stdcall(pSrc, dx, dy, pDst), RET 0x10;
// ECX unused): dst = src - (dx,dy); pDst may alias pSrc.
RE_SELFTEST(0x00428120, "Rect_OffsetToLocal", 300)
{
    typedef void (__stdcall *Fn)(const RECT *, int32_t, int32_t, RECT *);
    RECT *src = (RECT *)st.buf(0, sizeof(RECT));
    RECT *dst = (RECT *)st.buf(1, sizeof(RECT));
    st.fill(src, sizeof(RECT));
    st.fill(dst, sizeof(RECT));
    int32_t dx = (int32_t)st.rand();
    int32_t dy = (int32_t)st.rand();
    if (st.range(0, 3) == 0) {
        st.call<Fn>(src, dx, dy, src);
    } else {
        st.call<Fn>(src, dx, dy, dst);
    }
}

// Rect_Intersect (0x00428160, __stdcall(pR1, pR2, pOut), RET 0xc): 1 plus the
// clamped intersection in *pOut when they overlap, 0 leaves *pOut unchanged.
RE_SELFTEST(0x00428160, "Rect_Intersect", 500)
{
    typedef int32_t (__stdcall *Fn)(const RECT *, const RECT *, RECT *);
    RECT *r1 = (RECT *)st.buf(0, sizeof(RECT));
    RECT *r2 = (RECT *)st.buf(1, sizeof(RECT));
    RECT *dst = (RECT *)st.buf(2, sizeof(RECT));
    st.fill(dst, sizeof(RECT));
    if (st.range(0, 1)) {
        // mostly-overlapping small rects (touching edges included)
        r1->left = (int32_t)st.range(0, 200) - 50;
        r1->right = r1->left + (int32_t)st.range(0, 100);
        r1->top = (int32_t)st.range(0, 200) - 50;
        r1->bottom = r1->top + (int32_t)st.range(0, 100);
        r2->left = (int32_t)st.range(0, 200) - 50;
        r2->right = r2->left + (int32_t)st.range(0, 100);
        r2->top = (int32_t)st.range(0, 200) - 50;
        r2->bottom = r2->top + (int32_t)st.range(0, 100);
    } else {
        st.fill(r1, sizeof(RECT));
        st.fill(r2, sizeof(RECT));
    }
    st.ret(st.call<Fn>(r1, r2, dst));   // *dst itself is an st.buf slot: compared byte-for-byte
}

// CSoftwareCursorManager_ClampPosition (0x004281e0, thiscall ECX=self, RET 0):
// nFixedX (+0x70) -> [0, +0x120], nFixedY (+0x74) -> [0, +0x124].
RE_SELFTEST(0x004281e0, "CSoftwareCursorManager_ClampPosition", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x178);
    st.fill(self, 0x178);
    if (st.range(0, 1)) {
        *(int32_t *)(self + 0x120) = (int32_t)st.range(0, 1000);
        *(int32_t *)(self + 0x124) = (int32_t)st.range(0, 1000);
        *(int32_t *)(self + 0x70) = (int32_t)st.range(0, 1500) - 250;
        *(int32_t *)(self + 0x74) = (int32_t)st.range(0, 1500) - 250;
    }
    st.call<Fn>(self);
}

// CSoftwareCursorManager_FixedToPixel (0x00428220, thiscall ECX=self + one
// pushed arg, RET 4): shift (+0x4c) < 0 -> SHL(-shift), > 0 -> SAR(shift).
RE_SELFTEST(0x00428220, "CSoftwareCursorManager_FixedToPixel", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, int32_t);
    uint8_t *self = (uint8_t *)st.buf(0, 0x178);
    st.fill(self, 0x178);
    *(int32_t *)(self + 0x4c) = (int32_t)st.range(0, 62) - 31;
    int32_t val = (int32_t)st.rand();
    st.ret(st.call<Fn>(self, val));
}

// CSoftwareCursorManager_PixelToFixed (0x00428240, thiscall, RET 4): shift < 0
// -> val >> (-shift), shift > 0 -> val << shift (inverse of 0x00428220).
RE_SELFTEST(0x00428240, "CSoftwareCursorManager_PixelToFixed", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, int32_t);
    uint8_t *self = (uint8_t *)st.buf(0, 0x178);
    st.fill(self, 0x178);
    *(int32_t *)(self + 0x4c) = (int32_t)st.range(0, 62) - 31;
    int32_t val = (int32_t)st.rand();
    st.ret(st.call<Fn>(self, val));
}

// Sink for the move callback: written identically by original and rebuild.
static void __attribute__((fastcall)) st_DummyMoveCallback(int32_t msg, void *pEvent)
{
    int32_t *ev = (int32_t *)pEvent;
    *(int32_t *)&g_pCursorSpriteDefault_5b78d4 = msg ^ ev[0] ^ (ev[1] << 1) ^ ev[2] ^ (uint32_t)ev[3] ^ (uint32_t)ev[4];
}

// CSoftwareCursorManager_SyncSharedPosition (0x00428260, thiscall ECX=self,
// RET 0): scale nFixedX/Y (+0x70/+0x74) by shift (+0x4c), call +0x174 with
// msg 0x200 + stack event (x,y,[+0x00],0,0), InterlockedExchange into +0x80/
// +0x84 when set.
RE_SELFTEST(0x00428260, "CSoftwareCursorManager_SyncSharedPosition", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x178);
    LONG *shared = (LONG *)st.buf(1, 2 * sizeof(LONG));
    st.fill(self, 0x178);
    st.fill(shared, 2 * sizeof(LONG));
    *(int32_t *)(self + 0x4c) = (int32_t)st.range(0, 62) - 31;
    *(LONG **)(self + 0x80) = st.range(0, 1) ? &shared[0] : NULL;
    *(LONG **)(self + 0x84) = st.range(0, 1) ? &shared[1] : NULL;
    *(void **)(self + 0x174) = st.range(0, 1) ? (void *)&st_DummyMoveCallback : NULL;
    st.call<Fn>(self);
    // self and shared are st.buf slots (auto-compared); the callback sink global is not.
    st.ret(g_pCursorSpriteDefault_5b78d4);
}

// CSoftwareCursorManager_GetPixelPosition (0x004284d0, thiscall ECX=self,
// stack=pOutPt, RET 4): reads nCoordShift (+0x4c), nFixedX (+0x70), nFixedY
// (+0x74) and writes the shifted pixel coords to *pOutPt. (P091b chunk 2.)
RE_SELFTEST(0x004284d0, "CSoftwareCursorManager_GetPixelPosition", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, POINT *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x80);
    st.fill(self, 0x80);
    POINT *pt = (POINT *)st.buf(1, sizeof(POINT));
    st.fill(pt, sizeof(POINT));
    *(int32_t *)(self + 0x4c) = (int32_t)st.range(0, 30) - 15;
    st.call<Fn>(self, pt);
}

// Mock Release for the 0x004e24f0 sprite-surface leg (004e250b-0e: MOV ECX,[EAX]
// / PUSH EAX / CALL [ECX + 0x8] -> thiscall with the object PUSHED, RET 4, same
// shape as st_cursor.cpp Stub_cRel). Counts in a DLL static re-pinned by the
// body per side (st_cursor Stub_blt6 precedent), so "the callee really ran" is
// a compared value.
static uint32_t g_st1453_relCalls;
static uint32_t __attribute__((stdcall)) st1453_rel_stub(void *obj)
{ (void)obj; g_st1453_relCalls++; return 1; }

// SoftwareCursor_ReleaseStandardHandles (0x00428510, cdecl, RET 0; asm THIS
// session 00428510-80): four guard blocks, each `MOV ECX,[0x00574be0] / PUSH
// slot / CALL 0x004e24f0` then MOV slot, 0 (00428528 etc). M145-3 arms the
// non-NULL legs: manager = st.buf with +0x5c (active sprite) NULL so the
// 0x004e2530 path is skipped (004e24f9 JNZ), four sprites crt_malloc'ed and
// freed by the callee inside the same run (st_cursor.cpp:204 rule), one with
// the mock surface above ([sprite+0] = relObj, 004e2505-0e), the rest with
// [sprite+0] NULL (004e2509 JZ). The four .bss globals are auto-compared
// (writeback NULL) and st1453_rel_pins the callee ran. Half the cases keep the
// old all-NULL guard arms.
RE_SELFTEST(0x00428510, "SoftwareCursor_ReleaseStandardHandles", 50)
{
    typedef void (__cdecl *Fn)(void);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control (Q52)
    g_st1453_relCalls = 0;
    if (st.index % 2 == 0) {                      // all-NULL guard legs (kept)
        g_pCursorSpriteDefault_5b78d4 = NULL;
        g_pCursorSpriteStyle1_5bbe60 = NULL;
        g_pCursorSpriteStyle2_5b89c4 = NULL;
        g_pCursorSpriteStyle3_5b7cf4 = NULL;
        g_pSoftwareCursorManager = NULL;
        st.call<Fn>();
        st.ret(g_st1453_relCalls);
        return;
    }
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x160);
    st.fill(mgr, 0x160);
    *(uint32_t *)(mgr + 0x5c) = 0;                // no active sprite (004e24f9)
    g_pSoftwareCursorManager = (CSoftwareCursorManager *)mgr;
    uint32_t *relObj = (uint32_t *)st.buf(1, 8);
    uint32_t *relVt = (uint32_t *)st.buf(2, 0x28);
    relVt[0x08 / 4] = (uint32_t)(uintptr_t)&st1453_rel_stub;
    relObj[0] = (uint32_t)(uintptr_t)relVt;
    void *sp[4];
    bool ok = true;
    for (int i = 0; i < 4; ++i) { sp[i] = crt_malloc(8); ok = ok && sp[i] != NULL; }
    st.ret(ok);                                   // heap values as bool only
    if (!ok) {
        g_pCursorSpriteDefault_5b78d4 = NULL;
        g_pCursorSpriteStyle1_5bbe60 = NULL;
        g_pCursorSpriteStyle2_5b89c4 = NULL;
        g_pCursorSpriteStyle3_5b7cf4 = NULL;
        st.call<Fn>();
        return;
    }
    *(uint32_t *)sp[0] = 0;
    *(uint32_t *)sp[1] = (uint32_t)(uintptr_t)relObj;   // mock surface -> Release leg
    *(uint32_t *)sp[2] = 0;
    *(uint32_t *)sp[3] = 0;
    g_pCursorSpriteDefault_5b78d4 = sp[0];
    g_pCursorSpriteStyle1_5bbe60 = sp[1];
    g_pCursorSpriteStyle2_5b89c4 = sp[2];
    g_pCursorSpriteStyle3_5b7cf4 = sp[3];
    st.call<Fn>();
    // sprites freed by the callee; st1453_rel_stub ran exactly once (only sp[1]
    // had a surface); the four slots are NULL (writebacks at 00428528/43/5e/79)
    st.ret(g_st1453_relCalls);
    st.ret(*(uint32_t *)(uintptr_t)0x005b78d4 == 0 && *(uint32_t *)(uintptr_t)0x005bbe60 == 0 &&
           *(uint32_t *)(uintptr_t)0x005b89c4 == 0 && *(uint32_t *)(uintptr_t)0x005b7cf4 == 0);
}

// LoadingProgressBar_ComputeTotal (0x00428590, fastcall ECX, EDX, stack flags,
// RET 8): pure arithmetic heuristic (EDX + ECX*10, +200/+1000). The original
// epilogue RET 0x8 double-pops against this caller-cleanup typedef (8-byte ESP
// drift, no memory writes); harmless for the EAX comparison and the frame the
// body leaves, and the rebuilt hook is caller-cleanup on purpose.
RE_SELFTEST(0x00428590, "LoadingProgressBar_ComputeTotal", 300)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t, int32_t, int32_t, int32_t);
    int32_t a = (int32_t)st.rand();
    int32_t b = (int32_t)st.rand();
    int32_t flag1 = st.range(0, 1) ? (int32_t)st.rand() : 0;
    int32_t flag2 = st.range(0, 1) ? (int32_t)st.rand() : 0;
    st.ret(st.call<Fn>(a, b, flag1, flag2));
}

// KeyboardHook_LowLevelProc (0x00428750, stdcall code, wParam, lParam, RET 0xc):
// M145-3 arms ALL legs: the three BLOCK paths (return 1 without CallNextHookEx:
// Alt+Tab, Alt+Esc with lParam bit29, Ctrl+Esc with g_bCtrlKeyDown != 0), the
// VK_CONTROL state store 00428782-93 (wParam 0x11: g_bCtrlKeyDown = 1 with
// lParam bit31 CLEAR, 0 with bit31 set - Ghidra `= (param_3 & 0x80000000) == 0`,
// observable via the .bss global and st.ret), and BOTH CallNextHookEx legs
// (code < 0 at 00428754/59, fall-through at 004287c7) with g_hKeyboardHook
// [0x00574bec] pinned NULL: modern user32 ignores the handle and an empty chain
// returns 0 without touching lParam (same call on both sides, deterministic).
RE_SELFTEST(0x00428750, "KeyboardHook_LowLevelProc", 200)
{
    typedef LRESULT (__stdcall *Fn)(int, WPARAM, LPARAM);
    g_hKeyboardHook = NULL;                            // 0x00428750 reads [0x00574bec]
    int code = (int)st.range(0, 10);                   // >= 0 below; mode 5 makes it < 0
    uint32_t mode = st.range(0, 5);
    LPARAM kbd = (LPARAM)(uintptr_t)st.buf(0, 0x1c);   // KBDLLHOOKSTRUCT stand-in for the CNE legs
    WPARAM wParam;
    LPARAM lParam;
    if (mode == 0) {
        wParam = VK_TAB;                                  // Alt+Tab
        lParam = (LPARAM)(st.rand() | 0x20000000U);
        g_bCtrlKeyDown = (int32_t)st.range(0, 1);
    } else if (mode == 1) {
        wParam = VK_ESCAPE;                               // Alt+Esc
        lParam = (LPARAM)(st.rand() | 0x20000000U);
        g_bCtrlKeyDown = (int32_t)st.range(0, 1);
    } else if (mode == 2) {
        wParam = VK_ESCAPE;                               // Ctrl+Esc
        lParam = (LPARAM)(st.rand() & ~0x20000000U);
        g_bCtrlKeyDown = (int32_t)st.range(1, 100);
    } else if (mode == 3) {                               // VK_CONTROL transition
        wParam = VK_CONTROL;
        lParam = (st.range(0, 1) ? (LPARAM)0x80000000LL : (LPARAM)0) | (LPARAM)st.rand();
        g_bCtrlKeyDown = (int32_t)st.range(0, 1);
    } else if (mode == 4) {                               // ordinary key -> CNE
        wParam = (WPARAM)'A';
        lParam = kbd;                                     // CallNextHookEx gets the record
        g_bCtrlKeyDown = (int32_t)st.range(0, 2);
    } else {                                              // code < 0 -> early CNE
        code = -1 - (int)st.range(0, 4);
        wParam = (WPARAM)st.range(0, 255);
        lParam = kbd;
        g_bCtrlKeyDown = (int32_t)st.range(0, 2);
    }
    st.ret(st.call<Fn>(code, wParam, lParam));
    st.ret(g_bCtrlKeyDown);
}

// BlackBackdropWindow_ShowFullscreen (0x00428880, fastcall ECX=hFocusWnd,
// EDX=bShow, RET 0). Guard arms (0/1, kept from t3_s0272): g_hBlackBackdropWnd
// (0x00574bf0) NULL with random bShow, or non-NULL with bShow == 0 - both return
// 1 with no Win32 call (0x00428886 TEST EAX,EAX / 0x0042888c TEST EDX,EDX ->
// JZ 0x004288ce).
// M145-4 arms the MAIN BODY 0x00428890-0x004288cd: SetWindowPos [0x006006b0] twice
// with HWND_TOPMOST (-1), x=y=0, w=h=0x800 and flags 0x10 (SWP_NOACTIVATE, 00428897)
// then 0x40 (SWP_SHOWWINDOW, 004288b1), then SetFocus [0x006006a8] with the value the
// entry had in ECX (00428888 MOV EDI,ECX, 004288c6 PUSH EDI).
//  * arm 2: a REAL message-only window (HWND_MESSAGE parent, the 0x00426000 precedent
//    at line 6985). Probe THIS session: the two SetWindowPos calls are REJECTED by
//    user32 for a message-only window (GetWindowRect stays at the created 4,4 and
//    neither WS_EX_TOPMOST nor WS_VISIBLE appears), while SetFocus works
//    (GetFocus() == that handle) - so this arm proves the SetFocus leg and runs the
//    SetWindowPos legs unobservably.
//  * arm 3: a REAL top-level popup made invisible the other way: WS_EX_LAYERED with
//    SetLayeredWindowAttributes(alpha = 0) plus WS_EX_TRANSPARENT (click-through) and
//    WS_EX_TOOLWINDOW (no alt-tab entry), created at -32000,-32000. Probe THIS session
//    (removed; grep S588-PROBE): here SetWindowPos SUCCEEDS - GetWindowRect reads back
//    0,0,0x800,0x800 and GWL_STYLE gains WS_VISIBLE (0x10000000), which only the second
//    call's flag 0x40 can do - and GetFocus() == the handle. GWL_EXSTYLE stays without
//    WS_EX_TOPMOST (user32 refused the z-order change for this window, so that one
//    argument is not observable). An alpha-0 window paints nothing on the desktop.
//  * arm 4: same shape with an invalid handle (0x0000abcd): user32 rejects it, no write.
// The handle is process-local, so g_hBlackBackdropWnd is reset to NULL before the
// buffers compare (st_d3dapp.cpp:6996 rule) and the window is destroyed in the body.
RE_SELFTEST(0x00428880, "BlackBackdropWindow_ShowFullscreen", 100)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(HWND, int32_t);
    uint32_t arm = st.index % 5;
    HWND hFocus = NULL, hWnd = NULL;
    int32_t bShow;
    if (arm == 0) {                                   // guard: window NULL
        hFocus = (HWND)(uintptr_t)st.rand();
        g_hBlackBackdropWnd = NULL;
        bShow = (int32_t)st.rand();
    } else if (arm == 1) {                            // guard: bShow == 0
        hFocus = (HWND)(uintptr_t)st.rand();
        g_hBlackBackdropWnd = (HWND)(uintptr_t)st.rand();
        bShow = 0;
    } else if (arm == 2 || arm == 3) {                // main body, real window
        if (arm == 2) {
            hWnd = CreateWindowExA(0, "STATIC", NULL, 0, 4, 4, 8, 8,
                                   HWND_MESSAGE, NULL, NULL, NULL);
        } else {
            hWnd = CreateWindowExA(0x80000 /*LAYERED*/ | 0x20 /*TRANSPARENT*/
                                     | 0x80 /*TOOLWINDOW*/,
                                   "STATIC", NULL, 0x80000000u /*WS_POPUP*/,
                                   -32000, -32000, 8, 8, NULL, NULL, NULL, NULL);
            if (hWnd) SetLayeredWindowAttributes(hWnd, 0, 0, 0x2 /*LWA_ALPHA*/);
        }
        if (hWnd) {
            g_hBlackBackdropWnd = hWnd;
            hFocus = hWnd;
        }
        bShow = (int32_t)st.range(1, 3);
        if (!hWnd) { g_hBlackBackdropWnd = NULL; bShow = (int32_t)st.rand(); }
    } else {                                          // main body, invalid handle
        g_hBlackBackdropWnd = (HWND)(uintptr_t)0x0000abcd;
        hFocus = (HWND)(uintptr_t)0x0000abcd;
        bShow = (int32_t)st.range(1, 3);
    }
    st.ret(st.call<Fn>(hFocus, bShow));
    if (hWnd) {                                        // the main body ran
        st.ret(GetWindowLongA(hWnd, -0x10));           // GWL_STYLE: 0x10000000 = WS_VISIBLE
        st.ret(GetWindowLongA(hWnd, -0x14));           // GWL_EXSTYLE: 0x8 = WS_EX_TOPMOST
        RECT rc = {0, 0, 0, 0};                        // zero-init: a failed GetWindowRect
        GetWindowRect(hWnd, &rc);                      // must not read uninitialised stack
        st.ret(rc.left); st.ret(rc.top); st.ret(rc.right); st.ret(rc.bottom);
        st.ret((LONG)(GetFocus() == hWnd));            // SetFocus took the ECX handle
        ShowWindow(hWnd, 0 /*SW_HIDE*/);
    }
    g_hBlackBackdropWnd = NULL;                        // process-local handle
    if (hWnd) DestroyWindow(hWnd);
}

// ===========================================================================
// I104 chunk 3 (P091c): D3DApp reset/callbacks + driver pick + mode filter
// ===========================================================================

typedef int32_t (__attribute__((fastcall)) *StDestroyCallbackFn)(void *ctx);
typedef int32_t (__stdcall *StInitCallbackFn)(void *pGuid, void *ctx);

static int32_t __attribute__((fastcall)) st_DummyDestroyCb(void *ctx)
{
    return (int32_t)(uintptr_t)ctx ^ 0x13579bdf;
}

// __stdcall: the ORIGINAL 0x00428a33 does CALL EAX + POP ESI with no ADD ESP,8
// (asm this session) -> the callback must pop its 8 bytes itself.
static int32_t __stdcall st_DummyInitCb(void *pGuid, void *ctx)
{
    return (int32_t)((uintptr_t)pGuid + (uintptr_t)ctx);
}
// The real callback (0x004252d0) also consumes ECX/EDX (width/height for 0x00425360):
// fold them into the result so a body that drops them fails.
static int32_t __attribute__((fastcall)) st_DummyInitCbRegs(int32_t ecx, int32_t edx, void *pGuid, void *ctx)
{
    return (int32_t)((uintptr_t)pGuid + (uintptr_t)ctx) ^ (ecx * 31) ^ (edx * 1009);
}

// D3DApp_ResetGlobals (0x00428970, __cdecl(void), RET 0): fills the three zero
// blocks + all scalar globals, calls, .data/.bss auto-compares.
RE_SELFTEST(0x00428970, "D3DApp_ResetGlobals", 100)
{
    typedef void (__cdecl *Fn)(void);
    st.fill(g_SystemPalette_5fcb80, 0x400);
    st.fill(g_SavedSystemPalette, 0x400);
    st.fill(((void *)(uintptr_t)&g_D3DAppErrorBuf), 0x100);
    *(uint32_t *)&g_DDClipper = st.rand();
    *(uint32_t *)&g_pDDPalette_574984 = st.rand();
    g_IsPalettizedMode = st.rand();
    g_PaletteAttached = st.rand();
    g_InModeSwitch = st.rand();
    g_DDResult = st.rand();
    *(uint32_t *)&g_D3DAppDestroyCallback = st.rand();
    *(uint32_t *)&g_D3DAppDestroyContext = st.rand();
    *(uint32_t *)&g_D3DAppInitCallback = st.rand();
    *(uint32_t *)&g_D3DAppInitContext = st.rand();
    st.call<Fn>();
}

// D3DApp_InvokeDestroyCallback (0x004289e0, __cdecl(void), RET 0)
RE_SELFTEST(0x004289e0, "D3DApp_InvokeDestroyCallback", 200)
{
    typedef int32_t (__cdecl *Fn)(void);
    *(uint32_t *)&g_D3DAppDestroyCallback = st.range(0, 1) ? (uint32_t)(uintptr_t)&st_DummyDestroyCb : 0u;
    g_D3DAppCallbackDepth = (int32_t)st.range(0, 3);
    g_D3DAppDestroyContext = (void *)(uintptr_t)st.rand();
    st.ret(st.call<Fn>());
}

// D3DApp_InvokeInitCallback (0x00428a10, __fastcall(ECX width, EDX height) passed
// through to the callback, RET 0)
RE_SELFTEST(0x00428a10, "D3DApp_InvokeInitCallback", 200)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t, int32_t);
    uint32_t pick = st.range(0, 2);
    *(uint32_t *)&g_D3DAppInitCallback = pick == 0 ? 0u : pick == 1 ? (uint32_t)(uintptr_t)&st_DummyInitCb
                                                                  : (uint32_t)(uintptr_t)&st_DummyInitCbRegs;
    g_D3DAppCallbackDepth = (int32_t)st.range(0, 10);
    g_D3DAppInitContext = (void *)(uintptr_t)st.rand();
    st.ret(st.call<Fn>((int32_t)st.range(0, 2000), (int32_t)st.range(0, 2000)));
}

// D3DApp_PickDriver (0x00428a40, __fastcall(pOut ECX, depthMask EDX), RET 0).
// Driver fields randomized at the entry offsets P091c reads: +0x68 color-model
// byte, +0x94 depth mask, +0xd4 hardware flag, +0xe4 (+0x14C) the "textures"
// tie-break dword; numDrivers -1..4.
RE_SELFTEST(0x00428a40, "D3DApp_PickDriver", 400)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t *, uint32_t);
    int32_t *pOut = (int32_t *)st.buf(0, sizeof(int32_t));
    st.fill(pOut, sizeof(int32_t));

    int32_t numDrivers = (int32_t)st.range(0, 5) - 1; // -1..4
    g_NumDrivers_5fd49c = numDrivers;
    g_D3DAppForceHW = (int32_t)st.range(0, 1);
    g_bWindowedMode_574b44 = (int32_t)st.range(0, 1);

    for (int32_t i = 0; i < 4; i++) {
        uintptr_t base = 0x005fd510u + (uintptr_t)(i * 0x150);
        RE_GLOBAL(uint8_t, base) = (uint8_t)st.range(0, 3);
        RE_GLOBAL(uint32_t, base + 0x94) = st.range(0, 0x0f); // 0x005fd5a4
        RE_GLOBAL(int32_t, base + 0xd4) = (int32_t)st.range(0, 2); // 0x005fd5e4
        RE_GLOBAL(int32_t, base + 0xe4) = (int32_t)st.range(0, 1); // 0x005fd5f4
    }

    uint32_t depthMask = st.range(0, 0x0f);
    st.ret(st.call<Fn>(pOut, depthMask));
}

// D3DApp_FilterDisplayModes (0x00428b60, __fastcall(driverIdx ECX), RET 0) calls
// 0x00421b90 D3DApp_TotalVideoMemory, which calls IDirectDraw2::GetCaps. The
// game's original call (asm THIS session 0x00421bd0-dd): PUSH hel; PUSH hal;
// PUSH obj; CALL [ECX+0x2c] with ECX = the VTABLE (this is the 3rd stack arg,
// callee pops 12) -> a __stdcall fake COM object makes GetCaps succeed with a
// chosen dwVidMemTotal (DDCAPS +0x3c) instead of faulting on the NULL ptr.
static void *st_ddvtbl[12];              // slot 11 = +0x2c = GetCaps
static uint32_t st_fakeVidMemHal, st_fakeVidMemHel;
static uint32_t __stdcall st_FakeGetCaps(void *self, void *hal, void *hel)
{
    *(uint32_t *)((uint8_t *)hal + 0x3c) = st_fakeVidMemHal;   // DDCAPS_DX5.dwVidMemTotal
    *(uint32_t *)((uint8_t *)hel + 0x3c) = st_fakeVidMemHel;
    return 0;                                                  // DD_OK
}
RE_SELFTEST(0x00428b60, "D3DApp_FilterDisplayModes", 300)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t);
    st_ddvtbl[11] = (void *)&st_FakeGetCaps;
    uint32_t *ddobj = (uint32_t *)st.buf(1, 8);
    ddobj[0] = (uint32_t)(uintptr_t)st_ddvtbl;
    g_pSfcFactory_5fe224 = (void *)(uintptr_t)ddobj;  // g_pSfcFactory_5fe224
    st_fakeVidMemHal = st.range(0, 1) ? 0 : st.range(1, 0x400000);
    st_fakeVidMemHel = st.range(0, 0x400000);

    int32_t driverIdx = (int32_t)st.range(0, 3);
    uintptr_t drvBase = 0x005fd510u + (uintptr_t)(driverIdx * 0x150);
    RE_GLOBAL(uint32_t, drvBase + 0x94) = st.rand();               // 0x005fd5a4 driverDepths
    RE_GLOBAL(int32_t, drvBase + 0xd4) = (int32_t)st.range(0, 1);  // 0x005fd5e4 isHw

    int32_t numModes = (int32_t)st.range(0, 8);
    *(int32_t *)&g_ModeTable_5fe24c = numModes;   // dword 0 of the ModeTable block
    g_D3DAppCurModeIndex = (int32_t)st.range(0, 7);

    static const int32_t bpps[5] = { 8, 16, 24, 32, 15 };
    for (int32_t i = 0; i < 8; i++) {
        uintptr_t m = 0x005fe254u + (uintptr_t)(i * 0x10);
        RE_GLOBAL(int32_t, m + 0x00) = (int32_t)st.range(320, 1024);
        RE_GLOBAL(int32_t, m + 0x04) = (int32_t)st.range(200, 768);
        RE_GLOBAL(int32_t, m + 0x08) = bpps[st.range(0, 4)];
        RE_GLOBAL(int32_t, m + 0x0c) = (int32_t)st.rand();
    }

    st.ret(st.call<Fn>(driverIdx));
}

// ---- I105 chunk 1 (P092a + P092b), 0x00428c00..0x00429470 ----

// D3DApp_PickDisplayMode (0x00428c00, __fastcall(pOutMode ECX, dbdMask EDX,
// stack width/height/bpp), RET 0xc). Mode table = 16 x DisplayMode at
// 0x005fe254, count int at 0x005fe24c (tested -2..9). bpp 15 -> D3DApp_BPPToDBD
// returns -100 (bit fuzz); exact-match, 640x480x16-fallback and -100 paths all
// hit. (0x00429060 D3DApp_MergeRectLists and 0x00429400
// D3DApp_UpdateWindowDimensions are NOT TESTABLE - CRT heap / real HWND - and
// were ASM-CHECKED IN FULL in the src/game/d3dapp.cpp bodies instead.)
RE_SELFTEST(0x00428c00, "D3DApp_PickDisplayMode", 300)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t *, uint32_t, int32_t, int32_t, int32_t);
    int32_t *pOut = (int32_t *)st.buf(0, 4);
    st.fill(pOut, 4);

    int32_t numModes = (int32_t)st.range(0, 12) - 2;      // -2..9
    *(int32_t *)&g_ModeTable_5fe24c = numModes;   // dword 0 of the ModeTable block
    static const int32_t bpps[5] = { 8, 16, 24, 32, 15 };
    for (int32_t i = 0; i < 12; i++) {                    // table holds 16
        uintptr_t m = 0x005fe254u + (uintptr_t)(i * 0x10);
        if (st.range(0, 3) == 0) {
            RE_GLOBAL(int32_t, m + 0x00) = 640;
            RE_GLOBAL(int32_t, m + 0x04) = 480;
            RE_GLOBAL(int32_t, m + 0x08) = 16;
        } else {
            RE_GLOBAL(int32_t, m + 0x00) = st.range(0, 1) ? 800 : 1024;
            RE_GLOBAL(int32_t, m + 0x04) = st.range(0, 1) ? 600 : 768;
            RE_GLOBAL(int32_t, m + 0x08) = bpps[st.range(0, 4)];
        }
        RE_GLOBAL(int32_t, m + 0x0c) = (int32_t)st.rand();  // "refresh": not read
    }

    uint32_t dbdMask = (uint32_t)st.rand() & 0x0f00u;
    int32_t reqW, reqH, reqBpp;
    if (numModes > 0 && st.range(0, 1)) {                 // exact-match bias
        uintptr_t m = 0x005fe254u + (uintptr_t)(st.range(0, numModes - 1) * 0x10);
        reqW = RE_GLOBAL(int32_t, m + 0x00);
        reqH = RE_GLOBAL(int32_t, m + 0x04);
        reqBpp = RE_GLOBAL(int32_t, m + 0x08);
    } else {
        reqW = 640;
        reqH = 480;
        reqBpp = bpps[st.range(0, 4)];
    }
    st.ret(st.call<Fn>(pOut, dbdMask, reqW, reqH, reqBpp));
}

// D3DApp_VerifyDriverAndMode (0x00428ce0, __fastcall(pDriver ECX, pMode EDX,
// stack width/height/bpp), RET 0xc). Sentinels -25/-24. Depth masks use
// DDBD_8/16/24/32 = 0x800/0x400/0x200/0x100 (self-tested D3DApp_BPPToDBD).
// Driver table fields randomized like the 0x00428a40 test above (+0x68
// colorModel byte, +0xFC depths, +0x13C hw, +0x14C rgb) so the hooked
// D3DApp_PickDriver tie-breaks differ per case. g_NumDrivers = 0x005fd49c:
// the P092a prep wrote 0x005fe22c there - WRONG, that is g_PrimarySurface.
RE_SELFTEST(0x00428ce0, "D3DApp_VerifyDriverAndMode", 300)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t *, int32_t *, int32_t, int32_t, int32_t);
    int32_t *pDriver = (int32_t *)st.buf(0, 4);
    int32_t *pMode = (int32_t *)st.buf(1, 4);

    static const int32_t bpps[4] = { 8, 16, 24, 32 };
    static const uint32_t dbds[4] = { 0x800u, 0x400u, 0x200u, 0x100u };

    g_IsPrimaryDDraw_5fe228 = (int32_t)st.range(0, 1);   // g_IsPrimaryDDraw
    g_DesktopBPP_5fe370 = bpps[st.range(0, 3)];      // g_DesktopBPP

    int32_t numModes = (int32_t)st.range(1, 6);
    *(int32_t *)&g_ModeTable_5fe24c = numModes;   // dword 0 of the ModeTable block
    for (int32_t i = 0; i < numModes; i++) {
        uintptr_t m = 0x005fe254u + (uintptr_t)(i * 0x10);
        RE_GLOBAL(int32_t, m + 0x00) = (i == 0) ? 640 : 800;
        RE_GLOBAL(int32_t, m + 0x04) = (i == 0) ? 480 : 600;
        RE_GLOBAL(int32_t, m + 0x08) = bpps[st.range(0, 3)];
        RE_GLOBAL(int32_t, m + 0x0c) = 1;
    }

    int32_t numDrivers = (int32_t)st.range(1, 4);
    g_NumDrivers_5fd49c = numDrivers;                // g_NumDrivers
    g_D3DAppForceHW = (int32_t)st.range(0, 1);   // g_D3DAppForceHW
    g_bWindowedMode_574b44 = (int32_t)st.range(0, 1);   // g_bWindowedMode_574b44
    for (int32_t d = 0; d < numDrivers; d++) {
        uintptr_t b = 0x005fd4a8u + (uintptr_t)(d * 0x150);
        RE_GLOBAL(uint8_t, b + 0x68) = (uint8_t)st.range(0, 3);     // dcmColorModel bits 1/2
        RE_GLOBAL(uint32_t, b + 0xFC) = st.range(0, 1) ? dbds[st.range(0, 3)] : 0x0f00u;
        RE_GLOBAL(int32_t, b + 0x13C) = (int32_t)st.range(0, 1);    // bIsHardware
        RE_GLOBAL(int32_t, b + 0x14C) = (int32_t)st.range(0, 1);    // bIsRGB
    }

    int32_t dSel = (int32_t)st.range(0, 2);
    *pDriver = (dSel == 0) ? -25 : (int32_t)st.range(0, numDrivers - 1);
    int32_t mSel = (int32_t)st.range(0, 2);
    if (mSel == 0)
        *pMode = -25;
    else if (mSel == 1)
        *pMode = -24;                                          // first guard when CanWindow==0
    else
        *pMode = (int32_t)st.range(0, numModes - 1);

    int32_t reqW = st.range(0, 1) ? 640 : 800;
    int32_t reqH = (reqW == 640) ? 480 : 600;
    int32_t reqBpp = bpps[st.range(0, 3)];
    st.ret(st.call<Fn>(pDriver, pMode, reqW, reqH, reqBpp));
}

// D3DApp_InitDirtyRects (0x00428fc0, cdecl, RET 0): both dirty counts = 1 and
// rect[0] of BOTH lists (0x005fcf80 back / 0x005fd280 front) = (0,0,w,h).
// g_5fe378/Height are the file's names for 0x005fe378/0x005fe37c.
RE_SELFTEST(0x00428fc0, "D3DApp_InitDirtyRects", 100)
{
    typedef void (__attribute__((cdecl)) *Fn)(void);
    st.fill(((void *)(uintptr_t)&g_D3DAppBackDirtyRects), 0x1e0);   // RectList30 back
    st.fill(((void *)(uintptr_t)&g_D3DAppFrontDirtyRects), 0x1e0);   // RectList30 front
    g_5fe378 = (int32_t)st.rand();
    g_5fe37c = (int32_t)st.rand();
    st.call<Fn>();
}

// D3DApp_CopyRectList (0x00429010, __fastcall(pDstCount ECX, dst EDX, stack
// count + src), RET 8): REP MOVSD of 16-byte RECTs + store count; count can
// be negative (-4..30) -> still stored, nothing copied.
RE_SELFTEST(0x00429010, "D3DApp_CopyRectList", 300)
{
    typedef void (__attribute__((fastcall)) *Fn)(int32_t *, RECT *, int32_t, const RECT *);
    int32_t *pDstCount = (int32_t *)st.buf(0, 4);
    RECT *dstRects = (RECT *)st.buf(1, 32 * sizeof(RECT));
    RECT *srcRects = (RECT *)st.buf(2, 32 * sizeof(RECT));
    st.fill(pDstCount, 4);
    st.fill(dstRects, 32 * sizeof(RECT));
    st.fill(srcRects, 32 * sizeof(RECT));
    int32_t count = (int32_t)st.range(0, 34) - 4;   // -4..30
    st.call<Fn>(pDstCount, dstRects, count, srcRects);
}

// Strat_ReportError (0x00429470, cdecl(fmt, ...), RET 0; reply name
// D3DApp_SetErrorString rejected - repo canonical): wvsprintfA into a 256 B
// frame buffer, lstrcatA "\r\n" (0x00545460), copy into g_D3DAppErrorBuf
// 0x005fd160. Two fixed fmts, args (int, string); the string has no '%'.
RE_SELFTEST(0x00429470, "Strat_ReportError", 200)
{
    typedef void (__cdecl *Fn)(const char *, int32_t, const char *);
    st.fill(((void *)(uintptr_t)&g_D3DAppErrorBuf), 0x100);             // g_D3DAppErrorBuf
    char *s = (char *)st.buf(0, 32);
    st.fill(s, 32);
    for (int32_t i = 0; i < 31; i++)
        if (s[i] == '%' || s[i] == 0)
            s[i] = 'a';
    s[st.range(0, 31)] = 0;
    const char *fmt = st.range(0, 1) ? "Err %d: %s" : "%d %s";
    st.call<Fn>(fmt, (int32_t)st.rand(), s);
}

// ---- I105 chunk 2 (P092c + P092d + P092e), 0x00429680..0x0042a2f0 ----

// finite small float from the RNG (no NaN/Inf/±0 surprises in mass divisions)
static float st_finite_float(re_st_ctx &st)
{
    int32_t v = (int32_t)st.range(0, 20000) - 10000;
    return (float)v * 0.125f;
}

// CFortress_RecalculateAggregateStats (0x00429680, thiscall ECX=thisPtr, RET 0):
// Categories 1/8 call 0x004443d0, so the test uses categories 0, 2..7, 9 only
// (category = def+0x3e >> 3). Fort/comp/def buffers raw-filled; the mass,
// techLevel and extra-resource floats are made finite.
RE_SELFTEST(0x00429680, "CFortress_RecalculateAggregateStats", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    st.fill(fort, 0x6784);

    uint32_t count = st.range(0, 6);
    void **compPtrs = (void **)st.buf(1, 8 * sizeof(void *));
    uint8_t *comps = (uint8_t *)st.buf(2, 8 * 0x5dc);
    st.fill(comps, 8 * 0x5dc);
    uint8_t *defs = (uint8_t *)st.buf(3, 8 * 0x268);
    st.fill(defs, 8 * 0x268);

    *(int32_t *)(fort + 0x3d8c) = (int32_t)count;
    *(void ***)(fort + 0x3d90) = compPtrs;

    *(float *)(fort + 0x04ec) = st_finite_float(st);
    *(float *)(fort + 0x04f0) = st_finite_float(st);
    *(float *)(fort + 0x04f4) = st_finite_float(st);
    float totalMass = st_finite_float(st);
    if (totalMass == 0.0f) totalMass = 1.0f;
    *(float *)(fort + 0x1c28) = totalMass;
    *(float *)(fort + 0x1c2c) = st_finite_float(st);
    *(float *)(fort + 0x1d74) = st_finite_float(st);
    *(void **)(fort + 0x00bc) = NULL;

    for (uint32_t i = 0; i < count; ++i) {
        uint8_t *c = comps + i * 0x5dc;
        uint8_t *d = defs + i * 0x268;
        compPtrs[i] = c;
        *(void **)(c + 0x03f4) = st.range(0, 3) ? (void *)fort : NULL;
        *(void **)(c + 0x054c) = d;
        *(float *)(c + 0x05b4) = st_finite_float(st);
        *(float *)(c + 0x05d8) = st_finite_float(st);

        static const int8_t kSafeCats[8] = {0, 2, 3, 4, 5, 6, 7, 9};
        int8_t cat = kSafeCats[st.range(0, 7)];
        *(int8_t *)(d + 0x003e) = (int8_t)(cat << 3);
        *(float *)(d + 0x0010) = st_finite_float(st);
        *(float *)(d + 0x0014) = st_finite_float(st);
        *(float *)(d + 0x0018) = st_finite_float(st);
        *(float *)(d + 0x0028) = st.range(0, 3) ? st_finite_float(st) : 0.0f;
        *(float *)(d + 0x00f0) = st.range(0, 3) ? st_finite_float(st) : 0.0f;
        *(float *)(d + 0x0100) = st.range(0, 3) ? st_finite_float(st) : 0.0f;
        *(float *)(d + 0x0110) = st_finite_float(st);
    }

    st.call<Fn>(fort);
}

// CFortress_UpdateMassAndSpeedMultipliers (0x00429b00, thiscall, RET 0):
// invMass, normalized mass clamp, citadel tier factor (def+0x48 - 8) and the
// resource-weight score. def+0x48 is the voiceCue48 slot per component.h.
RE_SELFTEST(0x00429b00, "CFortress_UpdateMassAndSpeedMultipliers", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    st.fill(fort, 0x6784);
    uint8_t *citadel = (uint8_t *)st.buf(1, 0x5dc);
    st.fill(citadel, 0x5dc);
    uint8_t *def = (uint8_t *)st.buf(2, 0x268);
    st.fill(def, 0x268);

    *(void **)(citadel + 0x054c) = def;
    *(int16_t *)(def + 0x0048) = (int16_t)st.range(0, 24);

    *(void **)(fort + 0x00bc) = st.range(0, 1) ? citadel : NULL;
    *(int32_t *)(fort + 0x01f4) = (int32_t)st.range(0, 1);

    float totalMass = st_finite_float(st);
    if (totalMass == 0.0f) totalMass = 1.0f;
    *(float *)(fort + 0x1c28) = totalMass;
    *(float *)(fort + 0x04e0) = st_finite_float(st);
    *(float *)(fort + 0x04e4) = st_finite_float(st);
    *(float *)(fort + 0x04e8) = st_finite_float(st);
    *(float *)(fort + 0x04ec) = st_finite_float(st);
    *(float *)(fort + 0x04f0) = st_finite_float(st);
    *(float *)(fort + 0x04f4) = st_finite_float(st);
    *(float *)(fort + 0x1d74) = st_finite_float(st);

    st.call<Fn>(fort);
}

// CFortress_ValidateRepairBlueprints (0x00429bf0, thiscall, RET 0): blueprint
// queue entries at fort+0x530 stride 0x58, def+0x34 footprint index 0..15,
// facing 0..5, hex 8..22, real .rdata footprint/rotation tables.
RE_SELFTEST(0x00429bf0, "CFortress_ValidateRepairBlueprints", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *defs = (uint8_t *)st.buf(1, 4 * 0x268);
    st.fill(fort, 0x6784);
    st.fill(defs, 4 * 0x268);

    int32_t bpCount = (int32_t)st.range(0, 4) - 1; // -1..3
    *(int32_t *)(fort + 0x528) = bpCount;

    for (int i = 0; i < 4; ++i) {
        uint8_t *def = defs + i * 0x268;
        *(int16_t *)(def + 0x34) = (int16_t)st.range(0, 15);
        uint8_t *bp = fort + 0x530 + i * 0x58;
        *(void **)(bp + 0x00) = def;
        *(uint32_t *)(bp + 0x04) = st.rand();
        *(int32_t *)(bp + 0x08) = (int32_t)st.range(0, 5);
        *(int32_t *)(bp + 0x0c) = (int32_t)st.range(8, 22);
        *(int32_t *)(bp + 0x10) = (int32_t)st.range(8, 22);
    }

    st.call<Fn>((CFortress *)fort);
}

// CFortress_SelectHighestPriorityRepairBlueprint (0x00429d20, thiscall, RET 0):
// validates first, then per-category ratio scoring + inline affordability.
RE_SELFTEST(0x00429d20, "CFortress_SelectHighestPriorityRepairBlueprint", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *defs = (uint8_t *)st.buf(1, 8 * 0x268);
    uint8_t *comps = (uint8_t *)st.buf(2, 4 * 0x5dc);
    void **compPtrs = (void **)st.buf(3, 4 * sizeof(void *));
    st.fill(fort, 0x6784);
    st.fill(defs, 8 * 0x268);
    st.fill(comps, 4 * 0x5dc);

    *(int32_t *)(fort + 0x514) = (int32_t)st.range(0, 2); // i514 auto-repair
    int32_t bpCount = (int32_t)st.range(0, 4);
    *(int32_t *)(fort + 0x528) = bpCount;
    int32_t compCount = (int32_t)st.range(0, 4);
    *(int32_t *)(fort + 0x3d8c) = compCount;
    *(void ***)(fort + 0x3d90) = compPtrs;

    *(float *)(fort + 0x1d68) = (float)st.range(0, 500);
    *(float *)(fort + 0x1d6c) = (float)st.range(0, 500);
    *(float *)(fort + 0x1d70) = (float)st.range(0, 500);
    *(void **)(fort + 0x00bc) = NULL;

    for (int i = 0; i < 8; ++i) {
        uint8_t *def = defs + i * 0x268;
        *(float *)(def + 0x10) = (float)st.range(0, 400);
        *(float *)(def + 0x14) = (float)st.range(0, 400);
        *(float *)(def + 0x18) = (float)st.range(0, 400);
        *(int16_t *)(def + 0x34) = (int16_t)st.range(0, 15);
        // 0x00429d20 loops c=0..6 over 7-float stack arrays (00429d5c/69 MOV ECX,7);
        // cat==7 reads OOB past ratioByCat[6] into the E+0x0 return address.
        *(int8_t *)(def + 0x3e) = (int8_t)st.range(0, 6);
    }

    for (int i = 0; i < 4; ++i) {
        uint8_t *comp = comps + i * 0x5dc;
        *(void **)(comp + 0x54c) = defs + (i % 8) * 0x268;
        compPtrs[i] = comp;

        uint8_t *bp = fort + 0x530 + i * 0x58;
        *(void **)(bp + 0x00) = defs + ((i + 4) % 8) * 0x268;
        *(uint32_t *)(bp + 0x04) = st.rand();
        *(int32_t *)(bp + 0x08) = (int32_t)st.range(0, 5);
        *(int32_t *)(bp + 0x0c) = (int32_t)st.range(8, 22);
        *(int32_t *)(bp + 0x10) = (int32_t)st.range(8, 22);
    }

    st.call<Fn>((CFortress *)fort);
}

// CFortress_CanAffordComponent (0x00429f10, thiscall(fort, def), RET 4):
// count cap + three stock>=cost FCOMP chains, fallback 0x0043aec0 (real code,
// reads [0x005b78d0] - identical for both sides).
RE_SELFTEST(0x00429f10, "CFortress_CanAffordComponent", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const CComponentDef *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *def = (uint8_t *)st.buf(1, 0x268);
    st.fill(fort, 0x6784);
    st.fill(def, 0x268);

    *(int32_t *)(fort + 0x3d8c) = (int32_t)(st.range(0, 1) ? st.range(0, 63) : st.range(64, 70));
    *(float *)(fort + 0x1d68) = (float)st.range(0, 500);
    *(float *)(fort + 0x1d6c) = (float)st.range(0, 500);
    *(float *)(fort + 0x1d70) = (float)st.range(0, 500);
    *(void **)(fort + 0x00bc) = NULL;

    *(float *)(def + 0x10) = (float)st.range(0, 400);
    *(float *)(def + 0x14) = (float)st.range(0, 400);
    *(float *)(def + 0x18) = (float)st.range(0, 400);

    st.ret(st.call<Fn>((CFortress *)fort, (const CComponentDef *)def));
}

// CFortress_TickAutoRebuildAndTileRepair (0x00429f70, thiscall, RET 0):
// flag-0x800 reset, disabled/paused gates, clock/timestamp gates, scan-row
// advance and wrap. Paused clock so timeGetTime is never called; tile flags
// 0x200000/0x400000 cleared on every tile so the deep Validate/Queue callees
// are not entered without a running game.

RE_SELFTEST(0x00429f70, "CFortress_TickAutoRebuildAndTileRepair", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    st.fill(fort, 0x6784);
    uint8_t *appState = (uint8_t *)st.buf(1, 0x100);   // cam: mode 7's 0x0043d200 reads +0x98/+0xa0
    st.fill(appState, 0x100);

    g_pCameraController_5bde80 = (CCameraController *)appState;
    g_ClockPauseCount_5bd960 = 1;
    g_ClockPausedAt_5bd964 = st.rand();

    // M145-4: modes 5/6 open the two tile-repair scans (hexFlags bit 0x200000 /
    // 0x400000 on the scanned row -> CALL 0x00434660 CFortress_ValidateHexAction,
    // and on 6/7 0x00436100 CFortress_QueueHexBuildAction + __ftol + the +0x148
    // store), mode 7 opens the blueprint auto-rebuild block 0x00429fc6-0x0042a0b9
    // (queueCount +0x528 != 0, +0x14c/+0x150 == 0, selected +0x518 = 0, entry
    // timestamp +0x544 = 100 -> the def box test / CALL 0x0043aec0, then CALL
    // 0x0043d200 with the entry triple +0x53c/+0x538/+0x530 and ECX = the entry).
    // The callees run as the ORIGINAL 1998 code on both sides (no hooks in the
    // selftest process), so their fixtures are the ones their own tests use:
    // 0x00434660 = st_fortress.cpp:692 (coreComponent +0xbc / components +0x3d90 /
    // count +0x3d8c / regBlock +0x1b34 cleared, +0x4784 masks <= 0x3f, radius +0xc4
    // points at a real float, stockpiles finite), 0x0043d200 = st_fortress.cpp:2991
    // (typeDef +0x230 with footprintIdx +0x34, the footprint LUTs 0x00575b67 /
    // 0x00575567 / 0x005753e4 and the offset table 0x00576740, cam +0x98/+0xa0).
    uint32_t mode = st.index % 8;
    if (mode == 0) {
        *(uint32_t *)(fort + 0x14) &= ~0x800u;
    } else if (mode <= 4) {
        *(uint32_t *)(fort + 0x14) |= 0x800u;
        *(int32_t *)(appState + 0x38) = (mode == 1) ? (int32_t)st.range(1, 10) : 0;
        *(int32_t *)(fort + 0x514) = (mode == 2) ? 0 : 1;
        *(int32_t *)(fort + 0x518) = -1;                 // old modes: blueprint block off
        *(int32_t *)(fort + 0x528) = 0;
        *(int32_t *)(fort + 0x13c) = 0;
        *(int32_t *)(fort + 0x148) = 0;
        *(int32_t *)(fort + 0x524) = (int32_t)st.range(0, 33);
        *(uint32_t *)(fort + 0x52c) = 100u;
        g_ClockPausedAt_5bd964 = (st.range(0, 1) != 0) ? 20000u : 5000u;

        if (mode == 3) {
            *(int32_t *)(fort + 0x51c) = (int32_t)st.range(1, 10);
            *(int32_t *)(fort + 0x520) = (int32_t)st.range(0, 5);
        } else {
            *(int32_t *)(fort + 0x51c) = 0;
            *(int32_t *)(fort + 0x520) = (int32_t)st.range(1, 10);
        }

        uint32_t *flags = (uint32_t *)(fort + 0x5784);
        for (int i = 0; i < 1024; ++i) {
            flags[i] &= ~(0x200000u | 0x400000u);
        }
    } else {
        // ---- modes 5/6/7: the blocks the review row names ----
        *(uint32_t *)(fort + 0x14) |= 0x800u;
        *(int32_t *)(appState + 0x38) = 0;             // [cam]+0x38 == 0
        *(int32_t *)(fort + 0x514) = 1;
        *(int32_t *)(fort + 0x13c) = 0;
        *(int32_t *)(fort + 0x148) = 0;
        *(int32_t *)(fort + 0x524) = 5;                // scanned column
        *(uint32_t *)(fort + 0x52c) = 100u;            // +12000 < now
        g_ClockPauseCount_5bd960 = 1;                  // deterministic "now"
        g_ClockPausedAt_5bd964 = 20000u;
        // 0x00434660 safety pins (its own test): the pointer fields it walks and
        // the 0x00546358 mask index stay in range, *(+0xc4) derefs a real float.
        *(void **)(fort + 0x00bc) = NULL;
        *(void **)(fort + 0x3d90) = NULL;
        *(int32_t *)(fort + 0x3d8c) = 0;
        *(void **)(fort + 0x1b34) = NULL;
        uint32_t *m4784 = (uint32_t *)(fort + 0x4784);
        for (int i = 0; i < 1024; ++i) m4784[i] &= 0x3Fu;
        float *pRad = (float *)st.buf(4, sizeof(float));
        *pRad = 12.0f;
        *(float **)(fort + 0x00c4) = pRad;
        *(float *)(fort + 0x1d68) = 500.0f;
        *(float *)(fort + 0x1d70) = 500.0f;
        *(float *)(fort + 0x1d6c) = 500.0f;
        uint32_t *nflags = (uint32_t *)(fort + 0x5784);
        int32_t *ngrid = (int32_t *)(fort + 0x2d88);
        for (int i = 0; i < 1024; ++i) {
            nflags[i] &= ~(0x200000u | 0x400000u);
            ngrid[i] = 0;                              // no component in any cell
        }
        if (mode == 5) {                               // 0x0042a151-0x0042a170
            *(int32_t *)(fort + 0x51c) = 1;
            *(int32_t *)(fort + 0x520) = 0;
            *(int32_t *)(fort + 0x528) = 0;
            nflags[3 * 32 + 5] |= 0x200000u;
        } else if (mode == 6) {                        // 0x0042a249-0x0042a2eb
            *(int32_t *)(fort + 0x51c) = 0;
            *(int32_t *)(fort + 0x520) = 1;
            *(int32_t *)(fort + 0x528) = 0;
            nflags[7 * 32 + 5] |= 0x400000u;
        } else {                                       // 0x00429fc6-0x0042a0b9
            *(int32_t *)(fort + 0x51c) = (int32_t)st.range(0, 1);
            *(int32_t *)(fort + 0x520) = 0;
            *(int32_t *)(fort + 0x528) = 1;            // queueCount
            *(int32_t *)(fort + 0x518) = 0;            // selected entry (keeps ECX = fort)
            *(int32_t *)(fort + 0x14c) = 0;
            *(int32_t *)(fort + 0x150) = 0;
            *(int32_t *)(fort + 0x544) = 100;          // entry+0x14 timestamp
            uint8_t *typeDef = (uint8_t *)st.buf(2, 0x230);
            st.fill(typeDef, 0x230);
            *(int16_t *)(typeDef + 0x34) = (int16_t)st.range(0, 15);
            *(int8_t  *)(typeDef + 0x229) = 0;
            *(float *)(typeDef + 0x10) = (float)st.range(0, 900);   // box test / afford
            *(float *)(typeDef + 0x14) = (float)st.range(0, 900);
            *(float *)(typeDef + 0x18) = (float)st.range(0, 900);
            *(void   **)(fort + 0x530) = typeDef;      // entry+0x00 def
            *(int32_t *)(fort + 0x538) = (int32_t)st.range(0, 1);   // entry+0x08 mode
            *(int32_t *)(fort + 0x53c) = 6;            // entry+0x0c coord x
            *(int32_t *)(fort + 0x540) = 6;            // entry+0x10 coord y
            // 0x0043d200 fixture (st_fortress.cpp:2991): footprint LUTs, offset
            // table and the cam preview fields.
            st.fill((void *)(uintptr_t)0x00575b67u, 0x600);
            st.fill((void *)(uintptr_t)0x00575567u, 0x600);
            st.fill((void *)(uintptr_t)0x005753e4u, 0x100);
            int16_t *footOff = (int16_t *)(uintptr_t)0x00576740u;
            for (int i = 0; i < 32; ++i) footOff[i] = (int16_t)st.range(0, 16);
            *(int32_t *)(appState + 0x98) = (int32_t)st.range(0, 1);
            *(int32_t *)(appState + 0xa0) = (int32_t)st.range(0, 8);
            RE_GLOBAL(uint32_t, 0x005b89bc) = st.rand();
        }
    }

    st.call<Fn>((CFortress *)fort);
    st.ret(*(int32_t *)(fort + 0x524));                // scan-row advance / wrap
    st.ret(*(int32_t *)(fort + 0x148));                // the queue-and-store arm
}

// CFortress_ClearRepairBlueprints (0x0042a2f0, thiscall, RET 0): null ghosts,
// counters/selection/scan-row reset, hexFlags &= ~0x01600000 over 32x32.
RE_SELFTEST(0x0042a2f0, "CFortress_ClearRepairBlueprints", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    st.fill(fort, 0x6784);

    int32_t bpCount = (int32_t)st.range(0, 16) - 2; // negative, 0 and positive
    *(int32_t *)(fort + 0x528) = bpCount;
    for (int32_t i = 0; i < bpCount; ++i) {
        *(void **)(fort + 0x584 + i * 0x58) = NULL; // entry+0x54 ghost
    }

    st.call<Fn>((CFortress *)fort);
}

// ============================================================================
// I105 chunk 7 (M092, session 543): CFortFileSerializer_* (.f01 serializer).
// NOT TESTABLE (asm-checked instead, bodies in src/game/fortfile.cpp):
//   0x0042a910 FortFile_InitFromFortress (live CFortress graph + CRT heap)
//   0x0042ab00 FortFile_Write / 0x0042ac30 FortFile_Read (VFS stream vtable)
//   0x0042af40 FortFile_Validate (calls unreversed 0x0042bbf0 + heap records)
//   0x0042b540 CFortFileSerializer_ResetToMinimalDefaultFort (Mem_Free/Mem_Alloc)
// (0x0042b6e0 was listed here as untestable while callee 0x0042b780 was
// unreversed; it is self-tested below since T13/session 546.)
// ============================================================================
#include "../game/fortfile.h"

// CFortFileSerializer_ValidateTileConnectivityAndCost (0x0042b290, thiscall
// ECX=self, stack int* ioBudget, RET 4): pure 32x32 grid work on the
// 0x41dc-byte FortFileData plus static .rdata tables and the original callees
// 0x0042b780/0x0042ba20/0x0042bb50 (identical on both sides); budget and the
// whole object are compared after the call.
RE_SELFTEST(0x0042b290, "CFortFileSerializer_ValidateTileConnectivityAndCost", 100)
{
    typedef int (__attribute__((thiscall)) *Fn)(FortFileData *, int *);
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));
    int *budget = (int *)st.buf(1, sizeof(int));
    *budget = (int)st.range(0, 500000);
    st.ret(st.call<Fn>(self, budget));
}

// ============================================================================
// I106 chunk 1 (M093, session 544): CFortFileSerializer tile-connection trio
// (P093a). Bodies in src/game/fortfile.cpp; random whole FortFileData, coord
// inside the 32x32 grid.
// ============================================================================

// CFortFileSerializer_TryConnectHexTile (0x0042b780, thiscall ECX=self, stack
// const int* coord, RET 4): mode 0 clears the coord's neighbour mask (early
// exit), mode 1 closes the radius gate (maxRadius -1), else mask 1..63 with the
// grid open; return value plus the whole object compared.
// M144-12 NaN arm (fix in fortfile.cpp:0x0042b7a6-15/0x0042b85a-15, TEST
// AH,0x41 + JZ exits ONLY on ordered dist > max, so unordered/NaN CONTINUES):
// mode 4 = maxRadius qNaN (both gates continue on NaN), mode 5 = the entry
// grid[idx] is NaN, mode 6 = entry AND the six neighbour cells NaN (the inner
// gate at 0x0042b85a runs with an unordered operand). The float grid global is
// the array at 0x005bc4f0 (asm: FLD dword ptr [ECX*0x4 + 0x5bc4f0]) in exe
// .bss: the body pins exactly the cells the gates read (same body, so same
// pins, on both sides) and zeroes them again after the call.
RE_SELFTEST(0x0042b780, "CFortFileSerializer_TryConnectHexTile", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *Fn)(FortFileData *, const int *);
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));
    int *coord = (int *)st.buf(1, 2 * sizeof(int));
    coord[0] = (int)st.range(0, 31);
    coord[1] = (int)st.range(0, 31);
    int idx = (coord[0] << 5) + coord[1];
    uint32_t mode = st.range(0, 6);
    self->neighborMask[idx] = (mode == 0) ? 0 : (int)st.range(1, 63);
    const float kNaN = __builtin_nanf("");   // qNaN 0x7fc00000
    self->maxRadius_41d8 = (mode == 1) ? -1.0f : (mode == 4) ? kNaN : 100000.0f;
    float *dist = (float *)(uintptr_t)0x005bc4f0u;
    static const int kHexDir[6][2] = {{-1, 0}, {0, -1}, {1, -1}, {1, 0}, {-1, 1}, {1, 1}};
    dist[idx] = (mode >= 5) ? kNaN : 0.0f;
    for (int d = 0; d < 6; d++) {
        int nx = coord[0] + kHexDir[d][0], ny = coord[1] + kHexDir[d][1];
        if (nx < 0 || nx > 31 || ny < 0 || ny > 31) continue;
        dist[(nx << 5) + ny] = (mode == 6) ? kNaN : 0.0f;
    }
    uint32_t r = st.call<Fn>(self, coord);
    dist[idx] = 0.0f;
    for (int d = 0; d < 6; d++) {
        int nx = coord[0] + kHexDir[d][0], ny = coord[1] + kHexDir[d][1];
        if (nx < 0 || nx > 31 || ny < 0 || ny > 31) continue;
        dist[(nx << 5) + ny] = 0.0f;
    }
    st.ret(r);
}

// CFortFileSerializer_UpdateNeighborAdjacencyMask (0x0042ba20, thiscall ECX=self,
// stack (const int* coord, int dir), RET 8): dir 0..7 (incl. default arm); the
// whole object is compared after the call.
RE_SELFTEST(0x0042ba20, "CFortFileSerializer_UpdateNeighborAdjacencyMask", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(FortFileData *, const int *, int);
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));
    int *coord = (int *)st.buf(1, 2 * sizeof(int));
    coord[0] = (int)st.range(0, 31);
    coord[1] = (int)st.range(0, 31);
    int dir = (int)st.range(0, 7);
    st.call<Fn>(self, coord, dir);
}

// CFortFileSerializer_HasNeighborTileInDirection (0x0042bb50, thiscall ECX=self,
// stack (const int* coord, int dir), RET 8) -> byte tile-presence flag.
RE_SELFTEST(0x0042bb50, "CFortFileSerializer_HasNeighborTileInDirection", 300)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(FortFileData *, const int *, int);
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));
    int *coord = (int *)st.buf(1, 2 * sizeof(int));
    coord[0] = (int)st.range(0, 31);
    coord[1] = (int)st.range(0, 31);
    int dir = (int)st.range(0, 7);
    st.ret(st.call<Fn>(self, coord, dir));
}

// CFortFileSerializer_TryPlaceComponentFootprint (0x0042bf10, thiscall ECX=self,
// stack (const int* coord, int orientation, const uint8_t* typeEntry), RET 0xc):
// coord -2..33, orientation 0..5, typeEntry = a REAL citadel def (0x00577cc8,
// idx 0..3) or unit def (g_unitRecordBlock 0x00576988, idx 0..15), stride 0x268.
// Tables 0x00548678/0x00549218/0x00575b67/0x00575567/0x00576740 are real exe
// .rdata read identically on both sides (cf. st_world.cpp:974).
// 135e (M135e): grid/occupancy are now shaped per case so a whole footprint
// can pass and the LATE blocks are reached: the sub-footprint pass
// (0x0042c03d..0x0042c0f1, needs the type-entry byte +0x229 != 0), its inner
// loop, and the placement pass (0x0042c0f5..0x0042c162, stores occupancy = 1
// per hex - shows in the compared st.buf). Non-support hexes (count-byte bit
// 0x40 clear) need grid bit 0x10000 SET and 0x80000 clear; support hexes the
// opposite (0x10000 clear); every hex needs occupancy == 0. Grid cells get
// 0x10000 in 1/2 of the cases, 0 in 1/4 and the failing 0x90000 in 1/4;
// occupancy is 0 in 3/4. typeEntry is a REAL citadel/unit record for 2/3 of
// the cases, else a synthetic 0x268 record whose modelIdx (+0x34) sweeps
// 0..0x600 of the footprint-offset table 0x00576740 (a huge modelIdx yields a
// garbage fpStart; the pair bytes at 0x00548678+2*fpStart then terminate the
// entry loop early or fail bounds - reachable .rdata either way, no fault)
// and whose sub-footprint count byte is 0..3. coord is centre-biased (8..23)
// in 1/2 of the cases so the rotated footprint LUT offsets (+/-8) stay inside
// the 32x32 bounds; the other half keeps the wide -2..32 sweep for the four
// bounds-fail exits.
RE_SELFTEST(0x0042bf10, "CFortFileSerializer_TryPlaceComponentFootprint", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(FortFileData *, const int *, int, const uint8_t *);
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));
    for (int i = 0; i < 32 * 32; i++) {
        uint32_t pick = st.range(0, 3);
        self->grid[i]      = (pick == 0) ? 0x00000u : (pick == 1) ? 0x90000u : 0x10000u;
        self->occupancy[i] = (st.range(0, 3) == 0) ? st.range(1, 3) : 0u;
    }
    int *coord = (int *)st.buf(1, 2 * sizeof(int));
    coord[0] = st.range(0, 1) ? (int)st.range(8, 23) : (int)st.range(0, 35) - 2;
    coord[1] = st.range(0, 1) ? (int)st.range(8, 23) : (int)st.range(0, 35) - 2;
    int orientation = (int)st.range(0, 5);
    int teMode = (int)st.range(0, 2);
    const uint8_t *typeEntry;
    if (teMode == 0)
        typeEntry = (const uint8_t *)(uintptr_t)0x00577cc8u + (uint32_t)st.range(0, 3) * 0x268u;
    else if (teMode == 1)
        typeEntry = (const uint8_t *)(uintptr_t)0x00576988u + (uint32_t)st.range(0, 15) * 0x268u;
    else {
        uint8_t *te = (uint8_t *)st.buf(2, 0x268);
        st.fill(te, 0x268);
        *(int16_t *)(te + 0x34) = (int16_t)st.range(0, 0x600);   // modelIdx sweep
        te[0x229] = (uint8_t)st.range(0, 3);                     // sub-footprint count
        typeEntry = te;
    }
    st.ret(st.call<Fn>(self, coord, orientation, typeEntry));
}

// ============================================================================
// T13 (session 546): the last fortfile candidate.
// ============================================================================

// CFortFileSerializer_FloodFillAdjacentTiles (0x0042b6e0, thiscall ECX=self,
// stack const int* coord, RET 4): void; loops EDI=0..5 (guard CMP EDI,0x5 JA at
// 0x0042b6f8, INC EDI/CMP EDI,0x6 JL at 0x0042b753) through jump table
// 0x0042b764 and CALLs 0x0042b780 (0x0042b74e) with ECX=EBP=self and a stack
// pair [ESP+0x10]/[ESP+0x14] = coord + (dx,dy) (ADD ECX,[ESI] 0x0042b738,
// ADD EAX,[ESI+4] 0x0042b741). TEST BL,DL on byte [ESI+4] = bit0 of coord[1],
// so the x offsets split by row parity (odd-r layout):
//   dir0 (-1,0)  dir1 even(-1,-1)/odd(0,-1)  dir2 even(0,-1)/odd(+1,-1)
//   dir3 (+1,0)  dir4 even(-1,+1)/odd(0,+1)  dir5 even(0,+1)/odd(+1,+1)
// coord 1..30 keeps every neighbour inside the 32x32 grids; the 3x3 box of
// neighbourMask around coord gets random 0..63 (0 = b780 early-out) and
// maxRadius is -1 (radius gate closed) or 100000 (open). Nothing is returned:
// the whole object plus .data/.bss carry the comparison.
RE_SELFTEST(0x0042b6e0, "CFortFileSerializer_FloodFillAdjacentTiles", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(FortFileData *, const int *);
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));
    int *coord = (int *)st.buf(1, 2 * sizeof(int));
    coord[0] = 1 + (int)st.range(0, 29);
    coord[1] = 1 + (int)st.range(0, 29);
    self->maxRadius_41d8 = (st.range(0, 1) == 0) ? -1.0f : 100000.0f;
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            self->neighborMask[((coord[0] + dx) << 5) + coord[1] + dy] =
                (int)st.range(0, 63);
    st.call<Fn>(self, coord);
}
// M127d-4: 0x00407850 CNetHandlerEntry_Compare IS rebuilt in d3dapp.cpp but gets NO
// RE_SELFTEST: the differential harness needs the address in the RE_REPLACE registry, and
// check_hooks.py rule (a) blocks the hook at this Ghidra-LAB_ VA (see RE_NOTES "Checker
// proposals"). The comparator is pure and trivial; when the extra_entries.tsv row lands,
// re-add the hook + this test: two st.buf dwords through int(__cdecl*)(const void*,const void*).

// ===========================================================================
// Milestone 136e batch 1, chunk 2 (session 369): 0x00417ff0..0x00418b40
// (join-game page dlgproc, enum worker thread, session-list comparator,
// refresh, page init, the two image-list wrappers, tree-view fill). The
// eight asm dumps of the pack were read THIS session; every VA/field/
// constant below comes from them. The stale prose notes above (0x00418340
// group) are replaced by this block: the harness process IS a private copy
// of strat.exe (selftest.h:3-6), so the exe's own .rsrc is mapped (objdump
// -h THIS session: .rsrc 0x00602000, 0x76800 bytes) and LoadBitmapA with
// hInstance = 0x00400000 finds the game's RT_BITMAPs by name - .rdata
// 0x005421a0..0x005421f0 read THIS session (Ghidra read_memory): "PLAYER"
// 0x005421a4, "PLAYERMASK" 0x005421ac, "CLOSEDGAME" 0x005421b8,
// "CLOSEDGAMEMASK" 0x005421c4, "OPENGAMEMASK" 0x005421d4, "OPENGAME"
// 0x005421e4, "locked" 0x005421f0. A HIMAGELIST needs no HWND
// (ImageList_Create), and 0x00418860 fixes the shape: 004188d4..8dc
// CALL [0x00600494] with pushes 0x19,0x19,1,4,4 = ImageList_Create(25,25,
// ILC_MASK,4,4), and 00418993..004189af requires
// ImageList_GetImageCount([+0xe4]->[0]) == 3 (the CLOSEDGAME/OPENGAME/
// PLAYER icons all live in that one list). Gates: 0x004183a0 (heap idiom
// of chunk 1), 0x00418ac0, 0x00418ae0 (real GDI/comctl handles, no exe
// heap). Skips: 0x00417ff0, 0x00418340, 0x00418660, 0x00418860,
// 0x00418b40 (HWND/PropertySheet/DirectPlay/thread - the 136e rule).
// ===========================================================================

// RE_SELFTEST_SKIP(0x00417ff0): CNetConnectionWizard_JoinGamePageDlgProc -
// the PropertySheet page-0x71 dialog proc, RET 0x10 (pack asm
// 00417ff0..004181da THIS session). Owns the global g_pJoinGameWizard
// 0x00574544: WM_INITDIALOG stores [lParam+0x1c] (004181c7..ce),
// WM_DESTROY (0041803a) and the WIZFINISH-success arm (00418125) clear
// it. Win32 everywhere: RegisterWindowMessageA 0x00542198 "net UICancel"
// (00417ff4..f9 via [0x006006d8]); the 00418017..00418024 sequence is
// the exe's leftover-stack idiom - GetParent [0x006006d0] (stdcall,
// RET 4 pops only ESI) is called after FOUR pushes so 0,0,0x471 stay on
// the stack, and PUSH EAX;CALL [0x006006bc] (PostMessageA, RET 16)
// reaches PostMessageA(hParent,0x471,0,0); same shape at 00418073..82
// (0x470,0,9) and at 004187f8..08 in 0x00418660. PSN_SETACTIVE calls
// 0x00418860 (skipped below); PSN_WIZBACK/WIZFINISH/PSN_QUERYCANCEL call
// 0x00418f50 CNetConnectionWizard_CleanupOrFinishJoinGame (later chunk;
// MessageBoxA + real TreeView per the old note); TVN_SELCHANGEDA
// (0xfffffe6e) calls 0x00418e10 UpdateWizardButtons (SendDlgItemMessageA
// wall, later chunk); WM_TIMER checks [wizard+0xc4] and WM_COMMAND 0x3f2
// both reach 0x00418660 (DirectPlay + OS thread, skipped). Page switches
// via SetWindowLongA [0x006006c0] index 0 with 0x6e/0x6f/-1
// (004180a2/004180d4/004180eb/00418113). Nothing here is meaningful
// without an initialized PropertySheet page: HWND/PropertySheet rule.

// RE_SELFTEST_SKIP(0x00418340): CNetConnectionWizard_EnumSessionsWorker-
// Thread - cdecl(pArg = wizard; pack asm 00418340..0041837f THIS
// session): CALL 0x004165c0 CDirectPlayLobby_EnumerateSessionsAndPlayers
// (ECX=[wizard+4], &wizard+0xc guid, 1,0,0) stores the fresh list at
// +0xd0 (00418357), reads g_LastDPlayError_5743fc 0x005743fc and sets
// +0xc8=1 only when it equals 0x88770118 (00418363..6f), then CALL
// 0x00416850 sort (0041837f). 0x004165c0 is the 136c/136d DirectPlay
// enumerate wall (IDirectPlay3::EnumSessions through the DP thunks):
// DirectPlay rule.

// CNetConnectionWizard_AreSessionListsEqual (0x004183a0, thiscall ECX =
// wizard (the body reads ONLY +0x04, m_pLobby, forwarded as ECX to the
// pure callees), stack {pList1, pList2}, RET 8; pack asm 004183a0..
// 00418658 THIS session). Semantics: NULL/NULL -> 1 (004183b8..c2 ->
// 00418649), exactly one NULL -> 0 (004183c6..d8); DPGameSessionList_
// GetCount 0x00416910 both lists must match (004183e9..00418403; pArray
// NULL -> 0 there); per session i: CNetSessionDesc_Init 0x00405b50 on
// the two frame locals (slots E-0x148 / E-0xf4, 0041843a/00418443),
// GetSessionDesc 0x00416930 both (00418459/00418473 - a 0 there jumps to
// the 00418625 free-both + return 0), guidInstance +0x08 16-byte compare
// (00418480..004184dd: dword shuffle then REP CMPSB, ECX=0x10), strcmp
// lpszSessionNameA +0x30 (004184e3..0041851d - the two-bytes-at-a-time
// CRT strcmp twin, SBB/SBB sign fold at 00418516), player arrays through
// CDynArray_GetCountSafe 0x00416060 (desc+0x50 = dwReserved holds the
// CDynArray*; 00418523..00418552), then per player DPProviderArray_
// CopyByIndex 0x00416080 (0x14 dwords = the 0x50-byte DPPlayerRecord,
// net_transport.cpp:6222 - stride arr->nElemSize, count from nCount, no
// ECX use) and strcmp szShortName +0x08 (004185a5..004185dc, record
// layout d3dapp.cpp:1378); CNetSessionDesc_FreeStrings 0x00405c50 both
// descs at every exit path (004185e9/00418625). No fault is reachable
// from this entry: the loop bound (slot E-0x174) and GetSessionDesc read
// the SAME nCount (contrast the 0x00416930 gate's fault arms).
// CNetSessionDesc_Assign 0x00405d60 heap-clones the two desc strings
// (st_net_sync.cpp:2865: shallow REP MOVSD of 0x14 dwords, then deep
// copies of +0x30/+0x34, +0x50 stored) and FreeStrings frees them inside
// the call (st_net_sync.cpp:2782: frees, NEVER clears - but the descs
// are function locals at E-0x148/E-0xf4, never compared, so no heap
// address ever lands in compared state). Only SmartHeap control-block
// churn needs st.ignore (chunk-1 idiom).
// 13 cases: index 0..12 hits each arm exactly once; heap churn per arm
// <= 2 descs x 2 string reallocs (4 descs in arm 12; Q52/Q53 cap); st.rand fixtures equal
// both sides; ZERO faults (WEAK is about faulted cases, selftest.h:16-18).
RE_SELFTEST(0x004183a0, "CNetConnectionWizard_AreSessionListsEqual", 13)
{
    typedef int (__attribute__((thiscall)) *Fn)(void *, DPGameSessionList *, DPGameSessionList *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control block (Q52)
    void *wizard = st.buf(0, 8);                  // only +0x04 is read (m_pLobby)
    DPGameSessionList *l1 = (DPGameSessionList *)st.buf(1, 8);
    DPGameSessionList *l2 = (DPGameSessionList *)st.buf(2, 8);
    CDynArray *a1 = (CDynArray *)st.buf(3, 0x18);
    CDynArray *a2 = (CDynArray *)st.buf(4, 0x18);
    uint32_t *slot = (uint32_t *)st.buf(5, 4 * 4); // list1 slots [0..1], list2 [2..3]
    uint8_t *sc = (uint8_t *)st.buf(6, 0x400);     // scratch objects below
    st.fill(wizard, 8);
    st.fill(l1, 8); st.fill(l2, 8);
    st.fill(a1, 0x18); st.fill(a2, 0x18);
    st.fill(slot, 4 * 4);
    st.fill(sc, 0x400);

    const int arm = st.index;
    // Scratch layout: desc blobs at +0x00 (A) / +0x54 (B); player
    // CDynArrays at +0x100 / +0x118; record tables at +0x140 / +0x230
    // (2 x 0x50 each); name/password/player strings at +0x320.. (+0x10).
    uint8_t *const dA = sc, *const dB = sc + 0x54;
    CDynArray *const pA = (CDynArray *)(sc + 0x100);
    CDynArray *const pB = (CDynArray *)(sc + 0x118);
    uint8_t *const recA = sc + 0x140, *const recB = sc + 0x230;
    char *const nameA = (char *)(sc + 0x320);      // "NM"
    char *const nameB = (char *)(sc + 0x330);      // "NM" or "NMZ"
    char *const pwA   = (char *)(sc + 0x340);      // "P"
    char *const pwB   = (char *)(sc + 0x350);      // "P" (blob B may store NULL)
    char *const playA = (char *)(sc + 0x360);      // "PP"
    char *const playB = (char *)(sc + 0x370);      // "PP" or "PPZ"
    nameA[0] = 'N'; nameA[1] = 'M'; nameA[2] = 0;
    nameB[0] = 'N'; nameB[1] = 'M'; nameB[2] = 0;
    pwA[0] = 'P'; pwA[1] = 0;
    pwB[0] = 'P'; pwB[1] = 0;
    playA[0] = 'P'; playA[1] = 'P'; playA[2] = 0;
    playB[0] = 'P'; playB[1] = 'P'; playB[2] = 0;

    // guid +0x08: identical 16 bytes in both blobs; one flipped in B on
    // guidDiff (the CMPSB arm 00418480).
    for (int b = 0; b < 16; b++)
        dA[0x08 + b] = dB[0x08 + b] = (uint8_t)(0x31u + 3u * (unsigned)b);
    if (arm == 5) dB[0x08 + 9] ^= 0x80;
    if (arm == 6) nameB[2] = 'Z';
    if (arm == 8) playB[2] = 'Z';
    *(uint32_t *)(dA + 0x30) = (uint32_t)(uintptr_t)nameA;
    *(uint32_t *)(dB + 0x30) = (uint32_t)(uintptr_t)nameB;
    *(uint32_t *)(dA + 0x34) = (uint32_t)(uintptr_t)pwA;
    // arm 12 keeps blob B's password NULL: exercises Assign's NULL-source
    // +0x34 branch (00405de0..e2f stores 0, no realloc) and FreeStrings'
    // skip (00405c63 TEST) on the EQUAL path.
    *(uint32_t *)(dB + 0x34) = (arm == 12) ? 0u : (uint32_t)(uintptr_t)pwB;

    // player arrays: pData into the scratch record tables, nElemSize =
    // 0x50 so 0x00416080 strides correctly; arm 9 -> desc+0x50 = 0 both
    // sides (GetCountSafe 0x00416060 NULL-safe -> counts equal 0 == 0),
    // arm 11 -> pData NULL with count 1 (CopyByIndex p==0 -> return 0),
    // arm 10 -> count knob from st.rand on list2's array only.
    int nP1 = 1, nP2 = 1;
    if (arm == 10) nP2 = (int)st.range(0, 2);
    pA->pData = (arm == 11) ? NULL : (void *)recA;
    pB->pData = (arm == 11) ? NULL : (void *)recB;
    pA->nCount = nP1; pA->nElemSize = 0x50; pA->nCapacity = 2;
    pB->nCount = nP2; pB->nElemSize = 0x50; pB->nCapacity = 2;
    *(uint32_t *)(dA + 0x50) = (arm == 9) ? 0u : (uint32_t)(uintptr_t)pA;
    *(uint32_t *)(dB + 0x50) = (arm == 9) ? 0u : (uint32_t)(uintptr_t)pB;
    for (int r = 0; r < 2; r++) {                 // fill both record slots
        char *snA = (char *)(recA + (size_t)r * 0x50 + 0x08); // szShortName
        char *snB = (char *)(recB + (size_t)r * 0x50 + 0x08);
        for (int k = 0;; k++) if ((snA[k] = playA[k]) == 0) break;
        for (int k = 0;; k++) if ((snB[k] = playB[k]) == 0) break;
    }

    // slot tables and list counts: countDiff arm 4 (session-count
    // mismatch, checked before any desc is read at 00418401) and
    // player-count mismatch (arm 10) are covered here/at the arrays.
    // arm 12 uses TWO sessions per list so the session-loop increment /
    // reload path (004185fe..0041860d, and the EBX/EDI/EDI reload at
    // 00418428) actually runs: both slots point at the same A/B blobs.
    a1->pData = slot;     a1->nCount = (arm == 3) ? 0 : (arm == 12 ? 2 : 1);
    a1->nElemSize = 4; a1->nCapacity = 2;
    a2->pData = slot + 2; a2->nCount = (arm == 3) ? 0 : (arm == 4 ? 2 : (arm == 12 ? 2 : 1));
    a2->nElemSize = 4; a2->nCapacity = 2;
    slot[0] = (arm == 7) ? 0u : (uint32_t)(uintptr_t)dA;   // NULL slot arm
    slot[1] = (uint32_t)(uintptr_t)dA;
    slot[2] = (uint32_t)(uintptr_t)dB;
    slot[3] = (uint32_t)(uintptr_t)dB;
    l1->pArray = a1; l2->pArray = a2;
    l1->bOwnsElements = 1; l2->bOwnsElements = 0;   // 0x004183a0 never reads +0x04

    // arm table / expected return (all 13 arms, zero faults):
    //   0 NULL,NULL -> 1     1 NULL,list -> 0      2 list,NULL -> 0
    //   3 both empty (nCount 0) -> 1               4 session counts 1v2 -> 0
    //   5 guid byte differs -> 0                   6 session name differs -> 0
    //   7 slot[0] NULL -> GetSessionDesc 0 -> 0    8 player name differs -> 0
    //   9 desc+0x50 NULL both -> player counts 0==0, loop skipped -> 1
    //  10 player counts 1 vs st.range(0,2) knob -> 0 when knob != 1, else 1
    //  11 pData NULL with count 1 -> CopyByIndex 0 -> 0
    //  12 equal, one player each, blob B password NULL -> 1
    const bool expect1 = (arm == 0 || arm == 3 || arm == 9 || arm == 12 ||
                          (arm == 10 && nP2 == 1));
    int32_t r = st.call<Fn>(wizard, (arm == 1) ? NULL : l1,
                            (arm == 0 || arm == 2) ? NULL : l2);
    st.ret(r);
    st.ret(r == (expect1 ? 1 : 0));
}

// RE_SELFTEST_SKIP(0x00418660): CNetConnectionWizard_RefreshGameSessions -
// thiscall(wizard, {hDlg, bSynchronous}, RET 8; pack asm 00418660..
// 00418859 THIS session). Sync arm (bSynchronous != 0): LoadCursorA
// [0x006006e0] IDC_WAIT (0x7f02) + SetCursor [0x006006dc] (00418674..87),
// and the 0x00418340 worker body inline: CALL 0x004165c0 DirectPlay
// enumerate (004186b0), g_LastDPlayError_5743fc 0x88770118 -> +0xc8
// (004186c1..cd), CALL 0x00416850 sort (004186d8). Async arm: CALL
// 0x005287c0 (_beginthreadex twin, ADD ESP,0xc after - spawns a real OS
// thread running 0x00418340) at 004187d7 / 0041883c, CMP EAX,-1 failure
// rollback. Both arms then the GATED 0x004183a0 compare (004186ff/
// 0041877b), DPGameSessionList_Destroy 0x00416c00 with bFreePlayers=1
// (gated chunk 1), +0xcc/+0xd0 swap, tree fill 0x00418b40 (skipped here)
// and buttons 0x00418e10, and the net-cancel RegisterWindowMessageA
// (0x00542198) + PostMessageA [0x006006bc] leftover-stack call (004187f8.
// .08). DirectPlay + OS thread + HWND rule.

// RE_SELFTEST_SKIP(0x00418860): CNetConnectionWizard_InitJoinGamePage -
// thiscall(wizard, {hDlg}, RET 4; pack asm 00418860..00418ab8 THIS
// session). DirectPlay provider bring-up: CALL 0x00416290 CDirectPlay-
// Lobby_ReleaseDirectPlayInstance (0041886d, ECX=[wizard+4], EDI=wizard+
// 0x74) then CALL 0x00416200 InitializeProviderByName (00418881, name =
// EDI+0x10, flags [wizard+0x70]); the provider-class probe CALL
// 0x004182d0 -> +0xc4 (004188ab). Error arm: GetParent [0x006006d0]
// (00418893) + ReportError 0x00419700 with string 0x00542130 (Message-
// Box wall, later chunk). Image list: 0x00523420 malloc(4) cell at
// +0xe4 + CALL [0x00600494] ImageList_Create(25,25,ILC_MASK,4,4)
// (004188c4..94, gated 0x00418ac0/0x00418ae0 add CLOSEDGAME 0x005421b8/
// mask 0x005421c4, OPENGAME(+mask) and "locked"-icon PLAYER 0x005421e4/
// 0x005421d4 via [0x005421ac]-loaded names), gate
// ImageList_GetImageCount == 3 (00418993..af CALL [0x00600490]); second
// malloc cell +0xe0 (004189f3) + GetDlgItem [0x006006b4] 0x3ef/0x3ea +
// SendDlgItemMessageA [0x006006b8] (0xc5/0x3f edit limit, 0x0c, 0x1109)
// (004189c0..00418a3b); resets +0xc8/+0xcc/+0xd0, +0xd4=1/+0xd8=0, CALL
// 0x00418660 sync refresh (00418a69, skipped above); GetDlgItem
// [0x006006a8] 0x3ef, and when [0xc4] != 0 EnableWindow [0x006006ec]
// (0xfa0,1) + GetDlgItem 0x3f2 + ShowWindow [0x006006e8]/[0x006006e4]
// (00418a83..ac). Heap + DirectPlay + HWND rule.

// CImageListWrapper_AddBitmap (0x00418ac0, thiscall ECX = this =
// pointer to the wrapped HIMAGELIST cell, stack {hbmImage, hbmMask},
// RET 8; pack asm 00418ac0..00418add THIS session): EAX = [ECX];
// 0 -> OR EAX,-1 -> -1 (00418ada); else the leftover-stack ImageList_
// Add: PUSH mask, PUSH image, PUSH EAX(list) then CALL [0x00600498]
// (comctl32!ImageList_Add, stdcall RET 16 pops all four, no ADD ESP -
// RET 0x8 here pops only the two stack args). GATE with real handles:
// the harness exe IS the game copy, so LoadBitmapA((HINSTANCE)
// 0x00400000, "CLOSEDGAME"/"CLOSEDGAMEMASK" - .rdata 0x005421b8/
// 0x005421c4 names, but the body passes equal literal strings;
// FindResource compares by name CONTENT) and an image list made exactly
// as 004188d4..8dc (25,25,ILC_MASK,4,4). The body calls comctl32 through
// the EXE's own IAT slots - [0x00600494] ImageList_Create / [0x00600490]
// ImageList_GetImageCount (slots named in d3dapp.cpp:1608-1626 and used
// by the original at 004188dc / 004189a0 THIS session): adding plain
// commctrl calls here would break the link, because the selftest unit
// list of build.ps1:347 links WITHOUT -lcomctl32 (first build attempt
// THIS session: undefined reference `_imp__ImageList_Create@20'). The
// lists are LEAKED on purpose (ImageList_Destroy has no slot and no
// import either; <= 8+6 lists + their copies per side - bounded GDI).
// Handles are process state, never compared; the st.buf cell is zeroed
// before the buffer compare. st.ret packs: fixture truth, the return
// value, and ImageList_GetImageCount after the call (1 = the add landed,
// 0 = it did not). 8 cases, 4 arms x 2.
RE_SELFTEST(0x00418ac0, "CImageListWrapper_AddBitmap", 8)
{
    typedef int (__attribute__((thiscall)) *Fn)(HIMAGELIST *, HBITMAP, HBITMAP);
    typedef HIMAGELIST (__stdcall *ILCreate_t)(int, int, UINT, int, int);
    typedef int (__stdcall *ILCount_t)(HIMAGELIST);
    HIMAGELIST hml = (*(ILCreate_t *)(uintptr_t)0x00600494)(25, 25, 1 /*ILC_MASK*/, 4, 4);
    HBITMAP hbm = LoadBitmapA((HINSTANCE)(uintptr_t)0x00400000, "CLOSEDGAME");
    HBITMAP hbmMask = LoadBitmapA((HINSTANCE)(uintptr_t)0x00400000, "CLOSEDGAMEMASK");
    st.ret((uintptr_t)(hml != NULL) + 2u * (uintptr_t)(hbm != NULL) +
           4u * (uintptr_t)(hbmMask != NULL));     // fixture truth (equal both sides)
    HIMAGELIST *cell = (HIMAGELIST *)st.buf(0, 4);
    const int arm = st.index % 4;
    *cell = (arm == 2) ? 0 : hml;                  // 00418ac2 TEST EAX / 00418ada -1
    const HBITMAP mask = (arm == 3) ? (HBITMAP)NULL : hbmMask;
    int r = st.call<Fn>(cell, hbm, mask);
    st.ret(r);
    st.ret(hml ? (*(ILCount_t *)(uintptr_t)0x00600490)(hml) : -1);  // arm truth:
    // arms 0/1 (cell ok, real mask) -> >=0/1; arm 2 (cell NULL) -> -1/0
    // (00418ada); arm 3 (NULL mask in an ILC_MASK list) -> comctl
    // rejects -> -1/0.
    *cell = 0;                                     // handle value: normalize
    if (hbm) DeleteObject(hbm);
    if (hbmMask) DeleteObject(hbmMask);
}

// CImageListWrapper_LoadAndAddBitmap (0x00418ae0, thiscall ECX = pointer
// to the wrapped HIMAGELIST cell, stack {hInstance, name, maskName},
// RET 0xc; pack asm 00418ae0..00418b3c THIS session): PUSH ECX saves
// `this` (00418ae0); LoadBitmapA [0x006006f0] name (00418af9), the mask
// loaded only when maskName != 0 (00418b01..0b); -1 unless
// hbmImage != 0 AND (maskName == 0 || hbmMask != 0) AND [this] != 0
// (00418b0d..21), else the same leftover-stack ImageList_Add (00418b23.
// .26) and RET with EAX = the index. NOTE: the failure arms LEAK the
// already-loaded HBITMAPs - the original never DeleteObject's (kept
// verbatim in d3dapp.cpp:1793). The body therefore brackets the call
// with GetGuiResources(GR_GDIOBJECTS) and st.ret's the DELTA (a count,
// never a handle value): 2 (both added/leaked) on add arms, 1 on the
// single-load failures, 0 when nothing loads. Real resources make the
// add arms actually add (see the 0x00418ac0 gate for the mechanism).
// 6 cases, 6 arms.
RE_SELFTEST(0x00418ae0, "CImageListWrapper_LoadAndAddBitmap", 6)
{
    typedef int (__attribute__((thiscall)) *Fn)(HIMAGELIST *, HINSTANCE, LPCSTR, LPCSTR);
    typedef HIMAGELIST (__stdcall *ILCreate_t2)(int, int, UINT, int, int);
    typedef int (__stdcall *ILCount_t2)(HIMAGELIST);
    HIMAGELIST hml = (*(ILCreate_t2 *)(uintptr_t)0x00600494)(25, 25, 1 /*ILC_MASK*/, 4, 4);
    st.ret((uintptr_t)(hml != NULL));
    HIMAGELIST *cell = (HIMAGELIST *)st.buf(0, 4);
    const int arm = st.index;
    const char *nm = "CLOSEDGAME", *mk = "CLOSEDGAMEMASK";
    if (arm == 1 || arm == 5) mk = NULL;           // no mask arg
    if (arm == 2 || arm == 5) nm = "NOSUCHRESOURCE";
    if (arm == 3) mk = "NOSUCHRESOURCE";
    *cell = (arm == 4) ? 0 : hml;                  // 00418b1f gate
    const HINSTANCE hInst = (arm & 1) ? NULL : (HINSTANCE)(uintptr_t)0x00400000;
    // hInst NULL also resolves to the process exe (the game copy), so
    // the loadable names load on both spellings.
    const uint32_t gdi0 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    int r = st.call<Fn>(cell, hInst, nm, mk);
    st.ret(r);
    st.ret(hml ? (*(ILCount_t2 *)(uintptr_t)0x00600490)(hml) : -1);
    st.ret((int32_t)(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) - gdi0));
    // arm truth: 0 add (idx, count 1, leak 2), 1 maskName NULL add (same,
    // leak 1), 2 bad image (idx -1, mask still loaded, leak 1), 3 bad
    // mask (idx -1, image loaded, leak 1), 4 no list (idx -1, leak 2),
    // 5 bad image name AND maskName NULL (idx -1, leak 0; hInst NULL).
    *cell = 0;                                     // handle value: normalize
}

// RE_SELFTEST_SKIP(0x00418b40): CNetConnectionWizard_PopulateSession-
// TreeView - thiscall(wizard), RET 0 (bare C3 at 00418dfd, SUB ESP,0x1b8
// frame; pack asm 00418b40..00418e04 THIS session). Opens with CALL
// 0x00419150 CNetConnectionWizard_SaveTreeViewSelection (00418b49) and
// closes with CALL 0x00419290 RestoreTreeViewSelection (00418dec) - both
// later 136e chunks whose whole behaviour is SendMessageA [0x006006b8]
// TVM_GETNEXTITEM/TVM_GETITEMA/TVM_SELECTITEM against **(wizard+0xe0).
// Body: TVM_DELETEITEM 0x1101/TVI_ROOT (00418b54..63), then per session
// via the gated 0x00416910/0x00416930/0x00416060/0x00416080: icon pick
// dwCurrentPlayers==dwMaxPlayers -> +0xe8 closed (00418bc1..cf) else
// scan players for bIsGroup ([rec+0]=0x00418c15) named "locked"
// (0x005421f0, strcmp loop 00418c2c..55) -> +0xe8 else +0xec open;
// TVINSERTSTRUCTA built by REP MOVSD of 0xa dwords from the inline
// template at 00418c88..cc (mask 0x2f, state 0x2, lParam = session i)
// then TVM_INSERTITEMA 0x1100 (00418cd4); per non-group player a second
// 0x1100 with the 0x27/lParam -1 template (00418d75..99); TVM_EXPAND
// 0x1102/TVE_EXPAND=2 on the session item (00418db2..c3); FreeStrings
// 0x00405c50 per session (00418dcd). Every interesting value (the
// hPrevParent/hPrevAfter HTREEITEM chain, the insert return) is the
// TreeView window's answer, not the function's: HWND rule.

// ===========================================================================
// 136e batch 1 chunk 3 (session 370): blind audit of d3dapp.cpp
// 0x00418e10..0x004199f0 (8 hooks): 3 gates (ReportError, the message-queue
// map Ctor/Dtor) + 5 HWND/PropertySheet/DirectPlay skips at the end.
// The heap gates follow the 136d recipe (st_net_transport.cpp:5015):
// SmartHeap is live on both sides, bodies get real blocks from the exe thunk
// 0x005230f0, st.ignore(0x0056f920, 0x400) covers its control block, and only
// DERIVED values are compared (never a fresh pointer). Q52: 24 heap cases =
// 48 heap case-sides; the full-suite margin was re-checked after this chunk.
// ===========================================================================

// Recorder for the wizard's NetErrorCallbackFn. 0x0041970f is CALL EAX with
// the arguments in REGISTERS - 0041970b MOV ECX,[ESP+4] (lpText) and
// 00419707 MOV EDX,[ESP+0xc] (uType), no PUSH and no ADD ESP around the call,
// so the callback pops only its return address: __attribute__((fastcall)),
// the same spelling as NetErrorCallbackFn (d3dapp.cpp:386) and as the call in
// the rebuilt body (d3dapp.cpp:2309). It copies the string it is handed, so
// the callback's arguments are compared as BYTES, not as registers.
static char *g_re_cb_out;
static uint32_t g_re_cb_type, g_re_cb_len;
static void __attribute__((fastcall)) re_st_record_error_cb(const char *pszText, uint32_t uType)
{
    uint32_t n = 0;
    while (n < 63 && pszText[n]) { g_re_cb_out[n] = pszText[n]; ++n; }
    g_re_cb_out[n] = 0;
    g_re_cb_type = uType;
    g_re_cb_len = n;
}

// 0x00419700 CNetConnectionWizard_ReportError (thiscall ECX=this,
// E+4 = lpText, E+8 = hWnd, E+0xc = uType, RET 0xc at 00419711 AND 0041972e;
// asm 00419700..2e THIS session): [ECX+0x6c] (m_pfnErrorCallback) set ->
// callback(lpText, uType) in ECX/EDX (00419707..0f) and return; else
// MessageBoxA [0x006006c8](hWnd, lpText, 0x00542120 "Network Error", uType)
// (00419714..28, the same title the cleanup path passes at 00419065).
// Only the callback arm is exercised. The MessageBoxA arm (00419714..2e) is
// unreachable from a case: a modal dialog would block the harness, and with
// the stand-in owner handle it faults inside WOW64 user32 on BOTH sides -
// measured this session, the first version of this gate armed the callback in
// half of the cases and reported "all 16 cases faulted the same way ... the
// original at 727b8dcc" (a user32 address, not exe code), i.e. BAD. That arm
// is therefore documented here instead of gated (the HWND rule).
// lpText is a real exe .rdata string (the harness process IS a private
// strat.exe copy, selftest.h:3-6): 0x00542198 / 0x005421f8 are the two texts
// the wizard's own error paths push (00418f5x cleanup path pushes 0x005421f8
// with type 0x10, see the skip block below).
RE_SELFTEST(0x00419700, "CNetConnectionWizard_ReportError", 16)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, const char *, void *, uint32_t);
    void *wiz = st.buf(0, 0x90);                      // wizard stand-in (+0x6c is the field it reads)
    st.fill(wiz, 0x90);                               // only +0x6c is read (00419700)
    g_re_cb_out = (char *)st.buf(1, 64);
    st.fill(g_re_cb_out, 64);
    *(void **)((char *)wiz + 0x6c) = (void *)&re_st_record_error_cb;
    const char *text = (const char *)(uintptr_t)((st.index & 2) ? 0x00542198 : 0x005421f8);
    uint32_t uType = st.range(0, 0x40);               // MB_* bits, 0..64
    g_re_cb_type = 0xa5a5a5a5u;                       // "callback not called" marker
    g_re_cb_len = 0xa5a5a5a5u;
    st.call<Fn>(wiz, text, (void *)(uintptr_t)0x0041a410, uType);
    st.ret(g_re_cb_type);                             // EDX at 0041970f
    st.ret(g_re_cb_len);                              // strlen of the ECX string
    st.ret(g_re_cb_type == 0xa5a5a5a5u);              // oracle: the callback ran
    // buffer 1 (the copied text) and buffer 0 (+0x6c untouched by the body)
    // are compared by the harness itself (selftest.cpp:731).
}

// SSlabBlockArray (d3dapp.cpp:2321) is TU-private there and only
// forward-declared in shared_structs.h, so the two gates below read its
// fields as raw dwords. Offsets are proven by the asm of BOTH functions: the
// Ctor stores the 0x20 block ARRAY at [slab+0x00] (0041991e MOV [ESI],EAX)
// and the zeroed COUNT at +0x04 (0041992f MOV [ESI+4],EDI); the Dtor reads
// the COUNT at +0x04 and the ARRAY at +0x00 (00419a04 MOV EDI,[EAX+4];
// 00419a13 MOV EAX,[EAX]; ascending block loop at 00419a1b).
#define SLAB_D(p, off) (*(uint32_t *)((char *)(uintptr_t)(p) + (off)))
#define ST_MQ_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // the ctor's allocator (004198fb/914/951/9a3 CALL 0x005230f0); same spelling as ST_NT_MALLOC, st_net_transport.cpp:5031
#define ST_MQ_FREE   ((void (*)(void *))(uintptr_t)0x00523220)    // the dtor's free (004199f9 CALL 0x00523220)

// 0x004198e0 CNetMessageQueueMap_Ctor (thiscall ECX=this, E+4 = pOwner,
// RET 4; asm 004198e0..9df THIS session): +0x00 = pOwner (004198ee),
// +0x08/+0x14 = 0x80 block caps (004198f1/947), +0x04/+0x10 = 0 free heads,
// then two malloc(0x18) slab descriptors each holding a malloc(0x20) block
// array (004198ec..142, 00419945..993; a NULL malloc -> NULL descriptor, and
// a NULL array -> free(descriptor) + NULL), +0x1c = 0x200 buckets
// (0041999b/9a0), +0x20 = malloc(0x800) zeroed by REP STOSD (004199b4),
// +0x24 = the bucket mask: EBX = 0x200 >> 1 until the low bit is set
// (004199b6..bb SAR/TEST/JZ) -> == 1 -> uBucketCount-1 = 0x1ff (004199c8),
// else 0 (004199d3); returns this (004199da MOV EAX,EBP).
// The map struct itself is malloc'ed, NOT an st.buf: the ctor stores fresh
// heap pointers in it and st.buf contents ARE compared between the sides
// (selftest.cpp:731) while the addresses differ per side. The 5 allocations
// of the 1998 ctor are handed back through the exe's own free thunk and
// re-allocated: the two 0x20 arrays and the two 0x18 descriptors share a size
// class, so each pair is checked as "is one of the two freed blocks" - a
// skipped free would hand back a fresh address instead.
RE_SELFTEST(0x004198e0, "CNetMessageQueueMap_Ctor", 12)
{
    typedef CNetMessageQueueMap *(__attribute__((thiscall)) *Fn)(CNetMessageQueueMap *, void *);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    CNetMessageQueueMap *m = (CNetMessageQueueMap *)ST_MQ_MALLOC(0x40);
    st.ret(m != NULL);
    if (!m) return;                                   // harness VA exhaustion, not a code difference
    memset(m, 0xa5, 0x40);                            // same bytes both sides: every field must be rewritten
    void *owner = st.buf(0, 8);
    st.fill(owner, 8);
    CNetMessageQueueMap *r = st.call<Fn>(m, owner);
    st.ret(r == m);                                   // 004199da MOV EAX,EBP
    st.ret(m->pOwner == owner);                       // 004198ee
    st.ret(m->pFreeEntryHead == NULL);                // 004198f8
    st.ret(m->uEntryBlockCap);                        // 0x80 (004198f1)
    st.ret(m->pFreePacketHead == NULL);               // 0041994e
    st.ret(m->uPacketBlockCap);                       // 0x80 (00419947)
    st.ret(m->uBucketCount);                          // 0x200 (004199a0)
    st.ret(m->uBucketMask);                           // 0x1ff (004199c8) / 0 (004199d3)
    void *es = m->pEntrySlabs, *ps = m->pPacketSlabs;
    uint32_t *bkD = (uint32_t *)(uintptr_t)m->ppBuckets;
    st.ret(es != NULL); st.ret(ps != NULL); st.ret(bkD != NULL);
    for (int i = 0; i < 2; ++i) {                     // both descriptors must match
        void *s = i ? ps : es;
        if (!s) { st.ret(6); continue; }
        st.ret(SLAB_D(s, 0x04));                      // nCount 0 (0041992f/980)
        st.ret(SLAB_D(s, 0x08));                      // nGrowStep 4 (00419932/983)
        st.ret(SLAB_D(s, 0x0c));                      // nCapacity 8 (00419935/986)
        st.ret(SLAB_D(s, 0x10));                      // nInitialCap 4 (0041993c/98d)
        st.ret(SLAB_D(s, 0x14));                      // 0 (0041993f/990)
        st.ret(SLAB_D(s, 0x00) != 0);                 // the 0x20 block array (0041991e/96f)
    }
    uint32_t nz = 0, sum = 0;
    if (bkD) for (int i = 0; i < 0x200; ++i) if (bkD[i]) { ++nz; sum += bkD[i] & 0xff; }
    st.ret(nz); st.ret(sum);                          // 004199b4 REP STOSD zeroes 0x800
    void *orig[5] = { (void *)bkD, es ? (void *)(uintptr_t)SLAB_D(es, 0x00) : NULL, es,
                      ps ? (void *)(uintptr_t)SLAB_D(ps, 0x00) : NULL, ps };
    uint32_t osz[5] = { 0x800, 0x20, 0x18, 0x20, 0x18 };
    int partner[5] = { 0, 3, 4, 1, 2 };               // same size class: 1<->3, 2<->4
    for (int i = 0; i < 5; ++i) {                     // free + re-alloc each block
        if (!orig[i]) { st.ret(0); continue; }        // malloc failed (harness VA, see above)
        ST_MQ_FREE(orig[i]);
        void *p = ST_MQ_MALLOC(osz[i]);
        st.ret(p == orig[i] || p == orig[partner[i]]);
        ST_MQ_FREE(p);
    }
    ST_MQ_FREE(m);
}

// 0x004199f0 CNetMessageQueueMap_Dtor (thiscall ECX=this, RET 0 with a bare
// C3 at 00419a98; asm 004199f0..a98 THIS session). Reads ONLY +0x20, +0x18
// and +0x0c and frees in this exact order:
//   buckets            004199f5..9f9  PUSH [EBX+0x20]; CALL 0x00523220
//   packet blocks      00419a15..a2c  EDI = [EBX+0x18]+4 (COUNT, signed:
//                                    00419a17 TEST/JLE skips <= 0),
//                                    EAX = [EBX+0x18]+0 (ARRAY), ASCENDING
//                                    loop 00419a1b (MOV ECX,[ESI]; free; +4)
//   packet array       00419a2c..a3f  only if the descriptor and [desc] != 0
//   packet descriptor  00419a42..a48
//   entry blocks       00419a4b..a74  same shape on +0x0c
//   entry array        00419a76..a89  guarded the same way
//   entry descriptor   00419a8c..a92
// It never writes the map (checked by recording the 5 dwords it must leave
// alone). Every block of the fixture comes from the exe's own allocator with a
// DISTINCT size, so after the call a malloc of that size can only return the
// cell the entry just freed - a skipped, added or extra free flips a boolean.
// (If SmartHeap ever stopped recycling same-size cells the booleans would go
// false on BOTH sides: weak, never wrong.) Arms: all allocated; counts 0 (the
// block loops skipped); one negative count (00419a5f JLE); both descriptors
// NULL (00419a04/00419a4e JZ); block arrays NULL with count 0 (00419a35/
// 00419a7d JZ). Not exercised: free(NULL) for the bucket array - unreachable,
// because the Ctor faults in its own REP STOSD (004199b4) when malloc(0x800)
// fails - and a positive count with a NULL array, which faults in the original
// at 00419a1b (MOV ECX,[ESI]); a faulting arm could not be told apart from a
// harness OOM.
RE_SELFTEST(0x004199f0, "CNetMessageQueueMap_Dtor", 12)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetMessageQueueMap *);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    CNetMessageQueueMap *m = (CNetMessageQueueMap *)ST_MQ_MALLOC(0x40);
    st.ret(m != NULL);
    if (!m) return;
    memset(m, 0xa5, 0x40);                            // untouched fields stay 0xa5a5a5a5
    void *freen[12]; uint32_t fsz[12]; int nfree = 0; // the map's blocks, in free order
    const int32_t arm = (int32_t)(st.index % 5);
    int32_t pc = 0, ec = 0;
    bool havePs = true, havePa = true, haveEs = true, haveEa = true;
    switch (arm) {
        case 0:  pc = 2; ec = 3; break;
        case 2:  pc = 1; ec = -1; break;              // signed loop gate 00419a5f
        case 3:  havePs = false; haveEs = false; break;
        case 4:  havePa = false; haveEa = false; break;
        default: break;                               // counts 0, arrays valid
    }
    // buckets: malloc'd first, freed first (004199f5).
    void *buckets = ST_MQ_MALLOC(0x800); st.ret(buckets != NULL);
    if (buckets) { freen[nfree] = buckets; fsz[nfree++] = 0x800; }
    void *ps = NULL, *es = NULL, *pa = NULL, *ea = NULL;
    if (havePs) { ps = ST_MQ_MALLOC(0x28); st.ret(ps != NULL); }
    if (havePa && ps) { pa = ST_MQ_MALLOC(0x3c); st.ret(pa != NULL); }
    if (haveEs) { es = ST_MQ_MALLOC(0x18); st.ret(es != NULL); }
    if (haveEa && es) { ea = ST_MQ_MALLOC(0x34); st.ret(ea != NULL); }
    for (int i = 0; i < pc; ++i) {                    // packet blocks, ascending
        uint32_t sz = 0x200 + 0x14u * (uint32_t)i;
        void *b = ST_MQ_MALLOC(sz); st.ret(b != NULL);
        if (pa) ((void **)pa)[i] = b;
        if (b) { freen[nfree] = b; fsz[nfree++] = sz; }
    }
    if (pa) { freen[nfree] = pa; fsz[nfree++] = 0x3c; }
    if (ps) { freen[nfree] = ps; fsz[nfree++] = 0x28; }
    for (int i = 0; i < ec; ++i) {                    // entry blocks, ascending
        uint32_t sz = 0x100 + 0x14u * (uint32_t)i;
        void *b = ST_MQ_MALLOC(sz); st.ret(b != NULL);
        if (ea) ((void **)ea)[i] = b;
        if (b) { freen[nfree] = b; fsz[nfree++] = sz; }
    }
    if (ea) { freen[nfree] = ea; fsz[nfree++] = 0x34; }
    if (es) { freen[nfree] = es; fsz[nfree++] = 0x18; }
    if (ps) { SLAB_D(ps, 0x00) = (uint32_t)(uintptr_t)pa; SLAB_D(ps, 0x04) = (uint32_t)pc; }
    if (es) { SLAB_D(es, 0x00) = (uint32_t)(uintptr_t)ea; SLAB_D(es, 0x04) = (uint32_t)ec; }
    m->ppBuckets = (CNetMessageQueueEntry **)(uintptr_t)buckets;
    m->pPacketSlabs = (SSlabBlockArray *)(uintptr_t)ps;   // incomplete in shared_structs.h
    m->pEntrySlabs = (SSlabBlockArray *)(uintptr_t)es;
    st.call<Fn>(m);                                   // RET 0; the ESP and
                                                      // EBX/ESI/EDI/EBP checks
                                                      // come from st.call itself
    for (int off = 0; off < 0x28; off += 4)           // +0x0c/+0x18/+0x20 are read
        if (off != 0x0c && off != 0x18 && off != 0x20)
            st.ret(*(uint32_t *)((char *)m + off));   // and must not be written
    for (int i = 0; i < nfree; ++i) {                 // the frees really happened
        void *p = ST_MQ_MALLOC(fsz[i]);
        st.ret(p == freen[i]);
        ST_MQ_FREE(p);
    }
    // Oracle self-check (st.side exists so a body can state a harness
    // property, not only compare sides): the probe booleans above only have
    // power when the exe allocator hands a freed cell back for the same size.
    // A block the map never owned proves that here - it must NOT come back
    // while allocated and MUST come back once we free it ourselves. If it
    // does not, side 1 records one value more than side 0 and the gate goes
    // red instead of passing on an empty oracle.
    void *notInMap = ST_MQ_MALLOC(0x400);
    void *q1 = ST_MQ_MALLOC(0x400);
    st.ret(notInMap != NULL && q1 != notInMap);       // still ours: cannot be reused
    ST_MQ_FREE(q1);
    ST_MQ_FREE(notInMap);
    void *q2 = ST_MQ_MALLOC(0x400);
    if (st.side == 1 && notInMap && q2 != notInMap) st.ret(0xbadb0f52u);
    st.ret(q2 == notInMap);                           // the recycler is live
    ST_MQ_FREE(q2);
    ST_MQ_FREE(m);
}

// RE_SELFTEST_SKIP(0x00418e10): CNetConnectionWizard_UpdateWizardButtons -
// thiscall(this, hDlg at E+4; ESI = hDlg from 00418eee), RET 4 (00418f41);
// pack asm 00418e10..00418f41 THIS session (SUB ESP,0x2c; bCanFinish local at
// E-0x2c: written 0 at 00418e21, 1 at 00418ee2, 0 at 00418f0f, read at
// 00418eea/00418f17). Every value it decides on is a TreeView window answer:
// TVM_GETNEXTITEM 0x110a/TVGN_CARET 9 on **(this+0xe0) (00418e2f..41),
// TVM_GETITEMA 0x110c with mask 4 and the -1 "player item" test on TVITEMA
// lParam at +0x24 (00418e80 CMP [ESP+0x38],-0x1; the 0xa-dword struct is the
// 0x28-byte TVITEMA, so lParam +0x24 and iImage +0x18 are both right),
// TVGN_PARENT 3 (00418e87..9a), then mask 2 and iImage vs this+0xec, the
// closed-game icon index the gated 0x00418860 group setup stores (00418ea0..
// 00418ee2), then SendDlgItemMessageA [0x006006d4](hDlg, 0x3ef,
// WM_GETTEXTLENGTH 0xc1, 0, 0) at 00418f05, and the PSM_SETWIZBUTTONS 0x470
// post: GetParent [0x006006d0] is PUSHed on top of the three dwords already
// stacked (flags 5/9 at 00418f1f..23, 0, 0x470) so they become
// PostMessageA [0x006006bc] arguments - the chunk-2 leftover-stack idiom. No
// window exists in the harness: HWND/PropertySheet rule. The rebuilt body
// (d3dapp.cpp:1935..1980) was compared field for field with that asm in this
// session (0xe0 double deref, +0xec, 0x3ef, 5 vs 9, RET 4): no mismatch.

// RE_SELFTEST_SKIP(0x00418f50): CNetConnectionWizard_CleanupOrFinishJoinGame
// - thiscall(this), E+4 = hDlg, E+8 = bFinish, RET 8 at 0041907f (return 0)
// and 00419144 (return 1); pack asm 00418f50..00419144 THIS session. The join
// arm (bFinish != 0, 00418f5f JZ skips the whole block) is the TreeView caret
// chain again (0x110a/9, 0x110c mask 4, TVGN_PARENT 3 - 00418f65..00419019)
// and hands the item's lParam to CNetProviderFactory_JoinGameSession
// 0x004169b0 (00419023..2d: ECX = [this+4] the lobby, pushes this+0x24 twice
// - the player name buffer - the index, and [this+0xcc]), storing the result
// at this+8. Failure takes GetParent [0x006006d0] and then the wizard's
// NetErrorCallbackFn at this+0x6c through CALL ESI (00419055) with ECX =
// 0x005421f8, EDX = 0x10 - the same register pair as the gated 0x00419700 -
// or MessageBoxA [0x006006c8](hParent, 0x005421f8, 0x00542120, 0x10)
// (00419063..70); BOTH arms return 0 immediately (00419057, 00419076)
// WITHOUT running the teardown. Success re-reads the edit control with
// SendDlgItem WM_GETTEXT 0xd / 0x3f into this+0x24 (00419082..91), then
// DPGameSessionList_Destroy 0x00416c00 twice (004190a3, 004190de - the
// +0xcc list always, the +0xd0 list only when non-NULL), a Sleep [0x00600570]
// (50 ms) loop while this+0xd8 != 0 (004190b2..c4), [0x006006f4](hDlg, 1)
// when this+0xc4 != 0, CDirectPlayLobby_ReleaseDirectPlayInstance 0x00416290
// when bFinish == 0 (00419106), and free 0x00523220 of this+0xe0/+0xe4 with
// both fields cleared (00419106..00419132). DirectPlay, dialogs and a timed
// wait: rule.

// RE_SELFTEST_SKIP(0x00419150): CNetConnectionWizard_SaveTreeViewSelection -
// thiscall(this), RET 0 (bare C3 at 0041928d) and always 1 in EAX
// (00419284); pack asm 00419150..0041928d THIS session (SUB ESP,0x28, the
// 0xa-dword REP STOSD TVITEMA at E-0x28). Caret 0x110a/9 (0041915d..71),
// TVM_GETITEMA mask 4 -> this+0xf4 = lParam (004191b4..bd), mask 1 -> the
// item text into this+0xf8 with cchTextMax 0x7f (004191c3..00419201, the
// first byte forced 0 at 004191d1), and when the saved index == -1
// (00419207) the parent 0x110a/3 plus its text into this+0x178 (00419210..
// 0041926b, byte 0 at 0041922d). Any failed step routes to 00419271 and
// zeroes this+0xf4 (00419277). Every saved value is the window's answer;
// its partner 0x00419290 (and the chunk-2 0x00418b40 that brackets this
// pair) is the same shape: HWND rule.

// RE_SELFTEST_SKIP(0x00419290): CNetConnectionWizard_RestoreTreeViewSelection
// - thiscall(this), RET 0, result = (hFound != 0) through XOR/TEST/SETNZ
// (0041964c..54); pack asm 00419290..0041965d THIS session (SUB ESP,0x184:
// the found item at E-0x184, the walk cursor at E-0x180, the child cursor at
// E-0x17c, two 0xa-dword TVITEMA and 128-byte text scratch). It walks
// TVGN_ROOT 5 / TVGN_NEXT 6 (0x110a) and inline-compares each item's
// TVIF_TEXT against this+0xf8 (strcmp loops 00419389..a7, 004194cd..f1,
// 0041958e..b7), gated on TVIF_PARAM >= 0 (00419321/0041945f JL) and on
// this+0xf4 >= 0 (004192a4 JL) or == -1 (004193df); the -1 case descends into
// TVGN_CHILD 4 / TVGN_NEXT 1 (004194fe..004195e0) looking for the player text
// in this+0xf8, falls back to the root item (00419611..31) and ends with
// TVM_SELECTITEM 0x110b / TVGN_CARET 9 (00419635..4a). HWND rule.

// RE_SELFTEST_SKIP(0x00419660): CWnd_CenterWindowOnParent - thiscall with
// ECX = the HWND itself (00419665 MOV ESI,ECX), RET 0 (bare C3 at 004196fe);
// pack asm 00419660..00416fe. GetParent [0x006006d0] (00419669); with a
// parent, GetWindowRect [0x006006ac] into the RECT at E-0x20 (0041967f),
// else left/top = 0 (0041968b/93) and right/bottom = GetSystemMetrics
// [0x00600760] SM_CXSCREEN/SM_CYSCREEN (0041969b/004196a3); own RECT at
// E-0x10 (004196af). The two SetWindowPos coordinates are
// (w.left - p.left - w.right + p.right) and the same pair on top/bottom,
// each then CDQ / SUB EAX,EDX / SAR EAX,1 (004196d3..da, 004196e9..ec) = C
// signed /2 (rounding toward zero, the +1 for negatives before the shift),
// and the identity w.left - w.right = -width makes them
// (p.right - p.left - width)/2: absolute, screen-relative - the original
// never adds p.left, and the rebuilt body (d3dapp.cpp:2288..2295) mirrors
// that expression exactly (checked against this asm in this session; it also
// keeps SWP_NOSIZE|SWP_NOZORDER = 5 and the two 0 sizes, 004196c7/004196d1/
// 004196dc/004196ef). Every input comes from GetWindowRect /
// GetSystemMetrics: HWND rule (the arithmetic has no other data source, so a
// gate could only re-test Win32).

// ===========================================================================
// 136e batch 1 chunk 4 (session 371): blind audit of d3dapp.cpp
// 0x00419aa0..0x0041a960 (8 hooks): 6 gates + 2 skips (entity spawn / physics).
// 0x00419cb0 Net_MsgEntryScalarDtor (thiscall ECX=this, E+4 = uFlags BYTE,
// RET 4; pack asm 00419cb0..cc7 THIS session): MOV AL,[ESP+4] / TEST AL,1 /
// JZ 00419cc4 - only bit 0 of the LOW byte is examined - then
// PUSH ESI; CALL 0x00523220 (Mem_Free) + ADD ESP,4, and both arms end with
// MOV EAX,ESI (the this pointer back) / POP ESI / RET 4. The rebuilt body
// (d3dapp.cpp:2594..2599) matches (flags&1, Mem_Free, returns this). The
// block itself is an st.buf? NO - it is malloc'ed, because the odd arm FREES
// it; the check is the chunk-3 recycler probe (a freed cell comes back for a
// malloc of the same size), with the st.side oracle so a dead probe goes red
// instead of passing.
// ===========================================================================
RE_SELFTEST(0x00419cb0, "Net_MsgEntryScalarDtor", 12)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    // DISTINCT size per case (3 classes) so the probe can only return THIS block.
    uint32_t sz = 0x20 + 0x14u * (uint32_t)(st.index % 3);
    void *e = ST_MQ_MALLOC(sz); st.ret(e != NULL);
    if (!e) return;
    memset(e, 0xa5, sz);
    uint32_t f = st.rand();                           // bits above 0 are ignored by both sides
    f = (f & ~0xffu) | (uint32_t)(st.index & 1);      // even/odd arm alternates
    void *r = st.call<Fn>(e, f);
    st.ret(r == e);                                   // 00419cc4 MOV EAX,ESI
    void *p = ST_MQ_MALLOC(sz);
    if (st.side == 1 && (f & 1) != 0 && p != e) st.ret(0xbadb0f52u); // oracle (chunk-3 idiom)
    st.ret(p == e);                                   // odd: freed at 00419cbc; even: still ours
    if (p && p != e) ST_MQ_FREE(p);                   // a fresh cell (even arm / harness VA)
    if ((f & 1) == 0) ST_MQ_FREE(e);                  // even: the dtor must not have freed it
    else if (p == e) ST_MQ_FREE(p);                   // odd: the probe took the freed cell back
}

// 0x00419aa0 CNetMessageQueueMap_PurgeStaleQueues (thiscall ECX=this,
// E+4 = uMaxAgeTicks, RET 4 at 00419aed and 00419bcc; pack asm 00419aa0..00419bcc
// THIS session). Cutoff at the REUSED arg slot [ESP+0x18] (= E+0x4, the
// asm.py "arg1" label is the partial-depth miscount: five PUSHes are in flight,
// the value lives in the caller's argument slot): starts 1 (00419aad), and
// nDiff = (int32)[[this]]->+0x24 - (int32)maxAge is used when CMP EAX,1 / JL
// fails (00419abe..c5), i.e. cutoff = max(1, ownerTick - maxAge) SIGNED.
// Iterator = malloc(8) at 00419ac9 (bucket at +0, cursor at +4; NULL -> return
// 0 at 00419ae6). Walk: cursor = cursor->+0x1c, then while NULL and bucket <
// count-1 advance to the next bucket head (00419b04..1c); NULL cursor ->
// free(iterator) at 00419bbb and return the count at slot E-0x4.
// Entry test [EBP+8] (uLastReceiveTick) UNSIGNED JA cutoff -> keep
// (00419b32); else free every packet node of the [EBP+4] chain through
// CNetTransformBST_FreeSubtreeToPool 0x00406a90 (post-order left +0x70,
// right +0x74, self: MOV [node],poolHead; poolHead at this+0x10 - verified in
// its asm this session: 00406a98/aa5/ab8..bd), clear +0x04 (00419b4f), unlink
// by key from bucket key&mask / DIV count (00419b56..99), CALL 0x00419cb0 with
// flag 0 (00419b9e - NO free), push the entry onto the free list
// ([entry] = pFreeEntryHead; head = entry; 00419bab..ae) and count++.
// The rebuilt body (d3dapp.cpp:2457..2527) was compared field for field against
// that asm THIS session (cutoff clamp, unsigned JA, +0x1c cursor link,
// ascending bucket walk, free-list order): NO mismatch.
// Fixture: everything in ONE st.buf (the map, the owner, buckets, entries,
// packet nodes) - the function stores no fresh heap pointer (the iterator is
// stack-local), so all st.buf addresses are equal on both sides and the
// harness compares every write (uKey clobber, pool links, bucket relinks).
// malloc/free churn is only the 8-byte iterator -> st.ignore of the SmartHeap
// control block. Derived checks: the RET nPurged, the free-entry list length
// and head, and the packet pool length and head (post-order makes the LAST
// chain node of the LAST purged entry the head).
RE_SELFTEST(0x00419aa0, "CNetMessageQueueMap_PurgeStaleQueues", 16)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetMessageQueueMap *, uint32_t);
    st.ignore(0x0056f920, 0x400);                     // the iterator's malloc(8) (Q52)
    uint8_t *F = (uint8_t *)st.buf(0, 0x1000);
    memset(F, 0, 0x1000);
    CNetMessageQueueMap *m    = (CNetMessageQueueMap *)(F + 0x000);
    uint8_t *owner            = F + 0x100;            // +0x24 = the owner tick (00419abb)
    uint32_t *buckets         = (uint32_t *)(F + 0x200);
    CNetMessageQueueEntry *en = (CNetMessageQueueEntry *)(F + 0x300);   // 6 entries, 0x20 each
    SNetPacketNode *pk        = (SNetPacketNode *)(F + 0x400);          // 9 nodes, 0x80 each
    m->pOwner = owner;
    m->ppBuckets = (CNetMessageQueueEntry **)(uintptr_t)buckets;

    const int sc = st.index % 8;
    uint32_t count = (sc == 4) ? 5u : 4u;
    uint32_t mask  = (sc == 4) ? 0u : 3u;             // sc 4: the DIV arm (00419b63)
    m->uBucketCount = count;
    m->uBucketMask = mask;
    uint32_t ownerTick = (sc == 6) ? 5u : 0x1000u + st.range(0, 0xff);
    *(uint32_t *)(owner + 0x24) = ownerTick;
    uint32_t maxAge = (sc == 6) ? 10u : st.range(0, 0x40);
    int32_t cutoff = (int32_t)ownerTick - (int32_t)maxAge;  // 00419abe SUB
    if (cutoff < 1) cutoff = 1;                        // 00419ac0 JL / 00419aad default 1

    // Scenario specs: entries 0..n-1 at (key, bucket), ticks around the cutoff.
    int n = 0;
    int bkt[6]; uint32_t key[6], tick[6]; int chain[6];
    // bkt[] is only the bucket the entry is CHAINED INTO; with mask 0 (sc 4) the
    // unlink re-computes the bucket as key % count, so the keys there satisfy
    // key % 5 == bkt[].
    switch (sc) {
        case 0: n = 0; break;                          // empty buckets
        case 1: n = 1; bkt[0]=2; key[0]=0x1236; tick[0]=(uint32_t)cutoff; chain[0]=0; break;  // 0x1236&3 = 2
        case 2: n = 1; bkt[0]=0; key[0]=4;    tick[0]=(uint32_t)cutoff; chain[0]=2; break;    // 4&3 = 0; 2 chain nodes + subtrees
        case 3: n = 2; bkt[0]=1; key[0]=0x21; tick[0]=(uint32_t)cutoff; chain[0]=1;
                bkt[1]=1; key[1]=0x31; tick[1]=(uint32_t)cutoff+1; chain[1]=0; break;     // stale then fresh, same bucket
        case 4: n = 2; bkt[0]=0; key[0]=10;   tick[0]=(uint32_t)cutoff-1; chain[0]=1;     // 10%5 = 0
                bkt[1]=4; key[1]=9;          tick[1]=0; chain[1]=0; break;               // 9%5 = 4 (DIV arm)
        case 5: n = 2; bkt[0]=0; key[0]=0;    tick[0]=(uint32_t)cutoff; chain[0]=0;
                bkt[1]=3; key[1]=3;           tick[1]=(uint32_t)cutoff+1; chain[1]=1; break; // ==cutoff purges, +1 keeps
        case 6: n = 2; bkt[0]=1; key[0]=0x11; tick[0]=0; chain[0]=1;                      // cutoff forced to 1
                bkt[1]=1; key[1]=0x21; tick[1]=2; chain[1]=0; break;
        default:                                      // sc 7: pre-existing free/pool heads
                n = 1; bkt[0]=3; key[0]=0x33; tick[0]=(uint32_t)cutoff; chain[0]=1;
                m->pFreeEntryHead = &en[5]; en[5].uKey = 0;      // list terminator
                m->pFreePacketHead = &pk[8];                     // node+0x00 already 0
                break;
    }
    int pkUsed = 0, nPurgeExpect = 0;
    SNetPacketNode *poolHeadExpect = NULL; int poolLenExpect = (sc == 7) ? 1 : 0;
    CNetMessageQueueEntry *freeHeadExpect = (sc == 7) ? &en[5] : NULL;
    int freeLenExpect = (sc == 7) ? 1 : 0;
    for (int i = 0; i < n; ++i) {
        CNetMessageQueueEntry *e = &en[i];
        e->uKey = key[i];
        e->uLastReceiveTick = tick[i];
        e->bLocked = 0; e->pReadCursor = NULL; e->bHandled = 0; e->unk_0c = st.rand();
        e->pNextBucket = NULL;
        e->pHead = NULL;
        int base = pkUsed;                            // chain slots base..base+chain-1,
        for (int k = 0; k < chain[i]; ++k) {          // then one subtree slot each
            SNetPacketNode *p = &pk[pkUsed++];
            p->uType = 2; p->uSubType = (uint8_t)k;
            p->pNext = (k + 1 < chain[i]) ? &pk[pkUsed] : NULL;   // +0x78 chain
            if (e->pHead == NULL) e->pHead = p;
        }
        if (chain[i] >= 1) pk[base].pLeft  = &pk[pkUsed++];   // node0 LEFT (00406a98)
        if (chain[i] >= 2) pk[base + 1].pRight = &pk[pkUsed++]; // node1 RIGHT (00406aa5)
        // 0x00406a90 is post-order (left, right, self), so the LAST node pushed
        // for this entry is the last CHAIN node walked (the +0x78 order):
        SNetPacketNode *lastFreed = chain[i] ? &pk[base + chain[i] - 1] : NULL;
        int stale = !((uint32_t)tick[i] > (uint32_t)cutoff);     // 00419b32 JA keeps
        e->pNextBucket = (CNetMessageQueueEntry *)(uintptr_t)buckets[bkt[i]];
        buckets[bkt[i]] = (uint32_t)(uintptr_t)e;
        if (stale) {
            nPurgeExpect++;
            poolLenExpect += 2 * chain[i];
            if (lastFreed) poolHeadExpect = lastFreed;
            freeLenExpect++;
            freeHeadExpect = e;
        }
    }
    int32_t got = st.call<Fn>(m, maxAge);
    st.ret(got);
    st.ret(got == nPurgeExpect);
    st.ret((void *)(uintptr_t)m->pFreeEntryHead == (void *)(uintptr_t)freeHeadExpect);
    st.ret((void *)(uintptr_t)m->pFreePacketHead == (void *)(uintptr_t)poolHeadExpect);
    int len = 0;                                       // follow the pool links (node +0x00)
    for (SNetPacketNode *p = (SNetPacketNode *)(uintptr_t)m->pFreePacketHead;
         p && len < 40; p = (SNetPacketNode *)(uintptr_t)*(uint32_t *)p) len++;
    st.ret(len == poolLenExpect);
    int flen = 0;                                      // follow the free-entry links (+0x00)
    for (CNetMessageQueueEntry *p = m->pFreeEntryHead; p && flen < 12;
         p = (CNetMessageQueueEntry *)(uintptr_t)p->uKey) flen++;
    st.ret(flen == freeLenExpect);
    for (uint32_t b = 0; b < count; ++b) st.ret(buckets[b] != 0); // relinked bucket heads
}

// RE_SELFTEST_SKIP(0x0041a5f0): CProjectileOrEffect_ProcessIncomingNetPackets -
// thiscall ECX=this, E+4 unused, RET 4 (0041a6ec); pack asm 0041a5f0..0041a6ec
// THIS session. The rebuilt body (d3dapp.cpp:3218..3281) matches the asm
// (bucket lookup on self+0x218 through 0x00403c00 with the queue map at
// [g_NetSession]+0x04 + 0x1c, bLocked at +0x14 checked at 0041a638, the read
// cursor +0x18 re-based to +0x04 at 0041a645, the loop re-reading the global
// every pass at 0041a655, uLastReceiveTick = owner+0x24 at 0041a672-75, the
// subtype test MOV CL,[EAX+1]/TEST at 0041a67a, self+0x1c0 = 1 at 0041a68d,
// the free loop 0041a6a4..d2 (+0x70/+0x74 subtrees through 0x00406a90, then
// 0x0041ab00 with ECX = this+0x10 = the packet pool), pHead/bLocked cleared at
// 0041a6d8/da): NO mismatch found. Not gated: it ends UNCONDITIONALLY in
// Proj_SimulateMovementStep 0x00467620 (0041a6e0 - even the no-entry arm routes
// through 0041a6ef -> 0041a648 -> 0041a6e0), a 0x400-byte physics step that
// reads the projectile template, terrain and heightfield state; and the
// queue arm churns the transform/packet pools of a live CNetWorldSyncManager.
// Entity/physics rule (same shape as the 0x0041a180 gate below, which covers
// the packet-apply half; the pool returns mirror the gated 0x00419aa0's
// 0x00406a90 behaviour).

// 0x0041a700 CProjectileOrEffect_InitFromTemplateIndex (thiscall ECX=this,
// E+4 = nTemplateIdx, E+8 = a pos pointer it NEVER reads (0041a700 MOV EAX,
// [ESP+4] only; the third slot is never touched - the RET 0x8 pops both),
// RET 8 at 0041a82a; pack asm 0041a700..0041a82a THIS session).
//   arch = PROJ_ARCHETYPES(0x005acc70, .bss) + idx*0x9c (LEA/SHL/SUB/SHL by
//   0041a708..11) -> self+0x144 (0041a718);
//   cat entry = PROJ_MODEL_DESCS(0x005bb558, .bss, 0x20 B each) + MOVSX byte
//   [arch+1] << 5 (0041a71e..25);
//   if ([cat+0xc] ppModels != 0 && [ppModels + [cat+8]*4] == 0) 0041a72b..39:
//     [cat+4] name != 0 -> LoadModel 0x004cc540 (fastcall ECX = the table
//     base [cat+0xc]? NO - pushes are [cat+0x1c], +0x18, +0x14, +0x10, the
//     table EAX, CALL 0x004cc540: name in ECX comes from the CALLER's live
//     value (0041a73b MOV ECX,[EDI+4] then the pushes clobber nothing - the
//     5 stack args are the four unk_ fields and the table, ECX = name, EDX =
//     index? index NOT pushed; per d3dapp.cpp:3159-3166 the exe's live EDX
//     (uModelIndex) is what 0x004cc54c/73 read, and our call site at
//     d3dapp.cpp:3303 mirrors that);
//     name == 0 -> Stratosphere_FatalErrorBox(0x0054229c, index) 0041a75a..65;
//   model slot = ppModels ? &ppModels[index] : cat (reads [cat+0] default)
//   (0041a768..77) -> self+0xa0;
//   self+0x1bc = [arch+0xc] (0041a78e/91);
//   x87expr 0x0041a700 THIS session: 0041a7a1 self+0xa4+MOVSX[arch+0x41]*4 =
//   ([model+0xa] * [arch+0x48]); 0041a7ba self+0x188 = ([arch+0x44] *
//   [model+0xa]); 0041a7c6 FST self+0x18c = ([arch+0x4c]*[model+0xa]) THEN
//   0041a7cc FCOMP qword [0x0053b6d0] (1.0) - TEST AH,0x41 / JNZ skips the
//   clamp, i.e. clamp only when strictly greater (unordered skips, memory
//   x87-fcom-flags-cmp-style); 0041a7e5 FCOM comes BEFORE the 0041a7eb FSTP
//   for self+0x190 and 0041a804/a80a for self+0x194 (same expression, same
//   clamp); self+0x198 = MOVSX byte [arch+0x58] (0041a81d/21).
//   The clamp writes 0x3f800000 (EDI preset at 0041a777).
// Rebuilt body (d3dapp.cpp:3285..3347) matches: the store-then-compare the C
// uses for +0x18c is equivalent to the asm's FST-then-FCOMP of the UNROUNDED
// register, because float32 rounding is monotonic: reg > 1.0 while
// (float)reg <= 1.0 can only round to exactly 1.0f, the value the clamp
// writes anyway.
// Gate: the archetype and model tables are .bss (src/data/bss.c:10097/12325,
// all zero at image start) so the body fills cat 0/1 and archetypes 0/1 with
// its own fixture; the model slot is PRE-FILLED, so neither the LoadModel
// 0x004cc540 arm (real model registry/file I/O) nor the
// Stratosphere_FatalErrorBox 0x00425cb0 arm (a modal box) is entered - those
// two arms stay uncovered on purpose. self starts 0xa5-filled: everything the
// function must NOT touch keeps that pattern, and st.buf contents are
// compared, so every float store, the axis index and the clamp are checked
// without listing them. The axis = -1 arm (2 cases) faults on BOTH sides at
// 0041a7b7: the FSTP at 0041a7a1 writes self+0xa4+(-1)*4 = +0xa0, which is the
// model pointer the next block loads back (MOV EDX,[ESI+0xa0] at 0041a7ae) and
// dereferences as [EDX+0xa] - the original REQUIRES arch[0x41] in 0..3 (it is
// a model-space axis index 0/1/2). Kept on purpose: it is an equal fault, not
// a divergence, and it pins that address-mode fact for the rebuild.
RE_SELFTEST(0x0041a700, "CProjectileOrEffect_InitFromTemplateIndex", 16)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, int32_t, const void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x260);
    uint8_t *modelA = (uint8_t *)st.buf(1, 0x20);
    uint8_t *modelB = (uint8_t *)st.buf(2, 0x20);
    uint32_t *slots = (uint32_t *)st.buf(3, 0x10);
    memset(self, 0xa5, 0x260);
    memset(modelA, 0, 0x20); memset(modelB, 0, 0x20);
    uint8_t *arch = (uint8_t *)(uintptr_t)PROJ_ARCHETYPES;    // 0x005acc70
    uint8_t *cats = (uint8_t *)(uintptr_t)PROJ_MODEL_DESCS;   // 0x005bb558
    memset(arch, 0, 0x9c * 2);
    memset(cats, 0, 0x20 * 2);

    const int sc = st.index % 8;
    const uint32_t qnan = 0x7fc00000u;                        // quiet, never an SNAN
    float f44[8] = { 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f };
    float f48[8] = { 0.5f, 2.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    float f4c[8] = { 1.0f, 2.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 4.0f };
    float f50[8] = { 2.0f, 2.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f };
    float f54[8] = { 0.5f, 2.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, -1.0f };
    float fsc[8] = { 2.0f, 1.0f, 0.25f, 1.0f, 1.0f, 0.0f, 1.0f, -2.0f };
    if (st.index & 1) memcpy(&fsc[6], &qnan, 4);              // sc 6 odd: QNaN scale
    int32_t tpl = (st.index & 1) ? 1 : 0;                     // archetype 0/1
    int cat = (sc == 2) ? 1 : 0;
    int axis = (sc == 3) ? -1 : (sc == 4) ? 3 : (int)(st.index % 3);
    for (int a = 0; a < 2; ++a) {
        uint8_t *A = arch + a * 0x9c;
        A[0x00] = (uint8_t)(a * 7 + 3);                       // template id byte
        A[0x01] = (uint8_t)cat;                               // category (0041a71e)
        *(uint32_t *)(A + 0x04) = st.rand();                  // flags (not read here)
        *(uint32_t *)(A + 0x0c) = 0x5a110000u + (uint32_t)a;  // -> self+0x1bc
        A[0x41] = (uint8_t)(int8_t)axis;                      // 0041a79d MOVSX
        *(float *)(A + 0x44) = f44[sc];
        *(float *)(A + 0x48) = f48[sc];
        *(float *)(A + 0x4c) = f4c[sc];
        *(float *)(A + 0x50) = f50[sc];
        *(float *)(A + 0x54) = f54[sc];
        A[0x58] = (uint8_t)(int8_t)(st.index * 13 - 40);      // 0041a81d MOVSX
    }
    uint8_t *C = cats + cat * 0x20;
    *(uint32_t *)(C + 0x00) = (uint32_t)(uintptr_t)modelB;    // default model (0041a775 [EDI])
    *(uint32_t *)(C + 0x04) = 0;                              // no name -> never LoadModel
    *(uint32_t *)(C + 0x08) = 1;                              // uModelIndex (0041a732)
    *(uint32_t *)(C + 0x0c) = (sc == 2) ? 0u : (uint32_t)(uintptr_t)slots;  // 0041a72b TEST
    slots[0] = 0; slots[1] = (uint32_t)(uintptr_t)modelA;     // slot[1] live -> no load
    *(float *)(modelA + 0x0a) = fsc[sc];                      // 0041a797 [EDX+0xa]
    *(float *)(modelB + 0x0a) = (float)((double)fsc[sc] + 1.0); // the default-model arm

    st.call<Fn>(self, tpl, (const void *)(uintptr_t)0x0041a830); // the arg it never reads
    st.ret(*(uint32_t *)(self + 0x144) == (uint32_t)(uintptr_t)(arch + tpl * 0x9c));
    uint32_t wantModel = (sc == 2) ? (uint32_t)(uintptr_t)modelB : (uint32_t)(uintptr_t)modelA;
    st.ret(sc == 3 || *(uint32_t *)(self + 0xa0) == wantModel); // axis -1 stores over +0xa0
    st.ret(*(uint32_t *)(self + 0x1bc) == 0x5a110000u + (uint32_t)tpl);
    st.ret(self[0x1d8] == 0xa5);                               // +0x1d8 untouched
}

// 0x0041a180 CProjectileOrEffect_ApplyNetworkStatePacket (thiscall ECX=this,
// E+4 = SNetPacketNode *, E+8 = bForceInitModel, RET 8 at 0041a28a and
// 0041a314; pack asm 0041a180..0041a314 THIS session).
// Rightmost BST node by +0x74 pRight (0041a192..a2; the loop keeps the LAST
// non-NULL predecessor) -> EBP; payload EBX = EBP+0x0e (0041a1a8). With
// bForceInitModel == 0 (0041a1ab JNZ) the template compare is
// MOV DX,[EBP+0x2] (WORD zero-extended) vs MOVSX byte [[EDI+0x144]]
// (0041a1b7..c0) - equal only for ids 0..0x7f, otherwise
// CProjectileOrEffect_InitFromTemplateIndex 0x0041a700 runs (its own gate
// below covers it; a mismatch case is not usable here, the gate keeps the ids
// equal). Then the dword copies +0x16c/+0x170/+0x174 <- payload+0,+4,+8,
// +0x154.. <- payload+0xc.., +0x17c <- payload+0x18 (0041a1d1..0041a209).
// Owner lookup (0041a20f..4e): id = payload+0x1c, skipped when 0 (JZ ->
// value NULL, 0041a24e); g_NetSession_574644 +0x4c mask / +0x44 count / +0x48
// buckets, node {key +0, value +4, next +8}, walk with TEST/JNZ (0041a23a..43)
// then the found value or NULL. self+0x110 = value (0041a253) and
// Proj_RegisterIncomingWarning 0x0046ea70 (ECX=this, PUSH value): its own asm
// (projectile.cpp:4227, sig 8b81440100) returns unless [[this+0x144]]+1 ==
// 0x3c, and returns when the value is NULL; else it appends this into the
// fortress's guided[8] at +0x1b4 with the count at +0x1d4.
// self+0x10c = payload+0x20 byte (0041a25e..67). Dispatch on the ARCHETYPE
// bytes: [[this+0x144]]+2 == 7 (0041a26d) -> self+0x1cc = MOVSX payload+0x24,
// self+0x228 = [EBP+0x8] timestamp, RET 8 WITHOUT the +0x11c/+0x120 block;
// else [[this+0x144]]+1 == 8 (0041a28d) -> self+0x1cc, self+0x11c = MOVSX
// payload+0x25, the same hash walk for payload+0x28 (0041a2a7..e6) ->
// self+0x120, then three dwords payload+0x2c/0x30/0x34 -> self+0x124/0x128/
// 0x12c (ADD EBX,0x2c at 0041a2e8); both paths land on 0041a307 which stores
// the timestamp. The rebuilt body (d3dapp.cpp:2925..3028) matches all of it;
// pLatest == NULL is NOT dereferenced early (LEA [EBP+0xe] cannot fault) and
// the first faulting read is 0041a1b7/0041a1d9 in the original - the C keeps
// the same shape, no invented guard.
RE_SELFTEST(0x0041a180, "CProjectileOrEffect_ApplyNetworkStatePacket", 16)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, SNetPacketNode *, int32_t);
    uint8_t *self = (uint8_t *)st.buf(0, 0x260);
    uint8_t *arch = (uint8_t *)st.buf(1, 0x10);
    SNetPacketNode *node = (SNetPacketNode *)st.buf(2, 0x7c * 3);
    uint8_t *sess = (uint8_t *)st.buf(3, 0x60);
    uint8_t *owner = (uint8_t *)st.buf(4, 0x210);   // +0x1b4 guided, +0x1d4 count
    uint32_t *hn = (uint32_t *)st.buf(5, 0x24);     // three {key,value,next} nodes
    uint8_t *target = (uint8_t *)st.buf(6, 0x20);
    uint32_t *bk = (uint32_t *)st.buf(7, 0x40);     // hash buckets (count <= 8)
    memset(self, 0xa5, 0x260);
    memset(arch, 0, 0x10); memset(sess, 0, 0x60); memset(owner, 0, 0x210);
    memset(hn, 0, 0x24); memset(bk, 0, 0x40); memset(target, 0, 0x20);
    st.fill(node, 0x7c * 3);
    const int sc = st.index % 8;

    uint32_t oId = (sc == 0) ? 0u : (sc == 4 ? 0x1234u : 0x77u);
    uint32_t tId = (sc == 3) ? 0u : (sc == 4 ? 0x9abu : 0x76u);
    uint32_t mask = (sc == 4) ? 0u : 3u;            // 0 -> the DIV arm (0041a229)
    uint32_t count = (sc == 4) ? 5u : 4u;
    uint32_t oB = mask ? (oId & mask) : (oId % count);
    uint32_t tB = mask ? (tId & mask) : (tId % count);
    // hn[0] a wrong-key probe node, hn[3] the owner node, hn[6] the target one.
    hn[0] = 0x9999; hn[1] = 0; hn[2] = 0;
    hn[3] = oId;   hn[4] = (uint32_t)(uintptr_t)owner; hn[5] = 0;
    hn[6] = tId;   hn[7] = (uint32_t)(uintptr_t)target; hn[8] = 0;
    if (sc == 2) {                                  // owner MISS: wrong key only
        bk[oB] = (uint32_t)(uintptr_t)hn;
    } else if (oB == tB) {
        hn[2] = (uint32_t)(uintptr_t)&hn[3];        // walk over the probe first
        hn[5] = (uint32_t)(uintptr_t)&hn[6];
        bk[oB] = (uint32_t)(uintptr_t)hn;
    } else {
        hn[2] = (uint32_t)(uintptr_t)&hn[3];
        bk[oB] = (uint32_t)(uintptr_t)hn;
        bk[tB] = (uint32_t)(uintptr_t)&hn[6];
    }
    *(uint32_t *)(sess + 0x44) = count;
    *(uint32_t *)(sess + 0x48) = (uint32_t)(uintptr_t)bk;
    *(uint32_t *)(sess + 0x4c) = mask;
    *(void **)(uintptr_t)0x00574644 = sess;         // g_NetSession_574644

    int depth = (sc == 1) ? 3 : (sc == 2) ? 2 : 1;
    for (int i = 0; i < depth; ++i)
        node[i].pRight = (i + 1 < depth) ? &node[i + 1] : NULL;   // +0x74
    uint32_t tplId = (uint32_t)(st.index % 0x40);
    uint8_t wantArch1 = (sc == 2 || sc == 3 || sc == 4) ? 8 : (sc == 5 ? 0x3c : 0x11);
    arch[0] = (uint8_t)tplId;                       // equals the packet id -> no Init
    arch[1] = wantArch1;
    arch[2] = (sc == 1) ? 7 : 0x22;                 // 7 -> the early-RET arm
    *(uint32_t *)(self + 0x144) = (uint32_t)(uintptr_t)arch;
    for (int i = 0; i < depth; ++i) {               // the RIGHTMOST node wins
        node[i].uTemplateId = (uint16_t)tplId;
        node[i].uTimestamp = 0x11223300u + (uint32_t)i;
    }
    uint8_t *pl = node[depth - 1].payload;
    for (int i = 0; i < 0x40; ++i) pl[i] = (uint8_t)(0x30 + i);   // distinct payload bytes
    *(uint32_t *)(pl + 0x1c) = oId;
    *(uint32_t *)(pl + 0x28) = tId;
    pl[0x20] = (uint8_t)st.index; pl[0x24] = 0x9c; pl[0x25] = (sc == 4) ? 1 : 2;

    st.call<Fn>(self, node, 0);                     // bForceInitModel = 0 always
    st.ret(*(uint32_t *)(self + 0x228) == (uint32_t)(0x11223300u + (uint32_t)(depth - 1)));
    uint32_t wantOwner = (sc == 0 || sc == 2) ? 0u : (uint32_t)(uintptr_t)owner;
    st.ret(*(uint32_t *)(self + 0x110) == wantOwner);
    st.ret(*(uint8_t *)(self + 0x10c) == pl[0x20]);
    st.ret(*(uint32_t *)(self + 0x16c) == *(uint32_t *)(pl + 0x00));
    st.ret(*(uint32_t *)(self + 0x15c) == *(uint32_t *)(pl + 0x14));
    uint32_t want120 = (sc == 4) ? (uint32_t)(uintptr_t)target
                     : (sc == 2 || sc == 3) ? 0u : 0xa5a5a5a5u;
    st.ret(*(uint32_t *)(self + 0x120) == want120);
    st.ret(self[0x1c8] == 0xa5);                    // nothing writes +0x12c..+0x1cc
}

// 0x0041a320 CProjectileOrEffect_SendNetworkStateUpdate (thiscall ECX=this,
// RET 0 - bare C3 tail at 0041a4e6 after ADD ESP,0x80; pack asm
// 0041a320..0041a4e6 THIS session). uCurTick = [0x005bd958]*[0x00574cd0] +
// [0x005bd938] (0041a320..3e); timer ECX = this+0x21c; g_NetSendSuppressed
// [0x00573c2c] != 0 -> exit (0041a348); CMP uCurTick,[timer] / JC exit (the
// next-send tick is timer+0x00); advance: EBP = [[timer+0x8]] (config +0x00 =
// interval), and the catch-up DIV block is taken ONLY when
// (uCurTick + interval) wraps BELOW the old tick (LEA/CMP/JC 0041a364..69),
// else tick = old + interval (0041a36b); the DIV path is (cur-old)/interval+1
// scaled back (0041a371..7f, DIV EBP - an interval of 0 faults, mirrored).
// Then posXZ = this+0x16c / this+0x174 into E-0x7c/E-0x78 and
// CNetDistanceCuller_ComputeRecipientMask 0x0041a4f0 (ECX = this+0x21c,
// args outMask, posXZ, 0; its asm THIS session: timer+0x04 countdown DEC and,
// when 0, EBP=1 plus reload from config+0x04, then 4 slots at [0x00573c30]
// and the ring tables) - JZ exits (0041a3a8). Packet build and
// NetSend_TransformUpdate_08 0x0040c7a0 (fastcall ECX = [[0x00574644]],
// EDX = &mask, stack = &pkt at E-0x74; the pack(1) SStateUpdatePacket layout
// at d3dapp.cpp:2871 matches the [ESP+0x1c..0x61] offsets byte for byte,
// checked THIS session). The type-8 non-1 arm's MOV [ESI+0x11c],EDX at
// 0041a481 stores 2 - EDX = 2 from 0041a3b4, NOT the stale +0x174 dword (the
// value never reloads between; verified against the dump), so the C's
// "= 2" is right.
// M135k (session 512): the old note "Not gateable past the culler: the send
// needs a real CNetSession transport" is REFUTED by the 0x0041e410 gate
// (d3dapp.cpp:6047-6051, same TU): an ALL-ZERO CNetTransport makes
// CNetPacketHeap_AllocBlock (packetHeap +0x30c, free list empty) return NULL
// at 0x00414742, so 0x00414650 SendPacketByPeerMask returns 0 cleanly (no
// DirectPlay, no timeGetTime) - and it works with a NON-zero peer mask.
// Arms 5..10 now pass the culler (active players, near posXZ -> ring hit ->
// mask != 0 -> culler returns 1 at 0041a5df) and cover the whole packet-fill
// chain 0041a3ae..0041a4c7: template at pSelf+0x144 (MOVSX [EAX] 0041a3c6),
// type-8 target arms (0041a44a/69/7b/91, incl. the store 2 at 0041a481),
// template[2]==7 (0041a4b2/b8), owner NULL (0041a432 XOR) vs +0x470c (0041a42a),
// and the send call block 0041a4c7. No dead block left unreached.
RE_SELFTEST(0x0041a320, "CProjectileOrEffect_SendNetworkStateUpdate", 33)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x260);
    uint8_t *cfg = (uint8_t *)st.buf(1, 0x20);             // SNetRateConfig + template tail
    uint8_t *ownTgt = (uint8_t *)st.buf(2, 0x9000);        // owner @0, target @0x4800
    uint8_t *net = (uint8_t *)st.buf(3, 0x700);            // sess @0, trans @0x40, wire @0x660
    memset(self, 0xa5, 0x260);
    memset(cfg, 0, 0x20);
    memset(ownTgt, 0, 0x9000);
    memset(net, 0, 0x700);
    uint32_t arm = (uint32_t)(st.index % 11);

    uint32_t adjust = (arm == 3) ? 0x90000000u : (uint32_t)st.range(0, 0x10);
    uint32_t tickPerFrame = (arm == 3) ? 1u : (uint32_t)st.range(0, 4);
    uint32_t gameMs = (arm == 3) ? 0u : (uint32_t)st.range(0, 0x40);
    uint32_t suppressed = (arm == 0) ? 1u : 0u;
    uint32_t cur = adjust * tickPerFrame + gameMs;          // 0041a320..3e
    uint32_t interval = (arm == 3) ? 0x70000000u : (uint32_t)st.range(1, 0x20);
    uint32_t old = (arm == 1) ? cur + 1u                    // JC exit (0041a359)
               : (arm == 3) ? 0x10u                         // wrap -> DIV arm
               : (arm == 4) ? cur                           // equality: not below
               : (cur - (uint32_t)st.range(1, 30));
    uint32_t cd = (arm == 4 || arm == 5) ? 1u : (uint32_t)st.range(2, 9);
    *(uint32_t *)(uintptr_t)0x005bd958 = adjust;
    *(uint32_t *)(uintptr_t)0x00574cd0 = tickPerFrame;
    *(uint32_t *)(uintptr_t)0x005bd938 = gameMs;
    *(uint32_t *)(uintptr_t)0x00573c2c = suppressed;
    uint32_t passCuller = (arm >= 5) ? 1u : 0u;
    for (int i = 0; i < 4; ++i)                             // remote player slots
        *(uint32_t *)(uintptr_t)(0x00573c30 + 4 * i) = passCuller;
    for (int i = 0; i < 8; ++i)                             // g_RemotePlayerPos_573c40
        *(float *)(uintptr_t)(0x00573c40 + 4 * i) = 1.0f;
    *(float *)(self + 0x16c) = 0.0f;                        // posX (0041a381)
    *(float *)(self + 0x174) = 0.0f;                        // posZ (0041a387)
    *(uint32_t *)(self + 0x21c + 0x00) = old;
    *(uint32_t *)(self + 0x21c + 0x04) = cd;
    *(uint32_t *)(self + 0x21c + 0x08) = (uint32_t)(uintptr_t)cfg;
    *(uint32_t *)(cfg + 0x00) = interval;                   // 0041a362 MOV EBP,[EAX]
    *(uint32_t *)(cfg + 0x04) = 0x777;                      // culler reload (0041a50c)
    *(float *)(cfg + 0x08) = 10.0f;                         // SNetRateConfig ring0/1/2
    *(float *)(cfg + 0x0c) = 300.0f;
    *(float *)(cfg + 0x10) = 1000.0f;

    if (passCuller) {
        uint8_t *tmpl = cfg + 0x18;                         // template (0041a3ae)
        tmpl[0] = (uint8_t)st.range(0, 0x7F);               // nTemplateId (MOVSX 0041a3c6)
        switch (arm) {
        case 5: case 6: case 9: case 10: tmpl[1] = 8; tmpl[2] = 0; break;
        case 7: tmpl[1] = 9; tmpl[2] = 7; break;            // 0041a4b2/b8 arm
        default: tmpl[1] = 9; tmpl[2] = 6; break;           // neither (both JNZ)
        }
        *(void **)(self + 0x144) = tmpl;
        uint8_t *target = ownTgt + 0x4800;
        uint32_t ttype = (arm == 5 || arm == 9) ? 1u : (uint32_t)st.range(0, 2);
        if (arm == 6) ttype = 0u;                           // -> 0041a481 store 2
        *(uint32_t *)(self + 0x11c) = ttype;
        *(void **)(self + 0x120) = target;
        if (arm != 6) {                                     // owner NULL arm: only 6
            *(void **)(self + 0x110) = ownTgt;              // 0041a42a: [+0x470c]
            *(uint32_t *)(ownTgt + 0x470c) = 0x471cu;
        } else {
            *(void **)(self + 0x110) = NULL;                // 0041a432 XOR owner
        }
        *(uint32_t *)(target + 0x628) = 0x629u;             // 0041a46f
        *(uint32_t *)(target + 0x470c) = 0x4720u;           // 0041a487
        *(void **)(net + 0x00) = net + 0x40;                // sess -> zero transport
        g_NetSession_574644 = (CNetWorldSyncManager *)net;
        g_bNetOpcodeTableInit_573d38 = 1;                   // 0x0040c7a0 head
        for (int i = 0; i < 0x40; ++i) net[0x660 + i] = (uint8_t)(0x40 + i);
        g_abyWireOpcodeTable_573d3c = net + 0x660;
    }

    st.call<Fn>(self);
    uint32_t nextExp = old, cdExp = cd;
    if (!suppressed && cur >= old) {
        if (cur + interval < old) nextExp = ((cur - old) / interval + 1) * interval + old;
        else nextExp = old + interval;
        cdExp = cd - 1;                                     // culler 0041a4fa/ff
        if (cd == 1) cdExp = 0x777;                         // 0041a50c reload
    }
    st.ret(*(uint32_t *)(self + 0x21c + 0x00) == nextExp);
    st.ret(*(uint32_t *)(self + 0x21c + 0x04) == cdExp);
    st.ret(self[0x218] == 0xa5);                            // +0x214..0x21b untouched
    st.ret(self[0x178] == 0xa5);                            // the pos/vel block is read, never written
}

// 0x0041a960 EffectManager_PurgeOrphanedRemoteEffects (cdecl, RET 0 - bare C3
// at 0041aa50; pack asm 0041a960..0041aa50 THIS session). Two identical list
// walks: g_pObjListA_5acc40 (0041a960) and g_pObjListB_5acc08 (0041a9da), each
// node cursor in ECX with its NEXT at +0x00 (0041a9d4/0041aa47). Per node:
// [[node+0x214]] TEST/JNZ -> skip the net check (a locally-owned projectile);
// else key = [node+0x218], map = [[0x00574644]+0x04] (NO null check - the
// original faults when the session is NULL), mask = map+0x24 (AND arm
// 0041a994) else DIV by map+0x1c (0041a99e), buckets = map+0x20, entry walk
// comparing [entry] and following entry+0x1c (0041a9aa..b3); MISS ->
// node+0x1c0 = 1 (EBX = 1 preset at 0041a96b, store 0041a9b9). Then
// node+0x1c0 TEST/JZ -> cursor = node+0x00, else PUSH 0 /
// CALL Proj_DeactivateAndReturnToPool 0x00466590 and cursor = EAX (its return
// is the OLD +0x00 next, projectile.cpp:104-131). The second walk reads the
// SAME map fields (mask [ESI+0x8] / count [ESI] / buckets [ESI+0x4] off
// ESI = map+0x1c - 0041a9fd..aa13), so both loops agree.
// The rebuilt body (d3dapp.cpp:3440..3496) matches every offset, the missing
// null checks and the +0x1c0 semantics: NO mismatch.
// Gate covers the walk, the non-remote skip, the hit / wrong-key-then-hit
// entry walks, both bucket arms and both lists. NOT covered: the
// node+0x1c0 = 1 store and the 0x00466590 call, because that call runs
// Proj_NetUnregister 0x00419f80 in the harness (its decomp: session+0x12 hash
// remove, 0x004156b0/0x0041ab00 pool returns, then the 0x0040c7a0 send) - the
// same DirectPlay-send wall as the 0x0041a320 gate above.
RE_SELFTEST(0x0041a960, "EffectManager_PurgeOrphanedRemoteEffects", 12)
{
    typedef void (*Fn)(void);
    uint8_t *na = (uint8_t *)st.buf(0, 0x480);      // list A: two 0x240-byte nodes
    uint8_t *nb = (uint8_t *)st.buf(1, 0x480);
    uint8_t *map = (uint8_t *)st.buf(2, 0x30);
    uint32_t *bk = (uint32_t *)st.buf(3, 0x40);
    uint8_t *ent = (uint8_t *)st.buf(4, 0x100);     // two queue entries at +0 / +0x40
    uint8_t *sess = (uint8_t *)st.buf(5, 0x40);
    memset(na, 0xa5, 0x480); memset(nb, 0xa5, 0x480);
    memset(map, 0, 0x30); memset(bk, 0, 0x40); memset(ent, 0, 0x100); memset(sess, 0, 0x40);
    const int sc = st.index % 6;
    uint32_t mask = (sc == 2) ? 0u : 3u;
    uint32_t count = (sc == 2) ? 5u : 4u;
    *(uint32_t *)(map + 0x1c) = count;
    *(uint32_t *)(map + 0x20) = (uint32_t)(uintptr_t)bk;
    *(uint32_t *)(map + 0x24) = mask;
    *(uint32_t *)(sess + 0x04) = (uint32_t)(uintptr_t)map;   // CNetWorldSyncManager +0x04

    // node(i, off) helpers
    uint8_t *a0 = na, *a1 = na + 0x240, *b0 = nb, *b1 = nb + 0x240;
    uint32_t keyA = (sc == 2) ? 0x1234u : (uint32_t)(sc * 3 + 1);   // 1,4,7,10,13
    uint32_t keyB = (uint32_t)(sc * 5 + 2);
    uint32_t bA = mask ? (keyA & mask) : (keyA % count);
    while ((mask ? (keyB & mask) : (keyB % count)) == bA) ++keyB;   // separate bucket lists
    uint32_t bB = mask ? (keyB & mask) : (keyB % count);
    *(uint32_t *)(ent + 0x00) = keyA;                            // the entry that MATCHES
    *(uint32_t *)(ent + 0x1c) = 0;
    *(uint32_t *)(ent + 0x40 + 0x00) = keyB;                     // list B's match
    *(uint32_t *)(ent + 0x40 + 0x1c) = 0;
    bk[bA] = (uint32_t)(uintptr_t)ent;
    bk[bB] = (uint32_t)(uintptr_t)(ent + 0x40);
    if (sc == 3) {                                               // wrong key in front
        *(uint32_t *)(ent + 0x00) = 0x7777;                      // keyA node becomes the probe
        *(uint32_t *)(ent + 0x1c) = (uint32_t)(uintptr_t)(ent + 0x20);
        *(uint32_t *)(ent + 0x20) = keyA;                        // real match behind it
        *(uint32_t *)(ent + 0x20 + 0x1c) = 0;
    }
    // node fields: +0x00 next, +0x1c0 purge flag, +0x214 owner kind, +0x218 key
    *(uint32_t *)(a0 + 0x00) = (sc == 4 || sc == 5) ? (uint32_t)(uintptr_t)a1 : 0u;
    *(uint32_t *)(a0 + 0x1c0) = 0;
    *(uint32_t *)(a0 + 0x214) = (sc == 1) ? 7u : 0u;
    *(uint32_t *)(a0 + 0x218) = keyA;
    *(uint32_t *)(a1 + 0x00) = 0;
    *(uint32_t *)(a1 + 0x1c0) = 0;
    *(uint32_t *)(a1 + 0x214) = (sc == 4) ? 9u : 0u;
    *(uint32_t *)(a1 + 0x218) = keyA;                            // same key, other arm
    *(uint32_t *)(b0 + 0x00) = (sc == 4) ? (uint32_t)(uintptr_t)b1 : 0u;
    *(uint32_t *)(b0 + 0x1c0) = 0;
    *(uint32_t *)(b0 + 0x214) = 0u;
    *(uint32_t *)(b0 + 0x218) = keyB;
    *(uint32_t *)(b1 + 0x00) = 0;
    *(uint32_t *)(b1 + 0x1c0) = 0;
    *(uint32_t *)(b1 + 0x214) = 3u;                              // locally owned
    *(uint32_t *)(b1 + 0x218) = 0xdeadbeefu;                     // never looked up
    *(void **)(uintptr_t)0x00574644 = sess;                      // g_NetSession_574644
    *(void **)(uintptr_t)0x005acc40 = (sc == 0) ? NULL : (void *)na;  // g_pObjListA_5acc40
    *(void **)(uintptr_t)0x005acc08 = (sc == 4) ? (void *)nb : (void *)NULL; // g_pObjListB

    st.call<Fn>();
    st.ret(*(uint32_t *)(a0 + 0x1c0) == 0u);                     // every arm HITS: nothing marked
    st.ret(*(uint32_t *)(a1 + 0x1c0) == 0u);
    st.ret(*(uint32_t *)(b0 + 0x1c0) == 0u);
    st.ret(*(uint32_t *)(b1 + 0x1c0) == 0u);
    st.ret(*(uint32_t *)(a0 + 0x218) == keyA);                   // keys never rewritten
    st.ret(*(uint32_t *)(a0 + 0x1c8) == 0xa5a5a5a5u);            // +0x1c8 not touched
    st.ret(*(uint32_t *)(map + 0x1c) == count);                  // the map is read-only here
    st.ret(bk[bA] == (uint32_t)(uintptr_t)ent);                  // buckets relinked: never
    st.ret(*(uint32_t *)(sess + 0x04) == (uint32_t)(uintptr_t)map);
}

// RE_SELFTEST_SKIP(0x0041a830): CNetMessageQueueEntry_SpawnRemoteEffect -
// thiscall ECX=this (a queue entry), RET 0 (bare C3 at 0041a94e/55); pack asm
// 0041a830..0041a955 THIS session. Shape (all read from that asm): head
// packet [EDI+0x04] must exist and [node] == 2, subtype [node+1] == 0
// (0041a843/4c); entry+0x10 = 1 (0041a859); template index = [node+0x2] WORD
// scaled by 0x9c off PROJ_ARCHETYPES (0041a860..72); the entity pool base is
// g_pProjectileList_5acc28 UNLESS [arch+0x04] & 0xf0000 (0041a875 TEST) in
// which case it is g_ProjFree 0x005acc50 (0041a881), and a NULL pool returns
// 1 without spawning (0041a889); Proj_InitFromArchetype 0x00466a90 (ECX = the
// pool element, pushes payload [node+0xe] and the archetype, 0041a88f..9c);
// entity+0x214 = 0 (0041a8a3); with g_NetSession_574644 set: entity+0x218 =
// the entry key (0041a8b1), and with [[session]] != 0 a hash node comes from
// CFreeListPool_Alloc_0x0C_HashNode 0x004158f0 on the pool at session+0x38
// (0041a8c5), filled {key, entity} and prepended on session+0x44/48/4c
// (0041a8d0..fc); the clock: g_ClockPauseCount_5bd960 != 0 ->
// g_ClockPausedAt_5bd964, else timeGetTime [0x006007b0] - g_ClockBaseTick_
// 5bd968 (0041a8ff..17); CNetRateTimer_InitWithJitter 0x00405980 on
// entity+0x21c with (5, that tick) (0041a91d..26); entity+0x50 = 0,
// CProjectileOrEffect_ApplyNetworkStatePacket(entity, node, 1) - the FORCE
// flag, so the gated 0x0041a700 model path always runs - Proj_MoveToActive
// 0x00466510 and entity+0x1c0 = 0 (0041a92b..3f); return 1 (0041a945) or 0
// (0041a94f). The rebuilt body (d3dapp.cpp:3373..3436) matches all of it
// including the 0xf0000 pool switch and the early return 1 with a NULL pool:
// NO mismatch. Not gated: it initialises and activates a REAL projectile
// (Proj_InitFromArchetype 0x00466a90 walks the archetype's component/weapon
// tables; Proj_MoveToActive 0x00466510 relinks the g_pProjectileList
// chains), and the timer arm reads the wall clock through [0x006007b0]
// (timeGetTime), which the harness can only see as NONDET. Entity/clock rule.

// ===========================================================================
// Milestone 136e batch 1 chunk 5 (session 372): 0x0041aa60, 0x0041ae10,
// 0x0041b280, 0x0041b460, 0x0041b4d0, 0x0041b530, 0x0041bff0, 0x0041c150.
// All asm quoted below is the pack's asm.py dump read THIS session. The
// IAT slots of 0x0041b280 were decoded via Ghidra read_memory THIS session
// (0x0060056c = GetModuleHandleA, 0x006006fc = LoadImageA, 0x006006f8 =
// SetCursorPos - the bound-import RVA at the slot + 0x400000 names it).
// ===========================================================================

// RE_SELFTEST_SKIP(0x0041aa60): CProjectileOrEffect_InitLocalEffect -
// fastcall ECX=this(ESI), EDX=nTemplateIdx, E+4 pTeam, E+8 pOwnerEntity,
// E+0xc pPos, RET 0xc (0041aafb); pack asm 0041aa60..aafb THIS session.
// Shape (all from that asm): pPos [E+0xc] tested at 0041aa67 - copy the 3
// dwords (0041aa6e-7e) or store three 0s (0041aa84-94) into the
// SUB-ESP,0xc locals; Proj_InitFromArchetype 0x00466a90 (0041aab3, ECX =
// ESI, PUSH local pos + PUSH archetype 0041aaa8-aa, index math LEA
// [EDX+EDX*4]/SHL 3/SUB/LEA [EAX*4+0x5acc70] at 0041aa9c-aaf = 0x9c *
// nTemplateIdx over PROJ_ARCHETYPES); team byte -> +0x10c: *pTeam
// (0041aac4) else [pOwner+0x12d] (0041aad2) else 0xff (0041aae0);
// +0x110 = pOwner UNCONDITIONALLY (0041aae7 - ECX reloaded at 0041aabc
// and no branch clobbers it); +0x114 = 0 (0041aaed). The rebuilt body
// (d3dapp.cpp:3498..3528) matches: NO mismatch. Not gated: the single
// callee is hooked (RE_REPLACE_SIG projectile.cpp:260, grep THIS session)
// so BOTH sides run its rebuilt body, which calls Crt_Rand five times
// (age, terrCheckNext/fortCheckNext/mineCheckNext and the
// PROJ_RAND_SCALE[Crt_Rand()&7] animStep scale - projectile.cpp:183..259
// read THIS session); the crt bridge dispatches Crt_Rand to the LIVE exe
// CRT 0x005283a0 while g_crt_lib_live (crt_compat.cpp:1842-58, read THIS
// session) and FABLE_QUEUE Q51 recorded a case reaching 0x005283a0 HANGS
// the harness (PTD locator 0x0052bdf0 + clock seed), and its seed slot is
// per-thread so it never resets across sides (NONDET even if it ran).
// Same wall as 0x004693c0/0x00442bf0. Entity/CRT rule.

// 0x0041bff0 CNetSessionFacade_Ctor (thiscall ECX=this = the 0x90-byte
// block the caller takes from operator new 0x90 (00523420) at 0041aec8,
// bare RET at 0041c144; pack asm 0041bff0..c144 THIS session). objectHash
// = this+0x38: nElemSize=0 (0041c010 MOV [EBP],EBX), nBlockCount=0x10
// (0041c009), pSlabs = CDynArray_Create(4,8,4,0) 0x0040f900 (0041bffc-13,
// fastcall ECX=4 EDX=8 + PUSH 4, PUSH 0), nBucketCount=0x200 (0041c029),
// pBuckets = CRT_malloc 0x005230f0 of 0x800 zero-filled REP STOSD
// (0041c02c-3f). uBucketMask: SAR the temp (0x200) while bit0 clear
// (0041c041-4d) -> lands on 1, so the 0041c054 JNZ-false path runs and
// mask = [EBP+0xc]-1 = 0x1ff. Field zeros at +0x00..+0x30, +0x7c..+0x88
// (0041c064-a6); +0x34 first EBX then the pIgnoredDPIDs chain (0041c0ac-
// ff): CRT_malloc 0x18 header + CRT_malloc 0x20 data, header {pData,
// nCount 0, elemSize 4, cap 8, growBy 2, bZeroInit 1} - 0041c0de stores
// EDI which IS 1 (preset at 0041c04f, NOT the stale memset end; a
// misread here would flip the flag), data REP STOSD 8 dwords (0041c0fd);
// failure arms XOR EBX (NULL). Then memset(pBuckets,0,nBucketCount*4)
// again (0041c102-19), CFreeListPool_ResetAndClear 0x0041dfb0 on the hash
// (0041c11d - frees the CDynArray_Create array and replaces it with a
// fresh {0,4,8,4,0} header, 0041e04e-66 in its d3dapp.cpp:5947.. rebuild
// read THIS session), CNetWorldSyncManager_ResetWorldState 0x0041cba0
// (0041c124; its d3dapp.cpp:4795.. body read THIS session: fixed 1/0
// pre-game sync stores, g_NetSendSuppressed_573c2c=1, the pCommandQueue36
// branch NOT taken because pTransport is still NULL -> no qsort/handlers,
// then Mem_Alloc 0x34 + CNetWorldSyncManager_Ctor -> +0x84 = fresh heap),
// and the last five zero stores +0x8c/+0x5c/+0x50/+0x54/+0x58
// (0041c12c-3b); MOV EAX,ESI return (0041c13e). The rebuilt body
// (d3dapp.cpp:4146..4237) matches all of it. The old I99 note
// (line 725: "test runner does not run CRT startup") is OBSOLETE - the
// chunk-3/4 gates (0x00419cb0) malloc/free through SmartHeap fine. What
// DOES bind (harness fact pinned this session): st.ignore covers only
// strat.exe data (selftest.h:81-82), and st.buf buffers are compared
// whole - so an object whose ctor stores fresh heap pointers cannot be
// an st.buf (the arena VA moves per side, Q52: first attempt went NONDET
// at buffer+0x36, the pIgnoredDPIDs dword). The facade object is a real
// heap block instead; heap contents are outside the comparison and every
// fact is asserted as an st.ret boolean (chunk-3/4 recipe again).
RE_SELFTEST(0x0041bff0, "CNetSessionFacade_Ctor", 8)
{
    typedef CNetSessionFacade *(__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    st.ignore(0x0056f920, 0x400);              // SmartHeap control block (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)ST_MQ_MALLOC(0x90);
    st.ret(self != NULL);
    if (!self) return;
    memset(self, 0xa5, 0x90);
    uint8_t *o = (uint8_t *)self;
    st.ret(st.call<Fn>(self) == self);               // 0041c13e MOV EAX,ESI
    st.ret(*(uint32_t *)(o + 0x38) == 0);            // nElemSize      0041c010
    st.ret(*(uint32_t *)(o + 0x3c) == 0x10);         // nBlockCount    0041c009
    st.ret(*(uint32_t *)(o + 0x44) == 0x200);        // nBucketCount   0041c029
    st.ret(*(uint32_t *)(o + 0x4c) == 0x1ff);        // mask 0x200-1   0041c058
    uint32_t *bk = *(uint32_t **)(o + 0x48);
    st.ret(bk != NULL && bk[0] == 0 && bk[0x1ff] == 0);   // REP STOSD fill
    uint32_t *sl = *(uint32_t **)(o + 0x40);              // ResetAndClear's
    st.ret(sl != NULL && sl[1] == 0 && sl[2] == 4 && sl[3] == 8
           && sl[4] == 4 && sl[5] == 0);                 // fresh header
    uint32_t *ig = *(uint32_t **)(o + 0x34);              // pIgnoredDPIDs
    st.ret(ig != NULL && ig[0] != 0 && ig[1] == 0 && ig[2] == 4
           && ig[3] == 8 && ig[4] == 2 && ig[5] == 1);   // bZeroInit = 1
    st.ret(*(uint32_t *)(o + 0x84) != 0);                // new manager
    st.ret(*(uint32_t *)(o + 0x50) == 0 && *(uint32_t *)(o + 0x54) == 0
           && *(uint32_t *)(o + 0x58) == 0 && *(uint32_t *)(o + 0x5c) == 0
           && *(uint32_t *)(o + 0x8c) == 0);             // 0041c12c-3b
    st.ret(*(uint32_t *)(o + 0x00) == 0 && *(uint32_t *)(o + 0x04) == 0
           && *(uint32_t *)(o + 0x30) == 0 && *(uint32_t *)(o + 0x7c) == 0
           && *(uint32_t *)(o + 0x80) == 0 && *(uint32_t *)(o + 0x88) == 0);
    ST_MQ_FREE(self);
}

// 0x0041b530 CMultiplayerSetupScreen_ScalarDeletingDtor (thiscall ECX=this
// (ESI), E+4 = uFlags - only bit 0 of the LOW BYTE is examined: 0041b538
// TEST byte [ESP+8],0x1 - RET 4 at 0041b54b; pack asm 0041b530..b54b THIS
// session): PUSH ESI / MOV ESI,ECX / CALL CMultiplayerSetupScreen_Destruct
// 0x00510970 (0041b533; hooked RE_REPLACE_SIG mpsetup.cpp:493 per the
// fnctx 0x00510970 dump THIS session, bare RET) / (uFlags&1) ? PUSH ESI +
// CALL Mem_Free 0x00523220 + ADD ESP,4 (0041b53f-45) / MOV EAX,ESI (the
// this pointer back) / POP ESI / RET 4. The rebuilt body
// (d3dapp.cpp:4046..4060) matches. Gate = the 0x00419cb0 recipe: `this`
// must be a REAL heap block because the odd arm frees it (chunk-3
// ST_MQ_MALLOC + recycler probe + st.side oracle). The 0x2dc8 object is
// ZERO-filled, so every pointer guard in Destruct takes the skip path
// (its fnctx decomp THIS session: +0x2db4/+0x284/+0x1c98/+0x1c9c/
// +0x1c48../+0x25c/+0x1ca0 all tested != 0), the 41 CSpriteSurface_Dtor
// 0x00502f30 calls are zero-safe (sprite.cpp:170..174 read THIS session:
// `if (self->surface)` else plain memset), and 0x004fe570/0x00508ce0/
// 0x004fec50/0x00518940 run the SAME code on both sides (hooks installed
// in the child), so what the diff actually covers is the six wrapper
// instructions plus the free/no-free outcome - the old I99 note (line
// 721, "uninitialised game object + no CRT heap") is obsolete on the
// heap half and the game-object half is now a deliberate zero fixture.
RE_SELFTEST(0x0041b530, "CMultiplayerSetupScreen_ScalarDeletingDtor", 8)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    // DISTINCT size per case (3 classes) so the probe can only return THIS block.
    uint32_t sz = 0x2dc8u + 0x40u * (uint32_t)(st.index % 3);
    void *obj = ST_MQ_MALLOC(sz); st.ret(obj != NULL);
    if (!obj) return;
    memset(obj, 0, sz);                               // zeroed shell, all guards NULL
    uint32_t f = st.rand();                           // bits above 0 ignored by both sides
    f = (f & ~0xffu) | (uint32_t)(st.index & 1);      // even/odd arm alternates
    void *r = st.call<Fn>(obj, f);
    st.ret(r == obj);                                 // 0041b548 MOV EAX,ESI
    void *p = ST_MQ_MALLOC(sz);
    if (st.side == 1 && (f & 1) != 0 && p != obj) st.ret(0xbadb0f52u); // oracle (chunk-3)
    st.ret(p == obj);                                 // odd: freed at 0041b540; even: ours
    if (p && p != obj) ST_MQ_FREE(p);                 // fresh cell (even arm / VA shift)
    if ((f & 1) == 0) ST_MQ_FREE(obj);                // even: the dtor must not have freed
    else if (p == obj) ST_MQ_FREE(obj);               // odd: the probe took the freed cell
}

// RE_SELFTEST_SKIP(0x0041ae10): CNetLobbyStateMachine_Tick - thiscall
// ECX=this (EBP), RET 0 (bare C3 at 0041ae8a/ae96/b199/b1e6/b251/b269);
// the switch is MOVSX byte [EBP] vs CMP 4 / JA 0x0041b262 /
// JMP [EAX*4+0x0041b26c] (0041ae1d-2a), states > 4 and the tail 0041b262
// just return. Rebuilt body (d3dapp.cpp:3743..3936) audited against the
// pack asm THIS session and matches, incl. the case4 -> case0 fallthrough
// (0041b19a falls straight into 0041b19e) and the tautological
// TEST-constant string guards at 0041b016/b03e/b06a (the original tests a
// fixed address, never NULL - mirrored). Not gated (all per the pack asm):
// case1 runs the DDraw fill chain DDraw_BltWithRetry 0x0041b4d0
// (0041ae63; the stack DDBLTFX is zeroed by REP STOSD 0x19 dwords at
// 0041ae3c, gets dwSize 0x64 at 0041ae4c and is passed with flags
// 0x1000400 at 0041ae55 - asm.py's slot comments there are "?" so the
// slot is not pinned),
// FlipOrBlitPrimarySurface 0x0050af80 (0041ae68) and DDraw_
// ClearBackBufferWithColor 0x0041b460 (0041ae73); case3 calls NetLobby_
// SetupLoadingBackgroundAndCursor (0041aea9), the CD-ROM gate on
// [0x005f00bc]/[0x00574b24] (0041aeb3-eb), operator new 0x90 +
// CNetSessionFacade_Ctor 0x0041bff0 into g_NetSession_574644
// (0041aecd..e6 - the ctor itself is gated above), the wizard call
// 0x0041c150 with 7 pushes 0x5b89c0/0x5749c0/ESI/0x5bd928/4/0/0
// (0041af07 - itself skipped below), MessageBoxA [0x006006c8] on the
// error strings 0x00542454/464/47c + caption 0x005424a0, a
// timeGetTime [0x006007b0] poll loop via CALL EBP with deadline +15000
// (0041af5c-17), the player-table walk FindSlotByDPID 0x00406310
// (0041afa9) with the g_PeerSlotClearMask table 0x005423b8 ANDed into
// g_5745b4/b8/bc (0041afb5-da), the checkVal>=0 path jumping OVER the
// 0041afe6 CMP so the JNZ at 0041afe9 reuses CMP EAX,EBX's flags (the
// rebuild's if/else is equivalent), CNetWorldSyncManager_SetPlayerSlotField0
// 0x0041ca90 (0041aff3), PollConnectionStatus 0x0041c7c0 (0041affe),
// ShutdownAndDestroyGlobal 0x0041ce00 (0041af52/b097), Cursor_Hide
// 0x00427830, the cutscene display restore D3DApp_SetCooperativeLevel
// 0x00421720 + DD_SetDisplayMode 640/480/16 (0041b0c0/d1), the
// IsLost/Restore vtable slots [EDX+0x60]/[ECX+0x6c] on
// g_pPrimarySurface_5fe22c / g_pBackBuffer_5fe230 (0041b0d6-5fe230..
// 10f), a 32-try raw BackBuffer Blt [EDX+0x14] loop with Sleep 0x21
// [0x00600570] (0041b134-5d), SoftwareCursor_InitAndLoadCursors
// 0x00427950(1,1,1) (0041b16b), g_PaintCallback_574a80 = 0,
// DeleteObject [0x006004f0] of g_LoadingBitmap_57460c (0041b186-8c);
// case0 (and the 4->0 fallthrough) either clears to the main menu
// (FM_ClearMouse 0x004e19e0 on 0x005b9cdc, CMainMenuBackground_ResetState
// 0x00508fb0, RenderMainMenuScreen 0x00509350 twice around
// FlipOrBlitPrimarySurface, g_mainMenuSel_5bd504 = 0) or starts MP setup:
// g_574b34=0 / g_574b38=1, CMultiplayerSetupScreen_ScalarDeletingDtor
// 0x0041b530 (gated above) on g_pObj_5b7cec, operator new 0x2dc8
// (0041b213), CNetPlayerTable_ResolveLocalPlayerSlot 0x00404960 on
// session+0x04 (0041b22e), CMultiplayerSetupScreen_Construct 0x0050ff50
// (0041b236), g_mainMenuSel = 0x0b. HWND/PropertySheet/DirectPlay/
// DirectDraw + wall clock + 2 fresh objects per call: rule-skip. Rebuild
// audit: no mismatch found.

// RE_SELFTEST_SKIP(0x0041b280): NetLobby_SetupLoadingBackgroundAndCursor
// - thiscall ECX=this (never read - SUB ESP,0x110 frame, RET 0 at
// 0041b39e; pack asm 0041b280..b39e THIS session). SoftwareCursor_
// Destroy 0x00428320 (0041b28a); when g_bCutscenesEnabled_5b78cc != 0:
// D3DApp_SetCooperativeLevel(g_pD3DApp_5b89c0, 0) + D3DApp_RestoreDisplayMode
// (0041b298-aa); GetDC [0x00600704] / GetDeviceCaps [0x006004f4] indices
// 0xc=BITSPIXEL then 0xe=PLANES / ReleaseDC [0x00600700] (0041b2ae-d2);
// strcpy from g_StrLoadingBg0_5424a8 into the local name buffer
// (REP SCASB + MOVSD/MOVSB 0041b2dd-fc); IMUL planes*bits (0041b2e8)
// with CMP 8 / JG SIGNED (0041b2ff-304) - on <=8 the handle stays NULL.
// Audit finding pinned this session: 0041b30a..1a pushes SIX dwords and
// the CALL at 0041b31c consumes only the LAST one - [0x0060056c] is
// GetModuleHandleA (IAT name bytes at 0x006008a4 read THIS session,
// arg NULL); the five earlier pushes are LoadImageA's own arguments,
// consumed by the CALL at 0041b323 ([0x006006fc] = LoadImageA, name
// bytes 0x00600c98) as (hMod, name, IMAGE_BITMAP 0, 0, 0,
// LR_CREATEDIBSECTION 0x2000). The rebuild (d3dapp.cpp:3938..3979)
// spells exactly that GetModuleHandleA+LoadImageA pair: NO mismatch. The
// LoadImage result feeds TEST EAX + MOV [0x0057460c],EAX (0041b329-2b),
// GetObjectA [0x006004cc](h, 0x18, &g_LoadingBitmapInfo_5745d8)
// when non-NULL (0041b33a), g_PaintCallback_574a80 = 0x0041b3a0 (a CODE
// address, 0041b340), Cursor_Restore 0x004278d0, LoadCursorA
// [0x006006e0](NULL, 0x7f00 = IDC_ARROW) + SetCursor [0x006006dc],
// GetWindowRect [0x006006ac](g_pD3DApp, RECT at E-0x110) then
// SetCursorPos [0x006006f8]((right-left) SAR 1, (bottom-top) SAR 1)
// (0041b363-8e - arithmetic shift; the rebuild's signed >> on int is
// equivalent). All GDI/window/cursor calls + the paint-callback code
// address: rule-skip, and no st.buf fixture can give GetDC/LoadImageA
// stable equal results.

// RE_SELFTEST_SKIP(0x0041b460): DDraw_ClearBackBufferWithColor -
// thiscall ECX=this (unused), E+4 pDestRect, E+8 dwFillColor, RET 8 at
// 0041b4c6; pack asm 0041b460..4c6 THIS session. DDBLTFX zero-filled on
// the frame (REP STOSD 0x19 dwords from E-0x64, 0041b46b-76), dwSize
// 0x64 (0041b482), dwFillColor = arg2 at struct+0x50 (0041b48a); the
// 32-try loop calls g_pBackBuffer_5fe230 vtable slot +0x14 (Blt) with
// (pDestRect, NULL, NULL, 0x1000400 = DDBLT_WAIT|DDBLT_COLORFILL, &fx)
// (0041b493-ab), on failure Sleep 0x21 [0x00600570] + the dead second
// TEST ESI (0041b4b6 - hr cannot change), DEC/JG retry. The rebuilt body
// (d3dapp.cpp:3981..4008) matches every element incl. the dead second
// test. DirectDraw COM + Sleep: rule-skip (the milestone names DDraw
// calls for SKIP; a fake vtable would test only this 6-line wrapper and
// the Sleep path).

// RE_SELFTEST_SKIP(0x0041b4d0): DDraw_BltWithRetry - thiscall ECX
// (PUSHed at 0041b4d0, unused), args E+0x4..E+0x18 =
// pSurface/pDestRect/pSrcSurface/pSrcRect/dwFlags/pDDBltFx, RET 0x18 at
// 0041b52b; pack asm 0041b4d0..52b THIS session. Retry counter is the
// stack local [ESP+0x10]=0x20 (0041b4e1, 0041b512-19 DEC/TEST/MOV/JG -
// a memory local, so the rebuild's local int mirrors it), the loop calls
// pSurface vtable +0x14 Blt with exactly (dest, srcsurf, srcrect,
// flags, fx) (0041b4e9-fd) and sleeps 0x21 on failure; return value =
// SETZ of (hr == 0) (0041b51f/526 - the rebuild's ternary matches).
// DirectDraw COM + Sleep: rule-skip (this is the Blt the case1 display
// chain of 0x0041ae10 uses; the real surface object is the game's).

// RE_SELFTEST_SKIP(0x0041c150): CNetWorldSyncManager_InitAndRunWizard -
// thiscall ECX=this (EBP), 7 stack args (RET 0x1c at 0041c22e/c294/c3c7/
// c4ed), args: hWndParent, hInstance, uWizardFlags, bShowDialog,
// nMaxPlayers, bAutoStart, uJoinOnly (slots E+0x4..E+0x1c); pack asm
// 0x0041c150..c4ed THIS session (asm.py: "53 of 311 instructions rest on
// the indirect-call assumption (~)" - the 0041c446 "~E-0x90" slot is one
// of those, not evidence of an uninitialised read). Rebuilt body
// (d3dapp.cpp:4256..4387, read THIS session) matches the asm:
// DisconnectSession 0x0041cd30(0) (0041c15e); the field stores
// +0x1c=nMaxPlayers (0041c164/75), +0x08=bShowDialog, +0x28=SETZ
// (bAutoStart==0) (0041c178/91), +0x20/24/2c/7c/80 zeroed; the old
// pIgnoredDPIDs chain freed (0041c1a0-b7); CDynArray_Create(4,8,2,1)
// (0041c1ba-cd); hash buckets memset + CFreeListPool_ResetAndClear
// 0x0041dfb0 + ResetWorldState 0x0041cba0 (0041c1d5-f5); queue map:
// operator new 0x28 + CNetMessageQueueMap_Ctor 0x004198e0 -> +0x04 and
// g_NetMessageQueueMapPtr 0x00574120 (0041c1fa-33), NULL -> return 0
// (0041c220-2e); lobby: operator new 0x14 + CDirectPlayLobby_Ctor
// 0x00415f70 with (bShowDialog, 0x00574648, 0x33) (0041c244-55), NULL ->
// queue-map dtor 0x004199f0 + free, +0x04=0, return 0 (0041c266-94);
// registry pair Hook_RegCreateKey 0x0041ab20 (0x80000002 + subkey
// 0x0054252c) / CRegistryKey_QueryValue 0x0041abb0 (0x00542524, type 1,
// 64-byte buffer, 0x3f) else GetUserNameA [0x00600488] (0041c2ca-dc),
// empty -> strcpy 0x0054251c else buf[63]=0 (0041c2e2-312), Close
// 0x0041ab60; wizard: operator new 0x1f8 + CNetConnectionWizard_Ctor
// 0x004172c0 (8 pushes, arg order verified against 0041c331-59: pLobby,
// 0x005424d0, uWizardFlags [E+0xc], name, 0, 0x0054252c, [EBP+0x1c],
// arg7) then CNetConnectionWizard_RunPropertySheet 0x00417410 (hInst,
// hWnd, 64-byte out-name, 0x40) - a MODAL property sheet; transport
// stored at +0x00 BEFORE the NULL test (0041c38a-8d), name changed
// (inline 2-byte-per-iter strcmp, SBB/SBB-1 at 0041c3d2-f6) ->
// RegCreateKey + CRegistryKey_SetValue 0x0041ab80 (strlen+1 via SCASB)
// + Close; vtable slot-0 scalar deleting dtors PUSH 1 for wizard and
// lobby (0041c43e-4e); CreateDialogParamA [0x00600718] (hInst, 0x64,
// parent, DLGPROC 0x0041d8e0, 0) -> +0x30 when NULL (0041c450-76),
// ShowWindow [0x006006e4] SW_SHOWDEFAULT 0xa when arg6 (0041c479-8a),
// AppendStatusDialogText 0x0041d860 (0x00542504, + [0x005424e0] with
// +0x1c when [[+0x00]+0x138] i.e. bIsHost) and
// CNetPlayerTable_RegisterCallbacks 0x00412a10 with the three callback
// code addrs 0x0041d650/670/690 on transport+0x04 (0041c4bd-d9);
// return 1 (0041c4e1). PropertySheet + registry + modal dialog +
// DirectPlay lobby: rule-skip (the lobby/DPlay half also needs the
// DirectPlay COM API). Rebuild audit: no mismatch found.

// =========================================================================
// Session 373 - Milestone 136e chunk 6: CNetWorldSyncManager_* facade
// helpers 0x0041c4f0..0x0041cef0 (pack asm read THIS session). All eight
// rebuilt bodies (d3dapp.cpp:4389..5027) audited line by line against the
// pack asm: NO mismatch found.
// Fixture facts (one layout, cross-checked between the three pack asm
// readers 0041c82b/0041c9d2/0041ca41): the player table is EMBEDDED at
// transport+0x04 (mpsetup.h:131 CNetPlayerTable, 0x48): pSlots table+0x08
// (= transport+0x0c, 0041ca50/0041c9e1), nPlayers table+0x0c, nMaxPlayers
// table+0x10 (transport+0x14, CMP 0041c832/0041c9d2/0041ca41),
// nSlotFieldDefault table+0x14 (0041c85e/0041ca03/0041ca6f read it for an
// out-of-range slot), dpidLocalPlayer table+0x28, nLocalPlayerSlot
// table+0x2c, cs table+0x30; entry stride 0x20 (SHL 0x5 0041ca55),
// entry+0x00 = dpid (active TEST), entry+0x18 = player number
// (0041c9e4 [EAX+EBP+0x18], 0041ca5d [EAX+0x18]). CS idiom = static-init
// (LockCount -1, balanced Enter/Leave; proven byte-identical at
// st_net_transport.cpp:3707). Mask table g_PeerSlotClearMask_5423b8
// ANDed into g_5745b4/b8/bc at 0041c6b1-bc / 0041c7ef-0041c81a.
// =========================================================================

// Pin timeGetTime for arms that reach CNetTransport_UpdateAndDispatchQueues
// 0x0040ffe0 (original side CALL [0x006007b0], rebuilt side imp_timeGetTime):
// idiom copied from st_net_transport.cpp:3163-3191 (read THIS session).
extern "C" void *st_da373_imp_timeGetTime asm("__imp__timeGetTime@0");
static uint32_t re_st_da373_fixedTimeGetTime(void) { return 0x11223344u; }
static uint32_t st_da373SavedTimeIat;
static void *st_da373SavedOurIat;
static DWORD st_da373OurIatOldProt;
static void st_da373PinTime(void)
{
    st_da373SavedTimeIat = *(uint32_t *)(uintptr_t)0x006007b0;
    *(uint32_t *)(uintptr_t)0x006007b0 = (uint32_t)(uintptr_t)&re_st_da373_fixedTimeGetTime;
    VirtualProtect(&st_da373_imp_timeGetTime, sizeof st_da373_imp_timeGetTime, PAGE_READWRITE,
                   &st_da373OurIatOldProt);
    st_da373SavedOurIat = st_da373_imp_timeGetTime;
    st_da373_imp_timeGetTime = (void *)&re_st_da373_fixedTimeGetTime;
}
static void st_da373RestoreTime(void)
{
    DWORD tmp;
    *(uint32_t *)(uintptr_t)0x006007b0 = st_da373SavedTimeIat;
    st_da373_imp_timeGetTime = st_da373SavedOurIat;
    VirtualProtect(&st_da373_imp_timeGetTime, sizeof st_da373_imp_timeGetTime,
                   st_da373OurIatOldProt, &tmp);
}

// Minimal safe 0x454-byte CNetTransport for the 0x0040ffe0 pump arms
// (distilled from the 160-case gate at st_net_transport.cpp:3712-3746 read
// THIS session): stats +0x194 / seqid purge +0x450 / send-backoff +0x1d8
// early-out 0xFFFFFFFF, static-init CS at +0x34 (player table) and +0x204
// (recv queue), all queue heads NULL, zero dispatcher at +0x08c, lazy
// opcode arm pinned off (init flag + wire map in an st.buf), keep-alive
// mask 0x005422c4 = 0, and g_5745b4/b8/bc at a fixed value so the
// AND-update is observable and equal both sides.
static void st_da373PinTransport(uint8_t *tr, uint8_t *disp, const uint8_t *wire)
{
    memset(tr, 0, 0x454);
    *(uint32_t *)(tr + 0x08c) = (uint32_t)(uintptr_t)disp;
    *(uint32_t *)(tr + 0x194) = 0xFFFFFFFFu;
    *(uint32_t *)(tr + 0x450) = 0xFFFFFFFFu;
    *(uint32_t *)(tr + 0x1d8) = 0xFFFFFFFFu;
    memset(tr + 0x034, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(tr + 0x034))->LockCount = -1;
    memset(tr + 0x204, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(tr + 0x204))->LockCount = -1;
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = (uint8_t *)(uintptr_t)wire;
    g_5745b4 = g_5745b8 = g_5745bc = 0xF0F0F0F0u;
    *(uint32_t *)(uintptr_t)0x005422c4 = 0;
}

// 0x0041c9b0 CNetWorldSyncManager_FindSlotByPlayerNumber (thiscall ECX=this,
// E+0x4 nPlayerNumber, RET 4 at 0041ca2c; pack asm 0041c9b0..ca2c THIS
// session). transport NULL -> -1 (0041c9b8 JZ); loop over byte offsets
// 0,0x20,0x40,0x60 (ADD EBP,0x20 / CMP EBP,0x80 JL 0041ca12-20): inside
// range (TEST EBP JL dead-true mirror + CMP EAX,[table+0x10]) -> EnterCS
// [table+0x30] (0041c9d7 LEA EDI,[ESI+0x30]), nNum = [[table+8]+off+0x18],
// active = [[table+8]+off] != 0 SETNZ (0041c9ed-90), LeaveCS; out of range
// -> nNum=[table+0x14], active=0 (0041ca03). active && nNum==arg -> return
// slot EAX (0041ca0c-10); else -1 (OR EAX,0xffffffff 0041ca22). Rebuilt
// body (d3dapp.cpp:4625..4657) matches every element. 12 cases: NULL
// transport / forced hit at a random in-range slot / all-random hit+miss.
RE_SELFTEST(0x0041c9b0, "CNetWorldSyncManager_FindSlotByPlayerNumber", 12)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x50);          // transport stub, table at +0x04
    memset(tr, 0, 0x50);
    SNetPlayerTableEntry *slots =
        (SNetPlayerTableEntry *)st.buf(2, 4 * sizeof(SNetPlayerTableEntry));
    st.fill(slots, 4 * sizeof(SNetPlayerTableEntry));
    tr += 0x04;                                        // table view: pSlots +8, max +0x10, cs +0x30
    *(SNetPlayerTableEntry **)(tr + 0x08) = slots;
    *(int32_t *)(tr + 0x10) = (int32_t)st.range(0, 4); // nMaxPlayers
    memset(tr + 0x30, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(tr + 0x30))->LockCount = -1;
    int32_t target = (int32_t)st.rand();
    int32_t arm = (int32_t)(st.index % 3);
    if (arm == 0) {
        self->pTransport = NULL;                       // 0041c9b8 -> OR EAX,-1
    } else {
        self->pTransport = (CNetTransport *)(tr - 0x04);
        if (arm == 1 && *(int32_t *)(tr + 0x10) > 0) {
            int k = (int)st.range(0, (uint32_t)(*(int32_t *)(tr + 0x10) - 1));
            slots[k].aSlotField[0] = target;           // number == arg
            slots[k].dpid = (uint32_t)(target != 0 ? target : 0x11223344); // active
        }
    }
    st.ret(st.call<Fn>(self, target));
}

// 0x0041ca30 CNetWorldSyncManager_GetPlayerNumberBySlot (thiscall ECX=this,
// E+0x4 nSlot, RET 4 at 0041ca86; Ghidra C of 0x0041ca30 from the pack THIS session:
// `iVar1 = *in_ECX` then `(param_1 < 0) || (*(int *)(iVar1 + 0x14) <= param_1)` ->
// `iVar3 = *(int *)(iVar1 + 0x18)`, else EnterCriticalSection(iVar1 + 0x34),
// `piVar2 = (int *)(*(int *)(iVar1 + 0xc) + param_1 * 0x20)`, `iVar3 = piVar2[6]`,
// `bVar4 = *piVar2 != 0`, LeaveCriticalSection, return bVar4 ? iVar3 : -1).
// EDI = transport (0041ca33, NO +4: pSlots [EDI+0x0c], max [EDI+0x14],
// default [EDI+0x18], cs [EDI+0x34] = the table view shifted by 4); NULL ->
// -1 (0041ca37); slot<0 or >=max -> nNum=[table+0x14] view, active=0
// (0041ca6f); in range -> EnterCS (0041ca46 LEA EBX,[EDI+0x34]),
// EAX = [EDI+0xc] + slot*0x20 (SHL 0x5 0041ca55), EDI=[EAX+0x18],
// active=SETNZ([EAX]!=0), LeaveCS; active -> return [entry+0x18], else -1.
// Rebuilt body (d3dapp.cpp:4721..4749) matches.
// M145-2 (review row t3_s0211): claim (a) is STALE - the wrapped `st.range(-2, 6)` is
// not in the shipped body any more (a grep of `st.range\(\s*-` over src/selftest hits
// only st_component.cpp:1273). Claim (b) is REAL: with 12 cases and arm = index % 4 only
// 3 cases reached the in-range arm, and nMaxPlayers was random 0..4 there, so the
// critical-section lookup core (EnterCS -> entry+0x20*slot -> entry+0x00 test -> LeaveCS)
// ran in a minority of those 3. Now 24 cases, arms 0..5 by st.index % 6: arms 3/4/5 pin
// nMaxPlayers = 4 and slot 0..3 (active entry -> return entry+0x18; dpid == 0 -> -1;
// random dpid), arms 1/2 keep the out-of-range default field, arm 0 the NULL transport.
// The CR stays armed to the initialised-unlocked state (LockCount -1): a zeroed
// CRITICAL_SECTION must never reach Enter/LeaveCriticalSection (kernel-CR rule).
RE_SELFTEST(0x0041ca30, "CNetWorldSyncManager_GetPlayerNumberBySlot", 24)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x50);
    memset(tr, 0, 0x50);
    uint8_t *slots = (uint8_t *)st.buf(2, 8 * 0x20);   // entry stride 0x20 (0041ca55 SHL 5)
    st.fill(slots, 8 * 0x20);
    self->pTransport = (CNetTransport *)tr;            // the asm's EDI = transport base
    *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)slots;   // table+0x08 pSlots
    int32_t arm = (int32_t)(st.index % 6);
    *(int32_t *)(tr + 0x14) = (arm >= 3) ? 4 : (int32_t)st.range(0, 4); // table+0x10 nMaxPlayers
    *(int32_t *)(tr + 0x18) = (int32_t)st.range(0x100, 0x3ff);          // table+0x14 default
    memset(tr + 0x34, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(tr + 0x34))->LockCount = -1;
    int32_t slot = (int32_t)st.range(0, 3);
    if (arm == 0) self->pTransport = NULL;
    else if (arm == 1) slot = -(int32_t)st.range(1, 5);
    else if (arm == 2) slot = (int32_t)st.range(4, 9);
    else {
        uint32_t dpid = (arm == 4) ? 0u : (arm == 3) ? (st.rand() | 1u) : st.rand();
        *(uint32_t *)(slots + (size_t)slot * 0x20 + 0x00) = dpid;   // *piVar2 != 0
        *(uint32_t *)(slots + (size_t)slot * 0x20 + 0x18) = (uint32_t)st.range(0x400, 0x4ff);
    }
    st.ret(st.call<Fn>(self, slot));
}

// 0x0041ca90 CNetWorldSyncManager_SetPlayerSlotField0 (thiscall ECX=this,
// E+0x4 nSlot, E+0x8 uValue, RET 8 at 0041caaa/caaf; pack asm 0041ca90..caaf
// THIS session): transport NULL -> XOR EAX (0041caad); else tail CALL
// 0x00412b30 with ECX = transport+4 (LEA 0041caa2) and PUSH order
// (value, field 0, slot) (0041ca96-a1) - the slot array is written at
// entry+0x18+field*4 in the callee (00412b65, gated at
// st_net_transport.cpp:5163 with localSlot==0 + nPlayers<=1 -> the simple
// ladder: write, one LeaveCS, return 1). Rebuilt body (d3dapp.cpp:4689..4701)
// matches the arg order and the ECX bias. The slots st.buf is compared
// whole, so the (slot, field=0, value) marshalling shows as the exact
// entry+0x18 write. 12 cases: NULL / out-of-range x2 arms / in-range writes.
RE_SELFTEST(0x0041ca90, "CNetWorldSyncManager_SetPlayerSlotField0", 12)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t, uint32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x50);
    memset(tr, 0, 0x50);
    SNetPlayerTableEntry *slots =
        (SNetPlayerTableEntry *)st.buf(2, 8 * sizeof(SNetPlayerTableEntry));
    st.fill(slots, 8 * sizeof(SNetPlayerTableEntry));
    self->pTransport = (CNetTransport *)tr;
    *(SNetPlayerTableEntry **)(tr + 0x0c) = slots;     // table+0x08
    *(int32_t *)(tr + 0x10) = (int32_t)st.range(0, 1); // table+0x0c nPlayers <= 1
    *(int32_t *)(tr + 0x14) = 4;                       // table+0x10 nMaxPlayers
    *(int32_t *)(tr + 0x30) = 0;                       // table+0x2c nLocalPlayerSlot
    memset(tr + 0x34, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(tr + 0x34))->LockCount = -1;
    int32_t slot;
    int32_t arm = (int32_t)(st.index % 3);
    if (arm == 0) slot = (st.rand() & 1) ? -(int32_t)st.range(1, 3)
                                         : (int32_t)st.range(4, 8);
    else if (arm == 1) self->pTransport = NULL, slot = (int32_t)st.range(0, 3);
    else slot = (int32_t)st.range(0, 3);
    st.ret(st.call<Fn>(self, slot, st.rand()));
}

// 0x0041cef0 CNetWorldSyncManager_PumpNetwork (thiscall ECX=this, bare RET
// at 0041cefb; pack asm 0041cef0..cefb THIS session): NULL-checked tail
// JMP to CNetTransport_UpdateAndDispatchQueues 0x0040ffe0 (0041cef6). The
// callee is hooked, so both sides run the SAME rebuilt body - what this
// gate proves is the [this+0x00] test and the tail call; the callee's own
// 160-case gate (st_net_transport.cpp:3712) covers its blocks. No st.ret:
// the facade + transport buffers and the pinned globals are the payload
// (st_net_sync.cpp's 0x0040ef80 gate is the no-ret precedent).
RE_SELFTEST(0x0041cef0, "CNetWorldSyncManager_PumpNetwork", 8)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);        // dispatcher view, all-zero
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);                             // bNeedsRebuild 0, counts 0
    if (st.index % 2 == 0) self->pTransport = NULL;    // 0041cef4 JZ -> plain RET
    else self->pTransport = (CNetTransport *)tr;
    st_da373PinTime();
    st.call<Fn>(self);
    st_da373RestoreTime();
}

// 0x0041c7c0 CNetWorldSyncManager_PollConnectionStatus (thiscall ECX=this,
// bare RET at 0041c984/c98f; pack asm 0041c7c0..c98f THIS session). First
// section (ESI = transport+4): nLocalSlot<0 && dpidLocal!=0 -> CALL
// 0x00406310 FindSlotByDPID, store result, and on nSlot>=0 AND the three
// mask words with g_PeerSlotClearMask_5423b8[nSlot] (0041c7ef-0041c81a -
// INLINE here, unlike the 0x00404510 helper call in 0x0041c4f0). EBX =
// nLocalSlot (0041c820); >=0 and transport!=NULL (reloaded 0041c82b, NO
// +4 there) and slot < [transport+0x14]: EnterCS transport+0x34, nNum =
// [[transport+0xc]+slot*0x20+0x18], active=SETNZ([entry]) (0041c837-56);
// else nNum=[transport+0x18], active=0 (0041c85e); playerNumber = active ?
// nNum : -1. Pump arm iff status==0 || slot<0 || number<0 (0041c87d-8e):
// 0x0040ffe0 + the PeekMessage/WM_QUIT pump. Status arms: ==2 -> Broadcast
// 0x0040eb70(2) when transport+0x138 + guarded dialog destroy; ==1 &&
// slot>=0 and ==3 -> guarded dialog destroy. Last: (slot<0 || number<0) &&
// status==1 -> 0 else return status (0041c969-85). Rebuilt body
// (d3dapp.cpp:4526..4607) matches every element incl. the transport reload
// at 0041c82b. 8 cases cover the mask path, the CS read, all status arms,
// the pump entry and both returns. hStatusDlg fixed 0: IsWindow(0)=FALSE
// on both sides and DestroyWindow is never reached (0041c90b/92c/949 TEST).
RE_SELFTEST(0x0041c7c0, "CNetWorldSyncManager_PollConnectionStatus", 8)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(4, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(0, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(1, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(2, 0x100);
    SNetPlayerTableEntry *slots =
        (SNetPlayerTableEntry *)st.buf(3, 4 * sizeof(SNetPlayerTableEntry));
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    st.fill(slots, 4 * sizeof(SNetPlayerTableEntry));
    self->pTransport = (CNetTransport *)tr;
    self->hStatusDlg = NULL;
    *(SNetPlayerTableEntry **)(tr + 0x0c) = slots;     // table+0x08
    *(int32_t *)(tr + 0x10) = 1;                       // table+0x0c nPlayers
    *(int32_t *)(tr + 0x14) = 4;                       // table+0x10 nMaxPlayers
    *(int32_t *)(tr + 0x138) = 0;                      // bIsHost -> no Broadcast
    int32_t arm = (int32_t)(st.index % 8);
    int32_t nLocalSlot = -1, status = 1; uint32_t dpid = 0;
    switch (arm) {
    case 0: nLocalSlot = 2; dpid = 0; status = 1;
        slots[2].dpid = 0x99; slots[2].aSlotField[0] = 7; break;   // no pump, ret status
    case 1: nLocalSlot = 2; dpid = 0; status = 1;
        slots[2].dpid = 0; break;                                   // number<0 -> pump, ret 0
    case 2: nLocalSlot = 7; dpid = 0; status = 3; break;            // >=max -> default, pump
    case 3: nLocalSlot = -1; dpid = 0x1234; status = 2;
        for (int i = 0; i < 4; i++) slots[i].dpid = 0;
        slots[1].dpid = 0x1234; break;               // FindSlot hit -> mask AND at slot 1
    case 4: nLocalSlot = -1; dpid = 0x1234; status = 1;
        for (int i = 0; i < 4; i++) slots[i].dpid = 0xABCD0u + i;
        slots[1].dpid = 0; break;                    // FindSlot miss -> slot stays -1
    case 5: nLocalSlot = 0; dpid = 0; status = 0;
        slots[0].dpid = 1; slots[0].aSlotField[0] = 5; break;       // status==0 -> pump, ret 0
    case 6: nLocalSlot = -1; dpid = 0; status = 4; break;           // unknown status, pump
    default: nLocalSlot = 3; dpid = 0; status = 1;
        slots[3].dpid = 0x77; slots[3].aSlotField[0] = -1; break;   // active but number<0
    }
    *(int32_t *)(tr + 0x2c) = (int32_t)dpid;          // table+0x28 dpidLocalPlayer
    *(int32_t *)(tr + 0x30) = nLocalSlot;             // table+0x2c nLocalPlayerSlot
    self->nConnectionStatus = status;
    st_da373PinTime();
    int32_t r = st.call<Fn>(self);
    st_da373RestoreTime();
    st.ret(r);
}

// 0x0041cba0 CNetWorldSyncManager_ResetWorldState (thiscall ECX=this (EBP),
// bare RET at 0041cd24; pack asm 0041cba0..cd24 THIS session). Fixed stores
// +0x60=1, +0x64..+0x78=0 and g_NetSendSuppressed_573c2c=1 (0041cba5-cbc5);
// the dispatcher/qsort arm runs only when pCommandQueue36(+0x88)==NULL AND
// pTransport!=NULL (0041cbd0-db) - kept OFF here (transport NULL), the
// qsort/FindHandler/BinarySearch blocks belong to their own gated callees.
// pCommandQueue36 != 0 -> CNetCommandQueue_Clear 0x0040e0b0 (0041ccd8;
// zeroed queue: head +0x10 NULL -> no nodes); old +0x84 manager -> CALL
// Dtor 0x00401350 + Mem_Free 0x00523220 (0041cce9-ef, a zeroed 0x34 body
// takes the NULL-slab guards); then operator new 0x34 (0041ccf9) + Ctor
// 0x004011e0, store +0x84, return SETNZ (0041cd12-20). Rebuilt body
// (d3dapp.cpp:4795..4883) matches; its dispatcher-rebuild half was audited
// against 0041cbfb-ccc4 (fields +0x04 sorted/+0x08 count/+0x0c rebuild/
// +0x10-14 hook flags; the unconditional handler deref at 0041cc7b is
// mirrored with a comment) and its BinarySearch half against 0041ccac-ccbf.
// The facade must be a REAL heap block: +0x84 lands on a fresh pointer
// (the chunk-5 NONDET lesson) and the old-manager arm frees through the
// exe's own free. 4 cases, st.ret booleans only (heap not compared).
// M135k (session 512): block arms for the transport/handler ladder
// (0041cbe1..0041ccc8). The dispatcher (mpsetup.h CNetPacketDispatcher /
// SNetHandlerEntry, pArray = containers.h CDynArray) and its array live in one
// carved st.buf (no heap on the ladder path: 0041cc15 only READS pArray, and
// DestroyHandlerAt/InstantiateAllHandlers only touch entry+0x08, NULL here).
// The handler factory returns FILE-STATIC objects (the st_net_transport.cpp
// StTest_HandlerFactory1/2 pattern) so every stored pointer is side-invariant;
// their +0x08/+0x0c drive the hook-flag scan (0041cc7b..cca7) and the found
// 0x36 object is a zeroed queue, so CNetCommandQueue_Clear 0x0040e0b0 (the
// self-tested :1381 shape) returns at its NULL head. Wire byte for logical
// 0x36 comes from the pinned table (wtbl[i] = 0x80+i) => 0xB6.
// NOT armed: 0041cbe9 (lazy CALL 0x00407520 - no self-test of its own, see the
// 0x00401930 gate note) and 0041cd0e (Mem_Alloc(0x34) == NULL - heap succeeds).
static uint8_t s_wsyncHandler[2][0x140];
static void *__attribute__((thiscall)) StWsync_HandlerFactory1(void *pSelf)
{
    (void)pSelf;
    return &s_wsyncHandler[0];
}
static void *__attribute__((thiscall)) StWsync_HandlerFactory2(void *pSelf)
{
    (void)pSelf;
    return &s_wsyncHandler[1];
}
RE_SELFTEST(0x0041cba0, "CNetWorldSyncManager_ResetWorldState", 32)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    st.ignore(0x0056f920, 0x400);                      // SmartHeap control block (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)ST_MQ_MALLOC(0x90);
    st.ret(self != NULL);
    if (!self) return;
    memset(self, 0, 0x90);
    uint8_t *o = (uint8_t *)self;
    for (uint32_t off = 0x60; off <= 0x78; off += 4) *(uint32_t *)(o + off) = 0xa5a5a5a5u;
    CNetCommandQueue *oldQ = NULL;
    uint8_t *oldMgr = NULL;
    int32_t arm = (int32_t)(st.index % 8);
    if (arm == 1 || arm == 3) {
        oldMgr = (uint8_t *)ST_MQ_MALLOC(0x34);        // freed by the body (0041ccef)
        if (oldMgr) { memset(oldMgr, 0, 0x34); *(void **)(o + 0x84) = oldMgr; }
    }
    if (arm == 2) {
        oldQ = (CNetCommandQueue *)ST_MQ_MALLOC(sizeof(CNetCommandQueue));
        if (oldQ) { memset(oldQ, 0, sizeof(CNetCommandQueue)); *(void **)(o + 0x88) = oldQ; }
    }

    // ladder fixture (arms 3..7): facade+0x00 = transport, +0x8c = dispatcher
    uint8_t *arena = (uint8_t *)st.buf(0, 0x400);
    memset(arena, 0, 0x400);
    uint8_t *trans  = arena;                            // only +0x8c is read (0041cbfe)
    CNetPacketDispatcher *disp   = (CNetPacketDispatcher *)(arena + 0x100);
    CDynArray            *parr   = (CDynArray *)(arena + 0x140);
    SNetHandlerEntry     *entry  = (SNetHandlerEntry *)(arena + 0x180);
    g_bNetOpcodeTableInit_573d38 = 1;
    uint8_t *wtbl = (uint8_t *)st.buf(1, 0x40);
    for (uint32_t i = 0; i < 0x40; ++i) wtbl[i] = (uint8_t)(0x80u + i);
    g_abyWireOpcodeTable_573d3c = wtbl;
    memset(s_wsyncHandler, 0, sizeof(s_wsyncHandler));
    s_wsyncHandler[0][0x08] = 1;                        // pre-send hook seen (0041cc82)
    s_wsyncHandler[1][0x0c] = 1;                        // post-send hook (0041cc90)

    void *expectQueue = oldQ;                           // +0x88 after the call
    if (arm <= 2) {
        self->pTransport = NULL;                        // ladder OFF
    } else {
        self->pTransport = (decltype(self->pTransport))trans;
        if (arm != 4) disp->pArray = parr;              // 0041cc15 loads it
        if (arm == 5) disp->pArray = NULL;              // -> 0041cc1b/cc2d XOR edges
        *(CNetPacketDispatcher **)(trans + 0x8c) = (arm == 4) ? NULL : disp;
        if (arm == 3) {
            disp->bNeedsRebuild = 0;                    // JZ 0041ccac, empty search
            disp->pSortedTable = NULL;
            disp->nSortedCount = 0;
        } else if (arm == 5) {
            disp->bNeedsRebuild = 1;                    // pArray NULL: 0041cc1b/cc2d
            parr->pData = NULL;
            parr->nCount = 0;
        } else {
            disp->bNeedsRebuild = 1;
            int32_t n = (arm == 6) ? 2 : 1;
            parr->pData = entry;
            parr->nCount = n;
            parr->nElemSize = sizeof(SNetHandlerEntry);
            parr->nCapacity = 4;                        // n != cap: no grow logic here
            if (arm == 6) {
                entry[0] = { 0xB5, (void *)&StWsync_HandlerFactory1, NULL };
                entry[1] = { 0xB6, (void *)&StWsync_HandlerFactory2, NULL };
                expectQueue = &s_wsyncHandler[1];       // found by search (0041ccc1)
            } else {
                entry[0] = { 0x11, (void *)&StWsync_HandlerFactory1, NULL };
            }
        }
    }
    int32_t r = st.call<Fn>(self);
    st.ret(r == 1);                                    // SETNZ 0041cd1b
    st.ret(*(uint32_t *)(o + 0x60) == 1);              // 0041cbae
    st.ret(*(uint32_t *)(o + 0x64) == 0 && *(uint32_t *)(o + 0x68) == 0
        && *(uint32_t *)(o + 0x6c) == 0 && *(uint32_t *)(o + 0x70) == 0
        && *(uint32_t *)(o + 0x74) == 0 && *(uint32_t *)(o + 0x78) == 0);
    st.ret(*(uint32_t *)(o + 0x84) != 0);              // new manager 0041cd15
    st.ret(g_NetSendSuppressed_573c2c == 1);           // 0041cbc5
    st.ret((void *)(uintptr_t)(*(uint32_t *)(o + 0x88)) == expectQueue);
    if (oldQ) ST_MQ_FREE(oldQ);                        // the body only CLEARS it
    ST_MQ_FREE(self);                                  // +0x84's fresh 0x34 stays (bff0 precedent)
}

// RE_SELFTEST_SKIP(0x0041c4f0): CNetWorldSyncManager_WaitForHostStart -
// thiscall ECX=this (EDI), E+0x4 pInOutParamA, E+0x8 pInOutIndividualMode,
// RET 8 at 0041c780/c7bc; pack asm 0041c4f0..c7bc THIS session. Host arm
// stores +0x10/+0x14 (SETZ)/+0xc=1 + two AppendStatusDialogText calls
// (0041c549/c557); the start-wait loop (0041c57a) breaks when
// nConnectionStatus && bHostConfigured && nLocalSlot>=0 (FindSlotByDPID
// 0x00406310 + NetPeerMask_MaskOutPlayerSlot 0x00404510 at 0041c5a5/b3),
// else 0x0040ffe0 + the PeekMessage/WM_QUIT pump + IsWindow
// [0x00600714] + a 500 ms dot-tick on the CALL [0x006007b0] pair
// (uNextDotTick += 500 at 0041c63b, A981j slot identity); success tail
// needs IsWindow(hStatusDlg) TRUE (0041c64f JZ), re-stores the out params
// (SETZ flip 0041c680-8a), retries FindSlot + the INLINE
// g_PeerSlotClearMask AND (0041c6b1-bc), runs a 750 ms 0x0040ffe0+message
// drain when slot==0 (0041c6e9-0041c74f) and destroys the dialog via
// IsWindow+DestroyWindow [0x006006cc] (0041c751-74); failure tail calls
// NetSend_BroadcastPing_0B 0x0040eb70(pTransport, EDX=2 preset 0041c657
// survives to 0041c78f only via the ==2/==0 falls) + the same destroy
// block, RET 0. Rebuilt body (d3dapp.cpp:4389..4524) matches EVERY
// element. Not gated: the success half needs a live status dialog
// (IsWindow(TRUE)/DestroyWindow/AppendStatusDialogText edit control) and
// both loop exits are wall-clock timers (timeGetTime 500/750 ms) on top
// of the message pump - pinning would cover only the break-to-failure
// path (~6 of 20 blocks). HWND/pump/wall-clock: rule-skip.

// RE_SELFTEST_SKIP(0x0041cd30): CNetWorldSyncManager_DisconnectSession -
// thiscall ECX=this (ESI), E+0x4 bFlushOutgoing, RET 4 at 0041cdf6 with
// MOV EAX,1; pack asm 0041cd30..cdf6 THIS session. bFlush && transport:
// g_NetSendSuppressed_573c2c=1 (0041cd43), CNetTransport_ClearAllUnreliable
// Queues 0x004143c0, then an 8000 ms loop (0041cd54-8c: CALL [0x006007b0]
// twice + ADD 0x1f40, CNetTransport_CountPendingReliablePackets 0x00415230
// (arg 0, JLE exit 0041cd7b), 0x0040ffe0, Sleep [0x00600570] 100 ms).
// Then the packet logger +0x8c: VFS_RemoveListener 0x004de310 (thiscall
// ECX=[ESI+0x8c], EBX=0 preset 0041cd94) + Mem_Free + store 0
// (0041cd9a-ae); the transport: vtable[+4] Close (0041cdba), RELOAD
// [ESI] (0041cdbf) then vtable[0] scalar deleting dtor with PUSH 1
// (0041cdc5-c9), store 0; +0x88 pCommandQueue36 zeroed at 0041cdd0 BEFORE
// the map teardown; map +0x04: CNetMessageQueueMap_Dtor 0x004199f0 +
// Mem_Free + store 0. Rebuilt body (d3dapp.cpp:4889..4940) matches incl.
// the reload-before-slot-0 sequence and the +0x88 store order (the old
// I99 note at line 779 said NOT TESTABLE for the same reasons; audit this
// session adds: no mismatch). Not gated: the flush arm is an 8 s
// Sleep/wall-clock loop and both teardown arms need real vtable/heap
// objects (Close+scalar dtor through the transport vtable, a registered
// VFS listener); with bFlush=0 and every pointer NULL only the return-1
// shell remains - no payload. Sleep/timeGetTime/vtable teardown: rule-skip.

// ---- session 374 (136e chunk 7, 0x0041cf00..0x0041d080) ----

// 0x0041cf00 CNetWorldSyncManager_EnablePacketLogger (thiscall ECX=this (ESI),
// bare RET at 0041cf41; pack asm 0041cf00..cf41 THIS session). +0x8c != 0 ->
// RET (0041cf0b). Else operator new 0xc (0041cf0f CALL 0x00523420); success
// writes vtable 0x0053b708 (0041cf1b), +0x04 = this (0041cf21), +0x08 = 0
// (0041cf24); the fail tail 0041cf2d XORs EAX; store-then-test +0x8c
// (0041cf2f-37) and VFS_AddListener 0x004de2f0 with ECX = the new logger
// (0041cf3b) - a plain first-empty-slot store into g_VFSReadListeners_5e94d8
// (no virtuality; vfs.cpp:97 read THIS session). Rebuilt body
// (d3dapp.cpp:5035..5050) matches every element. 4 cases: sentinel +0x8c x2
// (no heap) / NULL -> alloc x2. The fresh logger pointer differs per run
// (Q52) and st.buf contents are compared WITHOUT st.ignore, so the listener
// array and the SmartHeap block are st.ignore()d and the body frees the
// logger (0x00523220, cba0 pairing) and restores +0x8c = NULL; every claim
// is an st.ret boolean.
RE_SELFTEST(0x0041cf00, "CNetWorldSyncManager_EnablePacketLogger", 4)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control block (Q52)
    st.ignore(0x005e94d8, 0x10);                  // listener slot 0 gets the heap logger
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    // buffer slots are compared WITHOUT st.ignore (selftest.cpp:732), and the
    // alloc arms leave the fresh heap pointer at +0x8c - so the body frees
    // the logger and restores a fixed NULL before the side ends; every
    // claim is an st.ret boolean read through the pointer.
    st.fill(self, sizeof(CNetSessionFacade));
    int32_t arm = (int32_t)(st.index % 4);
    if (arm >= 2) {
        self->pPacketLogger = NULL;
    } else {
        self->pPacketLogger = (CNetPacketLogger *)0x12345678;   // never dereferenced (0041cf0b)
    }
    st.call<Fn>(self);
    if (arm >= 2) {
        void *logger = (void *)self->pPacketLogger;
        st.ret(logger != NULL);                                   // 0041cf31
        st.ret(*(uint32_t *)logger == 0x0053b708u);               // 0041cf1b
        st.ret(*(void **)((uint8_t *)logger + 4) == (void *)self);// 0041cf21
        st.ret(*(uint32_t *)((uint8_t *)logger + 8) == 0);        // 0041cf24
        st.ret(g_VFSReadListeners_5e94d8[0] == logger);           // VFS_AddListener (0041cf3b)
        ST_MQ_FREE(logger);                                      // delete pairing of new 0xc
        self->pPacketLogger = NULL;                              // fixed buffer end-state
    } else {
        st.ret((void *)self->pPacketLogger == (void *)0x12345678);// early-out JNZ 0041cf0b
        st.ret(g_VFSReadListeners_5e94d8[0] == NULL);             // listener untouched
    }
}

// 0x0041cf50 CNetWorldSyncManager_DisablePacketLogger (thiscall ECX=this (ESI),
// bare RET at 0041cf7c; pack asm 0041cf50..cf7c THIS session). +0x8c NULL ->
// RET (0041cf5b). Else VFS_RemoveListener 0x004de310 with ECX = [ESI+0x8c]
// (0041cf5d - clears the FIRST slot equal to the logger, vfs.cpp:105 read
// THIS session), RE-READ +0x8c into EAX (0041cf62), Mem_Free 0x00523220
// (0041cf69) and store 0 (0041cf71). Rebuilt body (d3dapp.cpp:5056..5062)
// matches incl. the re-read AFTER the RemoveListener call. 4 cases: NULL x2,
// heap logger registered (slot 1 cleared) x1, heap logger NOT registered
// (Remove no-op; slot 0 sentinel must survive) x1. The logger is
// ST_MQ_MALLOC(0xc)-made and freed by the body through 0x00523220 (the cba0
// pairing); the post-state holds no heap pointer, so only the SmartHeap
// control block is st.ignore()d.
RE_SELFTEST(0x0041cf50, "CNetWorldSyncManager_DisablePacketLogger", 4)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control block (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    int32_t arm = (int32_t)(st.index % 4);
    if (arm == 1 || arm == 2) {
        void *logger = ST_MQ_MALLOC(0xc);
        st.ret(logger != NULL);
        if (logger) {
            memset(logger, 0, 0xc);
            self->pPacketLogger = (CNetPacketLogger *)logger;
            if (arm == 1) g_VFSReadListeners_5e94d8[1] = logger; // Remove clears slot 1
        }
        g_VFSReadListeners_5e94d8[0] = (void *)0xA5A5A5A5;        // other slots stay
    } else {
        self->pPacketLogger = NULL;
    }
    st.call<Fn>(self);
    st.ret(self->pPacketLogger == NULL);                          // 0041cf71
    st.ret(g_VFSReadListeners_5e94d8[1] == NULL);                 // cleared (arm 1) or was 0
    st.ret(g_VFSReadListeners_5e94d8[0] ==
           ((arm == 1 || arm == 2) ? (void *)0xA5A5A5A5 : NULL)); // first-slot-equal only
}

// 0x0041cf80 CNetWorldSyncManager_TickWorldSync (thiscall ECX=this (EBX), RET
// 0 at 0041cfa9 (return 1) / 0041d022 (return 0); pack asm 0041cf80..d022
// THIS session). transport [EBX+0] NULL -> 0 (0041cf8b). Pump
// CNetTransport_UpdateAndDispatchQueues 0x0040ffe0 (0041cf91 - st_da373
// pinned-transport arm, proven chunk 6), then UpdatePreGameSync 0x0041d920
// (ECX=this): +0x60==0 -> 0 (net_sync side d3dapp.cpp:5666); paused +
// bServerDown(+0x7c)!=0 with pfnOnServerDown(+0x58)==NULL -> stores
// +0x7c=1/+0x80=0 (0041d9a5/a8) -> return 1 -> RET 1 (0041cfa1). Else malloc
// 8 iterator (0041cfaa CALL 0x005230f0), {iBucket=-1 (0041cfbc), pNode=0
// (0041cfc2)} - the CMP ESI,EDI at 0041cfba is a DEAD duplicate guard (falls
// through); walk RE-READS the map [EBX+0x4] each cycle (0041cfc7): advance
// pNode = [pNode+0x1c]; while pNode==0 && iBucket < [map+0x1c]-1: iBucket++,
// pNode = [map+0x20][iBucket] (0041cfdc-ef); pNode==0 -> Mem_Free + RET 0
// (0041d014); [node+0x08] != 0 -> re-loop (0041d000 JNZ); store
// [node+0x08]=0 - a DEAD-0 store (only reached when already 0, 0041d008) -
// and SpawnRemoteEffect 0x0041a830 ECX=node (0041d00d; own gate in the
// 0x00419aa0..0x0041a960 chunk; entry pHead +0x04 NULL -> early return 0,
// shared_structs.h:445). 0041d002/0041d006 are further redundant CMP EAX,EDI
// guards (faithful). Rebuilt body (d3dapp.cpp:5080..5113) matches. 6 cases;
// iterator malloc/free is the only heap (Q52 ignore).
RE_SELFTEST(0x0041cf80, "CNetWorldSyncManager_TickWorldSync", 6)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    st.ignore(0x0056f920, 0x400);                 // iterator malloc/free (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    CNetMessageQueueMap *map = (CNetMessageQueueMap *)st.buf(4, sizeof(CNetMessageQueueMap));
    memset(map, 0, sizeof(*map));
    CNetMessageQueueEntry *ents =
        (CNetMessageQueueEntry *)st.buf(5, 2 * sizeof(CNetMessageQueueEntry));
    memset(ents, 0, 2 * sizeof(CNetMessageQueueEntry));
    CNetMessageQueueEntry **bk = (CNetMessageQueueEntry **)st.buf(6, 2 * sizeof(void *));
    int32_t arm = (int32_t)(st.index % 6);
    int32_t r;
    self->pMessageQueueMap = map;                 // +0x1c/+0x20 stay 0 unless armed
    if (arm == 0) {                               // transport NULL -> 0
        self->pTransport = NULL;
        st.call<Fn>(self);
        st.ret(0);
        return;
    }
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    self->pTransport = (CNetTransport *)tr;
    if (arm == 1) {                               // UpdatePreGameSync returns 1
        self->bPreGameSyncPaused = 1;
        self->bServerDown = 1;
        self->bServerDownNotified = (int32_t)((st.index / 6) % 2); // 0041d993 both arms
        self->pfnOnServerDown = NULL;             // 0041d9ab JZ: no callback
    } else {
        self->bPreGameSyncPaused = 0;             // 0041d928 -> 0
    }
    switch (arm) {
    case 2: break;                                // empty map: free iter, RET 0
    case 3:                                       // one bucket, tick != 0 -> skip store/spawn
        map->uBucketCount = 1; map->ppBuckets = bk;
        bk[0] = &ents[0]; ents[0].uLastReceiveTick = 0x1234; break;
    case 4:                                       // tick == 0: dead-0 store + SpawnRemoteEffect
        map->uBucketCount = 1; map->ppBuckets = bk;
        bk[0] = &ents[0]; ents[0].uLastReceiveTick = 0; break;
    default:                                      // A(tick 0) -> B(tick != 0) chain
        map->uBucketCount = 1; map->ppBuckets = bk;
        bk[0] = &ents[0]; ents[0].pNextBucket = &ents[1];
        ents[1].uLastReceiveTick = 0x99; break;
    }
    st_da373PinTime();
    r = st.call<Fn>(self);
    st_da373RestoreTime();
    st.ret(r == (arm == 1 ? 1 : 0));
    st.ret(ents[0].pNextBucket == NULL && ents[1].pNextBucket == NULL); // walk left them alone
}

// 0x0041d030 CNetWorldSyncManager_PurgeStaleObjects (thiscall ECX=this, no
// stack args, RET at 0041d04f / tail JMP at 0041d04a; pack asm
// 0041d030..d04f THIS session). transport [ECX+0] NULL (0041d033) or
// +0x60 != 0 (0041d03a) -> plain RET; else CNetMessageQueueMap_
// PurgeStaleQueues([ECX+4], 0x20) (0041d041), <= 0 -> RET (0041d048 JLE),
// else tail JMP EffectManager_PurgeOrphanedRemoteEffects 0x0041a960
// (0041d04a). PurgeStaleQueues (d3dapp.cpp:2458, own gate in the
// 0x00419aa0..0x0041a960 chunk): cutoff = int([map+0x00 pOwner]+0x24 tick
// - 0x20, min 1); malloc(8) iter; walk as in 0x0041cf80 (map +0x1c/+0x20,
// entry +0x1c chain); stale (tick <= cutoff) -> free the node BST chain
// (+0x04 pHead NULL here), unlink (pPrev==0 -> *ppSlot = next),
// Net_MsgEntryScalarDtor(entry, 0) = NO free (d3dapp.cpp:2591 read THIS
// session), entry->uKey = map+0x04, map+0x04 = entry, nPurged++. The tail
// callee scans g_pObjListA_5acc40 / g_pObjListB_5acc08 - zeroed .data ->
// two loads and RET. Rebuilt body (d3dapp.cpp:5121..5127) matches.
// 4 cases; the transport is a non-dereferenced marker.
RE_SELFTEST(0x0041d030, "CNetWorldSyncManager_PurgeStaleObjects", 4)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    st.ignore(0x0056f920, 0x400);                 // PurgeStaleQueues malloc/free (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    CNetMessageQueueMap *map = (CNetMessageQueueMap *)st.buf(1, sizeof(CNetMessageQueueMap));
    memset(map, 0, sizeof(*map));
    uint8_t *owner = (uint8_t *)st.buf(2, 0x40);  // pOwner: only +0x24 is read
    st.fill(owner, 0x40);
    *(uint32_t *)(owner + 0x24) = 0x64;           // cutoff = 0x44
    CNetMessageQueueEntry *ent = (CNetMessageQueueEntry *)st.buf(3, sizeof(CNetMessageQueueEntry));
    memset(ent, 0, sizeof(*ent));
    CNetMessageQueueEntry **bk = (CNetMessageQueueEntry **)st.buf(4, 4);
    int32_t arm = (int32_t)(st.index % 4);
    map->pOwner = owner;
    self->pMessageQueueMap = map;
    self->bPreGameSyncPaused = (arm == 1) ? 0xa5 : 0;
    self->pTransport = (arm == 0) ? NULL : (CNetTransport *)map;   // marker, only TESTed
    if (arm >= 2) {
        map->uBucketCount = 1; map->uBucketMask = 0; map->ppBuckets = bk;
        bk[0] = (arm == 3) ? ent : NULL;
    }
    if (arm == 3) {                               // stale entry -> purged
        ent->uKey = 7; ent->pHead = NULL; ent->uLastReceiveTick = 1;   // 1 <= 0x44
    }
    st.call<Fn>(self);
    st.ret(map->pFreeEntryHead == (arm == 3 ? ent : NULL));      // free-list push
    st.ret(bk[0] == NULL);                                       // unlinked (arm 3) / was 0
    st.ret(ent->uKey == 0u);                                     // arm 3: 7 -> old free head (0)
    st.ret(*(uint32_t *)(owner + 0x24) == 0x64u);                // owner tick untouched
}

// 0x0041d050 CNetWorldSyncManager_SetWorldSyncActive (thiscall ECX=this,
// E+0x4 arg, RET 4 at 0041d068/0041d07c, returns 1 both arms; pack asm
// 0041d050..d07c THIS session). arg != 0 -> CNetWorldSyncManager_
// FlushInitialSpawns 0x00401420 with ECX = [this+0x84] (0041d058); arg == 0
// -> MOV dword [[this+0x84]],0 UNGUARDED (0041d06b-71) - a NULL +0x84 faults
// in the original by design; not exercised (faulted-both-sides is BAD) and
// the rebuilt body keeps the unguarded store (d3dapp.cpp:5139..5148).
// FlushInitialSpawns (net_sync.cpp:417): +0x00 flag set-and-test early-out;
// pSpawnArray [mgr+0x04] NULL -> count 0 skips the InitFromSpawn loop and the
// clear; malloc(8) hash iter, bucket count [mgr+0x14]==0 -> no proxy (its own
// -1 guard), free -> RET 0.
// M145-2 (review row t3_s0266): REAL. The old body passed `arm >= 2 ? -3 : 7`, which is
// never 0, so the JZ leg at 0041d056 -> the unguarded store 0041d06b-71 never ran; the
// two "store-0, observable" arms took the FLUSH path instead, which made their st.ret
// comparison vacuous (both sides left the seed alone, so false == false passed). Now the
// ladder is by argument: arms 0-3 non-zero (0 / 1 / 0xA5A5A5A5 flag seeds, arg 7 AND a
// negative arg to prove 0041d056 tests != 0 and not > 0), arms 4-6 arg == 0 with the
// flag seeded 0xA5A5A5A5 / 1 / random (must end 0; the 1 seed also proves the flush did
// NOT run, which would leave 1), and arm 7 keeps the faithful AV (pWorldSyncMgr NULL ->
// both sides fault on the write at address 0, a paired minority of 1 in 8).
RE_SELFTEST(0x0041d050, "CNetWorldSyncManager_SetWorldSyncActive", 8)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t);
    st.ignore(0x0056f920, 0x400);          // FlushInitialSpawns iterator (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *mgr = (uint8_t *)st.buf(1, 0x34);      // the +0x34 manager ResetWorldState builds
    memset(mgr, 0, 0x34);                 // +0x04 pSpawnArray 0, +0x14 buckets 0
    int32_t arm = (int32_t)(st.index % 8);
    uint32_t seed = 0;                    // the flag value put at mgr+0x00 (0 = not seeded)
    int32_t arg;
    self->pWorldSyncMgr = mgr;
    switch (arm) {
    case 0: arg = 7;   seed = 0;          break;    // full flush path (flag 0 -> 1)
    case 1: arg = 7;   seed = 1;          break;    // set-and-test early-out
    case 2: arg = -3;  seed = 0;          break;    // flush also for a NEGATIVE arg
    case 3: arg = -3;  seed = 0xA5A5A5A5u; break;   // flush early-out, flag untouched
    case 4: arg = 0;   seed = 0xA5A5A5A5u; break;   // 0041d06b store
    case 5: arg = 0;   seed = 1;          break;    // stays 1 if the flush ran instead
    case 6: arg = 0;   seed = st.rand();  break;    // random seed, must end 0
    default: arg = 0;  self->pWorldSyncMgr = NULL;  break;  // the faithful AV (0041d06b)
    }
    *(uint32_t *)(mgr + 0x00) = seed;
    st.ret(st.call<Fn>(self, arg) == 1);            // EAX 1 at 0041d063 / 0041d077
    st.ret(*(uint32_t *)(mgr + 0x00));              // st.buf(1) is compared as a whole too
}

// session 374: CNetPacketDispatcher_InstantiateHandlerAt 0x00411000 CALLs
// entry.pfnFactory (plain cdecl, no args, EAX stored as pHandlerObj -
// net_transport.cpp:2121 read THIS session). A DLL-static stub keeps the
// whole rebuild arm heap-free and the handler object side-stable; its
// +0x08/+0x0c are the pre/post-send hook flags the 0041d166 scan reads.
static uint8_t st_da374HandlerObj[0x20];
static void *st_da374HandlerFactory(void) { return st_da374HandlerObj; }

// 0x0041d080 CNetWorldSyncManager_SendFileBlocking (thiscall ECX=this (EBP),
// E+0x4 pPeerMask, E+0x8 pszFile, E+0xc flag, RET 0xc at d09f/d0b6/d1e3/
// d21b/d252; pack asm 0041d080..d25d THIS session). transport [EBP+0] NULL
// -> 0 (0041d094); *[E+0x4 pPeerMask]==0 -> 1 (0041d0a8); opcode-table init
// gate (0041d0b9, pinned via g_bNetOpcodeTableInit_573d38=1 + wire map in
// st.buf); EBX = zero-extended g_abyWireOpcodeTable_573d3c[0x32] (0041d0d7
// MOV BL); ESI = transport+0x8c pPacketDispatcher (mpsetup.h:296). If
// +0x0c bNeedsRebuild: unpack the factory CDynArray into +0x04/+0x08
// (0041d0eb-107: pData/nCount), zero +0x10/+0x14, Destroy loop i<count
// (0x00411060: pHandlerObj==NULL -> immediate RET), CALL 0x00528530 =
// qsort(table, count, 0xc, cmp 0x00407850) - the SNetHandlerEntry
// uWireOpcode sort key (mpsetup.h:289), Instantiate loop (0x00411000:
// CALL [pfnFactory], duplicates share one object), scan loop reads
// [pHandlerObj+0x08/+0x0c] UNGUARDED and breaks only when BOTH hook flags
// set, then +0x0c cleared (0041d196). Binary search (0041d19d-1cb, d255)
// over the cached +0x04/+0x08 view on unsigned CMP ECX,EBX; it is also the
// direct arm when bNeedsRebuild==0 (0041d0e2 JZ, fields used as set). HIT ->
// ECX = entry.pHandlerObj (0041d1cb); NULL -> RET 0 (0041d1d6-e3). Rebuilt
// body (d3dapp.cpp:5177..5262, read THIS session) matches every block
// including the d255 &array[3*mid] rejoin. NOT gated (rule-skip half): the
// HIT-with-handler arm at 0041d1e6 - CNetFileTransferManager_SendFile
// 0x00409820 needs a real file-transfer object, and its nonzero return
// enters the pump-0x0040ffe0 + Sleep(50) loop (0041d22d) that only ends
// when the 0x0041d260 status stub writes the status slot: wall-clock
// blocking. 6 cases below, none touches the heap (qsort of 2 POD entries).
RE_SELFTEST(0x0041d080, "CNetWorldSyncManager_SendFileBlocking", 6)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *,
                                                    uint32_t *, const char *, int32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x100);    // only +0x8c read in the gated arms
    memset(tr, 0, 0x100);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    memset(disp, 0, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    memset(wire, 0, 0x100);
    uint32_t *mask = (uint32_t *)st.buf(4, 0x10);
    uint32_t *tbl = (uint32_t *)st.buf(5, 24);    // two SNetHandlerEntry (0xc) slots
    uint32_t *pa = (uint32_t *)st.buf(6, 8);      // CDynArray view: pData +0, nCount +4
    int32_t arm = (int32_t)(st.index % 6);
    g_bNetOpcodeTableInit_573d38 = 1;             // 0041d0b9: skip 0x00407520
    g_abyWireOpcodeTable_573d3c = wire;
    memset(mask, 0, 0x10);
    memset(tbl, 0, 24);
    self->pTransport = (arm == 0) ? NULL : (CNetTransport *)tr;
    mask[0] = (arm == 1) ? 0u : 0xA5u;            // 0041d0a6
    if (arm >= 3) *(uint32_t *)(tr + 0x8c) = (uint32_t)(uintptr_t)disp;  // arm 2 stays NULL
    if (arm == 4) {                               // rebuild arm, search MISS
        *(uint32_t *)(disp + 0x0c) = 1;
        pa[0] = (uint32_t)(uintptr_t)tbl; pa[1] = 2;
        *(uint32_t *)(disp + 0x00) = (uint32_t)(uintptr_t)pa;
        tbl[0] = 0x20; tbl[1] = (uint32_t)(uintptr_t)&st_da374HandlerFactory; tbl[2] = 0;
        tbl[3] = 0x10; tbl[4] = (uint32_t)(uintptr_t)&st_da374HandlerFactory; tbl[5] = 0;
        wire[0x32] = 0x99;                        // no entry matches -> search exits 0041d1c9
    } else if (arm == 5) {                        // search-only view, HIT, pHandlerObj NULL
        *(uint32_t *)(disp + 0x04) = (uint32_t)(uintptr_t)tbl;
        *(uint32_t *)(disp + 0x08) = 2;           // fields used as set (0041d0e2 JZ)
        tbl[0] = 0x10; tbl[3] = 0x20;
        wire[0x32] = 0x20;                        // mid1 hit (0041d255) -> [entry+8]==0
    }
    int32_t r = st.call<Fn>(self, mask, "F", 3);
    st.ret(r == (arm == 1 ? 1 : 0));
    if (arm == 4) {
        st.ret(*(uint32_t *)(disp + 0x04) == (uint32_t)(uintptr_t)tbl);  // unpacked 0041d0f9
        st.ret(*(uint32_t *)(disp + 0x0c) == 0);                        // cleared 0041d196
        st.ret(tbl[0] == 0x10u && tbl[3] == 0x20u);                     // qsort re-sorted
        st.ret(tbl[2] == (uint32_t)(uintptr_t)st_da374HandlerObj
            && tbl[5] == (uint32_t)(uintptr_t)st_da374HandlerObj);      // factory + share
    }
    if (arm == 5) {
        st.ret(tbl[0] == 0x10u && tbl[3] == 0x20u);                     // table untouched
        st.ret(*(uint32_t *)(disp + 0x0c) == 0);                        // never set
    }
}

// ---- session 375 (136f batch-2 chunk 1, 0x0041d280..0x0041dfb0) ----
// Shared pins for this chunk (all proven by earlier gates):
//  - st_da373PinTransport(tr,disp,wire): 0x454 transport, wire table, init flag,
//    CS init idiom at tr+0x34, 0x005422c4 mask pin (DirectDPIDPing 0x0040ebc0).
//    g_5745b8 is then FORCED to 0: every NetSend_* sender of this chunk takes its
//    mask from g_5745b8 (net_sync.cpp/net_transport.cpp reads THIS session:
//    0x0040eb70 "peerMask [0x005745b8]", 0x0040f260 gate note "peerMask
//    [0x005745b8] -> mask-0 head of 0x00414650 returns 1") and the mask AND-
//    updates at 0041d958/0041db90 keep 0 AND anything = 0, so the send path stays
//    mask-0 while g_5745b4/g_5745bc = 0xFFFFFFFF make the AND observable.
//  - chat: g_MissionScriptVM_5bdeac = NULL + g_NetSession_574644 = NULL makes
//    CNetChatManager_FormatAndDisplayChat 0x00403f70 take its early returns
//    (net_sync.cpp:2961 body read THIS session: slot<0 -> VM print skipped ->
//    session NULL -> RET 1; ECX/modal never dereferenced).
//  - st_da373PinTime()/RestoreTime() around any arm reaching 0041dab0/0041dd6f.

static int32_t st_da375JoinRet, st_da375JoinCalls;
static int32_t st_da375LeaveCalls, st_da375DownCalls;
// mpsetup.h:460 NetOnJoinCallbackFn = fastcall(ctx ECX, slot EDX, name stack),
// matching 0041d2a8 PUSH EBX / MOV EDX,EDI / CALL EAX (callee pops the name).
static int32_t __attribute__((fastcall)) st_da375JoinStub(void *ctx, int32_t slot,
                                                          const char *name)
{
    (void)ctx; (void)slot; (void)name;
    st_da375JoinCalls++;
    return st_da375JoinRet;
}
// 0041d426 MOV ECX,[EBP+0x5c] / PUSH ESI / CALL EAX, no ADD ESP -> thiscall RET 4.
static void __attribute__((thiscall)) st_da375LeaveStub(void *ctx, const char *name)
{
    (void)ctx; (void)name;
    st_da375LeaveCalls++;
}
// 0041d4ca MOV ECX,[EBP+0x5c] / CALL EAX, bare fallthrough -> thiscall RET 0.
static void __attribute__((thiscall)) st_da375DownStub(void *ctx)
{
    (void)ctx;
    st_da375DownCalls++;
}

// 0x0041d280 CNetWorldSyncManager_OnPlayerJoined (thiscall ECX=this (ESI),
// {nSlot, uDPID, szName, bIsSpectator}, RET 0x10 at 0041d32e/d36b/d397; pack asm
// 0041d280..d397 THIS session). bIsSpectator != 0 -> RET (0041d28c). reject bit =
// (pfnOnJoin(+0x50) ? (callback == 0) : 0) via NEG/SBB/INC (0041d2a1-d2b1); the
// join call is fastcall(context +0x5c, EDX=nSlot, stack name) (0041d2a5-ab).
// reject when bit || bRejectNewPlayers(+0x24) || nConnected(+0x20)==nMax(+0x1c)
// (0041d2b2-d2cd, JZ equal). Reject tail 0041d36e: CDynArray_InsertAt(+0x34,
// uDPID value, -1) (0x00409c40 clamps -1 to nCount, st_net_sync.cpp:3498; with
// capacity > count NO heap, st_mpsetup.cpp:127), then if transport+0x138 bIsHost
// NetSend_DirectDPIDPing_0B(transport, uDPID, 3) (0x0040ebc0 - 0x00415010 finds
// uDPID in the st.buf player table, 0x005422c4 pinned by st_da373PinTransport).
// Accept: nConnected++ kept in EAX (0041d2d3-d6); host half 0041d2d9-f4: gate
// (bManualStart(+0x28) || newCount==nMax), Append(+0x30 NULL -> no-op) only when
// newCount==nMax (0041d2f2 JNZ skips it), then NetSend_BroadcastPing_0B(tr,1)
// (0041d304) + +0x2c=1 (0041d310). nSlot==0 -> Append(0x5425bc,name) + RET
// (0041d31b-2e); else Append(0x542594,name,slot) then host && !bManualStart ->
// NetSend_BroadcastOpcode_0A(tr, uDPID stale-EDX, g_NetSession_574644+0xc)
// (0041d354-62; mask g_5745b8=0 -> payload 0xc never read, 0x0040f260 gate note).
// Rebuilt body (d3dapp.cpp:5273..5329) matches EVERY element incl. the
// bManual==0/==1 Append double-gate. 8 cases; heap only via the ignored DPIDs
// array with pre-sized capacity (no realloc). hStatusDlg fixed 0: every
// AppendStatusDialogText lands on the 0041d864-6f early return.
RE_SELFTEST(0x0041d280, "CNetWorldSyncManager_OnPlayerJoined", 8)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t,
                                                 uint32_t, const char *, int32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    uint8_t *slots = (uint8_t *)st.buf(4, 4 * 0x20);
    CDynArray *ign = (CDynArray *)st.buf(5, sizeof(CDynArray));
    uint32_t *ignData = (uint32_t *)st.buf(6, 8 * 4);
    // EDX at 0041d377 is the DPID VALUE, but CDynArray_InsertAt COPIES FROM it
    // (memcpy(dst, pElem, nElemSize) at 00409cf0) and 0x00415010 DEREFERENCES it
    // too - in the original a DPID IS a pointer. Pass a readable dword (stored
    // value 0x11223344) so the reject arms run instead of alike-faulting at
    // 00409cfc (session-375 -Blocks finding).
    uint32_t *dpidBox = (uint32_t *)st.buf(7, 8);
    *dpidBox = 0x11223344u;
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    g_5745b8 = 0;                                   // mask-0 send pin (see header)
    g_NetSession_574644 = NULL;                     // 0A payload ptr 0xc, never read
    memset(slots, 0, 4 * 0x20);
    *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)slots;  // pSlots
    *(int32_t *)(tr + 0x10) = 1;                            // nPlayers (0x00415010 walk)
    *(int32_t *)(tr + 0x14) = 4;                            // nMaxPlayers
    // 0x00415010 FOUND-slot path calls CNetSequenceCounter_NextSeq (0x00409bf0)
    // which derefs [transport+0x4c] (pNetIdCounters, mpsetup.h:258) - point it at
    // the unused entry-3 area of the slots buffer (counter[0] = entry3.dpid:
    // read + ++ deterministically, never scanned with nPlayers = 1).
    *(uint32_t *)(tr + 0x4c) = (uint32_t)(uintptr_t)(slots + 3 * 0x20);
    memset(ign, 0, sizeof(CDynArray));
    ign->pData = ignData;
    ign->nElemSize = 4;
    ign->nCapacity = 8;                             // count<cap -> InsertAt heap-free
    self->pTransport = (CNetTransport *)tr;
    self->hStatusDlg = NULL;
    self->pIgnoredDPIDs = ign;
    st_da375JoinCalls = st_da375LeaveCalls = st_da375DownCalls = 0;
    int32_t arm = (int32_t)(st.index % 8);
    self->nMaxPlayers = 4;
    self->nConnectedPlayers = 2;
    self->bRejectNewPlayers = 0;
    self->bManualStart = 0;
    self->nConnectionStatus = 0;
    self->pfnOnJoin = NULL;
    st_da375JoinRet = 1;
    int32_t nSlot = 2;
    uint32_t uDPID = (uint32_t)(uintptr_t)dpidBox;  // a DPID IS a pointer (see above)
    int32_t spectator = 0;
    switch (arm) {
    case 0: spectator = 1; break;                            // 0041d28c RET
    case 1: self->bRejectNewPlayers = 1; break;              // 0041d2ba JNZ reject
    case 2: self->pfnOnJoin = &st_da375JoinStub;             // callback returns 0
            st_da375JoinRet = 0;
            *(uint32_t *)(tr + 0x138) = 1;                   // host -> DirectDPIDPing
            *(uint32_t *)(slots + 0x00) = *dpidBox; break;   // 0x00415010: slot 0
    case 3: self->nConnectedPlayers = 4; break;              // full -> 0041d2cd JZ
    case 4: nSlot = 0; break;                                // accept, RET at d32e
    case 5: self->bManualStart = 1;                          // d2f2 JNZ, !=max -> d304
            *(uint32_t *)(tr + 0x138) = 1; break;            //   BroadcastPing(1)
    case 6: self->nConnectedPlayers = 3; self->bManualStart = 1;
            *(uint32_t *)(tr + 0x138) = 1; break;            // ==max: append + d304,
                                                            // then d34d bManual RET
    default: self->nConnectedPlayers = 3;                    // manual 0, ==max:
            *(uint32_t *)(tr + 0x138) = 1; break;            // d304 + d354 0A arm
    }
    st.call<Fn>(self, nSlot, uDPID, "Tester", spectator);
    st.ret(st_da375JoinCalls == (arm == 2 ? 1 : 0));  // only arm 2 arms pfnOnJoin
    st.ret(ign->nCount == ((arm == 1 || arm == 2 || arm == 3) ? 1u : 0u)); // 0041d379
    if (arm == 1 || arm == 2 || arm == 3)
        st.ret(ignData[0] == 0x11223344u);   // *pElem copied in (00409cf0 memcpy)
    st.ret(self->nConnectedPlayers ==
           ((arm <= 2) ? 2 : (arm == 3 ? 4 : 3)));           // 0041d2d6 INC on accept
    st.ret(self->nConnectionStatus ==
           ((arm == 5 || arm == 6 || arm == 7) ? 1 : 0));   // 0041d310 store-1
}

// 0x0041d3a0 CNetWorldSyncManager_OnPlayerLeft (thiscall ECX=this (EBP),
// {nSlot, pDPID, szName, bIsSpectator}, RET 0x10 at 0041d642; pack asm
// 0x0041d3a0..0x0041d647 THIS session). spectator guard first (0041d3a0-ac,
// BEFORE SUB ESP,0xa4 lands below - faithful). BL = (nSlot==0) (0041d3bf-c6).
// Ignored-search 1 (0041d3bf-3f9): [+0x34] nCount/pData NULL-guarded, FIXED
// stride 4 (ADD ECX,0x4, NOT nElemSize - faithful), ESI = *pDPID; EDI =
// SETGE(idx) = bWasIgnored (0041d40a-0d), saved at E-0xa4 (0041d411).
// Leave callback (+0x54, thiscall ctx +0x5c, name) iff pfn && !ignored &&
// nSlot!=0 (0041d40f-42a). nConnected (+0x20) DEC UNCONDITIONALLY (0041d42c-32).
// !ignored (0041d435 JNZ -> d4cf): IsWindow(hStatusDlg +0x30) via [0x00600714]
// (hStatusDlg 0 -> FALSE both sides, the TRUE half stays for the runtime lane)
// else wsprintfA [0x00600728] into the frame buf (E-0xa0, SUB 0xa4 frame) +
// FormatAndDisplayChat(g_pModal573bbc, -1, 2, msg) (0041d47c-8e); nSlot==0 also
// chat(0x5425ec) + +0x7c=1/+0x80=0 stores + pfnOnServerDown(+0x58) (+0x80=1) -
// the STORED-EVEN-IF-PFN-NULL quirk (0041d4ab-cd). Then 0041d4cf-568:
// 0<=slot<4 -> NetObserverCamera_SetSlotActive(slot,0) fastcall (gated in
// st_net_chat.cpp); byte [0x005ba2dc]==8 (0041d4ee CMP BYTE) and g_GameStats_5bc4a8
// -> player number from the tr table ([tr+0x0c] entries stride 0x20, +0x18 num,
// active = dpid!=0, CS tr+0x34) or default [tr+0x18], number>=0 -> write
// [[[stats]+0x28] + 0xB4*num + 0x55] = 0xFF (0041d554-63 LEA *5/*9/*4).
// ignored (0041d568): search AGAIN fresh (0041d570-5a5), then erase: memmove
// tail via 0x00527ee0 (0041d5cc-d5), nCount-- (0041d5e6), zero the new tail
// slot iff bZeroInit (+0x14 TEST 0041d5e4, REP STOSD/STOSB 0041d600-07).
// Tail 0041d609-36: nSlot==0 -> the SAME server-down stores+call a SECOND time.
// Rebuilt body (d3dapp.cpp:5347..5462) matches EVERY element (incl. the fixed-4
// search stride and the 0x55 offset). 8 cases; chat pins: VM NULL + NetSession
// NULL -> 0x00403f70 early-return (net_sync.cpp:2961); no heap.
RE_SELFTEST(0x0041d3a0, "CNetWorldSyncManager_OnPlayerLeft", 8)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t,
                                                 uint32_t *, const char *, int32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    uint8_t *slots = (uint8_t *)st.buf(4, 4 * 0x20);
    CDynArray *ign = (CDynArray *)st.buf(5, sizeof(CDynArray));
    uint32_t *ignData = (uint32_t *)st.buf(6, 8 * 4);
    uint8_t *pStats = (uint8_t *)st.buf(7, 0x40 + 1 * 180);
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    g_5745b8 = 0;
    g_MissionScriptVM_5bdeac = NULL;                // chat early-return pin
    g_NetSession_574644 = NULL;
    self->pTransport = (CNetTransport *)tr;
    self->hStatusDlg = NULL;                        // IsWindow(0) FALSE -> chat arm
    self->pIgnoredDPIDs = ign;
    memset(ign, 0, sizeof(CDynArray));
    ign->pData = ignData;
    ign->nElemSize = 4;
    memset(slots, 0, 4 * 0x20);
    *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)slots;  // table+0x08 pSlots
    *(int32_t *)(tr + 0x14) = 2;                            // table+0x10 nMaxPlayers
    *(int32_t *)(tr + 0x18) = -1;                           // table+0x14 default num
    memset(pStats, 0xA5, 0x40 + 180);
    *(uint32_t *)(pStats + 0x28) = (uint32_t)(uintptr_t)(pStats + 0x40); // +0x28 recs
    g_GameStats_5bc4a8 = pStats;
    g_GameMode_5ba2dc = 0;
    st_da375LeaveCalls = st_da375DownCalls = 0;
    self->pfnOnLeave = (NetOnLeaveCallbackFn)&st_da375LeaveStub;
    self->pfnOnServerDown = (NetOnServerDownCallbackFn)&st_da375DownStub;
    self->nConnectedPlayers = 3;
    self->bServerDown = 0;
    self->bServerDownNotified = 0;
    int32_t arm = (int32_t)(st.index % 8);
    int32_t nSlot = 2;
    uint32_t dpidVal = 0x55AA55AAu;
    int32_t spectator = 0;
    ign->nCount = 0;
    ign->bZeroInit = 0;
    switch (arm) {
    case 0: spectator = 1; break;                            // 0041d3ac JNZ
    case 1: break;                                           // plain leave slot 2
    case 2: nSlot = 0; break;                                // host left: 2 down blocks
    case 4: nSlot = 1; g_GameMode_5ba2dc = 8;
        *(uint32_t *)(slots + 0x20) = 0x1234;                // entry 1 dpid != 0
        *(uint32_t *)(slots + 0x20 + 0x18) = 0; break;       // num 0 -> stats byte FF
    case 5: nSlot = 3; g_GameMode_5ba2dc = 8; break;         // >= nMax -> default -1
    case 6: nSlot = 5; break;                                // observer block skipped
    default:                                                 // ignored, no tail zero
        ign->nCount = 2;
        ignData[0] = dpidVal; ignData[1] = 0xCC; break;      // erase idx 0 (memmove)
    }
    if (arm == 3) {
        ign->nCount = 3;
        ignData[0] = 0xAA; ignData[1] = 0xBB; ignData[2] = dpidVal;
        ign->bZeroInit = 1;
    }
    st.call<Fn>(self, nSlot, &dpidVal, "LeaveR", spectator);
    st.ret(st_da375LeaveCalls ==
           ((arm == 1 || arm == 4 || arm == 5 || arm == 6) ? 1 : 0)); // d40f-24: pfn &&
                                                            // !ignored && nSlot!=0
    st.ret(st_da375DownCalls == (arm == 2 ? 2 : 0));         // d4ab-cd + d614-36 twice
    st.ret(self->nConnectedPlayers == (spectator ? 3 : 2));  // 0041d432 DEC
    st.ret(self->bServerDown == (arm == 2 ? 1 : 0));         // 0041d4b3/d61e
    st.ret(self->bServerDownNotified == (arm == 2 ? 1 : 0)); // 0041d4c4/d62d
    if (arm == 3) {
        st.ret(ign->nCount == 2u);                           // 0041d5e6 DEC
        st.ret(ignData[0] == 0xAA && ignData[1] == 0xBB);    // idx2 erase: no move
        st.ret(ignData[2] == 0);                             // bZeroInit tail clear
    }
    if (arm == 7) {
        st.ret(ign->nCount == 1u);
        st.ret(ignData[0] == 0xCC);
        st.ret(ignData[1] != 0);                             // bZeroInit 0: not zeroed
    }
    if (arm == 4)
        st.ret(pStats[0x40 + 0 * 180 + 0x55] == 0xFF);       // 0041d563 store 0xFF
    if (arm == 5)
        st.ret(pStats[0x40 + 0 * 180 + 0x55] == 0xA5);       // number<0 -> no write
}

// 0x0041d6c0 CNetWorldSyncManager_RegisterReplicatedEntity (thiscall ECX=this
// (EBP), E+0x4 pEntity, RET 4 at 0041d85c; pack asm 0x0041d6c0..d85c THIS
// session). proxy = CreateEntityProxy(+0x84 mgr, entity) (0041d6cc-700);
// 0 -> RET 0; entity+0x4700 == 0 -> RET proxy (0041d6e6-ee). +0x88 == 0 AND
// transport != 0 -> opcode-table lazy gate + wire[0x36] byte kept (0041d725
// MOV [E-0x1c]) + dispatcher [tr+0x8c]: bNeedsRebuild(+0x0c) -> factory-CDynArray
// unpack +0x00 -> +0x04/+0x08, +0x10/+0x14 zeroed, Destroy loop (0x00411060,
// pHandlerObj NULL -> RET), qsort 0x00528530 (table, count, 0xc, cmp 0x00407850),
// InstantiateAllHandlers 0x00413360 ONE call (differs from 0x0041d080's per-index
// 0x00411000 loop), hook-flag scan of [handler+0x08]/[+0x0c] UNGUARDED, +0x0c
// cleared (0041d737-7e8); BinarySearch 0x00410fb0 with the &0xff wire byte
// (0041d7ef-fc), HIT -> pHandlerObj else NULL -> store +0x88 (0041d810, NULL
// stored too). Then ALWAYS (when past the two early RETs) 0x0040df50
// SendAndEnqueue_36 with ECX = +0x88 RE-READ (0041d818 - a NULL +0x88 faults
// the original side alike; kept OUT of the arms, harness rule), args
// {transport E-0x4-pushed, payload E-0x14, 1}: payload = 5 dwords
// {0x3F800000 (0041d83b OVERWRITES the earlier 0 at E-0x14), FLD/FSTP
// [entity+0x4704] (0041d826/4a single FLD/FSTP real4 pair - x87expr-equivalent,
// no FXCH), 0, 0, 0}. The stack PUSH 1 (0041d830) / PUSH EAX (0041d836) shift
// the later stores - mirrored by fixed field order in the rebuilt struct.
// Return ESI = proxy (0041d854). Rebuilt body (d3dapp.cpp:5491..5554) matches.
// Fixture = the CreateEntityProxy gate (st_net_sync.cpp:2032): mgr st.buf 0x34
// with an st.buf proxy free list; the proxy CTOR's heap slab array (proxy+0x18)
// is freed and normalized (the Q52 lesson from the Enable gate). 5 cases.
static uint8_t st_da375QueueObj[0x40];      // >= sizeof(CNetCommandQueue) 0x28
static void *st_da375QueueFactory(void) { return st_da375QueueObj; }
RE_SELFTEST(0x0041d6c0, "CNetWorldSyncManager_RegisterReplicatedEntity", 5)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CNetSessionFacade *, void *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control block (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *mgr = (uint8_t *)st.buf(1, 0x34);
    uint8_t *proxies = (uint8_t *)st.buf(2, 2 * 0x134);
    uint8_t *buckets = (uint8_t *)st.buf(3, 8 * 4);
    uint8_t *entity = (uint8_t *)st.buf(4, 0x4710);
    uint8_t *tr = (uint8_t *)st.buf(5, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(6, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100);
    // st.buf SLOTS = 8 (selftest.cpp:20): all slots in use -> the +0x88 preset
    // CNetCommandQueue (arm 2) and its freeList node live INSIDE the 0x4710
    // entity buffer (far below its +0x4700/+0x4704 fields, no overlap).
    uint8_t *queue = entity + 0x100;              // sizeof(CNetCommandQueue) 0x28
    uint8_t *node = entity + 0x140;               // sizeof(NetCommandNode) 0x18
    st.fill(mgr, 0x34); st.fill(proxies, 2 * 0x134);
    st.fill(buckets, 32);
    memset(queue, 0, 0x58);
    memset(st_da375QueueObj, 0, sizeof st_da375QueueObj); // DLL static: re-zero/side
    int32_t arm = (int32_t)(st.index % 5);
    st_da373PinTransport(tr, disp, wire);
    g_5745b8 = 0;                                   // mask-0 pin for 0x0040df50
    *(uint32_t *)(entity + 0x4704) = 0x41200000u;   // fixed freq (no sNaN quieting)
    // mgr proxy pool: p1 -> p0 free chain except arm 0 (empty, growCount 0 ->
    // CreateEntityProxy returns 0, no heap).
    *(void **)(proxies + 0x134 + 0x00) = NULL;
    *(void **)(proxies + 0x00) = arm == 0 ? NULL : (void *)(proxies + 0x134);
    *(void **)(mgr + 0x08) = arm == 0 ? NULL : (void *)proxies;
    *(uint32_t *)(mgr + 0x0c) = 0;                  // growCount: arm 0 -> NULL proxy
    *(uint32_t *)(mgr + 0x14) = 8;                  // bucket modulus (mask 0 path)
    *(void **)(mgr + 0x18) = buckets;
    *(uint32_t *)(mgr + 0x1c) = 0;
    *(void **)(mgr + 0x20) = NULL; *(uint32_t *)(mgr + 0x24) = 0;
    *(void **)(mgr + 0x28) = NULL; *(void **)(mgr + 0x2c) = NULL;
    *(void **)(mgr + 0x30) = NULL;
    self->pWorldSyncMgr = mgr;
    *(uint32_t *)(entity + 0x4700) = (arm == 1) ? 0u : 7u;   // sync id field
    self->pTransport = (arm >= 3) ? (CNetTransport *)tr : NULL;
    self->pCommandQueue36 = NULL;
    memset(disp, 0, 0x18);
    wire[0x36] = 0x5B;                              // fixed opcode-0x36 wire byte
    if (arm == 3) {                                 // rebuild + Instantiate + search
        static uint8_t tbl[2 * 0xc];                // 1 factory entry
        static uint8_t pa[8];
        memset(tbl, 0, sizeof tbl);
        tbl[0] = 0x5B;                              // SNetHandlerEntry.uWireOpcode +0
        *(uint32_t *)(tbl + 4) = (uint32_t)(uintptr_t)&st_da375QueueFactory; // +0x04
        *(uint32_t *)(disp + 0x00) = (uint32_t)(uintptr_t)pa;  // pArray (CDynArray hdr)
        *(uint32_t *)(pa + 0x00) = (uint32_t)(uintptr_t)tbl;   // pData
        *(uint32_t *)(pa + 0x04) = 1;                            // nCount
        *(uint32_t *)(disp + 0x0c) = 1;                          // bNeedsRebuild
    } else if (arm == 4) {                          // search-only view, direct hit
        static uint8_t tbl2[0xc];
        memset(tbl2, 0, sizeof tbl2);
        tbl2[0] = 0x5B;                             // key matches
        *(uint32_t *)(tbl2 + 0x08) = (uint32_t)(uintptr_t)st_da375QueueObj;
        *(uint32_t *)(disp + 0x04) = (uint32_t)(uintptr_t)tbl2; // cached view
        *(uint32_t *)(disp + 0x08) = 1;
    }
    if (arm == 2) {                                 // preset +0x88: search skipped
        self->pCommandQueue36 = (void *)queue;
        *(void **)(queue + 0x1c) = node;            // freeList pop (0040df9e)
    }
    void *r = st.call<Fn>(self, entity);
    if (arm == 0) {
        st.ret(r == NULL);                          // proxy 0 -> 0041d6da JZ
        st.ret(self->pCommandQueue36 == NULL);      // +0x88 untouched
    } else {
        st.ret(r == (void *)proxies);               // proxy popped = p0 (0041d6d8)
    }
    if (arm >= 1) {
        // the proxy CTOR's slab array (heap) must go back and its pointer out of
        // the compared st.buf (Enable-gate recipe).
        void *hdr = *(void **)(proxies + 0x18);
        st.ret(hdr != NULL);
        if (hdr) {
            void *dat = *(void **)hdr;
            if (dat) ST_MQ_FREE(dat);
            ST_MQ_FREE(hdr);
        }
        *(void **)(proxies + 0x18) = NULL;          // fresh heap ptr out of st.buf
    }
    if (arm == 1) {
        st.ret(self->pCommandQueue36 == NULL);      // 0041d6ee early RET before all
    }
    if (arm == 2) {
        st.ret(self->pCommandQueue36 == (void *)queue);      // +0x88 kept (d6f4 JNZ)
        st.ret(*(void **)(queue + 0x10) == (void *)node);    // head = popped node
        st.ret(*(void **)(queue + 0x14) == (void *)node);    // tail = node (empty q)
        st.ret(*(int32_t *)(queue + 0x18) == 1);             // count++ 0040dff5
        st.ret(*(void **)(queue + 0x1c) == NULL);            // freeList advance
        st.ret(*(uint32_t *)(node + 0x00) == 0x3F800000u);   // payload dword 0 (d83b)
        st.ret(*(uint32_t *)(node + 0x04) == 0x41200000u);   // FLD/FSTP copy of 4704
        st.ret(*(uint32_t *)(node + 0x08) == 0 && *(uint32_t *)(node + 0x0c) == 0
            && *(uint32_t *)(node + 0x10) == 0);             // three zero dwords
        st.ret(*(void **)(node + 0x14) == NULL);             // node->next = 0
    }
    if (arm == 3) {
        st.ret(self->pCommandQueue36 == (void *)st_da375QueueObj);  // search hit
        st.ret(*(uint32_t *)(disp + 0x0c) == 0);            // rebuild flag cleared
        st.ret(*(int32_t *)(st_da375QueueObj + 0x18) == 1); // count++ (node NULL arm)
    }
    if (arm == 4) {
        st.ret(self->pCommandQueue36 == (void *)st_da375QueueObj);
        st.ret(*(uint32_t *)(disp + 0x0c) == 0);            // never set here
        st.ret(*(int32_t *)(st_da375QueueObj + 0x18) == 1);
    }
}

// 0x0041d860 CNetWorldSyncManager_AppendStatusDialogText (cdecl(this_, fmt, ...),
// bare RET at 0041d8d8, callers ADD ESP 8/c; pack asm 0x0041d860..d8d8 THIS
// session; asm.py dump of 0x0041d860 THIS session). hStatusDlg [+0x30] NULL ->
// RET (0041d864-6f). Else GetDlgItem [0x006006b4](hDlg, 0x3ec) (0041d873-79),
// ESI = its result with NO test of it (0041d887, faithful), then SendMessageA
// [0x006006b8]: 0xe WM_GETTEXTLENGTH(0,0) (0041d885-8e) -> its EAX pushed twice as
// 0xb1 EM_SETSEL(len,len) (0041d890-98) -> 0xb7 EM_SCROLLCARET(0,0) (0041d89a-a4),
// wvsprintfA [0x0060072c](E-0x100 buffer, arg2 fmt, &arg3 = E+0xc) (0041d8a6-bb),
// EM_REPLACESEL (0xc2, wParam 0 = bScroll FALSE, lParam = that frame buffer)
// (0041d8c1-ce), POP ESI/EDI, ADD ESP,0x100, bare RET (0041d8d8).
// M145-2 (review row t3_s0222): REAL. The old body used hStatusDlg = HWND 1, so
// GetDlgItem returned NULL and every SendMessageA was an unobservable no-op, and the
// only multi-vararg arm ran with hStatusDlg == NULL (early RET before wvsprintfA).
// The gate therefore only proved "no fault". It now arms the whole chain with a REAL
// (invisible) window pair: a "STATIC" top-level parent and an invisible WS_CHILD "EDIT"
// child created with control id 0x3ec, so GetDlgItem(hDlg, 0x3ec) returns it (the
// st_observer.cpp:262 precedent for CreateWindowExA from a body; nothing is ever shown,
// so no popup paints on the owner's desktop - the reason 0x00426000 declined this route).
// The control is seeded with SetWindowTextA, and after the call the text is read back
// into a compared st.buf plus EM_GETSEL (0xc0): a wrong EM_SETSEL pair would insert at
// the wrong caret position and the seed-vs-formatted ORDER and the caret dwords change,
// and a wrong wvsprintfA vararg marshalling changes the captured text.
// 16 cases, arm = st.index % 8: 0 = hStatusDlg NULL with varargs (early RET), 1 = HWND 1
// (GetDlgItem fails, the faithful unchecked-ESI path), 2 = HWND 1 with three varargs,
// 3..7 = real control x "plain %d" / "%d %s ready" / "no varargs here" / "%s|%d|%s" /
// "%c%d" with a random seed length (arms >= 6). Handles are reset to NULL before the
// buffers are compared (a real handle differs between the two runs of the same case).
RE_SELFTEST(0x0041d860, "CNetWorldSyncManager_AppendStatusDialogText", 16)
{
    typedef void (__cdecl *Fn)(CNetSessionFacade *, const char *, ...);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    char *txt  = (char *)st.buf(1, 0x120);         // text read back after the call
    char *seed = (char *)st.buf(2, 0x40);          // text put into the control beforehand
    uint32_t *sel = (uint32_t *)st.buf(3, 8);      // EM_GETSEL (0x00c0) caret pair
    int32_t arm = (int32_t)(st.index % 8);
    HWND dlg = NULL, edit = NULL;
    if (arm >= 3) {
        dlg = CreateWindowExA(0, "STATIC", "st-41d860", 0, 0, 0, 8, 8,
                              NULL, NULL, NULL, NULL);
        if (dlg) {
            edit = CreateWindowExA(0, "EDIT", "", WS_CHILD, 0, 0, 64, 16, dlg,
                                   (HMENU)(UINT_PTR)0x3ec, NULL, NULL);
            if (!edit) { DestroyWindow(dlg); dlg = NULL; }
        }
    } else if (arm >= 1) {
        dlg = (HWND)(uintptr_t)1;                  // non-NULL but invalid: GetDlgItem -> NULL
    }
    self->hStatusDlg = dlg;
    int32_t lenBefore = 0;
    if (edit) {
        int32_t n = (int32_t)((arm >= 6) ? st.range(1, 12) : 4);
        for (int32_t i = 0; i < n; ++i) seed[i] = (char)('a' + i);
        seed[n] = 0;
        SetWindowTextA(edit, seed);
        lenBefore = (int32_t)SendMessageA(edit, 0x000e /*WM_GETTEXTLENGTH*/, 0, 0);
    }
    if (arm == 0 || arm == 3)      st.call<Fn>(self, "plain %d", 7);
    else if (arm == 1 || arm == 4) st.call<Fn>(self, "%d %s ready", 42, "tester");
    else if (arm == 2 || arm == 5) st.call<Fn>(self, "no varargs here");
    else if (arm == 6)             st.call<Fn>(self, "%s|%d|%s", "aa", 3, "bb");
    else                           st.call<Fn>(self, "%c%d", 0x41, 99999);
    self->hStatusDlg = NULL;                       // side-specific handle value
    int32_t lenAfter = 0;
    if (edit) {
        GetWindowTextA(edit, txt, 0x120);          // compared buffer
        SendMessageA(edit, 0x00c0 /*EM_GETSEL*/, 0, (LPARAM)sel);
        lenAfter = (int32_t)SendMessageA(edit, 0x000e, 0, 0);
        DestroyWindow(edit);
        DestroyWindow(dlg);
    }
    st.ret(lenBefore);                             // the seed really went into the control
    st.ret(lenAfter);                              // what the function under test left there
    st.ret((uint32_t)(txt[0] != 0));               // something is readable afterwards
    st.ret(sel[0]);
    st.ret(sel[1]);
}

// 0x0041d920 CNetWorldSyncManager_UpdatePreGameSync (thiscall ECX=this (EBP),
// bare RET 0041d933/d9c4/da34/dba6/dbdb; pack asm 0x0041d920..dbdb THIS
// session). +0x60==0 -> 0 (0041d928). ESI = [EBP]+4 (the player-table view of
// the session). Unresolved local slot (tr+0x30 <0 && tr+0x2c dpid !=0) ->
// FindSlotByDPID 0x00406310 + store + AND the trio (0041d942-83; INLINE here,
// the 0x00404510 helper variant is the d a48/loop arm at 0041db24). +0x7c
// bServerDown != 0: if +0x80 notified != 0 -> RET 1 (0041d999); else pfn(+0x58)
// thiscall(+0x5c) + the +0x7c=1/+0x80=0(/1) store quirk (0041d9a5-b6) -> 1.
// +0x64==0 && AreAllEntitiesSynchronized (0x0041df00, own gate: list head
// NULL -> 1) -> BroadcastOpcode_0C(tr,DL=slot,0) mask-0 -> 1 -> +0x64=1 ->
// SetPlayerReady(tr slot,0) (0x0041dbe0, own gate below; the ready-store
// observable through anPlayerReady). slot!=0 -> IsHostAlive(tr+0x54) (00407410
// gated: lastHost +0x20 + timeout +0x0c >= pinned time) - dead -> send 0C(...,1)
// + down stores + pfn -> RET 1 (0041da03-2e). +0x60!=0 && slot==0 -> peer loop
// i=0..3 (i==0 skipped 0041da48; the CMP EBX,-1 -> EAX=1 arm is dead in 0..3,
// faithful): IsSlotOccupied (CS tr+0x34, entry dpid at tr+0x0c base) &&
// !IsPeerAlive(tr+0x54, i) (lastHeard +0x24+4i + timeoutClient +0x10) ->
// ResetOpcode_0C(tr,1) + down stores + pfn -> 1 (0041dba7). Else battle:
// +0x78 != 0 && pinned time > +0x78 && Reset0C(tr,0) -> listener +0x8c:
// VFS_RemoveListener + Mem_Free + 0 (kept NULL here - the StartBattle gate
// covers that pair) -> +0x60=0 -> 4x loop: re-resolve (0041db02-24) +
// MaskOut 0x00404510, bActive = (i != local) && occupied (0041db29-70) ->
// SetSlotActive (gated st_net_chat.cpp) -> g_NetSendSuppressed_573c2c=0
// (0041db90) + chat(-1,2,0x542658 - pinned early return) -> fall to db9f
// return +0x60. Chat pins: VM NULL + NetSession NULL. 8 cases; time pinned
// around the whole call (the only [0x006007b0] is 0041dab0).
RE_SELFTEST(0x0041d920, "CNetWorldSyncManager_UpdatePreGameSync", 8)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetSessionFacade *);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    uint8_t *slots = (uint8_t *)st.buf(4, 4 * 0x20);
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    memset(slots, 0, 4 * 0x20);
    g_5745b8 = 0;
    g_5745b4 = 0xFFFFFFFFu;
    g_5745bc = 0xFFFFFFFFu;
    g_MissionScriptVM_5bdeac = NULL;                // chat pins (see header)
    g_NetSession_574644 = NULL;
    g_pEntityListHead_574c80 = NULL;                // AreAll -> 1 (own gate)
    g_NetSendSuppressed_573c2c = 1;                 // 0041db90 store observable
    g_PeerSlotClearMask_5423b8[0] = 0xFFFFFFF0u;    // AND/MaskOut operand fixed
    g_PeerSlotClearMask_5423b8[1] = 0xFFFFFFF0u;
    g_PeerSlotClearMask_5423b8[2] = 0xFFFFFFF0u;
    g_PeerSlotClearMask_5423b8[3] = 0xFFFFFFF0u;
    *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)slots;   // table+0x08
    *(int32_t *)(tr + 0x14) = 2;                             // table+0x10 nMax
    self->pTransport = (CNetTransport *)tr;
    self->pCommandQueue36 = NULL;
    self->pPacketLogger = NULL;                     // VFS/Mem_Free arm left to
                                                    // the 0x0041dda0 gate
    self->pfnOnServerDown = (NetOnServerDownCallbackFn)&st_da375DownStub;
    st_da375DownCalls = 0;
    int32_t arm = (int32_t)(st.index % 8);
    self->bPreGameSyncPaused = (arm == 0) ? 0 : 1;
    self->bServerDown = (arm == 1 || arm == 2);
    self->bServerDownNotified = (arm == 1);
    self->bLocalReadySent = (arm >= 4) ? 1 : 0;     // arms 3 runs the send half
    self->uBattleStartTime = (arm == 6) ? 1 : 0;    // pinned 0x11223344 > 1
    *(int32_t *)(tr + 0x30) = (arm == 7) ? -1 : (arm == 4 || arm == 3 ? 2 :
                                                 (arm == 6 || arm == 5 || arm == 2 ? 0 : 1));
    *(uint32_t *)(tr + 0x2c) = 0;                   // dpidLocal
    if (arm == 3) *(uint32_t *)(tr + 0x74) = 0x70000000u;   // lastHost alive
    if (arm == 3) *(uint32_t *)(tr + 0x60) = 0x70000000u;   // timeoutHost alive
    if (arm == 7) {
        *(uint32_t *)(tr + 0x2c) = 0x7777u;         // unresolved dpid
        *(uint32_t *)(slots + 0x20) = 0x7777u;      // match at slot 1 (nMax 2)
        *(uint32_t *)(tr + 0x74) = 0x70000000u;     // host alive
        *(uint32_t *)(tr + 0x60) = 0x70000000u;
    }
    if (arm == 5 || arm == 6)
        *(uint32_t *)(slots + 0x20) = 0x31;         // slot 1 occupied
    if (arm == 6) {
        *(uint32_t *)(tr + 0x64) = 0x70000000u;     // timeoutClient
        *(uint32_t *)(tr + 0x7c) = 0x70000000u;     // lastHeard[1] -> ALIVE
    }                                               // arm 5: both 0 -> dead at pin
    st_da373PinTime();
    int32_t r = st.call<Fn>(self);
    st_da373RestoreTime();
    st.ret(r == (arm == 0 ? 0 : (arm == 6 ? 0 : 1)));
    st.ret(st_da375DownCalls == ((arm == 2 || arm == 4 || arm == 5) ? 1 : 0));
    if (arm == 3) {
        st.ret(self->bLocalReadySent == 1);         // 0041d9e2 store of send 0C
        st.ret(self->anPlayerReady[2] == 1);        // SetPlayerReady 0041dc55
    }
    if (arm == 4 || arm == 5) {
        st.ret(self->bServerDown == 1 && self->bServerDownNotified == 1);
    }
    if (arm == 6) {
        st.ret(self->bPreGameSyncPaused == 0);      // 0041daf3
        st.ret(g_NetSendSuppressed_573c2c == 0);    // 0041db90
        st.ret(self->pPacketLogger == NULL);        // listener block untouched
    }
    if (arm == 7) {
        st.ret(*(int32_t *)(tr + 0x30) == 1);       // resolved slot stored
        st.ret(g_5745b4 == 0xFFFFFFF0u && g_5745bc == 0xFFFFFFF0u);   // AND pair
        st.ret(g_5745b8 == 0);                      // stays send-safe
    }
}

// 0x0041dbe0 CNetWorldSyncManager_SetPlayerReady (thiscall ECX=this (EBP),
// E+0x4 nPlayerSlot EDI, E+0x8 bNotReady, RET 0x8 at 0041dd84; pack asm
// 0x0041dbe0..dd90 THIS session). SUB ESP,0x58: szMsg at E-0x54 (0041dc7c).
// Resolve: tr+0x30 local<0 && tr+0x2c dpid !=0 -> EnterCS tr+0x34, scan
// [tr+0x0c] stride 0x20 vs [ESI+0x10]=tr+0x14 nMax (0041dc07-24), hit tail
// 0041dd87 LeaveCS+idx, miss LeaveCS+OR -1 -> store tr+0x30; >=0 -> MaskOut
// 0x00404510 (gated) (0041dc30-37). bNotReady != 0 -> RET (0041dc49) BEFORE
// the ready store. [+EDI*4+0x68]=1 unconditional (0041dc55), then slot!=local
// -> strcpy(name [entry+0x04], under the lock 0041dc6d-9f) + strcat(0x542670)
// + chat(-1,2) + SoundPlayChannel IF +0x64 != 0 (0041dce7-74 pins the sound
// OFF: g_SoundMgr_5b78c8 uninit in the child); slot==local skips all.
// Host tail iff saved local==0 (0041dcfe): ALL-READY var lives in the OVERWRITTEN
// E+0x8 arg2 slot (0041dd08 MOV [ESP+0x70],1 - quirk, modeled as a local), loop
// i=0..3: var==0 -> RET (0041dd16); occupied && !ready[i] -> var=0 (0041dd4e-59);
// after loop var!=0 -> +0x78 = [0x006007b0]()+0xfa (0041dd6f-7a, pinned).
// Chat pins as in the header note; names fixed NUL (inline SCASB strlen is
// unbounded into szMsg[84], keep names short). 6 cases, no heap.
RE_SELFTEST(0x0041dbe0, "CNetWorldSyncManager_SetPlayerReady", 6)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t, int32_t);
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    uint8_t *slots = (uint8_t *)st.buf(4, 4 * 0x20);
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    memset(slots, 0, 4 * 0x20);
    g_5745b8 = 0;
    g_5745b4 = 0xFFFFFFFFu;
    g_5745bc = 0xFFFFFFFFu;
    g_MissionScriptVM_5bdeac = NULL;
    g_NetSession_574644 = NULL;
    g_PeerSlotClearMask_5423b8[2] = 0xFFFFFFF0u;
    *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)slots;
    *(int32_t *)(tr + 0x14) = 4;
    for (int i = 0; i < 4; ++i)
        memcpy(slots + i * 0x20 + 0x04, "PQ", 3);  // fixed short names (entry+0x04)
    self->pTransport = (CNetTransport *)tr;
    self->bLocalReadySent = 0;                     // sound call pinned OFF
    self->uBattleStartTime = (int32_t)0x55555555;
    for (int i = 0; i < 4; ++i) self->anPlayerReady[i] = 0;  // fill -> fixed zero
    int32_t arm = (int32_t)(st.index % 6);
    int32_t slot = 1, notReady = 0;
    switch (arm) {
    case 0: *(int32_t *)(tr + 0x30) = 1; notReady = 1; break;  // 0041dc49 RET
    case 1: *(int32_t *)(tr + 0x30) = -1;                     // resolve HIT at 2
            *(uint32_t *)(tr + 0x2c) = 0xABu;
            *(uint32_t *)(slots + 2 * 0x20) = 0xABu;
            slot = 3; break;                                   // chat arm (sound off)
    case 2: *(int32_t *)(tr + 0x30) = -1;                     // resolve MISS -> -1
            *(uint32_t *)(tr + 0x2c) = 0xCDu;
            *(uint32_t *)(slots + 0x20) = 0xEEu;
            slot = 1; break;                                   // 1 != -1 -> chat
    case 3: *(int32_t *)(tr + 0x30) = 1; slot = 1; break;      // slot==local, no chat
    case 4: *(int32_t *)(tr + 0x30) = 0; slot = 0;            // host, all ready
            *(uint32_t *)(slots + 0x00) = 1;                  // slot 0 occupied
            *(uint32_t *)(slots + 0x20) = 2;                  // slot 1 occupied
            self->anPlayerReady[1] = 1; break;
    default: *(int32_t *)(tr + 0x30) = 0; slot = 0;           // host, NOT all ready
            *(uint32_t *)(slots + 0x40) = 3;                  // slot 2 occupied
            self->anPlayerReady[2] = 0; break;
    }
    st_da373PinTime();
    st.call<Fn>(self, slot, notReady);
    st_da373RestoreTime();
    st.ret(self->anPlayerReady[slot] == (notReady ? 0 : 1));   // 0041dc55 store
    if (arm == 1) {
        st.ret(*(int32_t *)(tr + 0x30) == 2);                  // resolved idx
        st.ret(g_5745b4 == 0xFFFFFFF0u && g_5745bc == 0xFFFFFFF0u); // MaskOut 0041dc37
        st.ret(g_5745b8 == 0);                            // 0 AND x stays send-safe
    }
    if (arm == 2)
        st.ret(*(int32_t *)(tr + 0x30) == -1);                 // miss -> OR -1
    if (arm == 4)
        st.ret(self->uBattleStartTime == (int32_t)(0x11223344u + 0xfa)); // 0041dd75
    if (arm == 5)
        st.ret(self->uBattleStartTime == (int32_t)0x55555555); // var==0 early RET
}

// 0x0041dda0 CNetWorldSyncManager_StartBattle (thiscall ECX=this (EBX),
// E+0x4 bAbort, RET 4 at 0041dee4; pack asm 0x0041dda0..dee7 THIS session;
// the old "NOT TESTABLE" verdict at the top of this file is superseded by the
// 136e heap pairing + the chat/mask pins). Listener +0x8c != 0: VFS_RemoveListener
// 0x004de310 (thiscall ECX, clears the FIRST EQUAL g_VFSReadListeners_5e94d8
// slot - vfs.cpp:105, cf. the 0x0041cf50 gate) + RE-READ +0x8c PUSH + Mem_Free
// 0x00523220 + store 0 (0041ddba-c9; ST_MQ_MALLOC(0xc) pairing as in the
// cba0/Disable gates). +0x60=0 UNCONDITIONAL (0041ddd7) before the bAbort test
// (0041ddde). !bAbort: per-slot 0..3 loop - resolve (inline CS scan, hit tail
// 0041dee7) -> store tr+0x30 -> AND the trio with g_PeerSlotClearMask_5423b8
// (0041de35-60, INLINE, unlike the 0x00404510 call in 0x0041d920's loop arm)
// -> EBX reloaded from E-0x4 (0041de66) -> bActive=(i!=local) && occupied ->
// SetSlotActive fastcall (gated) -> suppressed=0 (0041ded0) + chat(-1,2,0x542658)
// (pinned). 5 cases; heap only in the two listener arms (Q52 ignore).
RE_SELFTEST(0x0041dda0, "CNetWorldSyncManager_StartBattle", 5)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetSessionFacade *, int32_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control block (Q52)
    CNetSessionFacade *self = (CNetSessionFacade *)st.buf(0, sizeof(CNetSessionFacade));
    st.fill(self, sizeof(CNetSessionFacade));
    uint8_t *tr = (uint8_t *)st.buf(1, 0x454);
    uint8_t *disp = (uint8_t *)st.buf(2, 0x18);
    uint8_t *wire = (uint8_t *)st.buf(3, 0x100);
    uint8_t *slots = (uint8_t *)st.buf(4, 4 * 0x20);
    st_da373PinTransport(tr, disp, wire);
    memset(disp, 0, 0x18);
    memset(slots, 0, 4 * 0x20);
    g_5745b8 = 0;
    g_5745b4 = 0xFFFFFFFFu;
    g_5745bc = 0xFFFFFFFFu;
    g_MissionScriptVM_5bdeac = NULL;
    g_NetSession_574644 = NULL;
    g_NetSendSuppressed_573c2c = 1;
    g_PeerSlotClearMask_5423b8[1] = 0xFFFFFFF0u;
    *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)slots;
    *(int32_t *)(tr + 0x14) = 2;
    self->pTransport = (CNetTransport *)tr;
    self->bPreGameSyncPaused = 1;
    int32_t arm = (int32_t)(st.index % 5);
    int32_t bAbort = (arm <= 1);
    void *logger = NULL;
    self->pPacketLogger = NULL;
    if (arm == 1 || arm == 4) {
        logger = ST_MQ_MALLOC(0xc);
        st.ret(logger != NULL);
        if (logger) {
            memset(logger, 0, 0xc);
            self->pPacketLogger = (CNetPacketLogger *)logger;
            if (arm == 1) g_VFSReadListeners_5e94d8[1] = logger;   // first-equal clear
        }
        g_VFSReadListeners_5e94d8[0] = (void *)0xA5A5A5A5;          // other slot stays
    }
    if (arm == 3) {                               // resolve hit -> mask AND observable
        *(int32_t *)(tr + 0x30) = -1;
        *(uint32_t *)(tr + 0x2c) = 0x4444u;
        *(uint32_t *)(slots + 0x20) = 0x4444u;    // match at slot 1 (nMax 2)
    }
    if (arm == 2 || arm == 3) *(uint32_t *)(slots + 0x20) = (arm == 3) ? 0x4444u : 0x31u;
    st.call<Fn>(self, bAbort);
    st.ret(self->bPreGameSyncPaused == 0);        // 0041ddd7, both halves
    st.ret(self->pPacketLogger == NULL);          // freed and zeroed in arms 1/4
    if (arm == 1)
        st.ret(g_VFSReadListeners_5e94d8[1] == NULL &&
               g_VFSReadListeners_5e94d8[0] == (void *)0xA5A5A5A5);
    if (arm == 4)
        st.ret(g_VFSReadListeners_5e94d8[0] == (void *)0xA5A5A5A5 &&
               g_VFSReadListeners_5e94d8[1] == NULL);  // not registered: unchanged
    if (arm >= 2) {
        st.ret(g_NetSendSuppressed_573c2c == 0);  // 0041ded0
        if (arm == 3) {
            st.ret(*(int32_t *)(tr + 0x30) == 1);          // resolved + stored
            st.ret(g_5745b4 == 0xFFFFFFF0u && g_5745bc == 0xFFFFFFF0u
                && g_5745b8 == 0);                         // INLINE AND (0041de4e-60)
        }
    } else {
        st.ret(g_NetSendSuppressed_573c2c == 1);  // bAbort skips the tail
    }
}

// 0x0041dfb0 CFreeListPool_ResetAndClear (thiscall ECX=pool, RET at 0041e021/
// e049/e07d; pack asm 0x0041dfb0..e07d THIS session; the old "NOT TESTABLE"
// verdict - "the two sides get different heap addresses" - is answered by the
// session-373/374 recipe: every claim is an st.ret boolean read THROUGH the
// pointers, the test frees what the body did not and restores FIXED slot values
// before the side ends). Free loop: nCount = [[pool+8]+4], base = [[pool+8]+0]
// (both NULL-guarded via the JZ/JMP pairs 0041dfb8-1fc9), Mem_Free 0x00523220
// each entry (0041dfd4, DEC EDI JNZ walk); then RE-READ [pool+8] (0041dfe6 -
// not the cached one): free [hdr+0] iff non-NULL (0041dfee-ff9) and the header
// itself (0041e002). malloc 0x18 (0041e007): NULL -> [pool+8]=0,[pool]=0,RET
// (not armable); else malloc 0x20 -> store [new]=data FIRST (0041e02c), NULL ->
// free(new) + zero slots (0041e032-49, not armable); else init +4=0,+8=4,
// +0xc=8,+0x10=4,+0x14=0 (0041e04e-6a: the fresh CDynArray's fields, matching
// the OnPlayerLeft-side layout), [pool+8]=new, pool[0]=0 (0041e071-75).
// 3 cases, all heap arms; st.ignore the SmartHeap control block (Q52).
RE_SELFTEST(0x0041dfb0, "CFreeListPool_ResetAndClear", 3)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control block (Q52)
    uint8_t *pool = (uint8_t *)st.buf(0, 0x10);
    memset(pool, 0, 0x10);
    *(uint32_t *)(pool + 0x00) = 0xA5A5A5A5u;     // freeHead sentinel (0041e075 -> 0)
    int32_t arm = (int32_t)(st.index % 3);
    if (arm == 1 || arm == 2) {                   // old slab array: REAL heap (the
        void *hdr = ST_MQ_MALLOC(0x18);           // body frees it via 0x00523220)
        void *dat = ST_MQ_MALLOC(0x20);
        st.ret(hdr != NULL && dat != NULL);
        memset(hdr, 0, 0x18);
        *(void **)hdr = dat;                       // CDynArray.pData
        ((CDynArray *)hdr)->nCount = (arm == 1) ? 2 : 0;
        ((CDynArray *)hdr)->nElemSize = 4;
        if (arm == 1) {
            void *b0 = ST_MQ_MALLOC(0x10);         // slab blocks freed BY the body
            void *b1 = ST_MQ_MALLOC(0x10);
            st.ret(b0 != NULL && b1 != NULL);
            *(void **)((uint8_t *)dat + 0x00) = b0;   // free-loop entries
            *(void **)((uint8_t *)dat + 0x04) = b1;
        }
        *(void **)(pool + 0x08) = hdr;
    }
    st.call<Fn>(pool);
    void *newHdr = *(void **)(pool + 0x08);
    st.ret(newHdr != NULL);                        // 0041e011/0e022 success path
    st.ret(*(uint32_t *)(pool + 0x00) == 0);       // freeHead cleared
    if (newHdr) {
        CDynArray *na = (CDynArray *)newHdr;
        st.ret(na->nCount == 0u && na->nElemSize == 4u && na->nCapacity == 8u
            && na->nGrowBy == 4u && na->bZeroInit == 0u);          // 0041e04e-6a
        st.ret(na->pData != NULL);                                  // 0041e02c
        st.ret(*(void **)((uint8_t *)newHdr + 0x14) == (void *)0);  // +0x14 = 0
        if (na->pData) ST_MQ_FREE(na->pData);                       // give back (Q52)
        ST_MQ_FREE(newHdr);
        *(void **)(pool + 0x08) = NULL;            // fixed end state (heap ptr out)
    }
}

// ===========================================================================
// Milestone 136f batch 2 chunk 2 (session 376): the fortress-component network
// state codec pair 0x0041e410/0x0041e630/0x0041e970/0x0041fcd0/0x0041eba0 plus
// their helpers 0x0041e930 (buffer dtor), 0x0041ed20 (pool grow) and
// 0x00420220 (quantization table). Q52: heap-touching case counts stay small.
// ===========================================================================

// CQuantizationTable_Init (0x00420220, thiscall ECX=table, stack {count}, RET 4):
// malloc(count*4); shift = 31 - exp where exp is the first k>=1 with (1<<k) > count
// (count < 0 skips the exp loop: shift stays 31); table[i] = (i << shift) + 1.
// The malloc'ed table is a heap pointer -> assert via st.ret, then ST_MQ_FREE it and
// blank the buffer slot (heap ptr out of the compared buffer).
RE_SELFTEST(0x00420220, "CQuantizationTable_Init", 10)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, int32_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    uint8_t *tbl = (uint8_t *)st.buf(0, 8);         // +0x00 pTable, +0x04 shift
    *(void **)tbl = NULL;
    *(int32_t *)(tbl + 0x04) = (int32_t)st.rand();

    int32_t count = (int32_t)st.range(1, 0x3FFF);
    if (st.index % 5 == 0) count = 0;
    if (st.index % 5 == 4) count = -1;              // malloc((uint32)(-4)) fails

    void *ret = st.call<Fn>(tbl, count);
    st.ret(ret != NULL);                            // returns this (a fixed buffer)
    void *pTable = *(void **)tbl;
    st.ret(pTable != NULL);
    st.ret(*(int32_t *)(tbl + 0x04));               // shift (deterministic)
    if (pTable && count > 0) {
        int32_t *p = (int32_t *)pTable;             // heap: assert values, never keep
        st.ret(p[0]);
        st.ret(p[count - 1]);
        if (count > 2) st.ret(p[count >> 1]);
    }
    if (pTable) ST_MQ_FREE(pTable);                 // give back (Q52)
    *(void **)tbl = NULL;                           // fixed end state (heap ptr out)
}

// CBitStreamBuffer_ScalarDeletingDtor (0x0041e930, thiscall ECX=obj, stack byte
// flags, RET 4): vtable := 0x53b72c, Mem_Free(+0x20) when +0x1c != 0, vtable :=
// 0x53b734, Mem_Free(this) when flags & 1; returns this. Heap frees only via
// ST_MQ_MALLOC blocks; the delete arm asserts the return through a BOOLEAN (the
// heap address differs between the two sides).
RE_SELFTEST(0x0041e930, "CBitStreamBuffer_ScalarDeletingDtor", 8)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint8_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    int32_t arm = (int32_t)(st.index % 4);

    if (arm == 0 || arm == 1) {
        void *obj = ST_MQ_MALLOC(0x24);
        st.ret(obj != NULL);
        if (obj) {
            memset(obj, 0, 0x24);
            *(uint32_t *)((uint8_t *)obj + 0x1c) = (arm == 0) ? 1u : 0u; // bOwnsBuffer
            void *owned = NULL;
            if (arm == 0) { owned = ST_MQ_MALLOC(0x60); st.ret(owned != NULL); }
            *(void **)((uint8_t *)obj + 0x20) = owned;  // freed by the body when owns
            void *ret = st.call<Fn>(obj, (uint8_t)((arm == 0) ? 1 : 0));
            st.ret(ret == obj);                       // bool: heap value, not raw
            if (arm == 1) ST_MQ_FREE(obj);            // flags&1 == 0: body kept it
        }                                             // arm 0: body freed obj
    } else {
        uint8_t *obj = (uint8_t *)st.buf(0, 0x24);    // flags&1 == 0: keep static
        *(uint32_t *)(obj + 0x00) = 0x55AA55AAu;      // old vtable marker
        *(uint32_t *)(obj + 0x1c) = (arm == 3) ? 1u : 0u;
        void *owned = NULL;
        if (arm == 3) { owned = ST_MQ_MALLOC(0x60); st.ret(owned != NULL); }
        *(void **)(obj + 0x20) = owned;
        void *ret = st.call<Fn>(obj, 0);
        st.ret(ret == obj);
        st.ret(*(uint32_t *)(obj + 0x00) == 0x0053b734u); // 0041e950 CBitStream view
        if (owned) *(void **)(obj + 0x20) = NULL;     // heap ptr out of compared buf
    }
}

// CFreeListPool_GrowByChunk (0x0041ed20, thiscall ECX=pool, stack {nNodes}, RET 4):
// malloc(nNodes*12); pool+0x08 = CDynArray block array (heap); when nCount ==
// nCapacity: realloc(pData, (nCapacity+nGrowBy)*nElemSize) and zero the tail when
// +0x14 bZeroInit; insert {slab, pool} at element nCount; ++nCount; chain the slab's
// nNodes nodes with stride 0x0c and splice the chain onto pool+0x00 (return 1).
// The nNodes <= 0 arm is the original's write-through-a-value BUG (0x0041ee3d) -
// UNCOVERED on purpose (it faults/corrupts memory). All fixtures are heap blocks
// (the function is all-heap); 10 cases keep the Q52 cost at 20 case-sides.
RE_SELFTEST(0x0041ed20, "CFreeListPool_GrowByChunk", 10)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, int32_t);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    uint8_t *pool = (uint8_t *)st.buf(0, 0x10);    // +0x00 freeHead, +0x08 blockArr
    *(uint32_t *)(pool + 0x00) = 0x55AA0001u;      // fixed fake free-list head
    *(void **)(pool + 0x08) = NULL;

    int32_t arm = (int32_t)(st.index % 5);         // 0: no block array
    int32_t nNodes = (int32_t)(1 + st.index % 3);

    if (arm == 0) {
        st.ret(st.call<Fn>(pool, nNodes) == 0);    // 0041ed51 JZ (slab leaks: Q52)
    } else {
        int32_t elemSize = (arm == 4) ? 8 : 4;
        int32_t cap   = (arm == 2 || arm == 3) ? 2 : 4;
        int32_t cnt   = (arm == 2 || arm == 3) ? 2 : 0;
        void *hdr = ST_MQ_MALLOC(0x18);
        void *dat = ST_MQ_MALLOC((uint32_t)cap * (uint32_t)elemSize);
        st.ret(hdr != NULL && dat != NULL);
        if (hdr && dat) {
            for (int i = 0; i < cap; ++i)
                *(uint32_t *)((uint8_t *)dat + (size_t)i * elemSize) = 0x11110000u + i;
            *(void **)hdr = dat;
            ((CDynArray *)hdr)->nCount    = cnt;
            ((CDynArray *)hdr)->nElemSize = elemSize;
            ((CDynArray *)hdr)->nCapacity = cap;
            ((CDynArray *)hdr)->nGrowBy   = 2;
            ((CDynArray *)hdr)->bZeroInit = (arm == 3) ? 1u : 0u;
            *(void **)(pool + 0x08) = hdr;

            int32_t rc = st.call<Fn>(pool, nNodes);
            st.ret(rc == 1);                                    // 0041ee2e
            st.ret(((CDynArray *)hdr)->nCount == cnt + 1);      // 0041edf8
            st.ret(((CDynArray *)hdr)->nCapacity == (arm == 2 || arm == 3 ? cap + 2 : cap));
            uint8_t *slab = *(uint8_t **)(pool + 0x00);         // 0041ee2c: chain head
            st.ret(slab != NULL);
            if (slab) {
                st.ret(((uint32_t *)(((CDynArray *)hdr)->pData))
                       [(arm == 4 ? cnt * 2 : cnt)] == (uint32_t)(uintptr_t)slab);
                if (arm == 4)                                   // {slab, pool} pair
                    st.ret(((uint32_t *)(((CDynArray *)hdr)->pData))[cnt * 2 + 1]
                           == (uint32_t)(uintptr_t)pool);
                uint8_t *cur = slab;
                for (int32_t i = 0; i < nNodes; ++i) {          // stride 0x0c chain
                    uint32_t nxt = *(uint32_t *)cur;            // 0041ee1c [EAX]=EAX+0xc
                    st.ret(nxt == (i + 1 == nNodes ? 0x55AA0001u
                                                   : (uint32_t)(uintptr_t)(cur + 0x0c)));
                    cur = (uint8_t *)(uintptr_t)nxt;
                }
                st.ret(cur == (uint8_t *)0x55AA0001u);          // spliced on old head
            }
            ST_MQ_FREE(((CDynArray *)hdr)->pData);  // realloc may have moved it
            ST_MQ_FREE(slab);                       // the 0x0041ed38 slab
            ST_MQ_FREE(hdr);                        // give back (Q52)
        }
        *(void **)(pool + 0x08) = NULL;
        *(uint32_t *)(pool + 0x00) = 0x55AA0002u;   // fixed end state (heap ptrs out)
    }
}

// CFortressComponent_SerializeStateToBitstream (0x0041e630, thiscall ECX=comp,
// stack {pBuffer, pOutBytes}, RET 8): stack CBitStreamBuffer over a 0x60 B stream
// (0x300 bits, write mode 1); health = _ftol of the UNROUNDED x87 chain
// comp+0x550 / def+0x28 * g_fQuantHealthEncodeScale (x87expr session 376; the
// rebuild now computes it in long double), 4 health bits + 2 status-flag bits
// (comp+0x43c/+0x440) + the IsNetParamDirty(7) bit + WriteNetParam for slots 0..7;
// *pOutBytes = (nBitLength+7)/8. pBuffer NULL -> Mem_Alloc(0x60)/Mem_Free inside
// (one Q52 case-side: index % 40 == 3, ~4 of 160). params = 9 records at comp+0x69c
// (nType 0 needs uConfig <= 7: g_NetParamBitTable index).
RE_SELFTEST(0x0041e630, "CFortressComponent_SerializeStateToBitstream", 160)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *, void *, int32_t *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));

    uint8_t *def = (uint8_t *)st.buf(1, 0x40);     // def+0x28: health scale float
    st.fill(def, 0x40);
    switch (st.index % 8) {
        case 0: { uint32_t b0 = 0x00000000u; float v; memcpy(&v, &b0, 4); *(float *)(def + 0x28) = v; } break; // +0.0 -> Inf
        case 1: { uint32_t b1 = 0x7FC00000u; float v; memcpy(&v, &b1, 4); *(float *)(def + 0x28) = v; } break; // NaN
        case 2: *(float *)(def + 0x28) = (float)(int32_t)st.range(1, 1000); break;
        default: *(float *)(def + 0x28) = (float)(int32_t)st.range(1, 1000); break;
    }
    *(void **)((uint8_t *)comp + 0x54c) = def;

    switch (st.index % 5) {                        // comp+0x550 health
        case 0: { uint32_t b0 = 0x7FC00000u; float v; memcpy(&v, &b0, 4); *(float *)((uint8_t *)comp + 0x550) = v; } break;
        case 1: { uint32_t b1 = 0x7F800000u; float v; memcpy(&v, &b1, 4); *(float *)((uint8_t *)comp + 0x550) = v; } break; // +-Inf
        default: *(float *)((uint8_t *)comp + 0x550) = (float)(int32_t)st.range(0, 5000); break;
    }

    CNetComponentParam *params = (CNetComponentParam *)st.buf(2, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));
    // bisect (session 376): ONE nType for all slots per case, sane fVal0/fVal1 -
    // isolates which nested 0x0041f8d0 type arm mismatches the original asm.
    for (int s = 0; s < 9; ++s) {
        static const int32_t kTypes[8] = { 2, 4, 5, 6, 7, 0, 1, 5 };
        int32_t t = kTypes[(int32_t)st.index % 8];
        params[s].nType = t;
        params[s].uConfig = (t == 0) ? st.range(0, 7)
                         : (t == 7) ? st.range(1, 0x10)    // game-realistic range
                                    : ((st.range(0, 6) << 8) | st.range(0, 7));
        float fv = (float)(int32_t)st.range(0, 200);
        memcpy(&params[s].fVal0, &fv, 4);
        memcpy(&params[s].fVal1, &fv, 4);
    }
    *(void **)((uint8_t *)comp + 0x69c) = params;

    uint8_t *buf = (uint8_t *)st.buf(3, 0x60);
    st.fill(buf, 0x60);
    int32_t *pOut = (int32_t *)st.buf(4, 4);
    *pOut = (int32_t)st.rand();

    void *argBuf = (st.index % 40 == 3) ? NULL : (void *)buf;   // owns-heap arm (Q52)
    st.call<Fn>(comp, argBuf, pOut);
    st.ret(*pOut);                                               // (nBitLength+7)/8
}

// CFortressComponent_ReadNetParamFromBitstream (0x0041fcd0, thiscall ECX=comp,
// stack {nSlot, pStream}, RET 8): guard pNetParams && 0 <= nSlot <= 8; p=+0x69c +
// nSlot*0x11; p->bDirty = 1; jump table 0x0041ff94 (read_memory THIS session):
// types 1 and 3 fall into the default (nType := -1), type > 7 too (0041fd10 JA).
// case 0: UnpackNormalizedFloatPair(0x0041f2e0) - uConfig must index the param-bit
// table (<= 7); case 2: 8 SerializeBit reads -> bVal0[0]; case 4: 8 reads then
// FILD+FMUL [0x0053b764]+FSTP fVal0 (exact int -> no x87 chain issue); cases 5/6:
// fbits = config>>8 (loop or ONE SerializeBits call), then flagbits = config&0xff
// per-bit reads into bVal1[i>>3] bit (i&7); case 7: nBits = WHOLE config loop +
// fixed 8-bit read -> bVal1[0]. flagbits capped at 7 so bVal1[i>>3] stays inside
// the record.
RE_SELFTEST(0x0041fcd0, "CFortressComponent_ReadNetParamFromBitstream", 160)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *, int32_t, CBitStream *);
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));

    CNetComponentParam *params = (CNetComponentParam *)st.buf(1, 9 * sizeof(CNetComponentParam));
    st.fill(params, 9 * sizeof(CNetComponentParam));
    comp->pNetParams = (st.index % 9 == 0) ? NULL : params;   // 0041fcde JZ arm

    CBitStream *bs = (CBitStream *)st.buf(2, sizeof(CBitStream));
    uint8_t *sbuf = (uint8_t *)st.buf(3, 0x80);
    st.fill(sbuf, 0x80);
    bs->vtable = g_p_53b734;
    bs->pBuffer = sbuf;
    bs->nTotalBufferBits = 0x400;
    bs->nBitOffset = 0;
    bs->nMaxBits = 0x300;
    bs->nBitLength = (int32_t)st.range(0x40, 0x300);
    bs->nBitCursor = (int32_t)st.range(0, 0x100);

    int32_t slot = (int32_t)(st.index % 8);
    if (st.index % 9 == 4) slot = -1;              // 0041fceb JL
    if (st.index % 9 == 5) slot = 9;               // 0041fcf1 JG (8 = 9th record ok)

    if (comp->pNetParams) {
        CNetComponentParam *p = &params[slot >= 0 && slot <= 8 ? slot : 0];
        static const int32_t kTypes[10] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, -1 };
        int32_t t = kTypes[(int32_t)st.index % 10];
        p->nType = t;
        if (t == 0)     p->uConfig = st.range(0, 7);
        else if (t == 7) p->uConfig = st.range(0, 0x0F);
        else            p->uConfig = (st.range(0, 6) << 8) | st.range(0, 7);
    }

    st.call<Fn>(comp, slot, bs);
    if (comp->pNetParams && slot >= 0 && slot <= 8) {
        CNetComponentParam *p = &params[slot];
        st.ret(p->nType);                          // default arm writes -1
        st.ret(p->bDirty);                         // always 1 past the guard
        st.ret(*(uint32_t *)&p->fVal0);
        st.ret(*(uint32_t *)&p->fVal1);
    }
    st.ret(bs->nBitCursor);                        // cursor advanced per read bit
}

// CFortressComponent_SendNetworkStateUpdate (0x0041e410, thiscall ECX=comp, RET 0):
// reads timeGetTime (0041e420) - NOT pinned by the harness, so the fixture makes the
// compared state time-independent: uNextSendTick = 1 and pConfig->uInterval =
// 0xFFFFFFFF force the ADD path 0041e450 (uNextSendTick becomes 0 after the call,
// whatever uNow is). The DIV path 0041e456 needs uNow + interval < uNext <= uNow -
// impossible for one fixed interval: UNCOVERED. Arms: g_NetSendSuppressed_573c2c !=
// 0 (0041e434 JNZ), timer gate (uNext = 0xFFFFFFF0 > uptime ms: 0041e43e JC), owner
// fortress ring loop (x87expr-fixed rebuild: dx * round32(dx) + dz*dz, each ring
// test is the negated >= so NaN picks ring0 like the original's C0), NULL-fortress
// culler path, and (mask != 0) the serialize + payload-size + tick-parity/memcmp +
// NetSend_TransformUpdate_08 + memcpy chain. Send is made SAFE and time-free:
// g_bNetOpcodeTableInit_573d38 := 1 (no lazy table init), g_abyWireOpcodeTable_573d3c
// := a carved table, and pSession ([g_NetSession_574644+0x00]) points at an all-zero
// CNetTransport: CNetPacketHeap_AllocBlock (packetHeap +0x30c, free list empty)
// returns NULL at 0x00414742 -> SendPacketByPeerMask returns 0 WITHOUT touching
// timeGetTime (the service tail 0x00414bf0 is never reached), and the caller then
// memcpy's the payload to comp+0x62c (0041e613).
RE_SELFTEST(0x0041e410, "CFortressComponent_SendNetworkStateUpdate", 24)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *);
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));

    CNetRateTimer *t = (CNetRateTimer *)((uint8_t *)comp + 0x68c);
    SNetRateConfig *cfg = (SNetRateConfig *)st.buf(1, sizeof(SNetRateConfig));
    st.fill(cfg, sizeof(SNetRateConfig));
    cfg->uInterval = 0xFFFFFFFFu;                  // forces ADD path -> next = 0
    cfg->uFullSyncPeriod = st.range(1, 5);
    switch (st.index % 5) {                        // ring thresholds (NaN arm)
        case 0: { uint32_t b0 = 0x7FC00000u; float v; memcpy(&v, &b0, 4);
                  cfg->fDistSqRing0 = v; cfg->fDistSqRing1 = v; cfg->fDistSqRing2 = v; } break;
        case 1: { uint32_t b1 = 0x7F800000u; float v; memcpy(&v, &b1, 4);
                  cfg->fDistSqRing1 = v; } break;  // +Inf middle ring
        default:
            cfg->fDistSqRing0 = (float)(int32_t)st.range(10, 100);
            cfg->fDistSqRing1 = (float)(int32_t)st.range(101, 300);
            cfg->fDistSqRing2 = (float)(int32_t)st.range(301, 1000);
            break;
    }
    t->pConfig = cfg;

    int32_t gate = (int32_t)(st.index % 4);        // 0 suppressed, 1 timer-open
    g_NetSendSuppressed_573c2c = (gate == 0) ? 1 : 0;
    t->uNextSendTick = (gate == 1) ? 0xFFFFFFF0u : 1u;
    t->uCountdown = (int32_t)st.range(0, 10);      // 1 -> force-broadcast reset

    uint8_t *def = (uint8_t *)st.buf(2, 0x40);     // serialize's health scale
    st.fill(def, 0x40);
    *(float *)(def + 0x28) = (float)(int32_t)st.range(1, 1000);
    *(void **)((uint8_t *)comp + 0x54c) = def;
    *(float *)((uint8_t *)comp + 0x550) = (float)(int32_t)st.range(0, 5000);

    uint8_t *pbuf = (uint8_t *)st.buf(3, 0x100);   // 9 params + wire-opcode table tail
    CNetComponentParam *params = (CNetComponentParam *)pbuf;
    st.fill(params, 9 * sizeof(CNetComponentParam));
    for (int s = 0; s < 9; ++s) {
        static const int32_t kTypes[6] = { 0, 2, 4, 5, 6, 7 };
        int32_t ty = kTypes[(int32_t)st.index % 6];   // ONE type per case (bisect 376)
        params[s].nType = ty;
        params[s].uConfig = (ty == 0) ? st.range(0, 7)
                         : (ty == 7) ? st.range(1, 0x10)   // game-realistic range
                                     : ((st.range(0, 6) << 8) | st.range(0, 7));
        float fv = (float)(int32_t)st.range(0, 200);  // sane fVal0/fVal1 (bisect 376)
        memcpy(&params[s].fVal0, &fv, 4);
        memcpy(&params[s].fVal1, &fv, 4);
    }
    *(void **)((uint8_t *)comp + 0x69c) = params;
    memset(pbuf + 0xC0, 0x5C, 16);                 // g_abyWireOpcodeTable_573d3c[8] = 0x5C
    g_abyWireOpcodeTable_573d3c = pbuf + 0xC0;
    g_bNetOpcodeTableInit_573d38 = 1;

    uint8_t *sess = (uint8_t *)st.buf(4, 8);       // CNetWorldSyncManager view
    uint8_t *trans = (uint8_t *)st.buf(5, 0x600);  // all-zero CNetTransport
    *(void **)(sess + 0x00) = trans;
    *(uint32_t *)(sess + 0x04) = 0x6E657875u;      // queue map: not read here
    g_NetSession_574644 = (CNetWorldSyncManager *)sess;

    uint8_t *fort = (uint8_t *)st.buf(6, 0x210);   // CFortress posX 0x1fc / posZ 0x200
    st.fill(fort, 0x210);
    if (st.index % 5 == 0) {
        uint32_t bn = 0x7FC00000u; float v; memcpy(&v, &bn, 4);
        *(float *)(fort + 0x1fc) = v;              // NaN -> ring0 arm (C0) both sides
    } else {
        *(float *)(fort + 0x1fc) = (float)((int32_t)st.range(0, 100) - 50);
    }
    *(float *)(fort + 0x200) = (float)((int32_t)st.range(0, 100) - 50);
    comp->fortress = (st.index % 6 == 0) ? NULL : (CFortress *)fort;  // culler arm
    *(uint32_t *)((uint8_t *)comp + 0x698) = st.index % 2;  // tick parity (diff gate)

    for (int i = 0; i < 4; ++i) {                  // active remote slots (.data)
        (&g_RemotePlayerActive_573c30)[i] = (st.index % 4 == 3) ? 0
            : (int32_t)((i == 0) ? 1 : st.range(0, 1));
    }
    for (int i = 0; i < 8; ++i) {
        (&g_RemotePlayerPos_573c40)[i] = (float)((int32_t)st.range(0, 100) - 50);
    }
    comp->netId628 = (uint32_t)st.rand();

    int nCalls = (st.index % 4 == 2) ? 2 : 1;      // 2nd call: memcmp-equal candidate
    for (int c = 0; c < nCalls; ++c) {
        st.call<Fn>(comp);
    }
    st.ret(t->uNextSendTick);                      // 0 / 0xFFFFFFFF after ADD path
    st.ret(t->uCountdown);
    st.ret(*(uint32_t *)((uint8_t *)comp + 0x698)); // tick counter
}

// CFortressComponent_DeserializeStateFromBitstream (0x0041e970, thiscall ECX=comp,
// stack {pBuffer}, RET 4): stack CBitStreamBuffer over the 0x60 B payload (read
// mode: nBitLength = nMaxBits = 0x300); 4 health bits -> FILD qword * def+0x28 *
// g_fQuantHealthDecodeScale (x87expr 0041ea20, long double chain in the rebuild)
// stored to comp+0x550; 2 inline flag-bit reads -> comp+0x43c/+0x440 (always 0/1,
// even past the length guard - the loop stores EAX=0 then); 1 trigger bit; the
// fire arm (0041eaf2-4b) needs [def+0x226] != 0 to index g_ComponentFireFnTable_
// 546a88 - the byte stays 0 in every case (UNCOVERED: real effect handlers need
// game state); 8 ReadNetParam(0x0041fcd0) slots. pBuffer NULL -> internal
// Mem_Alloc/Mem_Free (index % 40 == 7, ~3 of 120).
RE_SELFTEST(0x0041e970, "CFortressComponent_DeserializeStateFromBitstream", 120)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *, void *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));

    uint8_t *big = (uint8_t *)st.buf(1, 0x100 + 0x240);   // params + def carve-out
    CNetComponentParam *params = (CNetComponentParam *)big;
    uint8_t *def = big + 0x100;
    st.fill(big, 0x100 + 0x240);
    for (int s = 0; s < 9; ++s) {
        static const int32_t kTypes[6] = { 0, 2, 4, 5, 6, 7 };
        int32_t ty = kTypes[(int32_t)st.index % 6];   // ONE type per case (bisect 376)
        params[s].nType = ty;
        params[s].uConfig = (ty == 0) ? st.range(0, 7)
                         : (ty == 7) ? st.range(1, 0x10)   // game-realistic range
                                     : ((st.range(0, 6) << 8) | st.range(0, 7));
        float fv = (float)(int32_t)st.range(0, 200);  // sane fVal0/fVal1 (bisect 376)
        memcpy(&params[s].fVal0, &fv, 4);
        memcpy(&params[s].fVal1, &fv, 4);
    }
    comp->pNetParams = params;
    *(void **)((uint8_t *)comp + 0x54c) = def;
    *(float *)(def + 0x28) = (st.index % 8 == 0) ? 0.0f
                                                 : (float)(int32_t)st.range(1, 1000);
    *(uint8_t *)(def + 0x226) = 0;                 // keep the fire arm uncovered
    *(uint32_t *)((uint8_t *)comp + 0x1d0) = st.range(0, 2);

    uint8_t *payload = (uint8_t *)st.buf(2, 0x60);
    st.fill(payload, 0x60);
    void *arg = (st.index % 40 == 7) ? NULL : (void *)payload;   // owns-heap arm (Q52)

    st.call<Fn>(comp, arg);
    st.ret(*(uint32_t *)((uint8_t *)comp + 0x550)); // decoded health bits
    st.ret(*(int32_t *)((uint8_t *)comp + 0x43c));  // 0/1 (or 0 past the guard)
    st.ret(*(int32_t *)((uint8_t *)comp + 0x440));
}

// CFortressComponent_ProcessIncomingNetPacketsAndTick (0x0041eba0, thiscall
// ECX=comp, RET 0): queue map = [g_NetSession_574644 + 0x04]; entry found through
// CHashTable_GetBucketIndex(map+0x1c, comp+0x628) - ALL 8 buckets point at the
// entry chain so the formula cannot miss it; entry +0x14 bLocked skips everything;
// the read cursor (+0x18) walks nodes (uLastReceiveTick := [owner+0x24], subtype
// byte +0x01 gates the 0x0041e970 call on node+0x0e); then the free loop walks
// pHead: 0x00406a90 for pLeft/pRight, CFreeListPool_ReturnNode(&map+0x10);
// entry+0x04/+0x14 := 0. Then the two +0x43c/+0x440 counters DEC-if-nonzero,
// unk590 -= g_fConst_0053b728, and the 8-slot tick loop ([comp+0x1b4], slotData
// comp+0x1d8+i*0x40, curSlot=i) - one arm sets behaviorTick[1] := 0x0041ecf0
// (CFortressComponent_ResetControlState, deterministic writes). No heap anywhere:
// pool nodes live in the buffers, so the st.buf pointers compare raw.
RE_SELFTEST(0x0041eba0, "CFortressComponent_ProcessIncomingNetPacketsAndTick", 32)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortressComponent *);
    CFortressComponent *comp = (CFortressComponent *)st.buf(0, sizeof(CFortressComponent));
    st.fill(comp, sizeof(CFortressComponent));
    for (int i = 0; i < 8; ++i) comp->behaviorTick[i] = 0;   // random fill must not CALL

    uint8_t *big = (uint8_t *)st.buf(1, 0x100 + 0x240);      // params + def carve-out
    CNetComponentParam *params = (CNetComponentParam *)big;
    uint8_t *def = big + 0x100;
    st.fill(big, 0x100 + 0x240);
    for (int s = 0; s < 9; ++s) {
        static const int32_t kTypes[6] = { 0, 2, 4, 5, 6, 7 };
        int32_t ty = kTypes[(int32_t)st.index % 6];   // ONE type per case (bisect 376)
        params[s].nType = ty;
        params[s].uConfig = (ty == 0) ? st.range(0, 7)
                         : (ty == 7) ? st.range(1, 0x10)   // game-realistic range
                                     : ((st.range(0, 6) << 8) | st.range(0, 7));
        float fv = (float)(int32_t)st.range(0, 200);  // sane fVal0/fVal1 (bisect 376)
        memcpy(&params[s].fVal0, &fv, 4);
        memcpy(&params[s].fVal1, &fv, 4);
    }
    comp->pNetParams = params;
    *(void **)((uint8_t *)comp + 0x54c) = def;
    *(float *)(def + 0x28) = (float)(int32_t)st.range(1, 1000);
    *(uint8_t *)(def + 0x226) = 0;                 // fire arm stays covered-off
    // NB (session 376): comp+0x1d0 IS behaviorTick[7] (ticks span 0x1b4..0x1d3) -
    // do NOT write a random non-zero here: the slot tick loop 0x0041ecbe would
    // CALL it (the WEAK "original at 00000001" faults were exactly this). The
    // Deserialize guard reads it as 0 here (fires the def+0x226 check).
    *(int32_t *)&comp->i43c = (int32_t)st.range(0, 3);
    *(int32_t *)((uint8_t *)comp + 0x440) = (int32_t)st.range(0, 3);
    uint32_t netId = (uint32_t)st.rand();
    comp->netId628 = netId;

    uint8_t *sess = (uint8_t *)st.buf(2, 8);
    uint8_t *mapB = (uint8_t *)st.buf(3, sizeof(CNetMessageQueueMap));
    CNetMessageQueueMap *map = (CNetMessageQueueMap *)mapB;
    uint32_t *buckets = (uint32_t *)st.buf(4, 32);
    uint8_t *entB = (uint8_t *)st.buf(5, 0x80);    // 2 entries + owner carve at +0x40
    CNetMessageQueueEntry *e0 = (CNetMessageQueueEntry *)entB;
    CNetMessageQueueEntry *e1 = (CNetMessageQueueEntry *)(entB + 0x20);
    uint8_t *owner = entB + 0x40;
    uint8_t *nodes = (uint8_t *)st.buf(6, 3 * 0x7c);   // n0,n1,n2 (SNetPacketNode)
    st.fill(nodes, 3 * 0x7c);

    *(uint32_t *)(sess + 0x00) = 0x77777777u;      // pSession: never read here
    *(void **)(sess + 0x04) = map;
    g_NetSession_574644 = (CNetWorldSyncManager *)sess;

    memset(map, 0, sizeof(*map));
    map->pOwner = owner;
    *(uint32_t *)(owner + 0x24) = 0x41424344u;     // [owner+0x24] tick
    map->pFreePacketHead = (void *)0x55AA0001u;    // fixed fake pool head
    map->uBucketCount = 8;
    map->ppBuckets = (CNetMessageQueueEntry **)buckets;
    map->uBucketMask = 7;

    memset(e0, 0, 0x40);
    e0->uKey = netId;
    memset(e1, 0, 0x20);
    e1->uKey = netId ^ 0x5A5A5A5Au;

    SNetPacketNode *n0 = (SNetPacketNode *)nodes;
    SNetPacketNode *n1 = (SNetPacketNode *)(nodes + 0x7c);
    SNetPacketNode *n2 = (SNetPacketNode *)(nodes + 2 * 0x7c);
    n0->pNext = n1; n1->pNext = NULL; n2->pNext = NULL;
    n0->pLeft = n1; n0->pRight = n2;               // arms override below

    int32_t arm = (int32_t)(st.index % 2);   // BISECT (376): %2 = no-entry + chain-hit
    for (int b = 0; b < 8; ++b) buckets[b] = 0;
    switch (arm) {
        case 0: break;                              // empty bucket -> no entry
        case 1: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e1;
                e1->pNextBucket = e0;              // chain miss then hit
                break;
        case 2: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e0;
                e0->bLocked = 1; e0->pHead = n0;   // 0041ebea JNZ -> skip all
                break;
        case 3: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e0;
                e0->pHead = NULL;                  // cursor NULL -> no read
                break;
        case 4: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e0;
                n0->uSubType = 1; n0->pLeft = NULL; n0->pRight = NULL; n0->pNext = NULL;
                e0->pHead = n0;                    // subtype != 0: skip deserialize
                break;
        case 5: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e0;
                n0->uSubType = 0; n0->pLeft = NULL; n0->pRight = NULL; n0->pNext = NULL;
                e0->pHead = n0;                    // deserialize n0 payload
                break;
        case 6: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e0;
                n0->uSubType = 0; n1->uSubType = 1;
                n0->pLeft = NULL; n0->pRight = NULL;   // two-node walk (n0 -> n1)
                n1->pLeft = NULL; n1->pRight = NULL;
                e0->pHead = n0;
                comp->behaviorTick[1] = 0x0041ecf0u;   // ResetControlState tick
                break;
        default: for (int b = 0; b < 8; ++b) buckets[b] = (uint32_t)(uintptr_t)e0;
                n0->uSubType = 1;                  // pLeft/pRight subtree free loop
                n1->uSubType = 1; n2->uSubType = 1;
                n1->pLeft = NULL; n1->pRight = NULL;
                n2->pLeft = NULL; n2->pRight = NULL;
                n0->pNext = NULL;
                e0->pHead = n0;
                break;
    }

    st.call<Fn>(comp);
    st.ret((void *)map->pFreePacketHead);          // st.buf node pointers (fixed addrs)
    st.ret(e0->uLastReceiveTick);
    st.ret(e0->pHead);                             // NULL after the free loop
    st.ret(e0->bLocked);
    st.ret(e0->pReadCursor);
    st.ret(comp->i43c);                            // DEC-if-nonzero counter
    st.ret(*(int32_t *)((uint8_t *)comp + 0x440));
    st.ret(*(uint32_t *)&comp->unk590);
    st.ret(comp->unk444);                          // != 0 only on the tick-call arm
}

// ---------------------------------------------------------------------------
// 136f batch-2 chunk 3 (session 377): the last three blind gates -
// 0x00420280 (quant table free), 0x00421f50 (bitmap surface reload) and
// 0x00422af0 (D3DApp_Pause). Asm of all three read FULL this session (pack
// dumps), imports resolved via objdump -p original/strat.exe.
// ---------------------------------------------------------------------------

// CQuantizationTable_Free (0x00420280, thiscall ECX=table, RET 0): TEST [ECX]
// (00420280-84), PUSH + CALL Mem_Free 0x00523220 (00420287) + ADD ESP,4. NO store
// back: this->pTable keeps the dangling value (no MOV in the asm). Heap block via
// ST_MQ_MALLOC (0x005230f0); the free itself hands it back. 4 cases = 4 heap
// case-sides (Q52 headroom).
RE_SELFTEST(0x00420280, "CQuantizationTable_Free", 4)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap block (Q52)
    uint8_t *tbl = (uint8_t *)st.buf(0, 8);       // +0x00 pTable, +0x04 shift
    if (st.index % 2 == 0) {
        *(void **)tbl = NULL;                     // 00420284 JZ: no free at all
        st.call<Fn>(tbl);
    } else {
        void *p = ST_MQ_MALLOC(0x10);
        st.ret(p != NULL);                        // bool: heap value not raw
        *(void **)tbl = p;
        st.call<Fn>(tbl);                         // body frees the block
    }
    *(void **)tbl = NULL;                         // heap ptr out of the compared buffer
}

// M145-3: the success legs need (a) a bitmap that LoadImageA can actually load
// and (b) a mock surface for DDrawUtil_CopyBitmapToSurface 0x00421fc0 (asm THIS
// session 00421fc0-004220f5, fastcall ECX=surf EDX=hbm, RET 0x10): after the
// hbm/surf guards it does surf->vt[+0x6c] Restore (PUSH obj / CALL, RET 4),
// CreateCompatibleDC(0) [00421fe6], SelectObject [00421ff2], GetObjectA 0x18
// [00422000], surf->vt[+0x58] GetSurfaceDesc(desc at E-0x6c, RET 8; the pre
// -writes desc+0x08=0x6c desc+0x0c=6 at 0042203a/42 stay on the success leg),
// surf->vt[+0x44] GetDC(&hDC at E-0xa0) - the result is ALSO the function's
// return value (0042207c/004220d5) - StretchBlt [004220b9] (real memDC, real
// DIB), surf->vt[+0x68] ReleaseDC (E-0x88), DeleteDC (E-0x9c). The GDI legs are
// pure-memory with the real DIB + the stub DC, so both sides match. The bitmap
// comes from LoadImageA LEG 1 itself: the harness child IS the 1998 strat.exe
// (tools/test/selftest.ps1:35-40 starts build\\selftest\\strat.exe), and its
// .rsrc holds RT_BITMAP entries named e.g. "ARROW" (the 1998 res/strat.rc line
// 14 `ARROW BITMAP "bitmap/ARROW.bmp"` seen THIS session), which
// GetModuleHandleA(0) + name finds. The vtable stubs are STDCALL with the
// pushed args (1 push -> RET 4, 2 pushes -> RET 8; the exact st_cursor.cpp:78
// Stub_cRel convention - a MinGW thiscall stub takes ECX and pops nothing, so
// the 1998 PUSH'ed pointer becomes its return address: that mis-ABI was what
// faulted the FIRST run of these arms at IP 0).
static uint32_t g_st1453_surfCalls;
static uint32_t __attribute__((stdcall)) st1453_restore_stub(void *o)
{ (void)o; g_st1453_surfCalls++; return 0; }
static uint32_t __attribute__((stdcall)) st1453_gsd_stub(void *o, void *pDesc)
{ (void)o; (void)pDesc; g_st1453_surfCalls++; return 0; }  // desc cells pre-set by 1998
static uint32_t __attribute__((stdcall)) st1453_getdc_stub(void *o, void *ppDC)
{
    g_st1453_surfCalls++;
    uint32_t hr = *(const uint32_t *)((const uint8_t *)o + 0x2c);   // pinned hr (00422080 JNZ)
    if (hr == 0) {
        HDC dc = CreateCompatibleDC(NULL);
        HBITMAP b = CreateBitmap(8, 8, 1, 8, NULL);
        if (b) SelectObject(dc, b);
        *(HDC *)ppDC = dc;                     // StretchBlt dest: a real memDC
    }
    return hr;
}
static uint32_t __attribute__((stdcall)) st1453_releasedc_stub(void *o, void *h)
{ (void)o; (void)h; g_st1453_surfCalls++; return 0; }
// vtable +0x08 Release (PUSH obj / CALL [ECX+8], RET 4) for the fake backbuffer
// used by the App_Shutdown teardown arm (0x00421670's leg at 004216ff-00421703).
static uint32_t __attribute__((stdcall)) st1453_srelease_stub(void *o)
{ (void)o; g_st1453_surfCalls++; return 1; }

// DDrawUtil_ReLoadBitmapSurface (0x00421f50, __fastcall ECX=surf, EDX=name, RET 8):
// LoadImageA(GetModuleHandleA(0), name, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION=0x2000)
// - the caller PUSHes 5 of the 6 args (0x2000,0,0,0,EDI) then PUSHes 0 for
// GetModuleHandleA [0x0060056c] and the return fills arg1 before CALL EBX=[0x006006fc]
// = LoadImageA (00421f54-73); on NULL retry with hInst=NULL and
// LR_LOADFROMFILE|LR_CREATEDIBSECTION=0x2010 (00421f7b-87); both NULL -> return
// 0x80004005 (00421f8d). M145-3: cases 0-3 keep the E_FAIL arms; cases 4/5/7
// make LoadImageA LEG 1 succeed on the exe's own RT_BITMAP "ARROW" (the
// harness child is the 1998 strat.exe - tools/test/selftest.ps1:35-40) and run
// the success path (0x00421fc0 on the mock surface + DeleteObject [0x006004f0]):
// st.ret = the pinned GetDC hr (0 = the StretchBlt+ReleaseDC leg ran, 11 = it
// was skipped) and the surface-call counter; case 6 = loaded hbm but ECX = 0
// (the hbm/surf guard of 0x00421fc0 at 00421fd6 -> its E_FAIL exit 004220e6;
// the caller's DeleteObject [0x006004f0] still releases the loaded bitmap).
RE_SELFTEST(0x00421f50, "DDrawUtil_ReLoadBitmapSurface", 8)
{
    typedef HRESULT (__attribute__((fastcall)) *Fn)(void *, const char *);
    g_st1453_surfCalls = 0;
    switch (st.index % 8) {
        case 0: st.ret(st.call<Fn>((void *)NULL, "st_missing_00421f50.bmp")); break;
        case 1: st.ret(st.call<Fn>((void *)NULL, "st_missing_00421f50"));     break;
        case 2: st.ret(st.call<Fn>((void *)NULL, (const char *)NULL));        break;
        case 3: st.ret(st.call<Fn>((void *)NULL, ".")); break; // LOADFROMFILE: "." dir
        case 6:
            st.ret(st.call<Fn>((void *)NULL, "ARROW"));   // hbm OK, surf NULL -> fc0 guard
            st.ret(g_st1453_surfCalls);
            break;
        default: {                       // 4,5,7: the success legs
            uint8_t *obj = (uint8_t *)st.buf(3, 0x30);
            uint8_t *vtbl = (uint8_t *)st.buf(4, 0x80);
            st.fill(obj, 0x30); st.fill(vtbl, 0x80);
            *(uint32_t *)(vtbl + 0x44) = (uint32_t)(uintptr_t)&st1453_getdc_stub;
            *(uint32_t *)(vtbl + 0x58) = (uint32_t)(uintptr_t)&st1453_gsd_stub;
            *(uint32_t *)(vtbl + 0x68) = (uint32_t)(uintptr_t)&st1453_releasedc_stub;
            *(uint32_t *)(vtbl + 0x6c) = (uint32_t)(uintptr_t)&st1453_restore_stub;
            *(const void **)obj = vtbl;
            *(uint32_t *)(obj + 0x2c) = (st.index % 8 == 5) ? 11u : 0u;  // pinned GetDC hr
            st.ret(st.call<Fn>(obj, "ARROW"));
            st.ret(g_st1453_surfCalls);
            break;
        }
    }
}

// Fake ddraw objects for D3DApp_Pause. The original calls are C-style lpVtbl:
// side A pushes (obj,0,0,0x100,entries) and CALLs [obj_vtbl+0x10]/[+0x18] with NO
// caller cleanup (00422bae/00422b4b), the Flip site PUSHes only obj before CALL
// [EDX+0x28] (00422c35-36) -> the stubs stdcall-clean their args (RET 0x14/0x4).
// objdump of the built D3DApp_Pause (this session): side B stores the SAME 5 frame
// args, calls *0x10/*0x18 and undoes the callee pop with `sub $0x14` (6d2e6b54-7a),
// and 1 frame arg + `sub $0x4` at the flip site (6d2e6bf8-6d2e6bfe) - so the same
// stdcall stubs serve both sides. The hr returned comes from the fake object, which
// the case body pins (st.buf is identical on both sides).
static uint32_t __attribute__((stdcall)) st136f_getpal_stub(void *obj, uint32_t a0,
    uint32_t a1, uint32_t n, void *pe)
{
    (void)a0; (void)a1; (void)n; (void)pe;
    return *(const uint32_t *)((const uint8_t *)obj + 4);      // GetEntries hr
}
static uint32_t __attribute__((stdcall)) st136f_setpal_stub(void *obj, uint32_t a0,
    uint32_t a1, uint32_t n, void *pe)
{
    (void)a0; (void)a1; (void)n; (void)pe;
    return *(const uint32_t *)((const uint8_t *)obj + 8);      // SetEntries hr
}
static uint32_t __attribute__((stdcall)) st136f_flip_stub(void *obj)
{
    return *(const uint32_t *)((const uint8_t *)obj + 4);      // FlipToGDISurface hr
}

// D3DApp_Pause (0x00422af0, __fastcall ECX=pause int, RET 0):
//  g_D3DAppPauseCount != 0: pause!=0 -> INC,return 1 (00422b01); pause==0 -> DEC,
//   still != 0 -> return 1 (00422b15), else fall through.
//  g_D3DAppIsPaused = pause always on the fall-through (00422b1d).
//  pause==0: 5fe364 && 5fd268 -> palette SET at +0x18 hr=00422b50; err -> ErrorToString
//   (0x00422d60, ECX-arg) + Strat_ReportError (0x00429470: wvsprintfA [0x60072c],
//   lstrcatA [0x600550], strcpy 0x5fd160 - NO MessageBox/Sleep, safe), else
//   D3DApp_InitDirtyRects (0x00428fc0: SetRect [0x600730] x2 from g_5fe378/5fe37c,
//   deterministic, original asm both sides) and return 1.
//  pause!=0: 5fe364 -> GetEntries slot +0x10, then memcpy 0x5fcba8->0x5fc788 of
//   0xec dwords (00422be3-bf2) and SetEntries with 0x5fc760; then 5fe228 && 5fe224 ->
//   flip slot +0x28; DrawMenuBar [0x600740] + RedrawWindow [0x60073c] on
//   g_D3DAppHwnd (0 here - user32 just returns FALSE); return 1.
// 12 arms pin every gate; all palette/flip hr values come from the fake objects.
RE_SELFTEST(0x00422af0, "D3DApp_Pause", 12)
{
    typedef int (__attribute__((fastcall)) *Fn)(int);
    int arm = (int)(st.index % 12);

    // fake palette: obj [+0] vtbl->slot1, [+4] getHr, [+8] setHr
    uint8_t *pal = (uint8_t *)st.buf(0, 0x10);
    uint8_t *palVtbl = (uint8_t *)st.buf(1, 0x1c);
    *(uint32_t *)(palVtbl + 0x10) = (uint32_t)(uintptr_t)&st136f_getpal_stub;
    *(uint32_t *)(palVtbl + 0x18) = (uint32_t)(uintptr_t)&st136f_setpal_stub;
    *(void **)pal = palVtbl;
    *(uint32_t *)(pal + 4) = (arm == 6) ? 1u : 0u;
    *(uint32_t *)(pal + 8) = (arm == 7 || arm == 10) ? 1u : 0u;
    // fake flip object: [+0] vtbl->slot3, [+4] flipHr
    uint8_t *flip = (uint8_t *)st.buf(2, 8);
    uint8_t *flipVtbl = (uint8_t *)st.buf(3, 0x2c);
    *(uint32_t *)(flipVtbl + 0x28) = (uint32_t)(uintptr_t)&st136f_flip_stub;
    *(void **)flip = flipVtbl;
    *(uint32_t *)(flip + 4) = (arm == 8) ? 1u : 0u;

    bool palleted = (arm >= 6);                    // 5fd268 gate
    bool inited5fe364 = palleted || arm == 5;      // 5fe364 gate
    g_D3DAppPauseCount = (arm <= 1) ? 3 : (arm == 2 ? 1 : 0);
    g_unk_5fe364 = inited5fe364 ? 1 : 0;
    g_IsPalettizedMode = palleted ? (int32_t)st.range(1, 5) : 0;
    g_pDDPalette_574984 = palleted ? (IDirectDrawPalette *)pal : NULL;
    g_IsPrimaryDDraw_5fe228 = (arm == 8 || arm == 9) ? 1 : 0;
    g_pSfcFactory_5fe224 = (arm == 8 || arm == 9) ? flip : NULL;
    g_D3DAppHwnd = NULL;                           // DrawMenuBar/RedrawWindow -> FALSE
    g_DDResult = 0;
    g_5fe378 = (int32_t)st.range(0, 0x400);        // InitDirtyRects SetRect inputs
    g_5fe37c = (int32_t)st.range(0, 0x400);

    int pause;
    switch (arm) {
        case 0:  pause = 1; break;                        // INC arm
        case 1:  pause = 0; break;                        // DEC to 3 != 0
        case 2:  pause = 0; break;                        // DEC to 0 -> fall through
        case 3:  case 10: case 11: pause = 0; break;
        default: pause = 1; break;                        // arms 4..9
    }

    st.ret(st.call<Fn>(pause));
    st.ret(g_D3DAppPauseCount);
    st.ret(g_DDResult);
    st.ret(g_D3DAppIsPaused);
}

// ===========================================================================
// Session 378, milestone 136g chunk (8 of 13): the d3dapp.cpp teardown/style/
// dtor block 0x00425b00..0x00427450. All target asm is the session pack's
// asm.py dump (00425b00..00427450); callee facts from fn.py decomp, one asm
// slice of decomp/strat_all.asm (lines 314586-314618) and Ghidra read_memory,
// all THIS session.
// objdump -h original/strat.exe THIS session: .rdata 0x0053b000+0x3b66,
// .data 0x0053f000+0x34c00 -> the "CFD" path string 0x00545564 (read_memory:
// 43 46 44 00 = "CFD\0") sits in WRITABLE .data, so the Teardown body may
// rewrite it (harness .data reset keeps both sides equal).
// MinGW ddraw.h:1170-1212 (read THIS session): DDBLTFX.dwFillColor is at
// struct offset +0x50 == the original store [ESP+0x54] with bltfx at
// [ESP+0x4] (00425b1e c744240464 / 00425b26 c744245400, pack asm) -> the
// rebuild's DDBLTFX field offsets match the exe.

// Fake DDraw surface: vtable slot 5 (+0x14, the CALL [ECX+0x14] sites of
// App_Shutdown 00425b50/00425b94, Stratosphere_ClearScreenBuffers
// 00426833/00426877, Stratosphere_TeardownGameSubsystems 004270ae/004270cf;
// FlipOrBlitPrimarySurface 0x0050af80 also enters at [obj+0x14], 6 stdcall
// args). The stub RECORDS every argument into the fake object (st.buf is
// compared between the sides) and returns the hr pinned at obj+0x08; the
// sentinel 0xDEAD0001 fails the first 2 calls and succeeds from the 3rd, so
// the DEC/TEST/JG retry loops leave a real differential count at obj+0x10.
static uint32_t __attribute__((stdcall)) st136g_blt_stub(void *obj, void *dstRect,
    void *srcSurf, void *srcRect, uint32_t flags, void *bltfx)
{
    uint32_t *o = (uint32_t *)obj;
    uint32_t hr = o[2];                                   // +0x08 pinned hr
    o[4]++;                                               // +0x10 call count
    o[5] = flags;                                         // +0x14
    o[6] = (dstRect == (void *)(uintptr_t)0x005b9e60);    // +0x18 g_pScreenRect const
    o[7] = bltfx ? *(const uint32_t *)bltfx : 0u;         // +0x1c DDBLTFX.dwSize
    o[8] = bltfx ? *(const uint32_t *)((const char *)bltfx + 0x50) : 0u; // +0x20 dwFillColor
    o[9] = (srcSurf == NULL) && (srcRect == NULL);        // +0x24
    if (hr == 0xDEAD0001u) hr = (o[4] < 3u) ? 0x8876abcdu : 0u;
    return hr;
}

// The DLL copy of D3D_Present (0x00425530 IS rebuilt: d3dapp.cpp:12344 wraps
// D3D_PresentBody in TextureRestore_PresentBegin/End, texture_restore.cpp:
// 417-451 read THIS session) probes the display surfaces with IsLost (vtable
// +0x60) and Restore (+0x6c); MinGW ddraw.h:2222/2225 declare BOTH as
// `STDMETHOD(x)(THIS)` -> one pushed pointer, callee pops 4 (a wrong pop
// jumped side B into the a5 stack pattern in the first run THIS session).
// DD_OK -> "not lost" closes the whole present-log/restore-pass state machine
// (its g_trace gate is also 0 without the env var).
static uint32_t __attribute__((stdcall)) st136g_islost_stub(void *obj)
{ (void)obj; return 0u; }
static uint32_t __attribute__((stdcall)) st136g_restore_stub(void *obj)
{ (void)obj; return 0u; }

// Build the fake surface + vtable in st.buf slots s (object, >=0x28 bytes) and
// v (vtable, 0x80 = slots up to +0x7c); pins the returned hr at obj+0x08.
static uint8_t *st136g_surface(re_st_ctx &st, int s, int v, uint32_t hr)
{
    uint8_t *obj = (uint8_t *)st.buf(s, 0x30);
    uint8_t *vtbl = (uint8_t *)st.buf(v, 0x80);
    *(uint32_t *)(vtbl + 0x14) = (uint32_t)(uintptr_t)&st136g_blt_stub;
    *(uint32_t *)(vtbl + 0x60) = (uint32_t)(uintptr_t)&st136g_islost_stub;
    *(uint32_t *)(vtbl + 0x6c) = (uint32_t)(uintptr_t)&st136g_restore_stub;
    *(const void **)obj = vtbl;
    *(uint32_t *)(obj + 0x08) = hr;
    return obj;
}

// App_Shutdown (0x00425b00, __cdecl(void), pack asm 00425b00..00425caf THIS
// session: MOV EAX,[0x00574998]; SUB ESP,0x64; TEST EAX,EAX; JNZ 0x00425cac ->
// POP ESI path absent, ADD ESP,0x64; RET 00425caf). M145-3: the teardown IS
// armable, and it is exactly the 6-case all-NULL arm of
// Explore_ShutdownGameWorld (st_explore.cpp:2187-2231: "the harness compares
// the whole .data/.bss, every store of the 1998 teardown is a differential
// check") wrapped one level up: the function under test is App_Shutdown's own
// body, and EVERY callee it reaches from here is an RE_FUNC macro
// (d3dapp.cpp:14505-14512) - the original side runs the 1998 bytes and the
// rebuilt side calls the same 1998 bytes through the macros, so what the
// differential compares is this wrapper's control flow, frame and RET, while
// the teardown's own stores are identical 1998-side writes on both sides.
// The two modal hazards stay closed by state, not by skipping: 0x004289e0
// returns 1 because [0x005fd260] (destroy callback) is NULL (asm THIS session
// 004289e0-a7), so D3DApp_Destroy 0x00422ca0 reaches `MOV EAX,1` at 00422d51
// (all six Release legs are CMP-guarded and its unconditional tail CALL
// 0x00425860/0x004258c0 returns through their [0x00574be0]=0 gate, asm THIS
// session 0042586a-6c) - the FatalErrorBox leg 00425c87 NEVER runs; and
// PostQuitMessage(0) only queues a message (the harness drives calls, not a
// message loop). The inline Blt triple 00425b4a-9e runs on the st136g fake
// surface (sentinel hr 0xDEAD0001 -> recorded Blt count 4 at obj+0x10), whose
// vtable gains +0x08 Release so the D3DApp_Destroy Release at 00421700
// completes and NULLs [0x005fe230] (observable via st.ret). Heap teardown
// stays out: stats/sound/cursor/net globals pinned 0 like the 0x004acac0 arm.
RE_SELFTEST(0x00425b00, "App_Shutdown", 24)
{
    typedef void (*Fn)(void);
    st.ignore(0x0056f920, 0x400);                 // SmartHeap control (Q52)
    if (st.index % 2) {                           // early-return gate arms kept
        g_AppShouldExit = (int32_t)st.range(1, 0x7ffffffe);   // 00425b08 TEST -> JNZ
        st.call<Fn>();
        st.ret(g_AppShouldExit);                  // early return writes nothing
        return;
    }
    // full teardown arm:
    g_AppShouldExit = 0;                          // 0x00574998 guard passes
    uint8_t *surf = st136g_surface(st, 0, 1, 0xDEAD0001u);
    uint8_t *vtbl = *(uint8_t **)surf;            // re-deriving via st.buf(1,..) would
                                                  // re-ZERO the slot (each request zeroes)
    *(uint32_t *)(vtbl + 0x08) =
        (uint32_t)(uintptr_t)&st1453_srelease_stub;   // D3DApp_Destroy Release leg
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)surf;
    g_pSoftwareCursorManager = NULL;              // 00425860/004258c0 gates, cursor
    g_NetSession_574644 = NULL;                   // 0041ce00 fastcall ECX=&global
    g_hBlackBackdropWnd = NULL;                   // 0x00428930 guard
    g_pD3DApp_5b89c0 = NULL;
    *(volatile uint32_t *)(uintptr_t)0x005bc4a8 = 0;   // stats block guard
    *(volatile uint32_t *)(uintptr_t)0x005b78c8 = 0;   // sound block guard
    *(volatile uint32_t *)(uintptr_t)0x005fd260 = 0;   // destroy cb -> 0x004289e0 = 1
    *(volatile uint32_t *)(uintptr_t)0x005fd264 = 0;
    *(volatile uint32_t *)(uintptr_t)0x005fc738 = 0;
    *(volatile uint32_t *)(uintptr_t)0x005fe364 = 0;   // D3DApp_Destroy inner gate
    *(volatile uint32_t *)(uintptr_t)0x005fe22c = 0;   // D3D_Present 1998 gate -> 8 loops
    *(volatile uint32_t *)(uintptr_t)0x00574be8 = 0;   // screensaver SPI pvParam
    *(volatile uint32_t *)(uintptr_t)0x00574bec = 0;   // g_hKeyboardHook: Unhook(0) fails
    g_pCursorSpriteDefault_5b78d4 = NULL;              // SoftwareCursor_Destroy legs
    g_pCursorSpriteStyle1_5bbe60 = NULL;
    g_pCursorSpriteStyle2_5b89c4 = NULL;
    g_pCursorSpriteStyle3_5b7cf4 = NULL;
    st.call<Fn>();
    st.ret(g_AppShouldExit);                      // 1 = teardown ran to 00425c8f
    st.ret(*(uint32_t *)(surf + 0x10));           // recorded Blt count (3 + 1)
    st.ret(*(uint32_t *)(uintptr_t)0x005fe230 == 0);  // NULLed by the destroy Release
}

// RE_SELFTEST_SKIP(0x00425cb0): Stratosphere_FatalErrorBox - the body (pack asm
// 00425cb0..00425d73 THIS session) has NO branch around the modal
// CALL [0x006006c8] MessageBoxA at 00425d37 (between wvsprintfA [0x0060072c]
// and lstrcatA [0x00600550] formatting and the two gated CALL [0x006006b0]
// SetWindowPos arms on *[0x005749b8]+0xee4): every case would block the
// self-test child forever. D3DApp_Pause 1/0 (00425ce4/00425d67) is already
// gated at 0x00422af0 above.

// D3DApp_ApplyWindowStyle (0x00426000, __fastcall ECX=pCfg, RET 0; pack asm
// 00426000..0042609b THIS session). Gate g_hWnd 0x00574990 (00426008 JZ
// 00426098); style: g_FullscreenFlag 0x00544e8c != 0 -> 0x90000000 (0042601a),
// else NEG/SBB/AND 0x80000000 + ADD 0x10000000 (00426027-31) ->
// WS_POPUP|WS_VISIBLE when g_DWord_544ea8 != 0 else WS_VISIBLE; size from
// cfg+0x04/cfg+0x08 (00426037/0042603a); SetRect [0x00600730],
// AdjustWindowRectEx [0x00600788], SetWindowLongA(GWL_STYLE=-0x10) [0x006006c0],
// SetWindowPos(HWND_TOPMOST=-1, SWP_NOZORDER=4) [0x006006b0]. M145-3 arms the
// USER32 legs for real WITHOUT a visible popup: the window is created with
// HWND_MESSAGE as parent - a message-only window can NEVER be shown (MSDN:
// always invisible, no taskbar/alt-tab entry), so the WS_VISIBLE bit every
// style value here carries paints nothing on the owner's desktop, while
// GetWindowLongA(GWL_STYLE) reads back exactly what SetWindowLongA wrote
// (0x90000000 for arms 1/2/4, 0x10000000 for arm 3, 0 when no API ran) - a
// no-op body can no longer pass. The bogus 0x0000abcd arms stay as the
// "APIs fail inside user32, no write" comparison. The handle is process-local:
// g_hWnd is reset to NULL before the buffers are compared (st_observer.cpp:
// 267 rule). GetWindowRect values are compared too (same API both sides).
RE_SELFTEST(0x00426000, "D3DApp_ApplyWindowStyle", 40)
{
    typedef void (__attribute__((fastcall)) *Fn)(void *);
    void *cfg = st.buf(0, 0x10);
    st.fill(cfg, 0x10);                                   // cfg+0x04/+0x08 = w/h
    uint32_t arm = st.index % 5;
    HWND hMsg = CreateWindowExA(0, "STATIC", NULL, 0, 0, 0, 0, 0,
                                HWND_MESSAGE, NULL, NULL, NULL);
    if (arm == 0) {
        g_hWnd = NULL;                                    // gate 00426008 -> RET
    } else if (arm == 1) {
        g_hWnd = (HWND)(uintptr_t)0x0000abcd;             // APIs fail, tag-checked
    } else if (hMsg == NULL) {
        g_hWnd = (HWND)(uintptr_t)0x0000abcd;             // no window station: degrade
    } else {
        g_hWnd = hMsg;                                    // REAL invisible window
    }
    g_FullscreenFlag = (arm == 1 || arm == 2) ? 1 : 0;    // 00426016 -> ESI 0x90000000
    g_DWord_544ea8 = (arm == 4) ? (int32_t)st.range(1, 0x4000) : 0;  // 00426027 NEG/CF
    st.call<Fn>(cfg);
    LONG styleRd = GetWindowLongA(g_hWnd, -0x10);         // GWL_STYLE read-back
    st.ret(styleRd);
    RECT rc = {0, 0, 0, 0};                     // init: a failed GetWindowRect must not
                                                // leave st.ret reading uninitialised stack
    GetWindowRect(g_hWnd, &rc);
    st.ret(rc.left); st.ret(rc.top); st.ret(rc.right); st.ret(rc.bottom);
    if (g_hWnd != NULL) DestroyWindow(g_hWnd);
    g_hWnd = NULL;
}

// Stratosphere_ClearScreenBuffers (0x004267f0, __cdecl(void); pack asm
// 004267f0..00426887 THIS session). g_pBackBuffer_5fe230 gate at 004267f5;
// bltfx at [ESP+0x4]: dwSize 0x64 (00426801), dwFillColor 0 (00426809);
// three MOV ESI,8 retry loops (DEC/TEST/JG): Blt fill (flags 0x1000400 =
// DDBLT_COLORFILL|DDBLT_WAIT, dst = 0x005b9e60, src/clip NULL) at 00426833,
// CALL 0x00425530 D3D_Present(ECX=1) at 00426849, Blt again at 00426877.
// D3D_Present fn.py THIS session: g_574be0==0 and g_pPrimarySurface_5fe22c
// (0x005fe22c)==NULL -> straight `return 0`, so the middle loop always runs
// exactly 8 times (no fault, no heap). g_pBackBuffer_5fe230 is RE-READ at
// every retry (00426818/0042685c). Expected Blt counts: arm0 0 (gate),
// arm1 16 (both loops exhaust), arm2 2 (immediate success both loops),
// arm3 4 (fail twice, succeed at call 3).
RE_SELFTEST(0x004267f0, "Stratosphere_ClearScreenBuffers", 40)
{
    typedef void (*Fn)(void);
    uint32_t arm = st.range(0, 3);
    uint32_t hr = (arm == 1) ? 0x8876abcdu : (arm == 3 ? 0xDEAD0001u : 0u);
    uint8_t *surf = (arm == 0) ? NULL : st136g_surface(st, 0, 1, hr);
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(void *)surf;   // gate 004267f8
    g_pPrimarySurface_5fe22c = NULL;                  // D3D_Present -> return 0
    st.call<Fn>();
    st.ret(surf ? ((uint32_t *)surf)[4] : 0u);        // +0x10 recorded Blt call count
}

// RE_SELFTEST_SKIP(0x00427080): Stratosphere_TeardownGameSubsystems - the
// attempt THIS session (fake back buffer - the entry Blt at 004270ae has NO
// NULL check, MOV ECX,[EAX] at 004270a5 faults on NULL; fake primary for
// FlipOrBlitPrimarySurface 0x0050af80 slot +0x14; "CFD" path string
// 0x00545564 -> "ZFD"; zeroed string tables at 0x005b7cf0/0x005bb550/
// 0x005b7e3c/0x005ba2e8) KILLED the child: "selftest: no result after 10
// minutes, killed ... the test running then: 00427080". Root cause not
// bisected, but the body chains RemoveDirectoryRecursive 0x00501ec0 (fn.py
// THIS session: RemoveDirectoryA via thunk 0x0052a080, then a
// _findfirst/_findnext/_findclose loop through thunks 0x00529bf0/0x00529d20/
// 0x00529e40 in the exe's CRT region - the Q51 hazard: the selftest child
// never runs the CRT start-up) plus 30+ original callee teardowns; the rest
// were verified gate-closed at boot-zero THIS session (g_GameStats_5bc4a8
// 004270d2, g_SoundMgr_5b78c8 004270f7, page head 0x005b7bd8 for 0x004f20d0,
// FreeStringTableResource 0x004f2370 "CMP [EBP],0; JZ 0x004f23be" frees
// nothing (asm decomp/strat_all.asm lines 314586-314618),
// CDaveArchive_FreeAllLoadedChunks 0x004fe570 returns on [this+0xe0]==0,
// the six scalar-dtor gates 0042733b..004273ba, SoftwareCursor_Destroy
// 0x00428320, CDaveArchive_CloseGlobalFile 0x004fd500 with boot-0 handle
// 0x005efa34, DestroyWindow [0x006006cc] with g_pD3DApp_5b89c0 = 0). Needs
// in-game A/B (or the Q51 CRT bring-up option), not a headless test.

// CFontManager_ScalarDeletingDtor (0x004273f0, thiscall ECX=this, byte
// delete-flag at E+0x4, RET 4 at 0042740b; pack asm 004273f0..0042740b THIS
// session): CALL 0x004ff100 CFontManager_Destruct; TEST byte [ESP+8],1 ->
// PUSH this; CALL 0x00523220 (Mem_Free); ADD ESP,4; MOV EAX,ESI (=this).
// CFontManager_Destruct (fn.py 0x004ff100 THIS session): 0x18 entries 0x88
// apart from this+0x14; each stores 0 at ESI-8 (004ff10d), frees ESI-4 and
// vtable-slot-2-dtors [ESI] only when non-NULL. The Ghidra C's `+ 0x88` is
// int** arithmetic: asm.py THIS session shows the true stride at 004ff131
// `ADD ESI,0x220` -> the walk reaches this+0x14+0x17*0x220+0x10 = this+0x3054.
// arm1 passes flag 1 on a ST_MQ_MALLOC
// object so the delete arm frees a real SmartHeap block; the realloc-probe
// equality proves the free ran (Q52: keep the heap arms few, st.ignore the
// control block). arms 0/2/3 (flag 0, 0x100, 2) take the no-free path on an
// st.buf object whose zero stores are compared between the sides.
RE_SELFTEST(0x004273f0, "CFontManager_ScalarDeletingDtor", 16)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    uint32_t arm = st.range(0, 3);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    void *obj;
    uint32_t flag;
    if (arm == 1) {
        obj = ST_MQ_MALLOC(0x3400);                   // stride 0x220, reaches +0x3054
        if (!obj) { st.ret(0); return; }              // harness VA exhaustion (Q52)
        memset(obj, 0, 0x3400);
        flag = 1u;                                    // TEST byte &1 -> Mem_Free
    } else {
        obj = st.buf(0, 0x3400);                      // zeroed, compared after
        flag = (arm == 2) ? 0x100u : (arm == 0 ? 0u : 2u);   // &1 == 0 -> no free
    }
    void *r = st.call<Fn>(obj, flag);
    st.ret(r == obj);                                 // 00427408 MOV EAX,ESI
    if (arm == 1) {
        void *p = ST_MQ_MALLOC(0x3400);
        st.ret(p == obj);                             // free + same-size realloc reuse
        ST_MQ_FREE(p);
    }
}

// CTacticalMapScreen_ScalarDeletingDtor (0x00427410; pack asm 00427410..
// 0042742b THIS session, same 5-instruction shape as 0x004273f0 but CALL
// 0x0050c3b0). CTacticalMapScreen_Destruct (fn.py 0x0050c3b0 THIS session):
// base part Tooltip_DestroyHover (global 0x005ef324: boot 0 -> free skipped, writes
// 0 - .data compare covers it), then frees/vtable-dtors only for non-NULL
// fields (all NULL on a zeroed object; it reads up to this+0x3bc), then
// thunk 0x005038f0 and FUN_0x00502f30 x7 on sub-objects (fn.py 0x00502f30:
// vtable-dtor only when [obj]!=0, else zero stores at [0..0x38]) -> a zeroed
// 0x800-byte object is safe.
RE_SELFTEST(0x00427410, "CTacticalMapScreen_ScalarDeletingDtor", 16)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    uint32_t arm = st.range(0, 3);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    void *obj;
    uint32_t flag;
    if (arm == 1) {
        obj = ST_MQ_MALLOC(0x800);                    // reads up to this+0x3bc
        if (!obj) { st.ret(0); return; }
        memset(obj, 0, 0x800);
        flag = 1u;
    } else {
        obj = st.buf(0, 0x800);
        flag = (arm == 2) ? 0x100u : (arm == 0 ? 0u : 2u);
    }
    void *r = st.call<Fn>(obj, flag);
    st.ret(r == obj);                                 // 00427428 MOV EAX,ESI
    if (arm == 1) {
        void *p = ST_MQ_MALLOC(0x800);
        st.ret(p == obj);
        ST_MQ_FREE(p);
    }
}

// CTextInputBuffer_ScalarDeletingDtor (0x00427450; pack asm 00427450..
// 0042746b THIS session, same shape, CALL 0x004e3f10). CTextInputBuffer_dtor
// (fn.py 0x004e3f10 THIS session): stores vtable g_CTextInputBuffer_Vtable at [this]
// (the 0x0053d748 dword lands in .rdata - read-only, matches the section map
// above), then frees [this+0x18] only when non-NULL -> a zeroed object gets
// exactly one store, compared in st.buf.
RE_SELFTEST(0x00427450, "CTextInputBuffer_ScalarDeletingDtor", 16)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    uint32_t arm = st.range(0, 3);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    void *obj;
    uint32_t flag;
    if (arm == 1) {
        obj = ST_MQ_MALLOC(0x40);
        if (!obj) { st.ret(0); return; }
        memset(obj, 0, 0x40);
        flag = 1u;
    } else {
        obj = st.buf(0, 0x40);
        flag = (arm == 2) ? 0x100u : (arm == 0 ? 0u : 2u);
    }
    void *r = st.call<Fn>(obj, flag);
    st.ret(r == obj);                                 // 00427468 MOV EAX,ESI
    if (arm == 1) {
        void *p = ST_MQ_MALLOC(0x40);
        st.ret(p == obj);
        ST_MQ_FREE(p);
    }
}

// ===========================================================================
// Session 379 (136g chunk 2, FINAL): d3dapp.cpp 0x00427470..0x00429060.
// Target asm from the context pack (THIS session); 0x004fec50 read with fn.py
// THIS session. The IAT calls run identical real user32/kernel32 stubs on
// both sides (the self-test installs no hooks; st_d3dapp.cpp:3172 ST_MQ_*
// are the SmartHeap malloc/free VAs).
// ===========================================================================

// CDirtyRectTracker_ScalarDeletingDtor (0x00427470; pack asm THIS session:
// PUSH ESI; MOV ESI,ECX; CALL 0x004fec50 (thiscall, ECX lives through the
// push); TEST byte [E+4],1 / JZ; heap arm PUSH ESI, CALL 0x00523220, ADD
// ESP,4; MOV EAX,ESI; POP ESI; RET 4).
// CDirtyRectTracker_Destruct 0x004fec50 (fn.py THIS session; rebuilt twin at
// font.cpp:889): thiscall ECX; page guard = the byte global 0x005b7bd4
// (g_nDrawPage_5b7bd4, globals.h:2939); frees non-NULL entries of the RECT*
// arrays [this+8] then [this+0xc] per page (TEST/JZ per entry, slot zeroed),
// then frees+NULLs [this+0xc], [this+8], [this+4] each behind TEST/JZ.
// Layout font.cpp:853-873: +0 maxRects, +4 counts, +8 srcRects, +0xc dstRects.
// Arms (0..7): 0-3 zeroed st.buf object, page 0, flags 0/2/0x100/0x102 (no
// free - bit0 never set on a st.buf block); 4-5 st.buf object with page byte
// 2 and ST_MQ arrays/entries (entry frees, array frees, the three NULL
// stores land in the compared buffer); 6-7 ST_MQ object + flag 1 (delete
// this_ptr, session-378 realloc-reuse probe). Q52: heap sides weighted 4/16.
RE_SELFTEST(0x00427470, "CDirtyRectTracker_ScalarDeletingDtor", 16)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *, uint32_t);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    uint32_t arm = st.range(0, 7);
    g_nDrawPage_5b7bd4 = 0;
    void *obj;
    uint32_t flag;
    if (arm >= 6) {
        obj = ST_MQ_MALLOC(0x10);
        if (!obj) { st.ret(0); return; }
        memset(obj, 0, 0x10);
        flag = (arm == 6) ? 1u : 0x101u;
    } else if (arm >= 4) {
        obj = st.buf(0, 0x10);                        // zeroed per side
        flag = (arm == 4) ? 0u : 2u;
        uint32_t *srcArr = (uint32_t *)ST_MQ_MALLOC(8);
        uint32_t *dstArr = (uint32_t *)ST_MQ_MALLOC(8);
        uint32_t *counts = (uint32_t *)ST_MQ_MALLOC(8);
        void *e0 = ST_MQ_MALLOC(0x20), *e1 = ST_MQ_MALLOC(0x20);
        if (!srcArr || !dstArr || !counts || !e0 || !e1) { st.ret(0); return; }
        srcArr[0] = (uint32_t)(uintptr_t)e0; srcArr[1] = 0;
        dstArr[0] = 0; dstArr[1] = (uint32_t)(uintptr_t)e1;
        counts[0] = counts[1] = 0;
        g_nDrawPage_5b7bd4 = 2;
        SLAB_D(obj, 0x04) = (uint32_t)(uintptr_t)counts;
        SLAB_D(obj, 0x08) = (uint32_t)(uintptr_t)srcArr;
        SLAB_D(obj, 0x0c) = (uint32_t)(uintptr_t)dstArr;
    } else {
        obj = st.buf(0, 0x10);                        // zeroed: all frees behind TEST/JZ
        flag = (arm == 0) ? 0u : (arm == 1 ? 2u : (arm == 2 ? 0x100u : 0x102u));
    }
    void *r = st.call<Fn>(obj, flag);
    st.ret(r == obj);                                 // 00427488 MOV EAX,ESI
    if (arm >= 6) {
        void *p = ST_MQ_MALLOC(0x10);
        st.ret(p == obj);
        ST_MQ_FREE(p);
    }
}

// SingleInstanceMutex_Release (0x004277d0; pack asm THIS session: MOV
// EAX,[0x00574bd8]; TEST/JZ; PUSH EAX, CALL [0x00600584] (CloseHandle); MOV
// [0x00574bd8],0; RET; __cdecl void, no args). Bogus handles: CloseHandle
// fails without side effects; the global zeroing is compared through .data
// and read back via st.ret.
RE_SELFTEST(0x004277d0, "SingleInstanceMutex_Release", 16)
{
    typedef void (__cdecl *Fn)(void);
    uint32_t arm = st.range(0, 2);
    g_hSingleInstanceMutex_574bd8 =
        (arm == 0) ? NULL
        : (arm == 1) ? (HANDLE)(uintptr_t)0x124u
                     : (HANDLE)(uintptr_t)0xFFFFFFFFu;   // current-process pseudo-handle
    st.call<Fn>();
    st.ret((uintptr_t)g_hSingleInstanceMutex_574bd8);
}

// KeyboardHook_UninstallSystemKeyBlocker (0x00428710; pack asm THIS session:
// PUSH 0, PUSH 0x574be8, PUSH 0, PUSH 0x61, CALL [0x00600774]
// (SystemParametersInfoA, SPI_SCREENSAVERRUNNING: no-op on modern Windows,
// the same fixed 4 args on both sides); MOV EAX,[0x00574bec]; TEST/JZ; PUSH
// EAX, CALL [0x00600764] (UnhookWindowsHookEx); MOV [0x00574bec],0;
// MOV EAX,1; RET; __cdecl, returns 1). Bogus HHOOK: the unhook fails safely.
RE_SELFTEST(0x00428710, "KeyboardHook_UninstallSystemKeyBlocker", 16)
{
    typedef int (__cdecl *Fn)(void);
    uint32_t arm = st.range(0, 2);
    g_hKeyboardHook =
        (arm == 0) ? NULL
        : (arm == 1) ? (HHOOK)(uintptr_t)0x124u
                     : (HHOOK)(uintptr_t)0x77777777u;
    st.ret(st.call<Fn>());                            // 0042873b MOV EAX,1
    st.ret((uintptr_t)g_hKeyboardHook);
    st.ret(g_OldScreenSaverState);                    // 0x00574be8: SPI out-slot
}

// BlackBackdropWindow_Destroy (0x00428930; pack asm THIS session: MOV
// EAX,[0x00574bf0]; TEST/JZ; PUSH EAX, CALL [0x006006cc] (DestroyWindow);
// MOV [0x00574bf0],0; MOV EAX,1; RET; __cdecl, returns 1). Bogus HWNDs fail
// validation safely; handle zeroing compared via .data and st.ret.
RE_SELFTEST(0x00428930, "BlackBackdropWindow_Destroy", 16)
{
    typedef int (__cdecl *Fn)(void);
    uint32_t arm = st.range(0, 2);
    g_hBlackBackdropWnd =
        (arm == 0) ? NULL
        : (arm == 1) ? (HWND)(uintptr_t)0x124u
                     : (HWND)(uintptr_t)0xFFFFFFFFu;
    st.ret(st.call<Fn>());                            // 0042894a MOV EAX,1
    st.ret((uintptr_t)g_hBlackBackdropWnd);
}

// D3DApp_MergeRectLists (0x00429060; pack asm THIS session: SUB ESP,0x10 +
// 4 pushes; fastcall ECX=pOutCount (slot E-0x4), EDX=outRects (EBX); stack
// (count1, rects1, count2, rects2); RET 0x10). Scratch via two SmartHeap
// mallocs 0x005230f0 (0x3c0 rects + 0xf0 flag dwords, both STOSD-zeroed at
// 0042908e/004290b1). List 1 validation 004290df-00429109: inactive iff
// (left==0 && right==0) || (top==0 && bottom==0) || left>right || top>bottom;
// list 2 0042916a-00429182: inversion checks only. Merge loop
// 004291bc-004292b2 (i < total-1, j from i+1): overlapping ACTIVE j (j != i,
// 004291f1/004291f5) unions into i (min/max dwords 00429240-00429283),
// active[j]=0 and j restarts at 0 (XOR EDX 0042929a + flag re-loop
// 004292a6). Survivors counted at 004292c6; CMP EDX,0x1e/JG 004292d5 ->
// >30 collapse to ONE bounding rect (first active copied, rest unioned
// 0042932f), else active rects copied out (00429390) and *pOutCount=outIdx.
// Both scratch blocks freed 004293d2/004293e0.
// count1,count2 <= 30 keeps total <= 60 = the scratch capacity (no fault).
// Mode 0: random 0..6 fields (overlaps, inversions, zero-pairs); mode 1:
// disjoint grids 8 apart (list 2 at x>=10000) -> >30 survivors when
// c1+c2>30; mode 2: identical rects -> merge to one. Q52/Q53 diet: 12 cases,
// every case heap-touching on both sides (2 malloc + 2 free per side).
RE_SELFTEST(0x00429060, "D3DApp_MergeRectLists", 12)
{
    typedef void (__attribute__((fastcall)) *Fn)(int *, RECT *, int, const RECT *,
                                                 int, const RECT *);
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    int *pOutCount = (int *)st.buf(0, 4);
    RECT *out = (RECT *)st.buf(1, 30 * sizeof(RECT)); // caller capacity: <=30 survivors
    RECT *r1 = (RECT *)st.buf(2, 30 * sizeof(RECT));
    RECT *r2 = (RECT *)st.buf(3, 30 * sizeof(RECT));
    uint32_t mode = st.range(0, 2);
    uint32_t c1 = st.range(0, 30), c2 = st.range(0, 30);
    for (uint32_t i = 0; i < c1; i++) {
        if (mode == 0) {
            r1[i].left = (LONG)st.range(0, 6);   r1[i].top = (LONG)st.range(0, 6);
            r1[i].right = (LONG)st.range(0, 6);  r1[i].bottom = (LONG)st.range(0, 6);
        } else if (mode == 1) {
            r1[i].left = (LONG)(i * 8);          r1[i].top = 0;
            r1[i].right = (LONG)(i * 8 + 4);     r1[i].bottom = 4;
        } else {
            r1[i].left = 1; r1[i].top = 1; r1[i].right = 5; r1[i].bottom = 5;
        }
    }
    for (uint32_t i = 0; i < c2; i++) {
        if (mode == 0) {
            r2[i].left = (LONG)st.range(0, 6);   r2[i].top = (LONG)st.range(0, 6);
            r2[i].right = (LONG)st.range(0, 6);  r2[i].bottom = (LONG)st.range(0, 6);
        } else if (mode == 1) {
            r2[i].left = (LONG)(10000 + i * 8);  r2[i].top = 0;
            r2[i].right = (LONG)(10000 + i * 8 + 4); r2[i].bottom = 4;
        } else {
            r2[i].left = 1; r2[i].top = 1; r2[i].right = 5; r2[i].bottom = 5;
        }
    }
    st.call<Fn>(pOutCount, out, (int)c1, r1, (int)c2, r2);
    st.ret(*pOutCount);
}

// ---------------------------------------------------------------------------
// M143-C2: DD_FindDisplayMode (0x00420730, ddraw_display.cpp), __fastcall(width ECX,
// height EDX, bpp stack), RET 4. Asm read this session: EnumDisplayModes = CALL [vtbl+0x20]
// at 0x0042074f after PUSH cb 0x420810 / 0 / 0 / 0 / obj (stdcall, this pushed, callee pops
// 0x14); the callback 0x420810 (RET 8) reads desc+0xc width, +0x8 height, +0x54 bpp and
// stores 640x480/800x600/1024x768 at 8/16 bpp with no dedup, OK (1) until count 16, then
// CANCEL (0); qsort 0x00528530 ascending; last exact match wins, else entry 0; the chosen
// entry is copied to 0x005fe354. Only the DD_OK path is driven (the failure path calls
// Strat_ReportError 0x00429470, a message box). g_displayModeFix (dinput .data, not reset
// by the harness) is pinned 0 = exact 1998, the setting ruled in M143-C2; the default 1
// adds modes and dedups on purpose.
extern int g_displayModeFix;
static void *st_ddEnumVtbl[12];                  // slot 8 = +0x20 EnumDisplayModes
static uint32_t st_ddEnumCount;
static const uint32_t *st_ddEnumModes;           // width, height, bpp triples (st.buf 2)
static uint8_t *st_ddEnumDesc;                   // DDSURFACEDESC (0x6c) handed to the callback
typedef uint32_t (__stdcall *St_EnumModesCb)(void *desc, void *ctx);
static uint32_t __stdcall st_FakeEnumDisplayModes(void *self, uint32_t flags, void *descIn,
                                                  void *ctx, St_EnumModesCb cb)
{
    (void)self; (void)flags; (void)descIn;
    for (uint32_t i = 0; i < st_ddEnumCount; i++) {
        *(uint32_t *)(st_ddEnumDesc + 0x00) = 0x6c;
        *(uint32_t *)(st_ddEnumDesc + 0x08) = st_ddEnumModes[i * 3 + 1];   // dwHeight
        *(uint32_t *)(st_ddEnumDesc + 0x0c) = st_ddEnumModes[i * 3 + 0];   // dwWidth
        *(uint32_t *)(st_ddEnumDesc + 0x54) = st_ddEnumModes[i * 3 + 2];   // dwRGBBitCount
        if (cb(st_ddEnumDesc, ctx) == 0)                                   // DDENUMRET_CANCEL
            break;
    }
    return 0;                                                              // DD_OK
}
RE_SELFTEST(0x00420730, "DD_FindDisplayMode", 400)
{
    typedef int32_t (__attribute__((fastcall)) *Fn)(int32_t, int32_t, int32_t);
    static const uint32_t kW[5] = { 640, 800, 1024, 1280, 320 };
    static const uint32_t kH[5] = { 480, 600, 768, 1024, 240 };
    static const uint32_t kBpp[4] = { 8, 16, 24, 32 };
    g_displayModeFix = 0;
    st_ddEnumVtbl[8] = (void *)&st_FakeEnumDisplayModes;
    uint32_t *ddobj = (uint32_t *)st.buf(0, 8);
    ddobj[0] = (uint32_t)(uintptr_t)st_ddEnumVtbl;
    g_pSfcFactory_5fe224 = (void *)(uintptr_t)ddobj;
    st_ddEnumDesc = (uint8_t *)st.buf(1, 0x6c);
    uint32_t *modes = (uint32_t *)st.buf(2, 24 * 3 * sizeof(uint32_t));
    // 0..24 reported modes (above 16 accepted ones the callback cancels), duplicates likely
    st_ddEnumCount = st.range(0, 24);
    for (uint32_t i = 0; i < st_ddEnumCount; i++) {
        uint32_t s = st.range(0, 4);
        modes[i * 3 + 0] = kW[s];
        modes[i * 3 + 1] = st.range(0, 5) ? kH[s] : kH[st.range(0, 4)]; // some w/h mismatches
        modes[i * 3 + 2] = kBpp[st.range(0, 3)];
    }
    st_ddEnumModes = modes;
    // stale table contents: the empty-table case copies whatever entry 0 holds
    st.fill((void *)&g_ModeTable_5fe24c, 0x108);   // sizeof(ModeTable), static_assert in ddraw_display.cpp
    uint32_t ws = st.range(0, 4);
    int32_t w = (int32_t)kW[ws];
    int32_t h = (int32_t)(st.range(0, 5) ? kH[ws] : kH[st.range(0, 4)]);
    int32_t bpp = (int32_t)kBpp[st.range(0, 3)];
    st.ret(st.call<Fn>(w, h, bpp));
}

// ============================================================================
// 140z-V5b (session 532): the two fortfile serializers marked "NOT self-testable"
// by session 543 (st_d3dapp.cpp:2854-2858). That predates the 136d heap recipe:
// the "live CFortress graph" is an st.buf fixture (all pointers stay inside
// buffers) and Mem_Alloc/Mem_Free (0x00523420/0x00523220) run as 1998 code on
// both sides with st.ignore on the SmartHeap control block. The heap sub_buffer
// value is normalized after the call; record contents are compared as st.ret.
// ============================================================================
#define ST_DF_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)   // crt_malloc thunk

// 0x0042a910 FortFile_InitFromFortress(thiscall(self, CFortress*), RET 4, -> self).
// Fields per fortfile.cpp:363-439 (asm-checked session 543): stats copy with the
// NaN tech clamp, 32x32 column-major hexFlags->mask1/mask2 fold over the
// 0x00558ef8 bit table, then the native-component record pass (comp+0x3f0 ==
// comp+0x3f4 selects, comp+0x54c def -> code95, +0x5c8/0x5cc/0x5d0/0x5d4).
typedef FortFileData *(__thiscall *InitFort_t)(FortFileData *, CFortress *);
RE_SELFTEST(0x0042a910, "FortFile_InitFromFortress", 40)
{
    st.ignore(0x0056f920, 0x400);
    FortFileData *self = (FortFileData *)st.buf(0, 0x41dc);
    uint8_t *fortb = (uint8_t *)st.buf(1, 0x6784);
    void **compArr = (void **)st.buf(2, 0x10);
    uint8_t *comp0 = (uint8_t *)st.buf(3, 0x700);
    uint8_t *comp1 = (uint8_t *)st.buf(4, 0x700);
    uint8_t *def0 = (uint8_t *)st.buf(5, 0x40);
    uint8_t *def1 = (uint8_t *)st.buf(6, 0x40);
    st.fill(self, 0x41dc); st.fill(fortb, 0x6784); st.fill(compArr, 0x10);
    st.fill(comp0, 0x700); st.fill(comp1, 0x700); st.fill(def0, 0x40); st.fill(def1, 0x40);
    CFortress *fort = (CFortress *)fortb;
    CFortressComponent *c0 = (CFortressComponent *)comp0;
    CFortressComponent *c1 = (CFortressComponent *)comp1;
    int n = (int)st.range(0, 2);                    // 0/1/2 components
    fort->componentCount = n;                       // body fortfile.cpp:407
    compArr[0] = comp0; compArr[1] = comp1;
    fort->components3d90 = (CFortressComponent **)compArr;   // +0x3d90 (body:410)
    c0->def = (CComponentDef *)def0;                // +0x54c (component.h:514)
    c1->def = (CComponentDef *)def1;
    // def->name8 is a char* (component.h:1597): point it INSIDE the def buffer,
    // else strncpy (0x00528244) reads a random fill pointer -> all-case faults.
    ((CComponentDef *)def0)->name8 = (char *)(def0 + 0x20);
    ((CComponentDef *)def1)->name8 = (char *)(def1 + 0x20);
    c0->fortress = fort; c1->fortress = fort;       // +0x3f0
    c0->ownerFortress = st.range(0, 1) ? fort : (CFortress *)comp1;   // +0x3f4
    c1->ownerFortress = st.range(0, 1) ? fort : (CFortress *)comp0;
    uint32_t tb = st.range(0, 3) == 0 ? 0x7FC00000u  // NaN arm: clamp at 0x0042a93f must fire
                  : (st.range(0, 1) ? 0x3F800000u : 0x40800000u);
    memcpy(&fort->techLevel_1d74, &tb, 4);
    FortFileData *r = st.call<InitFort_t>(self, fort);
    st.ret(r == self);
    st.ret((uint32_t)self->unit_count);
    if (self->sub_buffer) {
        const uint8_t *recs = (const uint8_t *)self->sub_buffer;
        int cnt = (int)(int8_t)self->unit_count;
        for (int i = 0; i < cnt; i++) {
            const uint8_t *rec = recs + (size_t)i * 0xa0;
            for (int b = 0; b < 13; b++) st.ret((uint32_t)rec[0x90 + b]); // facing..code95+4
        }
    }
    self->sub_buffer = 0;
}

// 0x0042b540 CFortFileSerializer_ResetToMinimalDefaultFort(thiscall(self), RET).
// Clears grid/neighborMask, anchors (16,16)=0x10000, runs the ORIGINAL callees
// 0x0042b4ff/0x0042ba20/0x0042b6e0 (self-tested at 0x0042b290/0x0042b6e0), frees
// the old sub_buffer (NULL arm + heap arm), allocates ONE tier-0 citadel record
// (type 8, code g_ppszDefaultCitadelCode_577cd0).
typedef void (__thiscall *ResetFort_t)(FortFileData *);
RE_SELFTEST(0x0042b540, "CFortFileSerializer_ResetToMinimalDefaultFort", 16)
{
    st.ignore(0x0056f920, 0x400);
    FortFileData *self = (FortFileData *)st.buf(0, 0x41dc);
    st.fill(self, 0x41dc);
    // g_ppszDefaultCitadelCode_577cd0 (.data pointer) is unset at boot -> the
    // tail strncpy's strlen prescan (0x005282b6) faults; pin it to an st.buf
    // string (same address both sides; the .data store itself compares).
    char *code = (char *)st.buf(1, 0x20);
    st.fill(code, 0x20);
    code[8] = 0;                                    // bounded code95 source
    g_ppszDefaultCitadelCode_577cd0 = code;
    self->sub_buffer = st.range(0, 1) ? ST_DF_MALLOC(3 * 0xa0) : 0;   // free-old arm
    st.call<ResetFort_t>(self);
    st.ret(self->sub_buffer != 0);
    if (self->sub_buffer) {
        const uint8_t *rec = (const uint8_t *)self->sub_buffer;
        for (int b = 0; b < 13; b++) st.ret((uint32_t)rec[0x90 + b]);  // 0,16,16,8, code
    }
    self->sub_buffer = 0;
}
